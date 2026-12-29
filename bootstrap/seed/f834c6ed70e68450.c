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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c302jkvduvb_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cduv4b53gs5_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; } gm_cfa8lmn3344_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; } gm_cfcggcra0bi_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[8]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[8]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[8]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[8]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[8]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[8]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[8]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[8]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[8]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[8]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[8]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[8]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[8]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[8]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[8]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[8]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[8]; const void *f132; uint8_t f133[8]; const void *f134; uint8_t f135[8]; const void *f136; uint8_t f137[8]; const void *f138; uint8_t f139[8]; const void *f140; uint8_t f141[8]; const void *f142; uint8_t f143[8]; const void *f144; uint8_t f145[8]; const void *f146; uint8_t f147[8]; const void *f148; uint8_t f149[8]; const void *f150; uint8_t f151[8]; const void *f152; uint8_t f153[8]; const void *f154; uint8_t f155[8]; const void *f156; uint8_t f157[8]; const void *f158; uint8_t f159[8]; const void *f160; uint8_t f161[8]; const void *f162; uint8_t f163[8]; const void *f164; uint8_t f165[8]; const void *f166; uint8_t f167[8]; const void *f168; uint8_t f169[8]; const void *f170; uint8_t f171[8]; const void *f172; uint8_t f173[8]; const void *f174; uint8_t f175[8]; const void *f176; uint8_t f177[8]; const void *f178; uint8_t f179[8]; const void *f180; uint8_t f181[8]; const void *f182; uint8_t f183[8]; const void *f184; uint8_t f185[8]; const void *f186; uint8_t f187[8]; const void *f188; uint8_t f189[8]; const void *f190; uint8_t f191[8]; const void *f192; uint8_t f193[8]; const void *f194; uint8_t f195[8]; const void *f196; uint8_t f197[8]; const void *f198; uint8_t f199[8]; const void *f200; uint8_t f201[8]; const void *f202; uint8_t f203[8]; const void *f204; uint8_t f205[8]; const void *f206; uint8_t f207[8]; const void *f208; uint8_t f209[8]; const void *f210; uint8_t f211[8]; const void *f212; uint8_t f213[8]; const void *f214; uint8_t f215[8]; const void *f216; uint8_t f217[8]; const void *f218; uint8_t f219[8]; const void *f220; uint8_t f221[8]; const void *f222; uint8_t f223[8]; const void *f224; uint8_t f225[8]; const void *f226; uint8_t f227[8]; const void *f228; uint8_t f229[8]; const void *f230; uint8_t f231[8]; const void *f232; uint8_t f233[8]; const void *f234; uint8_t f235[8]; const void *f236; uint8_t f237[8]; const void *f238; uint8_t f239[8]; const void *f240; uint8_t f241[8]; const void *f242; uint8_t f243[8]; const void *f244; uint8_t f245[8]; const void *f246; uint8_t f247[8]; const void *f248; uint8_t f249[8]; const void *f250; uint8_t f251[8]; const void *f252; uint8_t f253[8]; const void *f254; uint8_t f255[8]; const void *f256; uint8_t f257[8]; const void *f258; uint8_t f259[8]; const void *f260; uint8_t f261[8]; const void *f262; uint8_t f263[8]; const void *f264; uint8_t f265[8]; const void *f266; uint8_t f267[8]; const void *f268; uint8_t f269[8]; const void *f270; uint8_t f271[8]; const void *f272; uint8_t f273[8]; const void *f274; uint8_t f275[8]; const void *f276; uint8_t f277[8]; const void *f278; uint8_t f279[8]; const void *f280; uint8_t f281[8]; const void *f282; uint8_t f283[8]; const void *f284; uint8_t f285[8]; const void *f286; uint8_t f287[8]; const void *f288; uint8_t f289[8]; const void *f290; uint8_t f291[8]; const void *f292; uint8_t f293[8]; const void *f294; uint8_t f295[8]; const void *f296; uint8_t f297[8]; const void *f298; uint8_t f299[8]; const void *f300; uint8_t f301[8]; const void *f302; uint8_t f303[8]; const void *f304; uint8_t f305[8]; const void *f306; uint8_t f307[8]; const void *f308; uint8_t f309[8]; const void *f310; uint8_t f311[8]; const void *f312; uint8_t f313[8]; const void *f314; uint8_t f315[8]; const void *f316; uint8_t f317[8]; const void *f318; uint8_t f319[8]; const void *f320; uint8_t f321[8]; const void *f322; uint8_t f323[8]; const void *f324; uint8_t f325[8]; const void *f326; uint8_t f327[8]; const void *f328; uint8_t f329[8]; const void *f330; uint8_t f331[8]; const void *f332; uint8_t f333[8]; const void *f334; uint8_t f335[8]; const void *f336; uint8_t f337[8]; const void *f338; uint8_t f339[8]; const void *f340; uint8_t f341[8]; const void *f342; uint8_t f343[8]; const void *f344; uint8_t f345[8]; const void *f346; uint8_t f347[8]; const void *f348; uint8_t f349[8]; const void *f350; uint8_t f351[8]; const void *f352; uint8_t f353[8]; const void *f354; uint8_t f355[8]; const void *f356; uint8_t f357[8]; const void *f358; uint8_t f359[8]; const void *f360; uint8_t f361[8]; const void *f362; uint8_t f363[8]; const void *f364; uint8_t f365[8]; const void *f366; uint8_t f367[8]; const void *f368; uint8_t f369[8]; const void *f370; uint8_t f371[8]; const void *f372; uint8_t f373[8]; const void *f374; uint8_t f375[8]; const void *f376; uint8_t f377[8]; const void *f378; uint8_t f379[8]; const void *f380; uint8_t f381[8]; const void *f382; uint8_t f383[8]; const void *f384; uint8_t f385[8]; const void *f386; uint8_t f387[8]; const void *f388; uint8_t f389[8]; const void *f390; uint8_t f391[8]; const void *f392; uint8_t f393[8]; const void *f394; uint8_t f395[8]; const void *f396; uint8_t f397[8]; const void *f398; uint8_t f399[8]; const void *f400; uint8_t f401[8]; const void *f402; uint8_t f403[8]; const void *f404; uint8_t f405[8]; const void *f406; uint8_t f407[8]; const void *f408; uint8_t f409[8]; const void *f410; uint8_t f411[8]; const void *f412; uint8_t f413[8]; const void *f414; uint8_t f415[8]; const void *f416; uint8_t f417[8]; const void *f418; uint8_t f419[8]; const void *f420; uint8_t f421[8]; const void *f422; uint8_t f423[8]; const void *f424; uint8_t f425[8]; const void *f426; uint8_t f427[8]; const void *f428; uint8_t f429[8]; const void *f430; uint8_t f431[8]; const void *f432; uint8_t f433[8]; const void *f434; uint8_t f435[8]; const void *f436; uint8_t f437[8]; const void *f438; uint8_t f439[8]; const void *f440; uint8_t f441[8]; const void *f442; uint8_t f443[8]; const void *f444; uint8_t f445[8]; const void *f446; uint8_t f447[8]; const void *f448; uint8_t f449[8]; const void *f450; uint8_t f451[8]; const void *f452; uint8_t f453[8]; const void *f454; uint8_t f455[8]; const void *f456; uint8_t f457[8]; const void *f458; uint8_t f459[8]; const void *f460; uint8_t f461[8]; const void *f462; uint8_t f463[8]; const void *f464; uint8_t f465[8]; const void *f466; uint8_t f467[8]; const void *f468; uint8_t f469[8]; const void *f470; uint8_t f471[8]; const void *f472; uint8_t f473[8]; const void *f474; uint8_t f475[8]; const void *f476; uint8_t f477[8]; const void *f478; uint8_t f479[8]; const void *f480; uint8_t f481[8]; const void *f482; uint8_t f483[8]; const void *f484; uint8_t f485[8]; const void *f486; uint8_t f487[8]; const void *f488; uint8_t f489[8]; const void *f490; uint8_t f491[8]; const void *f492; uint8_t f493[8]; const void *f494; uint8_t f495[8]; const void *f496; uint8_t f497[8]; const void *f498; uint8_t f499[8]; const void *f500; uint8_t f501[8]; const void *f502; uint8_t f503[8]; const void *f504; uint8_t f505[8]; const void *f506; uint8_t f507[8]; const void *f508; uint8_t f509[8]; const void *f510; uint8_t f511[8]; const void *f512; uint8_t f513[8]; const void *f514; uint8_t f515[8]; const void *f516; uint8_t f517[8]; const void *f518; uint8_t f519[8]; const void *f520; uint8_t f521[8]; const void *f522; uint8_t f523[8]; const void *f524; uint8_t f525[8]; const void *f526; uint8_t f527[8]; const void *f528; uint8_t f529[8]; const void *f530; uint8_t f531[8]; const void *f532; uint8_t f533[8]; const void *f534; uint8_t f535[8]; const void *f536; uint8_t f537[8]; const void *f538; uint8_t f539[8]; const void *f540; uint8_t f541[8]; const void *f542; uint8_t f543[8]; const void *f544; uint8_t f545[8]; const void *f546; uint8_t f547[8]; const void *f548; uint8_t f549[8]; const void *f550; uint8_t f551[8]; const void *f552; uint8_t f553[8]; const void *f554; uint8_t f555[8]; const void *f556; uint8_t f557[8]; const void *f558; uint8_t f559[8]; const void *f560; uint8_t f561[8]; const void *f562; uint8_t f563[8]; const void *f564; uint8_t f565[8]; const void *f566; uint8_t f567[8]; const void *f568; uint8_t f569[8]; const void *f570; uint8_t f571[8]; const void *f572; uint8_t f573[8]; const void *f574; uint8_t f575[8]; const void *f576; uint8_t f577[8]; const void *f578; uint8_t f579[8]; const void *f580; uint8_t f581[8]; const void *f582; uint8_t f583[8]; const void *f584; uint8_t f585[8]; const void *f586; uint8_t f587[8]; const void *f588; uint8_t f589[8]; const void *f590; uint8_t f591[8]; const void *f592; uint8_t f593[8]; const void *f594; uint8_t f595[8]; const void *f596; uint8_t f597[8]; const void *f598; uint8_t f599[8]; const void *f600; uint8_t f601[8]; const void *f602; uint8_t f603[8]; const void *f604; uint8_t f605[8]; const void *f606; uint8_t f607[8]; const void *f608; uint8_t f609[8]; const void *f610; uint8_t f611[8]; const void *f612; uint8_t f613[8]; const void *f614; uint8_t f615[8]; const void *f616; uint8_t f617[8]; const void *f618; uint8_t f619[8]; const void *f620; uint8_t f621[8]; const void *f622; uint8_t f623[8]; const void *f624; uint8_t f625[8]; const void *f626; uint8_t f627[8]; const void *f628; uint8_t f629[8]; const void *f630; uint8_t f631[8]; const void *f632; uint8_t f633[8]; const void *f634; uint8_t f635[8]; const void *f636; uint8_t f637[8]; const void *f638; uint8_t f639[8]; const void *f640; uint8_t f641[8]; const void *f642; uint8_t f643[8]; const void *f644; uint8_t f645[8]; const void *f646; uint8_t f647[8]; const void *f648; uint8_t f649[8]; const void *f650; uint8_t f651[8]; const void *f652; uint8_t f653[8]; const void *f654; uint8_t f655[8]; const void *f656; uint8_t f657[8]; const void *f658; uint8_t f659[8]; const void *f660; uint8_t f661[8]; const void *f662; uint8_t f663[8]; const void *f664; uint8_t f665[8]; const void *f666; uint8_t f667[8]; const void *f668; uint8_t f669[8]; const void *f670; uint8_t f671[8]; const void *f672; uint8_t f673[8]; const void *f674; uint8_t f675[8]; const void *f676; uint8_t f677[8]; const void *f678; uint8_t f679[8]; const void *f680; uint8_t f681[8]; const void *f682; uint8_t f683[8]; const void *f684; uint8_t f685[8]; const void *f686; uint8_t f687[8]; const void *f688; uint8_t f689[8]; const void *f690; uint8_t f691[8]; const void *f692; uint8_t f693[8]; const void *f694; uint8_t f695[8]; const void *f696; uint8_t f697[8]; const void *f698; uint8_t f699[8]; const void *f700; uint8_t f701[8]; const void *f702; uint8_t f703[8]; const void *f704; uint8_t f705[8]; const void *f706; uint8_t f707[8]; const void *f708; uint8_t f709[8]; const void *f710; uint8_t f711[8]; const void *f712; uint8_t f713[8]; const void *f714; uint8_t f715[8]; const void *f716; uint8_t f717[8]; const void *f718; uint8_t f719[8]; const void *f720; uint8_t f721[8]; const void *f722; uint8_t f723[8]; const void *f724; uint8_t f725[8]; const void *f726; uint8_t f727[8]; const void *f728; uint8_t f729[8]; const void *f730; uint8_t f731[8]; const void *f732; uint8_t f733[8]; const void *f734; uint8_t f735[8]; const void *f736; uint8_t f737[8]; const void *f738; uint8_t f739[8]; const void *f740; uint8_t f741[8]; const void *f742; uint8_t f743[8]; const void *f744; uint8_t f745[8]; const void *f746; uint8_t f747[8]; const void *f748; uint8_t f749[8]; const void *f750; uint8_t f751[8]; const void *f752; uint8_t f753[8]; const void *f754; uint8_t f755[8]; const void *f756; uint8_t f757[8]; const void *f758; uint8_t f759[8]; const void *f760; uint8_t f761[8]; const void *f762; uint8_t f763[8]; const void *f764; uint8_t f765[8]; const void *f766; uint8_t f767[8]; const void *f768; uint8_t f769[8]; const void *f770; uint8_t f771[8]; const void *f772; uint8_t f773[8]; const void *f774; uint8_t f775[8]; const void *f776; uint8_t f777[8]; const void *f778; uint8_t f779[8]; const void *f780; uint8_t f781[8]; const void *f782; uint8_t f783[8]; const void *f784; uint8_t f785[8]; const void *f786; uint8_t f787[8]; const void *f788; uint8_t f789[8]; const void *f790; uint8_t f791[8]; const void *f792; uint8_t f793[8]; const void *f794; uint8_t f795[8]; const void *f796; uint8_t f797[8]; const void *f798; uint8_t f799[8]; const void *f800; uint8_t f801[8]; const void *f802; uint8_t f803[8]; const void *f804; uint8_t f805[8]; const void *f806; uint8_t f807[8]; const void *f808; uint8_t f809[8]; const void *f810; uint8_t f811[8]; const void *f812; uint8_t f813[8]; const void *f814; uint8_t f815[8]; const void *f816; uint8_t f817[8]; const void *f818; uint8_t f819[8]; const void *f820; uint8_t f821[8]; const void *f822; uint8_t f823[8]; const void *f824; uint8_t f825[8]; const void *f826; uint8_t f827[8]; const void *f828; uint8_t f829[8]; const void *f830; uint8_t f831[8]; const void *f832; uint8_t f833[8]; const void *f834; uint8_t f835[8]; const void *f836; uint8_t f837[8]; const void *f838; uint8_t f839[8]; const void *f840; uint8_t f841[8]; const void *f842; uint8_t f843[8]; const void *f844; uint8_t f845[8]; const void *f846; uint8_t f847[8]; const void *f848; uint8_t f849[8]; const void *f850; uint8_t f851[8]; const void *f852; uint8_t f853[8]; const void *f854; uint8_t f855[8]; const void *f856; uint8_t f857[8]; const void *f858; uint8_t f859[8]; const void *f860; uint8_t f861[8]; const void *f862; uint8_t f863[8]; const void *f864; uint8_t f865[8]; const void *f866; uint8_t f867[8]; const void *f868; uint8_t f869[8]; const void *f870; uint8_t f871[8]; const void *f872; uint8_t f873[8]; const void *f874; uint8_t f875[8]; const void *f876; uint8_t f877[8]; const void *f878; uint8_t f879[8]; const void *f880; uint8_t f881[8]; const void *f882; uint8_t f883[8]; const void *f884; uint8_t f885[8]; const void *f886; uint8_t f887[8]; const void *f888; uint8_t f889[8]; const void *f890; uint8_t f891[8]; const void *f892; uint8_t f893[8]; const void *f894; uint8_t f895[8]; const void *f896; uint8_t f897[8]; const void *f898; uint8_t f899[8]; const void *f900; uint8_t f901[8]; const void *f902; uint8_t f903[8]; const void *f904; uint8_t f905[8]; const void *f906; uint8_t f907[8]; const void *f908; uint8_t f909[8]; const void *f910; uint8_t f911[8]; const void *f912; uint8_t f913[8]; const void *f914; uint8_t f915[8]; const void *f916; uint8_t f917[8]; const void *f918; uint8_t f919[8]; const void *f920; uint8_t f921[8]; const void *f922; uint8_t f923[8]; const void *f924; uint8_t f925[8]; const void *f926; uint8_t f927[8]; const void *f928; uint8_t f929[8]; const void *f930; uint8_t f931[8]; const void *f932; uint8_t f933[8]; const void *f934; uint8_t f935[8]; const void *f936; uint8_t f937[8]; const void *f938; uint8_t f939[8]; const void *f940; uint8_t f941[8]; const void *f942; uint8_t f943[8]; const void *f944; uint8_t f945[8]; const void *f946; uint8_t f947[8]; const void *f948; uint8_t f949[8]; const void *f950; uint8_t f951[8]; const void *f952; uint8_t f953[8]; const void *f954; uint8_t f955[8]; const void *f956; uint8_t f957[8]; const void *f958; uint8_t f959[8]; const void *f960; uint8_t f961[8]; const void *f962; uint8_t f963[8]; const void *f964; uint8_t f965[8]; const void *f966; uint8_t f967[8]; const void *f968; uint8_t f969[8]; const void *f970; uint8_t f971[8]; const void *f972; uint8_t f973[8]; const void *f974; uint8_t f975[8]; const void *f976; uint8_t f977[8]; const void *f978; uint8_t f979[8]; const void *f980; uint8_t f981[8]; const void *f982; uint8_t f983[8]; const void *f984; uint8_t f985[8]; const void *f986; uint8_t f987[8]; const void *f988; uint8_t f989[8]; const void *f990; uint8_t f991[8]; const void *f992; uint8_t f993[8]; const void *f994; uint8_t f995[8]; const void *f996; uint8_t f997[8]; const void *f998; uint8_t f999[8]; const void *f1000; uint8_t f1001[8]; const void *f1002; uint8_t f1003[8]; const void *f1004; uint8_t f1005[8]; const void *f1006; uint8_t f1007[8]; const void *f1008; uint8_t f1009[8]; const void *f1010; uint8_t f1011[8]; const void *f1012; uint8_t f1013[8]; const void *f1014; uint8_t f1015[8]; const void *f1016; uint8_t f1017[8]; const void *f1018; uint8_t f1019[8]; const void *f1020; uint8_t f1021[8]; const void *f1022; uint8_t f1023[8]; const void *f1024; uint8_t f1025[8]; const void *f1026; uint8_t f1027[8]; const void *f1028; uint8_t f1029[8]; const void *f1030; uint8_t f1031[8]; const void *f1032; uint8_t f1033[8]; const void *f1034; uint8_t f1035[8]; const void *f1036; uint8_t f1037[8]; const void *f1038; uint8_t f1039[8]; const void *f1040; uint8_t f1041[8]; const void *f1042; uint8_t f1043[8]; const void *f1044; uint8_t f1045[8]; const void *f1046; uint8_t f1047[8]; const void *f1048; uint8_t f1049[8]; const void *f1050; uint8_t f1051[8]; const void *f1052; uint8_t f1053[8]; const void *f1054; uint8_t f1055[8]; const void *f1056; uint8_t f1057[8]; const void *f1058; uint8_t f1059[8]; const void *f1060; uint8_t f1061[8]; const void *f1062; uint8_t f1063[8]; const void *f1064; uint8_t f1065[8]; const void *f1066; uint8_t f1067[8]; const void *f1068; uint8_t f1069[8]; const void *f1070; uint8_t f1071[8]; const void *f1072; uint8_t f1073[8]; const void *f1074; uint8_t f1075[8]; const void *f1076; uint8_t f1077[8]; const void *f1078; uint8_t f1079[8]; const void *f1080; uint8_t f1081[8]; const void *f1082; uint8_t f1083[8]; const void *f1084; uint8_t f1085[8]; const void *f1086; uint8_t f1087[8]; const void *f1088; uint8_t f1089[8]; const void *f1090; uint8_t f1091[8]; const void *f1092; uint8_t f1093[8]; const void *f1094; uint8_t f1095[8]; const void *f1096; uint8_t f1097[8]; const void *f1098; uint8_t f1099[8]; const void *f1100; uint8_t f1101[8]; const void *f1102; uint8_t f1103[8]; const void *f1104; uint8_t f1105[8]; const void *f1106; uint8_t f1107[8]; const void *f1108; uint8_t f1109[8]; const void *f1110; uint8_t f1111[8]; const void *f1112; uint8_t f1113[8]; const void *f1114; uint8_t f1115[8]; const void *f1116; uint8_t f1117[8]; const void *f1118; uint8_t f1119[8]; const void *f1120; uint8_t f1121[8]; const void *f1122; uint8_t f1123[8]; const void *f1124; uint8_t f1125[8]; const void *f1126; uint8_t f1127[8]; const void *f1128; uint8_t f1129[8]; const void *f1130; uint8_t f1131[8]; const void *f1132; uint8_t f1133[8]; const void *f1134; uint8_t f1135[8]; const void *f1136; uint8_t f1137[8]; const void *f1138; uint8_t f1139[8]; const void *f1140; uint8_t f1141[8]; const void *f1142; uint8_t f1143[8]; const void *f1144; uint8_t f1145[8]; const void *f1146; uint8_t f1147[8]; const void *f1148; uint8_t f1149[8]; const void *f1150; uint8_t f1151[8]; const void *f1152; uint8_t f1153[8]; const void *f1154; uint8_t f1155[8]; const void *f1156; uint8_t f1157[8]; const void *f1158; uint8_t f1159[8]; const void *f1160; uint8_t f1161[8]; const void *f1162; uint8_t f1163[8]; const void *f1164; uint8_t f1165[8]; const void *f1166; uint8_t f1167[8]; const void *f1168; uint8_t f1169[8]; const void *f1170; uint8_t f1171[8]; const void *f1172; uint8_t f1173[8]; const void *f1174; uint8_t f1175[8]; const void *f1176; uint8_t f1177[8]; const void *f1178; uint8_t f1179[8]; const void *f1180; uint8_t f1181[8]; const void *f1182; uint8_t f1183[8]; const void *f1184; uint8_t f1185[8]; const void *f1186; uint8_t f1187[8]; const void *f1188; uint8_t f1189[8]; const void *f1190; uint8_t f1191[8]; const void *f1192; uint8_t f1193[8]; const void *f1194; uint8_t f1195[8]; const void *f1196; uint8_t f1197[8]; const void *f1198; uint8_t f1199[8]; const void *f1200; uint8_t f1201[8]; const void *f1202; uint8_t f1203[8]; const void *f1204; uint8_t f1205[8]; const void *f1206; uint8_t f1207[8]; const void *f1208; uint8_t f1209[8]; const void *f1210; uint8_t f1211[8]; const void *f1212; uint8_t f1213[8]; const void *f1214; uint8_t f1215[8]; const void *f1216; uint8_t f1217[8]; const void *f1218; uint8_t f1219[8]; const void *f1220; uint8_t f1221[8]; const void *f1222; uint8_t f1223[8]; const void *f1224; uint8_t f1225[8]; const void *f1226; uint8_t f1227[8]; const void *f1228; uint8_t f1229[8]; const void *f1230; uint8_t f1231[8]; const void *f1232; uint8_t f1233[8]; const void *f1234; uint8_t f1235[8]; const void *f1236; uint8_t f1237[8]; const void *f1238; uint8_t f1239[8]; const void *f1240; uint8_t f1241[8]; const void *f1242; uint8_t f1243[8]; const void *f1244; uint8_t f1245[8]; const void *f1246; uint8_t f1247[8]; const void *f1248; uint8_t f1249[8]; const void *f1250; uint8_t f1251[8]; const void *f1252; uint8_t f1253[8]; const void *f1254; uint8_t f1255[8]; const void *f1256; uint8_t f1257[8]; const void *f1258; uint8_t f1259[8]; const void *f1260; uint8_t f1261[8]; const void *f1262; uint8_t f1263[8]; const void *f1264; uint8_t f1265[8]; const void *f1266; uint8_t f1267[8]; const void *f1268; uint8_t f1269[8]; const void *f1270; uint8_t f1271[8]; const void *f1272; uint8_t f1273[8]; const void *f1274; uint8_t f1275[8]; const void *f1276; uint8_t f1277[8]; const void *f1278; uint8_t f1279[8]; const void *f1280; uint8_t f1281[8]; const void *f1282; uint8_t f1283[8]; const void *f1284; uint8_t f1285[8]; const void *f1286; uint8_t f1287[8]; const void *f1288; uint8_t f1289[8]; const void *f1290; uint8_t f1291[8]; const void *f1292; uint8_t f1293[8]; const void *f1294; uint8_t f1295[8]; const void *f1296; uint8_t f1297[8]; const void *f1298; uint8_t f1299[8]; const void *f1300; uint8_t f1301[8]; const void *f1302; uint8_t f1303[8]; const void *f1304; uint8_t f1305[8]; const void *f1306; uint8_t f1307[8]; const void *f1308; uint8_t f1309[8]; const void *f1310; uint8_t f1311[8]; const void *f1312; uint8_t f1313[8]; const void *f1314; uint8_t f1315[8]; const void *f1316; uint8_t f1317[8]; const void *f1318; uint8_t f1319[8]; const void *f1320; uint8_t f1321[8]; const void *f1322; uint8_t f1323[8]; const void *f1324; uint8_t f1325[8]; const void *f1326; uint8_t f1327[8]; const void *f1328; uint8_t f1329[8]; const void *f1330; uint8_t f1331[8]; const void *f1332; uint8_t f1333[8]; const void *f1334; uint8_t f1335[8]; const void *f1336; uint8_t f1337[8]; const void *f1338; uint8_t f1339[8]; const void *f1340; uint8_t f1341[8]; const void *f1342; uint8_t f1343[8]; const void *f1344; uint8_t f1345[8]; const void *f1346; uint8_t f1347[8]; const void *f1348; uint8_t f1349[8]; const void *f1350; uint8_t f1351[8]; const void *f1352; uint8_t f1353[8]; const void *f1354; uint8_t f1355[8]; const void *f1356; uint8_t f1357[8]; const void *f1358; uint8_t f1359[8]; const void *f1360; uint8_t f1361[8]; const void *f1362; uint8_t f1363[8]; const void *f1364; uint8_t f1365[8]; const void *f1366; uint8_t f1367[8]; const void *f1368; uint8_t f1369[8]; const void *f1370; uint8_t f1371[8]; const void *f1372; uint8_t f1373[8]; const void *f1374; uint8_t f1375[8]; const void *f1376; uint8_t f1377[8]; const void *f1378; uint8_t f1379[8]; const void *f1380; uint8_t f1381[8]; const void *f1382; uint8_t f1383[8]; const void *f1384; uint8_t f1385[8]; const void *f1386; uint8_t f1387[8]; const void *f1388; uint8_t f1389[8]; const void *f1390; uint8_t f1391[8]; const void *f1392; uint8_t f1393[8]; const void *f1394; uint8_t f1395[8]; } gm_clvcgmt0dqr_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k11pi2rpnhm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1gpm544osk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1il0ud64tm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2ua9ue91iv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3p5tpmcn7n_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3qnjkhjnk8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k45m1fj9528_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k54eur9p2kj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6lr7kk1uhi_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8upcoeidcs_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9m2lqhht0i_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbf27jv5kpk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbjifba7ps3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcm6mkkh6ue_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdb770n0l0s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdqikkhqgai_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfdtaoae0ak_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgavgn2qgr2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kimndfd9lii_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj5f9cdq5m7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klq2pa6s1j6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kltovid0hhm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klutsknlgnh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kn1hdp39qbe_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knq4uqgsr5j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpclhf1j4tq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kr8nonvhg6m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kscgphh3fur_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktvh7tbffir_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv9tiemridp_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; } gm_t4q2b5ibsrdik;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4q2b5ibsrdik) == 6 && _Alignof(gm_t4q2b5ibsrdik) == 1 && offsetof(gm_t4q2b5ibsrdik, f0) == 0 && offsetof(gm_t4q2b5ibsrdik, f1) == 1 && offsetof(gm_t4q2b5ibsrdik, f2) == 2 && offsetof(gm_t4q2b5ibsrdik, f3) == 3 && offsetof(gm_t4q2b5ibsrdik, f4) == 4 && offsetof(gm_t4q2b5ibsrdik, f5) == 5, "layout of `OpenOptions`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
gm_t62ebbi2i5rkd gm_dt8ateehvhnf_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_t4q2b5ibsrdik a2);
gm_b0_1 gm_dt8ateehvhnf_1(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_t62ebbi2i5rkd gm_dt8ateehvhnf_10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
void gm_dt8ateehvhnf_11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_b0_1 gm_dt8ateehvhnf_12(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
void gm_dt8ateehvhnf_13(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_14(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, uint64_t a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_15(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_16(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_17(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_18(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_19(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_20(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, uint32_t a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_21(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, int64_t a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_3(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, int64_t a2, gm_t9qkh0rsooc8d a3);
void gm_dt8ateehvhnf_5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_6(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_t3mf58gv9kf3n gm_dtjacf2443bu_sso7d0d_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtjacf2443bu_sso7d0d_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bufvhtk(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_je36lnm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rb4acgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uc3ct2k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ul435is_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vk8f3f9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern const uint8_t gm_c00ivs13m2m[15] __attribute__((aligned(1)));
extern const uint8_t gm_c01fm5fgf4g[13] __attribute__((aligned(1)));
extern const uint8_t gm_c05070hmfs4[12] __attribute__((aligned(1)));
extern const uint8_t gm_c053o7qte86[15] __attribute__((aligned(1)));
extern const uint8_t gm_c06qhr1548p[11] __attribute__((aligned(1)));
extern const uint8_t gm_c09d8f5emq2[15] __attribute__((aligned(1)));
extern const uint8_t gm_c09u74kvf9h[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0bc5ul80vj[20] __attribute__((aligned(1)));
extern const uint8_t gm_c0bluet5tqn[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0dc5d8i3be[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0jtb8fvgr7[18] __attribute__((aligned(1)));
extern const uint8_t gm_c0l3mcm164f[12] __attribute__((aligned(1)));
extern const uint8_t gm_c0lfv54k6r7[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0n5n0ghkru[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0oqdmqdutt[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0oup9g43ut[18] __attribute__((aligned(1)));
extern const uint8_t gm_c0pm6drl4o8[12] __attribute__((aligned(1)));
extern const uint8_t gm_c0qhi2ort1m[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0qnbsji8r6[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0rmo8q1dkp[8] __attribute__((aligned(1)));
extern const uint8_t gm_c0sfliq2gie[19] __attribute__((aligned(1)));
extern const uint8_t gm_c0sg8qbv4bu[10] __attribute__((aligned(1)));
extern const uint8_t gm_c0t9det7u7o[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0uhb67j0a3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0vhvgpd2rk[7] __attribute__((aligned(1)));
extern const uint8_t gm_c10ecu0jncn[10] __attribute__((aligned(1)));
extern const uint8_t gm_c10la7m6e0j[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1274gih45d[13] __attribute__((aligned(1)));
extern const uint8_t gm_c13tbvpfvpd[13] __attribute__((aligned(1)));
extern const uint8_t gm_c147i8os7im[10] __attribute__((aligned(1)));
extern const uint8_t gm_c14rqmb7h1u[23] __attribute__((aligned(1)));
extern const uint8_t gm_c159audur3k[18] __attribute__((aligned(1)));
extern const uint8_t gm_c18g9s5k38s[12] __attribute__((aligned(1)));
extern const uint8_t gm_c18ivp1iv44[12] __attribute__((aligned(1)));
extern const uint8_t gm_c19ui46kit7[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1as3kor3pa[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1baacolpvn[22] __attribute__((aligned(1)));
extern const uint8_t gm_c1bbhuai555[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1bcmj9f8tp[11] __attribute__((aligned(1)));
extern const uint8_t gm_c1c6khd6f9i[16] __attribute__((aligned(1)));
extern const uint8_t gm_c1cear9srb3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1eg00ulacp[16] __attribute__((aligned(1)));
extern const uint8_t gm_c1entof7nos[20] __attribute__((aligned(1)));
extern const uint8_t gm_c1eoad251h1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1fsjmbq610[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1hkkbvctvm[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1keu5gcn1a[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1m5jeofbte[16] __attribute__((aligned(1)));
extern const uint8_t gm_c1n1qv5oass[24] __attribute__((aligned(1)));
extern const uint8_t gm_c1nhtbpeiqm[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1ojssses4o[11] __attribute__((aligned(1)));
extern const uint8_t gm_c1qjjoquk5r[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1qnml3sufj[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1ree8982t6[15] __attribute__((aligned(1)));
extern const uint8_t gm_c1s9e13isf8[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1unedu7mai[18] __attribute__((aligned(1)));
extern const uint8_t gm_c1vc6d15as0[15] __attribute__((aligned(1)));
extern const uint8_t gm_c207mmjanh9[7] __attribute__((aligned(1)));
extern const uint8_t gm_c219lo3tbqj[18] __attribute__((aligned(1)));
extern const uint8_t gm_c22q6mf7p4o[18] __attribute__((aligned(1)));
extern const uint8_t gm_c23h0ri4d4a[20] __attribute__((aligned(1)));
extern const uint8_t gm_c23rgfml07j[16] __attribute__((aligned(1)));
extern const uint8_t gm_c24peb9hkig[16] __attribute__((aligned(1)));
extern const uint8_t gm_c24tpa0mbiv[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2826uudqo9[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2af99kf3lg[19] __attribute__((aligned(1)));
extern const uint8_t gm_c2clu5qlo92[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2fgcnnq1bl[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2k1f2jhbqh[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2op939ds8p[12] __attribute__((aligned(1)));
extern const uint8_t gm_c2peh2oai6n[19] __attribute__((aligned(1)));
extern const uint8_t gm_c2sqohgjqnf[12] __attribute__((aligned(1)));
extern const gm_c302jkvduvb_t gm_c302jkvduvb[1] __attribute__((aligned(8)));
extern const uint8_t gm_c30bpngvv1u[10] __attribute__((aligned(1)));
extern const uint8_t gm_c310m7rgmqq[51] __attribute__((aligned(1)));
extern const uint8_t gm_c311b27lqem[5] __attribute__((aligned(1)));
extern const uint8_t gm_c33nl3spb4g[13] __attribute__((aligned(1)));
extern const uint8_t gm_c35cj6dafmd[4] __attribute__((aligned(1)));
extern const uint8_t gm_c35egpeti8t[14] __attribute__((aligned(1)));
extern const uint8_t gm_c35rk221m6f[17] __attribute__((aligned(1)));
extern const uint8_t gm_c378qsc78ck[15] __attribute__((aligned(1)));
extern const uint8_t gm_c38rnp4kme8[12] __attribute__((aligned(1)));
extern const uint8_t gm_c3adj5tplvv[14] __attribute__((aligned(1)));
extern const uint8_t gm_c3ao1begegp[11] __attribute__((aligned(1)));
extern const uint8_t gm_c3b3ntg3563[10] __attribute__((aligned(1)));
extern const uint8_t gm_c3d2pjdf78t[15] __attribute__((aligned(1)));
extern const uint8_t gm_c3ec06486sj[6] __attribute__((aligned(1)));
extern const uint8_t gm_c3g1o957ve5[12] __attribute__((aligned(1)));
extern const uint8_t gm_c3h3s5jkie2[12] __attribute__((aligned(1)));
extern const uint8_t gm_c3hq4ckc7nv[18] __attribute__((aligned(1)));
extern const uint8_t gm_c3i4ea90s0q[16] __attribute__((aligned(1)));
extern const uint8_t gm_c3je9nctmkk[7] __attribute__((aligned(1)));
extern const uint8_t gm_c3jv60b61u0[8] __attribute__((aligned(1)));
extern const uint8_t gm_c3lo4p5g8rf[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3meqk938n6[7] __attribute__((aligned(1)));
extern const uint8_t gm_c3mpknmgmbg[8] __attribute__((aligned(1)));
extern const uint8_t gm_c3nl0itn1o0[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3p21j6ommm[10] __attribute__((aligned(1)));
extern const uint8_t gm_c3r46h2npg4[32] __attribute__((aligned(1)));
extern const uint8_t gm_c3s7gu0b8rg[3] __attribute__((aligned(1)));
extern const uint8_t gm_c43425hq04q[13] __attribute__((aligned(1)));
extern const uint8_t gm_c442kql22cq[12] __attribute__((aligned(1)));
extern const uint8_t gm_c45ehmc57pf[17] __attribute__((aligned(1)));
extern const uint8_t gm_c496fk7uurs[11] __attribute__((aligned(1)));
extern const uint8_t gm_c49a1rseti5[11] __attribute__((aligned(1)));
extern const uint8_t gm_c4bjacgqo1f[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4ce92kg9o5[8] __attribute__((aligned(1)));
extern const uint8_t gm_c4d8h2b82ul[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4defuocam2[1] __attribute__((aligned(8)));
extern const uint8_t gm_c4en2i07i8i[15] __attribute__((aligned(1)));
extern const uint8_t gm_c4f7k827rpn[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4fgrm26frc[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4i9tbq4jp2[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4jhf5b930d[17] __attribute__((aligned(1)));
extern const uint8_t gm_c4kvb24l6bd[15] __attribute__((aligned(1)));
extern const uint8_t gm_c4ovarvfsjc[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4p8dk22qil[7] __attribute__((aligned(1)));
extern const uint8_t gm_c4p90q10ft8[19] __attribute__((aligned(1)));
extern const uint8_t gm_c4sppdgtit8[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4uj2semerk[14] __attribute__((aligned(1)));
extern const uint8_t gm_c504sq5i0he[9] __attribute__((aligned(1)));
extern const uint8_t gm_c509gscpc79[12] __attribute__((aligned(1)));
extern const uint8_t gm_c50hcrjhvep[13] __attribute__((aligned(1)));
extern const uint8_t gm_c50m5mluf6h[16] __attribute__((aligned(1)));
extern const uint8_t gm_c51evv17gqp[13] __attribute__((aligned(1)));
extern const uint8_t gm_c52um7bf20r[23] __attribute__((aligned(1)));
extern const uint8_t gm_c549jcdls48[13] __attribute__((aligned(1)));
extern const uint8_t gm_c54msktltch[10] __attribute__((aligned(1)));
extern const uint8_t gm_c54nit5ukoe[12] __attribute__((aligned(1)));
extern const uint8_t gm_c552ghmnbid[14] __attribute__((aligned(1)));
extern const uint8_t gm_c57fb6iijd8[10] __attribute__((aligned(1)));
extern const uint8_t gm_c5h89pagcf8[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5h8hub75f0[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5itek6vv3h[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5n3ibcp7dq[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5ne1qdi7p7[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5plf4d35dk[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5uac5io1qa[17] __attribute__((aligned(1)));
extern const uint8_t gm_c5vuml78l75[16] __attribute__((aligned(1)));
extern const uint8_t gm_c61q4712rar[11] __attribute__((aligned(1)));
extern const uint8_t gm_c643lc4i617[12] __attribute__((aligned(1)));
extern const uint8_t gm_c64lma3f0q6[12] __attribute__((aligned(1)));
extern const uint8_t gm_c65pvc2h2tk[15] __attribute__((aligned(1)));
extern const uint8_t gm_c66232j4h9h[8] __attribute__((aligned(1)));
extern const uint8_t gm_c68kng0dmc9[4] __attribute__((aligned(1)));
extern const uint8_t gm_c698icrakbf[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6b9kh1rtk6[8] __attribute__((aligned(1)));
extern const uint8_t gm_c6bnchvcedv[17] __attribute__((aligned(1)));
extern const uint8_t gm_c6dpeg7c7pn[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6ei0cmqaav[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6f54c4p78q[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6fhhr9vfkh[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6fnt0nq7td[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6g488uqdlc[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6hh6f4o5ir[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6iptqebh84[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6j8058db1d[13] __attribute__((aligned(1)));
extern const uint8_t gm_c6k3co830ua[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6k3g40jj8l[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6lh71fodlc[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6m08ftea2t[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6np4dlah93[9] __attribute__((aligned(1)));
extern const uint8_t gm_c6o29kcs4ss[13] __attribute__((aligned(1)));
extern const uint8_t gm_c6o9ruov6h5[8] __attribute__((aligned(1)));
extern const uint8_t gm_c6p5vtbuo7t[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6pvp49s3m1[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6qafc03bfj[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6rmt82u91u[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6s67f069bl[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6scnqa687u[8] __attribute__((aligned(1)));
extern const uint8_t gm_c6tg20aq612[22] __attribute__((aligned(1)));
extern const uint8_t gm_c6tvm32g8m7[18] __attribute__((aligned(1)));
extern const uint8_t gm_c6vms2to55l[18] __attribute__((aligned(1)));
extern const uint8_t gm_c70orojok3s[11] __attribute__((aligned(1)));
extern const uint8_t gm_c71uhsb3ct4[15] __attribute__((aligned(1)));
extern const uint8_t gm_c724iu5qj0d[13] __attribute__((aligned(1)));
extern const uint8_t gm_c725uahf8up[14] __attribute__((aligned(1)));
extern const uint8_t gm_c745oh78qo8[10] __attribute__((aligned(1)));
extern const uint8_t gm_c75hes8tdud[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7fk7mfqta9[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7gukvo7rv6[19] __attribute__((aligned(1)));
extern const uint8_t gm_c7h6v43v1hj[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7iven9h5qt[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7ltnjoj7h0[12] __attribute__((aligned(1)));
extern const uint8_t gm_c7m2l6e7sii[22] __attribute__((aligned(1)));
extern const uint8_t gm_c7m7pjqach2[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7oshg6bkmd[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7sdi0gm4a8[11] __attribute__((aligned(1)));
extern const uint8_t gm_c7t1lf9pblu[17] __attribute__((aligned(1)));
extern const uint8_t gm_c7t1mfiva6t[15] __attribute__((aligned(1)));
extern const uint8_t gm_c7ujc81tb8d[14] __attribute__((aligned(1)));
extern const uint8_t gm_c7uv1c2frp6[7] __attribute__((aligned(1)));
extern const uint8_t gm_c81lfbllrkh[12] __attribute__((aligned(1)));
extern const uint8_t gm_c826abq392m[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8307f3kuo0[12] __attribute__((aligned(1)));
extern const uint8_t gm_c84rngddst7[13] __attribute__((aligned(1)));
extern const uint8_t gm_c88bn941e5u[16] __attribute__((aligned(1)));
extern const uint8_t gm_c8909h20sm5[12] __attribute__((aligned(1)));
extern const uint8_t gm_c8a5rud5775[3] __attribute__((aligned(1)));
extern const uint8_t gm_c8bp69sl0a3[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8dcnhcsmsl[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8e2kdrm51p[9] __attribute__((aligned(1)));
extern const uint8_t gm_c8ig4llkt6o[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8jmko9j978[21] __attribute__((aligned(1)));
extern const uint8_t gm_c8kpafifgu4[9] __attribute__((aligned(1)));
extern const uint8_t gm_c8n9b71tnkk[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8oe8vlj4ke[24] __attribute__((aligned(1)));
extern const uint8_t gm_c8p7g5lnmfi[9] __attribute__((aligned(1)));
extern const uint8_t gm_c8rjrj2vn2v[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8rolehqdlo[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8s6pvak3q8[12] __attribute__((aligned(1)));
extern const uint8_t gm_c8s6v44leee[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8uo15gmu2m[12] __attribute__((aligned(1)));
extern const uint8_t gm_c903qc3thu8[19] __attribute__((aligned(1)));
extern const uint8_t gm_c90o7l8r4tl[22] __attribute__((aligned(1)));
extern const uint8_t gm_c915b92mhbu[17] __attribute__((aligned(1)));
extern const uint8_t gm_c91cd7lu02a[10] __attribute__((aligned(1)));
extern const uint8_t gm_c92tnhoa5ol[23] __attribute__((aligned(1)));
extern const uint8_t gm_c9325bg5d5n[20] __attribute__((aligned(1)));
extern const uint8_t gm_c941hmri2et[12] __attribute__((aligned(1)));
extern const uint8_t gm_c974hu6vu6h[11] __attribute__((aligned(1)));
extern const uint8_t gm_c976g7lfbn1[13] __attribute__((aligned(1)));
extern const uint8_t gm_c97ddtbimgk[20] __attribute__((aligned(1)));
extern const uint8_t gm_c97e91sa19p[18] __attribute__((aligned(1)));
extern const uint8_t gm_c98kbje3nof[13] __attribute__((aligned(1)));
extern const uint8_t gm_c98oav4ivsp[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9agl51horb[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9c6qa3epb5[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9ckir401rl[6] __attribute__((aligned(1)));
extern const uint8_t gm_c9duhm3iveh[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9ish569viu[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9ivqlrdgh5[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9j8f2tu59j[22] __attribute__((aligned(1)));
extern const uint8_t gm_c9kri8ln3hm[21] __attribute__((aligned(1)));
extern const uint8_t gm_c9pp3bkvvr9[16] __attribute__((aligned(1)));
extern const uint8_t gm_c9rboihikeg[6] __attribute__((aligned(1)));
extern const uint8_t gm_c9rethb3j04[8] __attribute__((aligned(1)));
extern const uint8_t gm_c9rkig62cpc[30] __attribute__((aligned(1)));
extern const uint8_t gm_c9s1bhtkua2[18] __attribute__((aligned(1)));
extern const uint8_t gm_c9s9buvte9a[9] __attribute__((aligned(1)));
extern const uint8_t gm_c9tbf5kn6tl[9] __attribute__((aligned(1)));
extern const uint8_t gm_c9tvne3js0e[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9u5j0crndk[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9vs9vsb4ar[6] __attribute__((aligned(1)));
extern const uint8_t gm_ca0nnmn4gmf[12] __attribute__((aligned(1)));
extern const uint8_t gm_ca17ie33vf7[13] __attribute__((aligned(1)));
extern const uint8_t gm_ca1pm502jeg[18] __attribute__((aligned(1)));
extern const uint8_t gm_ca5ign4gosf[13] __attribute__((aligned(1)));
extern const uint8_t gm_ca670t619tg_5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cab7j216uqg[12] __attribute__((aligned(1)));
extern const uint8_t gm_cae81068eao[8] __attribute__((aligned(1)));
extern const uint8_t gm_cafiept91k7[10] __attribute__((aligned(1)));
extern const uint8_t gm_cafpa6v60hj[10] __attribute__((aligned(1)));
extern const uint8_t gm_cah8qm28s5k[11] __attribute__((aligned(1)));
extern const uint8_t gm_caip1m9o9dh[14] __attribute__((aligned(1)));
extern const uint8_t gm_caiqsa3gdof[7] __attribute__((aligned(1)));
extern const uint8_t gm_caj06vdosml[11] __attribute__((aligned(1)));
extern const uint8_t gm_cakc79h4gvf[20] __attribute__((aligned(1)));
extern const uint8_t gm_cakvefjou27[13] __attribute__((aligned(1)));
extern const uint8_t gm_cam4dn6da2t[22] __attribute__((aligned(1)));
extern const uint8_t gm_camiggm5l2j[9] __attribute__((aligned(1)));
extern const uint8_t gm_can8b2cka31[21] __attribute__((aligned(1)));
extern const uint8_t gm_caoirg8eval[11] __attribute__((aligned(1)));
extern const uint8_t gm_cap3hkkh5ci[20] __attribute__((aligned(1)));
extern const uint8_t gm_capce5uk8b6[15] __attribute__((aligned(1)));
extern const uint8_t gm_caqh3u0blfn[16] __attribute__((aligned(1)));
extern const uint8_t gm_car61cv9dbf[4] __attribute__((aligned(1)));
extern const uint8_t gm_car6pmu61io[16] __attribute__((aligned(1)));
extern const uint8_t gm_casg0oifq3c[11] __attribute__((aligned(1)));
extern const uint8_t gm_casjntjd78v[12] __attribute__((aligned(1)));
extern const uint8_t gm_cat8jo2c1dm[14] __attribute__((aligned(1)));
extern const uint8_t gm_catjvo923mb[18] __attribute__((aligned(1)));
extern const uint8_t gm_cau3m72ck7n[12] __attribute__((aligned(1)));
extern const uint8_t gm_cavc0ou64uv[19] __attribute__((aligned(1)));
extern const uint8_t gm_cavsou3kqt1[18] __attribute__((aligned(1)));
extern const uint8_t gm_cb03v7i8scc[8] __attribute__((aligned(1)));
extern const uint8_t gm_cb0n6fqsrb3[24] __attribute__((aligned(1)));
extern const uint8_t gm_cb1eaa43mol[1] __attribute__((aligned(1)));
extern const uint8_t gm_cb1viblm2cm[7] __attribute__((aligned(1)));
extern const uint8_t gm_cb4jrc9plkq[19] __attribute__((aligned(1)));
extern const uint8_t gm_cb5pfr7vo7k[12] __attribute__((aligned(1)));
extern const uint8_t gm_cba1ogs8rpr[7] __attribute__((aligned(1)));
extern const uint8_t gm_cba3jrqnjfl[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbc0hf8nsck[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbc9qpsekjo[7] __attribute__((aligned(1)));
extern const uint8_t gm_cbcl8p7hoh9[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbdakjfh6sd[15] __attribute__((aligned(1)));
extern const uint8_t gm_cbelnljcumt[7] __attribute__((aligned(1)));
extern const uint8_t gm_cbfi5gjqjer[16] __attribute__((aligned(1)));
extern const uint8_t gm_cbgnbgebv6g[8] __attribute__((aligned(1)));
extern const uint8_t gm_cbgocko17bu[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbjp84sumfs[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbk7fb0v4v2[9] __attribute__((aligned(1)));
extern const uint8_t gm_cbl5sc9878f[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbnmddokmnh[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbo8f9gb25l[15] __attribute__((aligned(1)));
extern const uint8_t gm_cbpar63houn[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbqc8ovk0vh[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbqut6augik[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbr6nfilhfs[8] __attribute__((aligned(1)));
extern const uint8_t gm_cbs3m8uig2i[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbtfdqchrtm[10] __attribute__((aligned(1)));
extern const uint8_t gm_cc2uavlfe5j[14] __attribute__((aligned(1)));
extern const uint8_t gm_cc3iks1lr9m[15] __attribute__((aligned(1)));
extern const uint8_t gm_cc3lrjov1g0[19] __attribute__((aligned(1)));
extern const uint8_t gm_cc4khc2rmpn[24] __attribute__((aligned(1)));
extern const uint8_t gm_cc9ci8f10tg[14] __attribute__((aligned(1)));
extern const uint8_t gm_ccb0ck521b8[13] __attribute__((aligned(1)));
extern const uint8_t gm_cci5gftrcgl[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccjo505203v[14] __attribute__((aligned(1)));
extern const uint8_t gm_cck3vc149v3[15] __attribute__((aligned(1)));
extern const uint8_t gm_cck69ta25n1[5] __attribute__((aligned(1)));
extern const uint8_t gm_cckkk9i604p[11] __attribute__((aligned(1)));
extern const uint8_t gm_cclbiqneun3[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccliptj8gld[6] __attribute__((aligned(1)));
extern const uint8_t gm_cclj1pndajq[11] __attribute__((aligned(1)));
extern const uint8_t gm_ccm2nql8t0s[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccnc3pvaotk[17] __attribute__((aligned(1)));
extern const uint8_t gm_ccpavf5oo2l[11] __attribute__((aligned(1)));
extern const uint8_t gm_ccpsd5gpvd8[15] __attribute__((aligned(1)));
extern const uint8_t gm_ccr322vs6v8[10] __attribute__((aligned(1)));
extern const uint8_t gm_ccre7kpappa[23] __attribute__((aligned(1)));
extern const uint8_t gm_ccu1qivv473[15] __attribute__((aligned(1)));
extern const uint8_t gm_ccvnkvpsr0h[21] __attribute__((aligned(1)));
extern const uint8_t gm_ccvq3binqrd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cd2cqltgnuk[13] __attribute__((aligned(1)));
extern const uint8_t gm_cd2o7e5h220[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd30bp52p78[11] __attribute__((aligned(1)));
extern const uint8_t gm_cd3asp9tet0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cd3gtt0b0mo[9] __attribute__((aligned(1)));
extern const uint8_t gm_cd42bnvdk3m[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd486pgpfc0[14] __attribute__((aligned(1)));
extern const uint8_t gm_cd82tt6ssev[2] __attribute__((aligned(1)));
extern const uint8_t gm_cd8be02eak2[23] __attribute__((aligned(1)));
extern const uint8_t gm_cd9fv8h5o7e[13] __attribute__((aligned(1)));
extern const uint8_t gm_cda87ofb37h[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdbvv7dbe2p[12] __attribute__((aligned(1)));
extern const uint8_t gm_cdf7lck9qns[5] __attribute__((aligned(1)));
extern const uint8_t gm_cdfbeebsfpe[8] __attribute__((aligned(1)));
extern const uint8_t gm_cdlidqfl7id[18] __attribute__((aligned(1)));
extern const uint8_t gm_cdr8148n2gk[19] __attribute__((aligned(1)));
extern const uint8_t gm_cdrhbmd9op5[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdtkluc7a3s[14] __attribute__((aligned(1)));
extern const uint8_t gm_cdu9p2kie9c[17] __attribute__((aligned(1)));
extern const uint8_t gm_cdus14d5sjh[12] __attribute__((aligned(1)));
extern const gm_cduv4b53gs5_t gm_cduv4b53gs5[1] __attribute__((aligned(8)));
extern const uint8_t gm_ce1aejtffd8[10] __attribute__((aligned(1)));
extern const uint8_t gm_ce1ui62fnao[14] __attribute__((aligned(1)));
extern const uint8_t gm_ce25dls3u3j[15] __attribute__((aligned(1)));
extern const uint8_t gm_ce521kfovcl[6] __attribute__((aligned(1)));
extern const uint8_t gm_ce539v4ug9j[16] __attribute__((aligned(1)));
extern const uint8_t gm_ce60a0uriev[4] __attribute__((aligned(1)));
extern const uint8_t gm_cea6pgnr9af[14] __attribute__((aligned(1)));
extern const uint8_t gm_ceangd4rjng[7] __attribute__((aligned(1)));
extern const uint8_t gm_cee6alni84n[22] __attribute__((aligned(1)));
extern const uint8_t gm_cef4glles0u[21] __attribute__((aligned(1)));
extern const uint8_t gm_cehc7j9vb7d[16] __attribute__((aligned(1)));
extern const uint8_t gm_ceinhf8vokj[17] __attribute__((aligned(1)));
extern const uint8_t gm_cekab4jpsrf[12] __attribute__((aligned(1)));
extern const uint8_t gm_cektk0nft5d[16] __attribute__((aligned(1)));
extern const uint8_t gm_celgptik2ns[17] __attribute__((aligned(1)));
extern const uint8_t gm_celndhiftq4[7] __attribute__((aligned(1)));
extern const uint8_t gm_cem48kcc3p0[18] __attribute__((aligned(1)));
extern const uint8_t gm_cen32tsjhkp[11] __attribute__((aligned(1)));
extern const uint8_t gm_centbr35b1a[13] __attribute__((aligned(1)));
extern const uint8_t gm_ceo0uusll90[9] __attribute__((aligned(1)));
extern const uint8_t gm_ceoo108vci2[13] __attribute__((aligned(1)));
extern const uint8_t gm_cesmmd5g0rf[12] __attribute__((aligned(1)));
extern const uint8_t gm_ceu749vsqmo[17] __attribute__((aligned(1)));
extern const uint8_t gm_cev9su4uo9s[24] __attribute__((aligned(1)));
extern const uint8_t gm_cevul129rob[10] __attribute__((aligned(1)));
extern const uint8_t gm_cf1flq1r1lc[11] __attribute__((aligned(1)));
extern const uint8_t gm_cf2a3coolrn[17] __attribute__((aligned(1)));
extern const uint8_t gm_cf2nr09sdbe[18] __attribute__((aligned(1)));
extern const uint8_t gm_cf3ro18j6ea[14] __attribute__((aligned(1)));
extern const uint8_t gm_cf42ocq6j1u[13] __attribute__((aligned(1)));
extern const uint8_t gm_cf71m93allv[3] __attribute__((aligned(1)));
extern const uint8_t gm_cf77agrbbv5[15] __attribute__((aligned(1)));
extern const uint8_t gm_cf7bbg3kchd[14] __attribute__((aligned(1)));
extern const uint8_t gm_cf8hev91dkj[13] __attribute__((aligned(1)));
extern const uint8_t gm_cf8hh697blu[15] __attribute__((aligned(1)));
extern const uint8_t gm_cfa4jh178ij[16] __attribute__((aligned(1)));
extern const gm_cfa8lmn3344_t gm_cfa8lmn3344[1] __attribute__((aligned(8)));
extern const gm_cfcggcra0bi_t gm_cfcggcra0bi[1] __attribute__((aligned(8)));
extern const uint8_t gm_cfdfekjhhj7[9] __attribute__((aligned(1)));
extern const uint8_t gm_cfdpblf0a9k[5] __attribute__((aligned(1)));
extern const uint8_t gm_cff7ntdcqgv[17] __attribute__((aligned(1)));
extern const uint8_t gm_cffai9kmmb2[17] __attribute__((aligned(1)));
extern const uint8_t gm_cfgpouj1tf2[7] __attribute__((aligned(1)));
extern const uint8_t gm_cfhacae4gnd[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfj2cvp0vvo[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfj50dv5mrf[11] __attribute__((aligned(1)));
extern const uint8_t gm_cfkvp0b3crk[13] __attribute__((aligned(1)));
extern const uint8_t gm_cfn3abpf96o[10] __attribute__((aligned(1)));
extern const uint8_t gm_cfpch6sscl6[20] __attribute__((aligned(1)));
extern const uint8_t gm_cfrol5ts00d[9] __attribute__((aligned(1)));
extern const uint8_t gm_cfttcejpcms[16] __attribute__((aligned(1)));
extern const uint8_t gm_cg0jqpbrhpd[7] __attribute__((aligned(1)));
extern const uint8_t gm_cg17gr1737i[14] __attribute__((aligned(1)));
extern const uint8_t gm_cg1bk13pikr[12] __attribute__((aligned(1)));
extern const uint8_t gm_cg3ehbi4p0a[10] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_4[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_7[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg6nbhmradv[6] __attribute__((aligned(1)));
extern const uint8_t gm_cgaq52je0ms[6] __attribute__((aligned(1)));
extern const uint8_t gm_cgblqgse81h[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgbunlq9gnq[9] __attribute__((aligned(1)));
extern const uint8_t gm_cgc9hr1021o[10] __attribute__((aligned(1)));
extern const uint8_t gm_cgg4r2pqkb4[15] __attribute__((aligned(1)));
extern const uint8_t gm_cgg4vrclotn[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgg79ol1j4t[11] __attribute__((aligned(1)));
extern const uint8_t gm_cgiip34f79a[7] __attribute__((aligned(1)));
extern const uint8_t gm_cgjmfvu6d81[19] __attribute__((aligned(1)));
extern const uint8_t gm_cgjufk6qvlt[10] __attribute__((aligned(1)));
extern const uint8_t gm_cgl3c0oijit[15] __attribute__((aligned(1)));
extern const uint8_t gm_cgmilaffern[15] __attribute__((aligned(1)));
extern const uint8_t gm_cgmthqm4k28[4] __attribute__((aligned(1)));
extern const uint8_t gm_cgn29r9e0i5[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgoj4ekd4vv[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgqsormmsi7[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgulv3d2peg[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch01hdtnibn[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch0hnmqjs73[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch2vbddf1s9[11] __attribute__((aligned(1)));
extern const uint8_t gm_ch38dvsmb1j[15] __attribute__((aligned(1)));
extern const uint8_t gm_ch3mfoueubj[14] __attribute__((aligned(1)));
extern const uint8_t gm_ch5ml6cehoi[7] __attribute__((aligned(1)));
extern const uint8_t gm_ch5u9frk98n[15] __attribute__((aligned(1)));
extern const uint8_t gm_ch6cdlub6cm[12] __attribute__((aligned(1)));
extern const uint8_t gm_ch8vssm8l18[20] __attribute__((aligned(1)));
extern const uint8_t gm_ch9nnksv216[14] __attribute__((aligned(1)));
extern const uint8_t gm_chaq9rl4vvu[13] __attribute__((aligned(1)));
extern const uint8_t gm_chbane1o8jk[16] __attribute__((aligned(1)));
extern const uint8_t gm_chcnf2m1779[14] __attribute__((aligned(1)));
extern const uint8_t gm_chdj7aot6pk[12] __attribute__((aligned(1)));
extern const uint8_t gm_cheo57u0oc5[14] __attribute__((aligned(1)));
extern const uint8_t gm_chf21jf6dpj[15] __attribute__((aligned(1)));
extern const uint8_t gm_chf3gnfnr6i[11] __attribute__((aligned(1)));
extern const uint8_t gm_chfnkbnjifj[11] __attribute__((aligned(1)));
extern const uint8_t gm_chgvt0rsds1[13] __attribute__((aligned(1)));
extern const uint8_t gm_chifcrrtlq6[12] __attribute__((aligned(1)));
extern const uint8_t gm_chkob26flgg[9] __attribute__((aligned(1)));
extern const uint8_t gm_chkviv7pvtm[20] __attribute__((aligned(1)));
extern const uint8_t gm_chltlcpk195[16] __attribute__((aligned(1)));
extern const uint8_t gm_chp1pf9m1te[10] __attribute__((aligned(1)));
extern const uint8_t gm_chpfct4scqa[14] __attribute__((aligned(1)));
extern const uint8_t gm_chrfredpb1r[15] __attribute__((aligned(1)));
extern const uint8_t gm_chrou4n2h7e[9] __attribute__((aligned(1)));
extern const uint8_t gm_chrsbui3cm4[15] __attribute__((aligned(1)));
extern const uint8_t gm_chs9trk7bhu[16] __attribute__((aligned(1)));
extern const uint8_t gm_chss7d00h34[12] __attribute__((aligned(1)));
extern const uint8_t gm_chu416voice[17] __attribute__((aligned(1)));
extern const uint8_t gm_chu6kqk7n7m[3] __attribute__((aligned(1)));
extern const uint8_t gm_chuqsds0iik[10] __attribute__((aligned(1)));
extern const uint8_t gm_chvlblunanh[17] __attribute__((aligned(1)));
extern const uint8_t gm_ci0i5rolqsi[21] __attribute__((aligned(1)));
extern const uint8_t gm_ci137aitpdm[12] __attribute__((aligned(1)));
extern const uint8_t gm_ci23qn090f6[17] __attribute__((aligned(1)));
extern const uint8_t gm_ci4mlhrv2d6[14] __attribute__((aligned(1)));
extern const uint8_t gm_ci4pkcd01ki[3] __attribute__((aligned(1)));
extern const uint8_t gm_ci5hcnro6qq[14] __attribute__((aligned(1)));
extern const uint8_t gm_ci6o7j2rlpi[15] __attribute__((aligned(1)));
extern const uint8_t gm_cialmrfrt6v[18] __attribute__((aligned(1)));
extern const uint8_t gm_cibj93j92q4[17] __attribute__((aligned(1)));
extern const uint8_t gm_cibude7cge7[14] __attribute__((aligned(1)));
extern const uint8_t gm_cic57t7f37l[12] __attribute__((aligned(1)));
extern const uint8_t gm_cie3tijdid4[10] __attribute__((aligned(1)));
extern const uint8_t gm_ciealuinobm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cif30m7e0qt[15] __attribute__((aligned(1)));
extern const uint8_t gm_cigsa4p76q6[11] __attribute__((aligned(1)));
extern const uint8_t gm_cii42ilqnuf[14] __attribute__((aligned(1)));
extern const uint8_t gm_cii46np4h0j[14] __attribute__((aligned(1)));
extern const uint8_t gm_ciitem1cqb6[23] __attribute__((aligned(1)));
extern const uint8_t gm_cilc7k88kp5[11] __attribute__((aligned(1)));
extern const uint8_t gm_cim1lkek593[7] __attribute__((aligned(1)));
extern const uint8_t gm_cim6akdsa7q[12] __attribute__((aligned(1)));
extern const uint8_t gm_cio5h1iu38v[17] __attribute__((aligned(1)));
extern const uint8_t gm_cioackfqm3q[13] __attribute__((aligned(1)));
extern const uint8_t gm_cipg047keqq[15] __attribute__((aligned(1)));
extern const uint8_t gm_ciqq2nkq42n[12] __attribute__((aligned(1)));
extern const uint8_t gm_cisiddghpl6[12] __attribute__((aligned(1)));
extern const uint8_t gm_ciskkcj7pf5[18] __attribute__((aligned(1)));
extern const uint8_t gm_cithjtu056p[7] __attribute__((aligned(1)));
extern const uint8_t gm_citk5edkcqp[14] __attribute__((aligned(1)));
extern const uint8_t gm_ciu7fnhh7eo[14] __attribute__((aligned(1)));
extern const uint8_t gm_ciuibkufnof[18] __attribute__((aligned(1)));
extern const uint8_t gm_civt13vnv9n[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj0misocctt[13] __attribute__((aligned(1)));
extern const uint8_t gm_cj46m75hlsi[15] __attribute__((aligned(1)));
extern const uint8_t gm_cj4shsjdj22[16] __attribute__((aligned(1)));
extern const uint8_t gm_cj8gnuavshp[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj8mioqg6ek[16] __attribute__((aligned(1)));
extern const uint8_t gm_cj9cron189q[9] __attribute__((aligned(1)));
extern const uint8_t gm_cj9lcjd66am[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjau0k9jnb9[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjegotc01ak[6] __attribute__((aligned(1)));
extern const uint8_t gm_cjfbjq1704v[15] __attribute__((aligned(1)));
extern const uint8_t gm_cjggf1ojkl0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjipe3onep2[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjl0se721rv[14] __attribute__((aligned(1)));
extern const uint8_t gm_cjlachn9fir[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjpeg2ffa5r[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjq42j6t7qk[14] __attribute__((aligned(1)));
extern const uint8_t gm_cjqd5jmi3j0[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjsfg39fmbq[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjut1evranu[9] __attribute__((aligned(1)));
extern const uint8_t gm_cjvp6fhb4up[11] __attribute__((aligned(1)));
extern const uint8_t gm_ck0equ0fbj9[17] __attribute__((aligned(1)));
extern const uint8_t gm_ck1elso50jm[12] __attribute__((aligned(1)));
extern const uint8_t gm_ck3ktkeqhhq[10] __attribute__((aligned(1)));
extern const uint8_t gm_ck4017l11v7[10] __attribute__((aligned(1)));
extern const uint8_t gm_ck6qp9ff2ql[12] __attribute__((aligned(1)));
extern const uint8_t gm_ckcutgns62h[10] __attribute__((aligned(1)));
extern const uint8_t gm_ckdd232tjfg[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckdj3okpgj9[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckefg6mu4eh[3] __attribute__((aligned(1)));
extern const uint8_t gm_ckf6dv8he27[19] __attribute__((aligned(1)));
extern const uint8_t gm_ckfl9pu50jq[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckflt900gv6[19] __attribute__((aligned(1)));
extern const uint8_t gm_ckg27k8f7eg[17] __attribute__((aligned(1)));
extern const uint8_t gm_ckglcrlca0g[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckgnslaqhli[7] __attribute__((aligned(1)));
extern const uint8_t gm_ckh0dpcur7l[16] __attribute__((aligned(1)));
extern const uint8_t gm_ckh7ugkb1pj[8] __attribute__((aligned(1)));
extern const uint8_t gm_ckjd5mjkc1i[16] __attribute__((aligned(1)));
extern const uint8_t gm_cklbauaadar[20] __attribute__((aligned(1)));
extern const uint8_t gm_ckmgdap0vo4[11] __attribute__((aligned(1)));
extern const uint8_t gm_ckonkl2g8hd[12] __attribute__((aligned(1)));
extern const uint8_t gm_ckrfej71a5k[18] __attribute__((aligned(1)));
extern const uint8_t gm_ckv4b3b2vir[10] __attribute__((aligned(1)));
extern const uint8_t gm_ckvaetmllof[9] __attribute__((aligned(1)));
extern const uint8_t gm_cl068ilmmnn[12] __attribute__((aligned(1)));
extern const uint8_t gm_cl1679u3lhc[21] __attribute__((aligned(1)));
extern const uint8_t gm_cl30u28dqtc[17] __attribute__((aligned(1)));
extern const uint8_t gm_cl3emhjna2g[14] __attribute__((aligned(1)));
extern const uint8_t gm_cl5au21fao6[6] __attribute__((aligned(1)));
extern const uint8_t gm_cl6i2qqkvkp[17] __attribute__((aligned(1)));
extern const uint8_t gm_cla8qo6m2uf[24] __attribute__((aligned(1)));
extern const uint8_t gm_clajeg2tbal[10] __attribute__((aligned(1)));
extern const uint8_t gm_clcmnb0pep6[14] __attribute__((aligned(1)));
extern const uint8_t gm_clcpmme523s[16] __attribute__((aligned(1)));
extern const uint8_t gm_clctsq6t8jt[10] __attribute__((aligned(1)));
extern const uint8_t gm_cldhpk3upuk[18] __attribute__((aligned(1)));
extern const uint8_t gm_cle7g63o1g6[11] __attribute__((aligned(1)));
extern const uint8_t gm_cleadmcco60[13] __attribute__((aligned(1)));
extern const uint8_t gm_cleg9ubsf9f[11] __attribute__((aligned(1)));
extern const uint8_t gm_clgca1ft5dt[18] __attribute__((aligned(1)));
extern const uint8_t gm_clgtg0b46eh[15] __attribute__((aligned(1)));
extern const uint8_t gm_clk3e7btkvs[11] __attribute__((aligned(1)));
extern const uint8_t gm_clljj6h6pa8[14] __attribute__((aligned(1)));
extern const uint8_t gm_clpf1aqtirk[8] __attribute__((aligned(1)));
extern const uint8_t gm_clq0dokb71c[10] __attribute__((aligned(1)));
extern const uint8_t gm_clqtohp2237[9] __attribute__((aligned(1)));
extern const uint8_t gm_clt134cbr3t[11] __attribute__((aligned(1)));
extern const uint8_t gm_clui7cdnq31[101] __attribute__((aligned(1)));
extern const uint8_t gm_clv2muc0ju6[16] __attribute__((aligned(1)));
extern const gm_clvcgmt0dqr_t gm_clvcgmt0dqr[1] __attribute__((aligned(8)));
extern const uint8_t gm_cm0cjka0fpf[11] __attribute__((aligned(1)));
extern const uint8_t gm_cm0pg204poc[15] __attribute__((aligned(1)));
extern const uint8_t gm_cm14pfmei1c[11] __attribute__((aligned(1)));
extern const uint8_t gm_cm1tq5o87bt[18] __attribute__((aligned(1)));
extern const uint8_t gm_cm72c7depso[13] __attribute__((aligned(1)));
extern const uint8_t gm_cm9ldriiuh3[17] __attribute__((aligned(1)));
extern const uint8_t gm_cmeuesugllm[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmi95tvdqpf[11] __attribute__((aligned(1)));
extern const uint8_t gm_cmjb6ei0gvr[10] __attribute__((aligned(1)));
extern const uint8_t gm_cml0aj2hi94[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmlbdu53mlm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmm97l4mbhh[13] __attribute__((aligned(1)));
extern const uint8_t gm_cmmq284mvbk[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmnvl4hv2j1[22] __attribute__((aligned(1)));
extern const uint8_t gm_cmr2u0aq0b8[20] __attribute__((aligned(1)));
extern const uint8_t gm_cms0cf6gp3l[11] __attribute__((aligned(1)));
extern const uint8_t gm_cmur17igjml[14] __attribute__((aligned(1)));
extern const uint8_t gm_cmvmgku75da[14] __attribute__((aligned(1)));
extern const uint8_t gm_cn06daji9bi[9] __attribute__((aligned(1)));
extern const uint8_t gm_cn0lnoc9pj9[16] __attribute__((aligned(1)));
extern const uint8_t gm_cn2coo1ofi9[11] __attribute__((aligned(1)));
extern const uint8_t gm_cn5o874ur98[12] __attribute__((aligned(1)));
extern const uint8_t gm_cna7sih2sb1[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnbasrptv55[13] __attribute__((aligned(1)));
extern const uint8_t gm_cnbko06jh1o[16] __attribute__((aligned(1)));
extern const uint8_t gm_cnhtul2t1r2[10] __attribute__((aligned(1)));
extern const uint8_t gm_cni3mv6q6ld[18] __attribute__((aligned(1)));
extern const uint8_t gm_cniq4qinavc[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnk4e6lu5qt[9] __attribute__((aligned(1)));
extern const uint8_t gm_cnmo8i5aa90[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnogs6l8tt8[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnpg2ooj43q[10] __attribute__((aligned(1)));
extern const uint8_t gm_cnqphogakhe[12] __attribute__((aligned(1)));
extern const uint8_t gm_cntbbgg0ksv[5] __attribute__((aligned(1)));
extern const uint8_t gm_cnth7sosn9j[16] __attribute__((aligned(1)));
extern const uint8_t gm_cnvn9e61625[15] __attribute__((aligned(1)));
extern const uint8_t gm_co1fo57jrr1[18] __attribute__((aligned(1)));
extern const uint8_t gm_co3n6h3m6ee[10] __attribute__((aligned(1)));
extern const uint8_t gm_co3sbog0tmh[8] __attribute__((aligned(1)));
extern const uint8_t gm_co5hhpf92v7[7] __attribute__((aligned(1)));
extern const uint8_t gm_co76j4i0n2u[13] __attribute__((aligned(1)));
extern const uint8_t gm_co7hpqta7c0[9] __attribute__((aligned(1)));
extern const uint8_t gm_co83cau8vc1[10] __attribute__((aligned(1)));
extern const uint8_t gm_coa9v4qhj2e[7] __attribute__((aligned(1)));
extern const uint8_t gm_cobmatgahr2[12] __attribute__((aligned(1)));
extern const uint8_t gm_coc7krmkcen[9] __attribute__((aligned(1)));
extern const uint8_t gm_coh1e7e89dm[18] __attribute__((aligned(1)));
extern const uint8_t gm_cohdh1bf7sn[14] __attribute__((aligned(1)));
extern const uint8_t gm_cohiu0r57ve[14] __attribute__((aligned(1)));
extern const uint8_t gm_cokt7vd3hp0[16] __attribute__((aligned(1)));
extern const uint8_t gm_coobb7mgu3c[11] __attribute__((aligned(1)));
extern const uint8_t gm_coq6u2k8j1i[10] __attribute__((aligned(1)));
extern const uint8_t gm_coriqdvruni[17] __attribute__((aligned(1)));
extern const uint8_t gm_cos1udeokrj[18] __attribute__((aligned(1)));
extern const uint8_t gm_cos9sb6a9lb[23] __attribute__((aligned(1)));
extern const uint8_t gm_cotmbracj2d[9] __attribute__((aligned(1)));
extern const uint8_t gm_coulhkfdrsi[19] __attribute__((aligned(1)));
extern const uint8_t gm_cov4nkdc3a1[7] __attribute__((aligned(1)));
extern const uint8_t gm_cov7oqmmod0[15] __attribute__((aligned(1)));
extern const uint8_t gm_cov9l86na53[13] __attribute__((aligned(1)));
extern const uint8_t gm_covf22d3oui[18] __attribute__((aligned(1)));
extern const uint8_t gm_cp014tljtdr[16] __attribute__((aligned(1)));
extern const uint8_t gm_cp0p4coohv4[11] __attribute__((aligned(1)));
extern const uint8_t gm_cp23l1cij8b[16] __attribute__((aligned(1)));
extern const uint8_t gm_cp32j5neo11[14] __attribute__((aligned(1)));
extern const uint8_t gm_cp35mgmo7du[10] __attribute__((aligned(1)));
extern const uint8_t gm_cp4p0akbgnm[12] __attribute__((aligned(1)));
extern const uint8_t gm_cp7cfdkotlv[11] __attribute__((aligned(1)));
extern const uint8_t gm_cp7s6okj1qg[10] __attribute__((aligned(1)));
extern const uint8_t gm_cp9e952mqih[11] __attribute__((aligned(1)));
extern const uint8_t gm_cpc2t1ecltu[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpdb77s5j2v[15] __attribute__((aligned(1)));
extern const uint8_t gm_cpeh52lo85r[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpeph8gngs4[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpfj0htgo96[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpgkpi0f3n0[21] __attribute__((aligned(1)));
extern const uint8_t gm_cpkji1lonh8[15] __attribute__((aligned(1)));
extern const uint8_t gm_cplltn1q5sl[8] __attribute__((aligned(1)));
extern const uint8_t gm_cpqd0b1e8uh[17] __attribute__((aligned(1)));
extern const uint8_t gm_cpv52r5d7up[9] __attribute__((aligned(1)));
extern const uint8_t gm_cq00jt7a9b6[7] __attribute__((aligned(1)));
extern const uint8_t gm_cq14nqbdq1a[17] __attribute__((aligned(1)));
extern const uint8_t gm_cq14vvmh5r7[17] __attribute__((aligned(1)));
extern const uint8_t gm_cq2uraomhu9[20] __attribute__((aligned(1)));
extern const uint8_t gm_cq4f4sjhcjp[7] __attribute__((aligned(1)));
extern const uint8_t gm_cq6gqik2s1h[20] __attribute__((aligned(1)));
extern const uint8_t gm_cq6n9v45ihc[10] __attribute__((aligned(1)));
extern const uint8_t gm_cqc1qatnfrg[9] __attribute__((aligned(1)));
extern const uint8_t gm_cqcd73fk01j[17] __attribute__((aligned(1)));
extern const uint8_t gm_cqco476hvug[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqf4s3flj4h[20] __attribute__((aligned(1)));
extern const uint8_t gm_cqis01v7ki8[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqjtrmltmtu[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqm2a6i3c0a[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqmdcpksict[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqn2hfisqpg[9] __attribute__((aligned(1)));
extern const uint8_t gm_cqnl7knnepi[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqpv5sge34t[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqr1433q1n4[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqr9rvarpt8[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqrug8rk89r[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqst7jtp7bb[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqtktbo0g7a[16] __attribute__((aligned(1)));
extern const uint8_t gm_cr2krkjsin8[20] __attribute__((aligned(1)));
extern const uint8_t gm_cr4pqt6u5v8[14] __attribute__((aligned(1)));
extern const uint8_t gm_cr6uj7150ti[18] __attribute__((aligned(1)));
extern const uint8_t gm_cr7030vmvqr[12] __attribute__((aligned(1)));
extern const uint8_t gm_cr7rlusdtcd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cr81qftttec[10] __attribute__((aligned(1)));
extern const uint8_t gm_cr9no7okfi8[23] __attribute__((aligned(1)));
extern const uint8_t gm_cre7u6dhl25[15] __attribute__((aligned(1)));
extern const uint8_t gm_creeuu92qng[11] __attribute__((aligned(1)));
extern const uint8_t gm_creh40ravb7[8] __attribute__((aligned(1)));
extern const uint8_t gm_crfifpivu5u[10] __attribute__((aligned(1)));
extern const uint8_t gm_crhv8u8sgiq[10] __attribute__((aligned(1)));
extern const uint8_t gm_cri4lune0s8[14] __attribute__((aligned(1)));
extern const uint8_t gm_cri52baovq3[13] __attribute__((aligned(1)));
extern const uint8_t gm_crimtfeabh9[15] __attribute__((aligned(1)));
extern const uint8_t gm_crj72mh8evn[13] __attribute__((aligned(1)));
extern const uint8_t gm_crku0dulnqt[11] __attribute__((aligned(1)));
extern const uint8_t gm_crm691sinj9[17] __attribute__((aligned(1)));
extern const uint8_t gm_crol9eeod7b[12] __attribute__((aligned(1)));
extern const uint8_t gm_crot4isss5v[15] __attribute__((aligned(1)));
extern const uint8_t gm_crqc5o85pbm[14] __attribute__((aligned(1)));
extern const uint8_t gm_crrk9k6gr22[7] __attribute__((aligned(1)));
extern const uint8_t gm_crrm9anqfhv[15] __attribute__((aligned(1)));
extern const uint8_t gm_crtq4670krk[14] __attribute__((aligned(1)));
extern const uint8_t gm_crttk8o9485[9] __attribute__((aligned(1)));
extern const uint8_t gm_crvo8fse4ep[18] __attribute__((aligned(1)));
extern const uint8_t gm_cs08engg86l[15] __attribute__((aligned(1)));
extern const uint8_t gm_cs33p3chbq6[3] __attribute__((aligned(1)));
extern const uint8_t gm_cs3bdjc9neb[11] __attribute__((aligned(1)));
extern const uint8_t gm_cs4v5do8evl[30] __attribute__((aligned(1)));
extern const uint8_t gm_cs6o4p24v48[5] __attribute__((aligned(1)));
extern const uint8_t gm_cs7fgc95nmn[14] __attribute__((aligned(1)));
extern const uint8_t gm_cs8it3e9mec[11] __attribute__((aligned(1)));
extern const uint8_t gm_cs9c61r8vvh[12] __attribute__((aligned(1)));
extern const uint8_t gm_cs9chjaevv8[11] __attribute__((aligned(1)));
extern const uint8_t gm_csavhmtro2k[8] __attribute__((aligned(1)));
extern const uint8_t gm_csbl7a9gd62[15] __attribute__((aligned(1)));
extern const uint8_t gm_csbtjepok0l[10] __attribute__((aligned(1)));
extern const uint8_t gm_csd4u6vg3ie[16] __attribute__((aligned(1)));
extern const uint8_t gm_csem906k37c[67] __attribute__((aligned(1)));
extern const uint8_t gm_csf9fkrsq3t[7] __attribute__((aligned(1)));
extern const uint8_t gm_csh9gunte4r[12] __attribute__((aligned(1)));
extern const uint8_t gm_cshfp32fv3r[9] __attribute__((aligned(1)));
extern const uint8_t gm_cskd4jgkqmu[17] __attribute__((aligned(1)));
extern const uint8_t gm_csmlmc2tg44[13] __attribute__((aligned(1)));
extern const uint8_t gm_csp12i1pcsc[15] __attribute__((aligned(1)));
extern const uint8_t gm_csqfnn00r2r[12] __attribute__((aligned(1)));
extern const uint8_t gm_csrkjnntvpb[13] __attribute__((aligned(1)));
extern const uint8_t gm_csrs2siqj5e[7] __attribute__((aligned(1)));
extern const uint8_t gm_csti71l2ck1[17] __attribute__((aligned(1)));
extern const uint8_t gm_csuk5s5ns14[9] __attribute__((aligned(1)));
extern const uint8_t gm_ct4t85j3rdg[15] __attribute__((aligned(1)));
extern const uint8_t gm_ct7d9bu26ct[11] __attribute__((aligned(1)));
extern const uint8_t gm_ct81fa93f95[13] __attribute__((aligned(1)));
extern const uint8_t gm_ct8t0km1pgh[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct9d9vi6qer[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctaibe1ro5g[21] __attribute__((aligned(1)));
extern const uint8_t gm_ctaqhd83op0[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctd4c52p0f8[60] __attribute__((aligned(1)));
extern const uint8_t gm_ctdcapglo96[18] __attribute__((aligned(1)));
extern const uint8_t gm_cterc4l1j7m[22] __attribute__((aligned(1)));
extern const uint8_t gm_cthdq3e6ori[7] __attribute__((aligned(1)));
extern const uint8_t gm_cthpb0cm499[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctiei78sf42[10] __attribute__((aligned(1)));
extern const uint8_t gm_ctk0j7slrnl[10] __attribute__((aligned(1)));
extern const uint8_t gm_ctqik1e65jr[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctr1cddo24j[16] __attribute__((aligned(1)));
extern const uint8_t gm_ctre7v13hrp[10] __attribute__((aligned(1)));
extern const uint8_t gm_ctrgaa6ctff[15] __attribute__((aligned(1)));
extern const uint8_t gm_cu0frk45ibr[10] __attribute__((aligned(1)));
extern const uint8_t gm_cu0naohv3nu[10] __attribute__((aligned(1)));
extern const uint8_t gm_cu1be7458gk[18] __attribute__((aligned(1)));
extern const uint8_t gm_cu2ml7b468v[14] __attribute__((aligned(1)));
extern const uint8_t gm_cu3s96qu8oe[26] __attribute__((aligned(1)));
extern const uint8_t gm_cu6gl3gm53t[6] __attribute__((aligned(1)));
extern const uint8_t gm_cu7d5g7vk4a[11] __attribute__((aligned(1)));
extern const uint8_t gm_cuatq5eq33c[7] __attribute__((aligned(1)));
extern const uint8_t gm_cucf5kd1i0t[4] __attribute__((aligned(1)));
extern const uint8_t gm_cugsd925buo[11] __attribute__((aligned(1)));
extern const uint8_t gm_cuiqu1b2umh[16] __attribute__((aligned(1)));
extern const uint8_t gm_cujjfd1gm80[12] __attribute__((aligned(1)));
extern const uint8_t gm_cujth2oe94i[13] __attribute__((aligned(1)));
extern const uint8_t gm_cukl9ejesrj[19] __attribute__((aligned(1)));
extern const uint8_t gm_cukmm2kejq6[21] __attribute__((aligned(1)));
extern const uint8_t gm_culcskfp5io[14] __attribute__((aligned(1)));
extern const uint8_t gm_culi8v390e2[16] __attribute__((aligned(1)));
extern const uint8_t gm_cummm45luef[17] __attribute__((aligned(1)));
extern const uint8_t gm_cunll0efv2j[11] __attribute__((aligned(1)));
extern const uint8_t gm_cuqn6i3tptn[21] __attribute__((aligned(1)));
extern const uint8_t gm_currjt956ml[15] __attribute__((aligned(1)));
extern const uint8_t gm_cutgpjopcs2[14] __attribute__((aligned(1)));
extern const uint8_t gm_cutlkg8309m[9] __attribute__((aligned(1)));
extern const uint8_t gm_cuu2lfe9n4v[14] __attribute__((aligned(1)));
extern const uint8_t gm_cuvjimstrol[13] __attribute__((aligned(1)));
extern const uint8_t gm_cv0ja5lrb46[12] __attribute__((aligned(1)));
extern const uint8_t gm_cv13b5dmjab[20] __attribute__((aligned(1)));
extern const uint8_t gm_cv27davra86[15] __attribute__((aligned(1)));
extern const uint8_t gm_cv36kcjlogo[16] __attribute__((aligned(1)));
extern const uint8_t gm_cv5m9kd1hcc[9] __attribute__((aligned(1)));
extern const uint8_t gm_cv657i8h7bn[12] __attribute__((aligned(1)));
extern const uint8_t gm_cv6m1mmdqrh[13] __attribute__((aligned(1)));
extern const uint8_t gm_cv7crkj7mt7[11] __attribute__((aligned(1)));
extern const uint8_t gm_cv7u8menguf[10] __attribute__((aligned(1)));
extern const uint8_t gm_cv8nmshcrbv[14] __attribute__((aligned(1)));
extern const uint8_t gm_cv9nj2tsifk[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvb6p4k5uev[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvd1gf9h4ol[6] __attribute__((aligned(1)));
extern const uint8_t gm_cveilm9o1rt[9] __attribute__((aligned(1)));
extern const uint8_t gm_cvhbgsk35jf[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvpro1csih8[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvri4sm2196[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvrqmc0sskr[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvtu5mte568[5] __attribute__((aligned(1)));
extern const uint8_t gm_cvui919229c[15] __attribute__((aligned(1)));
extern const uint8_t gm_cvvm5stujih[12] __attribute__((aligned(1)));
extern const uint8_t gm_cvvudcic6cr[15] __attribute__((aligned(1)));
extern void *const gm_hd8ateehvhnf[];
extern void *const gm_hdjacf2443bu_sso7d0d[];
extern void *const gm_hl0rnfda8el8[];
extern void *const gm_hl7q7uc0de81_sso7d0d[];
extern void *const gm_hla29ksgbbgu_sso7d0d[];
extern void *const gm_hll6l7iv8cq2_sso7d0d[];
extern void *const gm_hlploe5j6mbv[];
extern void *const gm_hltgqqtdsnos[];
extern const gm_k11pi2rpnhm_t gm_k11pi2rpnhm[1] __attribute__((aligned(8)));
extern const gm_k1gpm544osk_t gm_k1gpm544osk[1] __attribute__((aligned(8)));
extern const gm_k1il0ud64tm_t gm_k1il0ud64tm[1] __attribute__((aligned(8)));
extern const gm_k2ua9ue91iv_t gm_k2ua9ue91iv[1] __attribute__((aligned(8)));
extern const gm_k3p5tpmcn7n_t gm_k3p5tpmcn7n[1] __attribute__((aligned(8)));
extern const gm_k3qnjkhjnk8_t gm_k3qnjkhjnk8[1] __attribute__((aligned(8)));
extern const gm_k45m1fj9528_t gm_k45m1fj9528[1] __attribute__((aligned(8)));
extern const gm_k54eur9p2kj_t gm_k54eur9p2kj[1] __attribute__((aligned(8)));
extern const gm_k6lr7kk1uhi_t gm_k6lr7kk1uhi[1] __attribute__((aligned(8)));
extern const gm_k8upcoeidcs_t gm_k8upcoeidcs[1] __attribute__((aligned(8)));
extern const gm_k9m2lqhht0i_t gm_k9m2lqhht0i[1] __attribute__((aligned(8)));
extern const gm_kbf27jv5kpk_t gm_kbf27jv5kpk[1] __attribute__((aligned(8)));
extern const gm_kbjifba7ps3_t gm_kbjifba7ps3[1] __attribute__((aligned(8)));
extern const gm_kcm6mkkh6ue_t gm_kcm6mkkh6ue[1] __attribute__((aligned(8)));
extern const gm_kdb770n0l0s_t gm_kdb770n0l0s[1] __attribute__((aligned(8)));
extern const gm_kdqikkhqgai_t gm_kdqikkhqgai[1] __attribute__((aligned(8)));
extern const gm_kfdtaoae0ak_t gm_kfdtaoae0ak[1] __attribute__((aligned(8)));
extern const gm_kgavgn2qgr2_t gm_kgavgn2qgr2[1] __attribute__((aligned(8)));
extern const gm_kimndfd9lii_t gm_kimndfd9lii[1] __attribute__((aligned(8)));
extern const gm_kj5f9cdq5m7_t gm_kj5f9cdq5m7[1] __attribute__((aligned(8)));
extern const gm_klq2pa6s1j6_t gm_klq2pa6s1j6[1] __attribute__((aligned(8)));
extern const gm_kltovid0hhm_t gm_kltovid0hhm[1] __attribute__((aligned(8)));
extern const gm_klutsknlgnh_t gm_klutsknlgnh[1] __attribute__((aligned(8)));
extern const gm_kn1hdp39qbe_t gm_kn1hdp39qbe[1] __attribute__((aligned(8)));
extern const gm_knq4uqgsr5j_t gm_knq4uqgsr5j[1] __attribute__((aligned(8)));
extern const gm_kpclhf1j4tq_t gm_kpclhf1j4tq[1] __attribute__((aligned(8)));
extern const gm_kr8nonvhg6m_t gm_kr8nonvhg6m[1] __attribute__((aligned(8)));
extern const gm_kscgphh3fur_t gm_kscgphh3fur[1] __attribute__((aligned(8)));
extern const gm_ktvh7tbffir_t gm_ktvh7tbffir[1] __attribute__((aligned(8)));
extern const gm_kv9tiemridp_t gm_kv9tiemridp[1] __attribute__((aligned(8)));
extern const uint8_t gm_s007q61b9uph0[33];
extern const uint8_t gm_s00gjhnalb1qv[36];
extern const uint8_t gm_s018g1qkt4p93[9];
extern const uint8_t gm_s020nnomb61pi[11];
extern const uint8_t gm_s02s29uom7u02[12];
extern const uint8_t gm_s030jgonh2s3s[105];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s05crl6fa1at4[6];
extern const uint8_t gm_s08fuan8vv08d[10];
extern const uint8_t gm_s098k4lu72kkr[6];
extern const uint8_t gm_s0ajhhgcemkg1[18];
extern const uint8_t gm_s0b795193rvs2[7];
extern const uint8_t gm_s0dtioet3p4f6[23];
extern const uint8_t gm_s0flic1r29j4i[14];
extern const uint8_t gm_s0fmq980qc1t4[126];
extern const uint8_t gm_s0hlhgvgnhpal[60];
extern const uint8_t gm_s0k6ioi39f878[4];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m9d22aen6f8[2];
extern const uint8_t gm_s0p6vt35dv9nv[6];
extern const uint8_t gm_s0pk9hes3k3ft[22];
extern const uint8_t gm_s0sgp82v8se7l[11];
extern const uint8_t gm_s121p29851qjl[39];
extern const uint8_t gm_s12ng38ve3205[8];
extern const uint8_t gm_s137iv03ua7e7[30];
extern const uint8_t gm_s14vcrbl91fi8[32];
extern const uint8_t gm_s156lri6d35ip[77];
extern const uint8_t gm_s19d3jvdogm6m[7];
extern const uint8_t gm_s1aecjev6ahg8[5];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1b5tn3crejqs[11];
extern const uint8_t gm_s1crsce68cmnd[20];
extern const uint8_t gm_s1g2rkhcikvcj[26];
extern const uint8_t gm_s1g69u68g0ra5[3];
extern const uint8_t gm_s1g7hoprcf07c[66];
extern const uint8_t gm_s1gi52f957dgl[5];
extern const uint8_t gm_s1i6nhfib8r9u[11];
extern const uint8_t gm_s1jp0kftkjhdl[18];
extern const uint8_t gm_s1k6vrpuaktdj[13];
extern const uint8_t gm_s1ktljc2oac64[4];
extern const uint8_t gm_s1mh1dhprjqfo[19];
extern const uint8_t gm_s1mlkucsf54h9[66];
extern const uint8_t gm_s1nt8u0pgo6vn[17];
extern const uint8_t gm_s1qml6papvbci[11];
extern const uint8_t gm_s1r58jmps9mcc[7];
extern const uint8_t gm_s1tfd03l0gv6e[14];
extern const uint8_t gm_s1tqe3mtj6vb1[8];
extern const uint8_t gm_s1vst5t3hdg5s[41];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s226st57gplo6[7];
extern const uint8_t gm_s2289h15tkpi1[12];
extern const uint8_t gm_s230fdcusa4us[33];
extern const uint8_t gm_s234c3ipgrtdk[23];
extern const uint8_t gm_s23lfljk9icjn[9];
extern const uint8_t gm_s23t712hkqlmp[5];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s26hm2kccv4ft[30];
extern const uint8_t gm_s27n8348bef64[63];
extern const uint8_t gm_s2896q8ilkoo5[13];
extern const uint8_t gm_s29k5lqf2gnto[81];
extern const uint8_t gm_s29ki920uprn1[19];
extern const uint8_t gm_s2ao0ve9u4e6q[43];
extern const uint8_t gm_s2buj1uhvd9a3[12];
extern const uint8_t gm_s2df2fvelno2h[7];
extern const uint8_t gm_s2dn5a279gd3e[16];
extern const uint8_t gm_s2dqrde139lmj[116];
extern const uint8_t gm_s2dtfgg301ms9[24];
extern const uint8_t gm_s2fdsodctojm1[10];
extern const uint8_t gm_s2g9gpcumahrc[24];
extern const uint8_t gm_s2go8ju7rh9bh[38];
extern const uint8_t gm_s2hnapin8228t[21];
extern const uint8_t gm_s2j7kqlnfrbrh[9];
extern const uint8_t gm_s2jlhlq33qoal[12];
extern const uint8_t gm_s2jmrvqu8r8aq[58];
extern const uint8_t gm_s2kuocg9pm4qc[63];
extern const uint8_t gm_s2m4r2316r14d[11];
extern const uint8_t gm_s2nl2e5anglov[4];
extern const uint8_t gm_s2pa39hqq5hrk[12];
extern const uint8_t gm_s2pmug7pm7rdg[31];
extern const uint8_t gm_s2reoulhu3o4k[49];
extern const uint8_t gm_s2s2hv5oav6fb[29];
extern const uint8_t gm_s2ttad1cg71bm[18];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s2umangg4hn1g[15];
extern const uint8_t gm_s30jlcv6uaqf6[12];
extern const uint8_t gm_s323uftq8kr36[49];
extern const uint8_t gm_s332n2u4obj9h[49];
extern const uint8_t gm_s33i9nfg85tgt[78];
extern const uint8_t gm_s37sjoj9k6mkj[52];
extern const uint8_t gm_s38jl7kelm73v[19];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3a1oio07ri1p[3];
extern const uint8_t gm_s3ajneg0jdfi2[15];
extern const uint8_t gm_s3d91jdjen8gc[8];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3kl1k5emjcbr[11];
extern const uint8_t gm_s3n43rret3i7v[21];
extern const uint8_t gm_s3nde7fi3fml1[8];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3plkb3in5251[9];
extern const uint8_t gm_s3pq04qmqnihs[12];
extern const uint8_t gm_s3tfok7urjm2v[8];
extern const uint8_t gm_s3tgka429lf13[60];
extern const uint8_t gm_s3v312rvfthpf[43];
extern const uint8_t gm_s3vqae7u5ljtm[14];
extern const uint8_t gm_s407iureo3mia[17];
extern const uint8_t gm_s4087kcl9bpus[29];
extern const uint8_t gm_s40okpl71j1uj[40];
extern const uint8_t gm_s41llktq9fej5[21];
extern const uint8_t gm_s43vlgrackeg9[17];
extern const uint8_t gm_s45fljr5t8358[4];
extern const uint8_t gm_s46nbb0pg1qp3[36];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4b0873bt7c1q[5];
extern const uint8_t gm_s4bf0k692g3lg[29];
extern const uint8_t gm_s4d81vdcmt94n[14];
extern const uint8_t gm_s4dis7c905evg[10];
extern const uint8_t gm_s4fmgp9ttvr01[21];
extern const uint8_t gm_s4gc37vr9terk[58];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4ica9th0h3pb[54];
extern const uint8_t gm_s4imhc4v1tf2p[10];
extern const uint8_t gm_s4jh2uktkqkro[22];
extern const uint8_t gm_s4ld5r1oi34jh[18];
extern const uint8_t gm_s4lo69slu4igt[8];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4p1d30cfdofq[44];
extern const uint8_t gm_s4qk61iuf37tf[23];
extern const uint8_t gm_s4s2jmdaisbov[7];
extern const uint8_t gm_s4u2145rj38av[23];
extern const uint8_t gm_s4uh56rj82cu6[31];
extern const uint8_t gm_s4vgbnvmvj0st[34];
extern const uint8_t gm_s50fbjkgs3ote[11];
extern const uint8_t gm_s52fbscfsv3pa[6];
extern const uint8_t gm_s52q23iitpabs[30];
extern const uint8_t gm_s55r3h2o81vet[40];
extern const uint8_t gm_s588gob2um10i[2];
extern const uint8_t gm_s59st1i1tm2m1[9];
extern const uint8_t gm_s5agga61vhqnt[20];
extern const uint8_t gm_s5avakeqanvk7[10];
extern const uint8_t gm_s5bj9cslts4df[34];
extern const uint8_t gm_s5cfou479ljhn[29];
extern const uint8_t gm_s5d58k7uql7sf[72];
extern const uint8_t gm_s5f956mm1l828[6];
extern const uint8_t gm_s5iv4icrhn1vp[19];
extern const uint8_t gm_s5j39opibacm9[12];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s5lsmt8i5llvq[6];
extern const uint8_t gm_s5o6ultk7ms9u[16];
extern const uint8_t gm_s5p756i54h2sb[52];
extern const uint8_t gm_s5pra70i8o734[14];
extern const uint8_t gm_s5vogfeoqmvr7[4];
extern const uint8_t gm_s61i2o7ldibjh[35];
extern const uint8_t gm_s63011l92pvfr[40];
extern const uint8_t gm_s63emi69ethib[50];
extern const uint8_t gm_s66b184memqnd[4];
extern const uint8_t gm_s68lv7o2uide3[61];
extern const uint8_t gm_s6ag7edtaqqri[5];
extern const uint8_t gm_s6b2atsfmv6mj[15];
extern const uint8_t gm_s6b88abo6eubp[43];
extern const uint8_t gm_s6cqm29rvps01[94];
extern const uint8_t gm_s6fdn1h3c830p[5];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s6iroad3kr6qd[7];
extern const uint8_t gm_s6j315qbv99q6[12];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6kdis17b15fm[114];
extern const uint8_t gm_s6kp8voc0etjv[60];
extern const uint8_t gm_s6l4819n1e7ou[9];
extern const uint8_t gm_s6lod8rc3jv99[46];
extern const uint8_t gm_s6mpqtffqhn51[80];
extern const uint8_t gm_s6ndq95t0dvlp[7];
extern const uint8_t gm_s6p3fque503fp[5];
extern const uint8_t gm_s6p4ese81mmp9[8];
extern const uint8_t gm_s6q7rsv30u3ma[34];
extern const uint8_t gm_s6r94a2k1goos[9];
extern const uint8_t gm_s6rmjmkjior9j[13];
extern const uint8_t gm_s6s4ngfaj87vv[5];
extern const uint8_t gm_s6srmcrvka8iq[32];
extern const uint8_t gm_s6t0sieqs3tpi[48];
extern const uint8_t gm_s6t1jukcfb3bg[95];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6to4gnrijlfg[74];
extern const uint8_t gm_s6vvso50uda87[46];
extern const uint8_t gm_s70biagoesgq5[15];
extern const uint8_t gm_s70g70juoj4nh[42];
extern const uint8_t gm_s70unu44lcik1[11];
extern const uint8_t gm_s71434ub9jp42[11];
extern const uint8_t gm_s72hk5u5ngq4i[11];
extern const uint8_t gm_s74ohph6l9htf[21];
extern const uint8_t gm_s76d71nockpip[17];
extern const uint8_t gm_s779r09d5sq6o[33];
extern const uint8_t gm_s786jcaabani0[33];
extern const uint8_t gm_s7be0nfv7mjsj[14];
extern const uint8_t gm_s7d1d0uk71q3u[19];
extern const uint8_t gm_s7fpdr39r789h[15];
extern const uint8_t gm_s7fto4aj9q7su[5];
extern const uint8_t gm_s7h9vh7u4n709[16];
extern const uint8_t gm_s7hndfpk1u0p0[7];
extern const uint8_t gm_s7i070auf0cel[6];
extern const uint8_t gm_s7iqodsebhqlv[5];
extern const uint8_t gm_s7j8d035g0p9i[38];
extern const uint8_t gm_s7jj9572hd242[6];
extern const uint8_t gm_s7o8vapurd6a7[12];
extern const uint8_t gm_s7s32h358ordg[6];
extern const uint8_t gm_s7svim2n95chf[25];
extern const uint8_t gm_s7teaveu6apab[4];
extern const uint8_t gm_s7ttf3rcflp0d[5];
extern const uint8_t gm_s83uh7m5068c7[14];
extern const uint8_t gm_s84bfepk867cd[18];
extern const uint8_t gm_s84hftqv0533g[5];
extern const uint8_t gm_s84smn81idetm[11];
extern const uint8_t gm_s85q0hfg1arf2[38];
extern const uint8_t gm_s873vbpojuh8v[5];
extern const uint8_t gm_s8a7jvbqoerpn[21];
extern const uint8_t gm_s8abg3vemofr6[4];
extern const uint8_t gm_s8bi9iapfhnht[11];
extern const uint8_t gm_s8d8bnm2cl1li[7];
extern const uint8_t gm_s8f79vro3364s[15];
extern const uint8_t gm_s8ilcu32tpscb[21];
extern const uint8_t gm_s8km061fqa0rq[63];
extern const uint8_t gm_s8lcpo4j0pfs1[5];
extern const uint8_t gm_s8n2bs6jikgsm[4];
extern const uint8_t gm_s8nekj984lthm[15];
extern const uint8_t gm_s8o1jnchmsg7i[7];
extern const uint8_t gm_s8s6shfnaqahd[7];
extern const uint8_t gm_s8vc2vnteckpm[21];
extern const uint8_t gm_s8vts15kskc6n[11];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s92bsau1tocac[12];
extern const uint8_t gm_s92e26p1o0g22[12];
extern const uint8_t gm_s92f6uihka8a6[16];
extern const uint8_t gm_s92n4v7htp6pi[11];
extern const uint8_t gm_s92nfbpklold8[41];
extern const uint8_t gm_s93umj3p0tala[5];
extern const uint8_t gm_s946k82tp96q3[46];
extern const uint8_t gm_s94jktftiiitt[32];
extern const uint8_t gm_s95mebpka6h6s[31];
extern const uint8_t gm_s965n8o245s16[10];
extern const uint8_t gm_s967vts9f19o3[11];
extern const uint8_t gm_s981alge1qqf2[31];
extern const uint8_t gm_s98lgd2com794[12];
extern const uint8_t gm_s98se7jporda2[72];
extern const uint8_t gm_s99236k10livu[17];
extern const uint8_t gm_s9a0n41a8i82u[4];
extern const uint8_t gm_s9a8dkouqsfgp[9];
extern const uint8_t gm_s9blr7hh7gofq[54];
extern const uint8_t gm_s9c2oj94op2h6[10];
extern const uint8_t gm_s9citadvj27tv[39];
extern const uint8_t gm_s9ghiqsbifs82[49];
extern const uint8_t gm_s9gljadi69e3a[46];
extern const uint8_t gm_s9grefqkso86a[3];
extern const uint8_t gm_s9h93c7asacna[7];
extern const uint8_t gm_s9j4lrshrk22e[15];
extern const uint8_t gm_s9kh4fss59pii[11];
extern const uint8_t gm_s9ln4rnb6talr[4];
extern const uint8_t gm_s9locqp99n00n[29];
extern const uint8_t gm_s9m3j0a689sgs[15];
extern const uint8_t gm_s9mmepka9n2j2[10];
extern const uint8_t gm_s9nuud03bu2mh[11];
extern const uint8_t gm_s9o66vhtid5af[4];
extern const uint8_t gm_s9ofbo8c28rrv[16];
extern const uint8_t gm_s9p1knha37i5h[27];
extern const uint8_t gm_s9pf9com5692e[39];
extern const uint8_t gm_s9pljh6s0n7in[17];
extern const uint8_t gm_s9sev457i3j7n[5];
extern const uint8_t gm_s9tdiht68h68o[4];
extern const uint8_t gm_s9ur7sj9r0g63[7];
extern const uint8_t gm_s9vtro0rvol4u[17];
extern const uint8_t gm_sa0v8gm4bta6i[41];
extern const uint8_t gm_sa4plaoqbs4lg[21];
extern const uint8_t gm_sa68th8jv179j[9];
extern const uint8_t gm_sa7j4ptirb62f[138];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_sa8q5t8i6ht30[6];
extern const uint8_t gm_sa902c1tbtg0i[4];
extern const uint8_t gm_sa9kcg34ga2f3[15];
extern const uint8_t gm_sa9ktdbn49iui[16];
extern const uint8_t gm_sabb7bj5mv3n1[55];
extern const uint8_t gm_saempncqkf91r[3];
extern const uint8_t gm_safnb563bt6ue[12];
extern const uint8_t gm_safo5sbr95vnt[7];
extern const uint8_t gm_safocgft4v9qg[22];
extern const uint8_t gm_sahhdqu3892em[17];
extern const uint8_t gm_sak3h3rlsvn4o[10];
extern const uint8_t gm_sand7bpicpp6t[26];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saoprtd6rfhf7[4];
extern const uint8_t gm_sapc82vncjfoa[29];
extern const uint8_t gm_sarto3l2iinvi[50];
extern const uint8_t gm_sasar98mec7om[19];
extern const uint8_t gm_sasi3vvkcdvo0[40];
extern const uint8_t gm_sat861m2egoe3[35];
extern const uint8_t gm_sb2k9e71jsraf[7];
extern const uint8_t gm_sb398tg9q30m5[6];
extern const uint8_t gm_sb3u9q4alu9bg[7];
extern const uint8_t gm_sb8airrqr74u5[73];
extern const uint8_t gm_sb8u3354v0hgd[7];
extern const uint8_t gm_sb9ccvcdlp6nm[25];
extern const uint8_t gm_sbc7a60c47o3n[19];
extern const uint8_t gm_sbckhsd8r0nr0[20];
extern const uint8_t gm_sbe2tiimd9c3v[8];
extern const uint8_t gm_sbejm626620qa[94];
extern const uint8_t gm_sbj28949v914o[87];
extern const uint8_t gm_sbkvlhvo2a3ic[7];
extern const uint8_t gm_sblt6ctj6g4ck[21];
extern const uint8_t gm_sbnuvhnotkfkr[5];
extern const uint8_t gm_sbo8mn3eri83c[23];
extern const uint8_t gm_sbqqp9pqnjfmd[110];
extern const uint8_t gm_sbr6d06ao5ra7[16];
extern const uint8_t gm_sbrnv8n0dpinb[8];
extern const uint8_t gm_sbs4c7v6oub0m[93];
extern const uint8_t gm_sbtq9nj91tefv[10];
extern const uint8_t gm_sbu4asq8trfta[26];
extern const uint8_t gm_sbu9dvh1hebne[26];
extern const uint8_t gm_sc1a16455dk1f[3];
extern const uint8_t gm_sc1kj351fhr7a[28];
extern const uint8_t gm_sc1koosenhpns[43];
extern const uint8_t gm_sc20a8nf6qhd0[21];
extern const uint8_t gm_sc3bqijmg4vn7[14];
extern const uint8_t gm_sc4t0u3ku1fbu[23];
extern const uint8_t gm_sc4vvo9i5cgel[86];
extern const uint8_t gm_sc559v8etqgda[19];
extern const uint8_t gm_sc61gdfjf1pvd[38];
extern const uint8_t gm_sc7o25d56sh4d[9];
extern const uint8_t gm_sc8o4oaph9gbr[2];
extern const uint8_t gm_sc9huk8sdsgbe[10];
extern const uint8_t gm_scch7vqldh7aj[13];
extern const uint8_t gm_scdb74to7b5sl[39];
extern const uint8_t gm_scgopij2720v8[56];
extern const uint8_t gm_sci6hkonrjrne[19];
extern const uint8_t gm_sciu02cqahje3[52];
extern const uint8_t gm_sckj2gedlq7u6[55];
extern const uint8_t gm_scldd26k6fur2[38];
extern const uint8_t gm_scogrgnqo3tpu[22];
extern const uint8_t gm_scqp3lehp7mc6[17];
extern const uint8_t gm_scr7nb74j7vhg[41];
extern const uint8_t gm_scs1evojsik8q[4];
extern const uint8_t gm_scs8vqh2gmmhd[51];
extern const uint8_t gm_scu5rtlf6n3dd[6];
extern const uint8_t gm_scujpjibi35t0[136];
extern const uint8_t gm_sd00cc6js4td5[7];
extern const uint8_t gm_sd1ldutuv1qfu[12];
extern const uint8_t gm_sd1uj6gf5v8qh[8];
extern const uint8_t gm_sd5nqsniik03r[8];
extern const uint8_t gm_sdainihnab59h[10];
extern const uint8_t gm_sdbqk29a3n8jm[13];
extern const uint8_t gm_sdbvaa960ee0f[5];
extern const uint8_t gm_sdfduguk3l2aa[24];
extern const uint8_t gm_sdkba1tit6s52[17];
extern const uint8_t gm_sdl557c0gjrbv[10];
extern const uint8_t gm_sdmdremodiqov[25];
extern const uint8_t gm_sdnsovsr4en9v[49];
extern const uint8_t gm_sdo5tfkgp02tp[26];
extern const uint8_t gm_sdo9t6m49dsco[5];
extern const uint8_t gm_sdoflo4g2h6ev[14];
extern const uint8_t gm_sdoo9dpi1mbbk[24];
extern const uint8_t gm_sdpo2hjlq8e9b[31];
extern const uint8_t gm_sdqepod4pd896[15];
extern const uint8_t gm_sdrhpr2s6028d[6];
extern const uint8_t gm_sdrkb67lqt61h[88];
extern const uint8_t gm_sdtjbut83s1a1[21];
extern const uint8_t gm_sdtpg69jtnl30[30];
extern const uint8_t gm_sdugj3qbhl84q[5];
extern const uint8_t gm_se086kcoth5un[17];
extern const uint8_t gm_se0a26478itki[7];
extern const uint8_t gm_se0f2jka437t4[2];
extern const uint8_t gm_se10vcm09an0u[7];
extern const uint8_t gm_se13jtcddmk0l[3];
extern const uint8_t gm_se2e37nl2hi6g[4];
extern const uint8_t gm_se47039ecu2b8[10];
extern const uint8_t gm_se4r520bkfair[18];
extern const uint8_t gm_se7deics9bpc7[30];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_seegi1cuj806d[168];
extern const uint8_t gm_segv6dkv6t4tr[7];
extern const uint8_t gm_seimuk2ck2a6g[38];
extern const uint8_t gm_seiql9tkbkhim[52];
extern const uint8_t gm_sek0ue1rtvb2r[3];
extern const uint8_t gm_semi8nh4n9n0n[24];
extern const uint8_t gm_seng063nd6hio[4];
extern const uint8_t gm_senose3qe4tvp[3];
extern const uint8_t gm_seqap6hh2h8p5[5];
extern const uint8_t gm_seqndsmrihepc[10];
extern const uint8_t gm_seqrg7cf0sejb[33];
extern const uint8_t gm_seuvbccnpe8q7[9];
extern const uint8_t gm_sf1l500fcuseg[16];
extern const uint8_t gm_sf1p9u1vovjso[5];
extern const uint8_t gm_sf5btlbion46u[21];
extern const uint8_t gm_sf5n57voafb5e[13];
extern const uint8_t gm_sf6ug774thos9[15];
extern const uint8_t gm_sfaa1tvv8ddgg[16];
extern const uint8_t gm_sfad5qbegckoi[28];
extern const uint8_t gm_sfaklflcn39s4[11];
extern const uint8_t gm_sfbb5kv3rbn0v[29];
extern const uint8_t gm_sfd6isdlu0d13[21];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sffaaft3ajevm[14];
extern const uint8_t gm_sfjgnqafq5h3o[12];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmuo5mc0dc9h[25];
extern const uint8_t gm_sfnkt27fe183k[5];
extern const uint8_t gm_sfoqp2c3ao1a0[9];
extern const uint8_t gm_sfpj3olkqtr66[5];
extern const uint8_t gm_sfrjcsmisriv1[3];
extern const uint8_t gm_sftp5tlacbd12[8];
extern const uint8_t gm_sfu4f5iesu9cs[41];
extern const uint8_t gm_sfuqesgsggjec[14];
extern const uint8_t gm_sg015scedhpe8[23];
extern const uint8_t gm_sg0bl57kiha8j[27];
extern const uint8_t gm_sg327tjijokbm[67];
extern const uint8_t gm_sg3kpa3h16no3[7];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg6b42o7q3v50[64];
extern const uint8_t gm_sg76ak1mdfo5i[11];
extern const uint8_t gm_sg7h8lcattjoq[13];
extern const uint8_t gm_sg93rj30beob9[29];
extern const uint8_t gm_sg9vhq4ehlfsf[18];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgc7crh43q9tj[6];
extern const uint8_t gm_sgd12614fmk3j[34];
extern const uint8_t gm_sgemo27djo4kp[15];
extern const uint8_t gm_sgfbh9novfe35[7];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sgfva5dbm38o8[10];
extern const uint8_t gm_sgh0dvu15b9ta[10];
extern const uint8_t gm_sgjbtdkh228un[27];
extern const uint8_t gm_sgjp5nurn7jdm[8];
extern const uint8_t gm_sgksioc7kn741[22];
extern const uint8_t gm_sgmhjobbma3ob[43];
extern const uint8_t gm_sgpgu8iag22ja[15];
extern const uint8_t gm_sgpo1se8uggtq[18];
extern const uint8_t gm_sgq8hfs47hogb[9];
extern const uint8_t gm_sgrap32255cto[47];
extern const uint8_t gm_sgu334n5g1kog[16];
extern const uint8_t gm_sh0274v2fqhs4[18];
extern const uint8_t gm_sh1scn6dg8mpr[14];
extern const uint8_t gm_sh364b0j6boh5[14];
extern const uint8_t gm_sh3h2k0f6ktgl[13];
extern const uint8_t gm_sh3r0ji6563do[127];
extern const uint8_t gm_sh60fnu12bsq9[24];
extern const uint8_t gm_sh6h8rdicu443[23];
extern const uint8_t gm_sh7ph1cn9hahk[14];
extern const uint8_t gm_sh9ju7u678u0l[28];
extern const uint8_t gm_sh9oa60h76k1u[8];
extern const uint8_t gm_shanrrdljtv7g[4];
extern const uint8_t gm_shauoqbc8hgsg[4];
extern const uint8_t gm_shc8a6qgqrqaf[42];
extern const uint8_t gm_shdaclsij4ptp[6];
extern const uint8_t gm_shduoffa5u7ug[4];
extern const uint8_t gm_shgi3g6gdv99o[4];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shj1t0cb4970k[27];
extern const uint8_t gm_shmevjhqofrf3[94];
extern const uint8_t gm_shn9a2s1f1vl0[17];
extern const uint8_t gm_shnpduonp99d0[12];
extern const uint8_t gm_shquo2s3jci8a[42];
extern const uint8_t gm_shsisdh16t023[28];
extern const uint8_t gm_shvpku7ssg8d7[11];
extern const uint8_t gm_si4l87dl4tpkq[8];
extern const uint8_t gm_si5knpkeaqca7[137];
extern const uint8_t gm_si68mvbt2sjam[19];
extern const uint8_t gm_si79ifa4rrmhl[17];
extern const uint8_t gm_si7hg8a0jmhu5[3];
extern const uint8_t gm_si7qrooamq5ei[26];
extern const uint8_t gm_sic6g350stk7h[21];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sidiiakhbvqqi[9];
extern const uint8_t gm_sidtn67sdk4e0[7];
extern const uint8_t gm_sifqpftcv49j6[22];
extern const uint8_t gm_sig2adm7e9t55[79];
extern const uint8_t gm_sig89vu0mvqtm[19];
extern const uint8_t gm_siipob9mkm9hq[24];
extern const uint8_t gm_simh6hd7oitki[22];
extern const uint8_t gm_siopg3b55pic9[12];
extern const uint8_t gm_sioup6jsbm84g[10];
extern const uint8_t gm_siqsbrpca71dl[19];
extern const uint8_t gm_sitlbs33jqqal[2];
extern const uint8_t gm_siupt3h9siv5v[10];
extern const uint8_t gm_sius9pki5u4e3[5];
extern const uint8_t gm_siutkqu8g5ud8[9];
extern const uint8_t gm_sivr8g8c8o0kq[13];
extern const uint8_t gm_sj0kptrfbec99[3];
extern const uint8_t gm_sj2if4k4r1jer[8];
extern const uint8_t gm_sj53lcu5ne531[20];
extern const uint8_t gm_sj6ih18t5qqaf[36];
extern const uint8_t gm_sj6oj7rmit9sk[93];
extern const uint8_t gm_sj70rum4dd30i[18];
extern const uint8_t gm_sj7e2l95sfllk[48];
extern const uint8_t gm_sj7ekh5fmerq5[11];
extern const uint8_t gm_sj7kfef17i9q2[9];
extern const uint8_t gm_sj7osq6sb8i2r[108];
extern const uint8_t gm_sj90kfpommb4k[44];
extern const uint8_t gm_sj9krj49k3580[10];
extern const uint8_t gm_sjbjq95a18dio[44];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdp8sdklbijb[26];
extern const uint8_t gm_sje5ju3g50khr[13];
extern const uint8_t gm_sjef42qppvao3[5];
extern const uint8_t gm_sjfs8et3lk0l5[7];
extern const uint8_t gm_sjg14535b6ovp[41];
extern const uint8_t gm_sjg5j2pikm3b3[6];
extern const uint8_t gm_sjhccr3h0np2l[15];
extern const uint8_t gm_sjhqrnq2lvjcm[35];
extern const uint8_t gm_sjiao13m1cclm[24];
extern const uint8_t gm_sjk2q3c614jh7[84];
extern const uint8_t gm_sjk9nricijji8[45];
extern const uint8_t gm_sjl6g0cioc503[9];
extern const uint8_t gm_sjl83c3218sse[19];
extern const uint8_t gm_sjnv3p8t49clu[9];
extern const uint8_t gm_sjrrutdn3dhvh[3];
extern const uint8_t gm_sjsaqpo8dvqo2[82];
extern const uint8_t gm_sjsojd1o1489e[34];
extern const uint8_t gm_sjt80svms9hb2[5];
extern const uint8_t gm_sjvce3nh1tduh[149];
extern const uint8_t gm_sjviirpelj2et[26];
extern const uint8_t gm_sk0aaujkmprtl[35];
extern const uint8_t gm_sk0bf2ce2h62k[10];
extern const uint8_t gm_sk1gl0oknml68[18];
extern const uint8_t gm_sk30h53vgth78[23];
extern const uint8_t gm_sk5d5fbcb3pir[10];
extern const uint8_t gm_sk5vbnunk2sec[16];
extern const uint8_t gm_sk6889kd59up6[60];
extern const uint8_t gm_sk698gp5chukg[10];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk754qkda90si[6];
extern const uint8_t gm_sk7ci1bi2fpqu[13];
extern const uint8_t gm_sk7ckkvc4fg11[28];
extern const uint8_t gm_sk9jo4s16ifdk[9];
extern const uint8_t gm_skcto6psrjh96[28];
extern const uint8_t gm_ske6qr3raj7r9[24];
extern const uint8_t gm_skesaudrffe2q[55];
extern const uint8_t gm_ski66jdm8e243[9];
extern const uint8_t gm_skj1a463v050q[79];
extern const uint8_t gm_skjfb4faajq73[13];
extern const uint8_t gm_skkn17ehnj0b2[24];
extern const uint8_t gm_skkqaektdhkn1[29];
extern const uint8_t gm_skkvljkq130ke[15];
extern const uint8_t gm_skmq6kit541c7[6];
extern const uint8_t gm_skof48dte1s1o[13];
extern const uint8_t gm_skpepkrdit47b[11];
extern const uint8_t gm_skpghu6j8rgck[12];
extern const uint8_t gm_skr4l871ttakp[13];
extern const uint8_t gm_sks3574vqkb67[9];
extern const uint8_t gm_sksh6i7obnq40[8];
extern const uint8_t gm_skvfkb36fcm53[9];
extern const uint8_t gm_sl1vmn7v60mdn[6];
extern const uint8_t gm_sl37uvr16qsu8[11];
extern const uint8_t gm_sl4ilt8nbcp28[15];
extern const uint8_t gm_sl4p6vo2bm2sl[15];
extern const uint8_t gm_sl6b5b3hf34sr[9];
extern const uint8_t gm_sl6eotv49v54f[38];
extern const uint8_t gm_sl6km9um3tgfi[58];
extern const uint8_t gm_sl7cl2p91o7b5[55];
extern const uint8_t gm_sl88m8js9368j[39];
extern const uint8_t gm_sl923jgs8nvbg[15];
extern const uint8_t gm_slad86501rp5c[19];
extern const uint8_t gm_slcena1cf99lj[24];
extern const uint8_t gm_sld5pmb7t0r25[9];
extern const uint8_t gm_sldikqa9i70sm[52];
extern const uint8_t gm_sldjvqvpa1t8p[16];
extern const uint8_t gm_slfcjb9tfk917[27];
extern const uint8_t gm_slfn5huoi5r5n[12];
extern const uint8_t gm_slhcce48j5v82[37];
extern const uint8_t gm_slhm5kfb42dip[11];
extern const uint8_t gm_sljn8aau5qd4v[23];
extern const uint8_t gm_sljor9gn53lam[13];
extern const uint8_t gm_slkubuckp49ih[12];
extern const uint8_t gm_slnqcu8l15gll[12];
extern const uint8_t gm_slogp373o1rii[24];
extern const uint8_t gm_slqgeomhftr16[15];
extern const uint8_t gm_sltau19rt9o73[8];
extern const uint8_t gm_sltejl1fekbag[6];
extern const uint8_t gm_slv0l3penlcbn[59];
extern const uint8_t gm_slv9mko23s9sn[33];
extern const uint8_t gm_sm337p11h7spc[8];
extern const uint8_t gm_sm3o0uerjumpm[4];
extern const uint8_t gm_sm3sqa0e3amks[9];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_sm9funvq1222p[44];
extern const uint8_t gm_sm9s18g031hkb[13];
extern const uint8_t gm_smb26scn4pkm1[49];
extern const uint8_t gm_smbjf525bk9a0[20];
extern const uint8_t gm_smc2kdmn5qjql[113];
extern const uint8_t gm_smd81jcp0bga9[19];
extern const uint8_t gm_smf5jnr5ps1bl[5];
extern const uint8_t gm_smgbv7stmnf3g[5];
extern const uint8_t gm_smh12ad93nju6[45];
extern const uint8_t gm_smjdj58df6igl[8];
extern const uint8_t gm_smjvp084v6i1p[3];
extern const uint8_t gm_sml1jlm4abpm3[24];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smpmtloh1fun3[36];
extern const uint8_t gm_smr39cplkqb3n[51];
extern const uint8_t gm_smrba58613c3b[17];
extern const uint8_t gm_smsc5gshqt6cd[20];
extern const uint8_t gm_smsthechmbv21[17];
extern const uint8_t gm_smu4nr5vl9nmm[39];
extern const uint8_t gm_smviu3logd6du[4];
extern const uint8_t gm_sn1h26ucppu4i[110];
extern const uint8_t gm_sn2furlv6e7jl[4];
extern const uint8_t gm_sn4hcdaicdk2n[319];
extern const uint8_t gm_sn4ua1mltfudn[13];
extern const uint8_t gm_sn5f6h6alcm9q[12];
extern const uint8_t gm_sn5ntorhqodmg[39];
extern const uint8_t gm_sn5sjb95plsev[27];
extern const uint8_t gm_snas2pfnujj1i[15];
extern const uint8_t gm_snbprui8n4trp[17];
extern const uint8_t gm_snf9ak4s55usv[18];
extern const uint8_t gm_snh0sl2cdagdn[13];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snoj0t5lf2lht[4];
extern const uint8_t gm_snqbh8eqcn135[17];
extern const uint8_t gm_snqmbfl2fr85m[17];
extern const uint8_t gm_snqvo5bgc2fch[8];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_sntcuckn2krlt[72];
extern const uint8_t gm_snti96ut68ga4[120];
extern const uint8_t gm_snuadcbi5e786[15];
extern const uint8_t gm_snuinkttlbd28[14];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snvldulppvqal[23];
extern const uint8_t gm_snvqfpv571j0h[32];
extern const uint8_t gm_so1jvf7g8en80[26];
extern const uint8_t gm_so31suo0f62pk[13];
extern const uint8_t gm_so3oq96gr0k5r[10];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so52kt3fm9a5k[187];
extern const uint8_t gm_so81pe3qfh0hc[15];
extern const uint8_t gm_so8fkrgrobcsk[9];
extern const uint8_t gm_so9452qltkdlh[27];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_sobumja6poqii[13];
extern const uint8_t gm_sof8fp7utfghv[85];
extern const uint8_t gm_soft3ordeghp1[17];
extern const uint8_t gm_soieg2e552k1j[31];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_sojpbm4f7rq5f[29];
extern const uint8_t gm_sokol7c4qt12p[6];
extern const uint8_t gm_solagrm41ggme[33];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_som446v3b5hhj[176];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_sono5n5lrjd7h[10];
extern const uint8_t gm_soo4rtckloi4d[13];
extern const uint8_t gm_soqr0md31pcm7[38];
extern const uint8_t gm_sos40igebm3f3[68];
extern const uint8_t gm_sosa5l0k6d34c[15];
extern const uint8_t gm_southrlg4k72m[6];
extern const uint8_t gm_sovc43d45he5a[21];
extern const uint8_t gm_sp0doh9njf7i3[27];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp0p0g46490o0[24];
extern const uint8_t gm_sp1cp5r33mer0[14];
extern const uint8_t gm_sp3jmpmb6sldf[5];
extern const uint8_t gm_sp6oikjubf9mg[7];
extern const uint8_t gm_sp8o48ld4n4jq[24];
extern const uint8_t gm_sp8vnj37dd7ds[7];
extern const uint8_t gm_spbhhmdbp335u[4];
extern const uint8_t gm_spbvs3aa34vln[15];
extern const uint8_t gm_spd3rfk05jq9n[32];
extern const uint8_t gm_spe8vb31u5qu0[5];
extern const uint8_t gm_spg4d1df6jnji[7];
extern const uint8_t gm_spg6s3e4lci26[10];
extern const uint8_t gm_spgt2nbblhu8j[9];
extern const uint8_t gm_sph7b9vbs2blm[98];
extern const uint8_t gm_sphr6fu31dtrl[3];
extern const uint8_t gm_spic2fa42u00e[19];
extern const uint8_t gm_spiov306ab2eh[10];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spkgb882eim6u[10];
extern const uint8_t gm_spm6tgoorr19q[29];
extern const uint8_t gm_spmp7ok3h3mlq[11];
extern const uint8_t gm_spmv5l6cklh5d[18];
extern const uint8_t gm_spn2ndrnbok71[34];
extern const uint8_t gm_spncc9hduhmp8[33];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_sppif3gn94tbq[8];
extern const uint8_t gm_spqqkr6igks2d[28];
extern const uint8_t gm_sps94d2dd3g7k[44];
extern const uint8_t gm_sptdha4k0lqe6[55];
extern const uint8_t gm_sptjupp93c9n4[56];
extern const uint8_t gm_spv8m2lsihcg7[16];
extern const uint8_t gm_spv9savsu9h0b[4];
extern const uint8_t gm_spv9v3qqhtvr3[12];
extern const uint8_t gm_sq0573h7j28rq[23];
extern const uint8_t gm_sq0pl92g4hdc6[47];
extern const uint8_t gm_sq2cbiau3hhqs[11];
extern const uint8_t gm_sq3gttsb9r06s[11];
extern const uint8_t gm_sq44pip3d42v7[43];
extern const uint8_t gm_sq77ose3aa457[24];
extern const uint8_t gm_sq7k2sk4t9rbi[11];
extern const uint8_t gm_sq94cop5evc92[18];
extern const uint8_t gm_sq9ir3ha51jdh[24];
extern const uint8_t gm_sqaek8776r3c5[9];
extern const uint8_t gm_sqbuqmutur6lc[16];
extern const uint8_t gm_sqefppq1so38u[21];
extern const uint8_t gm_sqf8p2ta2rpeb[13];
extern const uint8_t gm_sqf9pgeqvvbb4[77];
extern const uint8_t gm_sqhkrul9t68sa[8];
extern const uint8_t gm_sqhqlj2oc6h5k[20];
extern const uint8_t gm_sqjl5ctt5ah23[8];
extern const uint8_t gm_sqljkj8r253om[7];
extern const uint8_t gm_sqme2g4a016kr[86];
extern const uint8_t gm_sqmomruhb75c5[8];
extern const uint8_t gm_sqofj6305nq58[8];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqp19rc6ncseh[60];
extern const uint8_t gm_sqqajgod2bb4o[4];
extern const uint8_t gm_sqr7bbkspoq6u[123];
extern const uint8_t gm_sqrv3igf39742[6];
extern const uint8_t gm_sqt833mkm755s[12];
extern const uint8_t gm_sqtdrs7a8a9fj[5];
extern const uint8_t gm_sqtomu4j7hl3d[6];
extern const uint8_t gm_sqtvhnbm32dvp[23];
extern const uint8_t gm_squv0it4nn4a2[14];
extern const uint8_t gm_sqv6e5e2cne7b[59];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr26j6lp0gfqo[11];
extern const uint8_t gm_sr44oukgimglr[23];
extern const uint8_t gm_sr4c08clmjc1o[6];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr56mr8nmdqbt[5];
extern const uint8_t gm_sr64vq6s9ci7q[35];
extern const uint8_t gm_sr6b2mblh2jam[223];
extern const uint8_t gm_sr9uf1l734d81[12];
extern const char gm_src2odv5tht4lj8[];
extern const char gm_src4ovkgq9rgmum[];
extern const char gm_src52q23iitpabs[];
extern const char gm_srcavbheg5nq9nl[];
extern const char gm_srcbolq9au959ov[];
extern const char gm_srccr53ejqr1dde[];
extern const uint8_t gm_srcf8l485c5uq[10];
extern const char gm_srcfa3vclj60ege[];
extern const char gm_srchhdunc42909u[];
extern const char gm_srcismcavhg9rl5[];
extern const char gm_srcj10g653a00lt[];
extern const char gm_srcljn8aau5qd4v[];
extern const char gm_srcm2bronu107ea[];
extern const char gm_srcmeaag4q4qrjl[];
extern const char gm_srcn4uur2c1j8lu[];
extern const char gm_srcod98slk3vnra[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcp1pl693rgtdc[];
extern const char gm_srcpsceljs9unl1[];
extern const char gm_srcseljft758gtd[];
extern const char gm_srcsffver18si54[];
extern const char gm_srcthcl30ds360i[];
extern const char gm_srcuktvltncsesc[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_sreuoji88hidq[131];
extern const uint8_t gm_srgomhqckrjuc[10];
extern const uint8_t gm_srji1enk20v8f[21];
extern const uint8_t gm_srnn7fn5ngpbk[17];
extern const uint8_t gm_srntlv7ksi1vk[16];
extern const uint8_t gm_srok3f5iht8q8[23];
extern const uint8_t gm_srp5cji88najc[10];
extern const uint8_t gm_srp6tpaiaeunu[8];
extern const uint8_t gm_srq25fqvivo2q[73];
extern const uint8_t gm_srramd997nju1[39];
extern const uint8_t gm_srrkjtivok8h4[9];
extern const uint8_t gm_srru08fvlq5r0[19];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_srs49bamrcusb[22];
extern const uint8_t gm_srseag2mc3c6u[115];
extern const uint8_t gm_srthtvs2627tn[29];
extern const uint8_t gm_sruees1a7v0hs[47];
extern const uint8_t gm_sruq3cf9ro3q2[66];
extern const uint8_t gm_srvgp776ipjtg[30];
extern const uint8_t gm_ss2mr550eav86[14];
extern const uint8_t gm_ss308e7joejdo[13];
extern const uint8_t gm_ss4tls6jr9q3m[10];
extern const uint8_t gm_ss65l437bk9mh[74];
extern const uint8_t gm_ss88mk7b1rh87[18];
extern const uint8_t gm_ss8em0v7lfkr2[43];
extern const uint8_t gm_ss8lvrvkhracl[21];
extern const uint8_t gm_ssao50s66pj11[8];
extern const uint8_t gm_sscsdlec4a8vt[18];
extern const uint8_t gm_ssdi9g220if8h[2];
extern const uint8_t gm_ssjhh9bdn23jf[17];
extern const uint8_t gm_ssjpne8pvea7e[23];
extern const uint8_t gm_ssk4a01soguqj[7];
extern const uint8_t gm_sskmdsnq9bigv[10];
extern const uint8_t gm_ssm0uv26768l3[27];
extern const uint8_t gm_ssnn9u3skptri[75];
extern const uint8_t gm_sso5146mra52j[18];
extern const uint8_t gm_ssql9980vrfs8[21];
extern const uint8_t gm_ssqmgnf1snsdj[8];
extern const uint8_t gm_ssr3n7oenqiui[13];
extern const uint8_t gm_ssrq4cnmtqbuh[83];
extern const uint8_t gm_st1pc9bsku00q[9];
extern const uint8_t gm_st2tqp657i86j[8];
extern const uint8_t gm_st3rinvb6uq73[35];
extern const uint8_t gm_st3sn3mge9rtp[39];
extern const uint8_t gm_st4bliqvgaqre[127];
extern const uint8_t gm_st4c97p4hek1p[27];
extern const uint8_t gm_st5l3qgm06gag[18];
extern const uint8_t gm_st5m8p9gv610i[12];
extern const uint8_t gm_st68urebqr4l9[8];
extern const uint8_t gm_st92e02eptd2q[50];
extern const uint8_t gm_ste2c9ch6037f[10];
extern const uint8_t gm_stf78sip9123r[58];
extern const uint8_t gm_stgav1sk1eq6u[59];
extern const uint8_t gm_stghmvb237pbc[68];
extern const uint8_t gm_stgra1esdnhlk[12];
extern const uint8_t gm_stjei6jfiba56[5];
extern const uint8_t gm_stobu0djed6ck[10];
extern const uint8_t gm_stomts41b7rc3[5];
extern const uint8_t gm_stuafrcojsc0h[249];
extern const uint8_t gm_stuutd7nfq21h[3];
extern const uint8_t gm_stvci3fthpt8h[47];
extern const uint8_t gm_su3j467gt9vk3[14];
extern const uint8_t gm_su3sef888krmb[22];
extern const uint8_t gm_su7f9sbon2vv7[6];
extern const uint8_t gm_sua4hqf3te7mn[15];
extern const uint8_t gm_suaek0bfou9a6[14];
extern const uint8_t gm_subooh4o3q12i[12];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_sueq72i41nnke[33];
extern const uint8_t gm_suh0878eve8t9[10];
extern const uint8_t gm_suidg89j7tg2d[5];
extern const uint8_t gm_suk4smocgp7ip[54];
extern const uint8_t gm_suki713bapaoe[7];
extern const uint8_t gm_sukitf61448ms[14];
extern const uint8_t gm_sulgkejn2inql[7];
extern const uint8_t gm_sup67cuqst8bs[8];
extern const uint8_t gm_sus2pjl36h2nd[10];
extern const uint8_t gm_suskhmu5llblc[67];
extern const uint8_t gm_suv79odpsscph[8];
extern const uint8_t gm_sv10m8g115ng3[59];
extern const uint8_t gm_sv1m05cs5u8tg[5];
extern const uint8_t gm_sv37f1q5tdoos[19];
extern const uint8_t gm_sv44h36stbh8s[7];
extern const uint8_t gm_sv88crr1q89vj[5];
extern const uint8_t gm_sv9p44pp2n1jk[10];
extern const uint8_t gm_svae78ln902d9[116];
extern const uint8_t gm_sveg1mb15s1b2[18];
extern const uint8_t gm_svfcida1o1pq3[7];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_svhrunnoq17se[51];
extern const uint8_t gm_svkleo8hhv87n[4];
extern const uint8_t gm_svksed7nkdegg[25];
extern const uint8_t gm_svl4l2v56ma30[8];
extern const uint8_t gm_svlu840bnmh08[10];
extern const uint8_t gm_svn94halp7d1n[22];
extern const uint8_t gm_svq539fg740gg[7];
extern const uint8_t gm_svqimbi3brgsl[16];
extern const uint8_t gm_svr1kffiohqd7[11];
extern const uint8_t gm_svs91tvrok38m[7];
extern const uint8_t gm_svth7kg659g2i[13];
extern const uint8_t gm_svu9pa07vreqt[14];
extern const gm_tmpl gm_tpl01fkj9ukhaa3;
extern const uint32_t gm_tpl01fkj9ukhaa3_i[];
extern const gm_tmpl_piece gm_tpl01fkj9ukhaa3_p[];
extern const gm_spec *const gm_tpl01fkj9ukhaa3_s[];
extern const gm_tmpl gm_tpl04hr2npsr626;
extern const uint32_t gm_tpl04hr2npsr626_i[];
extern const gm_tmpl_piece gm_tpl04hr2npsr626_p[];
extern const gm_spec *const gm_tpl04hr2npsr626_s[];
extern const gm_tmpl gm_tpl09kglfpefe8i;
extern const uint32_t gm_tpl09kglfpefe8i_i[];
extern const gm_tmpl_piece gm_tpl09kglfpefe8i_p[];
extern const gm_spec *const gm_tpl09kglfpefe8i_s[];
extern const uint32_t gm_tpl09r2acmjpthi_i[];
extern const uint32_t gm_tpl0c7sat2t7j6v_i[];
extern const gm_spec *const gm_tpl0e2i60vm7gtr_s[];
extern const gm_tmpl_piece gm_tpl0eln6evo1vf9_p[];
extern const gm_spec *const gm_tpl0euitr9hdia5_s[];
extern const gm_tmpl_piece gm_tpl0hj8n522c0jr_p[];
extern const gm_tmpl_piece gm_tpl0i3m534oiqrt_p[];
extern const gm_spec *const gm_tpl0ke3r8fiia4r_s[];
extern const gm_spec *const gm_tpl0nkr24e0pbov_s[];
extern const uint32_t gm_tpl0o9c14r51hfo_i[];
extern const gm_spec *const gm_tpl0o9c14r51hfo_s[];
extern const gm_tmpl_piece gm_tpl0oli8trq10sp_p[];
extern const gm_tmpl_piece gm_tpl0p9msdiklpek_p[];
extern const gm_spec *const gm_tpl0pd502nvjf7a_s[];
extern const gm_tmpl gm_tpl0sb47rg6hcij;
extern const uint32_t gm_tpl0sb47rg6hcij_i[];
extern const gm_tmpl_piece gm_tpl0sb47rg6hcij_p[];
extern const gm_spec *const gm_tpl0sb47rg6hcij_s[];
extern const uint32_t gm_tpl13591hp4g6qh_i[];
extern const gm_tmpl gm_tpl14n6ndgi62j1;
extern const uint32_t gm_tpl14n6ndgi62j1_i[];
extern const gm_tmpl_piece gm_tpl14n6ndgi62j1_p[];
extern const gm_spec *const gm_tpl14n6ndgi62j1_s[];
extern const gm_tmpl_piece gm_tpl17t0pmu1kh1u_p[];
extern const gm_spec *const gm_tpl1b6i0i4ofgst_s[];
extern const gm_spec *const gm_tpl1c171lb88cdd_s[];
extern const gm_tmpl gm_tpl1g7tc1f10noh;
extern const uint32_t gm_tpl1g7tc1f10noh_i[];
extern const gm_tmpl_piece gm_tpl1g7tc1f10noh_p[];
extern const gm_spec *const gm_tpl1g7tc1f10noh_s[];
extern const gm_tmpl gm_tpl1jdo63itgjkn;
extern const uint32_t gm_tpl1jdo63itgjkn_i[];
extern const gm_tmpl_piece gm_tpl1jdo63itgjkn_p[];
extern const gm_spec *const gm_tpl1jdo63itgjkn_s[];
extern const gm_tmpl_piece gm_tpl1nqa0en23gvp_p[];
extern const gm_tmpl_piece gm_tpl1o8uodh0pvjc_p[];
extern const gm_spec *const gm_tpl1okik3clcoee_s[];
extern const gm_tmpl_piece gm_tpl1oodsdaf08oj_p[];
extern const uint32_t gm_tpl1os40ii1iecn_i[];
extern const uint32_t gm_tpl1rdf0mm7rjgv_i[];
extern const uint32_t gm_tpl1rl5q0rqbd7p_i[];
extern const gm_tmpl gm_tpl1u8koiam5nmo;
extern const uint32_t gm_tpl1u8koiam5nmo_i[];
extern const gm_tmpl_piece gm_tpl1u8koiam5nmo_p[];
extern const gm_spec *const gm_tpl1u8koiam5nmo_s[];
extern const gm_tmpl gm_tpl1vbgcviqausd;
extern const uint32_t gm_tpl1vbgcviqausd_i[];
extern const gm_tmpl_piece gm_tpl1vbgcviqausd_p[];
extern const gm_spec *const gm_tpl1vbgcviqausd_s[];
extern const gm_tmpl_piece gm_tpl20a4acojo21c_p[];
extern const uint32_t gm_tpl21i1s6vvb3m4_i[];
extern const gm_tmpl gm_tpl24akea6083ka;
extern const uint32_t gm_tpl24akea6083ka_i[];
extern const gm_tmpl_piece gm_tpl24akea6083ka_p[];
extern const gm_spec *const gm_tpl24akea6083ka_s[];
extern const gm_tmpl gm_tpl2a8tmpvk11vt;
extern const uint32_t gm_tpl2a8tmpvk11vt_i[];
extern const gm_tmpl_piece gm_tpl2a8tmpvk11vt_p[];
extern const gm_spec *const gm_tpl2a8tmpvk11vt_s[];
extern const uint32_t gm_tpl2aca96qot4p8_i[];
extern const uint32_t gm_tpl2cg0ghfdkfbm_i[];
extern const gm_tmpl_piece gm_tpl2d8hdhnr24pd_p[];
extern const gm_tmpl gm_tpl2dnrl9bvc2hf;
extern const uint32_t gm_tpl2dnrl9bvc2hf_i[];
extern const gm_tmpl_piece gm_tpl2dnrl9bvc2hf_p[];
extern const gm_spec *const gm_tpl2dnrl9bvc2hf_s[];
extern const gm_tmpl_piece gm_tpl2elhnsa5eket_p[];
extern const gm_tmpl gm_tpl2f9qqcjkh29p;
extern const uint32_t gm_tpl2f9qqcjkh29p_i[];
extern const gm_tmpl_piece gm_tpl2f9qqcjkh29p_p[];
extern const gm_spec *const gm_tpl2f9qqcjkh29p_s[];
extern const gm_tmpl_piece gm_tpl2fcbm03ka11j_p[];
extern const uint32_t gm_tpl2fh423sp4pd0_i[];
extern const gm_tmpl_piece gm_tpl2fh423sp4pd0_p[];
extern const gm_tmpl_piece gm_tpl2lqr5lnbpsvm_p[];
extern const uint32_t gm_tpl2qrjfa8j0fl5_i[];
extern const gm_tmpl_piece gm_tpl2s7fpgand9gc_p[];
extern const uint32_t gm_tpl2t32b8pbge3k_i[];
extern const gm_tmpl_piece gm_tpl2utldc2k4g4b_p[];
extern const uint32_t gm_tpl33jf6q62dk07_i[];
extern const gm_tmpl_piece gm_tpl344kemfor61g_p[];
extern const gm_tmpl gm_tpl36bd3ievounm;
extern const uint32_t gm_tpl36bd3ievounm_i[];
extern const gm_tmpl_piece gm_tpl36bd3ievounm_p[];
extern const gm_spec *const gm_tpl36bd3ievounm_s[];
extern const gm_spec *const gm_tpl37tn8qet01om_s[];
extern const gm_tmpl_piece gm_tpl3g6m615e5f14_p[];
extern const gm_tmpl gm_tpl3gep2a57gf23;
extern const uint32_t gm_tpl3gep2a57gf23_i[];
extern const gm_tmpl_piece gm_tpl3gep2a57gf23_p[];
extern const gm_spec *const gm_tpl3gep2a57gf23_s[];
extern const gm_spec *const gm_tpl3jlrgt0cfgj3_s[];
extern const gm_tmpl gm_tpl3lpe5kp3g9ir;
extern const uint32_t gm_tpl3lpe5kp3g9ir_i[];
extern const gm_tmpl_piece gm_tpl3lpe5kp3g9ir_p[];
extern const gm_spec *const gm_tpl3lpe5kp3g9ir_s[];
extern const uint32_t gm_tpl3mo5h6o03fol_i[];
extern const gm_tmpl_piece gm_tpl3mo5h6o03fol_p[];
extern const uint32_t gm_tpl3tkekujl97kv_i[];
extern const gm_tmpl gm_tpl3vthgbavjas4;
extern const uint32_t gm_tpl3vthgbavjas4_i[];
extern const gm_tmpl_piece gm_tpl3vthgbavjas4_p[];
extern const gm_spec *const gm_tpl3vthgbavjas4_s[];
extern const uint32_t gm_tpl4524ekle00ud_i[];
extern const gm_tmpl gm_tpl4561ar79q0c0;
extern const uint32_t gm_tpl4561ar79q0c0_i[];
extern const gm_tmpl_piece gm_tpl4561ar79q0c0_p[];
extern const gm_spec *const gm_tpl4561ar79q0c0_s[];
extern const uint32_t gm_tpl45q9srugpqts_i[];
extern const gm_tmpl gm_tpl461nvut9qmgp;
extern const uint32_t gm_tpl461nvut9qmgp_i[];
extern const gm_tmpl_piece gm_tpl461nvut9qmgp_p[];
extern const gm_spec *const gm_tpl461nvut9qmgp_s[];
extern const gm_tmpl gm_tpl46q9qc00shi4;
extern const uint32_t gm_tpl46q9qc00shi4_i[];
extern const gm_tmpl_piece gm_tpl46q9qc00shi4_p[];
extern const gm_spec *const gm_tpl46q9qc00shi4_s[];
extern const gm_tmpl gm_tpl499l2fj2qs8e;
extern const uint32_t gm_tpl499l2fj2qs8e_i[];
extern const gm_tmpl_piece gm_tpl499l2fj2qs8e_p[];
extern const gm_spec *const gm_tpl499l2fj2qs8e_s[];
extern const gm_tmpl gm_tpl4agmckd5aebn;
extern const uint32_t gm_tpl4agmckd5aebn_i[];
extern const gm_tmpl_piece gm_tpl4agmckd5aebn_p[];
extern const gm_spec *const gm_tpl4agmckd5aebn_s[];
extern const gm_spec *const gm_tpl4ivrecg9ncdu_s[];
extern const uint32_t gm_tpl4npct6bth1c7_i[];
extern const gm_spec *const gm_tpl4o9g8c43tino_s[];
extern const uint32_t gm_tpl4r3nb3bvll23_i[];
extern const gm_tmpl gm_tpl4s6jv60d1ova;
extern const uint32_t gm_tpl4s6jv60d1ova_i[];
extern const gm_tmpl_piece gm_tpl4s6jv60d1ova_p[];
extern const gm_spec *const gm_tpl4s6jv60d1ova_s[];
extern const gm_spec *const gm_tpl4sdckuvlf4dl_s[];
extern const gm_tmpl gm_tpl500h9j75csqa;
extern const uint32_t gm_tpl500h9j75csqa_i[];
extern const gm_tmpl_piece gm_tpl500h9j75csqa_p[];
extern const gm_spec *const gm_tpl500h9j75csqa_s[];
extern const gm_tmpl gm_tpl52qe1v3f7tr8;
extern const uint32_t gm_tpl52qe1v3f7tr8_i[];
extern const gm_tmpl_piece gm_tpl52qe1v3f7tr8_p[];
extern const gm_spec *const gm_tpl52qe1v3f7tr8_s[];
extern const uint32_t gm_tpl5536lp5da6eq_i[];
extern const gm_tmpl_piece gm_tpl56mvlv70ecs8_p[];
extern const gm_tmpl gm_tpl56vg2jjplgvg;
extern const uint32_t gm_tpl56vg2jjplgvg_i[];
extern const gm_tmpl_piece gm_tpl56vg2jjplgvg_p[];
extern const gm_spec *const gm_tpl56vg2jjplgvg_s[];
extern const gm_tmpl_piece gm_tpl57akedje4fqc_p[];
extern const gm_tmpl gm_tpl59r7h6035548;
extern const uint32_t gm_tpl59r7h6035548_i[];
extern const gm_tmpl_piece gm_tpl59r7h6035548_p[];
extern const gm_spec *const gm_tpl59r7h6035548_s[];
extern const gm_spec *const gm_tpl59s4m8f706c9_s[];
extern const gm_tmpl gm_tpl5a7qf3e2brk4;
extern const uint32_t gm_tpl5a7qf3e2brk4_i[];
extern const gm_tmpl_piece gm_tpl5a7qf3e2brk4_p[];
extern const gm_spec *const gm_tpl5a7qf3e2brk4_s[];
extern const gm_tmpl gm_tpl5bktimg3r1ni;
extern const uint32_t gm_tpl5bktimg3r1ni_i[];
extern const gm_tmpl_piece gm_tpl5bktimg3r1ni_p[];
extern const gm_spec *const gm_tpl5bktimg3r1ni_s[];
extern const gm_tmpl_piece gm_tpl5d3ksa1ntdkn_p[];
extern const gm_tmpl gm_tpl5fhcgp5i42cd;
extern const uint32_t gm_tpl5fhcgp5i42cd_i[];
extern const gm_tmpl_piece gm_tpl5fhcgp5i42cd_p[];
extern const gm_spec *const gm_tpl5fhcgp5i42cd_s[];
extern const gm_tmpl_piece gm_tpl5gt902348obb_p[];
extern const gm_tmpl gm_tpl5hoqa36vdivk;
extern const gm_tmpl_piece gm_tpl5hoqa36vdivk_p[];
extern const gm_tmpl gm_tpl5idbni8n88m7;
extern const uint32_t gm_tpl5idbni8n88m7_i[];
extern const gm_tmpl_piece gm_tpl5idbni8n88m7_p[];
extern const gm_spec *const gm_tpl5idbni8n88m7_s[];
extern const gm_spec *const gm_tpl5jb9rn2u95g6_s[];
extern const gm_tmpl gm_tpl5jffirbo3a3v;
extern const uint32_t gm_tpl5jffirbo3a3v_i[];
extern const gm_tmpl_piece gm_tpl5jffirbo3a3v_p[];
extern const gm_spec *const gm_tpl5jffirbo3a3v_s[];
extern const uint32_t gm_tpl5kgb1tfsut02_i[];
extern const gm_tmpl_piece gm_tpl5n5ddjmjlhjb_p[];
extern const gm_tmpl_piece gm_tpl5pglutm4vnbh_p[];
extern const gm_tmpl gm_tpl6186pbdul6ge;
extern const uint32_t gm_tpl6186pbdul6ge_i[];
extern const gm_tmpl_piece gm_tpl6186pbdul6ge_p[];
extern const gm_spec *const gm_tpl6186pbdul6ge_s[];
extern const gm_tmpl_piece gm_tpl61n2hscg0et2_p[];
extern const uint32_t gm_tpl63q0okjspir3_i[];
extern const gm_tmpl_piece gm_tpl63q0okjspir3_p[];
extern const uint32_t gm_tpl68oh02lfq7s5_i[];
extern const gm_spec *const gm_tpl69qlgb4nvkqp_s[];
extern const gm_tmpl_piece gm_tpl6aun18n95934_p[];
extern const uint32_t gm_tpl6bbk9j7tkvf7_i[];
extern const gm_spec *const gm_tpl6d7dqphpmhs7_s[];
extern const gm_spec *const gm_tpl6e64glr8mpiv_s[];
extern const uint32_t gm_tpl6gc9e2atg845_i[];
extern const gm_spec *const gm_tpl6m8ee83kb2vt_s[];
extern const uint32_t gm_tpl6nogrqoer8f6_i[];
extern const gm_tmpl gm_tpl6nq0lpkkblpc;
extern const uint32_t gm_tpl6nq0lpkkblpc_i[];
extern const gm_tmpl_piece gm_tpl6nq0lpkkblpc_p[];
extern const gm_spec *const gm_tpl6nq0lpkkblpc_s[];
extern const gm_tmpl gm_tpl6o3cbplf6tkv;
extern const uint32_t gm_tpl6o3cbplf6tkv_i[];
extern const gm_tmpl_piece gm_tpl6o3cbplf6tkv_p[];
extern const gm_spec *const gm_tpl6o3cbplf6tkv_s[];
extern const gm_tmpl gm_tpl6ou7bec1fkae;
extern const uint32_t gm_tpl6ou7bec1fkae_i[];
extern const gm_tmpl_piece gm_tpl6ou7bec1fkae_p[];
extern const gm_spec *const gm_tpl6ou7bec1fkae_s[];
extern const gm_tmpl_piece gm_tpl6pohii1e8pbg_p[];
extern const gm_spec *const gm_tpl6qn0lh1bihvs_s[];
extern const gm_tmpl gm_tpl6rgl0akrj87c;
extern const uint32_t gm_tpl6rgl0akrj87c_i[];
extern const gm_tmpl_piece gm_tpl6rgl0akrj87c_p[];
extern const gm_spec *const gm_tpl6rgl0akrj87c_s[];
extern const gm_tmpl_piece gm_tpl6s7ufou2uts6_p[];
extern const gm_spec *const gm_tpl6skdtj6qlkmd_s[];
extern const gm_tmpl gm_tpl6u21hsinpli4;
extern const uint32_t gm_tpl6u21hsinpli4_i[];
extern const gm_tmpl_piece gm_tpl6u21hsinpli4_p[];
extern const gm_spec *const gm_tpl6u21hsinpli4_s[];
extern const gm_tmpl gm_tpl6vbod7vja73l;
extern const uint32_t gm_tpl6vbod7vja73l_i[];
extern const gm_tmpl_piece gm_tpl6vbod7vja73l_p[];
extern const gm_spec *const gm_tpl6vbod7vja73l_s[];
extern const gm_tmpl gm_tpl72mtfkpkabvi;
extern const uint32_t gm_tpl72mtfkpkabvi_i[];
extern const gm_tmpl_piece gm_tpl72mtfkpkabvi_p[];
extern const gm_spec *const gm_tpl72mtfkpkabvi_s[];
extern const gm_tmpl_piece gm_tpl76mlv2nmth18_p[];
extern const gm_spec *const gm_tpl78lk9ugsmc0b_s[];
extern const uint32_t gm_tpl7avuc618ph2c_i[];
extern const uint32_t gm_tpl7bbfeces83t7_i[];
extern const gm_spec *const gm_tpl7bbfeces83t7_s[];
extern const gm_tmpl gm_tpl7cjap0b34jjm;
extern const uint32_t gm_tpl7cjap0b34jjm_i[];
extern const gm_tmpl_piece gm_tpl7cjap0b34jjm_p[];
extern const gm_spec *const gm_tpl7cjap0b34jjm_s[];
extern const gm_spec *const gm_tpl7kdhh1egc9gc_s[];
extern const gm_tmpl gm_tpl7kgo5i3aumd2;
extern const uint32_t gm_tpl7kgo5i3aumd2_i[];
extern const gm_tmpl_piece gm_tpl7kgo5i3aumd2_p[];
extern const gm_spec *const gm_tpl7kgo5i3aumd2_s[];
extern const gm_tmpl_piece gm_tpl7medmjmlvos1_p[];
extern const gm_tmpl_piece gm_tpl7oj2vfshts60_p[];
extern const gm_spec *const gm_tpl81nunf5qvo6u_s[];
extern const gm_tmpl gm_tpl83cs07slead4;
extern const uint32_t gm_tpl83cs07slead4_i[];
extern const gm_tmpl_piece gm_tpl83cs07slead4_p[];
extern const gm_spec *const gm_tpl83cs07slead4_s[];
extern const gm_tmpl gm_tpl83rrg6kuoi28;
extern const uint32_t gm_tpl83rrg6kuoi28_i[];
extern const gm_tmpl_piece gm_tpl83rrg6kuoi28_p[];
extern const gm_spec *const gm_tpl83rrg6kuoi28_s[];
extern const uint32_t gm_tpl84r77qupuujj_i[];
extern const gm_tmpl gm_tpl84s3o9ou695u;
extern const uint32_t gm_tpl84s3o9ou695u_i[];
extern const gm_tmpl_piece gm_tpl84s3o9ou695u_p[];
extern const gm_spec *const gm_tpl84s3o9ou695u_s[];
extern const gm_tmpl_piece gm_tpl85p2q6ermgga_p[];
extern const gm_tmpl gm_tpl86k45u9dgetl;
extern const uint32_t gm_tpl86k45u9dgetl_i[];
extern const gm_tmpl_piece gm_tpl86k45u9dgetl_p[];
extern const gm_spec *const gm_tpl86k45u9dgetl_s[];
extern const uint32_t gm_tpl86pqqgq5ch0o_i[];
extern const uint32_t gm_tpl87nh31l9js4u_i[];
extern const gm_tmpl gm_tpl87um69vt0amn;
extern const uint32_t gm_tpl87um69vt0amn_i[];
extern const gm_tmpl_piece gm_tpl87um69vt0amn_p[];
extern const gm_spec *const gm_tpl87um69vt0amn_s[];
extern const gm_spec *const gm_tpl8c0nr5c8mas7_s[];
extern const gm_spec *const gm_tpl8eifhruu514e_s[];
extern const gm_tmpl_piece gm_tpl8eucsm7tjmm0_p[];
extern const gm_spec *const gm_tpl8eucsm7tjmm0_s[];
extern const gm_tmpl_piece gm_tpl8gtkip9ins8o_p[];
extern const gm_tmpl_piece gm_tpl8iuhrj726dhf_p[];
extern const uint32_t gm_tpl8nmc259qeh4g_i[];
extern const gm_tmpl gm_tpl953juq2iaklp;
extern const uint32_t gm_tpl953juq2iaklp_i[];
extern const gm_tmpl_piece gm_tpl953juq2iaklp_p[];
extern const gm_spec *const gm_tpl953juq2iaklp_s[];
extern const uint32_t gm_tpl9aakii48cq8t_i[];
extern const gm_tmpl gm_tpl9ag92r71r0vm;
extern const uint32_t gm_tpl9ag92r71r0vm_i[];
extern const gm_tmpl_piece gm_tpl9ag92r71r0vm_p[];
extern const gm_spec *const gm_tpl9ag92r71r0vm_s[];
extern const uint32_t gm_tpl9cnfdsdh5t3p_i[];
extern const uint32_t gm_tpl9fvss98clvrp_i[];
extern const uint32_t gm_tpl9j6430b38k4f_i[];
extern const gm_tmpl gm_tpl9jjhckj7f3cl;
extern const uint32_t gm_tpl9jjhckj7f3cl_i[];
extern const gm_tmpl_piece gm_tpl9jjhckj7f3cl_p[];
extern const gm_spec *const gm_tpl9jjhckj7f3cl_s[];
extern const uint32_t gm_tpl9ljuo8s7738q_i[];
extern const gm_spec *const gm_tpl9q5j6bisf2fa_s[];
extern const gm_spec *const gm_tpl9rp34se77v4o_s[];
extern const uint32_t gm_tpl9sh9d989om94_i[];
extern const gm_tmpl_piece gm_tpl9sh9d989om94_p[];
extern const gm_tmpl_piece gm_tpla1i8rr6vfju7_p[];
extern const gm_tmpl_piece gm_tpla2agpt5tr41d_p[];
extern const gm_tmpl_piece gm_tpla4cngvjmhtfi_p[];
extern const gm_tmpl_piece gm_tpla4jdv6pnguh4_p[];
extern const uint32_t gm_tpla8ot4g3krbve_i[];
extern const uint32_t gm_tplablvqji1bpu7_i[];
extern const uint32_t gm_tplakqm038i3loo_i[];
extern const uint32_t gm_tplancpnb63qiq5_i[];
extern const gm_tmpl_piece gm_tplap4dl087fd4l_p[];
extern const uint32_t gm_tplaq7jlj8i0s87_i[];
extern const gm_tmpl_piece gm_tplb043ibme104j_p[];
extern const gm_spec *const gm_tplb043ibme104j_s[];
extern const gm_spec *const gm_tplb2ihdc8dbskd_s[];
extern const gm_spec *const gm_tplb2s3lfi50rhi_s[];
extern const gm_tmpl gm_tplb86aokjj8d2b;
extern const uint32_t gm_tplb86aokjj8d2b_i[];
extern const gm_tmpl_piece gm_tplb86aokjj8d2b_p[];
extern const gm_spec *const gm_tplb86aokjj8d2b_s[];
extern const gm_spec *const gm_tplb9surs05k5po_s[];
extern const gm_tmpl gm_tplbaonrrpbr1uh;
extern const uint32_t gm_tplbaonrrpbr1uh_i[];
extern const gm_tmpl_piece gm_tplbaonrrpbr1uh_p[];
extern const gm_spec *const gm_tplbaonrrpbr1uh_s[];
extern const gm_spec *const gm_tplbaqni0b3abqt_s[];
extern const gm_tmpl gm_tplbckmr0j4aknj;
extern const uint32_t gm_tplbckmr0j4aknj_i[];
extern const gm_tmpl_piece gm_tplbckmr0j4aknj_p[];
extern const gm_spec *const gm_tplbckmr0j4aknj_s[];
extern const gm_tmpl_piece gm_tplbckos3fl05qe_p[];
extern const gm_spec *const gm_tplbeuo81m3df3c_s[];
extern const gm_tmpl_piece gm_tplblsk2k5t46dn_p[];
extern const uint32_t gm_tplbnt4jnaihcvu_i[];
extern const gm_spec *const gm_tplbnt4jnaihcvu_s[];
extern const gm_tmpl_piece gm_tplbo073da84pkc_p[];
extern const gm_tmpl gm_tplbu8sthucqj1b;
extern const uint32_t gm_tplbu8sthucqj1b_i[];
extern const gm_tmpl_piece gm_tplbu8sthucqj1b_p[];
extern const gm_spec *const gm_tplbu8sthucqj1b_s[];
extern const gm_tmpl gm_tplbuqsocd18odl;
extern const uint32_t gm_tplbuqsocd18odl_i[];
extern const gm_tmpl_piece gm_tplbuqsocd18odl_p[];
extern const gm_spec *const gm_tplbuqsocd18odl_s[];
extern const gm_tmpl gm_tplc1tlvqjnir84;
extern const uint32_t gm_tplc1tlvqjnir84_i[];
extern const gm_tmpl_piece gm_tplc1tlvqjnir84_p[];
extern const gm_spec *const gm_tplc1tlvqjnir84_s[];
extern const gm_tmpl gm_tplc2ekf83ggtj3;
extern const uint32_t gm_tplc2ekf83ggtj3_i[];
extern const gm_tmpl_piece gm_tplc2ekf83ggtj3_p[];
extern const gm_spec *const gm_tplc2ekf83ggtj3_s[];
extern const gm_spec *const gm_tplc2ir650ohv3d_s[];
extern const gm_tmpl_piece gm_tplc5prn5jeukj6_p[];
extern const gm_tmpl_piece gm_tplc65rc46hqohp_p[];
extern const gm_tmpl gm_tplc70rik6173ge;
extern const uint32_t gm_tplc70rik6173ge_i[];
extern const gm_tmpl_piece gm_tplc70rik6173ge_p[];
extern const gm_spec *const gm_tplc70rik6173ge_s[];
extern const uint32_t gm_tplc8t6jcht87o4_i[];
extern const uint32_t gm_tplc9tn3pkjdpf4_i[];
extern const uint32_t gm_tplca6pmroagoou_i[];
extern const gm_spec *const gm_tplcaav01djo2md_s[];
extern const uint32_t gm_tplcddb08maq348_i[];
extern const gm_tmpl gm_tplcktokqd7n6fo;
extern const uint32_t gm_tplcktokqd7n6fo_i[];
extern const gm_tmpl_piece gm_tplcktokqd7n6fo_p[];
extern const gm_spec *const gm_tplcktokqd7n6fo_s[];
extern const gm_tmpl gm_tplcn6c0fsph4j2;
extern const uint32_t gm_tplcn6c0fsph4j2_i[];
extern const gm_tmpl_piece gm_tplcn6c0fsph4j2_p[];
extern const gm_spec *const gm_tplcn6c0fsph4j2_s[];
extern const gm_tmpl gm_tplcte0qqjaa0q0;
extern const uint32_t gm_tplcte0qqjaa0q0_i[];
extern const gm_tmpl_piece gm_tplcte0qqjaa0q0_p[];
extern const gm_spec *const gm_tplcte0qqjaa0q0_s[];
extern const gm_spec *const gm_tplctjp7jb08m5t_s[];
extern const gm_tmpl gm_tplcu2s09ea4ipp;
extern const uint32_t gm_tplcu2s09ea4ipp_i[];
extern const gm_tmpl_piece gm_tplcu2s09ea4ipp_p[];
extern const gm_spec *const gm_tplcu2s09ea4ipp_s[];
extern const gm_tmpl_piece gm_tpld7d7u7to2a7u_p[];
extern const gm_tmpl gm_tpld7ebjjnpmsr0;
extern const uint32_t gm_tpld7ebjjnpmsr0_i[];
extern const gm_tmpl_piece gm_tpld7ebjjnpmsr0_p[];
extern const gm_spec *const gm_tpld7ebjjnpmsr0_s[];
extern const gm_spec *const gm_tpld9ts015fint3_s[];
extern const uint32_t gm_tpldd3nb0v6hrk4_i[];
extern const gm_tmpl gm_tpldf3kp1n96ota;
extern const uint32_t gm_tpldf3kp1n96ota_i[];
extern const gm_tmpl_piece gm_tpldf3kp1n96ota_p[];
extern const gm_spec *const gm_tpldf3kp1n96ota_s[];
extern const gm_tmpl gm_tpldhmlf1n8qcdi;
extern const uint32_t gm_tpldhmlf1n8qcdi_i[];
extern const gm_tmpl_piece gm_tpldhmlf1n8qcdi_p[];
extern const gm_spec *const gm_tpldhmlf1n8qcdi_s[];
extern const gm_tmpl_piece gm_tpldhof7u5v5b2c_p[];
extern const uint32_t gm_tpldi9jj8a80irn_i[];
extern const gm_tmpl gm_tpldj14c3jgvlnb;
extern const uint32_t gm_tpldj14c3jgvlnb_i[];
extern const gm_tmpl_piece gm_tpldj14c3jgvlnb_p[];
extern const gm_spec *const gm_tpldj14c3jgvlnb_s[];
extern const gm_tmpl_piece gm_tpldpi521pvp06p_p[];
extern const uint32_t gm_tplds37t0q7le95_i[];
extern const gm_tmpl gm_tpldtaonf5laaam;
extern const uint32_t gm_tpldtaonf5laaam_i[];
extern const gm_tmpl_piece gm_tpldtaonf5laaam_p[];
extern const gm_spec *const gm_tpldtaonf5laaam_s[];
extern const gm_spec *const gm_tpldti7tgsj3l9q_s[];
extern const gm_tmpl gm_tplduhq10oq213m;
extern const uint32_t gm_tplduhq10oq213m_i[];
extern const gm_tmpl_piece gm_tplduhq10oq213m_p[];
extern const gm_spec *const gm_tplduhq10oq213m_s[];
extern const gm_tmpl gm_tpldvbj2judb6g5;
extern const uint32_t gm_tpldvbj2judb6g5_i[];
extern const gm_tmpl_piece gm_tpldvbj2judb6g5_p[];
extern const gm_spec *const gm_tpldvbj2judb6g5_s[];
extern const gm_spec *const gm_tple34dj6br49e3_s[];
extern const gm_tmpl_piece gm_tple4r0jrrru5m7_p[];
extern const gm_spec *const gm_tple6e96jcr39fk_s[];
extern const gm_spec *const gm_tple7i0r0sg6sjs_s[];
extern const gm_tmpl gm_tple7ipevcaonst;
extern const uint32_t gm_tple7ipevcaonst_i[];
extern const gm_tmpl_piece gm_tple7ipevcaonst_p[];
extern const gm_spec *const gm_tple7ipevcaonst_s[];
extern const uint32_t gm_tple7qj0fr2tlub_i[];
extern const gm_spec *const gm_tple7qj0fr2tlub_s[];
extern const gm_spec *const gm_tple83f280583pu_s[];
extern const gm_tmpl gm_tple9s39ddnk222;
extern const uint32_t gm_tple9s39ddnk222_i[];
extern const gm_tmpl_piece gm_tple9s39ddnk222_p[];
extern const gm_spec *const gm_tple9s39ddnk222_s[];
extern const gm_spec *const gm_tplec2d6tt24j0q_s[];
extern const gm_tmpl_piece gm_tplei8v65ors6jc_p[];
extern const gm_spec *const gm_tpleiompgmn2730_s[];
extern const gm_tmpl_piece gm_tplemu1bmibr9ve_p[];
extern const uint32_t gm_tplenatqap1hjoj_i[];
extern const gm_spec *const gm_tplenatqap1hjoj_s[];
extern const gm_tmpl gm_tplenfl394nrin3;
extern const uint32_t gm_tplenfl394nrin3_i[];
extern const gm_tmpl_piece gm_tplenfl394nrin3_p[];
extern const gm_spec *const gm_tplenfl394nrin3_s[];
extern const gm_tmpl_piece gm_tplenn999tbc1l8_p[];
extern const gm_spec *const gm_tplenn999tbc1l8_s[];
extern const uint32_t gm_tplenpf051q0m4n_i[];
extern const gm_tmpl_piece gm_tpleo7934k1qvrc_p[];
extern const gm_spec *const gm_tpleok4l3joh2vo_s[];
extern const uint32_t gm_tplesgpqhoblugj_i[];
extern const gm_tmpl_piece gm_tplesgpqhoblugj_p[];
extern const uint32_t gm_tplesi2enviniss_i[];
extern const uint32_t gm_tpleth0e0pd50mr_i[];
extern const uint32_t gm_tplf0dvnr2mq4ft_i[];
extern const gm_spec *const gm_tplf1f7h0f1fo1f_s[];
extern const gm_spec *const gm_tplf2ivserdf4ic_s[];
extern const uint32_t gm_tplf3en286s8fa5_i[];
extern const gm_tmpl gm_tplf6770ieb5fa8;
extern const uint32_t gm_tplf6770ieb5fa8_i[];
extern const gm_tmpl_piece gm_tplf6770ieb5fa8_p[];
extern const gm_spec *const gm_tplf6770ieb5fa8_s[];
extern const gm_spec *const gm_tplf96v1giopohr_s[];
extern const uint32_t gm_tplfb2ai3ogr30d_i[];
extern const uint32_t gm_tplfb67h0nat3pe_i[];
extern const gm_spec *const gm_tplfbtlvu2isf2h_s[];
extern const gm_spec *const gm_tplfdsuiujvavc8_s[];
extern const gm_tmpl_piece gm_tplfe6giveqr9e1_p[];
extern const gm_tmpl_piece gm_tplffkq5ue6h7rm_p[];
extern const gm_spec *const gm_tplfjobpnodgc6e_s[];
extern const uint32_t gm_tplfsk62pc25cdb_i[];
extern const gm_tmpl gm_tplftg0h8omro11;
extern const uint32_t gm_tplftg0h8omro11_i[];
extern const gm_tmpl_piece gm_tplftg0h8omro11_p[];
extern const gm_spec *const gm_tplftg0h8omro11_s[];
extern const uint32_t gm_tplfuin6hfnfo1c_i[];
extern const gm_spec *const gm_tplful0p0r5pifs_s[];
extern const uint32_t gm_tplg21ilonldhva_i[];
extern const gm_spec *const gm_tplg21rd4as3ph6_s[];
extern const gm_spec *const gm_tplg3ifbt1a32e1_s[];
extern const gm_spec *const gm_tplg45jfs21ci2c_s[];
extern const uint32_t gm_tplg500ggupdf4i_i[];
extern const gm_tmpl_piece gm_tplg575kk57c4i8_p[];
extern const gm_tmpl gm_tplg7ta3eq2mntt;
extern const uint32_t gm_tplg7ta3eq2mntt_i[];
extern const gm_tmpl_piece gm_tplg7ta3eq2mntt_p[];
extern const gm_spec *const gm_tplg7ta3eq2mntt_s[];
extern const uint32_t gm_tplgclcdp539fpt_i[];
extern const uint32_t gm_tplge1jgdcvfbq1_i[];
extern const gm_tmpl_piece gm_tplgemvjdfjljaa_p[];
extern const gm_spec *const gm_tplgemvjdfjljaa_s[];
extern const gm_tmpl gm_tplggcatbkggmn2;
extern const uint32_t gm_tplggcatbkggmn2_i[];
extern const gm_tmpl_piece gm_tplggcatbkggmn2_p[];
extern const gm_spec *const gm_tplggcatbkggmn2_s[];
extern const gm_spec *const gm_tplggnuionimjk9_s[];
extern const gm_spec *const gm_tplghi16hba81gr_s[];
extern const gm_tmpl_piece gm_tplgi2upbkvrmlf_p[];
extern const gm_tmpl gm_tplgism5t1v67p6;
extern const uint32_t gm_tplgism5t1v67p6_i[];
extern const gm_tmpl_piece gm_tplgism5t1v67p6_p[];
extern const gm_spec *const gm_tplgism5t1v67p6_s[];
extern const uint32_t gm_tplgja2nber62dc_i[];
extern const gm_spec *const gm_tplgldsm5csp2ge_s[];
extern const gm_tmpl gm_tplgp3qh1m090bm;
extern const uint32_t gm_tplgp3qh1m090bm_i[];
extern const gm_tmpl_piece gm_tplgp3qh1m090bm_p[];
extern const gm_spec *const gm_tplgp3qh1m090bm_s[];
extern const gm_spec *const gm_tplgqlsibt5mhvh_s[];
extern const gm_tmpl gm_tplgr8ep9alj0ph;
extern const uint32_t gm_tplgr8ep9alj0ph_i[];
extern const gm_tmpl_piece gm_tplgr8ep9alj0ph_p[];
extern const gm_spec *const gm_tplgr8ep9alj0ph_s[];
extern const gm_tmpl_piece gm_tplgv9va17kt7ll_p[];
extern const gm_tmpl_piece gm_tplh0kdp5708tgq_p[];
extern const gm_spec *const gm_tplh1ftcjvggl75_s[];
extern const uint32_t gm_tplh2em7r1dmffm_i[];
extern const gm_spec *const gm_tplh5ff53j0j0d2_s[];
extern const gm_spec *const gm_tplh6c513o0038j_s[];
extern const gm_tmpl_piece gm_tplhfdokrq767sh_p[];
extern const uint32_t gm_tplhhuh415jqli4_i[];
extern const gm_tmpl gm_tplhkjcpttbsqt0;
extern const uint32_t gm_tplhkjcpttbsqt0_i[];
extern const gm_tmpl_piece gm_tplhkjcpttbsqt0_p[];
extern const gm_spec *const gm_tplhkjcpttbsqt0_s[];
extern const gm_spec *const gm_tplhlt4sff0mrem_s[];
extern const uint32_t gm_tplho1kg74nlm64_i[];
extern const gm_tmpl_piece gm_tplho1kg74nlm64_p[];
extern const gm_spec *const gm_tplhphg08jcb4qr_s[];
extern const gm_spec *const gm_tplhpkbpbdl6lee_s[];
extern const gm_spec *const gm_tplhrko1gs9n6tk_s[];
extern const gm_spec *const gm_tplht122d0ji4km_s[];
extern const gm_tmpl_piece gm_tpli0v9k7mac3tj_p[];
extern const uint32_t gm_tpli7f4oqov8ksb_i[];
extern const gm_tmpl gm_tpli8blk453jgvg;
extern const uint32_t gm_tpli8blk453jgvg_i[];
extern const gm_tmpl_piece gm_tpli8blk453jgvg_p[];
extern const gm_spec *const gm_tpli8blk453jgvg_s[];
extern const gm_spec *const gm_tpli8i2223b0cge_s[];
extern const uint32_t gm_tpli9mr2dqh2vqo_i[];
extern const gm_spec *const gm_tpli9mr2dqh2vqo_s[];
extern const gm_spec *const gm_tplibsdn3f4sfh0_s[];
extern const gm_spec *const gm_tplicg84n3os024_s[];
extern const uint32_t gm_tplidl0tsmrpak6_i[];
extern const gm_tmpl_piece gm_tpligbj3kvvunpr_p[];
extern const gm_tmpl_piece gm_tpligtpf80arr7h_p[];
extern const gm_spec *const gm_tplikisll89mgrm_s[];
extern const uint32_t gm_tplin004j5gtkru_i[];
extern const gm_tmpl_piece gm_tpliqop9b6n8puu_p[];
extern const gm_spec *const gm_tplit8jkrg5bt3p_s[];
extern const gm_tmpl_piece gm_tplivip1s1762gt_p[];
extern const uint32_t gm_tplj0gsm7o2gn84_i[];
extern const gm_spec *const gm_tplj0kco52pjdd3_s[];
extern const gm_tmpl gm_tplj0t0s73b2v4j;
extern const uint32_t gm_tplj0t0s73b2v4j_i[];
extern const gm_tmpl_piece gm_tplj0t0s73b2v4j_p[];
extern const gm_spec *const gm_tplj0t0s73b2v4j_s[];
extern const gm_tmpl_piece gm_tplj2fkvs2pglcq_p[];
extern const gm_spec *const gm_tplj5oj2b2mgc1e_s[];
extern const gm_spec *const gm_tplj6m5ttjte39q_s[];
extern const gm_tmpl_piece gm_tplj7j0vuugbh2u_p[];
extern const gm_tmpl gm_tplj972sj9sp61d;
extern const uint32_t gm_tplj972sj9sp61d_i[];
extern const gm_tmpl_piece gm_tplj972sj9sp61d_p[];
extern const gm_spec *const gm_tplj972sj9sp61d_s[];
extern const gm_tmpl gm_tpljclhasnf2sgk;
extern const uint32_t gm_tpljclhasnf2sgk_i[];
extern const gm_tmpl_piece gm_tpljclhasnf2sgk_p[];
extern const gm_spec *const gm_tpljclhasnf2sgk_s[];
extern const gm_spec *const gm_tpljepepmhj12uk_s[];
extern const gm_tmpl gm_tpljkkf2k2jrgrk;
extern const uint32_t gm_tpljkkf2k2jrgrk_i[];
extern const gm_tmpl_piece gm_tpljkkf2k2jrgrk_p[];
extern const gm_spec *const gm_tpljkkf2k2jrgrk_s[];
extern const uint32_t gm_tpljnlsd7076tqd_i[];
extern const gm_spec *const gm_tpljtd2ora02kne_s[];
extern const uint32_t gm_tplk1a5101vtct2_i[];
extern const gm_spec *const gm_tplk2nk1v0q7fq6_s[];
extern const gm_tmpl_piece gm_tplk3nkr2eh6don_p[];
extern const uint32_t gm_tplk4i636uhvi9m_i[];
extern const gm_spec *const gm_tplk4i636uhvi9m_s[];
extern const gm_spec *const gm_tplk66j4h09rih6_s[];
extern const gm_tmpl gm_tplk6g6bjh5rkat;
extern const uint32_t gm_tplk6g6bjh5rkat_i[];
extern const gm_tmpl_piece gm_tplk6g6bjh5rkat_p[];
extern const gm_spec *const gm_tplk6g6bjh5rkat_s[];
extern const gm_spec *const gm_tplk83cf3bpuiqb_s[];
extern const uint32_t gm_tplkg3pomogcrsa_i[];
extern const gm_tmpl gm_tplkhnuvgfhr9v5;
extern const uint32_t gm_tplkhnuvgfhr9v5_i[];
extern const gm_tmpl_piece gm_tplkhnuvgfhr9v5_p[];
extern const gm_spec *const gm_tplkhnuvgfhr9v5_s[];
extern const gm_tmpl_piece gm_tplkj8cf8psv8p6_p[];
extern const gm_tmpl_piece gm_tplkjc1g73er3ub_p[];
extern const uint32_t gm_tplkjh7li83dd9g_i[];
extern const uint32_t gm_tplkm7hvhnk1mpd_i[];
extern const gm_tmpl_piece gm_tplkokmqjs81d4g_p[];
extern const uint32_t gm_tplkp06s34ois53_i[];
extern const gm_tmpl_piece gm_tplkpqhnfan9vel_p[];
extern const gm_tmpl_piece gm_tplkv0rjh54m5gn_p[];
extern const gm_tmpl_piece gm_tpll487d6t52m4g_p[];
extern const gm_tmpl_piece gm_tpll66vdkdoc48m_p[];
extern const gm_spec *const gm_tpll66vdkdoc48m_s[];
extern const gm_tmpl gm_tpll6pilv9krmhr;
extern const uint32_t gm_tpll6pilv9krmhr_i[];
extern const gm_tmpl_piece gm_tpll6pilv9krmhr_p[];
extern const gm_spec *const gm_tpll6pilv9krmhr_s[];
extern const gm_tmpl gm_tpll733hu18149l;
extern const uint32_t gm_tpll733hu18149l_i[];
extern const gm_tmpl_piece gm_tpll733hu18149l_p[];
extern const gm_spec *const gm_tpll733hu18149l_s[];
extern const gm_tmpl gm_tpllaqikqjbb69k;
extern const uint32_t gm_tpllaqikqjbb69k_i[];
extern const gm_tmpl_piece gm_tpllaqikqjbb69k_p[];
extern const gm_spec *const gm_tpllaqikqjbb69k_s[];
extern const gm_tmpl_piece gm_tpllc6r78fq9cl8_p[];
extern const gm_tmpl_piece gm_tpllcp48j1qim70_p[];
extern const gm_spec *const gm_tplld9ec28u7qtd_s[];
extern const gm_tmpl_piece gm_tpllf7nufk7lvkm_p[];
extern const gm_tmpl gm_tpllg65m2i6jvjk;
extern const uint32_t gm_tpllg65m2i6jvjk_i[];
extern const gm_tmpl_piece gm_tpllg65m2i6jvjk_p[];
extern const gm_spec *const gm_tpllg65m2i6jvjk_s[];
extern const gm_tmpl gm_tpllhk8pmjfso1j;
extern const uint32_t gm_tpllhk8pmjfso1j_i[];
extern const gm_tmpl_piece gm_tpllhk8pmjfso1j_p[];
extern const gm_spec *const gm_tpllhk8pmjfso1j_s[];
extern const gm_spec *const gm_tpllij295ucsdin_s[];
extern const gm_tmpl gm_tplllolcurrktr6;
extern const uint32_t gm_tplllolcurrktr6_i[];
extern const gm_tmpl_piece gm_tplllolcurrktr6_p[];
extern const gm_spec *const gm_tplllolcurrktr6_s[];
extern const gm_tmpl gm_tpllm39516ci1mu;
extern const uint32_t gm_tpllm39516ci1mu_i[];
extern const gm_tmpl_piece gm_tpllm39516ci1mu_p[];
extern const gm_spec *const gm_tpllm39516ci1mu_s[];
extern const gm_tmpl gm_tpllmseu8g0oa4p;
extern const uint32_t gm_tpllmseu8g0oa4p_i[];
extern const gm_tmpl_piece gm_tpllmseu8g0oa4p_p[];
extern const gm_spec *const gm_tpllmseu8g0oa4p_s[];
extern const uint32_t gm_tplm02t0g7r3hdp_i[];
extern const uint32_t gm_tplm0bsttjtt8b0_i[];
extern const gm_tmpl gm_tplm3r2aiholmt8;
extern const uint32_t gm_tplm3r2aiholmt8_i[];
extern const gm_tmpl_piece gm_tplm3r2aiholmt8_p[];
extern const gm_spec *const gm_tplm3r2aiholmt8_s[];
extern const gm_tmpl gm_tplm7tetbq1snr9;
extern const uint32_t gm_tplm7tetbq1snr9_i[];
extern const gm_tmpl_piece gm_tplm7tetbq1snr9_p[];
extern const gm_spec *const gm_tplm7tetbq1snr9_s[];
extern const uint32_t gm_tplmb77tke0r7gp_i[];
extern const uint32_t gm_tplmcmsjqrp0d64_i[];
extern const gm_tmpl_piece gm_tplmdrqv39apuot_p[];
extern const gm_spec *const gm_tplmebto0o1gmln_s[];
extern const gm_spec *const gm_tplmg7sb8gq6o3a_s[];
extern const gm_tmpl gm_tplmghq7vvcvnvi;
extern const uint32_t gm_tplmghq7vvcvnvi_i[];
extern const gm_tmpl_piece gm_tplmghq7vvcvnvi_p[];
extern const gm_spec *const gm_tplmghq7vvcvnvi_s[];
extern const uint32_t gm_tplmiqlr2bu75gm_i[];
extern const uint32_t gm_tplmm8hld32929h_i[];
extern const gm_tmpl gm_tplmr0a02ecbaom;
extern const uint32_t gm_tplmr0a02ecbaom_i[];
extern const gm_tmpl_piece gm_tplmr0a02ecbaom_p[];
extern const gm_spec *const gm_tplmr0a02ecbaom_s[];
extern const uint32_t gm_tplmrpf5m9qkka0_i[];
extern const gm_spec *const gm_tplmsb1klg4n6ap_s[];
extern const gm_tmpl gm_tpln3j86kdpqd7a;
extern const uint32_t gm_tpln3j86kdpqd7a_i[];
extern const gm_tmpl_piece gm_tpln3j86kdpqd7a_p[];
extern const gm_spec *const gm_tpln3j86kdpqd7a_s[];
extern const gm_spec *const gm_tpln6vfieiab6l5_s[];
extern const gm_spec *const gm_tpln7alt1hrab2m_s[];
extern const gm_tmpl_piece gm_tpln7ptjfs3pum5_p[];
extern const gm_tmpl_piece gm_tpln8gtl1e9t7j8_p[];
extern const uint32_t gm_tpln92q8vfbc4aq_i[];
extern const gm_tmpl gm_tplna8gfl3ukgs3;
extern const uint32_t gm_tplna8gfl3ukgs3_i[];
extern const gm_tmpl_piece gm_tplna8gfl3ukgs3_p[];
extern const gm_spec *const gm_tplna8gfl3ukgs3_s[];
extern const uint32_t gm_tplnbbj7t6ap7ht_i[];
extern const gm_tmpl_piece gm_tplnd5opdv87prb_p[];
extern const gm_spec *const gm_tplnf26gla7mdtp_s[];
extern const uint32_t gm_tplnfcleo92vmvj_i[];
extern const gm_spec *const gm_tplni8hldscvkpt_s[];
extern const gm_tmpl gm_tplnj652dueebni;
extern const uint32_t gm_tplnj652dueebni_i[];
extern const gm_tmpl_piece gm_tplnj652dueebni_p[];
extern const gm_spec *const gm_tplnj652dueebni_s[];
extern const gm_spec *const gm_tplnjctn3dh4uh8_s[];
extern const gm_tmpl gm_tplnlqa25lecq48;
extern const uint32_t gm_tplnlqa25lecq48_i[];
extern const gm_tmpl_piece gm_tplnlqa25lecq48_p[];
extern const gm_spec *const gm_tplnlqa25lecq48_s[];
extern const gm_spec *const gm_tplnm352386bmep_s[];
extern const uint32_t gm_tplnndmi09f8nur_i[];
extern const gm_spec *const gm_tplnnlu3i25296k_s[];
extern const uint32_t gm_tplnokap11rv9jr_i[];
extern const gm_tmpl gm_tplnutbsbls06ko;
extern const uint32_t gm_tplnutbsbls06ko_i[];
extern const gm_tmpl_piece gm_tplnutbsbls06ko_p[];
extern const gm_spec *const gm_tplnutbsbls06ko_s[];
extern const gm_spec *const gm_tplnv17naljkeai_s[];
extern const uint32_t gm_tplo0mu7g2i23e8_i[];
extern const gm_spec *const gm_tplo481o6n7og1g_s[];
extern const gm_tmpl_piece gm_tploa81ch7hbsd0_p[];
extern const gm_spec *const gm_tplob6co4svk3k5_s[];
extern const uint32_t gm_tplod6iso1fh3co_i[];
extern const gm_tmpl gm_tploj8vgi84m11i;
extern const uint32_t gm_tploj8vgi84m11i_i[];
extern const gm_tmpl_piece gm_tploj8vgi84m11i_p[];
extern const gm_spec *const gm_tploj8vgi84m11i_s[];
extern const gm_tmpl_piece gm_tplok9pv33vcsg0_p[];
extern const gm_spec *const gm_tplok9pv33vcsg0_s[];
extern const gm_tmpl_piece gm_tplooqfb0umhrq0_p[];
extern const gm_tmpl_piece gm_tplop2uhngiv88m_p[];
extern const uint32_t gm_tplopnhfma5is23_i[];
extern const uint32_t gm_tplot35igvpc5og_i[];
extern const uint32_t gm_tploui9f30uh460_i[];
extern const gm_spec *const gm_tplp0abp7005sqm_s[];
extern const gm_tmpl gm_tplp21batijmilu;
extern const uint32_t gm_tplp21batijmilu_i[];
extern const gm_tmpl_piece gm_tplp21batijmilu_p[];
extern const gm_spec *const gm_tplp21batijmilu_s[];
extern const uint32_t gm_tplp3856qa72vhf_i[];
extern const gm_tmpl_piece gm_tplp3ak0q2gramc_p[];
extern const gm_spec *const gm_tplp3ak0q2gramc_s[];
extern const gm_tmpl_piece gm_tplp8bm1idobgcj_p[];
extern const uint32_t gm_tplpav1vs8t9nu9_i[];
extern const gm_tmpl_piece gm_tplpdqokb3gljs2_p[];
extern const uint32_t gm_tplpfv6kueslks8_i[];
extern const uint32_t gm_tplpgeniqejbt43_i[];
extern const gm_spec *const gm_tplph8v0nbmofpg_s[];
extern const gm_spec *const gm_tplpilpt4lu4sgv_s[];
extern const gm_tmpl gm_tplpj1vfgivuj13;
extern const uint32_t gm_tplpj1vfgivuj13_i[];
extern const gm_tmpl_piece gm_tplpj1vfgivuj13_p[];
extern const gm_spec *const gm_tplpj1vfgivuj13_s[];
extern const gm_spec *const gm_tplpjsmktfrt57b_s[];
extern const gm_tmpl gm_tplpkq4i4j83tmk;
extern const uint32_t gm_tplpkq4i4j83tmk_i[];
extern const gm_tmpl_piece gm_tplpkq4i4j83tmk_p[];
extern const gm_spec *const gm_tplpkq4i4j83tmk_s[];
extern const gm_tmpl_piece gm_tplpkvu14cg936d_p[];
extern const uint32_t gm_tplplkqcb01ocrd_i[];
extern const uint32_t gm_tplpoe8f3eln4m2_i[];
extern const uint32_t gm_tplpqhpj0im1h7j_i[];
extern const gm_tmpl gm_tplpqtqehhhq7oj;
extern const uint32_t gm_tplpqtqehhhq7oj_i[];
extern const gm_tmpl_piece gm_tplpqtqehhhq7oj_p[];
extern const gm_spec *const gm_tplpqtqehhhq7oj_s[];
extern const uint32_t gm_tplpvfl1p0n8is8_i[];
extern const uint32_t gm_tplq5m29vuvogu6_i[];
extern const gm_spec *const gm_tplq5m29vuvogu6_s[];
extern const gm_tmpl gm_tplq7kai16vns6p;
extern const uint32_t gm_tplq7kai16vns6p_i[];
extern const gm_tmpl_piece gm_tplq7kai16vns6p_p[];
extern const gm_spec *const gm_tplq7kai16vns6p_s[];
extern const uint32_t gm_tplq7vstpm0lgda_i[];
extern const gm_tmpl_piece gm_tplq8t63lu2docj_p[];
extern const gm_spec *const gm_tplqbglsd979t5c_s[];
extern const gm_tmpl_piece gm_tplqci9e677opav_p[];
extern const gm_spec *const gm_tplqd1jqet3gtu1_s[];
extern const uint32_t gm_tplqf4sdp4e4jgr_i[];
extern const uint32_t gm_tplqg96fkttb2pf_i[];
extern const gm_tmpl gm_tplqhu7t9iljb1t;
extern const uint32_t gm_tplqhu7t9iljb1t_i[];
extern const gm_tmpl_piece gm_tplqhu7t9iljb1t_p[];
extern const gm_spec *const gm_tplqhu7t9iljb1t_s[];
extern const uint32_t gm_tplqijsf4gm2gj7_i[];
extern const gm_tmpl gm_tplqjfk6t5rn06e;
extern const uint32_t gm_tplqjfk6t5rn06e_i[];
extern const gm_tmpl_piece gm_tplqjfk6t5rn06e_p[];
extern const gm_spec *const gm_tplqjfk6t5rn06e_s[];
extern const gm_tmpl gm_tplqn6e8rqmlvpo;
extern const uint32_t gm_tplqn6e8rqmlvpo_i[];
extern const gm_tmpl_piece gm_tplqn6e8rqmlvpo_p[];
extern const gm_spec *const gm_tplqn6e8rqmlvpo_s[];
extern const gm_tmpl_piece gm_tplqn8qbim70q76_p[];
extern const uint32_t gm_tplqrfpl6ht82bm_i[];
extern const gm_spec *const gm_tplqstpsk3jkk1c_s[];
extern const gm_tmpl_piece gm_tplr0qnbmgpa2m5_p[];
extern const gm_spec *const gm_tplr56tn8lpufgs_s[];
extern const gm_spec *const gm_tplr5guiqmg1mn9_s[];
extern const gm_spec *const gm_tplr6gpvg4qprtn_s[];
extern const gm_tmpl_piece gm_tplr7pcqj5621b9_p[];
extern const gm_tmpl gm_tplr9ocl0upgsti;
extern const uint32_t gm_tplr9ocl0upgsti_i[];
extern const gm_tmpl_piece gm_tplr9ocl0upgsti_p[];
extern const gm_spec *const gm_tplr9ocl0upgsti_s[];
extern const uint32_t gm_tplrbicm1oan2em_i[];
extern const gm_tmpl gm_tplrfgga66o3g9j;
extern const uint32_t gm_tplrfgga66o3g9j_i[];
extern const gm_tmpl_piece gm_tplrfgga66o3g9j_p[];
extern const gm_spec *const gm_tplrfgga66o3g9j_s[];
extern const gm_tmpl_piece gm_tplrgo7romk0g20_p[];
extern const gm_tmpl gm_tplrgrenp48d2mr;
extern const uint32_t gm_tplrgrenp48d2mr_i[];
extern const gm_tmpl_piece gm_tplrgrenp48d2mr_p[];
extern const gm_spec *const gm_tplrgrenp48d2mr_s[];
extern const uint32_t gm_tplrk7ssmsj0nao_i[];
extern const uint32_t gm_tplrof4shrhlnf8_i[];
extern const gm_tmpl gm_tplrtd64pk59l9s;
extern const uint32_t gm_tplrtd64pk59l9s_i[];
extern const gm_tmpl_piece gm_tplrtd64pk59l9s_p[];
extern const gm_spec *const gm_tplrtd64pk59l9s_s[];
extern const gm_tmpl gm_tplru5t7oahrjah;
extern const uint32_t gm_tplru5t7oahrjah_i[];
extern const gm_tmpl_piece gm_tplru5t7oahrjah_p[];
extern const gm_spec *const gm_tplru5t7oahrjah_s[];
extern const uint32_t gm_tplrveq8m992ml7_i[];
extern const gm_tmpl gm_tpls3fe84n8lo7i;
extern const uint32_t gm_tpls3fe84n8lo7i_i[];
extern const gm_tmpl_piece gm_tpls3fe84n8lo7i_p[];
extern const gm_spec *const gm_tpls3fe84n8lo7i_s[];
extern const gm_tmpl_piece gm_tpls4d1lh9jd2u8_p[];
extern const gm_tmpl_piece gm_tpls4d220l28nlk_p[];
extern const uint32_t gm_tpls6mepptmrufb_i[];
extern const gm_tmpl gm_tpls7559askt562;
extern const uint32_t gm_tpls7559askt562_i[];
extern const gm_tmpl_piece gm_tpls7559askt562_p[];
extern const gm_spec *const gm_tpls7559askt562_s[];
extern const gm_spec *const gm_tpls77qni9k09vc_s[];
extern const gm_tmpl gm_tpls7s61lfbg9l6;
extern const uint32_t gm_tpls7s61lfbg9l6_i[];
extern const gm_tmpl_piece gm_tpls7s61lfbg9l6_p[];
extern const gm_spec *const gm_tpls7s61lfbg9l6_s[];
extern const uint32_t gm_tpls80s4u4ujepk_i[];
extern const gm_tmpl_piece gm_tpls85ptecv5rkj_p[];
extern const gm_spec *const gm_tpls85ptecv5rkj_s[];
extern const gm_tmpl gm_tpls8vhh9grl4kc;
extern const uint32_t gm_tpls8vhh9grl4kc_i[];
extern const gm_tmpl_piece gm_tpls8vhh9grl4kc_p[];
extern const gm_spec *const gm_tpls8vhh9grl4kc_s[];
extern const gm_tmpl_piece gm_tpls92cg1g1s0vs_p[];
extern const gm_spec *const gm_tplseoa473k1gbu_s[];
extern const gm_tmpl_piece gm_tplsf1c5t6qt3u3_p[];
extern const uint32_t gm_tplsfrupsaoln3v_i[];
extern const gm_tmpl_piece gm_tplsfrupsaoln3v_p[];
extern const gm_tmpl gm_tplsfvmvc84j85p;
extern const uint32_t gm_tplsfvmvc84j85p_i[];
extern const gm_tmpl_piece gm_tplsfvmvc84j85p_p[];
extern const gm_spec *const gm_tplsfvmvc84j85p_s[];
extern const gm_tmpl_piece gm_tplsgoark2bt8qs_p[];
extern const gm_spec *const gm_tplsh3mbm625h0g_s[];
extern const gm_spec *const gm_tplshqe0v39oc52_s[];
extern const uint32_t gm_tplsj9mr6c7bq9f_i[];
extern const gm_tmpl_piece gm_tplsjsgtuerrig2_p[];
extern const gm_spec *const gm_tplsjtf9pg2ergu_s[];
extern const gm_spec *const gm_tplsnrba0kus10a_s[];
extern const uint32_t gm_tplspkvoi1o9of6_i[];
extern const gm_tmpl gm_tplsrr43aau9tgs;
extern const uint32_t gm_tplsrr43aau9tgs_i[];
extern const gm_tmpl_piece gm_tplsrr43aau9tgs_p[];
extern const gm_spec *const gm_tplsrr43aau9tgs_s[];
extern const gm_tmpl_piece gm_tplsthb0beh35ts_p[];
extern const uint32_t gm_tplt1555ki49he5_i[];
extern const gm_spec *const gm_tplt1555ki49he5_s[];
extern const uint32_t gm_tplt1i3tc7bfdhf_i[];
extern const gm_tmpl gm_tplt1lu36t604pk;
extern const uint32_t gm_tplt1lu36t604pk_i[];
extern const gm_tmpl_piece gm_tplt1lu36t604pk_p[];
extern const gm_spec *const gm_tplt1lu36t604pk_s[];
extern const gm_tmpl gm_tplt5jbb3iqgb9i;
extern const uint32_t gm_tplt5jbb3iqgb9i_i[];
extern const gm_tmpl_piece gm_tplt5jbb3iqgb9i_p[];
extern const gm_spec *const gm_tplt5jbb3iqgb9i_s[];
extern const gm_tmpl gm_tplt7tm5142l0mh;
extern const uint32_t gm_tplt7tm5142l0mh_i[];
extern const gm_tmpl_piece gm_tplt7tm5142l0mh_p[];
extern const gm_spec *const gm_tplt7tm5142l0mh_s[];
extern const gm_tmpl_piece gm_tplt8hcvvk31bg7_p[];
extern const gm_tmpl_piece gm_tplt8ovlno67b55_p[];
extern const gm_tmpl gm_tplt9d80smn1kum;
extern const uint32_t gm_tplt9d80smn1kum_i[];
extern const gm_tmpl_piece gm_tplt9d80smn1kum_p[];
extern const gm_spec *const gm_tplt9d80smn1kum_s[];
extern const gm_tmpl_piece gm_tplt9o3qfo5dqct_p[];
extern const gm_tmpl gm_tpltag76st48j6c;
extern const uint32_t gm_tpltag76st48j6c_i[];
extern const gm_tmpl_piece gm_tpltag76st48j6c_p[];
extern const gm_spec *const gm_tpltag76st48j6c_s[];
extern const gm_tmpl_piece gm_tpltbjeg9j1cop1_p[];
extern const uint32_t gm_tpltc1l980uvcep_i[];
extern const uint32_t gm_tpltd6qpgnq21q3_i[];
extern const gm_spec *const gm_tpltf48r6d8b3mv_s[];
extern const gm_spec *const gm_tpltgqv8dvi81j3_s[];
extern const uint32_t gm_tplthb0oue219bq_i[];
extern const gm_spec *const gm_tpltnai7di796d8_s[];
extern const gm_tmpl gm_tpltnckk4rc73ud;
extern const uint32_t gm_tpltnckk4rc73ud_i[];
extern const gm_tmpl_piece gm_tpltnckk4rc73ud_p[];
extern const gm_spec *const gm_tpltnckk4rc73ud_s[];
extern const uint32_t gm_tpltpdi9dr9uccc_i[];
extern const uint32_t gm_tpltrvmjk8jhmh7_i[];
extern const gm_tmpl_piece gm_tplts0sr46c58jl_p[];
extern const gm_spec *const gm_tpltue438lnncbq_s[];
extern const gm_tmpl gm_tpltur94fmrrcmk;
extern const uint32_t gm_tpltur94fmrrcmk_i[];
extern const gm_tmpl_piece gm_tpltur94fmrrcmk_p[];
extern const gm_spec *const gm_tpltur94fmrrcmk_s[];
extern const gm_spec *const gm_tplu1iq79c95f9r_s[];
extern const gm_tmpl_piece gm_tplu2g08gg1kb39_p[];
extern const gm_spec *const gm_tplu2g08gg1kb39_s[];
extern const gm_tmpl_piece gm_tplu7oi9kuo0adg_p[];
extern const gm_tmpl gm_tplud75n1k6o39i;
extern const uint32_t gm_tplud75n1k6o39i_i[];
extern const gm_tmpl_piece gm_tplud75n1k6o39i_p[];
extern const gm_spec *const gm_tplud75n1k6o39i_s[];
extern const gm_tmpl gm_tplufdr5r98ll05;
extern const uint32_t gm_tplufdr5r98ll05_i[];
extern const gm_tmpl_piece gm_tplufdr5r98ll05_p[];
extern const gm_spec *const gm_tplufdr5r98ll05_s[];
extern const gm_spec *const gm_tplugrpoiqe5r59_s[];
extern const gm_tmpl_piece gm_tplujib2v17rmil_p[];
extern const gm_tmpl gm_tpluuj281d42vhc;
extern const uint32_t gm_tpluuj281d42vhc_i[];
extern const gm_tmpl_piece gm_tpluuj281d42vhc_p[];
extern const gm_spec *const gm_tpluuj281d42vhc_s[];
extern const gm_spec *const gm_tplv1cj36rb6m0h_s[];
extern const gm_spec *const gm_tplv1shkj7l87mc_s[];
extern const gm_spec *const gm_tplv8tsq846c0lj_s[];
extern const uint32_t gm_tplv9sqjp27m76e_i[];
extern const gm_tmpl gm_tplvcccam8nulr1;
extern const uint32_t gm_tplvcccam8nulr1_i[];
extern const gm_tmpl_piece gm_tplvcccam8nulr1_p[];
extern const gm_spec *const gm_tplvcccam8nulr1_s[];
extern const gm_tmpl gm_tplvdkp4jmav7jr;
extern const uint32_t gm_tplvdkp4jmav7jr_i[];
extern const gm_tmpl_piece gm_tplvdkp4jmav7jr_p[];
extern const gm_spec *const gm_tplvdkp4jmav7jr_s[];
extern const gm_tmpl_piece gm_tplvfsvhglok6jj_p[];
extern const uint32_t gm_tplvhp4k8a2f5k6_i[];
extern const gm_tmpl_piece gm_tplvhp4k8a2f5k6_p[];
extern const gm_tmpl gm_tplvj9n0kinsqlj;
extern const uint32_t gm_tplvj9n0kinsqlj_i[];
extern const gm_tmpl_piece gm_tplvj9n0kinsqlj_p[];
extern const gm_spec *const gm_tplvj9n0kinsqlj_s[];
extern const gm_tmpl_piece gm_tplvkpfj3qq0aig_p[];
extern const gm_spec *const gm_tplvl1jqbb33ag2_s[];
extern const gm_tmpl gm_tplvl934cbimi46;
extern const uint32_t gm_tplvl934cbimi46_i[];
extern const gm_tmpl_piece gm_tplvl934cbimi46_p[];
extern const gm_spec *const gm_tplvl934cbimi46_s[];
extern const gm_spec *const gm_tplvn75kjrvm9sc_s[];
extern const gm_tmpl_piece gm_tplvoc1m9eei9ar_p[];
extern const gm_tmpl gm_tplvtbp1lqj0h61;
extern const uint32_t gm_tplvtbp1lqj0h61_i[];
extern const gm_tmpl_piece gm_tplvtbp1lqj0h61_p[];
extern const gm_spec *const gm_tplvtbp1lqj0h61_s[];
extern const gm_tmpl gm_tplvttcl46jpcs3;
extern const uint32_t gm_tplvttcl46jpcs3_i[];
extern const gm_tmpl_piece gm_tplvttcl46jpcs3_p[];
extern const gm_spec *const gm_tplvttcl46jpcs3_s[];
extern const gm_spec *const gm_tplvuahs93lrft8_s[];
extern const gm_type gm_ty9m6mvtmgde;
extern const gm_field gm_ty9m6mvtmgde_f[];
extern const gm_type gm_tyb2nno7n67r;
extern const gm_type gm_tycmo75g2ssd;
extern const gm_variant gm_tycmo75g2ssd_v[];
const char gm_src2odv5tht4lj8[] = "compiler/lsp/lsp.gm";
const char gm_src4ovkgq9rgmum[] = "compiler/load/roots.gm";
const char gm_src52q23iitpabs[] = "compiler/native/lower_main.gm";
const char gm_srcavbheg5nq9nl[] = "compiler/ide/build.gm";
const char gm_srcbolq9au959ov[] = "compiler/native/isel.gm";
const char gm_srccr53ejqr1dde[] = "compiler/pkg/cli.gm";
const char gm_srcfa3vclj60ege[] = "compiler/check/cont_check.gm";
const char gm_srchhdunc42909u[] = "compiler/load/exe.gm";
const char gm_srcismcavhg9rl5[] = "compiler/native/flow.gm";
const char gm_srcj10g653a00lt[] = "compiler/interp/ops.gm";
const char gm_srcljn8aau5qd4v[] = "compiler/lir/checks.gm";
const char gm_srcm2bronu107ea[] = "compiler/doc/html.gm";
const char gm_srcmeaag4q4qrjl[] = "compiler/cgen/calls.gm";
const char gm_srcn4uur2c1j8lu[] = "compiler/sema/layout.gm";
const char gm_srcod98slk3vnra[] = "compiler/tir/tir.gm";
const char gm_srcoov8ipalkii5[] = "lib/std/big/big.gm";
const char gm_srcp1pl693rgtdc[] = "compiler/check/eval_prepare.gm";
const char gm_srcpsceljs9unl1[] = "compiler/pkg/resolve.gm";
const char gm_srcseljft758gtd[] = "compiler/check/finalize.gm";
const char gm_srcsffver18si54[] = "compiler/sema/ty_expr.gm";
const char gm_srcthcl30ds360i[] = "compiler/doc/brief.gm";
const char gm_srcuktvltncsesc[] = "compiler/lint/lint.gm";
const char gm_srcv1nri2247d2r[] = "compiler/source/source.gm";
const gm_c302jkvduvb_t gm_c302jkvduvb[1] __attribute__((aligned(8))) = {{(const void *)(gm_ctk0j7slrnl), {10,0,0,0,0,0,0,0}}};
const gm_cduv4b53gs5_t gm_cduv4b53gs5[1] __attribute__((aligned(8))) = {{(const void *)(gm_ctd4c52p0f8), {60,0,0,0,0,0,0,0}}};
const gm_cfa8lmn3344_t gm_cfa8lmn3344[1] __attribute__((aligned(8))) = {{(const void *)(gm_c9rkig62cpc), {30,0,0,0,0,0,0,0}, (const void *)(gm_cfj2cvp0vvo), {14,0,0,0,0,0,0,0}, (const void *)(gm_cre7u6dhl25), {15,0,0,0,0,0,0,0}}};
const gm_cfcggcra0bi_t gm_cfcggcra0bi[1] __attribute__((aligned(8))) = {{(const void *)(gm_c2826uudqo9), {4,0,0,0,0,0,0,0}, (const void *)(gm_ckcutgns62h), {10,0,0,0,0,0,0,0}, (const void *)(gm_c6iptqebh84), {6,0,0,0,0,0,0,0}, (const void *)(gm_cthdq3e6ori), {7,0,0,0,0,0,0,0}, (const void *)(gm_chkob26flgg), {9,0,0,0,0,0,0,0}, (const void *)(gm_cab7j216uqg), {12,0,0,0,0,0,0,0}, (const void *)(gm_cucf5kd1i0t), {4,0,0,0,0,0,0,0}, (const void *)(gm_cbr6nfilhfs), {8,0,0,0,0,0,0,0}}};
const gm_clvcgmt0dqr_t gm_clvcgmt0dqr[1] __attribute__((aligned(8))) = {{(const void *)(gm_culcskfp5io), {14,0,0,0,0,0,0,0}, (const void *)(gm_ckonkl2g8hd), {12,0,0,0,0,0,0,0}, (const void *)(gm_ckjd5mjkc1i), {16,0,0,0,0,0,0,0}, (const void *)(gm_c88bn941e5u), {16,0,0,0,0,0,0,0}, (const void *)(gm_cf77agrbbv5), {15,0,0,0,0,0,0,0}, (const void *)(gm_cl6i2qqkvkp), {17,0,0,0,0,0,0,0}, (const void *)(gm_cov4nkdc3a1), {7,0,0,0,0,0,0,0}, (const void *)(gm_cgjmfvu6d81), {19,0,0,0,0,0,0,0}, (const void *)(gm_c22q6mf7p4o), {18,0,0,0,0,0,0,0}, (const void *)(gm_ckflt900gv6), {19,0,0,0,0,0,0,0}, (const void *)(gm_ce539v4ug9j), {16,0,0,0,0,0,0,0}, (const void *)(gm_cev9su4uo9s), {24,0,0,0,0,0,0,0}, (const void *)(gm_cc4khc2rmpn), {24,0,0,0,0,0,0,0}, (const void *)(gm_cr9no7okfi8), {23,0,0,0,0,0,0,0}, (const void *)(gm_cd8be02eak2), {23,0,0,0,0,0,0,0}, (const void *)(gm_c7uv1c2frp6), {7,0,0,0,0,0,0,0}, (const void *)(gm_c496fk7uurs), {11,0,0,0,0,0,0,0}, (const void *)(gm_cnogs6l8tt8), {12,0,0,0,0,0,0,0}, (const void *)(gm_cdus14d5sjh), {12,0,0,0,0,0,0,0}, (const void *)(gm_casjntjd78v), {12,0,0,0,0,0,0,0}, (const void *)(gm_c1hkkbvctvm), {12,0,0,0,0,0,0,0}, (const void *)(gm_c6scnqa687u), {8,0,0,0,0,0,0,0}, (const void *)(gm_cveilm9o1rt), {9,0,0,0,0,0,0,0}, (const void *)(gm_cbdakjfh6sd), {15,0,0,0,0,0,0,0}, (const void *)(gm_capce5uk8b6), {15,0,0,0,0,0,0,0}, (const void *)(gm_cmvmgku75da), {14,0,0,0,0,0,0,0}, (const void *)(gm_cj9lcjd66am), {12,0,0,0,0,0,0,0}, (const void *)(gm_ciqq2nkq42n), {12,0,0,0,0,0,0,0}, (const void *)(gm_cdf7lck9qns), {5,0,0,0,0,0,0,0}, (const void *)(gm_cshfp32fv3r), {9,0,0,0,0,0,0,0}, (const void *)(gm_c6m08ftea2t), {6,0,0,0,0,0,0,0}, (const void *)(gm_cci5gftrcgl), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct7d9bu26ct), {11,0,0,0,0,0,0,0}, (const void *)(gm_cvri4sm2196), {11,0,0,0,0,0,0,0}, (const void *)(gm_cotmbracj2d), {9,0,0,0,0,0,0,0}, (const void *)(gm_ciu7fnhh7eo), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjegotc01ak), {6,0,0,0,0,0,0,0}, (const void *)(gm_cnk4e6lu5qt), {9,0,0,0,0,0,0,0}, (const void *)(gm_c1274gih45d), {13,0,0,0,0,0,0,0}, (const void *)(gm_cisiddghpl6), {12,0,0,0,0,0,0,0}, (const void *)(gm_cgg79ol1j4t), {11,0,0,0,0,0,0,0}, (const void *)(gm_co7hpqta7c0), {9,0,0,0,0,0,0,0}, (const void *)(gm_c8rjrj2vn2v), {10,0,0,0,0,0,0,0}, (const void *)(gm_c509gscpc79), {12,0,0,0,0,0,0,0}, (const void *)(gm_clq0dokb71c), {10,0,0,0,0,0,0,0}, (const void *)(gm_cf8hh697blu), {15,0,0,0,0,0,0,0}, (const void *)(gm_cjpeg2ffa5r), {12,0,0,0,0,0,0,0}, (const void *)(gm_cg3ehbi4p0a), {10,0,0,0,0,0,0,0}, (const void *)(gm_cau3m72ck7n), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbtfdqchrtm), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8rolehqdlo), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd3gtt0b0mo), {9,0,0,0,0,0,0,0}, (const void *)(gm_cp7s6okj1qg), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0uhb67j0a3), {13,0,0,0,0,0,0,0}, (const void *)(gm_cml0aj2hi94), {12,0,0,0,0,0,0,0}, (const void *)(gm_cd2o7e5h220), {15,0,0,0,0,0,0,0}, (const void *)(gm_car6pmu61io), {16,0,0,0,0,0,0,0}, (const void *)(gm_cjlachn9fir), {13,0,0,0,0,0,0,0}, (const void *)(gm_cr7030vmvqr), {12,0,0,0,0,0,0,0}, (const void *)(gm_c51evv17gqp), {13,0,0,0,0,0,0,0}, (const void *)(gm_cio5h1iu38v), {17,0,0,0,0,0,0,0}, (const void *)(gm_cn06daji9bi), {9,0,0,0,0,0,0,0}, (const void *)(gm_c57fb6iijd8), {10,0,0,0,0,0,0,0}, (const void *)(gm_ceoo108vci2), {13,0,0,0,0,0,0,0}, (const void *)(gm_chp1pf9m1te), {10,0,0,0,0,0,0,0}, (const void *)(gm_ccr322vs6v8), {10,0,0,0,0,0,0,0}, (const void *)(gm_camiggm5l2j), {9,0,0,0,0,0,0,0}, (const void *)(gm_ca0nnmn4gmf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cck69ta25n1), {5,0,0,0,0,0,0,0}, (const void *)(gm_c3ec06486sj), {6,0,0,0,0,0,0,0}, (const void *)(gm_c7m7pjqach2), {13,0,0,0,0,0,0,0}, (const void *)(gm_cj8gnuavshp), {12,0,0,0,0,0,0,0}, (const void *)(gm_c06qhr1548p), {11,0,0,0,0,0,0,0}, (const void *)(gm_c8kpafifgu4), {9,0,0,0,0,0,0,0}, (const void *)(gm_cmi95tvdqpf), {11,0,0,0,0,0,0,0}, (const void *)(gm_c6np4dlah93), {9,0,0,0,0,0,0,0}, (const void *)(gm_cmlbdu53mlm), {15,0,0,0,0,0,0,0}, (const void *)(gm_cqcd73fk01j), {17,0,0,0,0,0,0,0}, (const void *)(gm_co3n6h3m6ee), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3i4ea90s0q), {16,0,0,0,0,0,0,0}, (const void *)(gm_cb5pfr7vo7k), {12,0,0,0,0,0,0,0}, (const void *)(gm_c71uhsb3ct4), {15,0,0,0,0,0,0,0}, (const void *)(gm_c49a1rseti5), {11,0,0,0,0,0,0,0}, (const void *)(gm_cu7d5g7vk4a), {11,0,0,0,0,0,0,0}, (const void *)(gm_c19ui46kit7), {10,0,0,0,0,0,0,0}, (const void *)(gm_c147i8os7im), {10,0,0,0,0,0,0,0}, (const void *)(gm_cqmdcpksict), {12,0,0,0,0,0,0,0}, (const void *)(gm_ckvaetmllof), {9,0,0,0,0,0,0,0}, (const void *)(gm_c7ujc81tb8d), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6lh71fodlc), {10,0,0,0,0,0,0,0}, (const void *)(gm_cm14pfmei1c), {11,0,0,0,0,0,0,0}, (const void *)(gm_c7h6v43v1hj), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbs3m8uig2i), {11,0,0,0,0,0,0,0}, (const void *)(gm_cnqphogakhe), {12,0,0,0,0,0,0,0}, (const void *)(gm_c9agl51horb), {10,0,0,0,0,0,0,0}, (const void *)(gm_ch38dvsmb1j), {15,0,0,0,0,0,0,0}, (const void *)(gm_ci137aitpdm), {12,0,0,0,0,0,0,0}, (const void *)(gm_ci4mlhrv2d6), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjggf1ojkl0), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1qjjoquk5r), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8ig4llkt6o), {13,0,0,0,0,0,0,0}, (const void *)(gm_cq00jt7a9b6), {7,0,0,0,0,0,0,0}, (const void *)(gm_csbtjepok0l), {10,0,0,0,0,0,0,0}, (const void *)(gm_c1s9e13isf8), {12,0,0,0,0,0,0,0}, (const void *)(gm_cqr1433q1n4), {15,0,0,0,0,0,0,0}, (const void *)(gm_c5h8hub75f0), {13,0,0,0,0,0,0,0}, (const void *)(gm_ccvq3binqrd), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4f7k827rpn), {10,0,0,0,0,0,0,0}, (const void *)(gm_c826abq392m), {13,0,0,0,0,0,0,0}, (const void *)(gm_cim6akdsa7q), {12,0,0,0,0,0,0,0}, (const void *)(gm_cu0naohv3nu), {10,0,0,0,0,0,0,0}, (const void *)(gm_crimtfeabh9), {15,0,0,0,0,0,0,0}, (const void *)(gm_csmlmc2tg44), {13,0,0,0,0,0,0,0}, (const void *)(gm_cmmq284mvbk), {7,0,0,0,0,0,0,0}, (const void *)(gm_c1as3kor3pa), {13,0,0,0,0,0,0,0}, (const void *)(gm_cri4lune0s8), {14,0,0,0,0,0,0,0}, (const void *)(gm_c61q4712rar), {11,0,0,0,0,0,0,0}, (const void *)(gm_c0l3mcm164f), {12,0,0,0,0,0,0,0}, (const void *)(gm_creh40ravb7), {8,0,0,0,0,0,0,0}, (const void *)(gm_c66232j4h9h), {8,0,0,0,0,0,0,0}, (const void *)(gm_c8e2kdrm51p), {9,0,0,0,0,0,0,0}, (const void *)(gm_cl5au21fao6), {6,0,0,0,0,0,0,0}, (const void *)(gm_clctsq6t8jt), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8dcnhcsmsl), {7,0,0,0,0,0,0,0}, (const void *)(gm_clajeg2tbal), {10,0,0,0,0,0,0,0}, (const void *)(gm_cilc7k88kp5), {11,0,0,0,0,0,0,0}, (const void *)(gm_chuqsds0iik), {10,0,0,0,0,0,0,0}, (const void *)(gm_ctaqhd83op0), {12,0,0,0,0,0,0,0}, (const void *)(gm_clv2muc0ju6), {16,0,0,0,0,0,0,0}, (const void *)(gm_cgg4r2pqkb4), {15,0,0,0,0,0,0,0}, (const void *)(gm_cp9e952mqih), {11,0,0,0,0,0,0,0}, (const void *)(gm_cm0pg204poc), {15,0,0,0,0,0,0,0}, (const void *)(gm_ckh7ugkb1pj), {8,0,0,0,0,0,0,0}, (const void *)(gm_clt134cbr3t), {11,0,0,0,0,0,0,0}, (const void *)(gm_cvvudcic6cr), {15,0,0,0,0,0,0,0}, (const void *)(gm_c33nl3spb4g), {13,0,0,0,0,0,0,0}, (const void *)(gm_cutgpjopcs2), {14,0,0,0,0,0,0,0}, (const void *)(gm_c3adj5tplvv), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjfbjq1704v), {15,0,0,0,0,0,0,0}, (const void *)(gm_cri52baovq3), {13,0,0,0,0,0,0,0}, (const void *)(gm_c81lfbllrkh), {12,0,0,0,0,0,0,0}, (const void *)(gm_cdlidqfl7id), {18,0,0,0,0,0,0,0}, (const void *)(gm_cvrqmc0sskr), {13,0,0,0,0,0,0,0}, (const void *)(gm_co1fo57jrr1), {18,0,0,0,0,0,0,0}, (const void *)(gm_cqrug8rk89r), {15,0,0,0,0,0,0,0}, (const void *)(gm_cov9l86na53), {13,0,0,0,0,0,0,0}, (const void *)(gm_c159audur3k), {18,0,0,0,0,0,0,0}, (const void *)(gm_cc9ci8f10tg), {14,0,0,0,0,0,0,0}, (const void *)(gm_csbl7a9gd62), {15,0,0,0,0,0,0,0}, (const void *)(gm_c3jv60b61u0), {8,0,0,0,0,0,0,0}, (const void *)(gm_cii42ilqnuf), {14,0,0,0,0,0,0,0}, (const void *)(gm_crrk9k6gr22), {7,0,0,0,0,0,0,0}, (const void *)(gm_c6o29kcs4ss), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgmilaffern), {15,0,0,0,0,0,0,0}, (const void *)(gm_cjq42j6t7qk), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6o9ruov6h5), {8,0,0,0,0,0,0,0}, (const void *)(gm_c8p7g5lnmfi), {9,0,0,0,0,0,0,0}, (const void *)(gm_ckglcrlca0g), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9u5j0crndk), {12,0,0,0,0,0,0,0}, (const void *)(gm_cl30u28dqtc), {17,0,0,0,0,0,0,0}, (const void *)(gm_crfifpivu5u), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3p21j6ommm), {10,0,0,0,0,0,0,0}, (const void *)(gm_cu0frk45ibr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cfrol5ts00d), {9,0,0,0,0,0,0,0}, (const void *)(gm_cv0ja5lrb46), {12,0,0,0,0,0,0,0}, (const void *)(gm_c24tpa0mbiv), {11,0,0,0,0,0,0,0}, (const void *)(gm_c504sq5i0he), {9,0,0,0,0,0,0,0}, (const void *)(gm_cv8nmshcrbv), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6k3g40jj8l), {14,0,0,0,0,0,0,0}, (const void *)(gm_cdfbeebsfpe), {8,0,0,0,0,0,0,0}, (const void *)(gm_crm691sinj9), {17,0,0,0,0,0,0,0}, (const void *)(gm_cf2a3coolrn), {17,0,0,0,0,0,0,0}, (const void *)(gm_cfkvp0b3crk), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5n3ibcp7dq), {15,0,0,0,0,0,0,0}, (const void *)(gm_cs9chjaevv8), {11,0,0,0,0,0,0,0}, (const void *)(gm_cv27davra86), {15,0,0,0,0,0,0,0}, (const void *)(gm_cqc1qatnfrg), {9,0,0,0,0,0,0,0}, (const void *)(gm_c6g488uqdlc), {11,0,0,0,0,0,0,0}, (const void *)(gm_ci5hcnro6qq), {14,0,0,0,0,0,0,0}, (const void *)(gm_cqtktbo0g7a), {16,0,0,0,0,0,0,0}, (const void *)(gm_cgjufk6qvlt), {10,0,0,0,0,0,0,0}, (const void *)(gm_cohdh1bf7sn), {14,0,0,0,0,0,0,0}, (const void *)(gm_cafiept91k7), {10,0,0,0,0,0,0,0}, (const void *)(gm_c1ree8982t6), {15,0,0,0,0,0,0,0}, (const void *)(gm_cjsfg39fmbq), {12,0,0,0,0,0,0,0}, (const void *)(gm_chbane1o8jk), {16,0,0,0,0,0,0,0}, (const void *)(gm_cna7sih2sb1), {12,0,0,0,0,0,0,0}, (const void *)(gm_cnhtul2t1r2), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8bp69sl0a3), {14,0,0,0,0,0,0,0}, (const void *)(gm_catjvo923mb), {18,0,0,0,0,0,0,0}, (const void *)(gm_c9ish569viu), {10,0,0,0,0,0,0,0}, (const void *)(gm_c1cear9srb3), {13,0,0,0,0,0,0,0}, (const void *)(gm_ck3ktkeqhhq), {10,0,0,0,0,0,0,0}, (const void *)(gm_c4bjacgqo1f), {14,0,0,0,0,0,0,0}, (const void *)(gm_cs3bdjc9neb), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4ce92kg9o5), {8,0,0,0,0,0,0,0}, (const void *)(gm_cr7rlusdtcd), {13,0,0,0,0,0,0,0}, (const void *)(gm_cleadmcco60), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqn2hfisqpg), {9,0,0,0,0,0,0,0}, (const void *)(gm_c98oav4ivsp), {10,0,0,0,0,0,0,0}, (const void *)(gm_cf1flq1r1lc), {11,0,0,0,0,0,0,0}, (const void *)(gm_c1bbhuai555), {12,0,0,0,0,0,0,0}, (const void *)(gm_ckv4b3b2vir), {10,0,0,0,0,0,0,0}, (const void *)(gm_clqtohp2237), {9,0,0,0,0,0,0,0}, (const void *)(gm_co83cau8vc1), {10,0,0,0,0,0,0,0}, (const void *)(gm_ceo0uusll90), {9,0,0,0,0,0,0,0}, (const void *)(gm_cae81068eao), {8,0,0,0,0,0,0,0}, (const void *)(gm_cj0misocctt), {13,0,0,0,0,0,0,0}, (const void *)(gm_crol9eeod7b), {12,0,0,0,0,0,0,0}, (const void *)(gm_c3g1o957ve5), {12,0,0,0,0,0,0,0}, (const void *)(gm_cnbasrptv55), {13,0,0,0,0,0,0,0}, (const void *)(gm_c2clu5qlo92), {15,0,0,0,0,0,0,0}, (const void *)(gm_ccm2nql8t0s), {13,0,0,0,0,0,0,0}, (const void *)(gm_cq4f4sjhcjp), {7,0,0,0,0,0,0,0}, (const void *)(gm_cu6gl3gm53t), {6,0,0,0,0,0,0,0}, (const void *)(gm_c1fsjmbq610), {10,0,0,0,0,0,0,0}, (const void *)(gm_cle7g63o1g6), {11,0,0,0,0,0,0,0}, (const void *)(gm_c1ojssses4o), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbgnbgebv6g), {8,0,0,0,0,0,0,0}, (const void *)(gm_c4p8dk22qil), {7,0,0,0,0,0,0,0}, (const void *)(gm_cjqd5jmi3j0), {8,0,0,0,0,0,0,0}, (const void *)(gm_ci23qn090f6), {17,0,0,0,0,0,0,0}, (const void *)(gm_crku0dulnqt), {11,0,0,0,0,0,0,0}, (const void *)(gm_c2sqohgjqnf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cs9c61r8vvh), {12,0,0,0,0,0,0,0}, (const void *)(gm_cf3ro18j6ea), {14,0,0,0,0,0,0,0}, (const void *)(gm_csh9gunte4r), {12,0,0,0,0,0,0,0}, (const void *)(gm_co3sbog0tmh), {8,0,0,0,0,0,0,0}, (const void *)(gm_chss7d00h34), {12,0,0,0,0,0,0,0}, (const void *)(gm_c6b9kh1rtk6), {8,0,0,0,0,0,0,0}, (const void *)(gm_c3lo4p5g8rf), {13,0,0,0,0,0,0,0}, (const void *)(gm_cl068ilmmnn), {12,0,0,0,0,0,0,0}, (const void *)(gm_cuu2lfe9n4v), {14,0,0,0,0,0,0,0}, (const void *)(gm_c3h3s5jkie2), {12,0,0,0,0,0,0,0}, (const void *)(gm_cm0cjka0fpf), {11,0,0,0,0,0,0,0}, (const void *)(gm_c3nl0itn1o0), {13,0,0,0,0,0,0,0}, (const void *)(gm_ceu749vsqmo), {17,0,0,0,0,0,0,0}, (const void *)(gm_chfnkbnjifj), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5ne1qdi7p7), {11,0,0,0,0,0,0,0}, (const void *)(gm_cunll0efv2j), {11,0,0,0,0,0,0,0}, (const void *)(gm_cb4jrc9plkq), {19,0,0,0,0,0,0,0}, (const void *)(gm_crrm9anqfhv), {15,0,0,0,0,0,0,0}, (const void *)(gm_cf8hev91dkj), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbelnljcumt), {7,0,0,0,0,0,0,0}, (const void *)(gm_cvui919229c), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9tbf5kn6tl), {9,0,0,0,0,0,0,0}, (const void *)(gm_cobmatgahr2), {12,0,0,0,0,0,0,0}, (const void *)(gm_cr81qftttec), {10,0,0,0,0,0,0,0}, (const void *)(gm_cs8it3e9mec), {11,0,0,0,0,0,0,0}, (const void *)(gm_cpeph8gngs4), {10,0,0,0,0,0,0,0}, (const void *)(gm_ch3mfoueubj), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd2cqltgnuk), {13,0,0,0,0,0,0,0}, (const void *)(gm_cuvjimstrol), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgqsormmsi7), {12,0,0,0,0,0,0,0}, (const void *)(gm_civt13vnv9n), {12,0,0,0,0,0,0,0}, (const void *)(gm_ccb0ck521b8), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgulv3d2peg), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9c6qa3epb5), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4ovarvfsjc), {12,0,0,0,0,0,0,0}, (const void *)(gm_c6vms2to55l), {18,0,0,0,0,0,0,0}, (const void *)(gm_cpqd0b1e8uh), {17,0,0,0,0,0,0,0}, (const void *)(gm_ckh0dpcur7l), {16,0,0,0,0,0,0,0}, (const void *)(gm_c30bpngvv1u), {10,0,0,0,0,0,0,0}, (const void *)(gm_c698icrakbf), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0jtb8fvgr7), {18,0,0,0,0,0,0,0}, (const void *)(gm_c4i9tbq4jp2), {10,0,0,0,0,0,0,0}, (const void *)(gm_c4sppdgtit8), {10,0,0,0,0,0,0,0}, (const void *)(gm_chpfct4scqa), {14,0,0,0,0,0,0,0}, (const void *)(gm_c745oh78qo8), {10,0,0,0,0,0,0,0}, (const void *)(gm_ctiei78sf42), {10,0,0,0,0,0,0,0}, (const void *)(gm_cleg9ubsf9f), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjut1evranu), {9,0,0,0,0,0,0,0}, (const void *)(gm_cqjtrmltmtu), {15,0,0,0,0,0,0,0}, (const void *)(gm_cujth2oe94i), {13,0,0,0,0,0,0,0}, (const void *)(gm_c75hes8tdud), {13,0,0,0,0,0,0,0}, (const void *)(gm_c7iven9h5qt), {13,0,0,0,0,0,0,0}, (const void *)(gm_csuk5s5ns14), {9,0,0,0,0,0,0,0}, (const void *)(gm_chgvt0rsds1), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct8t0km1pgh), {12,0,0,0,0,0,0,0}, (const void *)(gm_c54msktltch), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3d2pjdf78t), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbk7fb0v4v2), {9,0,0,0,0,0,0,0}, (const void *)(gm_cgc9hr1021o), {10,0,0,0,0,0,0,0}, (const void *)(gm_crhv8u8sgiq), {10,0,0,0,0,0,0,0}, (const void *)(gm_cvhbgsk35jf), {11,0,0,0,0,0,0,0}, (const void *)(gm_cfj50dv5mrf), {11,0,0,0,0,0,0,0}, (const void *)(gm_cj46m75hlsi), {15,0,0,0,0,0,0,0}, (const void *)(gm_cniq4qinavc), {12,0,0,0,0,0,0,0}, (const void *)(gm_cv7crkj7mt7), {11,0,0,0,0,0,0,0}, (const void *)(gm_cdtkluc7a3s), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0sg8qbv4bu), {10,0,0,0,0,0,0,0}, (const void *)(gm_cf42ocq6j1u), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0sfliq2gie), {19,0,0,0,0,0,0,0}, (const void *)(gm_c9duhm3iveh), {12,0,0,0,0,0,0,0}, (const void *)(gm_cclj1pndajq), {11,0,0,0,0,0,0,0}, (const void *)(gm_cibude7cge7), {14,0,0,0,0,0,0,0}, (const void *)(gm_ce1aejtffd8), {10,0,0,0,0,0,0,0}, (const void *)(gm_cie3tijdid4), {10,0,0,0,0,0,0,0}, (const void *)(gm_ckmgdap0vo4), {11,0,0,0,0,0,0,0}, (const void *)(gm_c9ckir401rl), {6,0,0,0,0,0,0,0}, (const void *)(gm_c8307f3kuo0), {12,0,0,0,0,0,0,0}, (const void *)(gm_c7gukvo7rv6), {19,0,0,0,0,0,0,0}, (const void *)(gm_ckf6dv8he27), {19,0,0,0,0,0,0,0}, (const void *)(gm_cp32j5neo11), {14,0,0,0,0,0,0,0}, (const void *)(gm_ceangd4rjng), {7,0,0,0,0,0,0,0}, (const void *)(gm_cpeh52lo85r), {12,0,0,0,0,0,0,0}, (const void *)(gm_c6dpeg7c7pn), {7,0,0,0,0,0,0,0}, (const void *)(gm_clgtg0b46eh), {15,0,0,0,0,0,0,0}, (const void *)(gm_cn2coo1ofi9), {11,0,0,0,0,0,0,0}, (const void *)(gm_cmm97l4mbhh), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfdfekjhhj7), {9,0,0,0,0,0,0,0}, (const void *)(gm_ccjo505203v), {14,0,0,0,0,0,0,0}, (const void *)(gm_cb1viblm2cm), {7,0,0,0,0,0,0,0}, (const void *)(gm_c5vuml78l75), {16,0,0,0,0,0,0,0}, (const void *)(gm_c6pvp49s3m1), {11,0,0,0,0,0,0,0}, (const void *)(gm_c54nit5ukoe), {12,0,0,0,0,0,0,0}, (const void *)(gm_cs7fgc95nmn), {14,0,0,0,0,0,0,0}, (const void *)(gm_caoirg8eval), {11,0,0,0,0,0,0,0}, (const void *)(gm_cp4p0akbgnm), {12,0,0,0,0,0,0,0}, (const void *)(gm_culi8v390e2), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0t9det7u7o), {16,0,0,0,0,0,0,0}, (const void *)(gm_c442kql22cq), {12,0,0,0,0,0,0,0}, (const void *)(gm_c50m5mluf6h), {16,0,0,0,0,0,0,0}, (const void *)(gm_ckdd232tjfg), {13,0,0,0,0,0,0,0}, (const void *)(gm_cn0lnoc9pj9), {16,0,0,0,0,0,0,0}, (const void *)(gm_csavhmtro2k), {8,0,0,0,0,0,0,0}, (const void *)(gm_c6qafc03bfj), {14,0,0,0,0,0,0,0}, (const void *)(gm_c05070hmfs4), {12,0,0,0,0,0,0,0}, (const void *)(gm_c1eoad251h1), {10,0,0,0,0,0,0,0}, (const void *)(gm_c91cd7lu02a), {10,0,0,0,0,0,0,0}, (const void *)(gm_cgbunlq9gnq), {9,0,0,0,0,0,0,0}, (const void *)(gm_ce521kfovcl), {6,0,0,0,0,0,0,0}, (const void *)(gm_c4en2i07i8i), {15,0,0,0,0,0,0,0}, (const void *)(gm_c84rngddst7), {13,0,0,0,0,0,0,0}, (const void *)(gm_cmjb6ei0gvr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cv7u8menguf), {10,0,0,0,0,0,0,0}, (const void *)(gm_c6fnt0nq7td), {14,0,0,0,0,0,0,0}, (const void *)(gm_celgptik2ns), {17,0,0,0,0,0,0,0}, (const void *)(gm_c4fgrm26frc), {10,0,0,0,0,0,0,0}, (const void *)(gm_csrkjnntvpb), {13,0,0,0,0,0,0,0}, (const void *)(gm_cv5m9kd1hcc), {9,0,0,0,0,0,0,0}, (const void *)(gm_cdbvv7dbe2p), {12,0,0,0,0,0,0,0}, (const void *)(gm_cd3asp9tet0), {13,0,0,0,0,0,0,0}, (const void *)(gm_cklbauaadar), {20,0,0,0,0,0,0,0}, (const void *)(gm_c7sdi0gm4a8), {11,0,0,0,0,0,0,0}, (const void *)(gm_ca1pm502jeg), {18,0,0,0,0,0,0,0}, (const void *)(gm_ctaibe1ro5g), {21,0,0,0,0,0,0,0}, (const void *)(gm_cialmrfrt6v), {18,0,0,0,0,0,0,0}, (const void *)(gm_ccnc3pvaotk), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5uac5io1qa), {17,0,0,0,0,0,0,0}, (const void *)(gm_c52um7bf20r), {23,0,0,0,0,0,0,0}, (const void *)(gm_c8oe8vlj4ke), {24,0,0,0,0,0,0,0}, (const void *)(gm_c6tg20aq612), {22,0,0,0,0,0,0,0}, (const void *)(gm_cam4dn6da2t), {22,0,0,0,0,0,0,0}, (const void *)(gm_c14rqmb7h1u), {23,0,0,0,0,0,0,0}, (const void *)(gm_cv13b5dmjab), {20,0,0,0,0,0,0,0}, (const void *)(gm_c1n1qv5oass), {24,0,0,0,0,0,0,0}, (const void *)(gm_ciitem1cqb6), {23,0,0,0,0,0,0,0}, (const void *)(gm_cj8mioqg6ek), {16,0,0,0,0,0,0,0}, (const void *)(gm_cektk0nft5d), {16,0,0,0,0,0,0,0}, (const void *)(gm_cov7oqmmod0), {15,0,0,0,0,0,0,0}, (const void *)(gm_csti71l2ck1), {17,0,0,0,0,0,0,0}, (const void *)(gm_c13tbvpfvpd), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1unedu7mai), {18,0,0,0,0,0,0,0}, (const void *)(gm_c6j8058db1d), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnvn9e61625), {15,0,0,0,0,0,0,0}, (const void *)(gm_cq14vvmh5r7), {17,0,0,0,0,0,0,0}, (const void *)(gm_cq6gqik2s1h), {20,0,0,0,0,0,0,0}, (const void *)(gm_cap3hkkh5ci), {20,0,0,0,0,0,0,0}, (const void *)(gm_c8jmko9j978), {21,0,0,0,0,0,0,0}, (const void *)(gm_cakc79h4gvf), {20,0,0,0,0,0,0,0}, (const void *)(gm_c9j8f2tu59j), {22,0,0,0,0,0,0,0}, (const void *)(gm_c9kri8ln3hm), {21,0,0,0,0,0,0,0}, (const void *)(gm_cuqn6i3tptn), {21,0,0,0,0,0,0,0}, (const void *)(gm_cq2uraomhu9), {20,0,0,0,0,0,0,0}, (const void *)(gm_cpdb77s5j2v), {15,0,0,0,0,0,0,0}, (const void *)(gm_clgca1ft5dt), {18,0,0,0,0,0,0,0}, (const void *)(gm_cp23l1cij8b), {16,0,0,0,0,0,0,0}, (const void *)(gm_c6bnchvcedv), {17,0,0,0,0,0,0,0}, (const void *)(gm_c00ivs13m2m), {15,0,0,0,0,0,0,0}, (const void *)(gm_ccre7kpappa), {23,0,0,0,0,0,0,0}, (const void *)(gm_c6f54c4p78q), {15,0,0,0,0,0,0,0}, (const void *)(gm_ch9nnksv216), {14,0,0,0,0,0,0,0}, (const void *)(gm_cffai9kmmb2), {17,0,0,0,0,0,0,0}, (const void *)(gm_cnmo8i5aa90), {17,0,0,0,0,0,0,0}, (const void *)(gm_cfa4jh178ij), {16,0,0,0,0,0,0,0}, (const void *)(gm_c6s67f069bl), {16,0,0,0,0,0,0,0}, (const void *)(gm_cdu9p2kie9c), {17,0,0,0,0,0,0,0}, (const void *)(gm_cm1tq5o87bt), {18,0,0,0,0,0,0,0}, (const void *)(gm_chaq9rl4vvu), {13,0,0,0,0,0,0,0}, (const void *)(gm_ckdj3okpgj9), {13,0,0,0,0,0,0,0}, (const void *)(gm_clljj6h6pa8), {14,0,0,0,0,0,0,0}, (const void *)(gm_cukmm2kejq6), {21,0,0,0,0,0,0,0}, (const void *)(gm_cr6uj7150ti), {18,0,0,0,0,0,0,0}, (const void *)(gm_cgn29r9e0i5), {17,0,0,0,0,0,0,0}, (const void *)(gm_cthpb0cm499), {15,0,0,0,0,0,0,0}, (const void *)(gm_cj4shsjdj22), {16,0,0,0,0,0,0,0}, (const void *)(gm_cibj93j92q4), {17,0,0,0,0,0,0,0}, (const void *)(gm_c053o7qte86), {15,0,0,0,0,0,0,0}, (const void *)(gm_ciuibkufnof), {18,0,0,0,0,0,0,0}, (const void *)(gm_cnbko06jh1o), {16,0,0,0,0,0,0,0}, (const void *)(gm_c219lo3tbqj), {18,0,0,0,0,0,0,0}, (const void *)(gm_cehc7j9vb7d), {16,0,0,0,0,0,0,0}, (const void *)(gm_ch8vssm8l18), {20,0,0,0,0,0,0,0}, (const void *)(gm_ctrgaa6ctff), {15,0,0,0,0,0,0,0}, (const void *)(gm_cff7ntdcqgv), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmnvl4hv2j1), {22,0,0,0,0,0,0,0}, (const void *)(gm_c9325bg5d5n), {20,0,0,0,0,0,0,0}, (const void *)(gm_c35rk221m6f), {17,0,0,0,0,0,0,0}, (const void *)(gm_cic57t7f37l), {12,0,0,0,0,0,0,0}, (const void *)(gm_chltlcpk195), {16,0,0,0,0,0,0,0}, (const void *)(gm_coh1e7e89dm), {18,0,0,0,0,0,0,0}, (const void *)(gm_cb0n6fqsrb3), {24,0,0,0,0,0,0,0}, (const void *)(gm_cl3emhjna2g), {14,0,0,0,0,0,0,0}, (const void *)(gm_c915b92mhbu), {17,0,0,0,0,0,0,0}, (const void *)(gm_covf22d3oui), {18,0,0,0,0,0,0,0}, (const void *)(gm_chvlblunanh), {17,0,0,0,0,0,0,0}, (const void *)(gm_cbnmddokmnh), {17,0,0,0,0,0,0,0}, (const void *)(gm_cpgkpi0f3n0), {21,0,0,0,0,0,0,0}, (const void *)(gm_cee6alni84n), {22,0,0,0,0,0,0,0}, (const void *)(gm_cldhpk3upuk), {18,0,0,0,0,0,0,0}, (const void *)(gm_c6hh6f4o5ir), {12,0,0,0,0,0,0,0}, (const void *)(gm_chrsbui3cm4), {15,0,0,0,0,0,0,0}, (const void *)(gm_c7m2l6e7sii), {22,0,0,0,0,0,0,0}, (const void *)(gm_c1entof7nos), {20,0,0,0,0,0,0,0}, (const void *)(gm_ctdcapglo96), {18,0,0,0,0,0,0,0}, (const void *)(gm_c7ltnjoj7h0), {12,0,0,0,0,0,0,0}, (const void *)(gm_cu1be7458gk), {18,0,0,0,0,0,0,0}, (const void *)(gm_cqpv5sge34t), {12,0,0,0,0,0,0,0}, (const void *)(gm_c549jcdls48), {13,0,0,0,0,0,0,0}, (const void *)(gm_c38rnp4kme8), {12,0,0,0,0,0,0,0}, (const void *)(gm_ckrfej71a5k), {18,0,0,0,0,0,0,0}, (const void *)(gm_cp014tljtdr), {16,0,0,0,0,0,0,0}, (const void *)(gm_ctqik1e65jr), {15,0,0,0,0,0,0,0}, (const void *)(gm_coulhkfdrsi), {19,0,0,0,0,0,0,0}, (const void *)(gm_ck0equ0fbj9), {17,0,0,0,0,0,0,0}, (const void *)(gm_c724iu5qj0d), {13,0,0,0,0,0,0,0}, (const void *)(gm_c8s6v44leee), {10,0,0,0,0,0,0,0}, (const void *)(gm_caqh3u0blfn), {16,0,0,0,0,0,0,0}, (const void *)(gm_c2fgcnnq1bl), {15,0,0,0,0,0,0,0}, (const void *)(gm_citk5edkcqp), {14,0,0,0,0,0,0,0}, (const void *)(gm_c9tvne3js0e), {17,0,0,0,0,0,0,0}, (const void *)(gm_c45ehmc57pf), {17,0,0,0,0,0,0,0}, (const void *)(gm_ccu1qivv473), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1eg00ulacp), {16,0,0,0,0,0,0,0}, (const void *)(gm_c8909h20sm5), {12,0,0,0,0,0,0,0}, (const void *)(gm_c09d8f5emq2), {15,0,0,0,0,0,0,0}, (const void *)(gm_cc2uavlfe5j), {14,0,0,0,0,0,0,0}, (const void *)(gm_c552ghmnbid), {14,0,0,0,0,0,0,0}, (const void *)(gm_cn5o874ur98), {12,0,0,0,0,0,0,0}, (const void *)(gm_cf7bbg3kchd), {14,0,0,0,0,0,0,0}, (const void *)(gm_c65pvc2h2tk), {15,0,0,0,0,0,0,0}, (const void *)(gm_cd9fv8h5o7e), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqst7jtp7bb), {11,0,0,0,0,0,0,0}, (const void *)(gm_cekab4jpsrf), {12,0,0,0,0,0,0,0}, (const void *)(gm_ccpsd5gpvd8), {15,0,0,0,0,0,0,0}, (const void *)(gm_crot4isss5v), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0lfv54k6r7), {16,0,0,0,0,0,0,0}, (const void *)(gm_cbo8f9gb25l), {15,0,0,0,0,0,0,0}, (const void *)(gm_c97e91sa19p), {18,0,0,0,0,0,0,0}, (const void *)(gm_c7fk7mfqta9), {18,0,0,0,0,0,0,0}, (const void *)(gm_cgoj4ekd4vv), {17,0,0,0,0,0,0,0}, (const void *)(gm_chs9trk7bhu), {16,0,0,0,0,0,0,0}, (const void *)(gm_ce25dls3u3j), {15,0,0,0,0,0,0,0}, (const void *)(gm_csp12i1pcsc), {15,0,0,0,0,0,0,0}, (const void *)(gm_cos9sb6a9lb), {23,0,0,0,0,0,0,0}, (const void *)(gm_cda87ofb37h), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9pp3bkvvr9), {16,0,0,0,0,0,0,0}, (const void *)(gm_chrfredpb1r), {15,0,0,0,0,0,0,0}, (const void *)(gm_c35egpeti8t), {14,0,0,0,0,0,0,0}, (const void *)(gm_c1vc6d15as0), {15,0,0,0,0,0,0,0}, (const void *)(gm_c8s6pvak3q8), {12,0,0,0,0,0,0,0}, (const void *)(gm_cavc0ou64uv), {19,0,0,0,0,0,0,0}, (const void *)(gm_cgg4vrclotn), {12,0,0,0,0,0,0,0}, (const void *)(gm_cba3jrqnjfl), {13,0,0,0,0,0,0,0}, (const void *)(gm_c643lc4i617), {12,0,0,0,0,0,0,0}, (const void *)(gm_can8b2cka31), {21,0,0,0,0,0,0,0}, (const void *)(gm_crtq4670krk), {14,0,0,0,0,0,0,0}, (const void *)(gm_cos1udeokrj), {18,0,0,0,0,0,0,0}, (const void *)(gm_c1baacolpvn), {22,0,0,0,0,0,0,0}, (const void *)(gm_cbqc8ovk0vh), {17,0,0,0,0,0,0,0}, (const void *)(gm_cavsou3kqt1), {18,0,0,0,0,0,0,0}, (const void *)(gm_cq14nqbdq1a), {17,0,0,0,0,0,0,0}, (const void *)(gm_c2peh2oai6n), {19,0,0,0,0,0,0,0}, (const void *)(gm_c2af99kf3lg), {19,0,0,0,0,0,0,0}, (const void *)(gm_cdr8148n2gk), {19,0,0,0,0,0,0,0}, (const void *)(gm_cm9ldriiuh3), {17,0,0,0,0,0,0,0}, (const void *)(gm_clcpmme523s), {16,0,0,0,0,0,0,0}, (const void *)(gm_cukl9ejesrj), {19,0,0,0,0,0,0,0}, (const void *)(gm_c7t1lf9pblu), {17,0,0,0,0,0,0,0}, (const void *)(gm_ch5u9frk98n), {15,0,0,0,0,0,0,0}, (const void *)(gm_c09u74kvf9h), {13,0,0,0,0,0,0,0}, (const void *)(gm_cni3mv6q6ld), {18,0,0,0,0,0,0,0}, (const void *)(gm_c5h89pagcf8), {14,0,0,0,0,0,0,0}, (const void *)(gm_cmr2u0aq0b8), {20,0,0,0,0,0,0,0}, (const void *)(gm_cem48kcc3p0), {18,0,0,0,0,0,0,0}, (const void *)(gm_cnth7sosn9j), {16,0,0,0,0,0,0,0}, (const void *)(gm_ct4t85j3rdg), {15,0,0,0,0,0,0,0}, (const void *)(gm_cuiqu1b2umh), {16,0,0,0,0,0,0,0}, (const void *)(gm_cqf4s3flj4h), {20,0,0,0,0,0,0,0}, (const void *)(gm_chkviv7pvtm), {20,0,0,0,0,0,0,0}, (const void *)(gm_c6k3co830ua), {15,0,0,0,0,0,0,0}, (const void *)(gm_csqfnn00r2r), {12,0,0,0,0,0,0,0}, (const void *)(gm_cck3vc149v3), {15,0,0,0,0,0,0,0}, (const void *)(gm_cgl3c0oijit), {15,0,0,0,0,0,0,0}, (const void *)(gm_ceinhf8vokj), {17,0,0,0,0,0,0,0}, (const void *)(gm_cv36kcjlogo), {16,0,0,0,0,0,0,0}, (const void *)(gm_cvpro1csih8), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0qnbsji8r6), {16,0,0,0,0,0,0,0}, (const void *)(gm_c6rmt82u91u), {14,0,0,0,0,0,0,0}, (const void *)(gm_cioackfqm3q), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3hq4ckc7nv), {18,0,0,0,0,0,0,0}, (const void *)(gm_c90o7l8r4tl), {22,0,0,0,0,0,0,0}, (const void *)(gm_cr2krkjsin8), {20,0,0,0,0,0,0,0}, (const void *)(gm_c4p90q10ft8), {19,0,0,0,0,0,0,0}, (const void *)(gm_ci0i5rolqsi), {21,0,0,0,0,0,0,0}, (const void *)(gm_cfpch6sscl6), {20,0,0,0,0,0,0,0}, (const void *)(gm_chifcrrtlq6), {12,0,0,0,0,0,0,0}, (const void *)(gm_c92tnhoa5ol), {23,0,0,0,0,0,0,0}, (const void *)(gm_cl1679u3lhc), {21,0,0,0,0,0,0,0}, (const void *)(gm_c0bc5ul80vj), {20,0,0,0,0,0,0,0}, (const void *)(gm_cla8qo6m2uf), {24,0,0,0,0,0,0,0}, (const void *)(gm_cterc4l1j7m), {22,0,0,0,0,0,0,0}, (const void *)(gm_ccvnkvpsr0h), {21,0,0,0,0,0,0,0}, (const void *)(gm_c7t1mfiva6t), {15,0,0,0,0,0,0,0}, (const void *)(gm_ca5ign4gosf), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5itek6vv3h), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1nhtbpeiqm), {13,0,0,0,0,0,0,0}, (const void *)(gm_co76j4i0n2u), {13,0,0,0,0,0,0,0}, (const void *)(gm_ctre7v13hrp), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbcl8p7hoh9), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd42bnvdk3m), {15,0,0,0,0,0,0,0}, (const void *)(gm_caip1m9o9dh), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0bluet5tqn), {15,0,0,0,0,0,0,0}, (const void *)(gm_cea6pgnr9af), {14,0,0,0,0,0,0,0}, (const void *)(gm_cntbbgg0ksv), {5,0,0,0,0,0,0,0}, (const void *)(gm_c6p5vtbuo7t), {10,0,0,0,0,0,0,0}, (const void *)(gm_cc3iks1lr9m), {15,0,0,0,0,0,0,0}, (const void *)(gm_ci6o7j2rlpi), {15,0,0,0,0,0,0,0}, (const void *)(gm_c6tvm32g8m7), {18,0,0,0,0,0,0,0}, (const void *)(gm_cd486pgpfc0), {14,0,0,0,0,0,0,0}, (const void *)(gm_cbc9qpsekjo), {7,0,0,0,0,0,0,0}, (const void *)(gm_cah8qm28s5k), {11,0,0,0,0,0,0,0}, (const void *)(gm_c23rgfml07j), {16,0,0,0,0,0,0,0}, (const void *)(gm_cu2ml7b468v), {14,0,0,0,0,0,0,0}, (const void *)(gm_cvb6p4k5uev), {16,0,0,0,0,0,0,0}, (const void *)(gm_chf3gnfnr6i), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbfi5gjqjer), {16,0,0,0,0,0,0,0}, (const void *)(gm_cp7cfdkotlv), {11,0,0,0,0,0,0,0}, (const void *)(gm_coa9v4qhj2e), {7,0,0,0,0,0,0,0}, (const void *)(gm_cakvefjou27), {13,0,0,0,0,0,0,0}, (const void *)(gm_ch2vbddf1s9), {11,0,0,0,0,0,0,0}, (const void *)(gm_cokt7vd3hp0), {16,0,0,0,0,0,0,0}, (const void *)(gm_c1bcmj9f8tp), {11,0,0,0,0,0,0,0}, (const void *)(gm_cplltn1q5sl), {8,0,0,0,0,0,0,0}, (const void *)(gm_cqis01v7ki8), {14,0,0,0,0,0,0,0}, (const void *)(gm_crqc5o85pbm), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6ei0cmqaav), {14,0,0,0,0,0,0,0}, (const void *)(gm_cv657i8h7bn), {12,0,0,0,0,0,0,0}, (const void *)(gm_c50hcrjhvep), {13,0,0,0,0,0,0,0}, (const void *)(gm_ck6qp9ff2ql), {12,0,0,0,0,0,0,0}, (const void *)(gm_cat8jo2c1dm), {14,0,0,0,0,0,0,0}, (const void *)(gm_c98kbje3nof), {13,0,0,0,0,0,0,0}, (const void *)(gm_cpfj0htgo96), {13,0,0,0,0,0,0,0}, (const void *)(gm_c976g7lfbn1), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1c6khd6f9i), {16,0,0,0,0,0,0,0}, (const void *)(gm_c8uo15gmu2m), {12,0,0,0,0,0,0,0}, (const void *)(gm_cqnl7knnepi), {14,0,0,0,0,0,0,0}, (const void *)(gm_ckfl9pu50jq), {13,0,0,0,0,0,0,0}, (const void *)(gm_centbr35b1a), {13,0,0,0,0,0,0,0}, (const void *)(gm_cclbiqneun3), {13,0,0,0,0,0,0,0}, (const void *)(gm_cf2nr09sdbe), {18,0,0,0,0,0,0,0}, (const void *)(gm_ck1elso50jm), {12,0,0,0,0,0,0,0}, (const void *)(gm_cs08engg86l), {15,0,0,0,0,0,0,0}, (const void *)(gm_c24peb9hkig), {16,0,0,0,0,0,0,0}, (const void *)(gm_c43425hq04q), {13,0,0,0,0,0,0,0}, (const void *)(gm_cd30bp52p78), {11,0,0,0,0,0,0,0}, (const void *)(gm_c9s9buvte9a), {9,0,0,0,0,0,0,0}, (const void *)(gm_cgiip34f79a), {7,0,0,0,0,0,0,0}, (const void *)(gm_cg1bk13pikr), {12,0,0,0,0,0,0,0}, (const void *)(gm_cigsa4p76q6), {11,0,0,0,0,0,0,0}, (const void *)(gm_cgblqgse81h), {14,0,0,0,0,0,0,0}, (const void *)(gm_ct9d9vi6qer), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4uj2semerk), {14,0,0,0,0,0,0,0}, (const void *)(gm_cpc2t1ecltu), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct81fa93f95), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1keu5gcn1a), {7,0,0,0,0,0,0,0}, (const void *)(gm_c3ao1begegp), {11,0,0,0,0,0,0,0}, (const void *)(gm_cugsd925buo), {11,0,0,0,0,0,0,0}, (const void *)(gm_ca17ie33vf7), {13,0,0,0,0,0,0,0}, (const void *)(gm_csrs2siqj5e), {7,0,0,0,0,0,0,0}, (const void *)(gm_cjau0k9jnb9), {8,0,0,0,0,0,0,0}, (const void *)(gm_cfhacae4gnd), {14,0,0,0,0,0,0,0}, (const void *)(gm_cbpar63houn), {17,0,0,0,0,0,0,0}, (const void *)(gm_c0pm6drl4o8), {12,0,0,0,0,0,0,0}, (const void *)(gm_cutlkg8309m), {9,0,0,0,0,0,0,0}, (const void *)(gm_coc7krmkcen), {9,0,0,0,0,0,0,0}, (const void *)(gm_cesmmd5g0rf), {12,0,0,0,0,0,0,0}, (const void *)(gm_clcmnb0pep6), {14,0,0,0,0,0,0,0}, (const void *)(gm_c3mpknmgmbg), {8,0,0,0,0,0,0,0}, (const void *)(gm_c974hu6vu6h), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqco476hvug), {14,0,0,0,0,0,0,0}, (const void *)(gm_creeuu92qng), {11,0,0,0,0,0,0,0}, (const void *)(gm_cvvm5stujih), {12,0,0,0,0,0,0,0}, (const void *)(gm_clpf1aqtirk), {8,0,0,0,0,0,0,0}, (const void *)(gm_c10la7m6e0j), {12,0,0,0,0,0,0,0}, (const void *)(gm_c18g9s5k38s), {12,0,0,0,0,0,0,0}, (const void *)(gm_c1qnml3sufj), {13,0,0,0,0,0,0,0}, (const void *)(gm_cmeuesugllm), {12,0,0,0,0,0,0,0}, (const void *)(gm_ch0hnmqjs73), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0dc5d8i3be), {9,0,0,0,0,0,0,0}, (const void *)(gm_ctr1cddo24j), {16,0,0,0,0,0,0,0}, (const void *)(gm_cbgocko17bu), {14,0,0,0,0,0,0,0}, (const void *)(gm_cbc0hf8nsck), {14,0,0,0,0,0,0,0}, (const void *)(gm_cif30m7e0qt), {15,0,0,0,0,0,0,0}, (const void *)(gm_c378qsc78ck), {15,0,0,0,0,0,0,0}, (const void *)(gm_cef4glles0u), {21,0,0,0,0,0,0,0}, (const void *)(gm_c725uahf8up), {14,0,0,0,0,0,0,0}, (const void *)(gm_cipg047keqq), {15,0,0,0,0,0,0,0}, (const void *)(gm_c2k1f2jhbqh), {10,0,0,0,0,0,0,0}, (const void *)(gm_cfn3abpf96o), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0rmo8q1dkp), {8,0,0,0,0,0,0,0}, (const void *)(gm_caiqsa3gdof), {7,0,0,0,0,0,0,0}, (const void *)(gm_cjipe3onep2), {13,0,0,0,0,0,0,0}, (const void *)(gm_celndhiftq4), {7,0,0,0,0,0,0,0}, (const void *)(gm_ch01hdtnibn), {13,0,0,0,0,0,0,0}, (const void *)(gm_ckg27k8f7eg), {17,0,0,0,0,0,0,0}, (const void *)(gm_crj72mh8evn), {13,0,0,0,0,0,0,0}, (const void *)(gm_c01fm5fgf4g), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9s1bhtkua2), {18,0,0,0,0,0,0,0}, (const void *)(gm_ccpavf5oo2l), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5plf4d35dk), {13,0,0,0,0,0,0,0}, (const void *)(gm_cm72c7depso), {13,0,0,0,0,0,0,0}, (const void *)(gm_cii46np4h0j), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0vhvgpd2rk), {7,0,0,0,0,0,0,0}, (const void *)(gm_cqr9rvarpt8), {11,0,0,0,0,0,0,0}, (const void *)(gm_ck4017l11v7), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3je9nctmkk), {7,0,0,0,0,0,0,0}, (const void *)(gm_cg6nbhmradv), {6,0,0,0,0,0,0,0}, (const void *)(gm_cpv52r5d7up), {9,0,0,0,0,0,0,0}, (const void *)(gm_caj06vdosml), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjl0se721rv), {14,0,0,0,0,0,0,0}, (const void *)(gm_cb03v7i8scc), {8,0,0,0,0,0,0,0}, (const void *)(gm_c3meqk938n6), {7,0,0,0,0,0,0,0}, (const void *)(gm_ckgnslaqhli), {7,0,0,0,0,0,0,0}, (const void *)(gm_cithjtu056p), {7,0,0,0,0,0,0,0}, (const void *)(gm_cp35mgmo7du), {10,0,0,0,0,0,0,0}, (const void *)(gm_c9rboihikeg), {6,0,0,0,0,0,0,0}, (const void *)(gm_chcnf2m1779), {14,0,0,0,0,0,0,0}, (const void *)(gm_cp0p4coohv4), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjvp6fhb4up), {11,0,0,0,0,0,0,0}, (const void *)(gm_cen32tsjhkp), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbqut6augik), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0n5n0ghkru), {13,0,0,0,0,0,0,0}, (const void *)(gm_c903qc3thu8), {19,0,0,0,0,0,0,0}, (const void *)(gm_cr4pqt6u5v8), {14,0,0,0,0,0,0,0}, (const void *)(gm_c1m5jeofbte), {16,0,0,0,0,0,0,0}, (const void *)(gm_c9ivqlrdgh5), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4jhf5b930d), {17,0,0,0,0,0,0,0}, (const void *)(gm_currjt956ml), {15,0,0,0,0,0,0,0}, (const void *)(gm_cmur17igjml), {14,0,0,0,0,0,0,0}, (const void *)(gm_csf9fkrsq3t), {7,0,0,0,0,0,0,0}, (const void *)(gm_cuatq5eq33c), {7,0,0,0,0,0,0,0}, (const void *)(gm_cohiu0r57ve), {14,0,0,0,0,0,0,0}, (const void *)(gm_c3b3ntg3563), {10,0,0,0,0,0,0,0}, (const void *)(gm_co5hhpf92v7), {7,0,0,0,0,0,0,0}, (const void *)(gm_cg17gr1737i), {14,0,0,0,0,0,0,0}, (const void *)(gm_c70orojok3s), {11,0,0,0,0,0,0,0}, (const void *)(gm_cummm45luef), {17,0,0,0,0,0,0,0}, (const void *)(gm_coq6u2k8j1i), {10,0,0,0,0,0,0,0}, (const void *)(gm_ch6cdlub6cm), {12,0,0,0,0,0,0,0}, (const void *)(gm_c18ivp1iv44), {12,0,0,0,0,0,0,0}, (const void *)(gm_cq6n9v45ihc), {10,0,0,0,0,0,0,0}, (const void *)(gm_c10ecu0jncn), {10,0,0,0,0,0,0,0}, (const void *)(gm_cfgpouj1tf2), {7,0,0,0,0,0,0,0}, (const void *)(gm_ciskkcj7pf5), {18,0,0,0,0,0,0,0}, (const void *)(gm_c23h0ri4d4a), {20,0,0,0,0,0,0,0}, (const void *)(gm_cheo57u0oc5), {14,0,0,0,0,0,0,0}, (const void *)(gm_c8n9b71tnkk), {13,0,0,0,0,0,0,0}, (const void *)(gm_chf21jf6dpj), {15,0,0,0,0,0,0,0}, (const void *)(gm_ciealuinobm), {15,0,0,0,0,0,0,0}, (const void *)(gm_coriqdvruni), {17,0,0,0,0,0,0,0}, (const void *)(gm_cujjfd1gm80), {12,0,0,0,0,0,0,0}, (const void *)(gm_crvo8fse4ep), {18,0,0,0,0,0,0,0}, (const void *)(gm_cskd4jgkqmu), {17,0,0,0,0,0,0,0}, (const void *)(gm_cdrhbmd9op5), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0oup9g43ut), {18,0,0,0,0,0,0,0}, (const void *)(gm_chdj7aot6pk), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbjp84sumfs), {14,0,0,0,0,0,0,0}, (const void *)(gm_cms0cf6gp3l), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbl5sc9878f), {14,0,0,0,0,0,0,0}, (const void *)(gm_cv9nj2tsifk), {16,0,0,0,0,0,0,0}, (const void *)(gm_cv6m1mmdqrh), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4kvb24l6bd), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0qhi2ort1m), {14,0,0,0,0,0,0,0}, (const void *)(gm_c941hmri2et), {12,0,0,0,0,0,0,0}, (const void *)(gm_c7oshg6bkmd), {18,0,0,0,0,0,0,0}, (const void *)(gm_ce1ui62fnao), {14,0,0,0,0,0,0,0}}};
const gm_k11pi2rpnhm_t gm_k11pi2rpnhm[1] __attribute__((aligned(8))) = {{(const void *)(gm_sjdp8sdklbijb), {25,0,0,0,0,0,0,0,33,0,0,0,13,0,0,0}, (const void *)(gm_sc3bqijmg4vn7), {13,0,0,0,0,0,0,0}}};
const gm_k1gpm544osk_t gm_k1gpm544osk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,22,1,0,0,28,0,0,0}, (const void *)(gm_sdl557c0gjrbv), {9,0,0,0,0,0,0,0}}};
const gm_k1il0ud64tm_t gm_k1il0ud64tm[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh60fnu12bsq9), {23,0,0,0,0,0,0,0,81,1,0,0,13,0,0,0}, (const void *)(gm_sje5ju3g50khr), {12,0,0,0,0,0,0,0}}};
const gm_k2ua9ue91iv_t gm_k2ua9ue91iv[1] __attribute__((aligned(8))) = {{(const void *)(gm_sljn8aau5qd4v), {22,0,0,0,0,0,0,0,22,0,0,0,5,0,0,0}, (const void *)(gm_s1k6vrpuaktdj), {12,0,0,0,0,0,0,0}}};
const gm_k3p5tpmcn7n_t gm_k3p5tpmcn7n[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,73,1,0,0,93,0,0,0}, (const void *)(gm_srnn7fn5ngpbk), {16,0,0,0,0,0,0,0}}};
const gm_k3qnjkhjnk8_t gm_k3qnjkhjnk8[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgksioc7kn741), {21,0,0,0,0,0,0,0,104,0,0,0,5,0,0,0}, (const void *)(gm_sqt833mkm755s), {11,0,0,0,0,0,0,0}}};
const gm_k45m1fj9528_t gm_k45m1fj9528[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,36,1,0,0,23,0,0,0}, (const void *)(gm_s1r58jmps9mcc), {6,0,0,0,0,0,0,0}}};
const gm_k54eur9p2kj_t gm_k54eur9p2kj[1] __attribute__((aligned(8))) = {{(const void *)(gm_st4c97p4hek1p), {26,0,0,0,0,0,0,0,54,1,0,0,18,0,0,0}, (const void *)(gm_sskmdsnq9bigv), {9,0,0,0,0,0,0,0}}};
const gm_k6lr7kk1uhi_t gm_k6lr7kk1uhi[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4fmgp9ttvr01), {20,0,0,0,0,0,0,0,77,0,0,0,15,0,0,0}, (const void *)(gm_st5m8p9gv610i), {11,0,0,0,0,0,0,0}}};
const gm_k8upcoeidcs_t gm_k8upcoeidcs[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,232,0,0,0,12,0,0,0}, (const void *)(gm_sn4ua1mltfudn), {12,0,0,0,0,0,0,0}}};
const gm_k9m2lqhht0i_t gm_k9m2lqhht0i[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,25,1,0,0,94,1,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_kbf27jv5kpk_t gm_kbf27jv5kpk[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,134,0,0,0,13,0,0,0}, (const void *)(gm_s9kh4fss59pii), {10,0,0,0,0,0,0,0}}};
const gm_kbjifba7ps3_t gm_kbjifba7ps3[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,142,0,0,0,12,0,0,0}, (const void *)(gm_s9kh4fss59pii), {10,0,0,0,0,0,0,0}}};
const gm_kcm6mkkh6ue_t gm_kcm6mkkh6ue[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,174,1,0,0,33,0,0,0}, (const void *)(gm_s018g1qkt4p93), {8,0,0,0,0,0,0,0}}};
const gm_kdb770n0l0s_t gm_kdb770n0l0s[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh60fnu12bsq9), {23,0,0,0,0,0,0,0,131,1,0,0,13,0,0,0}, (const void *)(gm_sje5ju3g50khr), {12,0,0,0,0,0,0,0}}};
const gm_kdqikkhqgai_t gm_kdqikkhqgai[1] __attribute__((aligned(8))) = {{(const void *)(gm_s0dtioet3p4f6), {22,0,0,0,0,0,0,0,51,3,0,0,27,0,0,0}, (const void *)(gm_si79ifa4rrmhl), {16,0,0,0,0,0,0,0}}};
const gm_kfdtaoae0ak_t gm_kfdtaoae0ak[1] __attribute__((aligned(8))) = {{(const void *)(gm_svksed7nkdegg), {24,0,0,0,0,0,0,0,129,1,0,0,29,0,0,0}, (const void *)(gm_sjhccr3h0np2l), {14,0,0,0,0,0,0,0}}};
const gm_kgavgn2qgr2_t gm_kgavgn2qgr2[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp8o48ld4n4jq), {23,0,0,0,0,0,0,0,223,0,0,0,34,0,0,0}, (const void *)(gm_s0flic1r29j4i), {13,0,0,0,0,0,0,0}}};
const gm_kimndfd9lii_t gm_kimndfd9lii[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssjpne8pvea7e), {22,0,0,0,0,0,0,0,87,0,0,0,15,0,0,0}, (const void *)(gm_sffaaft3ajevm), {13,0,0,0,0,0,0,0}}};
const gm_kj5f9cdq5m7_t gm_kj5f9cdq5m7[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,24,0,0,0,12,0,0,0}, (const void *)(gm_s2896q8ilkoo5), {12,0,0,0,0,0,0,0}}};
const gm_klq2pa6s1j6_t gm_klq2pa6s1j6[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,37,0,0,0,15,0,0,0}, (const void *)(gm_sgc0gatbmtea3), {12,0,0,0,0,0,0,0}}};
const gm_kltovid0hhm_t gm_kltovid0hhm[1] __attribute__((aligned(8))) = {{(const void *)(gm_sdfduguk3l2aa), {23,0,0,0,0,0,0,0,29,0,0,0,13,0,0,0}, (const void *)(gm_sqbuqmutur6lc), {15,0,0,0,0,0,0,0}}};
const gm_klutsknlgnh_t gm_klutsknlgnh[1] __attribute__((aligned(8))) = {{(const void *)(gm_st4c97p4hek1p), {26,0,0,0,0,0,0,0,125,0,0,0,24,0,0,0}, (const void *)(gm_sq7k2sk4t9rbi), {10,0,0,0,0,0,0,0}}};
const gm_kn1hdp39qbe_t gm_kn1hdp39qbe[1] __attribute__((aligned(8))) = {{(const void *)(gm_s52q23iitpabs), {29,0,0,0,0,0,0,0,82,0,0,0,80,0,0,0}, (const void *)(gm_sc7o25d56sh4d), {8,0,0,0,0,0,0,0}}};
const gm_knq4uqgsr5j_t gm_knq4uqgsr5j[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7svim2n95chf), {24,0,0,0,0,0,0,0,106,0,0,0,15,0,0,0}, (const void *)(gm_s92bsau1tocac), {11,0,0,0,0,0,0,0}}};
const gm_kpclhf1j4tq_t gm_kpclhf1j4tq[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,42,1,0,0,33,0,0,0}, (const void *)(gm_sdl557c0gjrbv), {9,0,0,0,0,0,0,0}}};
const gm_kr8nonvhg6m_t gm_kr8nonvhg6m[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,225,0,0,0,27,0,0,0}, (const void *)(gm_sqmomruhb75c5), {7,0,0,0,0,0,0,0}}};
const gm_kscgphh3fur_t gm_kscgphh3fur[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4fmgp9ttvr01), {20,0,0,0,0,0,0,0,93,0,0,0,48,0,0,0}, (const void *)(gm_st5m8p9gv610i), {11,0,0,0,0,0,0,0}}};
const gm_ktvh7tbffir_t gm_ktvh7tbffir[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,153,1,0,0,15,0,0,0}, (const void *)(gm_seuvbccnpe8q7), {8,0,0,0,0,0,0,0}}};
const gm_kv9tiemridp_t gm_kv9tiemridp[1] __attribute__((aligned(8))) = {{(const void *)(gm_s5cfou479ljhn), {28,0,0,0,0,0,0,0,51,0,0,0,63,0,0,0}, (const void *)(gm_st2tqp657i86j), {7,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl0e2i60vm7gtr_s[] = {NULL};
const gm_spec *const gm_tpl0euitr9hdia5_s[] = {NULL};
const gm_spec *const gm_tpl0ke3r8fiia4r_s[] = {NULL};
const gm_spec *const gm_tpl0nkr24e0pbov_s[] = {NULL};
const gm_spec *const gm_tpl0o9c14r51hfo_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0pd502nvjf7a_s[] = {NULL};
const gm_spec *const gm_tpl1b6i0i4ofgst_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1c171lb88cdd_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1okik3clcoee_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl2f9qqcjkh29p_s[] = {NULL};
const gm_spec *const gm_tpl37tn8qet01om_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl3gep2a57gf23_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl3jlrgt0cfgj3_s[] = {NULL};
const gm_spec *const gm_tpl4ivrecg9ncdu_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4o9g8c43tino_s[] = {NULL, &(gm_spec){32, 0, 0, 0, 0, 0, 0u, 1}, NULL, NULL};
const gm_spec *const gm_tpl4sdckuvlf4dl_s[] = {NULL};
const gm_spec *const gm_tpl59s4m8f706c9_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5bktimg3r1ni_s[] = {NULL};
const gm_spec *const gm_tpl5jb9rn2u95g6_s[] = {NULL, NULL};
const gm_spec *const gm_tpl69qlgb4nvkqp_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6d7dqphpmhs7_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl6e64glr8mpiv_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl6m8ee83kb2vt_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}, NULL};
const gm_spec *const gm_tpl6qn0lh1bihvs_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl6skdtj6qlkmd_s[] = {NULL};
const gm_spec *const gm_tpl78lk9ugsmc0b_s[] = {NULL};
const gm_spec *const gm_tpl7bbfeces83t7_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7kdhh1egc9gc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl81nunf5qvo6u_s[] = {NULL};
const gm_spec *const gm_tpl8c0nr5c8mas7_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl8eifhruu514e_s[] = {NULL};
const gm_spec *const gm_tpl8eucsm7tjmm0_s[] = {NULL};
const gm_spec *const gm_tpl9ag92r71r0vm_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9q5j6bisf2fa_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9rp34se77v4o_s[] = {NULL};
const gm_spec *const gm_tplb043ibme104j_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplb2ihdc8dbskd_s[] = {NULL, NULL};
const gm_spec *const gm_tplb2s3lfi50rhi_s[] = {NULL, NULL};
const gm_spec *const gm_tplb86aokjj8d2b_s[] = {NULL};
const gm_spec *const gm_tplb9surs05k5po_s[] = {NULL, NULL};
const gm_spec *const gm_tplbaqni0b3abqt_s[] = {NULL, NULL};
const gm_spec *const gm_tplbeuo81m3df3c_s[] = {NULL};
const gm_spec *const gm_tplbnt4jnaihcvu_s[] = {NULL};
const gm_spec *const gm_tplc2ir650ohv3d_s[] = {NULL};
const gm_spec *const gm_tplcaav01djo2md_s[] = {NULL};
const gm_spec *const gm_tplctjp7jb08m5t_s[] = {NULL};
const gm_spec *const gm_tpld9ts015fint3_s[] = {NULL};
const gm_spec *const gm_tpldtaonf5laaam_s[] = {NULL};
const gm_spec *const gm_tpldti7tgsj3l9q_s[] = {NULL, NULL};
const gm_spec *const gm_tple34dj6br49e3_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tple6e96jcr39fk_s[] = {NULL, NULL};
const gm_spec *const gm_tple7i0r0sg6sjs_s[] = {NULL};
const gm_spec *const gm_tple7qj0fr2tlub_s[] = {NULL};
const gm_spec *const gm_tple83f280583pu_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplec2d6tt24j0q_s[] = {&(gm_spec){32, 0, 0, 0, 1, 3, 3u, -1}};
const gm_spec *const gm_tpleiompgmn2730_s[] = {NULL};
const gm_spec *const gm_tplenatqap1hjoj_s[] = {NULL};
const gm_spec *const gm_tplenn999tbc1l8_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpleok4l3joh2vo_s[] = {NULL, NULL};
const gm_spec *const gm_tplf1f7h0f1fo1f_s[] = {NULL};
const gm_spec *const gm_tplf2ivserdf4ic_s[] = {NULL, NULL};
const gm_spec *const gm_tplf96v1giopohr_s[] = {NULL};
const gm_spec *const gm_tplfbtlvu2isf2h_s[] = {NULL, NULL};
const gm_spec *const gm_tplfdsuiujvavc8_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplfjobpnodgc6e_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplful0p0r5pifs_s[] = {NULL, NULL};
const gm_spec *const gm_tplg21rd4as3ph6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplg3ifbt1a32e1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplg45jfs21ci2c_s[] = {NULL};
const gm_spec *const gm_tplgemvjdfjljaa_s[] = {NULL, NULL};
const gm_spec *const gm_tplggnuionimjk9_s[] = {NULL, NULL};
const gm_spec *const gm_tplghi16hba81gr_s[] = {NULL};
const gm_spec *const gm_tplgldsm5csp2ge_s[] = {NULL};
const gm_spec *const gm_tplgqlsibt5mhvh_s[] = {NULL, NULL};
const gm_spec *const gm_tplh1ftcjvggl75_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplh5ff53j0j0d2_s[] = {NULL};
const gm_spec *const gm_tplh6c513o0038j_s[] = {NULL};
const gm_spec *const gm_tplhlt4sff0mrem_s[] = {NULL, NULL};
const gm_spec *const gm_tplhphg08jcb4qr_s[] = {&(gm_spec){32, 0, 0, 0, 1, 2, 4u, -1}};
const gm_spec *const gm_tplhpkbpbdl6lee_s[] = {NULL};
const gm_spec *const gm_tplhrko1gs9n6tk_s[] = {NULL};
const gm_spec *const gm_tplht122d0ji4km_s[] = {NULL, NULL};
const gm_spec *const gm_tpli8i2223b0cge_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpli9mr2dqh2vqo_s[] = {NULL, NULL};
const gm_spec *const gm_tplibsdn3f4sfh0_s[] = {NULL};
const gm_spec *const gm_tplicg84n3os024_s[] = {NULL, NULL};
const gm_spec *const gm_tplikisll89mgrm_s[] = {NULL};
const gm_spec *const gm_tplit8jkrg5bt3p_s[] = {NULL};
const gm_spec *const gm_tplj0kco52pjdd3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplj0t0s73b2v4j_s[] = {NULL};
const gm_spec *const gm_tplj5oj2b2mgc1e_s[] = {NULL};
const gm_spec *const gm_tplj6m5ttjte39q_s[] = {NULL, NULL};
const gm_spec *const gm_tpljepepmhj12uk_s[] = {NULL};
const gm_spec *const gm_tpljtd2ora02kne_s[] = {NULL, NULL};
const gm_spec *const gm_tplk2nk1v0q7fq6_s[] = {NULL};
const gm_spec *const gm_tplk4i636uhvi9m_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplk66j4h09rih6_s[] = {NULL};
const gm_spec *const gm_tplk83cf3bpuiqb_s[] = {NULL};
const gm_spec *const gm_tpll66vdkdoc48m_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplld9ec28u7qtd_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpllij295ucsdin_s[] = {NULL, NULL};
const gm_spec *const gm_tplmebto0o1gmln_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplmg7sb8gq6o3a_s[] = {NULL};
const gm_spec *const gm_tplmsb1klg4n6ap_s[] = {NULL};
const gm_spec *const gm_tpln6vfieiab6l5_s[] = {NULL};
const gm_spec *const gm_tpln7alt1hrab2m_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplnf26gla7mdtp_s[] = {NULL};
const gm_spec *const gm_tplni8hldscvkpt_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplnjctn3dh4uh8_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplnm352386bmep_s[] = {NULL, NULL};
const gm_spec *const gm_tplnnlu3i25296k_s[] = {NULL};
const gm_spec *const gm_tplnv17naljkeai_s[] = {NULL, NULL};
const gm_spec *const gm_tplo481o6n7og1g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplob6co4svk3k5_s[] = {NULL, NULL};
const gm_spec *const gm_tplok9pv33vcsg0_s[] = {NULL};
const gm_spec *const gm_tplp0abp7005sqm_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplp3ak0q2gramc_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplph8v0nbmofpg_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplpilpt4lu4sgv_s[] = {NULL, NULL};
const gm_spec *const gm_tplpjsmktfrt57b_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplq5m29vuvogu6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplqbglsd979t5c_s[] = {NULL, NULL};
const gm_spec *const gm_tplqd1jqet3gtu1_s[] = {NULL, NULL};
const gm_spec *const gm_tplqhu7t9iljb1t_s[] = {NULL, NULL};
const gm_spec *const gm_tplqstpsk3jkk1c_s[] = {NULL};
const gm_spec *const gm_tplr56tn8lpufgs_s[] = {NULL, NULL};
const gm_spec *const gm_tplr5guiqmg1mn9_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplr6gpvg4qprtn_s[] = {NULL};
const gm_spec *const gm_tpls77qni9k09vc_s[] = {NULL};
const gm_spec *const gm_tpls85ptecv5rkj_s[] = {NULL};
const gm_spec *const gm_tplseoa473k1gbu_s[] = {NULL};
const gm_spec *const gm_tplsh3mbm625h0g_s[] = {NULL, NULL};
const gm_spec *const gm_tplshqe0v39oc52_s[] = {NULL};
const gm_spec *const gm_tplsjtf9pg2ergu_s[] = {NULL};
const gm_spec *const gm_tplsnrba0kus10a_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplt1555ki49he5_s[] = {NULL};
const gm_spec *const gm_tpltf48r6d8b3mv_s[] = {NULL};
const gm_spec *const gm_tpltgqv8dvi81j3_s[] = {NULL, NULL};
const gm_spec *const gm_tpltnai7di796d8_s[] = {NULL, NULL};
const gm_spec *const gm_tpltnckk4rc73ud_s[] = {NULL};
const gm_spec *const gm_tpltue438lnncbq_s[] = {NULL};
const gm_spec *const gm_tplu1iq79c95f9r_s[] = {NULL};
const gm_spec *const gm_tplu2g08gg1kb39_s[] = {NULL};
const gm_spec *const gm_tplugrpoiqe5r59_s[] = {NULL};
const gm_spec *const gm_tplv1cj36rb6m0h_s[] = {NULL};
const gm_spec *const gm_tplv1shkj7l87mc_s[] = {NULL};
const gm_spec *const gm_tplv8tsq846c0lj_s[] = {NULL, NULL};
const gm_spec *const gm_tplvl1jqbb33ag2_s[] = {NULL};
const gm_spec *const gm_tplvn75kjrvm9sc_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplvuahs93lrft8_s[] = {NULL, NULL};
const gm_tmpl gm_tpl01fkj9ukhaa3 = {1u, gm_tpl01fkj9ukhaa3_p, gm_tpl01fkj9ukhaa3_i, gm_tpl01fkj9ukhaa3_s};
const gm_tmpl gm_tpl04hr2npsr626 = {1u, gm_tpl04hr2npsr626_p, gm_tpl04hr2npsr626_i, gm_tpl04hr2npsr626_s};
const gm_tmpl gm_tpl09kglfpefe8i = {1u, gm_tpl09kglfpefe8i_p, gm_tpl09kglfpefe8i_i, gm_tpl09kglfpefe8i_s};
const gm_tmpl gm_tpl0sb47rg6hcij = {5u, gm_tpl0sb47rg6hcij_p, gm_tpl0sb47rg6hcij_i, gm_tpl0sb47rg6hcij_s};
const gm_tmpl gm_tpl14n6ndgi62j1 = {2u, gm_tpl14n6ndgi62j1_p, gm_tpl14n6ndgi62j1_i, gm_tpl14n6ndgi62j1_s};
const gm_tmpl gm_tpl1g7tc1f10noh = {1u, gm_tpl1g7tc1f10noh_p, gm_tpl1g7tc1f10noh_i, gm_tpl1g7tc1f10noh_s};
const gm_tmpl gm_tpl1jdo63itgjkn = {1u, gm_tpl1jdo63itgjkn_p, gm_tpl1jdo63itgjkn_i, gm_tpl1jdo63itgjkn_s};
const gm_tmpl gm_tpl1u8koiam5nmo = {1u, gm_tpl1u8koiam5nmo_p, gm_tpl1u8koiam5nmo_i, gm_tpl1u8koiam5nmo_s};
const gm_tmpl gm_tpl1vbgcviqausd = {2u, gm_tpl1vbgcviqausd_p, gm_tpl1vbgcviqausd_i, gm_tpl1vbgcviqausd_s};
const gm_tmpl gm_tpl24akea6083ka = {1u, gm_tpl24akea6083ka_p, gm_tpl24akea6083ka_i, gm_tpl24akea6083ka_s};
const gm_tmpl gm_tpl2a8tmpvk11vt = {2u, gm_tpl2a8tmpvk11vt_p, gm_tpl2a8tmpvk11vt_i, gm_tpl2a8tmpvk11vt_s};
const gm_tmpl gm_tpl2dnrl9bvc2hf = {1u, gm_tpl2dnrl9bvc2hf_p, gm_tpl2dnrl9bvc2hf_i, gm_tpl2dnrl9bvc2hf_s};
const gm_tmpl gm_tpl2f9qqcjkh29p = {1u, gm_tpl2f9qqcjkh29p_p, gm_tpl2f9qqcjkh29p_i, gm_tpl2f9qqcjkh29p_s};
const gm_tmpl gm_tpl36bd3ievounm = {1u, gm_tpl36bd3ievounm_p, gm_tpl36bd3ievounm_i, gm_tpl36bd3ievounm_s};
const gm_tmpl gm_tpl3gep2a57gf23 = {6u, gm_tpl3gep2a57gf23_p, gm_tpl3gep2a57gf23_i, gm_tpl3gep2a57gf23_s};
const gm_tmpl gm_tpl3lpe5kp3g9ir = {1u, gm_tpl3lpe5kp3g9ir_p, gm_tpl3lpe5kp3g9ir_i, gm_tpl3lpe5kp3g9ir_s};
const gm_tmpl gm_tpl3vthgbavjas4 = {3u, gm_tpl3vthgbavjas4_p, gm_tpl3vthgbavjas4_i, gm_tpl3vthgbavjas4_s};
const gm_tmpl gm_tpl4561ar79q0c0 = {2u, gm_tpl4561ar79q0c0_p, gm_tpl4561ar79q0c0_i, gm_tpl4561ar79q0c0_s};
const gm_tmpl gm_tpl461nvut9qmgp = {1u, gm_tpl461nvut9qmgp_p, gm_tpl461nvut9qmgp_i, gm_tpl461nvut9qmgp_s};
const gm_tmpl gm_tpl46q9qc00shi4 = {1u, gm_tpl46q9qc00shi4_p, gm_tpl46q9qc00shi4_i, gm_tpl46q9qc00shi4_s};
const gm_tmpl gm_tpl499l2fj2qs8e = {1u, gm_tpl499l2fj2qs8e_p, gm_tpl499l2fj2qs8e_i, gm_tpl499l2fj2qs8e_s};
const gm_tmpl gm_tpl4agmckd5aebn = {4u, gm_tpl4agmckd5aebn_p, gm_tpl4agmckd5aebn_i, gm_tpl4agmckd5aebn_s};
const gm_tmpl gm_tpl4s6jv60d1ova = {3u, gm_tpl4s6jv60d1ova_p, gm_tpl4s6jv60d1ova_i, gm_tpl4s6jv60d1ova_s};
const gm_tmpl gm_tpl500h9j75csqa = {1u, gm_tpl500h9j75csqa_p, gm_tpl500h9j75csqa_i, gm_tpl500h9j75csqa_s};
const gm_tmpl gm_tpl52qe1v3f7tr8 = {2u, gm_tpl52qe1v3f7tr8_p, gm_tpl52qe1v3f7tr8_i, gm_tpl52qe1v3f7tr8_s};
const gm_tmpl gm_tpl56vg2jjplgvg = {1u, gm_tpl56vg2jjplgvg_p, gm_tpl56vg2jjplgvg_i, gm_tpl56vg2jjplgvg_s};
const gm_tmpl gm_tpl59r7h6035548 = {2u, gm_tpl59r7h6035548_p, gm_tpl59r7h6035548_i, gm_tpl59r7h6035548_s};
const gm_tmpl gm_tpl5a7qf3e2brk4 = {3u, gm_tpl5a7qf3e2brk4_p, gm_tpl5a7qf3e2brk4_i, gm_tpl5a7qf3e2brk4_s};
const gm_tmpl gm_tpl5bktimg3r1ni = {1u, gm_tpl5bktimg3r1ni_p, gm_tpl5bktimg3r1ni_i, gm_tpl5bktimg3r1ni_s};
const gm_tmpl gm_tpl5fhcgp5i42cd = {1u, gm_tpl5fhcgp5i42cd_p, gm_tpl5fhcgp5i42cd_i, gm_tpl5fhcgp5i42cd_s};
const gm_tmpl gm_tpl5hoqa36vdivk = {0u, gm_tpl5hoqa36vdivk_p, NULL, NULL};
const gm_tmpl gm_tpl5idbni8n88m7 = {2u, gm_tpl5idbni8n88m7_p, gm_tpl5idbni8n88m7_i, gm_tpl5idbni8n88m7_s};
const gm_tmpl gm_tpl5jffirbo3a3v = {1u, gm_tpl5jffirbo3a3v_p, gm_tpl5jffirbo3a3v_i, gm_tpl5jffirbo3a3v_s};
const gm_tmpl gm_tpl6186pbdul6ge = {2u, gm_tpl6186pbdul6ge_p, gm_tpl6186pbdul6ge_i, gm_tpl6186pbdul6ge_s};
const gm_tmpl gm_tpl6nq0lpkkblpc = {1u, gm_tpl6nq0lpkkblpc_p, gm_tpl6nq0lpkkblpc_i, gm_tpl6nq0lpkkblpc_s};
const gm_tmpl gm_tpl6o3cbplf6tkv = {2u, gm_tpl6o3cbplf6tkv_p, gm_tpl6o3cbplf6tkv_i, gm_tpl6o3cbplf6tkv_s};
const gm_tmpl gm_tpl6ou7bec1fkae = {2u, gm_tpl6ou7bec1fkae_p, gm_tpl6ou7bec1fkae_i, gm_tpl6ou7bec1fkae_s};
const gm_tmpl gm_tpl6rgl0akrj87c = {1u, gm_tpl6rgl0akrj87c_p, gm_tpl6rgl0akrj87c_i, gm_tpl6rgl0akrj87c_s};
const gm_tmpl gm_tpl6u21hsinpli4 = {1u, gm_tpl6u21hsinpli4_p, gm_tpl6u21hsinpli4_i, gm_tpl6u21hsinpli4_s};
const gm_tmpl gm_tpl6vbod7vja73l = {3u, gm_tpl6vbod7vja73l_p, gm_tpl6vbod7vja73l_i, gm_tpl6vbod7vja73l_s};
const gm_tmpl gm_tpl72mtfkpkabvi = {3u, gm_tpl72mtfkpkabvi_p, gm_tpl72mtfkpkabvi_i, gm_tpl72mtfkpkabvi_s};
const gm_tmpl gm_tpl7cjap0b34jjm = {1u, gm_tpl7cjap0b34jjm_p, gm_tpl7cjap0b34jjm_i, gm_tpl7cjap0b34jjm_s};
const gm_tmpl gm_tpl7kgo5i3aumd2 = {2u, gm_tpl7kgo5i3aumd2_p, gm_tpl7kgo5i3aumd2_i, gm_tpl7kgo5i3aumd2_s};
const gm_tmpl gm_tpl83cs07slead4 = {3u, gm_tpl83cs07slead4_p, gm_tpl83cs07slead4_i, gm_tpl83cs07slead4_s};
const gm_tmpl gm_tpl83rrg6kuoi28 = {4u, gm_tpl83rrg6kuoi28_p, gm_tpl83rrg6kuoi28_i, gm_tpl83rrg6kuoi28_s};
const gm_tmpl gm_tpl84s3o9ou695u = {1u, gm_tpl84s3o9ou695u_p, gm_tpl84s3o9ou695u_i, gm_tpl84s3o9ou695u_s};
const gm_tmpl gm_tpl86k45u9dgetl = {1u, gm_tpl86k45u9dgetl_p, gm_tpl86k45u9dgetl_i, gm_tpl86k45u9dgetl_s};
const gm_tmpl gm_tpl87um69vt0amn = {5u, gm_tpl87um69vt0amn_p, gm_tpl87um69vt0amn_i, gm_tpl87um69vt0amn_s};
const gm_tmpl gm_tpl953juq2iaklp = {2u, gm_tpl953juq2iaklp_p, gm_tpl953juq2iaklp_i, gm_tpl953juq2iaklp_s};
const gm_tmpl gm_tpl9ag92r71r0vm = {2u, gm_tpl9ag92r71r0vm_p, gm_tpl9ag92r71r0vm_i, gm_tpl9ag92r71r0vm_s};
const gm_tmpl gm_tpl9jjhckj7f3cl = {1u, gm_tpl9jjhckj7f3cl_p, gm_tpl9jjhckj7f3cl_i, gm_tpl9jjhckj7f3cl_s};
const gm_tmpl gm_tplb86aokjj8d2b = {1u, gm_tplb86aokjj8d2b_p, gm_tplb86aokjj8d2b_i, gm_tplb86aokjj8d2b_s};
const gm_tmpl gm_tplbaonrrpbr1uh = {1u, gm_tplbaonrrpbr1uh_p, gm_tplbaonrrpbr1uh_i, gm_tplbaonrrpbr1uh_s};
const gm_tmpl gm_tplbckmr0j4aknj = {1u, gm_tplbckmr0j4aknj_p, gm_tplbckmr0j4aknj_i, gm_tplbckmr0j4aknj_s};
const gm_tmpl gm_tplbu8sthucqj1b = {1u, gm_tplbu8sthucqj1b_p, gm_tplbu8sthucqj1b_i, gm_tplbu8sthucqj1b_s};
const gm_tmpl gm_tplbuqsocd18odl = {1u, gm_tplbuqsocd18odl_p, gm_tplbuqsocd18odl_i, gm_tplbuqsocd18odl_s};
const gm_tmpl gm_tplc1tlvqjnir84 = {1u, gm_tplc1tlvqjnir84_p, gm_tplc1tlvqjnir84_i, gm_tplc1tlvqjnir84_s};
const gm_tmpl gm_tplc2ekf83ggtj3 = {3u, gm_tplc2ekf83ggtj3_p, gm_tplc2ekf83ggtj3_i, gm_tplc2ekf83ggtj3_s};
const gm_tmpl gm_tplc70rik6173ge = {3u, gm_tplc70rik6173ge_p, gm_tplc70rik6173ge_i, gm_tplc70rik6173ge_s};
const gm_tmpl gm_tplcktokqd7n6fo = {1u, gm_tplcktokqd7n6fo_p, gm_tplcktokqd7n6fo_i, gm_tplcktokqd7n6fo_s};
const gm_tmpl gm_tplcn6c0fsph4j2 = {1u, gm_tplcn6c0fsph4j2_p, gm_tplcn6c0fsph4j2_i, gm_tplcn6c0fsph4j2_s};
const gm_tmpl gm_tplcte0qqjaa0q0 = {1u, gm_tplcte0qqjaa0q0_p, gm_tplcte0qqjaa0q0_i, gm_tplcte0qqjaa0q0_s};
const gm_tmpl gm_tplcu2s09ea4ipp = {3u, gm_tplcu2s09ea4ipp_p, gm_tplcu2s09ea4ipp_i, gm_tplcu2s09ea4ipp_s};
const gm_tmpl gm_tpld7ebjjnpmsr0 = {1u, gm_tpld7ebjjnpmsr0_p, gm_tpld7ebjjnpmsr0_i, gm_tpld7ebjjnpmsr0_s};
const gm_tmpl gm_tpldf3kp1n96ota = {1u, gm_tpldf3kp1n96ota_p, gm_tpldf3kp1n96ota_i, gm_tpldf3kp1n96ota_s};
const gm_tmpl gm_tpldhmlf1n8qcdi = {3u, gm_tpldhmlf1n8qcdi_p, gm_tpldhmlf1n8qcdi_i, gm_tpldhmlf1n8qcdi_s};
const gm_tmpl gm_tpldj14c3jgvlnb = {4u, gm_tpldj14c3jgvlnb_p, gm_tpldj14c3jgvlnb_i, gm_tpldj14c3jgvlnb_s};
const gm_tmpl gm_tpldtaonf5laaam = {1u, gm_tpldtaonf5laaam_p, gm_tpldtaonf5laaam_i, gm_tpldtaonf5laaam_s};
const gm_tmpl gm_tplduhq10oq213m = {1u, gm_tplduhq10oq213m_p, gm_tplduhq10oq213m_i, gm_tplduhq10oq213m_s};
const gm_tmpl gm_tpldvbj2judb6g5 = {1u, gm_tpldvbj2judb6g5_p, gm_tpldvbj2judb6g5_i, gm_tpldvbj2judb6g5_s};
const gm_tmpl gm_tple7ipevcaonst = {6u, gm_tple7ipevcaonst_p, gm_tple7ipevcaonst_i, gm_tple7ipevcaonst_s};
const gm_tmpl gm_tple9s39ddnk222 = {2u, gm_tple9s39ddnk222_p, gm_tple9s39ddnk222_i, gm_tple9s39ddnk222_s};
const gm_tmpl gm_tplenfl394nrin3 = {2u, gm_tplenfl394nrin3_p, gm_tplenfl394nrin3_i, gm_tplenfl394nrin3_s};
const gm_tmpl gm_tplf6770ieb5fa8 = {1u, gm_tplf6770ieb5fa8_p, gm_tplf6770ieb5fa8_i, gm_tplf6770ieb5fa8_s};
const gm_tmpl gm_tplftg0h8omro11 = {1u, gm_tplftg0h8omro11_p, gm_tplftg0h8omro11_i, gm_tplftg0h8omro11_s};
const gm_tmpl gm_tplg7ta3eq2mntt = {2u, gm_tplg7ta3eq2mntt_p, gm_tplg7ta3eq2mntt_i, gm_tplg7ta3eq2mntt_s};
const gm_tmpl gm_tplggcatbkggmn2 = {1u, gm_tplggcatbkggmn2_p, gm_tplggcatbkggmn2_i, gm_tplggcatbkggmn2_s};
const gm_tmpl gm_tplgism5t1v67p6 = {3u, gm_tplgism5t1v67p6_p, gm_tplgism5t1v67p6_i, gm_tplgism5t1v67p6_s};
const gm_tmpl gm_tplgp3qh1m090bm = {1u, gm_tplgp3qh1m090bm_p, gm_tplgp3qh1m090bm_i, gm_tplgp3qh1m090bm_s};
const gm_tmpl gm_tplgr8ep9alj0ph = {2u, gm_tplgr8ep9alj0ph_p, gm_tplgr8ep9alj0ph_i, gm_tplgr8ep9alj0ph_s};
const gm_tmpl gm_tplhkjcpttbsqt0 = {1u, gm_tplhkjcpttbsqt0_p, gm_tplhkjcpttbsqt0_i, gm_tplhkjcpttbsqt0_s};
const gm_tmpl gm_tpli8blk453jgvg = {1u, gm_tpli8blk453jgvg_p, gm_tpli8blk453jgvg_i, gm_tpli8blk453jgvg_s};
const gm_tmpl gm_tplj0t0s73b2v4j = {1u, gm_tplj0t0s73b2v4j_p, gm_tplj0t0s73b2v4j_i, gm_tplj0t0s73b2v4j_s};
const gm_tmpl gm_tplj972sj9sp61d = {6u, gm_tplj972sj9sp61d_p, gm_tplj972sj9sp61d_i, gm_tplj972sj9sp61d_s};
const gm_tmpl gm_tpljclhasnf2sgk = {8u, gm_tpljclhasnf2sgk_p, gm_tpljclhasnf2sgk_i, gm_tpljclhasnf2sgk_s};
const gm_tmpl gm_tpljkkf2k2jrgrk = {2u, gm_tpljkkf2k2jrgrk_p, gm_tpljkkf2k2jrgrk_i, gm_tpljkkf2k2jrgrk_s};
const gm_tmpl gm_tplk6g6bjh5rkat = {1u, gm_tplk6g6bjh5rkat_p, gm_tplk6g6bjh5rkat_i, gm_tplk6g6bjh5rkat_s};
const gm_tmpl gm_tplkhnuvgfhr9v5 = {2u, gm_tplkhnuvgfhr9v5_p, gm_tplkhnuvgfhr9v5_i, gm_tplkhnuvgfhr9v5_s};
const gm_tmpl gm_tpll6pilv9krmhr = {1u, gm_tpll6pilv9krmhr_p, gm_tpll6pilv9krmhr_i, gm_tpll6pilv9krmhr_s};
const gm_tmpl gm_tpll733hu18149l = {2u, gm_tpll733hu18149l_p, gm_tpll733hu18149l_i, gm_tpll733hu18149l_s};
const gm_tmpl gm_tpllaqikqjbb69k = {1u, gm_tpllaqikqjbb69k_p, gm_tpllaqikqjbb69k_i, gm_tpllaqikqjbb69k_s};
const gm_tmpl gm_tpllg65m2i6jvjk = {2u, gm_tpllg65m2i6jvjk_p, gm_tpllg65m2i6jvjk_i, gm_tpllg65m2i6jvjk_s};
const gm_tmpl gm_tpllhk8pmjfso1j = {3u, gm_tpllhk8pmjfso1j_p, gm_tpllhk8pmjfso1j_i, gm_tpllhk8pmjfso1j_s};
const gm_tmpl gm_tplllolcurrktr6 = {1u, gm_tplllolcurrktr6_p, gm_tplllolcurrktr6_i, gm_tplllolcurrktr6_s};
const gm_tmpl gm_tpllm39516ci1mu = {1u, gm_tpllm39516ci1mu_p, gm_tpllm39516ci1mu_i, gm_tpllm39516ci1mu_s};
const gm_tmpl gm_tpllmseu8g0oa4p = {1u, gm_tpllmseu8g0oa4p_p, gm_tpllmseu8g0oa4p_i, gm_tpllmseu8g0oa4p_s};
const gm_tmpl gm_tplm3r2aiholmt8 = {2u, gm_tplm3r2aiholmt8_p, gm_tplm3r2aiholmt8_i, gm_tplm3r2aiholmt8_s};
const gm_tmpl gm_tplm7tetbq1snr9 = {2u, gm_tplm7tetbq1snr9_p, gm_tplm7tetbq1snr9_i, gm_tplm7tetbq1snr9_s};
const gm_tmpl gm_tplmghq7vvcvnvi = {1u, gm_tplmghq7vvcvnvi_p, gm_tplmghq7vvcvnvi_i, gm_tplmghq7vvcvnvi_s};
const gm_tmpl gm_tplmr0a02ecbaom = {1u, gm_tplmr0a02ecbaom_p, gm_tplmr0a02ecbaom_i, gm_tplmr0a02ecbaom_s};
const gm_tmpl gm_tpln3j86kdpqd7a = {1u, gm_tpln3j86kdpqd7a_p, gm_tpln3j86kdpqd7a_i, gm_tpln3j86kdpqd7a_s};
const gm_tmpl gm_tplna8gfl3ukgs3 = {3u, gm_tplna8gfl3ukgs3_p, gm_tplna8gfl3ukgs3_i, gm_tplna8gfl3ukgs3_s};
const gm_tmpl gm_tplnj652dueebni = {2u, gm_tplnj652dueebni_p, gm_tplnj652dueebni_i, gm_tplnj652dueebni_s};
const gm_tmpl gm_tplnlqa25lecq48 = {2u, gm_tplnlqa25lecq48_p, gm_tplnlqa25lecq48_i, gm_tplnlqa25lecq48_s};
const gm_tmpl gm_tplnutbsbls06ko = {7u, gm_tplnutbsbls06ko_p, gm_tplnutbsbls06ko_i, gm_tplnutbsbls06ko_s};
const gm_tmpl gm_tploj8vgi84m11i = {1u, gm_tploj8vgi84m11i_p, gm_tploj8vgi84m11i_i, gm_tploj8vgi84m11i_s};
const gm_tmpl gm_tplp21batijmilu = {3u, gm_tplp21batijmilu_p, gm_tplp21batijmilu_i, gm_tplp21batijmilu_s};
const gm_tmpl gm_tplpj1vfgivuj13 = {1u, gm_tplpj1vfgivuj13_p, gm_tplpj1vfgivuj13_i, gm_tplpj1vfgivuj13_s};
const gm_tmpl gm_tplpkq4i4j83tmk = {1u, gm_tplpkq4i4j83tmk_p, gm_tplpkq4i4j83tmk_i, gm_tplpkq4i4j83tmk_s};
const gm_tmpl gm_tplpqtqehhhq7oj = {2u, gm_tplpqtqehhhq7oj_p, gm_tplpqtqehhhq7oj_i, gm_tplpqtqehhhq7oj_s};
const gm_tmpl gm_tplq7kai16vns6p = {3u, gm_tplq7kai16vns6p_p, gm_tplq7kai16vns6p_i, gm_tplq7kai16vns6p_s};
const gm_tmpl gm_tplqhu7t9iljb1t = {2u, gm_tplqhu7t9iljb1t_p, gm_tplqhu7t9iljb1t_i, gm_tplqhu7t9iljb1t_s};
const gm_tmpl gm_tplqjfk6t5rn06e = {2u, gm_tplqjfk6t5rn06e_p, gm_tplqjfk6t5rn06e_i, gm_tplqjfk6t5rn06e_s};
const gm_tmpl gm_tplqn6e8rqmlvpo = {2u, gm_tplqn6e8rqmlvpo_p, gm_tplqn6e8rqmlvpo_i, gm_tplqn6e8rqmlvpo_s};
const gm_tmpl gm_tplr9ocl0upgsti = {5u, gm_tplr9ocl0upgsti_p, gm_tplr9ocl0upgsti_i, gm_tplr9ocl0upgsti_s};
const gm_tmpl gm_tplrfgga66o3g9j = {2u, gm_tplrfgga66o3g9j_p, gm_tplrfgga66o3g9j_i, gm_tplrfgga66o3g9j_s};
const gm_tmpl gm_tplrgrenp48d2mr = {1u, gm_tplrgrenp48d2mr_p, gm_tplrgrenp48d2mr_i, gm_tplrgrenp48d2mr_s};
const gm_tmpl gm_tplrtd64pk59l9s = {3u, gm_tplrtd64pk59l9s_p, gm_tplrtd64pk59l9s_i, gm_tplrtd64pk59l9s_s};
const gm_tmpl gm_tplru5t7oahrjah = {1u, gm_tplru5t7oahrjah_p, gm_tplru5t7oahrjah_i, gm_tplru5t7oahrjah_s};
const gm_tmpl gm_tpls3fe84n8lo7i = {2u, gm_tpls3fe84n8lo7i_p, gm_tpls3fe84n8lo7i_i, gm_tpls3fe84n8lo7i_s};
const gm_tmpl gm_tpls7559askt562 = {2u, gm_tpls7559askt562_p, gm_tpls7559askt562_i, gm_tpls7559askt562_s};
const gm_tmpl gm_tpls7s61lfbg9l6 = {1u, gm_tpls7s61lfbg9l6_p, gm_tpls7s61lfbg9l6_i, gm_tpls7s61lfbg9l6_s};
const gm_tmpl gm_tpls8vhh9grl4kc = {2u, gm_tpls8vhh9grl4kc_p, gm_tpls8vhh9grl4kc_i, gm_tpls8vhh9grl4kc_s};
const gm_tmpl gm_tplsfvmvc84j85p = {2u, gm_tplsfvmvc84j85p_p, gm_tplsfvmvc84j85p_i, gm_tplsfvmvc84j85p_s};
const gm_tmpl gm_tplsrr43aau9tgs = {1u, gm_tplsrr43aau9tgs_p, gm_tplsrr43aau9tgs_i, gm_tplsrr43aau9tgs_s};
const gm_tmpl gm_tplt1lu36t604pk = {1u, gm_tplt1lu36t604pk_p, gm_tplt1lu36t604pk_i, gm_tplt1lu36t604pk_s};
const gm_tmpl gm_tplt5jbb3iqgb9i = {2u, gm_tplt5jbb3iqgb9i_p, gm_tplt5jbb3iqgb9i_i, gm_tplt5jbb3iqgb9i_s};
const gm_tmpl gm_tplt7tm5142l0mh = {2u, gm_tplt7tm5142l0mh_p, gm_tplt7tm5142l0mh_i, gm_tplt7tm5142l0mh_s};
const gm_tmpl gm_tplt9d80smn1kum = {1u, gm_tplt9d80smn1kum_p, gm_tplt9d80smn1kum_i, gm_tplt9d80smn1kum_s};
const gm_tmpl gm_tpltag76st48j6c = {2u, gm_tpltag76st48j6c_p, gm_tpltag76st48j6c_i, gm_tpltag76st48j6c_s};
const gm_tmpl gm_tpltnckk4rc73ud = {1u, gm_tpltnckk4rc73ud_p, gm_tpltnckk4rc73ud_i, gm_tpltnckk4rc73ud_s};
const gm_tmpl gm_tpltur94fmrrcmk = {2u, gm_tpltur94fmrrcmk_p, gm_tpltur94fmrrcmk_i, gm_tpltur94fmrrcmk_s};
const gm_tmpl gm_tplud75n1k6o39i = {1u, gm_tplud75n1k6o39i_p, gm_tplud75n1k6o39i_i, gm_tplud75n1k6o39i_s};
const gm_tmpl gm_tplufdr5r98ll05 = {2u, gm_tplufdr5r98ll05_p, gm_tplufdr5r98ll05_i, gm_tplufdr5r98ll05_s};
const gm_tmpl gm_tpluuj281d42vhc = {1u, gm_tpluuj281d42vhc_p, gm_tpluuj281d42vhc_i, gm_tpluuj281d42vhc_s};
const gm_tmpl gm_tplvcccam8nulr1 = {2u, gm_tplvcccam8nulr1_p, gm_tplvcccam8nulr1_i, gm_tplvcccam8nulr1_s};
const gm_tmpl gm_tplvdkp4jmav7jr = {2u, gm_tplvdkp4jmav7jr_p, gm_tplvdkp4jmav7jr_i, gm_tplvdkp4jmav7jr_s};
const gm_tmpl gm_tplvj9n0kinsqlj = {1u, gm_tplvj9n0kinsqlj_p, gm_tplvj9n0kinsqlj_i, gm_tplvj9n0kinsqlj_s};
const gm_tmpl gm_tplvl934cbimi46 = {2u, gm_tplvl934cbimi46_p, gm_tplvl934cbimi46_i, gm_tplvl934cbimi46_s};
const gm_tmpl gm_tplvtbp1lqj0h61 = {1u, gm_tplvtbp1lqj0h61_p, gm_tplvtbp1lqj0h61_i, gm_tplvtbp1lqj0h61_s};
const gm_tmpl gm_tplvttcl46jpcs3 = {4u, gm_tplvttcl46jpcs3_p, gm_tplvttcl46jpcs3_i, gm_tplvttcl46jpcs3_s};
const gm_tmpl_piece gm_tpl0eln6evo1vf9_p[] = {{gm_sg6b42o7q3v50, 63}, {gm_s226st57gplo6, 6}};
const gm_tmpl_piece gm_tpl0hj8n522c0jr_p[] = {{gm_s9ghiqsbifs82, 48}, {gm_sqp19rc6ncseh, 59}};
const gm_tmpl_piece gm_tpl0i3m534oiqrt_p[] = {{gm_s7fpdr39r789h, 14}, {gm_s9pljh6s0n7in, 16}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tpl0oli8trq10sp_p[] = {{gm_s4oil3epcv041, 2}, {gm_sjnv3p8t49clu, 8}, {gm_siipob9mkm9hq, 23}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl0p9msdiklpek_p[] = {{gm_sqf8p2ta2rpeb, 12}, {gm_s8vc2vnteckpm, 20}, {gm_s0b795193rvs2, 6}, {gm_st5l3qgm06gag, 17}};
const gm_tmpl_piece gm_tpl17t0pmu1kh1u_p[] = {{gm_sm55k23067j17, 15}, {gm_s24s9g8r9gc0v, 6}, {gm_s23t712hkqlmp, 4}, {gm_sruees1a7v0hs, 46}};
const gm_tmpl_piece gm_tpl1nqa0en23gvp_p[] = {{gm_sig2adm7e9t55, 78}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl1o8uodh0pvjc_p[] = {{gm_s2jlhlq33qoal, 11}, {gm_smooaouqmm8dj, 1}, {gm_suv79odpsscph, 7}};
const gm_tmpl_piece gm_tpl1oodsdaf08oj_p[] = {{gm_s5vogfeoqmvr7, 3}, {gm_sc8o4oaph9gbr, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl20a4acojo21c_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s1crsce68cmnd, 19}, {gm_s50fbjkgs3ote, 10}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl2d8hdhnr24pd_p[] = {{gm_sak3h3rlsvn4o, 9}, {gm_s6srmcrvka8iq, 31}, {gm_sg5gdnrith2i6, 2}, {gm_sltejl1fekbag, 5}, {gm_svq539fg740gg, 6}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl2elhnsa5eket_p[] = {{gm_sq3gttsb9r06s, 10}, {gm_s4s2jmdaisbov, 6}};
const gm_tmpl_piece gm_tpl2fcbm03ka11j_p[] = {{gm_sjiao13m1cclm, 23}, {gm_s3tgka429lf13, 59}, {gm_s020nnomb61pi, 10}};
const gm_tmpl_piece gm_tpl2fh423sp4pd0_p[] = {{gm_s7o8vapurd6a7, 11}, {gm_sgq8hfs47hogb, 8}};
const gm_tmpl_piece gm_tpl2lqr5lnbpsvm_p[] = {{gm_snqmbfl2fr85m, 16}, {gm_s24s9g8r9gc0v, 6}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2s7fpgand9gc_p[] = {{gm_sgh0dvu15b9ta, 9}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl2utldc2k4g4b_p[] = {{gm_sk5vbnunk2sec, 15}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl344kemfor61g_p[] = {{gm_sa831sfid0hf3, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3g6m615e5f14_p[] = {{gm_sqme2g4a016kr, 85}, {gm_siqsbrpca71dl, 18}, {gm_sptdha4k0lqe6, 54}};
const gm_tmpl_piece gm_tpl3mo5h6o03fol_p[] = {{gm_sgjp5nurn7jdm, 7}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl56mvlv70ecs8_p[] = {{gm_s9grefqkso86a, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl56vg2jjplgvg_p[] = {{gm_sj2if4k4r1jer, 7}, {gm_ssjhh9bdn23jf, 16}};
const gm_tmpl_piece gm_tpl57akedje4fqc_p[] = {{gm_sq3gttsb9r06s, 10}, {gm_sb8u3354v0hgd, 6}, {gm_safo5sbr95vnt, 6}};
const gm_tmpl_piece gm_tpl5d3ksa1ntdkn_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s39mljh669qgl, 1}, {gm_sl4p6vo2bm2sl, 14}, {gm_s92nfbpklold8, 40}};
const gm_tmpl_piece gm_tpl5fhcgp5i42cd_p[] = {{gm_sulgkejn2inql, 6}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5gt902348obb_p[] = {{gm_s3v312rvfthpf, 42}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5n5ddjmjlhjb_p[] = {{gm_snvldulppvqal, 22}, {gm_s52fbscfsv3pa, 5}, {gm_ss8lvrvkhracl, 20}, {gm_sjbjq95a18dio, 43}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl5pglutm4vnbh_p[] = {{gm_sv37f1q5tdoos, 18}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl61n2hscg0et2_p[] = {{gm_sa68th8jv179j, 8}, {gm_s1b5tn3crejqs, 10}, {gm_svth7kg659g2i, 12}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl63q0okjspir3_p[] = {{gm_sj7ekh5fmerq5, 10}, {gm_sao4mumvadoct, 3}, {gm_sdqepod4pd896, 14}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl6aun18n95934_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3e9133b3pasn, 2}, {gm_stf78sip9123r, 57}, {gm_s3kl1k5emjcbr, 10}};
const gm_tmpl_piece gm_tpl6o3cbplf6tkv_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_smb26scn4pkm1, 48}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl6pohii1e8pbg_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_sc559v8etqgda, 18}, {gm_sdrhpr2s6028d, 5}};
const gm_tmpl_piece gm_tpl6s7ufou2uts6_p[] = {{gm_sg93rj30beob9, 28}, {gm_sjk9nricijji8, 44}};
const gm_tmpl_piece gm_tpl76mlv2nmth18_p[] = {{gm_sjl6g0cioc503, 8}, {gm_s95mebpka6h6s, 30}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl7medmjmlvos1_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_seqrg7cf0sejb, 32}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_skjfb4faajq73, 12}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl7oj2vfshts60_p[] = {{gm_stgra1esdnhlk, 11}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl85p2q6ermgga_p[] = {{gm_spv9savsu9h0b, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl86k45u9dgetl_p[] = {{gm_sl1vmn7v60mdn, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl8eucsm7tjmm0_p[] = {{gm_s1g69u68g0ra5, 2}, {gm_sk6889kd59up6, 59}};
const gm_tmpl_piece gm_tpl8gtkip9ins8o_p[] = {{gm_sm55k23067j17, 15}, {gm_soqr0md31pcm7, 37}};
const gm_tmpl_piece gm_tpl8iuhrj726dhf_p[] = {{gm_sapc82vncjfoa, 28}, {gm_spbhhmdbp335u, 3}};
const gm_tmpl_piece gm_tpl9sh9d989om94_p[] = {{gm_seqap6hh2h8p5, 4}, {gm_s8d8bnm2cl1li, 6}};
const gm_tmpl_piece gm_tpla1i8rr6vfju7_p[] = {{gm_svlu840bnmh08, 9}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpla2agpt5tr41d_p[] = {{gm_smooaouqmm8dj, 1}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_smooaouqmm8dj, 1}, {gm_si4l87dl4tpkq, 7}, {gm_ssk4a01soguqj, 6}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpla4cngvjmhtfi_p[] = {{gm_ss8em0v7lfkr2, 42}, {gm_sc1kj351fhr7a, 27}};
const gm_tmpl_piece gm_tpla4jdv6pnguh4_p[] = {{gm_s1i6nhfib8r9u, 10}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplap4dl087fd4l_p[] = {{gm_s2s2hv5oav6fb, 28}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplb043ibme104j_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sgfqei77bsia8, 3}, {gm_scs1evojsik8q, 3}, {gm_sdugj3qbhl84q, 4}, {gm_s66b184memqnd, 3}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplbckos3fl05qe_p[] = {{gm_smf5jnr5ps1bl, 4}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplblsk2k5t46dn_p[] = {{gm_s8o1jnchmsg7i, 6}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tplbo073da84pkc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_southrlg4k72m, 5}, {gm_sv88crr1q89vj, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplc5prn5jeukj6_p[] = {{gm_spg4d1df6jnji, 6}, {gm_s0ajhhgcemkg1, 17}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplc65rc46hqohp_p[] = {{gm_s4d81vdcmt94n, 13}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpld7d7u7to2a7u_p[] = {{gm_sh9oa60h76k1u, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldf3kp1n96ota_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srs1vrn2uaams, 1}};
const gm_tmpl_piece gm_tpldhof7u5v5b2c_p[] = {{gm_s1aecjev6ahg8, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpldpi521pvp06p_p[] = {{gm_s84bfepk867cd, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple4r0jrrru5m7_p[] = {{gm_sic6g350stk7h, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple9s39ddnk222_p[] = {{gm_sitlbs33jqqal, 1}, {gm_snkldl7hr4htt, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplei8v65ors6jc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplemu1bmibr9ve_p[] = {{gm_s4oil3epcv041, 2}, {gm_ske6qr3raj7r9, 23}};
const gm_tmpl_piece gm_tplenn999tbc1l8_p[] = {{gm_so31suo0f62pk, 12}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_suidg89j7tg2d, 4}};
const gm_tmpl_piece gm_tpleo7934k1qvrc_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_shj1t0cb4970k, 26}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplesgpqhoblugj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s6lod8rc3jv99, 45}, {gm_sg327tjijokbm, 66}};
const gm_tmpl_piece gm_tplfe6giveqr9e1_p[] = {{gm_s2ttad1cg71bm, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplffkq5ue6h7rm_p[] = {{gm_s83uh7m5068c7, 13}, {gm_sqjl5ctt5ah23, 7}, {gm_sgfqei77bsia8, 3}, {gm_smviu3logd6du, 3}, {gm_s9nuud03bu2mh, 10}, {gm_sosa5l0k6d34c, 14}, {gm_sjt80svms9hb2, 4}, {gm_snkldl7hr4htt, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplg575kk57c4i8_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s7d1d0uk71q3u, 18}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplgemvjdfjljaa_p[] = {{gm_scldd26k6fur2, 37}, {gm_srok3f5iht8q8, 22}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplgi2upbkvrmlf_p[] = {{gm_sk7ci1bi2fpqu, 12}, {gm_s098k4lu72kkr, 5}, {gm_scu5rtlf6n3dd, 5}, {gm_sgemo27djo4kp, 14}, {gm_sg5gdnrith2i6, 2}, {gm_s9j4lrshrk22e, 14}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplgv9va17kt7ll_p[] = {{gm_s30jlcv6uaqf6, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplh0kdp5708tgq_p[] = {{gm_s7o8vapurd6a7, 11}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplhfdokrq767sh_p[] = {{gm_so81pe3qfh0hc, 14}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplho1kg74nlm64_p[] = {{gm_sj9krj49k3580, 9}, {gm_s4gc37vr9terk, 57}};
const gm_tmpl_piece gm_tpli0v9k7mac3tj_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_sdo9t6m49dsco, 4}, {gm_s9a0n41a8i82u, 3}};
const gm_tmpl_piece gm_tpligbj3kvvunpr_p[] = {{gm_srs1vrn2uaams, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpligtpf80arr7h_p[] = {{gm_sr64vq6s9ci7q, 34}, {gm_snuadcbi5e786, 14}, {gm_sidiiakhbvqqi, 8}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpliqop9b6n8puu_p[] = {{gm_s6cqm29rvps01, 93}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplivip1s1762gt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sftp5tlacbd12, 7}};
const gm_tmpl_piece gm_tplj2fkvs2pglcq_p[] = {{gm_s2m4r2316r14d, 10}, {gm_s9mmepka9n2j2, 9}, {gm_srrkjtivok8h4, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplj7j0vuugbh2u_p[] = {{gm_s92f6uihka8a6, 15}, {gm_sgc7crh43q9tj, 5}, {gm_srrkjtivok8h4, 8}};
const gm_tmpl_piece gm_tplk3nkr2eh6don_p[] = {{gm_svr1kffiohqd7, 10}, {gm_s98se7jporda2, 71}};
const gm_tmpl_piece gm_tplkhnuvgfhr9v5_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkj8cf8psv8p6_p[] = {{gm_s3plkb3in5251, 8}, {gm_s45fljr5t8358, 3}, {gm_sbtq9nj91tefv, 9}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplkjc1g73er3ub_p[] = {{gm_sahhdqu3892em, 16}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkokmqjs81d4g_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sc61gdfjf1pvd, 37}, {gm_stobu0djed6ck, 9}};
const gm_tmpl_piece gm_tplkpqhnfan9vel_p[] = {{gm_sf5n57voafb5e, 12}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplkv0rjh54m5gn_p[] = {{gm_suaek0bfou9a6, 13}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpll487d6t52m4g_p[] = {{gm_sksh6i7obnq40, 7}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpll66vdkdoc48m_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svhavo13qha5k, 3}, {gm_sld5pmb7t0r25, 8}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpll733hu18149l_p[] = {{gm_s5lqhiu2bn6of, 7}, {gm_smbjf525bk9a0, 19}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllc6r78fq9cl8_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_s92n4v7htp6pi, 10}, {gm_se2e37nl2hi6g, 3}, {gm_sr4qbrk6tlgaa, 0}, {gm_srp6tpaiaeunu, 7}, {gm_sk9jo4s16ifdk, 8}, {gm_sr4qbrk6tlgaa, 0}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpllcp48j1qim70_p[] = {{gm_sd1uj6gf5v8qh, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllf7nufk7lvkm_p[] = {{gm_spmv5l6cklh5d, 17}, {gm_sc9huk8sdsgbe, 9}, {gm_s6b88abo6eubp, 42}};
const gm_tmpl_piece gm_tpllm39516ci1mu_p[] = {{gm_ssql9980vrfs8, 20}, {gm_s8km061fqa0rq, 62}};
const gm_tmpl_piece gm_tplmdrqv39apuot_p[] = {{gm_sgd12614fmk3j, 33}, {gm_sgmhjobbma3ob, 42}};
const gm_tmpl_piece gm_tpln7ptjfs3pum5_p[] = {{gm_s7fto4aj9q7su, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpln8gtl1e9t7j8_p[] = {{gm_s4vgbnvmvj0st, 33}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplnd5opdv87prb_p[] = {{gm_s59st1i1tm2m1, 8}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tploa81ch7hbsd0_p[] = {{gm_s7hndfpk1u0p0, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplok9pv33vcsg0_p[] = {{gm_s8n2bs6jikgsm, 3}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplooqfb0umhrq0_p[] = {{gm_sg7h8lcattjoq, 12}, {gm_svs91tvrok38m, 6}, {gm_sgfqei77bsia8, 3}, {gm_stuutd7nfq21h, 2}, {gm_sqrv3igf39742, 5}};
const gm_tmpl_piece gm_tplop2uhngiv88m_p[] = {{gm_svl4l2v56ma30, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplp3ak0q2gramc_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sh1scn6dg8mpr, 13}, {gm_s84hftqv0533g, 4}, {gm_su7f9sbon2vv7, 5}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplp8bm1idobgcj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_srseag2mc3c6u, 114}};
const gm_tmpl_piece gm_tplpdqokb3gljs2_p[] = {{gm_sj6ih18t5qqaf, 35}, {gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplpkvu14cg936d_p[] = {{gm_sojpbm4f7rq5f, 28}, {gm_sjcm18p35o9rq, 3}, {gm_sg5gdnrith2i6, 2}, {gm_sokol7c4qt12p, 5}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplq8t63lu2docj_p[] = {{gm_sq0573h7j28rq, 22}, {gm_s00gjhnalb1qv, 35}};
const gm_tmpl_piece gm_tplqci9e677opav_p[] = {{gm_skj1a463v050q, 78}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplqhu7t9iljb1t_p[] = {{gm_s5pra70i8o734, 13}, {gm_s0m0qaokk51g0, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplqn8qbim70q76_p[] = {{gm_s03c24qg7i06q, 12}, {gm_s8abg3vemofr6, 3}, {gm_sj7osq6sb8i2r, 107}};
const gm_tmpl_piece gm_tplr0qnbmgpa2m5_p[] = {{gm_scch7vqldh7aj, 12}, {gm_s61i2o7ldibjh, 34}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplr7pcqj5621b9_p[] = {{gm_sgfva5dbm38o8, 9}, {gm_shi7nidbc64qf, 3}, {gm_saoprtd6rfhf7, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrfgga66o3g9j_p[] = {{gm_s2ao0ve9u4e6q, 42}, {gm_spd3rfk05jq9n, 31}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplrgo7romk0g20_p[] = {{gm_scogrgnqo3tpu, 21}, {gm_sr44oukgimglr, 22}};
const gm_tmpl_piece gm_tpls4d1lh9jd2u8_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s6rmjmkjior9j, 12}};
const gm_tmpl_piece gm_tpls4d220l28nlk_p[] = {{gm_sk754mj3p1el6, 1}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tpls85ptecv5rkj_p[] = {{gm_sicgmpca63jln, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls92cg1g1s0vs_p[] = {{gm_s0sgp82v8se7l, 10}, {gm_seimuk2ck2a6g, 37}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplsf1c5t6qt3u3_p[] = {{gm_sa9kcg34ga2f3, 14}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplsfrupsaoln3v_p[] = {{gm_sono5n5lrjd7h, 9}, {gm_s5j39opibacm9, 11}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplsgoark2bt8qs_p[] = {{gm_som0q53jqvjh3, 4}, {gm_smjvp084v6i1p, 2}};
const gm_tmpl_piece gm_tplsjsgtuerrig2_p[] = {{gm_ssdi9g220if8h, 1}, {gm_sr4c08clmjc1o, 5}, {gm_sf1l500fcuseg, 15}, {gm_sfuqesgsggjec, 13}};
const gm_tmpl_piece gm_tplsthb0beh35ts_p[] = {{gm_secrjke11f3ph, 12}, {gm_sr6b2mblh2jam, 222}, {gm_srq25fqvivo2q, 72}};
const gm_tmpl_piece gm_tplt8hcvvk31bg7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sv10m8g115ng3, 58}};
const gm_tmpl_piece gm_tplt8ovlno67b55_p[] = {{gm_s1tqe3mtj6vb1, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_s9sev457i3j7n, 4}, {gm_saempncqkf91r, 2}};
const gm_tmpl_piece gm_tplt9d80smn1kum_p[] = {{gm_s4ld5r1oi34jh, 17}, {gm_skkqaektdhkn1, 28}};
const gm_tmpl_piece gm_tplt9o3qfo5dqct_p[] = {{gm_sbo8mn3eri83c, 22}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpltbjeg9j1cop1_p[] = {{gm_so9452qltkdlh, 26}, {gm_sfnkt27fe183k, 4}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpltnckk4rc73ud_p[] = {{gm_stvci3fthpt8h, 46}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplts0sr46c58jl_p[] = {{gm_s965n8o245s16, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplu2g08gg1kb39_p[] = {{gm_s873vbpojuh8v, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplu7oi9kuo0adg_p[] = {{gm_shduoffa5u7ug, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplujib2v17rmil_p[] = {{gm_srru08fvlq5r0, 18}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s9a8dkouqsfgp, 8}};
const gm_tmpl_piece gm_tplvfsvhglok6jj_p[] = {{gm_s4oil3epcv041, 2}, {gm_s38jl7kelm73v, 18}};
const gm_tmpl_piece gm_tplvhp4k8a2f5k6_p[] = {{gm_sk30h53vgth78, 22}, {gm_s9pljh6s0n7in, 16}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tplvkpfj3qq0aig_p[] = {{gm_sdbvaa960ee0f, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvl934cbimi46_p[] = {{gm_sscsdlec4a8vt, 17}, {gm_s6l4819n1e7ou, 8}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplvoc1m9eei9ar_p[] = {{gm_sd1ldutuv1qfu, 11}, {gm_s70biagoesgq5, 14}, {gm_s1nt8u0pgo6vn, 16}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplvttcl46jpcs3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_type gm_ty9m6mvtmgde = {.size = 4, .align = 4, .name = "Ty", .kind = GM_K_STRUCT, .nfields = 1, .fields = gm_ty9m6mvtmgde_f};
const gm_type gm_ty9m6mvtmgde;
const gm_type gm_tyb2nno7n67r = {.size = 8, .align = 8, .kind = GM_K_INT, .bits = 64, .is_signed = false};
const gm_type gm_tyb2nno7n67r;
const gm_type gm_tycmo75g2ssd = {.size = 8, .align = 4, .name = "Coercion", .kind = GM_K_UNION, .nvariants = 16, .variants = gm_tycmo75g2ssd_v, .tag_offset = 0, .payload_offset = 4, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tycmo75g2ssd;
const uint32_t gm_tpl09r2acmjpthi_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0c7sat2t7j6v_i[] = {0u};
const uint32_t gm_tpl0o9c14r51hfo_i[] = {0u, 1u};
const uint32_t gm_tpl13591hp4g6qh_i[] = {0u};
const uint32_t gm_tpl1os40ii1iecn_i[] = {0u};
const uint32_t gm_tpl1rdf0mm7rjgv_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl1rl5q0rqbd7p_i[] = {0u};
const uint32_t gm_tpl21i1s6vvb3m4_i[] = {0u};
const uint32_t gm_tpl2aca96qot4p8_i[] = {0u};
const uint32_t gm_tpl2cg0ghfdkfbm_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl2fh423sp4pd0_i[] = {0u};
const uint32_t gm_tpl2qrjfa8j0fl5_i[] = {0u, 1u};
const uint32_t gm_tpl2t32b8pbge3k_i[] = {0u, 1u};
const uint32_t gm_tpl33jf6q62dk07_i[] = {0u};
const uint32_t gm_tpl3mo5h6o03fol_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl3tkekujl97kv_i[] = {0u};
const uint32_t gm_tpl4524ekle00ud_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl45q9srugpqts_i[] = {0u};
const uint32_t gm_tpl4npct6bth1c7_i[] = {0u};
const uint32_t gm_tpl4r3nb3bvll23_i[] = {0u};
const uint32_t gm_tpl4s6jv60d1ova_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5536lp5da6eq_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl5a7qf3e2brk4_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5kgb1tfsut02_i[] = {0u};
const uint32_t gm_tpl63q0okjspir3_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl68oh02lfq7s5_i[] = {0u, 1u};
const uint32_t gm_tpl6bbk9j7tkvf7_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl6gc9e2atg845_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl6nogrqoer8f6_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl7avuc618ph2c_i[] = {0u};
const uint32_t gm_tpl7bbfeces83t7_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl84r77qupuujj_i[] = {0u};
const uint32_t gm_tpl86k45u9dgetl_i[] = {0u};
const uint32_t gm_tpl86pqqgq5ch0o_i[] = {0u};
const uint32_t gm_tpl87nh31l9js4u_i[] = {0u};
const uint32_t gm_tpl87um69vt0amn_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl8nmc259qeh4g_i[] = {0u, 1u};
const uint32_t gm_tpl9aakii48cq8t_i[] = {0u, 1u};
const uint32_t gm_tpl9ag92r71r0vm_i[] = {0u, 1u};
const uint32_t gm_tpl9cnfdsdh5t3p_i[] = {0u, 1u};
const uint32_t gm_tpl9fvss98clvrp_i[] = {0u};
const uint32_t gm_tpl9j6430b38k4f_i[] = {0u, 1u};
const uint32_t gm_tpl9ljuo8s7738q_i[] = {0u};
const uint32_t gm_tpl9sh9d989om94_i[] = {0u};
const uint32_t gm_tpla8ot4g3krbve_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplablvqji1bpu7_i[] = {0u};
const uint32_t gm_tplakqm038i3loo_i[] = {0u, 1u};
const uint32_t gm_tplancpnb63qiq5_i[] = {0u, 1u, 2u};
const uint32_t gm_tplaq7jlj8i0s87_i[] = {0u};
const uint32_t gm_tplbnt4jnaihcvu_i[] = {0u};
const uint32_t gm_tplc8t6jcht87o4_i[] = {0u, 1u};
const uint32_t gm_tplc9tn3pkjdpf4_i[] = {0u, 1u};
const uint32_t gm_tplca6pmroagoou_i[] = {0u, 1u, 2u};
const uint32_t gm_tplcddb08maq348_i[] = {0u};
const uint32_t gm_tpldd3nb0v6hrk4_i[] = {0u, 1u};
const uint32_t gm_tpldi9jj8a80irn_i[] = {0u};
const uint32_t gm_tplds37t0q7le95_i[] = {0u, 1u};
const uint32_t gm_tple7qj0fr2tlub_i[] = {0u};
const uint32_t gm_tplenatqap1hjoj_i[] = {0u};
const uint32_t gm_tplenpf051q0m4n_i[] = {0u, 1u};
const uint32_t gm_tplesgpqhoblugj_i[] = {0u, 1u};
const uint32_t gm_tplesi2enviniss_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpleth0e0pd50mr_i[] = {0u};
const uint32_t gm_tplf0dvnr2mq4ft_i[] = {0u, 1u};
const uint32_t gm_tplf3en286s8fa5_i[] = {0u};
const uint32_t gm_tplfb2ai3ogr30d_i[] = {0u};
const uint32_t gm_tplfb67h0nat3pe_i[] = {0u};
const uint32_t gm_tplfsk62pc25cdb_i[] = {0u};
const uint32_t gm_tplfuin6hfnfo1c_i[] = {0u};
const uint32_t gm_tplg21ilonldhva_i[] = {0u, 1u};
const uint32_t gm_tplg500ggupdf4i_i[] = {0u};
const uint32_t gm_tplgclcdp539fpt_i[] = {0u, 1u};
const uint32_t gm_tplge1jgdcvfbq1_i[] = {0u};
const uint32_t gm_tplgja2nber62dc_i[] = {0u};
const uint32_t gm_tplgp3qh1m090bm_i[] = {0u};
const uint32_t gm_tplh2em7r1dmffm_i[] = {0u};
const uint32_t gm_tplhhuh415jqli4_i[] = {0u, 1u};
const uint32_t gm_tplho1kg74nlm64_i[] = {0u};
const uint32_t gm_tpli7f4oqov8ksb_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tpli9mr2dqh2vqo_i[] = {0u, 1u};
const uint32_t gm_tplidl0tsmrpak6_i[] = {0u};
const uint32_t gm_tplin004j5gtkru_i[] = {0u};
const uint32_t gm_tplj0gsm7o2gn84_i[] = {0u, 1u, 2u};
const uint32_t gm_tpljnlsd7076tqd_i[] = {0u, 1u};
const uint32_t gm_tplk1a5101vtct2_i[] = {0u, 1u};
const uint32_t gm_tplk4i636uhvi9m_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplkg3pomogcrsa_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplkjh7li83dd9g_i[] = {0u, 1u, 2u};
const uint32_t gm_tplkm7hvhnk1mpd_i[] = {0u};
const uint32_t gm_tplkp06s34ois53_i[] = {0u, 1u};
const uint32_t gm_tplm02t0g7r3hdp_i[] = {0u};
const uint32_t gm_tplm0bsttjtt8b0_i[] = {0u, 1u};
const uint32_t gm_tplmb77tke0r7gp_i[] = {0u};
const uint32_t gm_tplmcmsjqrp0d64_i[] = {0u};
const uint32_t gm_tplmiqlr2bu75gm_i[] = {0u};
const uint32_t gm_tplmm8hld32929h_i[] = {0u, 1u};
const uint32_t gm_tplmrpf5m9qkka0_i[] = {0u, 1u};
const uint32_t gm_tpln92q8vfbc4aq_i[] = {0u};
const uint32_t gm_tplnbbj7t6ap7ht_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnfcleo92vmvj_i[] = {0u};
const uint32_t gm_tplnndmi09f8nur_i[] = {0u};
const uint32_t gm_tplnokap11rv9jr_i[] = {0u};
const uint32_t gm_tplo0mu7g2i23e8_i[] = {0u};
const uint32_t gm_tplod6iso1fh3co_i[] = {0u, 1u};
const uint32_t gm_tplopnhfma5is23_i[] = {0u, 1u};
const uint32_t gm_tplot35igvpc5og_i[] = {0u, 1u};
const uint32_t gm_tploui9f30uh460_i[] = {0u};
const uint32_t gm_tplp3856qa72vhf_i[] = {0u, 1u};
const uint32_t gm_tplpav1vs8t9nu9_i[] = {0u};
const uint32_t gm_tplpfv6kueslks8_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplpgeniqejbt43_i[] = {0u, 1u, 2u};
const uint32_t gm_tplplkqcb01ocrd_i[] = {0u};
const uint32_t gm_tplpoe8f3eln4m2_i[] = {0u};
const uint32_t gm_tplpqhpj0im1h7j_i[] = {0u};
const uint32_t gm_tplpvfl1p0n8is8_i[] = {0u, 1u};
const uint32_t gm_tplq5m29vuvogu6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplq7vstpm0lgda_i[] = {0u, 1u, 2u};
const uint32_t gm_tplqf4sdp4e4jgr_i[] = {0u};
const uint32_t gm_tplqg96fkttb2pf_i[] = {0u};
const uint32_t gm_tplqijsf4gm2gj7_i[] = {0u, 1u};
const uint32_t gm_tplqrfpl6ht82bm_i[] = {0u};
const uint32_t gm_tplrbicm1oan2em_i[] = {0u};
const uint32_t gm_tplrk7ssmsj0nao_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplrof4shrhlnf8_i[] = {0u};
const uint32_t gm_tplrveq8m992ml7_i[] = {0u, 1u};
const uint32_t gm_tpls6mepptmrufb_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpls7s61lfbg9l6_i[] = {0u};
const uint32_t gm_tpls80s4u4ujepk_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplsfrupsaoln3v_i[] = {0u, 1u, 2u};
const uint32_t gm_tplsfvmvc84j85p_i[] = {0u, 1u};
const uint32_t gm_tplsj9mr6c7bq9f_i[] = {0u, 1u};
const uint32_t gm_tplspkvoi1o9of6_i[] = {0u, 1u};
const uint32_t gm_tplt1555ki49he5_i[] = {0u};
const uint32_t gm_tplt1i3tc7bfdhf_i[] = {0u, 1u};
const uint32_t gm_tpltc1l980uvcep_i[] = {0u, 1u};
const uint32_t gm_tpltd6qpgnq21q3_i[] = {0u};
const uint32_t gm_tplthb0oue219bq_i[] = {0u, 1u};
const uint32_t gm_tpltpdi9dr9uccc_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tpltrvmjk8jhmh7_i[] = {0u};
const uint32_t gm_tplud75n1k6o39i_i[] = {0u};
const uint32_t gm_tplv9sqjp27m76e_i[] = {0u, 1u};
const uint32_t gm_tplvhp4k8a2f5k6_i[] = {0u, 1u};
const uint8_t gm_c0oqdmqdutt[9] __attribute__((aligned(1))) = {99,114,97,110,101,108,105,102,116};
const uint8_t gm_c1eg00ulacp[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,110,101,120,116,95,105,100,120};
const uint8_t gm_c1nhtbpeiqm[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,102,105,110,100};
const uint8_t gm_c1vc6d15as0[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,101,116,105,114,101,100};
const uint8_t gm_c207mmjanh9[7] __attribute__((aligned(1))) = {69,102,102,101,99,116,115};
const uint8_t gm_c2826uudqo9[4] __attribute__((aligned(1))) = {109,111,100,101};
const uint8_t gm_c2op939ds8p[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,110,117,108,108};
const uint8_t gm_c2peh2oai6n[19] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,97,116,105,99,95,100,101,115,99};
const uint8_t gm_c310m7rgmqq[51] __attribute__((aligned(1))) = {116,104,101,32,101,120,101,99,117,116,97,98,108,101,32,116,111,32,119,114,105,116,101,32,40,100,101,102,97,117,108,116,58,32,116,104,101,32,105,110,112,117,116,39,115,32,110,97,109,101,41};
const uint8_t gm_c311b27lqem[5] __attribute__((aligned(1))) = {98,114,101,97,107};
const uint8_t gm_c35cj6dafmd[4] __attribute__((aligned(1))) = {112,108,117,115};
const uint8_t gm_c3ao1begegp[11] __attribute__((aligned(1))) = {103,109,95,115,112,101,99,95,101,120,112};
const uint8_t gm_c3meqk938n6[7] __attribute__((aligned(1))) = {103,109,95,118,50,100,105};
const uint8_t gm_c3r46h2npg4[32] __attribute__((aligned(1))) = {69,114,114,111,114,58,32,102,97,105,108,101,100,32,116,111,32,114,117,110,32,109,97,105,110,32,109,111,100,117,108,101};
const uint8_t gm_c3s7gu0b8rg[3] __attribute__((aligned(1))) = {114,101,118};
const uint8_t gm_c442kql22cq[12] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,119,97,105,116};
const uint8_t gm_c4d8h2b82ul[13] __attribute__((aligned(1))) = {103,97,109,109,97,95,108,108,100,98,46,112,121};
const uint8_t gm_c4defuocam2[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_c4i9tbq4jp2[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,106,111,105,110};
const uint8_t gm_c64lma3f0q6[12] __attribute__((aligned(1))) = {103,109,95,119,114,105,116,101,95,111,117,116};
const uint8_t gm_c68kng0dmc9[4] __attribute__((aligned(1))) = {119,105,116,104};
const uint8_t gm_c6fhhr9vfkh[7] __attribute__((aligned(1))) = {103,109,95,97,114,103,115};
const uint8_t gm_c8a5rud5775[3] __attribute__((aligned(1))) = {117,49,54};
const uint8_t gm_c90o7l8r4tl[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,97,108,95,99,108,101,97,114,95,99,97,112,115};
const uint8_t gm_c97ddtbimgk[20] __attribute__((aligned(1))) = {35,105,110,99,108,117,100,101,32,60,115,116,100,105,110,116,46,104,62,10};
const uint8_t gm_c9rethb3j04[8] __attribute__((aligned(1))) = {105,105,105,105,105,105,58,105};
const uint8_t gm_c9tvne3js0e[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,111,114,101,95,105,100,120,115};
const uint8_t gm_c9vs9vsb4ar[6] __attribute__((aligned(1))) = {116,121,112,101,111,102};
const uint8_t gm_ca670t619tg_5[1] __attribute__((aligned(1))) = {11};
const uint8_t gm_cafpa6v60hj[10] __attribute__((aligned(1))) = {116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_cakc79h4gvf[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,95,116,104,114,101,97,100,95,107,101,121};
const uint8_t gm_car61cv9dbf[4] __attribute__((aligned(1))) = {105,105,58,105};
const uint8_t gm_casg0oifq3c[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,118,97,108,117,101};
const uint8_t gm_cb1eaa43mol[1] __attribute__((aligned(1))) = {1};
const uint8_t gm_cba1ogs8rpr[7] __attribute__((aligned(1))) = {104,97,110,100,108,101,114};
const uint8_t gm_cbc9qpsekjo[7] __attribute__((aligned(1))) = {103,109,95,115,101,103,118};
const uint8_t gm_cbjp84sumfs[14] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,108,111,99,107,101,100};
const uint8_t gm_cc3lrjov1g0[19] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,108,111,99,97,108,95,98,101,103,105,110};
const uint8_t gm_cckkk9i604p[11] __attribute__((aligned(1))) = {97,32,102,105,108,101,32,110,97,109,101};
const uint8_t gm_ccliptj8gld[6] __attribute__((aligned(1))) = {115,116,114,117,99,116};
const uint8_t gm_cd2cqltgnuk[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,99,104,101,99,107,95,114};
const uint8_t gm_cd82tt6ssev[2] __attribute__((aligned(1))) = {105,58};
const uint8_t gm_ce60a0uriev[4] __attribute__((aligned(1))) = {116,114,117,101};
const uint8_t gm_cef4glles0u[21] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,95,115,116,97,99,107,95,108,105,109,105,116};
const uint8_t gm_cen32tsjhkp[11] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,99,116,120};
const uint8_t gm_cevul129rob[10] __attribute__((aligned(1))) = {45,115,116,100,61,103,110,117,49,49};
const uint8_t gm_cf71m93allv[3] __attribute__((aligned(1))) = {109,105,110};
const uint8_t gm_cf7bbg3kchd[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,111,114,112,104,97,110};
const uint8_t gm_cfdpblf0a9k[5] __attribute__((aligned(1))) = {46,116,108,115,36};
const uint8_t gm_cfttcejpcms[16] __attribute__((aligned(1))) = {104,117,109,97,110,32,115,104,111,114,116,32,106,115,111,110};
const uint8_t gm_cg0jqpbrhpd[7] __attribute__((aligned(1))) = {100,101,102,97,117,108,116};
const uint8_t gm_cg17gr1737i[14] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,99,108,97,117,115,101};
const uint8_t gm_cg5k7kifjv5_4[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cg5k7kifjv5_7[1] __attribute__((aligned(1))) = {7};
const uint8_t gm_cgaq52je0ms[6] __attribute__((aligned(1))) = {105,105,105,105,105,58};
const uint8_t gm_cgmthqm4k28[4] __attribute__((aligned(1))) = {99,101,105,108};
const uint8_t gm_ch38dvsmb1j[15] __attribute__((aligned(1))) = {103,109,95,99,108,97,117,115,101,95,116,104,117,110,107};
const uint8_t gm_ch5ml6cehoi[7] __attribute__((aligned(1))) = {99,115,116,114,105,110,103};
const uint8_t gm_ch5u9frk98n[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,121,115,95,101,110,100};
const uint8_t gm_ch9nnksv216[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,117,110,107,115};
const uint8_t gm_chpfct4scqa[14] __attribute__((aligned(1))) = {103,109,95,110,116,95,108,111,97,100,95,112,116,114};
const uint8_t gm_chrou4n2h7e[9] __attribute__((aligned(1))) = {45,45,106,111,98,115,32,45,106};
const uint8_t gm_chss7d00h34[12] __attribute__((aligned(1))) = {103,109,95,109,111,100,101,95,107,105,110,100};
const uint8_t gm_chu416voice[17] __attribute__((aligned(1))) = {45,102,102,112,45,99,111,110,116,114,97,99,116,61,111,102,102};
const uint8_t gm_chu6kqk7n7m[3] __attribute__((aligned(1))) = {101,115,99};
const uint8_t gm_chvlblunanh[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,102,114,101,101};
const uint8_t gm_ci4pkcd01ki[3] __attribute__((aligned(1))) = {105,58,105};
const uint8_t gm_cialmrfrt6v[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,102,116,101,114,95,102,111,114,107};
const uint8_t gm_cim1lkek593[7] __attribute__((aligned(1))) = {100,105,108,108,108,58,108};
const uint8_t gm_cj9cron189q[9] __attribute__((aligned(1))) = {67,111,110,115,116,97,110,116,115};
const uint8_t gm_cjggf1ojkl0[13] __attribute__((aligned(1))) = {103,109,95,99,108,111,99,107,95,119,97,108,108};
const uint8_t gm_ckefg6mu4eh[3] __attribute__((aligned(1))) = {102,49,54};
const uint8_t gm_ckgnslaqhli[7] __attribute__((aligned(1))) = {103,109,95,118,52,115,105};
const uint8_t gm_clgtg0b46eh[15] __attribute__((aligned(1))) = {103,109,95,112,105,112,101,95,99,108,111,101,120,101,99};
const uint8_t gm_clk3e7btkvs[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,119,114,111,116,101};
const uint8_t gm_clui7cdnq31[101] __attribute__((aligned(1))) = {97,32,96,112,117,98,40,112,97,99,107,97,103,101,41,96,32,102,117,110,99,116,105,111,110,32,111,114,32,99,111,110,115,116,97,110,116,44,32,111,114,32,97,32,96,112,117,98,96,32,111,110,101,32,111,102,32,97,32,112,114,111,103,114,97,109,32,112,97,99,107,97,103,101,44,32,116,104,97,116,32,110,111,32,111,116,104,101,114,32,109,111,100,117,108,101,32,117,115,101,115};
const uint8_t gm_cnpg2ooj43q[10] __attribute__((aligned(1))) = {45,45,114,117,110,45,116,101,115,116};
const uint8_t gm_coobb7mgu3c[11] __attribute__((aligned(1))) = {105,110,104,101,114,105,116,45,101,110,118};
const uint8_t gm_cotmbracj2d[9] __attribute__((aligned(1))) = {103,109,95,99,97,110,99,101,108};
const uint8_t gm_cpkji1lonh8[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,101,110,100};
const uint8_t gm_cq14vvmh5r7[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,95,99,117,114,114,101,110,116};
const uint8_t gm_cqis01v7ki8[14] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,97,108,108,111,99};
const uint8_t gm_cqm2a6i3c0a[12] __attribute__((aligned(1))) = {103,109,95,97,108,108,111,99,95,116,97,103};
const uint8_t gm_cr2krkjsin8[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,97,108,95,108,111,97,100,95,112,116,114};
const uint8_t gm_cri4lune0s8[14] __attribute__((aligned(1))) = {103,109,95,99,116,108,95,112,101,114,102,111,114,109};
const uint8_t gm_crttk8o9485[9] __attribute__((aligned(1))) = {98,117,105,108,100,32,114,117,110};
const uint8_t gm_cs33p3chbq6[3] __attribute__((aligned(1))) = {109,97,120};
const uint8_t gm_cs4v5do8evl[30] __attribute__((aligned(1))) = {32,33,34,35,36,37,38,39,48,49,50,51,52,53,54,55,56,57,58,59,60,61,40,41,42,43,44,45,46,47};
const uint8_t gm_cs6o4p24v48[5] __attribute__((aligned(1))) = {117,115,105,122,101};
const uint8_t gm_csavhmtro2k[8] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,115};
const uint8_t gm_csd4u6vg3ie[16] __attribute__((aligned(1))) = {0,2,1,3,7,6,4,5,8,9,10,11,12,13,14,15};
const uint8_t gm_csem906k37c[67] __attribute__((aligned(1))) = {65,108,108,111,99,32,43,32,79,117,116,32,43,32,69,114,114,32,43,32,73,110,32,43,32,67,108,111,99,107,32,43,32,82,97,110,100,32,43,32,70,115,32,43,32,78,101,116,32,43,32,80,114,111,99,32,43,32,69,110,118,32,43,32,83,121,115};
const uint8_t gm_csf9fkrsq3t[7] __attribute__((aligned(1))) = {103,109,95,119,100,105,114};
const uint8_t gm_cu3s96qu8oe[26] __attribute__((aligned(1))) = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,19,20,21,22,23,24,25,26,27,28};
const uint8_t gm_cugsd925buo[11] __attribute__((aligned(1))) = {103,109,95,115,112,101,99,95,112,97,100};
const uint8_t gm_culcskfp5io[14] __attribute__((aligned(1))) = {103,109,95,97,108,108,111,99,95,99,104,101,99,107};
const uint8_t gm_cuu2lfe9n4v[14] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,99,111,110,110,101,99,116};
const uint8_t gm_cvd1gf9h4ol[6] __attribute__((aligned(1))) = {95,95,100,97,116,97};
const uint8_t gm_cveilm9o1rt[9] __attribute__((aligned(1))) = {103,109,95,97,116,111,109,105,99};
const uint8_t gm_cvtu5mte568[5] __attribute__((aligned(1))) = {108,105,108,58,108};
const uint8_t gm_s007q61b9uph0[33] = "after the guard of the match arm";
const uint8_t gm_s02s29uom7u02[12] = ".debug_line";
const uint8_t gm_s030jgonh2s3s[105] = "gamma cannot evaluate this `when` condition yet: it handles `target`, `@size_of`, literals and constants";
const uint8_t gm_s05crl6fa1at4[6] = "{}+{}";
const uint8_t gm_s08fuan8vv08d[10] = "` has one";
const uint8_t gm_s0fmq980qc1t4[126] = "the fields of an anonymous struct take no `pub`, `using`, default or attribute; bind the struct to a name for them (\302\2475.10.1)";
const uint8_t gm_s0hlhgvgnhpal[60] = "`@offset_of(S, field)` needs a struct type and a field name";
const uint8_t gm_s0k6ioi39f878[4] = "git";
const uint8_t gm_s0m9d22aen6f8[2] = "u";
const uint8_t gm_s0p6vt35dv9nv[6] = "#else";
const uint8_t gm_s0pk9hes3k3ft[22] = "this pattern is for `";
const uint8_t gm_s121p29851qjl[39] = "operator `{}` is not defined on floats";
const uint8_t gm_s12ng38ve3205[8] = "gm_fmin";
const uint8_t gm_s137iv03ua7e7[30] = "{} __attribute__((packed)) {}";
const uint8_t gm_s14vcrbl91fi8[32] = "this expression at compile time";
const uint8_t gm_s156lri6d35ip[77] = "`@write` takes a sink, a template string and the values for its placeholders";
const uint8_t gm_s19d3jvdogm6m[7] = " = F.w";
const uint8_t gm_s1g2rkhcikvcj[26] = "    if (tg == ({}){}) {{\012";
const uint8_t gm_s1g7hoprcf07c[66] = "\"column\":{},\"end_column\":{},\"end_line\":{},\"end_offset\":{},\"file\":";
const uint8_t gm_s1gi52f957dgl[5] = "sp{}";
const uint8_t gm_s1jp0kftkjhdl[18] = "gm_safe_sys_begin";
const uint8_t gm_s1ktljc2oac64[4] = "tar";
const uint8_t gm_s1mh1dhprjqfo[19] = "    gm_cover_init(";
const uint8_t gm_s1mlkucsf54h9[66] = "`{}` is used after `{}`, which it points into, has ended (\302\24715.6)";
const uint8_t gm_s1qml6papvbci[11] = "GM_F16({})";
const uint8_t gm_s1tfd03l0gv6e[14] = " filtered out";
const uint8_t gm_s1vst5t3hdg5s[41] = "internal error: `@fiber` without a frame";
const uint8_t gm_s2289h15tkpi1[12] = "ProcTryWait";
const uint8_t gm_s230fdcusa4us[33] = "invalid package version `{}`: {}";
const uint8_t gm_s23lfljk9icjn[9] = "branch `";
const uint8_t gm_s26hm2kccv4ft[30] = "{}#define GM_SAFE_STATICS {}\012";
const uint8_t gm_s27n8348bef64[63] = "internal error: a thread operation reached the system services";
const uint8_t gm_s29k5lqf2gnto[81] = "    uint8_t l{}[{}] __attribute__((aligned({})));\012    gm_safe_frame_cap fc_l{};\012";
const uint8_t gm_s29ki920uprn1[19] = ".debug_gdb_scripts";
const uint8_t gm_s2buj1uhvd9a3[12] = "join_copies";
const uint8_t gm_s2df2fvelno2h[7] = ".gamma";
const uint8_t gm_s2dn5a279gd3e[16] = "__linear_memory";
const uint8_t gm_s2dqrde139lmj[116] = "    gm_sview va = gm_safe_mem_view(gm_safe_val_load_ptr(a.p, a.c, a.c_len, 0), gm_safe_bytes(na, {}), NULL, 0, 0);\012";
const uint8_t gm_s2dtfgg301ms9[24] = "; `Signed` is now `Neg`";
const uint8_t gm_s2fdsodctojm1[10] = "AtomicRmw";
const uint8_t gm_s2g9gpcumahrc[24] = "` by its element type `";
const uint8_t gm_s2go8ju7rh9bh[38] = "invalid {} name `{}`: it is a keyword";
const uint8_t gm_s2hnapin8228t[21] = "pow on a non-integer";
const uint8_t gm_s2j7kqlnfrbrh[9] = "WASM_OPT";
const uint8_t gm_s2jmrvqu8r8aq[58] = "`{}` is not available on vectors: a lane cannot be `null`";
const uint8_t gm_s2kuocg9pm4qc[63] = "dependency `{}`: {} has no gamma.toml in its package directory";
const uint8_t gm_s2nl2e5anglov[4] = "Clz";
const uint8_t gm_s2pa39hqq5hrk[12] = "struct body";
const uint8_t gm_s2pmug7pm7rdg[31] = "`{}` = {} does not fit in `{}`";
const uint8_t gm_s2reoulhu3o4k[49] = "stack overflow: a local of {} bytes does not fit";
const uint8_t gm_s2u5posfkbgnq[2] = "|";
const uint8_t gm_s2umangg4hn1g[15] = "the variable `";
const uint8_t gm_s323uftq8kr36[49] = "`{}` has no field `{}` (supplied by this spread)";
const uint8_t gm_s332n2u4obj9h[49] = "`, which dies when the function returns (\302\24715.1)";
const uint8_t gm_s33i9nfg85tgt[78] = "{} `{}` literal takes no postfix operators; parenthesize it: `({} {{ \342\200\246 }})`";
const uint8_t gm_s37sjoj9k6mkj[52] = "{}: warning: module `{}` has no `//!` documentation";
const uint8_t gm_s39mljh669qgl[2] = ":";
const uint8_t gm_s3a1oio07ri1p[3] = "-h";
const uint8_t gm_s3ajneg0jdfi2[15] = "` in one and `";
const uint8_t gm_s3d91jdjen8gc[8] = " failed";
const uint8_t gm_s3n43rret3i7v[21] = "minor version number";
const uint8_t gm_s3nde7fi3fml1[8] = "--brief";
const uint8_t gm_s3pq04qmqnihs[12] = "broken pipe";
const uint8_t gm_s3tfok7urjm2v[8] = "coerce ";
const uint8_t gm_s3vqae7u5ljtm[14] = "if (fn != 0) ";
const uint8_t gm_s407iureo3mia[17] = "` is not covered";
const uint8_t gm_s4087kcl9bpus[29] = "write `}}` for a literal `}`";
const uint8_t gm_s40okpl71j1uj[40] = "    const gm_safe_aux_desc gm_ta[] = {\012";
const uint8_t gm_s41llktq9fej5[21] = "struct {} {{ {} }};\012";
const uint8_t gm_s43vlgrackeg9[17] = ".event_fiber == ";
const uint8_t gm_s46nbb0pg1qp3[36] = "(void);\012static inline gm_sptr gm_ga";
const uint8_t gm_s4a980fahtblo[3] = ");";
const uint8_t gm_s4b0873bt7c1q[5] = "'\\\\'";
const uint8_t gm_s4bf0k692g3lg[29] = "compiler/driver/pkg_cache.gm";
const uint8_t gm_s4dis7c905evg[10] = "when-stmt";
const uint8_t gm_s4fmgp9ttvr01[21] = "compiler/lir/safe.gm";
const uint8_t gm_s4hj0beu8p6ao[27] = "compiler/lsp/supervisor.gm";
const uint8_t gm_s4ica9th0h3pb[54] = "`, which depends on it; the cycle cannot be evaluated";
const uint8_t gm_s4imhc4v1tf2p[10] = "{integer}";
const uint8_t gm_s4jh2uktkqkro[22] = " --asyncify` failed:\012";
const uint8_t gm_s4lo69slu4igt[8] = "literal";
const uint8_t gm_s4p1d30cfdofq[44] = "`, which it points into, has ended (\302\24715.6)";
const uint8_t gm_s4qk61iuf37tf[23] = "line {}, column {}: {}";
const uint8_t gm_s4u2145rj38av[23] = ". The closest lines:\012\012";
const uint8_t gm_s4uh56rj82cu6[31] = "typedef struct {{ {} }} {}_t;\012";
const uint8_t gm_s52q23iitpabs[30] = "compiler/native/lower_main.gm";
const uint8_t gm_s55r3h2o81vet[40] = "gm_mix64(h, (uint64_t)GM_LD(uintptr_t, ";
const uint8_t gm_s588gob2um10i[2] = "h";
const uint8_t gm_s5agga61vhqnt[20] = "unknown effect `{}`";
const uint8_t gm_s5avakeqanvk7[10] = "parse_for";
const uint8_t gm_s5bj9cslts4df[34] = "cannot infer the type parameter `";
const uint8_t gm_s5d58k7uql7sf[72] = "the members of a tuple compared by `in` must have one type, but found `";
const uint8_t gm_s5f956mm1l828[6] = " ... ";
const uint8_t gm_s5iv4icrhn1vp[19] = "downcast_unchecked";
const uint8_t gm_s5lsmt8i5llvq[6] = ", {})";
const uint8_t gm_s5o6ultk7ms9u[16] = "prepareProvider";
const uint8_t gm_s5p756i54h2sb[52] = "this arm can never be chosen: earlier arms cover it";
const uint8_t gm_s63011l92pvfr[40] = ".cx, .with_frame = &F.h, .with_label = ";
const uint8_t gm_s63emi69ethib[50] = "gamma: `--coverage` is an option of `gamma test`\012";
const uint8_t gm_s68lv7o2uide3[61] = "`else e =>` captures the error of a result, but this is `{}`";
const uint8_t gm_s6ag7edtaqqri[5] = " mut";
const uint8_t gm_s6b2atsfmv6mj[15] = "simplify again";
const uint8_t gm_s6fdn1h3c830p[5] = "norm";
const uint8_t gm_s6gt8b7hsisgu[3] = "\\n";
const uint8_t gm_s6iroad3kr6qd[7] = "Little";
const uint8_t gm_s6j315qbv99q6[12] = "gm_pow_{}{}";
const uint8_t gm_s6kdis17b15fm[114] = "a type parameter cannot be inferred from a function literal: it converts to either kind of function type (\302\24716.2)";
const uint8_t gm_s6kp8voc0etjv[60] = "static bool {}(gm_node *cx, const void *d, uintptr_t n, {})";
const uint8_t gm_s6mpqtffqhn51[80] = "for a condition known at compile time, `when` leaves the other branch unchecked";
const uint8_t gm_s6ndq95t0dvlp[7] = " s = (";
const uint8_t gm_s6p3fque503fp[5] = "n, x";
const uint8_t gm_s6p4ese81mmp9[8] = "\017\037\200\000\000\000\000";
const uint8_t gm_s6q7rsv30u3ma[34] = "` has several variants carrying `";
const uint8_t gm_s6r94a2k1goos[9] = "uint32_t";
const uint8_t gm_s6s4ngfaj87vv[5] = ") : ";
const uint8_t gm_s6t0sieqs3tpi[48] = "this continuation was already consumed (\302\24714.2)";
const uint8_t gm_s6t1jukcfb3bg[95] = "cannot infer the type of `---` here; write `T(---)` for a number, or annotate the type (\302\2474.4)";
const uint8_t gm_s6to4gnrijlfg[74] = "void {}(const uint64_t *a);\012void {}(const uint64_t *a) {{\012{}    (void)a;\012";
const uint8_t gm_s6vvso50uda87[46] = "native: arguments of the runtime on the stack";
const uint8_t gm_s70g70juoj4nh[42] = "attribute `#{}` does not apply to a field";
const uint8_t gm_s70unu44lcik1[11] = "#tied({})\012";
const uint8_t gm_s71434ub9jp42[11] = "{{{}, {}}}";
const uint8_t gm_s72hk5u5ngq4i[11] = "return;\012}\012";
const uint8_t gm_s74ohph6l9htf[21] = "unknown attribute `#";
const uint8_t gm_s76d71nockpip[17] = "kind = GM_K_BITS";
const uint8_t gm_s779r09d5sq6o[33] = "workspace/didChangeConfiguration";
const uint8_t gm_s786jcaabani0[33] = "((gm_sptr){{(uintptr_t){}, {}}})";
const uint8_t gm_s7be0nfv7mjsj[14] = "value_of_bits";
const uint8_t gm_s7h9vh7u4n709[16] = "GM_CAP_READONLY";
const uint8_t gm_s7i070auf0cel[6] = "https";
const uint8_t gm_s7iqodsebhqlv[5] = "some";
const uint8_t gm_s7j8d035g0p9i[38] = "`@{}` takes an integer type, not `{}`";
const uint8_t gm_s7jj9572hd242[6] = " := &";
const uint8_t gm_s7s32h358ordg[6] = "paren";
const uint8_t gm_s7teaveu6apab[4] = ")`)";
const uint8_t gm_s7ttf3rcflp0d[5] = "\");\012";
const uint8_t gm_s84smn81idetm[11] = ")[0] != 0)";
const uint8_t gm_s85q0hfg1arf2[38] = "gamma: `--all` needs `-o <directory>`";
const uint8_t gm_s8a7jvbqoerpn[21] = "static void gm_ginit";
const uint8_t gm_s8bi9iapfhnht[11] = "Operations";
const uint8_t gm_s8f79vro3364s[15] = "; uintptr_t nn";
const uint8_t gm_s8ilcu32tpscb[21] = "textDocument/didSave";
const uint8_t gm_s8km061fqa0rq[63] = "` takes the remaining positional arguments; it cannot be named";
const uint8_t gm_s8lcpo4j0pfs1[5] = "{}.p";
const uint8_t gm_s8nekj984lthm[15] = "a special file";
const uint8_t gm_s8s6shfnaqahd[7] = "LaneLt";
const uint8_t gm_s8vts15kskc6n[11] = "expected: ";
const uint8_t gm_s92e26p1o0g22[12] = "; i++) if (";
const uint8_t gm_s93umj3p0tala[5] = "Read";
const uint8_t gm_s946k82tp96q3[46] = "unsigned __int128 {} = (unsigned __int128){};";
const uint8_t gm_s94jktftiiitt[32] = ")__builtin_elementwise_add_sat(";
const uint8_t gm_s967vts9f19o3[11] = "(pa + i * ";
const uint8_t gm_s981alge1qqf2[31] = "integer types have no member `";
const uint8_t gm_s98lgd2com794[12] = "a benchmark";
const uint8_t gm_s99236k10livu[17] = "GM_BT_AT(B, {});";
const uint8_t gm_s9blr7hh7gofq[54] = "(GM_LD(void *, &a), GM_LD(uintptr_t, (uint8_t *)&a + ";
const uint8_t gm_s9c2oj94op2h6[10] = "revision ";
const uint8_t gm_s9citadvj27tv[39] = "--pass-arg=asyncify-imports@gamma.none";
const uint8_t gm_s9gljadi69e3a[46] = "gamma: nothing in the specification matches `";
const uint8_t gm_s9h93c7asacna[7] = "Select";
const uint8_t gm_s9kh4fss59pii[11] = "dominators";
const uint8_t gm_s9ln4rnb6talr[4] = ": _";
const uint8_t gm_s9locqp99n00n[29] = "*(volatile {} *){}.ptr = {};";
const uint8_t gm_s9m3j0a689sgs[15] = "the value of `";
const uint8_t gm_s9o66vhtid5af[4] = "exe";
const uint8_t gm_s9ofbo8c28rrv[16] = "this comparison";
const uint8_t gm_s9p1knha37i5h[27] = "(gm_node *cx) { (void)cx; ";
const uint8_t gm_s9pf9com5692e[39] = "missing field `{}` (it has no default)";
const uint8_t gm_s9tdiht68h68o[4] = " & ";
const uint8_t gm_s9ur7sj9r0g63[7] = "assert";
const uint8_t gm_s9vtro0rvol4u[17] = "flag_offset = {}";
const uint8_t gm_sa0v8gm4bta6i[41] = "` matches an enum variant, but this is `";
const uint8_t gm_sa4plaoqbs4lg[21] = "to close the payload";
const uint8_t gm_sa7j4ptirb62f[138] = "an operation cannot give a second-class function, which would outlive the clause that made it; use a function pointer `^fn(\342\200\246)` (\302\24711.6)";
const uint8_t gm_sa8q5t8i6ht30[6] = "{}{};";
const uint8_t gm_sa902c1tbtg0i[4] = "Sys";
const uint8_t gm_sa9kcg34ga2f3[15] = "constructing `";
const uint8_t gm_sa9ktdbn49iui[16] = "kind = GM_K_PTR";
const uint8_t gm_sabb7bj5mv3n1[55] = "    if (({}[{}] != 0) != ({}[{}] != 0)) return false;\012";
const uint8_t gm_safnb563bt6ue[12] = "hexadecimal";
const uint8_t gm_safocgft4v9qg[22] = "(NULL, cx->hctx, cx, ";
const uint8_t gm_sand7bpicpp6t[26] = "`; it has no dependencies";
const uint8_t gm_sarto3l2iinvi[50] = "size_t argn{}; gm_sptr argp{} = gm_args(&argn{});";
const uint8_t gm_sasar98mec7om[19] = "({}.ptr {} {}.ptr)";
const uint8_t gm_sasi3vvkcdvo0[40] = "    gm_flush();\012    return (uint8_t)r;\012";
const uint8_t gm_sat861m2egoe3[35] = "an inline table cannot be extended";
const uint8_t gm_sb2k9e71jsraf[7] = "{}{}{}";
const uint8_t gm_sb398tg9q30m5[6] = ") << ";
const uint8_t gm_sb3u9q4alu9bg[7] = "<repl>";
const uint8_t gm_sb8airrqr74u5[73] = "`for` iterates over a range, an array or slice, or a call to an iterator";
const uint8_t gm_sbc7a60c47o3n[19] = "` is declared by `";
const uint8_t gm_sbckhsd8r0nr0[20] = "invalid tuple index";
const uint8_t gm_sbe2tiimd9c3v[8] = "file://";
const uint8_t gm_sbejm626620qa[94] = "bool evok = gm_env_var(GM_LD(void *, &{}), GM_LD(uintptr_t, (uint8_t *)&{} + {}), &ev, &evn);";
const uint8_t gm_sbj28949v914o[87] = "`{}` is a generic type: construct it applied to its arguments, `{}(\342\200\246)(\342\200\246)` (\302\24716.4)";
const uint8_t gm_sbkvlhvo2a3ic[7] = "gammac";
const uint8_t gm_sblt6ctj6g4ck[21] = "this `else` is empty";
const uint8_t gm_sbnuvhnotkfkr[5] = " r; ";
const uint8_t gm_sbqqp9pqnjfmd[110] = "expected a value, found the generic type `{}`; a generic type is applied to its arguments: `{}(\342\200\246)` (\302\24716.4)";
const uint8_t gm_sbr6d06ao5ra7[16] = "parse_when_stmt";
const uint8_t gm_sbrnv8n0dpinb[8] = "private";
const uint8_t gm_sbs4c7v6oub0m[93] = "for (uintptr_t i = 0; i < {}; i++) if ({}(gm_sview_at({}, i * {}), {})) {{ {} = 1; break; }}";
const uint8_t gm_sbu4asq8trfta[26] = "compiler/interp/vm_lir.gm";
const uint8_t gm_sbu9dvh1hebne[26] = " more calls are not shown";
const uint8_t gm_sc1a16455dk1f[3] = ".0";
const uint8_t gm_sc1koosenhpns[43] = ": name the effects this `with` installs, `";
const uint8_t gm_sc20a8nf6qhd0[21] = "{}gm_vw{}_{} = {{0}}";
const uint8_t gm_sc4t0u3ku1fbu[23] = "#define GM_RUN_EXPORT ";
const uint8_t gm_sc4vvo9i5cgel[86] = "the fill character of a format spec is a printable ASCII character other than a brace";
const uint8_t gm_scdb74to7b5sl[39] = "fmt: the base must be between 2 and 36";
const uint8_t gm_scgopij2720v8[56] = "text: append_rune of a value that is not a scalar value";
const uint8_t gm_sci6hkonrjrne[19] = "remove both `not`s";
const uint8_t gm_sciu02cqahje3[52] = "bswap requires a whole number of bytes, not {} bits";
const uint8_t gm_sckj2gedlq7u6[55] = "((__int128)(((unsigned __int128){}ULL << 64) | {}ULL))";
const uint8_t gm_scqp3lehp7mc6[17] = "gm_bswap({}, {})";
const uint8_t gm_scr7nb74j7vhg[41] = "or `:` and an initializer after the type";
const uint8_t gm_scs8vqh2gmmhd[51] = "`.round` converts to an integer; for the nearest `";
const uint8_t gm_scujpjibi35t0[136] = "    {{ const void *mp = msg; uintptr_t ml = len; memcpy((uint8_t *)&m, &mp, sizeof mp); memcpy((uint8_t *)&m + {}, &ml, sizeof ml); }}\012";
const uint8_t gm_sd00cc6js4td5[7] = "index ";
const uint8_t gm_sd5nqsniik03r[8] = ".rela{}";
const uint8_t gm_sdainihnab59h[10] = "` lists `";
const uint8_t gm_sdbqk29a3n8jm[13] = "include-dirs";
const uint8_t gm_sdfduguk3l2aa[24] = "compiler/native/tail.gm";
const uint8_t gm_sdkba1tit6s52[17] = "((uint8_t *)&{})";
const uint8_t gm_sdmdremodiqov[25] = "protocol.ext.allow=never";
const uint8_t gm_sdnsovsr4en9v[49] = "`.bits` can only produce plain-data types, not `";
const uint8_t gm_sdo5tfkgp02tp[26] = "client/registerCapability";
const uint8_t gm_sdoflo4g2h6ev[14] = "unmatched `}`";
const uint8_t gm_sdoo9dpi1mbbk[24] = "invalid escape sequence";
const uint8_t gm_sdpo2hjlq8e9b[31] = "` takes an integer type, not `";
const uint8_t gm_sdrkb67lqt61h[88] = "the exported name `{}` is also a name of the compiled program's runtime; choose another";
const uint8_t gm_sdtjbut83s1a1[21] = "cannot convert from ";
const uint8_t gm_sdtpg69jtnl30[30] = "this condition is always true";
const uint8_t gm_se086kcoth5un[17] = "const void *f{};";
const uint8_t gm_se0a26478itki[7] = "pat-ok";
const uint8_t gm_se0f2jka437t4[2] = "o";
const uint8_t gm_se10vcm09an0u[7] = "lc_arg";
const uint8_t gm_se13jtcddmk0l[3] = "*(";
const uint8_t gm_se2e37nl2hi6g[4] = "])(";
const uint8_t gm_se47039ecu2b8[10] = "(void) {\012";
const uint8_t gm_se4r520bkfair[18] = "unknown profile `";
const uint8_t gm_se7deics9bpc7[30] = "write `=>` and the expression";
const uint8_t gm_seegi1cuj806d[168] = "`{}` is an iterator, not a value: call it as the source of a `for` loop (`for x in {}(\342\200\246)`) or pass it to a function that runs it, such as `collect({}(\342\200\246))` (\302\24713.5)";
const uint8_t gm_segv6dkv6t4tr[7] = " < 0))";
const uint8_t gm_seiql9tkbkhim[52] = "this call never returns: its result type is `never`";
const uint8_t gm_sek0ue1rtvb2r[3] = ".l";
const uint8_t gm_semi8nh4n9n0n[24] = "unexpected end of input";
const uint8_t gm_seng063nd6hio[4] = "e{}";
const uint8_t gm_senose3qe4tvp[3] = ". ";
const uint8_t gm_seqndsmrihepc[10] = "parameter";
const uint8_t gm_sf1p9u1vovjso[5] = "gm_t";
const uint8_t gm_sf5btlbion46u[21] = "this LIR instruction";
const uint8_t gm_sf6ug774thos9[15] = "this changes `";
const uint8_t gm_sfaa1tvv8ddgg[16] = " is a directory";
const uint8_t gm_sfad5qbegckoi[28] = ":</p>\012<dl class=\"members\">\012";
const uint8_t gm_sfaklflcn39s4[11] = "offset-of ";
const uint8_t gm_sfbb5kv3rbn0v[29] = "(({})((({}){}) << {}) >> {})";
const uint8_t gm_sfd6isdlu0d13[21] = "major version number";
const uint8_t gm_sfjgnqafq5h3o[12] = "from_client";
const uint8_t gm_sfmuo5mc0dc9h[25] = "%{} = template {} pieces";
const uint8_t gm_sfoqp2c3ao1a0[9] = ".ptr, tl";
const uint8_t gm_sfpj3olkqtr66[5] = "i * ";
const uint8_t gm_sfrjcsmisriv1[3] = "to";
const uint8_t gm_sfu4f5iesu9cs[41] = "gm_trap(\"reached `@unreachable()`\", {});";
const uint8_t gm_sg015scedhpe8[23] = "(void)gm_safe_check_w(";
const uint8_t gm_sg0bl57kiha8j[27] = "`{}` has no operation `{}`";
const uint8_t gm_sg3kpa3h16no3[7] = "import";
const uint8_t gm_sg76ak1mdfo5i[11] = "find_loops";
const uint8_t gm_sg9vhq4ehlfsf[18] = "`{}` is recursive";
const uint8_t gm_sgfbh9novfe35[7] = "url = ";
const uint8_t gm_sgfva5dbm38o8[10] = "((struct ";
const uint8_t gm_sgjbtdkh228un[27] = ", NULL, cx->hctx, cx, {}{}";
const uint8_t gm_sgpgu8iag22ja[15] = "GM_LD({}, env)";
const uint8_t gm_sgpo1se8uggtq[18] = ") gm_trap_unwrap(";
const uint8_t gm_sgrap32255cto[47] = "this loop never runs: its condition is `false`";
const uint8_t gm_sgu334n5g1kog[16] = "self-assignment";
const uint8_t gm_sh0274v2fqhs4[18] = "package checkouts";
const uint8_t gm_sh364b0j6boh5[14] = "#invalidates(";
const uint8_t gm_sh3h2k0f6ktgl[13] = "the effect `";
const uint8_t gm_sh3r0ji6563do[127] = "dependency `{}` ({}) is not in gamma.lock or the lock is out of date; it cannot be resolved with --offline (run `gamma fetch`)";
const uint8_t gm_sh6h8rdicu443[23] = "compiler/check/call.gm";
const uint8_t gm_sh7ph1cn9hahk[14] = "prefer-or-and";
const uint8_t gm_sh9ju7u678u0l[28] = "`, so `break` needs a value";
const uint8_t gm_shanrrdljtv7g[4] = "//!";
const uint8_t gm_shauoqbc8hgsg[4] = "KiB";
const uint8_t gm_shc8a6qgqrqaf[42] = "unknown profile `{}` (known profiles: {})";
const uint8_t gm_shdaclsij4ptp[6] = "] != ";
const uint8_t gm_shgi3g6gdv99o[4] = "-Og";
const uint8_t gm_shj1t0cb4970k[27] = "` has no parameter named `";
const uint8_t gm_shmevjhqofrf3[94] = "this value is returned, but a deferred `free` frees it before the caller receives it (\302\24715.6)";
const uint8_t gm_shn9a2s1f1vl0[17] = "evok{} \077 {} : {}";
const uint8_t gm_shnpduonp99d0[12] = " & 1) == 0)";
const uint8_t gm_shquo2s3jci8a[42] = "this `if` has an empty body and no `else`";
const uint8_t gm_shsisdh16t023[28] = "cannot read the archive: {}";
const uint8_t gm_shvpku7ssg8d7[11] = "array-fill";
const uint8_t gm_si5knpkeaqca7[137] = "the import path `{}` leaves the directory of `{}`: after the first segment it may not contain empty, `..` or absolute components (\302\2473.2)";
const uint8_t gm_si68mvbt2sjam[19] = "; gm_unw.is_err = ";
const uint8_t gm_si7hg8a0jmhu5[3] = "cn";
const uint8_t gm_si7qrooamq5ei[26] = "` is a label, not a value";
const uint8_t gm_sidtn67sdk4e0[7] = "not in";
const uint8_t gm_sifqpftcv49j6[22] = ", &fl, sizeof fl); }\012";
const uint8_t gm_sig89vu0mvqtm[19] = "`: it is a keyword";
const uint8_t gm_siipob9mkm9hq[24] = " of a known type, not `";
const uint8_t gm_simh6hd7oitki[22] = " positional arguments";
const uint8_t gm_siopg3b55pic9[12] = ", (void *)(";
const uint8_t gm_sioup6jsbm84g[10] = " lint fix";
const uint8_t gm_siupt3h9siv5v[10] = "--format=";
const uint8_t gm_sius9pki5u4e3[5] = "name";
const uint8_t gm_siutkqu8g5ud8[9] = "optional";
const uint8_t gm_sivr8g8c8o0kq[13] = "(uint8_t)!{}";
const uint8_t gm_sj0kptrfbec99[3] = "/=";
const uint8_t gm_sj2if4k4r1jer[8] = "field `";
const uint8_t gm_sj53lcu5ne531[20] = "#define B (*gm_Bp)\012";
const uint8_t gm_sj6oj7rmit9sk[93] = "(((unsigned __int128)({}) > (unsigned __int128)UINTPTR_MAX) \077 UINTPTR_MAX : (uintptr_t)({}))";
const uint8_t gm_sj70rum4dd30i[18] = "min/max/clamp on ";
const uint8_t gm_sj7e2l95sfllk[48] = "extern {}uint8_t gm_g{}[] __asm__(GM_SYM({}));\012";
const uint8_t gm_sj90kfpommb4k[44] = "expected a value, found the effect set `{}`";
const uint8_t gm_sjef42qppvao3[5] = ") + ";
const uint8_t gm_sjfs8et3lk0l5[7] = "interp";
const uint8_t gm_sjg14535b6ovp[41] = "` is a git dependency; run `gamma fetch`";
const uint8_t gm_sjg5j2pikm3b3[6] = "! {}\012";
const uint8_t gm_sjhqrnq2lvjcm[35] = "cannot run the C compiler `{}`: {}";
const uint8_t gm_sjk2q3c614jh7[84] = "FmtSpec {{ fill: {}, align: {}, plus: {}, alt: {}, zero: {}, width: {}, precision: ";
const uint8_t gm_sjl83c3218sse[19] = "codeActionProvider";
const uint8_t gm_sjrrutdn3dhvh[3] = "(i";
const uint8_t gm_sjsaqpo8dvqo2[82] = "`{}` is declared by `std/collections/hash_map`: import it and write `hash_map.{}`";
const uint8_t gm_sjsojd1o1489e[34] = "; divide by a scalar on the right";
const uint8_t gm_sjvce3nh1tduh[149] = "cannot assign to `{}`: a name bound by a pattern is immutable (a copy of the matched part); to change it, copy it into a variable: `v := {}` (\302\2479.2)";
const uint8_t gm_sjviirpelj2et[26] = "expected a function with ";
const uint8_t gm_sk0aaujkmprtl[35] = "    {}();\012    {} r = GM_ZERO({});\012";
const uint8_t gm_sk0bf2ce2h62k[10] = "gm_bt_top";
const uint8_t gm_sk1gl0oknml68[18] = "` cannot be run: ";
const uint8_t gm_sk5d5fbcb3pir[10] = "`{}` = {}";
const uint8_t gm_sk698gp5chukg[10] = "Cover({})";
const uint8_t gm_sk754qkda90si[6] = "linux";
const uint8_t gm_sk7ckkvc4fg11[28] = "` has no meaning on vectors";
const uint8_t gm_skcto6psrjh96[28] = "to close the parameter list";
const uint8_t gm_skesaudrffe2q[55] = "<h2 id=\"contents\">Contents</h2>\012<ul class=\"contents\">\012";
const uint8_t gm_ski66jdm8e243[9] = "<h3 id=\"";
const uint8_t gm_skkn17ehnj0b2[24] = "if (gm_safe_ptr_tagged(";
const uint8_t gm_skkvljkq130ke[15] = "string literal";
const uint8_t gm_skmq6kit541c7[6] = "tag `";
const uint8_t gm_skof48dte1s1o[13] = "dependencies";
const uint8_t gm_skpepkrdit47b[11] = "atomic_and";
const uint8_t gm_skpghu6j8rgck[12] = "pat-or : {}";
const uint8_t gm_skr4l871ttakp[13] = "handler-ref ";
const uint8_t gm_sks3574vqkb67[9] = "HeapPart";
const uint8_t gm_sksh6i7obnq40[8] = "module ";
const uint8_t gm_skvfkb36fcm53[9] = "    if (";
const uint8_t gm_sl37uvr16qsu8[11] = "Bitreverse";
const uint8_t gm_sl4ilt8nbcp28[15] = " = aggregate (";
const uint8_t gm_sl6b5b3hf34sr[9] = ".ptr == ";
const uint8_t gm_sl6eotv49v54f[38] = "coverage: no code of the package ran\012";
const uint8_t gm_sl6km9um3tgfi[58] = "the variable `{}` is never assigned: declare it with `::`";
const uint8_t gm_sl7cl2p91o7b5[55] = "` cannot be matched with a struct pattern outside its ";
const uint8_t gm_sl88m8js9368j[39] = "unknown format `{}` (markdown or html)";
const uint8_t gm_sl923jgs8nvbg[15] = "write `try (x ";
const uint8_t gm_slad86501rp5c[19] = "kind = GM_K_STRUCT";
const uint8_t gm_slcena1cf99lj[24] = "((gm_sptr){(uintptr_t)&";
const uint8_t gm_sldikqa9i70sm[52] = "a spread argument cannot instantiate a generic type";
const uint8_t gm_sldjvqvpa1t8p[16] = " while parsing ";
const uint8_t gm_slfcjb9tfk917[27] = "unknown escape sequence `\\";
const uint8_t gm_slfn5huoi5r5n[12] = "gm_trap_pow";
const uint8_t gm_slhcce48j5v82[37] = "gm_safe_val_load_ptr({}, {}, {}, {})";
const uint8_t gm_slhm5kfb42dip[11] = "gm_pt{}_{}";
const uint8_t gm_sljor9gn53lam[13] = "cannot list ";
const uint8_t gm_slkubuckp49ih[12] = "thread_join";
const uint8_t gm_slnqcu8l15gll[12] = " = {.eff = ";
const uint8_t gm_slogp373o1rii[24] = "textDocument/completion";
const uint8_t gm_slqgeomhftr16[15] = "#global {}: {}";
const uint8_t gm_sltau19rt9o73[8] = "raw-str";
const uint8_t gm_slv0l3penlcbn[59] = "gm_bt B = {{ gm_bt_top, {}, NULL, 0, 0 }}; gm_bt_top = &B;";
const uint8_t gm_slv9mko23s9sn[33] = "unexpected character {} after {}";
const uint8_t gm_sm337p11h7spc[8] = "^const ";
const uint8_t gm_sm3o0uerjumpm[4] = "min";
const uint8_t gm_sm3sqa0e3amks[9] = "switch (";
const uint8_t gm_sm9funvq1222p[44] = "`[_]` is allowed only in array constructors";
const uint8_t gm_sm9s18g031hkb[13] = "remove `try`";
const uint8_t gm_smc2kdmn5qjql[113] = "this performs the effect `{}`, but {} {}: instantiations with different arguments are different effects (\302\24712.3)";
const uint8_t gm_smd81jcp0bga9[19] = "*(volatile {} *){}";
const uint8_t gm_smgbv7stmnf3g[5] = "cstr";
const uint8_t gm_smh12ad93nju6[45] = "` is constructed by naming each variant of `";
const uint8_t gm_smjdj58df6igl[8] = "<error>";
const uint8_t gm_sml1jlm4abpm3[24] = "compiler/fmt/command.gm";
const uint8_t gm_smpmtloh1fun3[36] = "`: it is the name of a builtin type";
const uint8_t gm_smr39cplkqb3n[51] = "cannot rename `{}`: it is part of the core library";
const uint8_t gm_smrba58613c3b[17] = "(GM_LD(void *, &";
const uint8_t gm_smsc5gshqt6cd[20] = " from dependencies\012";
const uint8_t gm_smsthechmbv21[17] = "gm_safe_view {};";
const uint8_t gm_smu4nr5vl9nmm[39] = "{} = (size_t)__builtin_popcountll({});";
const uint8_t gm_sn1h26ucppu4i[110] = "a slice of a temporary array is read-only; to pass the array for mutation, put it in a variable first (\302\2477.2)";
const uint8_t gm_sn2furlv6e7jl[4] = "run";
const uint8_t gm_sn4hcdaicdk2n[319] = "`; they have `reduce_sum`, `reduce_min`, `reduce_max`, `min`, `max`, `abs`, `sqrt`, `to`, `trunc`, `wrap`, `round`, `floor`, `ceil`, `sat`, `shuffle`, `swizzle`, `store` and the comparisons `lanes_eq`, `lanes_ne`, `lanes_lt`, `lanes_le`, `lanes_gt` and `lanes_ge`, and masks `all`, `any`, `count` and `select` (\302\24721.3)";
const uint8_t gm_sn5f6h6alcm9q[12] = "operation `";
const uint8_t gm_sn5ntorhqodmg[39] = "the `path` of dependency `{}` is empty";
const uint8_t gm_sn5sjb95plsev[27] = "typedef struct { _Alignas(";
const uint8_t gm_snas2pfnujj1i[15] = "intrinsic-decl";
const uint8_t gm_snbprui8n4trp[17] = "__main_argc_argv";
const uint8_t gm_snf9ak4s55usv[18] = "cannot copy into ";
const uint8_t gm_snh0sl2cdagdn[13] = "attribute `#";
const uint8_t gm_snoj0t5lf2lht[4] = "Num";
const uint8_t gm_snqbh8eqcn135[17] = " >= (uintptr_t)(";
const uint8_t gm_snqvo5bgc2fch[8] = "package";
const uint8_t gm_sntcuckn2krlt[72] = "{{ uint8_t a[{}], x[{}], r[{}]; memcpy(a, &{}, {}); memcpy(x, &{}, {});";
const uint8_t gm_snti96ut68ga4[120] = "`{}` is a constant, but a bare name in a pattern always binds a new name; compare with a guard instead (`x if x is {}`)";
const uint8_t gm_snuinkttlbd28[14] = "{} values are";
const uint8_t gm_snvldulppvqal[23] = "    static gm_node amb";
const uint8_t gm_snvqfpv571j0h[32] = "the local {} `{}` is never used";
const uint8_t gm_so1jvf7g8en80[26] = "` have different types: `";
const uint8_t gm_so3oq96gr0k5r[10] = "FsMakeDir";
const uint8_t gm_so52kt3fm9a5k[187] = ": it must be an integer, float, `bool` or simple enum type, an array, tuple or struct of those, a plain `#bits` struct, `string`, or a function pointer `^fn(\342\200\246)` or `\077^fn(\342\200\246)` (\302\24716.5)";
const uint8_t gm_so8fkrgrobcsk[9] = "FsRename";
const uint8_t gm_soa5tg48qb85s[22] = "compiler/cgen/lirc.gm";
const uint8_t gm_sobumja6poqii[13] = "gm_start(); ";
const uint8_t gm_sof8fp7utfghv[85] = "(\342\200\246)`; to write its address, give it a function pointer type first: `p: ^fn(\342\200\246) = ";
const uint8_t gm_soft3ordeghp1[17] = "` takes no value";
const uint8_t gm_soieg2e552k1j[31] = "{} s = ({}){} | ({})({} > 15);";
const uint8_t gm_solagrm41ggme[33] = "(uintptr_t)strlen((const char *)";
const uint8_t gm_som446v3b5hhj[176] = "gamma: a program for a freestanding target builds to an object file only, so the C sources and libraries of its packages are not linked in; link them with the object yourself\012";
const uint8_t gm_somhu4vltiil1[4] = "(*(";
const uint8_t gm_soo4rtckloi4d[13] = "Freestanding";
const uint8_t gm_sos40igebm3f3[68] = "`k.cancel()` is permitted only in the body of a `ctl` clause (\302\24714)";
const uint8_t gm_sovc43d45he5a[21] = "it is above U+10FFFF";
const uint8_t gm_sp0doh9njf7i3[27] = ";\012    gm_init_consts();\012}\012";
const uint8_t gm_sp0p0g46490o0[24] = "gamma: unknown option `";
const uint8_t gm_sp1cp5r33mer0[14] = "gm_safe_view ";
const uint8_t gm_sp3jmpmb6sldf[5] = "/tmp";
const uint8_t gm_sp6oikjubf9mg[7] = "len = ";
const uint8_t gm_sp8vnj37dd7ds[7] = "piece|";
const uint8_t gm_spbvs3aa34vln[15] = "check {} {} {}";
const uint8_t gm_spe8vb31u5qu0[5] = "tp{}";
const uint8_t gm_spg6s3e4lci26[10] = "push_down";
const uint8_t gm_spgt2nbblhu8j[9] = "element ";
const uint8_t gm_sph7b9vbs2blm[98] = "    gm_sview va = gm_safe_mem_view(gm_safe_val_load_ptr(a.p, a.c, a.c_len, 0), gm_safe_bytes(na, ";
const uint8_t gm_sphr6fu31dtrl[3] = "==";
const uint8_t gm_spic2fa42u00e[19] = "constant-condition";
const uint8_t gm_spiov306ab2eh[10] = ", true);\012";
const uint8_t gm_spkgb882eim6u[10] = "checkouts";
const uint8_t gm_spm6tgoorr19q[29] = "this array-to-slice coercion";
const uint8_t gm_spmp7ok3h3mlq[11] = "GAMMA_CORE";
const uint8_t gm_spn2ndrnbok71[34] = "deadlock: no task is ready to run";
const uint8_t gm_spncc9hduhmp8[33] = ", &fp, sizeof fp); memcpy(loc + ";
const uint8_t gm_sppif3gn94tbq[8] = "gm_fe{}";
const uint8_t gm_spqqkr6igks2d[28] = "the server is shutting down";
const uint8_t gm_sps94d2dd3g7k[44] = "internal error: control flow escaped `main`";
const uint8_t gm_sptjupp93c9n4[56] = "`.abs` needs signed integer or float elements, not `{}`";
const uint8_t gm_spv8m2lsihcg7[16] = "const gm_tmpl *";
const uint8_t gm_spv9v3qqhtvr3[12] = "F.ret = {};";
const uint8_t gm_sq0pl92g4hdc6[47] = "{} {}; bool {} = gm_mul_ovf_i128({}, {}, &{});";
const uint8_t gm_sq2cbiau3hhqs[11] = " suspended";
const uint8_t gm_sq44pip3d42v7[43] = "` freed or moved the memory it points into";
const uint8_t gm_sq77ose3aa457[24] = "    gm_thread_stack();\012";
const uint8_t gm_sq94cop5evc92[18] = "gamma-register-{}";
const uint8_t gm_sq9ir3ha51jdh[24] = " positional argument(s)";
const uint8_t gm_sqaek8776r3c5[9] = "variant ";
const uint8_t gm_sqefppq1so38u[21] = "gamma: cannot read `";
const uint8_t gm_sqf9pgeqvvbb4[77] = "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\012<title>";
const uint8_t gm_sqhkrul9t68sa[8] = "EnvArgs";
const uint8_t gm_sqhqlj2oc6h5k[20] = "(void) { if (!gm_gi";
const uint8_t gm_sqljkj8r253om[7] = "remove";
const uint8_t gm_sqofj6305nq58[8] = "machine";
const uint8_t gm_sqqajgod2bb4o[4] = "f64";
const uint8_t gm_sqr7bbkspoq6u[123] = "static _Noreturn void gm_trap_hook_call(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col) {{\012";
const uint8_t gm_sqtdrs7a8a9fj[5] = ".b, ";
const uint8_t gm_sqtomu4j7hl3d[6] = ") - (";
const uint8_t gm_sqtvhnbm32dvp[23] = "`; write it explicitly";
const uint8_t gm_squv0it4nn4a2[14] = "gm_nt_int_f64";
const uint8_t gm_sqv6e5e2cne7b[59] = "the results `{}` and `{}` differ and are not both pointers";
const uint8_t gm_sr26j6lp0gfqo[11] = ") != 0 && ";
const uint8_t gm_sr56mr8nmdqbt[5] = "; `\077";
const uint8_t gm_sr9uf1l734d81[12] = "atomic_load";
const uint8_t gm_srcf8l485c5uq[10] = "c-sources";
const uint8_t gm_sreuoji88hidq[131] = "`{}` is not a type of this module: a function is declared in the namespace of a type in the module that declares the type (\302\2477.10)";
const uint8_t gm_srgomhqckrjuc[10] = "c_passing";
const uint8_t gm_srji1enk20v8f[21] = "` (markdown or html)";
const uint8_t gm_srntlv7ksi1vk[16] = "unwrap-optional";
const uint8_t gm_srp5cji88najc[10] = " passed, ";
const uint8_t gm_srramd997nju1[39] = "`@asm` takes positional arguments only";
const uint8_t gm_srs49bamrcusb[22] = "the date is not valid";
const uint8_t gm_srthtvs2627tn[29] = "`@{}` is not defined on `{}`";
const uint8_t gm_sruq3cf9ro3q2[66] = "the template has {}, so this spread must have {} values, not `{}`";
const uint8_t gm_srvgp776ipjtg[30] = "cannot call a value of type `";
const uint8_t gm_ss2mr550eav86[14] = "` is of type ";
const uint8_t gm_ss308e7joejdo[13] = "ThreadDetach";
const uint8_t gm_ss4tls6jr9q3m[10] = "profile `";
const uint8_t gm_ss65l437bk9mh[74] = "a tuple has no names: write the anonymous struct `struct { \342\200\246 }` (\302\2475.9)";
const uint8_t gm_ss88mk7b1rh87[18] = "converting from `";
const uint8_t gm_ssao50s66pj11[8] = "gm_xr{}";
const uint8_t gm_sscsdlec4a8vt[18] = "    gm_with_end(&";
const uint8_t gm_ssm0uv26768l3[27] = "gm_safe_sys_begin({}, {});";
const uint8_t gm_ssnn9u3skptri[75] = "a shift takes a math vector on the left and one scalar amount on the right";
const uint8_t gm_sso5146mra52j[18] = "GAMMA_KEEP_CHECKS";
const uint8_t gm_ssqmgnf1snsdj[8] = "type-is";
const uint8_t gm_ssr3n7oenqiui[13] = "parse_number";
const uint8_t gm_ssrq4cnmtqbuh[83] = "</h1>\012<table>\012<thead><tr><th>Module</th><th>Description</th></tr></thead>\012<tbody>\012";
const uint8_t gm_st1pc9bsku00q[9] = "PtrToPtr";
const uint8_t gm_st3rinvb6uq73[35] = "    gm_safe_init_aux_table(gm_ta, ";
const uint8_t gm_st3sn3mge9rtp[39] = "    {}({});\012    gm_safe_leave(gm_en);\012";
const uint8_t gm_st4bliqvgaqre[127] = "a function with a calling convention other than C must have effects at most `{Sys}`: it cannot take hidden parameters (\302\24719.2)";
const uint8_t gm_st68urebqr4l9[8] = "`: the ";
const uint8_t gm_st92e02eptd2q[50] = "the left side of a binding is a name or a pattern";
const uint8_t gm_ste2c9ch6037f[10] = "uint8_t f";
const uint8_t gm_stgav1sk1eq6u[59] = "`, so a method of that name could never be called (\302\2477.10)";
const uint8_t gm_stghmvb237pbc[68] = ", 0, (gm_sptr){(uintptr_t)fd, ch});\012        GM_ST(uintptr_t, a.b + ";
const uint8_t gm_stjei6jfiba56[5] = "fuel";
const uint8_t gm_stomts41b7rc3[5] = ") - ";
const uint8_t gm_stuafrcojsc0h[249] = "pub Os :: enum { Linux, MacOS, Windows, FreeBSD, Wasi, Freestanding }\012pub Arch :: enum { X86_64, Aarch64, Arm, Riscv32, Riscv64, S390x, Wasm32, Other }\012pub Endian :: enum { Little, Big }\012pub Mode :: enum { Debug, Checked, Safe, Fast }\012pub os :: Os.";
const uint8_t gm_su3j467gt9vk3[14] = "gm_alloc_tag(";
const uint8_t gm_su3sef888krmb[22] = "stale-element-pointer";
const uint8_t gm_sua4hqf3te7mn[15] = "[All modules](";
const uint8_t gm_subooh4o3q12i[12] = "%{} = {} {}";
const uint8_t gm_sueq72i41nnke[33] = " = (size_t)__builtin_popcountll(";
const uint8_t gm_suh0878eve8t9[10] = "soa_alloc";
const uint8_t gm_suk4smocgp7ip[54] = "static const gm_tmpl {} = {{{}u, {}_p, {}_i, {}_s}};\012";
const uint8_t gm_suki713bapaoe[7] = "{} are";
const uint8_t gm_sukitf61448ms[14] = "__asm__({});\012";
const uint8_t gm_sup67cuqst8bs[8] = "__riscv";
const uint8_t gm_sus2pjl36h2nd[10] = "alloc_tag";
const uint8_t gm_suskhmu5llblc[67] = "`{}` is made by slicing an array or by `.make(n)`, not constructed";
const uint8_t gm_sv1m05cs5u8tg[5] = "spec";
const uint8_t gm_sv44h36stbh8s[7] = "` here";
const uint8_t gm_sv9p44pp2n1jk[10] = "clock_now";
const uint8_t gm_svae78ln902d9[116] = "expected a closing run of exactly {} backtick(s) on this line; for text of several lines, start each line with `\\\\`";
const uint8_t gm_sveg1mb15s1b2[18] = "` must be a table";
const uint8_t gm_svfcida1o1pq3[7] = " && vs";
const uint8_t gm_svhrunnoq17se[51] = "`k.cancel()` cannot appear in a deferred statement";
const uint8_t gm_svkleo8hhv87n[4] = "*|=";
const uint8_t gm_svn94halp7d1n[22] = "lib/std/toml/parse.gm";
const uint8_t gm_svqimbi3brgsl[16] = "installing-with";
const uint8_t gm_svu9pa07vreqt[14] = "no space left";
void *const gm_hd8ateehvhnf[] = {(void *)gm_dt8ateehvhnf_0, (void *)gm_dt8ateehvhnf_1, (void *)gm_dt8ateehvhnf_2, (void *)gm_dt8ateehvhnf_3, (void *)gm_dt8ateehvhnf_4, (void *)gm_dt8ateehvhnf_5, (void *)gm_dt8ateehvhnf_6, (void *)gm_dt8ateehvhnf_7, (void *)gm_dt8ateehvhnf_8, (void *)gm_dt8ateehvhnf_9, (void *)gm_dt8ateehvhnf_10, (void *)gm_dt8ateehvhnf_11, (void *)gm_dt8ateehvhnf_12, (void *)gm_dt8ateehvhnf_13, (void *)gm_dt8ateehvhnf_14, (void *)gm_dt8ateehvhnf_15, (void *)gm_dt8ateehvhnf_16, (void *)gm_dt8ateehvhnf_17, (void *)gm_dt8ateehvhnf_18, (void *)gm_dt8ateehvhnf_19, (void *)gm_dt8ateehvhnf_20, (void *)gm_dt8ateehvhnf_21};
void *const gm_hdjacf2443bu_sso7d0d[] = {(void *)gm_dtjacf2443bu_sso7d0d_0, (void *)gm_dtjacf2443bu_sso7d0d_1};
void *const gm_hl0rnfda8el8[] = {(void *)gm_f_for_body_vk8f3f9};
void *const gm_hl7q7uc0de81_sso7d0d[] = {(void *)gm_f_for_body_je36lnm_sso7d0d};
void *const gm_hla29ksgbbgu_sso7d0d[] = {(void *)gm_f_for_body_rb4acgi_sso7d0d};
void *const gm_hll6l7iv8cq2_sso7d0d[] = {(void *)gm_f_for_body_ul435is_sso7d0d};
void *const gm_hlploe5j6mbv[] = {(void *)gm_f_for_body_uc3ct2k};
void *const gm_hltgqqtdsnos[] = {(void *)gm_f_for_body_bufvhtk};
