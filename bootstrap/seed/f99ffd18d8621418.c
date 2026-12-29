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
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; } gm_tkpb4kplftgaa;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
_Static_assert(sizeof(gm_cs2lqoac0a5ng4) == 16 && _Alignof(gm_cs2lqoac0a5ng4) == 8 && offsetof(gm_cs2lqoac0a5ng4, f0) == 0 && offsetof(gm_cs2lqoac0a5ng4, f1) == 4 && offsetof(gm_cs2lqoac0a5ng4, f2) == 8, "layout of `IntInfo`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tj2m9dbh1ekv6 f0; uint8_t f1; uint8_t pe[3]; } gm_t46lmulm8gaj3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; uint64_t f2; } gm_tismvprs8r13f;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tkpb4kplftgaa) == 24 && _Alignof(gm_tkpb4kplftgaa) == 8 && offsetof(gm_tkpb4kplftgaa, f0) == 0 && offsetof(gm_tkpb4kplftgaa, f1) == 8 && offsetof(gm_tkpb4kplftgaa, f2) == 16, "layout of `(u64, u64, u64)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t88rcucg1b7uk a[1]; } gm_tnqk2qt7j42o9;
typedef struct { gm_tuglhjjmj2g58 f0; uint8_t f1; uint8_t pe[7]; } gm_tqcc6dmlne11b;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_tj2m9dbh1ekv6 a[1]; } gm_ttvh2ti8um72o;
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t46lmulm8gaj3) == 12 && _Alignof(gm_t46lmulm8gaj3) == 4 && offsetof(gm_t46lmulm8gaj3, f0) == 0 && offsetof(gm_t46lmulm8gaj3, f1) == 8, "layout of `?IntSuffix`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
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
_Static_assert(sizeof(gm_tnqk2qt7j42o9) == 4 && _Alignof(gm_tnqk2qt7j42o9) == 4 && offsetof(gm_tnqk2qt7j42o9, a) == 0, "layout of `[1]Ty`");
_Static_assert(sizeof(gm_tqcc6dmlne11b) == 24 && _Alignof(gm_tqcc6dmlne11b) == 8 && offsetof(gm_tqcc6dmlne11b, f0) == 0 && offsetof(gm_tqcc6dmlne11b, f1) == 16, "layout of `?IntInfo`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ttvh2ti8um72o) == 8 && _Alignof(gm_ttvh2ti8um72o) == 4 && offsetof(gm_ttvh2ti8um72o, a) == 0, "layout of `[1]Val`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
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
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_dist_of_iafd5dc {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_each_lane_t007dc0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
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
struct gm_fr_fn_2ofimib {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_6abqp25 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_7bi9nr5 {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_84to1gc {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_cua61rt {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_gcjmoi6 {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_jh7nc06 {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_noce765 {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_ps03ud6 {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_r7b36nr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_of_3jjrs0s {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_lane_at_8ocbjeu {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_lane_binary_khdetkm {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_lane_unary_3tbpc26 {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_lanes_of_g09btv8 {
    gm_frame h;
    gm_tismvprs8r13f ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_make_lanes_nvcdpmd {
    gm_frame h;
    void * l0; /* b */
    gm_closure l2; /* f */
    gm_tismvprs8r13f l3; /* l */
    uint32_t l4; /* res */
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_mask_op_jsk34hg {
    gm_frame h;
    uint32_t l10; /* acc */
    gm_tj2m9dbh1ekv6 ret;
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
struct gm_fr_one_muppb3k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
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
struct gm_fr_scalar_at_ueuf00j {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_size_of_na7dscb {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_slot_bytes_lhh2p0m {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_temp_slot_3guqtdo {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_vector_binary_r8736l2 {
    gm_frame h;
    void * l0; /* b */
    gm_tl874t2atnlh3 l1; /* span */
    gm_ts6oqppjh0ba3 l3; /* op */
    gm_tismvprs8r13f l7; /* l */
    uint32_t l8; /* xa */
    gm_tuglhjjmj2g58 l9; /* n */
    uint32_t l12; /* by */
    uint32_t l22; /* ya */
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_vector_builtin_a4muisf {
    gm_frame h;
    void * l0; /* b */
    gm_tl874t2atnlh3 l1; /* span */
    gm_t15hmfia7l7vj l3; /* op */
    gm_tismvprs8r13f l9; /* l */
    uint32_t l10; /* a */
    uint32_t l12; /* ba */
    uint32_t l15; /* acc */
    gm_tismvprs8r13f l16; /* to */
    uint32_t l17; /* ca */
    gm_tismvprs8r13f l18; /* to */
    gm_t15hmfia7l7vj l20; /* scalar_op */
    uint32_t l21; /* res */
    gm_tismvprs8r13f l32; /* il */
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_vector_unary_nenbgdp {
    gm_frame h;
    void * l0; /* b */
    gm_tl874t2atnlh3 l1; /* span */
    gm_t9qkh0rsooc8d l3; /* op */
    gm_tismvprs8r13f l5; /* l */
    uint32_t l6; /* a */
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_with_caps_qi9kdrv {
    gm_frame h;
    uint64_t ret;
};
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_builtin_vals_1nn8i22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) uint32_t gm_f_choose_sjtkeck(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_t9qkh0rsooc8d a4);
__attribute__((aligned(4))) uint32_t gm_f_choose_sjtkeck_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_t9qkh0rsooc8d a4);
__attribute__((aligned(4))) uint32_t gm_f_choose_sjtkeck_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_t9qkh0rsooc8d a4);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_mem_bs0tmiu(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_mem_bs0tmiu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_mem_bs0tmiu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_count_loop_ine1hnr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_count_loop_ine1hnr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_count_loop_ine1hnr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_closure a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_each_lane_t007dc0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_each_lane_t007dc0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_each_lane_t007dc0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_closure a2);
__attribute__((aligned(4))) uint32_t gm_f_element_buvpt09(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_element_buvpt09_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_element_buvpt09_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
__attribute__((aligned(4))) uint32_t gm_f_equal_t2oo5et(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, gm_tj2m9dbh1ekv6 a3);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_float_binary_bq973ln(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_2ofimib(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_6abqp25(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_7bi9nr5(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_84to1gc(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_cua61rt(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_gcjmoi6(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_jh7nc06(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_noce765(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_ps03ud6(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_r7b36nr(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_int_binary_urhttr1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_tuglhjjmj2g58 a5, gm_tj2m9dbh1ekv6 a6, gm_tj2m9dbh1ekv6 a7);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_binary_khdetkm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5);
__attribute__((aligned(4))) gm_t15hmfia7l7vj gm_f_lane_scalar_hgnqjfe(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_unary_3tbpc26(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) void gm_f_lanes_of_g09btv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lanes_of_g09btv8_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lanes_of_g09btv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_least_osiv2mi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, gm_tj2m9dbh1ekv6 a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_lanes_nvcdpmd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_closure a2);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_lanes_nvcdpmd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_closure a2);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_lanes_nvcdpmd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_closure a2);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_mask_op_jsk34hg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_mask_op_jsk34hg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_mask_op_jsk34hg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4);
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
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_one_muppb3k(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_optional_g1addmj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_optional_g1addmj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_optional_g1addmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) uint32_t gm_f_ordered_a3lh63c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, gm_tj2m9dbh1ekv6 a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_pick_2cjrmre(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_tj2m9dbh1ekv6 a3, gm_tj2m9dbh1ekv6 a4);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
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
__attribute__((aligned(4))) uint32_t gm_f_scalar_10ogslm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_scalar_at_ueuf00j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_scalar_at_ueuf00j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_scalar_at_ueuf00j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_shift_op_ojm1nku(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_tuglhjjmj2g58 a5, gm_tj2m9dbh1ekv6 a6, uint32_t a7);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) uint32_t gm_f_site_v0r04cv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint32_t a4);
__attribute__((aligned(4))) uint32_t gm_f_site_v0r04cv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint32_t a4);
__attribute__((aligned(4))) uint32_t gm_f_site_v0r04cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint32_t a4);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tcc1rq4n1avb2 gm_f_slice_parts_ntsi2ol(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
__attribute__((aligned(4))) gm_tcc1rq4n1avb2 gm_f_slice_parts_ntsi2ol_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
__attribute__((aligned(4))) gm_tcc1rq4n1avb2 gm_f_slice_parts_ntsi2ol_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_store_at_eiiu6iu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_tj2m9dbh1ekv6 a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_store_at_eiiu6iu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_tj2m9dbh1ekv6 a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_store_at_eiiu6iu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_tj2m9dbh1ekv6 a3, uint64_t a4);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_unary_val_bct2qdo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unsigned_uadkmut(uint64_t a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_value_at_22le8av(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_value_at_22le8av_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_value_at_22le8av_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_binary_r8736l2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_binary_r8736l2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_binary_r8736l2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_builtin_a4muisf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_builtin_a4muisf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_builtin_a4muisf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_unary_nenbgdp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_unary_nenbgdp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_unary_nenbgdp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4);
inline __attribute__((aligned(4))) uint64_t gm_f_with_caps_qi9kdrv(void * a0, uint64_t a1);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_7[1] __attribute__((aligned(1)));
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcb9ccvcdlp6nm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcj2p0e46c0b51[];
extern const char gm_srclihpvinlr4pp[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_84to1gc(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_84to1gc F;
    GM_STACK_CHECK_SHALLOW(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_mask_op_jsk34hg *)((&F.h)->up))->l10));
    gm_tj2m9dbh1ekv6 t3;
    GM_ST(uint8_t, (uint8_t *)&t3 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t3 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 4), t2);
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_lane_at_8ocbjeu F;
    void * gm_l0; /* b */
    void * gm_l1; /* l */
    uint32_t gm_l2; /* a */
    uint32_t gm_l3; /* k */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t3) + 8));
    void * t5 = gm_l0;
    uint32_t t6 = gm_l2;
    uint32_t t7 = gm_l3;
    void * t8 = gm_l1;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 16));
    uint32_t t10 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t5, t6, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t11 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t2, t4, t10, ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_lane_at_8ocbjeu F;
    void * gm_l0; /* b */
    void * gm_l1; /* l */
    uint32_t gm_l2; /* a */
    uint32_t gm_l3; /* k */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t3) + 8));
    void * t5 = gm_l0;
    uint32_t t6 = gm_l2;
    uint32_t t7 = gm_l3;
    void * t8 = gm_l1;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 16));
    uint32_t t10 = gm_f_element_buvpt09_s8bq5vr((void *)NULL, cx, NULL, t5, t6, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t11 = gm_f_value_at_22le8av_s8bq5vr((void *)NULL, cx, NULL, t2, t4, t10, ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_lane_at_8ocbjeu F;
    void * gm_l0; /* b */
    void * gm_l1; /* l */
    uint32_t gm_l2; /* a */
    uint32_t gm_l3; /* k */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t3) + 8));
    void * t5 = gm_l0;
    uint32_t t6 = gm_l2;
    uint32_t t7 = gm_l3;
    void * t8 = gm_l1;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 16));
    uint32_t t10 = gm_f_element_buvpt09_sso7d0d((void *)NULL, cx, NULL, t5, t6, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t11 = gm_f_value_at_22le8av_sso7d0d((void *)NULL, cx, NULL, t2, t4, t10, ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) uint32_t gm_f_scalar_at_ueuf00j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1) {
    struct gm_fr_scalar_at_ueuf00j F;
    void * gm_l0; /* b */
    gm_tj2m9dbh1ekv6 gm_l1; /* v */
    uint32_t gm_l2; /* a */
    GM_STACK_CHECK(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)2ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l2 = t6;
            uint32_t t7 = gm_l2;
            gm_l3 = t7;
            goto gm_lb1;
        }
gm_lb2:;
        void * t8 = gm_l0;
        uint32_t t9 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t8, ((int64_t)8LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t9;
    }
gm_lb1:;
    uint32_t t10 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_scalar_at_ueuf00j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1) {
    struct gm_fr_scalar_at_ueuf00j F;
    void * gm_l0; /* b */
    gm_tj2m9dbh1ekv6 gm_l1; /* v */
    uint32_t gm_l2; /* a */
    GM_STACK_CHECK(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)2ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l2 = t6;
            uint32_t t7 = gm_l2;
            gm_l3 = t7;
            goto gm_lb1;
        }
gm_lb2:;
        void * t8 = gm_l0;
        uint32_t t9 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t8, ((int64_t)8LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t9;
    }
gm_lb1:;
    uint32_t t10 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_scalar_at_ueuf00j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1) {
    struct gm_fr_scalar_at_ueuf00j F;
    void * gm_l0; /* b */
    gm_tj2m9dbh1ekv6 gm_l1; /* v */
    uint32_t gm_l2; /* a */
    GM_STACK_CHECK(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)2ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l2 = t6;
            uint32_t t7 = gm_l2;
            gm_l3 = t7;
            goto gm_lb1;
        }
gm_lb2:;
        void * t8 = gm_l0;
        uint32_t t9 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t8, ((int64_t)8LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t9;
    }
gm_lb1:;
    uint32_t t10 = gm_l3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_f_list_uvfu1k1_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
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
    gm_b0_1 t8 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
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
    gm_b0_1 t8 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_each_lane_t007dc0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_closure a2) {
    struct gm_fr_each_lane_t007dc0 F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* n */
    gm_closure gm_l2; /* f */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    GM_STACK_CHECK(&F, 266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t7 = gm_l1;
    uint8_t t8 = (t7 > ((uint64_t)16ULL));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = gm_l0;
        uint64_t t11 = gm_l1;
        if (!((uint64_t)(t11) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 21, 50);
        int64_t t12 = (int64_t)t11;
        uint32_t t13 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t10, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t14 = gm_l2;
        gm_b0_1 t15 = gm_f_count_loop_ine1hnr((void *)NULL, cx, NULL, t9, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t16 = gm_l1;
    gm_l3 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint64_t t18 = gm_l3;
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t20 = gm_l4;
                        gm_l5 = t20;
                        gm_closure t21 = gm_l2;
                        void * t22 = gm_l0;
                        uint64_t t23 = gm_l5;
                        if (!((uint64_t)(t23) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 22, 29);
                        int64_t t24 = (int64_t)t23;
                        uint32_t t25 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t22, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_closure t26 = t21;
                        gm_node *ccx27 = t26.cx;
                        gm_node cn28; { gm_node *f = gm_find(cx, 587034433); if (f) { cn28 = *f; cn28.next = ccx27; ccx27 = &cn28; } }
                        void * t29 = t26.code;
                        gm_b0_1 t30;
                        if (GM_PTR_TAGGED(t29)) {
                            ((void (*)(uint32_t))GM_PTR_UNTAG(t29))(t25);
                        } else {
                            t30 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t29)(t26.env, ccx27, NULL, t25);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 22, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l4;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t32;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_each_lane_t007dc0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_closure a2) {
    struct gm_fr_each_lane_t007dc0 F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* n */
    gm_closure gm_l2; /* f */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    GM_STACK_CHECK(&F, 266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t7 = gm_l1;
    uint8_t t8 = (t7 > ((uint64_t)16ULL));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = gm_l0;
        uint64_t t11 = gm_l1;
        if (!((uint64_t)(t11) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 21, 50);
        int64_t t12 = (int64_t)t11;
        uint32_t t13 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t10, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t14 = gm_l2;
        gm_b0_1 t15 = gm_f_count_loop_ine1hnr_s8bq5vr((void *)NULL, cx, NULL, t9, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t16 = gm_l1;
    gm_l3 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint64_t t18 = gm_l3;
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t20 = gm_l4;
                        gm_l5 = t20;
                        gm_closure t21 = gm_l2;
                        void * t22 = gm_l0;
                        uint64_t t23 = gm_l5;
                        if (!((uint64_t)(t23) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 22, 29);
                        int64_t t24 = (int64_t)t23;
                        uint32_t t25 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t22, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_closure t26 = t21;
                        gm_node *ccx27 = t26.cx;
                        gm_node cn28; { gm_node *f = gm_find(cx, 587034433); if (f) { cn28 = *f; cn28.next = ccx27; ccx27 = &cn28; } }
                        void * t29 = t26.code;
                        gm_b0_1 t30;
                        if (GM_PTR_TAGGED(t29)) {
                            ((void (*)(uint32_t))GM_PTR_UNTAG(t29))(t25);
                        } else {
                            t30 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t29)(t26.env, ccx27, NULL, t25);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 22, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l4;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t32;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_each_lane_t007dc0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_closure a2) {
    struct gm_fr_each_lane_t007dc0 F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* n */
    gm_closure gm_l2; /* f */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    GM_STACK_CHECK(&F, 266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t7 = gm_l1;
    uint8_t t8 = (t7 > ((uint64_t)16ULL));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = gm_l0;
        uint64_t t11 = gm_l1;
        if (!((uint64_t)(t11) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 21, 50);
        int64_t t12 = (int64_t)t11;
        uint32_t t13 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t10, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t14 = gm_l2;
        gm_b0_1 t15 = gm_f_count_loop_ine1hnr_sso7d0d((void *)NULL, cx, NULL, t9, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t16 = gm_l1;
    gm_l3 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint64_t t18 = gm_l3;
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t20 = gm_l4;
                        gm_l5 = t20;
                        gm_closure t21 = gm_l2;
                        void * t22 = gm_l0;
                        uint64_t t23 = gm_l5;
                        if (!((uint64_t)(t23) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 22, 29);
                        int64_t t24 = (int64_t)t23;
                        uint32_t t25 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t22, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_closure t26 = t21;
                        gm_node *ccx27 = t26.cx;
                        gm_node cn28; { gm_node *f = gm_find(cx, 587034433); if (f) { cn28 = *f; cn28.next = ccx27; ccx27 = &cn28; } }
                        void * t29 = t26.code;
                        gm_b0_1 t30;
                        if (GM_PTR_TAGGED(t29)) {
                            ((void (*)(uint32_t))GM_PTR_UNTAG(t29))(t25);
                        } else {
                            t30 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t29)(t26.env, ccx27, NULL, t25);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 22, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l4;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t32;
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_2ofimib(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_2ofimib F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l7) + 8));
    gm_ts6oqppjh0ba3 t5 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l3));
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l7) + 8));
    gm_tuglhjjmj2g58 t7 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l9));
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l0));
    void * t9 = (void *)((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l7);
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l8));
    uint32_t t11 = gm_l0;
    gm_tj2m9dbh1ekv6 t12 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t8, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l12));
    gm_tj2m9dbh1ekv6 t14 = gm_f_shift_op_ojm1nku((void *)NULL, cx, NULL, t2, t3, t4, t5, t6, t7, t12, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_6abqp25(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_6abqp25 F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_make_lanes_nvcdpmd *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_make_lanes_nvcdpmd *)((&F.h)->up))->l3) + 8));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_make_lanes_nvcdpmd *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_make_lanes_nvcdpmd *)((&F.h)->up))->l4));
    uint32_t t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_make_lanes_nvcdpmd *)((&F.h)->up))->l3) + 16));
    uint32_t t8 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t9 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_make_lanes_nvcdpmd *)((&F.h)->up))->l2));
    uint32_t t10 = gm_l0;
    gm_closure t11 = t9;
    gm_node *ccx12 = t11.cx;
    gm_node cn13; { gm_node *f = gm_find(cx, 587034433); if (f) { cn13 = *f; cn13.next = ccx12; ccx12 = &cn13; } }
    void * t14 = t11.code;
    gm_tj2m9dbh1ekv6 t15;
    if (GM_PTR_TAGGED(t14)) {
        t15 = ((gm_tj2m9dbh1ekv6 (*)(uint32_t))GM_PTR_UNTAG(t14))(t10);
    } else {
        t15 = ((gm_tj2m9dbh1ekv6 (*)(void *, gm_node *, gm_node *, uint32_t))t14)(t11.env, ccx12, NULL, t10);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t16 = gm_f_store_at_eiiu6iu((void *)NULL, cx, NULL, t2, t3, t8, t15, ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_7bi9nr5(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_7bi9nr5 F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 118u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l7) + 8));
    gm_ts6oqppjh0ba3 t5 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l3));
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l0));
    void * t7 = (void *)((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l7);
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l8));
    uint32_t t9 = gm_l0;
    gm_tj2m9dbh1ekv6 t10 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t6, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l0));
    void * t12 = (void *)((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l7);
    uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_binary_r8736l2 *)((&F.h)->up))->l22));
    uint32_t t14 = gm_l0;
    gm_tj2m9dbh1ekv6 t15 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t11, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t16 = gm_f_lane_binary_khdetkm((void *)NULL, cx, NULL, t2, t3, t4, t5, t10, t15);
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
extern __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_84to1gc(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_cua61rt(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_cua61rt F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 148u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l16) + 8));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t6 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l10));
    uint32_t t8 = gm_l0;
    gm_tj2m9dbh1ekv6 t9 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t5, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t10 = gm_f_scalar_10ogslm((void *)NULL, cx, NULL, t4, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t12 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l16);
    uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l12));
    uint32_t t14 = gm_l0;
    gm_tj2m9dbh1ekv6 t15 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t11, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t17 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l16);
    uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l17));
    uint32_t t19 = gm_l0;
    gm_tj2m9dbh1ekv6 t20 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t16, t17, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t21 = gm_f_pick_2cjrmre((void *)NULL, cx, NULL, t2, t3, t10, t15, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t21;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_gcjmoi6(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_gcjmoi6 F;
    uint32_t gm_l0; /* k */
    gm_tj2m9dbh1ekv6 gm_l1; /* x */
    gm_tj2m9dbh1ekv6 gm_l2; /* y */
    GM_STACK_CHECK(&F, 339u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l3;
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t10 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l10));
    uint32_t t12 = gm_l0;
    gm_tj2m9dbh1ekv6 t13 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t9, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t13;
    void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t15 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l12));
    uint32_t t17 = gm_l0;
    gm_tj2m9dbh1ekv6 t18 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t14, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t18;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)41ULL));
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
            gm_tj2m9dbh1ekv6 t23 = gm_l1;
            gm_tj2m9dbh1ekv6 t24 = gm_l2;
            uint32_t t25 = gm_f_equal_t2oo5et((void *)NULL, cx, NULL, t21, t22, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)42ULL));
            if (!t27) {
                goto gm_lb3;
            }
            void * t28 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
            void * t29 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
            gm_tj2m9dbh1ekv6 t31 = gm_l1;
            gm_tj2m9dbh1ekv6 t32 = gm_l2;
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)14ULL));
            uint32_t t34 = gm_f_equal_t2oo5et((void *)NULL, cx, NULL, t29, t30, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t35 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t28, t33, t34, ((int64_t)1LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t35;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)43ULL));
            if (!t37) {
                goto gm_lb4;
            }
            void * t38 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
            gm_tj2m9dbh1ekv6 t40 = gm_l1;
            gm_tj2m9dbh1ekv6 t41 = gm_l2;
            gm_ts6oqppjh0ba3 t42;
            GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)10ULL));
            uint32_t t43 = gm_f_ordered_a3lh63c((void *)NULL, cx, NULL, t38, t39, t42, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t43;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)44ULL));
            if (!t45) {
                goto gm_lb5;
            }
            void * t46 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
            gm_tj2m9dbh1ekv6 t48 = gm_l1;
            gm_tj2m9dbh1ekv6 t49 = gm_l2;
            gm_ts6oqppjh0ba3 t50;
            GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)11ULL));
            uint32_t t51 = gm_f_ordered_a3lh63c((void *)NULL, cx, NULL, t46, t47, t50, t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t51;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)45ULL));
            if (!t53) {
                goto gm_lb6;
            }
            void * t54 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
            gm_tj2m9dbh1ekv6 t56 = gm_l1;
            gm_tj2m9dbh1ekv6 t57 = gm_l2;
            gm_ts6oqppjh0ba3 t58;
            GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)12ULL));
            uint32_t t59 = gm_f_ordered_a3lh63c((void *)NULL, cx, NULL, t54, t55, t58, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t59;
            goto gm_lb1;
        }
gm_lb6:;
        {
            void * t60 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
            gm_tj2m9dbh1ekv6 t62 = gm_l1;
            gm_tj2m9dbh1ekv6 t63 = gm_l2;
            gm_ts6oqppjh0ba3 t64;
            GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)13ULL));
            uint32_t t65 = gm_f_ordered_a3lh63c((void *)NULL, cx, NULL, t60, t61, t64, t62, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t65;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 103, 16);
    }
gm_lb1:;
    uint32_t t66 = gm_l3;
    gm_tj2m9dbh1ekv6 t67;
    GM_ST(uint8_t, (uint8_t *)&t67 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t67 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t67 + 4), t66);
    F.ret = t67;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_jh7nc06(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_jh7nc06 F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
    gm_t15hmfia7l7vj t4 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)55ULL)));
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t8 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l10));
    uint32_t t10 = gm_l0;
    gm_t15hmfia7l7vj t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)55ULL));
    gm_tj2m9dbh1ekv6 t12 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t7, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t14 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l12));
    uint32_t t16 = gm_l0;
    gm_tj2m9dbh1ekv6 t17 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t13, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t18 = gm_f_least_osiv2mi((void *)NULL, cx, NULL, t2, t3, t6, t12, t17);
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_noce765(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_noce765 F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 85u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_unary_nenbgdp *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_unary_nenbgdp *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_unary_nenbgdp *)((&F.h)->up))->l5) + 8));
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&((struct gm_fr_vector_unary_nenbgdp *)((&F.h)->up))->l3));
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_unary_nenbgdp *)((&F.h)->up))->l0));
    void * t7 = (void *)((uint8_t *)&((struct gm_fr_vector_unary_nenbgdp *)((&F.h)->up))->l5);
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_unary_nenbgdp *)((&F.h)->up))->l6));
    uint32_t t9 = gm_l0;
    gm_tj2m9dbh1ekv6 t10 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t6, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t11 = gm_f_lane_unary_3tbpc26((void *)NULL, cx, NULL, t2, t3, t4, t5, t10);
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_ps03ud6(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_ps03ud6 F;
    uint32_t gm_l0; /* k */
    uint32_t gm_l1; /* i */
    uint32_t gm_l2; /* in_ */
    gm_tj2m9dbh1ekv6 gm_l3; /* x */
    GM_STACK_CHECK(&F, 271u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t4 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l32);
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l12));
    uint32_t t6 = gm_l0;
    gm_tj2m9dbh1ekv6 t7 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t3, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_scalar_10ogslm((void *)NULL, cx, NULL, t2, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t8;
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t10 = gm_l1;
    uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)6ULL));
    if (!((uint64_t)(t11) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 153, 43);
    int64_t t13 = (int64_t)t11;
    uint32_t t14 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t9, t12, t10, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t16 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l10));
    void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t20 = gm_l1;
    uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9));
    uint64_t x24 = t21;
    uint64_t r22 = (uint64_t)(x24 - ((uint64_t)1ULL)); bool o23 = r22 > x24;
    if (o23) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 154, 68);
    uint64_t t25 = r22;
    gm_t9qkh0rsooc8d t26;
    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)12ULL));
    if (!((uint64_t)(t25) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 154, 67);
    int64_t t27 = (int64_t)t25;
    uint32_t t28 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t19, t26, t20, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 16));
    uint32_t t30 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t17, t18, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t31 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t32 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t31, ((int64_t)0LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t33 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t15, t16, t30, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t33;
    void * t34 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t35 = gm_l2;
    void * t36 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    gm_tj2m9dbh1ekv6 t37 = gm_l3;
    uint32_t t38 = gm_f_scalar_10ogslm((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t39 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t40 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t39, ((int64_t)0LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
    uint32_t t42 = gm_f_choose_sjtkeck((void *)NULL, cx, NULL, t34, t35, t38, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t43;
    GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t43 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t42);
    F.ret = t43;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_r7b36nr(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_r7b36nr F;
    uint32_t gm_l0; /* k */
    gm_tj2m9dbh1ekv6 gm_l1; /* x */
    gm_tj2m9dbh1ekv6 gm_l2; /* y */
    GM_STACK_CHECK(&F, 267u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tj2m9dbh1ekv6 gm_l3;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l15));
    gm_tj2m9dbh1ekv6 t5 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t2, t3, t4, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t5;
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t7 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l10));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 16));
    uint32_t t11 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t12 = gm_l0;
    gm_tj2m9dbh1ekv6 t13 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t6, t7, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t13;
    void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
    uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l15));
    gm_t15hmfia7l7vj t17 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3));
    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&t17) + 0));
    uint8_t t19 = (uint8_t)((t18 == ((uint8_t)47ULL)));
    gm_t15hmfia7l7vj t20;
    GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t20 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)47ULL));
    if (t19) {
        void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
        gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
        gm_tj2m9dbh1ekv6 t25 = gm_l1;
        gm_tj2m9dbh1ekv6 t26 = gm_l2;
        gm_ts6oqppjh0ba3 t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 1), t24);
        gm_tj2m9dbh1ekv6 t28 = gm_f_lane_binary_khdetkm((void *)NULL, cx, NULL, t21, t22, t23, t27, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t28;
    } else {
        void * t29 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
        gm_t15hmfia7l7vj t31 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l3));
        uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t31) + 0));
        uint8_t t33 = (uint8_t)((t32 == ((uint8_t)48ULL)));
        gm_tj2m9dbh1ekv6 t34 = gm_l1;
        gm_tj2m9dbh1ekv6 t35 = gm_l2;
        gm_t15hmfia7l7vj t36;
        GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t36 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)48ULL));
        gm_tj2m9dbh1ekv6 t37 = gm_f_least_osiv2mi((void *)NULL, cx, NULL, t29, t30, t33, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t37;
    }
    gm_tj2m9dbh1ekv6 t38 = gm_l3;
    gm_b0_1 t39 = gm_f_store_at_eiiu6iu((void *)NULL, cx, NULL, t14, t15, t16, t38, ((uint64_t)0ULL));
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
extern __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
extern __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
extern __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_at_8ocbjeu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_binary_khdetkm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5) {
    struct gm_fr_lane_binary_khdetkm F;
    void * gm_l0; /* b */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    gm_tj2m9dbh1ekv6 gm_l5; /* y */
    gm_tuglhjjmj2g58 gm_l6; /* n */
    GM_STACK_CHECK(&F, 367u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l7;
    gm_tlehlk3mrhb8h gm_l8;
    gm_tqcc6dmlne11b gm_l9;
    {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((uint8_t *)t5));
        gm_t88rcucg1b7uk t7 = gm_l2;
        gm_f_kind_of_3jjrs0s((void *)&gm_l8, t6, GM_CONV(gm_csguankko4lmhd, t7));
    }
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)3ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l7 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 74, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l7;
    if (t10) {
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = gm_l2;
        gm_ts6oqppjh0ba3 t13 = gm_l3;
        void * t14 = gm_l0;
        gm_tj2m9dbh1ekv6 t15 = gm_l4;
        uint32_t t16 = gm_f_scalar_10ogslm((void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t17 = gm_l0;
        gm_tj2m9dbh1ekv6 t18 = gm_l5;
        uint32_t t19 = gm_f_scalar_10ogslm((void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t20 = gm_f_float_binary_bq973ln((void *)NULL, cx, NULL, t11, t12, t13, t16, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tj2m9dbh1ekv6 t21;
        GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t21 + 4), t20);
        F.ret = t21;
        goto gm_fret;
    }
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, ((uint8_t *)t22));
        gm_t88rcucg1b7uk t24 = gm_l2;
        gm_f_num_of_422e9hl((void *)&gm_l9, (void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
    if (t25) {
        gm_tuglhjjmj2g58 t26 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l9));
        gm_l6 = t26;
    } else {
        gm_tuglhjjmj2g58 t27;
        GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t27 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0));
        GM_ST(uint32_t, ((uint8_t *)&t27 + 4), ((uint32_t)8ULL));
        GM_ST(uint64_t, ((uint8_t *)&t27 + 8), ((uint64_t)1ULL));
        gm_l6 = t27;
    }
    void * t28 = gm_l0;
    gm_tl874t2atnlh3 t29 = gm_l1;
    gm_t88rcucg1b7uk t30 = gm_l2;
    gm_ts6oqppjh0ba3 t31 = gm_l3;
    gm_t88rcucg1b7uk t32 = gm_l2;
    gm_tuglhjjmj2g58 t33 = gm_l6;
    gm_tj2m9dbh1ekv6 t34 = gm_l4;
    gm_tj2m9dbh1ekv6 t35 = gm_l5;
    gm_tj2m9dbh1ekv6 t36 = gm_f_int_binary_urhttr1((void *)NULL, cx, NULL, t28, t29, t30, t31, t32, t33, t34, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lane_unary_3tbpc26(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4) {
    struct gm_fr_lane_unary_3tbpc26 F;
    void * gm_l0; /* b */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t9qkh0rsooc8d gm_l3; /* op */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tj2m9dbh1ekv6 gm_l5;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = gm_l2;
        gm_tlehlk3mrhb8h t5;
        gm_f_kind_of_3jjrs0s((void *)&t5, t3, GM_CONV(gm_csguankko4lmhd, t4));
        uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
        uint8_t t7 = (uint8_t)((t6 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t8;
        memset(&t8, 0, sizeof t8);
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)4ULL));
        if (t7) {
            void * t9 = gm_l0;
            void * t10 = gm_l0;
            gm_tj2m9dbh1ekv6 t11 = gm_l4;
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)14ULL));
            uint32_t t13 = gm_f_scalar_10ogslm((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t14 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t9, t12, t13, ((int64_t)1LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tj2m9dbh1ekv6 t15;
            GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t15 + 4), t14);
            gm_l5 = t15;
        } else {
            void * t16 = gm_l0;
            gm_tl874t2atnlh3 t17 = gm_l1;
            gm_t88rcucg1b7uk t18 = gm_l2;
            gm_t9qkh0rsooc8d t19 = gm_l3;
            gm_tj2m9dbh1ekv6 t20 = gm_l4;
            gm_tj2m9dbh1ekv6 t21 = gm_f_unary_val_bct2qdo((void *)NULL, cx, NULL, t16, t17, t18, t19, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t21;
        }
    }
    gm_tj2m9dbh1ekv6 t22 = gm_l5;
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
inline __attribute__((aligned(4))) void gm_f_lanes_of_g09btv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lanes_of_g09btv8 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_t88rcucg1b7uk gm_l3; /* lane */
    GM_STACK_CHECK(&F, 162u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tismvprs8r13f gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    {
        {
            {
                void * t4 = gm_l0;
                gm_t88rcucg1b7uk t5 = gm_l1;
                gm_f_kind_of_3jjrs0s((void *)&gm_l5, t4, GM_CONV(gm_csguankko4lmhd, t5));
            }
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)11ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t8;
            gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 8));
            gm_l3 = t9;
            {
                uint64_t t10 = gm_l2;
                gm_t88rcucg1b7uk t11 = gm_l3;
                void * t12 = gm_l0;
                gm_t88rcucg1b7uk t13 = gm_l3;
                uint64_t t14 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t12, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint32_t, (uint8_t *)&gm_l4 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&gm_l4 + 0), t10);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4 + 8), t11);
                GM_ST(uint64_t, ((uint8_t *)&gm_l4 + 16), t14);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 12, 44);
        gm_l4 = GM_ZERO(gm_tismvprs8r13f);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l4), 24);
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
inline __attribute__((aligned(4))) void gm_f_lanes_of_g09btv8_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lanes_of_g09btv8 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_t88rcucg1b7uk gm_l3; /* lane */
    GM_STACK_CHECK(&F, 162u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tismvprs8r13f gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    {
        {
            {
                void * t4 = gm_l0;
                gm_t88rcucg1b7uk t5 = gm_l1;
                gm_f_kind_of_3jjrs0s((void *)&gm_l5, t4, GM_CONV(gm_csguankko4lmhd, t5));
            }
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)11ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t8;
            gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 8));
            gm_l3 = t9;
            {
                uint64_t t10 = gm_l2;
                gm_t88rcucg1b7uk t11 = gm_l3;
                void * t12 = gm_l0;
                gm_t88rcucg1b7uk t13 = gm_l3;
                uint64_t t14 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t12, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint32_t, (uint8_t *)&gm_l4 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&gm_l4 + 0), t10);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4 + 8), t11);
                GM_ST(uint64_t, ((uint8_t *)&gm_l4 + 16), t14);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 12, 44);
        gm_l4 = GM_ZERO(gm_tismvprs8r13f);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l4), 24);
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
inline __attribute__((aligned(4))) void gm_f_lanes_of_g09btv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lanes_of_g09btv8 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_t88rcucg1b7uk gm_l3; /* lane */
    GM_STACK_CHECK(&F, 162u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tismvprs8r13f gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    {
        {
            {
                void * t4 = gm_l0;
                gm_t88rcucg1b7uk t5 = gm_l1;
                gm_f_kind_of_3jjrs0s((void *)&gm_l5, t4, GM_CONV(gm_csguankko4lmhd, t5));
            }
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)11ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t8;
            gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 8));
            gm_l3 = t9;
            {
                uint64_t t10 = gm_l2;
                gm_t88rcucg1b7uk t11 = gm_l3;
                void * t12 = gm_l0;
                gm_t88rcucg1b7uk t13 = gm_l3;
                uint64_t t14 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t12, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint32_t, (uint8_t *)&gm_l4 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&gm_l4 + 0), t10);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4 + 8), t11);
                GM_ST(uint64_t, ((uint8_t *)&gm_l4 + 16), t14);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 12, 44);
        gm_l4 = GM_ZERO(gm_tismvprs8r13f);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l4), 24);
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_lanes_nvcdpmd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_closure a2) {
    struct gm_fr_make_lanes_nvcdpmd F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tismvprs8r13f t5;
    gm_f_lanes_of_g09btv8((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t5;
    void * t6 = F.l0;
    gm_t88rcucg1b7uk t7 = gm_l1;
    uint32_t t8 = gm_f_temp_slot_3guqtdo((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t8;
    void * t9 = F.l0;
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&F.l3));
    gm_closure t11 = ((gm_closure){(void *)gm_f_fn_6abqp25, (void *)&F.h, cx});
    gm_b0_1 t12 = gm_f_each_lane_t007dc0((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = F.l4;
    gm_tj2m9dbh1ekv6 t14;
    GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_lanes_nvcdpmd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_closure a2) {
    struct gm_fr_make_lanes_nvcdpmd F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tismvprs8r13f t5;
    gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t5;
    void * t6 = F.l0;
    gm_t88rcucg1b7uk t7 = gm_l1;
    uint32_t t8 = gm_f_temp_slot_3guqtdo_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t8;
    void * t9 = F.l0;
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&F.l3));
    gm_closure t11 = ((gm_closure){(void *)gm_f_fn_6abqp25, (void *)&F.h, cx});
    gm_b0_1 t12 = gm_f_each_lane_t007dc0_s8bq5vr((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = F.l4;
    gm_tj2m9dbh1ekv6 t14;
    GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_lanes_nvcdpmd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_closure a2) {
    struct gm_fr_make_lanes_nvcdpmd F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tismvprs8r13f t5;
    gm_f_lanes_of_g09btv8_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t5;
    void * t6 = F.l0;
    gm_t88rcucg1b7uk t7 = gm_l1;
    uint32_t t8 = gm_f_temp_slot_3guqtdo_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t8;
    void * t9 = F.l0;
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&F.l3));
    gm_closure t11 = ((gm_closure){(void *)gm_f_fn_6abqp25, (void *)&F.h, cx});
    gm_b0_1 t12 = gm_f_each_lane_t007dc0_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = F.l4;
    gm_tj2m9dbh1ekv6 t14;
    GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_mask_op_jsk34hg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4) {
    struct gm_fr_mask_op_jsk34hg F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint64_t gm_l3; /* n */
    uint32_t gm_l4; /* a */
    uint64_t gm_l5; /* w */
    gm_t9qkh0rsooc8d gm_l6; /* mt */
    int64_t gm_l7; /* ones */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* j */
    uint64_t gm_l14; /* k */
    uint32_t gm_l15; /* x */
    uint32_t gm_l16; /* low */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* k */
    uint32_t gm_l20; /* x */
    GM_STACK_CHECK(&F, 982u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l21;
    gm_t9qkh0rsooc8d gm_l22;
    uint32_t gm_l23;
    uint64_t t25 = gm_l3;
    uint64_t t26 = (t25 < ((uint64_t)8ULL) ? t25 : ((uint64_t)8ULL));
    gm_l5 = t26;
    uint64_t t27 = gm_l5;
    gm_t9qkh0rsooc8d t28 = gm_f_unsigned_uadkmut(t27);
    gm_l6 = t28;
    gm_l7 = ((int64_t)0LL);
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t29 = gm_l5;
    gm_l8 = t29;
    {
        for (;;) {
            uint64_t t31 = gm_l9;
            uint64_t t32 = gm_l8;
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                {
                    {
                        int64_t t34 = gm_l7;
                        unsigned __int128 n35 = (unsigned __int128)((uint64_t)8ULL);
                        if (n35 >= 64) gm_trap_shift((uint64_t)n35, "i64", gm_srcj2p0e46c0b51, 179, 28);
                        int64_t r36 = (int64_t)((uint64_t)t34 << (int)n35);
                        bool o37 = (int64_t)(r36 >> (int)n35) != t34;
                        if (o37) gm_trap("integer overflow in `<<`", gm_srcj2p0e46c0b51, 179, 28);
                        int64_t t38 = r36;
                        int64_t t39 = (int64_t)(t38 | ((int64_t)1LL));
                        gm_l7 = t39;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 179, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l9;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t41;
        }
    }
gm_lb1:;
    F.l10 = ((uint32_t)4294967295ULL);
    gm_t15hmfia7l7vj t42 = gm_l2;
    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&t42) + 0));
    uint8_t t44 = (uint8_t)((t43 == ((uint8_t)53ULL)));
    gm_t15hmfia7l7vj t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t45 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)53ULL));
    if (t44) {
        void * t46 = gm_l0;
        uint64_t t47 = gm_l3;
        if (!((uint64_t)(t47) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 183, 21);
        int64_t t48 = (int64_t)t47;
        uint32_t t49 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t46, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t49;
        gm_l12 = ((uint64_t)0ULL);
        uint64_t t50 = gm_l3;
        uint64_t t51 = gm_l5;
        if (t51 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 184, 21);
        uint64_t t52 = (uint64_t)(t50 / t51);
        gm_l11 = t52;
        {
            for (;;) {
                uint64_t t54 = gm_l12;
                uint64_t t55 = gm_l11;
                uint8_t t56 = (t54 < t55);
                if (!t56) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t57 = gm_l12;
                            gm_l13 = t57;
                            uint64_t t58 = gm_l3;
                            uint64_t t59 = gm_l5;
                            if (t59 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t60 = (uint64_t)(t58 / t59);
                            uint64_t x63 = t60;
                            uint64_t r61 = (uint64_t)(x63 - ((uint64_t)1ULL)); bool o62 = r61 > x63;
                            if (o62) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t64 = r61;
                            uint64_t t65 = gm_l13;
                            uint64_t x68 = t64;
                            uint64_t r66 = (uint64_t)(x68 - t65); bool o67 = r66 > x68;
                            if (o67) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t69 = r66;
                            gm_l14 = t69;
                            void * t70 = gm_l0;
                            gm_t9qkh0rsooc8d t71 = gm_l6;
                            uint32_t t72 = gm_l4;
                            uint64_t t73 = gm_l14;
                            uint64_t t74 = gm_l5;
                            uint64_t r75; bool o76 = __builtin_mul_overflow(t73, t74, &r75);
                            if (o76) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 186, 35);
                            uint64_t t77 = r75;
                            uint32_t t78 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t70, t71, t72, t77);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_l15 = t78;
                            void * t79 = gm_l0;
                            void * t80 = gm_l0;
                            gm_t9qkh0rsooc8d t81 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t82 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t83 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            void * t84 = gm_l0;
                            uint32_t t85 = gm_l15;
                            void * t86 = gm_l0;
                            gm_t9qkh0rsooc8d t87;
                            GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)16ULL));
                            gm_t9qkh0rsooc8d t88;
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)31ULL));
                            gm_t9qkh0rsooc8d t89;
                            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)13ULL));
                            uint32_t t90 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t86, ((int64_t)(-9223372036854775807LL - 1)));
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t91 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t84, t89, t85, t90);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_tv02ib90236ti t92;
                            GM_ST(uint8_t, (uint8_t *)&t92 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t92 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t92 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 0), t88);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 1), t81);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 2), t82);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 3), t83);
                            GM_ST(uint8_t, ((uint8_t *)&t92 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 8), t91);
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t92 + 32), ((int64_t)0LL));
                            uint32_t t93 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t80, &t92);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t94 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t79, t87, t93, ((int64_t)3LL));
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_l16 = t94;
                            void * t95 = gm_l0;
                            uint32_t t96 = gm_l15;
                            void * t97 = gm_l0;
                            uint32_t t98 = gm_l16;
                            uint64_t t99 = gm_l14;
                            uint64_t t100 = gm_l5;
                            uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                            if (o102) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 188, 52);
                            uint64_t t103 = r101;
                            gm_t9qkh0rsooc8d t104;
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)9ULL));
                            if (!((uint64_t)(t103) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 188, 51);
                            int64_t t105 = (int64_t)t103;
                            uint32_t t106 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t97, t104, t98, t105);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t107 = F.l10;
                            gm_t9qkh0rsooc8d t108 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                            uint32_t t109 = gm_f_choose_sjtkeck((void *)NULL, cx, NULL, t95, t96, t106, t107, t108);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            F.l10 = t109;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 184, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t110 = gm_l12;
                uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t111;
            }
        }
        goto gm_ls112;
gm_ll53:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls112:;
gm_lb6:;
        void * t113 = gm_l0;
        gm_t88rcucg1b7uk t114 = gm_l1;
        void * t115 = gm_l0;
        uint32_t t116 = F.l10;
        uint64_t t117 = gm_l3;
        gm_t9qkh0rsooc8d t118;
        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)1ULL));
        if (!((uint64_t)(t117) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 190, 50);
        int64_t t119 = (int64_t)t117;
        uint32_t t120 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t115, t118, t116, t119);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t121 = ((gm_closure){(void *)gm_f_fn_84to1gc, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t122 = gm_f_optional_g1addmj((void *)NULL, cx, NULL, t113, t114, t120, t121);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t122;
        goto gm_fret;
    }
    gm_l18 = ((uint64_t)0ULL);
    uint64_t t123 = gm_l3;
    uint64_t t124 = gm_l5;
    if (t124 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 192, 17);
    uint64_t t125 = (uint64_t)(t123 / t124);
    gm_l17 = t125;
    {
        for (;;) {
            uint64_t t127 = gm_l18;
            uint64_t t128 = gm_l17;
            uint8_t t129 = (t127 < t128);
            if (!t129) {
                goto gm_lb11;
            }
            {
                {
                    {
                        uint64_t t130 = gm_l18;
                        gm_l19 = t130;
                        void * t131 = gm_l0;
                        gm_t9qkh0rsooc8d t132 = gm_l6;
                        uint32_t t133 = gm_l4;
                        uint64_t t134 = gm_l19;
                        uint64_t t135 = gm_l5;
                        uint64_t r136; bool o137 = __builtin_mul_overflow(t134, t135, &r136);
                        if (o137) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 193, 31);
                        uint64_t t138 = r136;
                        uint32_t t139 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t131, t132, t133, t138);
                        if (gm_unw.kind) {
                            goto gm_ll126;
                        }
                        gm_l20 = t139;
                        gm_t15hmfia7l7vj t140 = gm_l2;
                        uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&t140) + 0));
                        uint8_t t142 = (uint8_t)((t141 == ((uint8_t)52ULL)));
                        gm_t15hmfia7l7vj t143;
                        GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t143 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)52ULL));
                        if (t142) {
                            void * t144 = gm_l0;
                            void * t145 = gm_l0;
                            uint32_t t146 = gm_l20;
                            void * t147 = gm_l0;
                            gm_t9qkh0rsooc8d t148;
                            GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)16ULL));
                            gm_t9qkh0rsooc8d t149;
                            GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)11ULL));
                            uint32_t t150 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t147, ((int64_t)72340172838076673LL));
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            uint32_t t151 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t145, t149, t146, t150);
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            uint32_t t152 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t144, t148, t151, ((int64_t)56LL));
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            gm_l20 = t152;
                        }
                        uint32_t t153 = F.l10;
                        uint8_t t154 = ((t153 == ((uint32_t)4294967295ULL)));
                        if (t154) {
                            uint32_t t155 = gm_l20;
                            gm_l21 = t155;
                        } else {
                            void * t156 = gm_l0;
                            {
                                {
                                    uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t158 = (uint8_t)(t157 == ((uint8_t)50ULL));
                                    if (!t158) {
                                        goto gm_lb17;
                                    }
                                    gm_t9qkh0rsooc8d t159;
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)12ULL));
                                    gm_l22 = t159;
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)51ULL));
                                    if (!t161) {
                                        goto gm_lb18;
                                    }
                                    gm_t9qkh0rsooc8d t162;
                                    GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)13ULL));
                                    gm_l22 = t162;
                                    goto gm_lb16;
                                }
gm_lb18:;
                                {
                                    gm_t9qkh0rsooc8d t163;
                                    GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)9ULL));
                                    gm_l22 = t163;
                                    goto gm_lb16;
                                }
gm_lb19:;
                                gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 196, 46);
                            }
gm_lb16:;
                            gm_t9qkh0rsooc8d t164 = gm_l22;
                            uint32_t t165 = F.l10;
                            uint32_t t166 = gm_l20;
                            uint32_t t167 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t156, t164, t165, t166);
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            gm_l21 = t167;
                        }
                        uint32_t t168 = gm_l21;
                        F.l10 = t168;
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 192, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t169 = gm_l18;
            uint64_t t170 = (uint64_t)((uint64_t)t169 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t170;
        }
    }
    goto gm_ls171;
gm_ll126:;
    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb11; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb13; }
    }
    goto gm_lad;
gm_ls171:;
gm_lb11:;
    {
        {
            uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t173 = (uint8_t)(t172 == ((uint8_t)50ULL));
            if (!t173) {
                goto gm_lb21;
            }
            void * t174 = gm_l0;
            uint32_t t175 = F.l10;
            int64_t t176 = gm_l7;
            gm_t9qkh0rsooc8d t177;
            GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)0ULL));
            uint32_t t178 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t174, t177, t175, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t178;
            goto gm_lb20;
        }
gm_lb21:;
        {
            uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t180 = (uint8_t)(t179 == ((uint8_t)51ULL));
            if (!t180) {
                goto gm_lb22;
            }
            void * t181 = gm_l0;
            uint32_t t182 = F.l10;
            gm_t9qkh0rsooc8d t183;
            GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)1ULL));
            uint32_t t184 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t181, t183, t182, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t184;
            goto gm_lb20;
        }
gm_lb22:;
        {
            uint32_t t185 = F.l10;
            gm_l23 = t185;
            goto gm_lb20;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 202, 8);
    }
gm_lb20:;
    uint32_t t186 = gm_l23;
    gm_tj2m9dbh1ekv6 t187;
    GM_ST(uint8_t, (uint8_t *)&t187 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t187 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t187 + 4), t186);
    F.ret = t187;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_mask_op_jsk34hg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4) {
    struct gm_fr_mask_op_jsk34hg F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint64_t gm_l3; /* n */
    uint32_t gm_l4; /* a */
    uint64_t gm_l5; /* w */
    gm_t9qkh0rsooc8d gm_l6; /* mt */
    int64_t gm_l7; /* ones */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* j */
    uint64_t gm_l14; /* k */
    uint32_t gm_l15; /* x */
    uint32_t gm_l16; /* low */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* k */
    uint32_t gm_l20; /* x */
    GM_STACK_CHECK(&F, 982u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l21;
    gm_t9qkh0rsooc8d gm_l22;
    uint32_t gm_l23;
    uint64_t t25 = gm_l3;
    uint64_t t26 = (t25 < ((uint64_t)8ULL) ? t25 : ((uint64_t)8ULL));
    gm_l5 = t26;
    uint64_t t27 = gm_l5;
    gm_t9qkh0rsooc8d t28 = gm_f_unsigned_uadkmut(t27);
    gm_l6 = t28;
    gm_l7 = ((int64_t)0LL);
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t29 = gm_l5;
    gm_l8 = t29;
    {
        for (;;) {
            uint64_t t31 = gm_l9;
            uint64_t t32 = gm_l8;
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                {
                    {
                        int64_t t34 = gm_l7;
                        unsigned __int128 n35 = (unsigned __int128)((uint64_t)8ULL);
                        if (n35 >= 64) gm_trap_shift((uint64_t)n35, "i64", gm_srcj2p0e46c0b51, 179, 28);
                        int64_t r36 = (int64_t)((uint64_t)t34 << (int)n35);
                        bool o37 = (int64_t)(r36 >> (int)n35) != t34;
                        if (o37) gm_trap("integer overflow in `<<`", gm_srcj2p0e46c0b51, 179, 28);
                        int64_t t38 = r36;
                        int64_t t39 = (int64_t)(t38 | ((int64_t)1LL));
                        gm_l7 = t39;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 179, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l9;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t41;
        }
    }
gm_lb1:;
    F.l10 = ((uint32_t)4294967295ULL);
    gm_t15hmfia7l7vj t42 = gm_l2;
    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&t42) + 0));
    uint8_t t44 = (uint8_t)((t43 == ((uint8_t)53ULL)));
    gm_t15hmfia7l7vj t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t45 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)53ULL));
    if (t44) {
        void * t46 = gm_l0;
        uint64_t t47 = gm_l3;
        if (!((uint64_t)(t47) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 183, 21);
        int64_t t48 = (int64_t)t47;
        uint32_t t49 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t46, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t49;
        gm_l12 = ((uint64_t)0ULL);
        uint64_t t50 = gm_l3;
        uint64_t t51 = gm_l5;
        if (t51 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 184, 21);
        uint64_t t52 = (uint64_t)(t50 / t51);
        gm_l11 = t52;
        {
            for (;;) {
                uint64_t t54 = gm_l12;
                uint64_t t55 = gm_l11;
                uint8_t t56 = (t54 < t55);
                if (!t56) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t57 = gm_l12;
                            gm_l13 = t57;
                            uint64_t t58 = gm_l3;
                            uint64_t t59 = gm_l5;
                            if (t59 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t60 = (uint64_t)(t58 / t59);
                            uint64_t x63 = t60;
                            uint64_t r61 = (uint64_t)(x63 - ((uint64_t)1ULL)); bool o62 = r61 > x63;
                            if (o62) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t64 = r61;
                            uint64_t t65 = gm_l13;
                            uint64_t x68 = t64;
                            uint64_t r66 = (uint64_t)(x68 - t65); bool o67 = r66 > x68;
                            if (o67) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t69 = r66;
                            gm_l14 = t69;
                            void * t70 = gm_l0;
                            gm_t9qkh0rsooc8d t71 = gm_l6;
                            uint32_t t72 = gm_l4;
                            uint64_t t73 = gm_l14;
                            uint64_t t74 = gm_l5;
                            uint64_t r75; bool o76 = __builtin_mul_overflow(t73, t74, &r75);
                            if (o76) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 186, 35);
                            uint64_t t77 = r75;
                            uint32_t t78 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t70, t71, t72, t77);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_l15 = t78;
                            void * t79 = gm_l0;
                            void * t80 = gm_l0;
                            gm_t9qkh0rsooc8d t81 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t82 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t83 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            void * t84 = gm_l0;
                            uint32_t t85 = gm_l15;
                            void * t86 = gm_l0;
                            gm_t9qkh0rsooc8d t87;
                            GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)16ULL));
                            gm_t9qkh0rsooc8d t88;
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)31ULL));
                            gm_t9qkh0rsooc8d t89;
                            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)13ULL));
                            uint32_t t90 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t86, ((int64_t)(-9223372036854775807LL - 1)));
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t91 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t84, t89, t85, t90);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_tv02ib90236ti t92;
                            GM_ST(uint8_t, (uint8_t *)&t92 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t92 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t92 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 0), t88);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 1), t81);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 2), t82);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 3), t83);
                            GM_ST(uint8_t, ((uint8_t *)&t92 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 8), t91);
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t92 + 32), ((int64_t)0LL));
                            uint32_t t93 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t80, &t92);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t94 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t79, t87, t93, ((int64_t)3LL));
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_l16 = t94;
                            void * t95 = gm_l0;
                            uint32_t t96 = gm_l15;
                            void * t97 = gm_l0;
                            uint32_t t98 = gm_l16;
                            uint64_t t99 = gm_l14;
                            uint64_t t100 = gm_l5;
                            uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                            if (o102) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 188, 52);
                            uint64_t t103 = r101;
                            gm_t9qkh0rsooc8d t104;
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)9ULL));
                            if (!((uint64_t)(t103) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 188, 51);
                            int64_t t105 = (int64_t)t103;
                            uint32_t t106 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t97, t104, t98, t105);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t107 = F.l10;
                            gm_t9qkh0rsooc8d t108 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                            uint32_t t109 = gm_f_choose_sjtkeck_s8bq5vr((void *)NULL, cx, NULL, t95, t96, t106, t107, t108);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            F.l10 = t109;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 184, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t110 = gm_l12;
                uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t111;
            }
        }
        goto gm_ls112;
gm_ll53:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls112:;
gm_lb6:;
        void * t113 = gm_l0;
        gm_t88rcucg1b7uk t114 = gm_l1;
        void * t115 = gm_l0;
        uint32_t t116 = F.l10;
        uint64_t t117 = gm_l3;
        gm_t9qkh0rsooc8d t118;
        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)1ULL));
        if (!((uint64_t)(t117) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 190, 50);
        int64_t t119 = (int64_t)t117;
        uint32_t t120 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t115, t118, t116, t119);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t121 = ((gm_closure){(void *)gm_f_fn_84to1gc, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t122 = gm_f_optional_g1addmj_s8bq5vr((void *)NULL, cx, NULL, t113, t114, t120, t121);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t122;
        goto gm_fret;
    }
    gm_l18 = ((uint64_t)0ULL);
    uint64_t t123 = gm_l3;
    uint64_t t124 = gm_l5;
    if (t124 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 192, 17);
    uint64_t t125 = (uint64_t)(t123 / t124);
    gm_l17 = t125;
    {
        for (;;) {
            uint64_t t127 = gm_l18;
            uint64_t t128 = gm_l17;
            uint8_t t129 = (t127 < t128);
            if (!t129) {
                goto gm_lb11;
            }
            {
                {
                    {
                        uint64_t t130 = gm_l18;
                        gm_l19 = t130;
                        void * t131 = gm_l0;
                        gm_t9qkh0rsooc8d t132 = gm_l6;
                        uint32_t t133 = gm_l4;
                        uint64_t t134 = gm_l19;
                        uint64_t t135 = gm_l5;
                        uint64_t r136; bool o137 = __builtin_mul_overflow(t134, t135, &r136);
                        if (o137) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 193, 31);
                        uint64_t t138 = r136;
                        uint32_t t139 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t131, t132, t133, t138);
                        if (gm_unw.kind) {
                            goto gm_ll126;
                        }
                        gm_l20 = t139;
                        gm_t15hmfia7l7vj t140 = gm_l2;
                        uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&t140) + 0));
                        uint8_t t142 = (uint8_t)((t141 == ((uint8_t)52ULL)));
                        gm_t15hmfia7l7vj t143;
                        GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t143 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)52ULL));
                        if (t142) {
                            void * t144 = gm_l0;
                            void * t145 = gm_l0;
                            uint32_t t146 = gm_l20;
                            void * t147 = gm_l0;
                            gm_t9qkh0rsooc8d t148;
                            GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)16ULL));
                            gm_t9qkh0rsooc8d t149;
                            GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)11ULL));
                            uint32_t t150 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t147, ((int64_t)72340172838076673LL));
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            uint32_t t151 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t145, t149, t146, t150);
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            uint32_t t152 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t144, t148, t151, ((int64_t)56LL));
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            gm_l20 = t152;
                        }
                        uint32_t t153 = F.l10;
                        uint8_t t154 = ((t153 == ((uint32_t)4294967295ULL)));
                        if (t154) {
                            uint32_t t155 = gm_l20;
                            gm_l21 = t155;
                        } else {
                            void * t156 = gm_l0;
                            {
                                {
                                    uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t158 = (uint8_t)(t157 == ((uint8_t)50ULL));
                                    if (!t158) {
                                        goto gm_lb17;
                                    }
                                    gm_t9qkh0rsooc8d t159;
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)12ULL));
                                    gm_l22 = t159;
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)51ULL));
                                    if (!t161) {
                                        goto gm_lb18;
                                    }
                                    gm_t9qkh0rsooc8d t162;
                                    GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)13ULL));
                                    gm_l22 = t162;
                                    goto gm_lb16;
                                }
gm_lb18:;
                                {
                                    gm_t9qkh0rsooc8d t163;
                                    GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)9ULL));
                                    gm_l22 = t163;
                                    goto gm_lb16;
                                }
gm_lb19:;
                                gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 196, 46);
                            }
gm_lb16:;
                            gm_t9qkh0rsooc8d t164 = gm_l22;
                            uint32_t t165 = F.l10;
                            uint32_t t166 = gm_l20;
                            uint32_t t167 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t156, t164, t165, t166);
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            gm_l21 = t167;
                        }
                        uint32_t t168 = gm_l21;
                        F.l10 = t168;
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 192, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t169 = gm_l18;
            uint64_t t170 = (uint64_t)((uint64_t)t169 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t170;
        }
    }
    goto gm_ls171;
gm_ll126:;
    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb11; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb13; }
    }
    goto gm_lad;
gm_ls171:;
gm_lb11:;
    {
        {
            uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t173 = (uint8_t)(t172 == ((uint8_t)50ULL));
            if (!t173) {
                goto gm_lb21;
            }
            void * t174 = gm_l0;
            uint32_t t175 = F.l10;
            int64_t t176 = gm_l7;
            gm_t9qkh0rsooc8d t177;
            GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)0ULL));
            uint32_t t178 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t174, t177, t175, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t178;
            goto gm_lb20;
        }
gm_lb21:;
        {
            uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t180 = (uint8_t)(t179 == ((uint8_t)51ULL));
            if (!t180) {
                goto gm_lb22;
            }
            void * t181 = gm_l0;
            uint32_t t182 = F.l10;
            gm_t9qkh0rsooc8d t183;
            GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)1ULL));
            uint32_t t184 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t181, t183, t182, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t184;
            goto gm_lb20;
        }
gm_lb22:;
        {
            uint32_t t185 = F.l10;
            gm_l23 = t185;
            goto gm_lb20;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 202, 8);
    }
gm_lb20:;
    uint32_t t186 = gm_l23;
    gm_tj2m9dbh1ekv6 t187;
    GM_ST(uint8_t, (uint8_t *)&t187 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t187 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t187 + 4), t186);
    F.ret = t187;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_mask_op_jsk34hg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4) {
    struct gm_fr_mask_op_jsk34hg F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint64_t gm_l3; /* n */
    uint32_t gm_l4; /* a */
    uint64_t gm_l5; /* w */
    gm_t9qkh0rsooc8d gm_l6; /* mt */
    int64_t gm_l7; /* ones */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* j */
    uint64_t gm_l14; /* k */
    uint32_t gm_l15; /* x */
    uint32_t gm_l16; /* low */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* k */
    uint32_t gm_l20; /* x */
    GM_STACK_CHECK(&F, 982u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l21;
    gm_t9qkh0rsooc8d gm_l22;
    uint32_t gm_l23;
    uint64_t t25 = gm_l3;
    uint64_t t26 = (t25 < ((uint64_t)8ULL) ? t25 : ((uint64_t)8ULL));
    gm_l5 = t26;
    uint64_t t27 = gm_l5;
    gm_t9qkh0rsooc8d t28 = gm_f_unsigned_uadkmut(t27);
    gm_l6 = t28;
    gm_l7 = ((int64_t)0LL);
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t29 = gm_l5;
    gm_l8 = t29;
    {
        for (;;) {
            uint64_t t31 = gm_l9;
            uint64_t t32 = gm_l8;
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                {
                    {
                        int64_t t34 = gm_l7;
                        unsigned __int128 n35 = (unsigned __int128)((uint64_t)8ULL);
                        if (n35 >= 64) gm_trap_shift((uint64_t)n35, "i64", gm_srcj2p0e46c0b51, 179, 28);
                        int64_t r36 = (int64_t)((uint64_t)t34 << (int)n35);
                        bool o37 = (int64_t)(r36 >> (int)n35) != t34;
                        if (o37) gm_trap("integer overflow in `<<`", gm_srcj2p0e46c0b51, 179, 28);
                        int64_t t38 = r36;
                        int64_t t39 = (int64_t)(t38 | ((int64_t)1LL));
                        gm_l7 = t39;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 179, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l9;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t41;
        }
    }
gm_lb1:;
    F.l10 = ((uint32_t)4294967295ULL);
    gm_t15hmfia7l7vj t42 = gm_l2;
    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&t42) + 0));
    uint8_t t44 = (uint8_t)((t43 == ((uint8_t)53ULL)));
    gm_t15hmfia7l7vj t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t45 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)53ULL));
    if (t44) {
        void * t46 = gm_l0;
        uint64_t t47 = gm_l3;
        if (!((uint64_t)(t47) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 183, 21);
        int64_t t48 = (int64_t)t47;
        uint32_t t49 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t46, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t49;
        gm_l12 = ((uint64_t)0ULL);
        uint64_t t50 = gm_l3;
        uint64_t t51 = gm_l5;
        if (t51 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 184, 21);
        uint64_t t52 = (uint64_t)(t50 / t51);
        gm_l11 = t52;
        {
            for (;;) {
                uint64_t t54 = gm_l12;
                uint64_t t55 = gm_l11;
                uint8_t t56 = (t54 < t55);
                if (!t56) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t57 = gm_l12;
                            gm_l13 = t57;
                            uint64_t t58 = gm_l3;
                            uint64_t t59 = gm_l5;
                            if (t59 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t60 = (uint64_t)(t58 / t59);
                            uint64_t x63 = t60;
                            uint64_t r61 = (uint64_t)(x63 - ((uint64_t)1ULL)); bool o62 = r61 > x63;
                            if (o62) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t64 = r61;
                            uint64_t t65 = gm_l13;
                            uint64_t x68 = t64;
                            uint64_t r66 = (uint64_t)(x68 - t65); bool o67 = r66 > x68;
                            if (o67) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 185, 18);
                            uint64_t t69 = r66;
                            gm_l14 = t69;
                            void * t70 = gm_l0;
                            gm_t9qkh0rsooc8d t71 = gm_l6;
                            uint32_t t72 = gm_l4;
                            uint64_t t73 = gm_l14;
                            uint64_t t74 = gm_l5;
                            uint64_t r75; bool o76 = __builtin_mul_overflow(t73, t74, &r75);
                            if (o76) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 186, 35);
                            uint64_t t77 = r75;
                            uint32_t t78 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t70, t71, t72, t77);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_l15 = t78;
                            void * t79 = gm_l0;
                            void * t80 = gm_l0;
                            gm_t9qkh0rsooc8d t81 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t82 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t83 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            void * t84 = gm_l0;
                            uint32_t t85 = gm_l15;
                            void * t86 = gm_l0;
                            gm_t9qkh0rsooc8d t87;
                            GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)16ULL));
                            gm_t9qkh0rsooc8d t88;
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)31ULL));
                            gm_t9qkh0rsooc8d t89;
                            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)13ULL));
                            uint32_t t90 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t86, ((int64_t)(-9223372036854775807LL - 1)));
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t91 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t84, t89, t85, t90);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_tv02ib90236ti t92;
                            GM_ST(uint8_t, (uint8_t *)&t92 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t92 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t92 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 0), t88);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 1), t81);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 2), t82);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t92 + 3), t83);
                            GM_ST(uint8_t, ((uint8_t *)&t92 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 8), t91);
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t92 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t92 + 32), ((int64_t)0LL));
                            uint32_t t93 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t80, &t92);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t94 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t79, t87, t93, ((int64_t)3LL));
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            gm_l16 = t94;
                            void * t95 = gm_l0;
                            uint32_t t96 = gm_l15;
                            void * t97 = gm_l0;
                            uint32_t t98 = gm_l16;
                            uint64_t t99 = gm_l14;
                            uint64_t t100 = gm_l5;
                            uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                            if (o102) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 188, 52);
                            uint64_t t103 = r101;
                            gm_t9qkh0rsooc8d t104;
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)9ULL));
                            if (!((uint64_t)(t103) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 188, 51);
                            int64_t t105 = (int64_t)t103;
                            uint32_t t106 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t97, t104, t98, t105);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            uint32_t t107 = F.l10;
                            gm_t9qkh0rsooc8d t108 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                            uint32_t t109 = gm_f_choose_sjtkeck_sso7d0d((void *)NULL, cx, NULL, t95, t96, t106, t107, t108);
                            if (gm_unw.kind) {
                                goto gm_ll53;
                            }
                            F.l10 = t109;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 184, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t110 = gm_l12;
                uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t111;
            }
        }
        goto gm_ls112;
gm_ll53:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls112:;
gm_lb6:;
        void * t113 = gm_l0;
        gm_t88rcucg1b7uk t114 = gm_l1;
        void * t115 = gm_l0;
        uint32_t t116 = F.l10;
        uint64_t t117 = gm_l3;
        gm_t9qkh0rsooc8d t118;
        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)1ULL));
        if (!((uint64_t)(t117) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 190, 50);
        int64_t t119 = (int64_t)t117;
        uint32_t t120 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t115, t118, t116, t119);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t121 = ((gm_closure){(void *)gm_f_fn_84to1gc, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t122 = gm_f_optional_g1addmj_sso7d0d((void *)NULL, cx, NULL, t113, t114, t120, t121);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t122;
        goto gm_fret;
    }
    gm_l18 = ((uint64_t)0ULL);
    uint64_t t123 = gm_l3;
    uint64_t t124 = gm_l5;
    if (t124 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 192, 17);
    uint64_t t125 = (uint64_t)(t123 / t124);
    gm_l17 = t125;
    {
        for (;;) {
            uint64_t t127 = gm_l18;
            uint64_t t128 = gm_l17;
            uint8_t t129 = (t127 < t128);
            if (!t129) {
                goto gm_lb11;
            }
            {
                {
                    {
                        uint64_t t130 = gm_l18;
                        gm_l19 = t130;
                        void * t131 = gm_l0;
                        gm_t9qkh0rsooc8d t132 = gm_l6;
                        uint32_t t133 = gm_l4;
                        uint64_t t134 = gm_l19;
                        uint64_t t135 = gm_l5;
                        uint64_t r136; bool o137 = __builtin_mul_overflow(t134, t135, &r136);
                        if (o137) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 193, 31);
                        uint64_t t138 = r136;
                        uint32_t t139 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t131, t132, t133, t138);
                        if (gm_unw.kind) {
                            goto gm_ll126;
                        }
                        gm_l20 = t139;
                        gm_t15hmfia7l7vj t140 = gm_l2;
                        uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&t140) + 0));
                        uint8_t t142 = (uint8_t)((t141 == ((uint8_t)52ULL)));
                        gm_t15hmfia7l7vj t143;
                        GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t143 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)52ULL));
                        if (t142) {
                            void * t144 = gm_l0;
                            void * t145 = gm_l0;
                            uint32_t t146 = gm_l20;
                            void * t147 = gm_l0;
                            gm_t9qkh0rsooc8d t148;
                            GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)16ULL));
                            gm_t9qkh0rsooc8d t149;
                            GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)11ULL));
                            uint32_t t150 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t147, ((int64_t)72340172838076673LL));
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            uint32_t t151 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t145, t149, t146, t150);
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            uint32_t t152 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t144, t148, t151, ((int64_t)56LL));
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            gm_l20 = t152;
                        }
                        uint32_t t153 = F.l10;
                        uint8_t t154 = ((t153 == ((uint32_t)4294967295ULL)));
                        if (t154) {
                            uint32_t t155 = gm_l20;
                            gm_l21 = t155;
                        } else {
                            void * t156 = gm_l0;
                            {
                                {
                                    uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t158 = (uint8_t)(t157 == ((uint8_t)50ULL));
                                    if (!t158) {
                                        goto gm_lb17;
                                    }
                                    gm_t9qkh0rsooc8d t159;
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)12ULL));
                                    gm_l22 = t159;
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)51ULL));
                                    if (!t161) {
                                        goto gm_lb18;
                                    }
                                    gm_t9qkh0rsooc8d t162;
                                    GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)13ULL));
                                    gm_l22 = t162;
                                    goto gm_lb16;
                                }
gm_lb18:;
                                {
                                    gm_t9qkh0rsooc8d t163;
                                    GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)9ULL));
                                    gm_l22 = t163;
                                    goto gm_lb16;
                                }
gm_lb19:;
                                gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 196, 46);
                            }
gm_lb16:;
                            gm_t9qkh0rsooc8d t164 = gm_l22;
                            uint32_t t165 = F.l10;
                            uint32_t t166 = gm_l20;
                            uint32_t t167 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t156, t164, t165, t166);
                            if (gm_unw.kind) {
                                goto gm_ll126;
                            }
                            gm_l21 = t167;
                        }
                        uint32_t t168 = gm_l21;
                        F.l10 = t168;
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 192, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t169 = gm_l18;
            uint64_t t170 = (uint64_t)((uint64_t)t169 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t170;
        }
    }
    goto gm_ls171;
gm_ll126:;
    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb11; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb13; }
    }
    goto gm_lad;
gm_ls171:;
gm_lb11:;
    {
        {
            uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t173 = (uint8_t)(t172 == ((uint8_t)50ULL));
            if (!t173) {
                goto gm_lb21;
            }
            void * t174 = gm_l0;
            uint32_t t175 = F.l10;
            int64_t t176 = gm_l7;
            gm_t9qkh0rsooc8d t177;
            GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)0ULL));
            uint32_t t178 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t174, t177, t175, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t178;
            goto gm_lb20;
        }
gm_lb21:;
        {
            uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t180 = (uint8_t)(t179 == ((uint8_t)51ULL));
            if (!t180) {
                goto gm_lb22;
            }
            void * t181 = gm_l0;
            uint32_t t182 = F.l10;
            gm_t9qkh0rsooc8d t183;
            GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)1ULL));
            uint32_t t184 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t181, t183, t182, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t184;
            goto gm_lb20;
        }
gm_lb22:;
        {
            uint32_t t185 = F.l10;
            gm_l23 = t185;
            goto gm_lb20;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 202, 8);
    }
gm_lb20:;
    uint32_t t186 = gm_l23;
    gm_tj2m9dbh1ekv6 t187;
    GM_ST(uint8_t, (uint8_t *)&t187 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t187 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t187 + 4), t186);
    F.ret = t187;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_one_muppb3k(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_one_muppb3k F;
    uint32_t gm_l0; /* k */
    gm_tnqk2qt7j42o9 gm_l1; /* <temporary array> */
    gm_ttvh2ti8um72o gm_l2; /* <temporary array> */
    GM_STACK_CHECK(&F, 212u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l18) + 8));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l21));
    uint32_t t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l18) + 16));
    uint32_t t8 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l18) + 8));
    gm_t15hmfia7l7vj t12 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l20));
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9) + 8));
    gm_tnqk2qt7j42o9 t14;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14 + 0), t13);
    gm_l1 = t14;
    void * t15 = (void *)((uint8_t *)&gm_l1);
    uint64_t t16 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(t16));
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l0));
    void * t19 = (void *)((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l9);
    uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_vector_builtin_a4muisf *)((&F.h)->up))->l10));
    uint32_t t21 = gm_l0;
    gm_tj2m9dbh1ekv6 t22 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t18, t19, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ttvh2ti8um72o t23;
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t23 + 0), t22);
    gm_l2 = t23;
    void * t24 = (void *)((uint8_t *)&gm_l2);
    uint64_t t25 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t24 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    gm_tj2m9dbh1ekv6 t27 = gm_f_builtin_vals_1nn8i22((void *)NULL, cx, NULL, t9, t10, t11, t12, t17, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t28 = gm_f_store_at_eiiu6iu((void *)NULL, cx, NULL, t2, t3, t8, t27, ((uint64_t)0ULL));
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_binary_r8736l2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5) {
    struct gm_fr_vector_binary_r8736l2 F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    gm_tj2m9dbh1ekv6 gm_l5; /* y */
    void * gm_l6; /* g */
    uint32_t gm_l10; /* v */
    uint32_t gm_l11; /* a */
    uint8_t gm_l13; /* plain */
    int64_t gm_l14; /* bits */
    uint32_t gm_l15; /* count */
    gm_t9qkh0rsooc8d gm_l16; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l17; /* <tmp> */
    uint32_t gm_l18; /* <tmp> */
    int64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    gm_tj2m9dbh1ekv6 gm_l21; /* r */
    gm_tj2m9dbh1ekv6 gm_l23; /* r */
    GM_STACK_CHECK(&F, 904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_tqcc6dmlne11b gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    gm_tf5srh4mp4b3i gm_l30;
    gm_t46lmulm8gaj3 gm_l31;
    gm_t46lmulm8gaj3 gm_l32;
    void * t18 = F.l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    gm_l6 = t19;
    void * t20 = gm_l6;
    gm_t88rcucg1b7uk t21 = gm_l2;
    gm_tismvprs8r13f t22;
    gm_f_lanes_of_g09btv8((void *)&t22, (void *)NULL, cx, NULL, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t22;
    void * t23 = F.l0;
    gm_tj2m9dbh1ekv6 t24 = gm_l4;
    uint32_t t25 = gm_f_scalar_at_ueuf00j((void *)NULL, cx, NULL, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l8 = t25;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
            if (!t27) {
                goto gm_lb2;
            }
            gm_l25 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l25 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 51, 8);
    }
gm_lb1:;
    uint8_t t28 = gm_l25;
    if (t28) {
        gm_l24 = ((uint8_t)1);
    } else {
        gm_ts6oqppjh0ba3 t29 = F.l3;
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
        uint8_t t31 = (uint8_t)((t30 == ((uint8_t)6ULL)));
        gm_ts6oqppjh0ba3 t32;
        GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)6ULL));
        gm_l24 = t31;
    }
    uint8_t t33 = gm_l24;
    if (t33) {
        void * t34 = gm_l6;
        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
        gm_f_num_of_422e9hl((void *)&gm_l26, (void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
        if (t36) {
            gm_tuglhjjmj2g58 t37 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l26));
            F.l9 = t37;
        } else {
            gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 53, 34);
        }
        {
            {
                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                if (!t39) {
                    goto gm_lb5;
                }
                uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                gm_l10 = t40;
                uint32_t t41 = gm_l10;
                F.l12 = t41;
                goto gm_lb4;
            }
gm_lb5:;
            {
                uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
                if (!t43) {
                    goto gm_lb6;
                }
                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                gm_l11 = t44;
                void * t45 = F.l0;
                void * t46 = F.l0;
                uint32_t t47 = gm_l11;
                gm_t9qkh0rsooc8d t48;
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
                uint32_t t49 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t46, t48, t47, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t50 = F.l0;
                uint32_t t51 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t50, ((int64_t)-1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t52 = F.l0;
                uint32_t t53 = gm_l11;
                gm_t9qkh0rsooc8d t54;
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)7ULL));
                uint32_t t55 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t52, t54, t53, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                uint32_t t57 = gm_f_choose_sjtkeck((void *)NULL, cx, NULL, t45, t49, t51, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t57;
                goto gm_lb4;
            }
gm_lb6:;
            {
                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)0ULL));
                if (!t59) {
                    goto gm_lb7;
                }
                void * t60 = F.l0;
                uint32_t t61 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t60, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t61;
                goto gm_lb4;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 54, 19);
        }
gm_lb4:;
        gm_ts6oqppjh0ba3 t62 = F.l3;
        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&t62) + 0));
        uint8_t t64 = (uint8_t)((t63 == ((uint8_t)6ULL)));
        gm_ts6oqppjh0ba3 t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)6ULL));
        if (t64) {
            gm_l28 = ((uint8_t)1);
        } else {
            void * t66 = gm_l6;
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t66) + 432) + 2));
            uint8_t t68 = (uint8_t)!t67;
            gm_l28 = t68;
        }
        uint8_t t69 = gm_l28;
        if (t69) {
            gm_l27 = ((uint8_t)1);
        } else {
            gm_ts6oqppjh0ba3 t70 = F.l3;
            gm_t9qkh0rsooc8d t71;
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)1ULL));
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
            if (t73) {
                gm_t9qkh0rsooc8d t74 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t70) + 1));
                t73 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t74), ((uint8_t *)&t71));
            }
            uint8_t t75 = (uint8_t)(t73);
            gm_ts6oqppjh0ba3 t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76 + 1), t71);
            gm_l27 = t75;
        }
        uint8_t t77 = gm_l27;
        gm_l13 = t77;
        {
            {
                uint8_t t78 = gm_l13;
                if (!t78) {
                    goto gm_lb9;
                }
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 16));
                gm_tkpb4kplftgaa t80;
                GM_ST(uint64_t, ((uint8_t *)&t80 + 0), ((uint64_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t80 + 8), ((uint64_t)4ULL));
                GM_ST(uint64_t, ((uint8_t *)&t80 + 16), ((uint64_t)8ULL));
                uint8_t t81 = 0;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 0, ((uint8_t *)&t79))) t81 = 1;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 8, ((uint8_t *)&t79))) t81 = 1;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 16, ((uint8_t *)&t79))) t81 = 1;
                uint8_t t82 = (uint8_t)(t81);
                if (!t82) {
                    goto gm_lb9;
                }
                gm_tuglhjjmj2g58 t83 = F.l9;
                uint8_t t84 = gm_f_num_exact_7ijaaf4(GM_CONV(gm_cs2lqoac0a5ng4, t83));
                if (!t84) {
                    goto gm_lb9;
                }
                void * t85 = gm_l6;
                gm_t88rcucg1b7uk t86 = gm_l2;
                gm_tf5srh4mp4b3i t87 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l30 = t87;
                {
                    {
                        uint8_t t88 = (uint8_t)((((uint8_t *)&gm_l30))[8] != 0);
                        if (t88) {
                            goto gm_lb11;
                        }
                        gm_l29 = ((uint8_t)0);
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        gm_l29 = ((uint8_t)1);
                        goto gm_lb10;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 60, 63);
                }
gm_lb10:;
                uint8_t t89 = gm_l29;
                if (!t89) {
                    goto gm_lb9;
                }
                uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 4));
                int64_t t91 = (int64_t)t90;
                gm_l14 = t91;
                uint32_t t92 = F.l12;
                gm_l15 = t92;
                void * t93 = gm_l6;
                uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t93) + 432) + 2));
                if (t94) {
                    void * t95 = F.l0;
                    gm_t9qkh0rsooc8d t96;
                    GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)42ULL));
                    gm_l16 = t96;
                    gm_t9qkh0rsooc8d t97;
                    GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)9ULL));
                    gm_l17 = t97;
                    uint32_t t98 = F.l12;
                    gm_l18 = t98;
                    int64_t t99 = gm_l14;
                    gm_l19 = t99;
                    void * t100 = F.l0;
                    void * t101 = gm_l6;
                    void * t102 = GM_LD(void *, (((uint8_t *)t101) + 8));
                    void * t103 = (void *)(((uint8_t *)t102) + 8);
                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
                    gm_t9qkh0rsooc8d t105;
                    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)4ULL));
                    gm_b16_8 t106 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t107 = F.l1;
                    uint32_t t108 = gm_f_site_v0r04cv((void *)NULL, cx, NULL, t100, t105, t106, t107, ((uint32_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t108;
                    gm_t9qkh0rsooc8d t109 = gm_l16;
                    gm_t9qkh0rsooc8d t110 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                    gm_t9qkh0rsooc8d t111 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                    gm_t9qkh0rsooc8d t112 = gm_l17;
                    uint32_t t113 = gm_l18;
                    uint32_t t114 = gm_l20;
                    int64_t t115 = gm_l19;
                    gm_tv02ib90236ti t116;
                    GM_ST(uint8_t, (uint8_t *)&t116 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t116 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t116 + 28, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 0), t109);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 1), t110);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 2), t111);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 3), t112);
                    GM_ST(uint8_t, ((uint8_t *)&t116 + 4), ((uint8_t)1ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 8), t113);
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 12), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 16), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 20), t114);
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 24), ((uint32_t)0ULL));
                    GM_ST(int64_t, ((uint8_t *)&t116 + 32), t115);
                    uint32_t t117 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t95, &t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t118 = F.l0;
                    uint32_t t119 = F.l12;
                    int64_t t120 = gm_l14;
                    int64_t r121; bool o122 = __builtin_sub_overflow(t120, ((int64_t)1LL), &r121);
                    if (o122) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 63, 170);
                    int64_t t123 = r121;
                    gm_t9qkh0rsooc8d t124;
                    GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)12ULL));
                    uint32_t t125 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t118, t124, t119, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t125;
                }
                {
                    {
                        void * t126 = F.l0;
                        gm_t88rcucg1b7uk t127 = gm_l2;
                        gm_ts6oqppjh0ba3 t128 = F.l3;
                        uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&t128) + 0));
                        uint8_t t130 = (uint8_t)(!(t129 == ((uint8_t)6ULL)));
                        uint32_t t131 = F.l8;
                        uint32_t t132 = gm_l15;
                        gm_ts6oqppjh0ba3 t133;
                        GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)6ULL));
                        gm_t46lmulm8gaj3 t134 = gm_f_shift_simd_vv0btg0((void *)NULL, cx, NULL, t126, t127, t130, t131, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t134;
                        uint8_t t135 = (uint8_t)((((uint8_t *)&gm_l31))[8] != 0);
                        if (!t135) {
                            goto gm_lb14;
                        }
                        gm_tj2m9dbh1ekv6 t136 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l31));
                        gm_l21 = t136;
                        gm_tj2m9dbh1ekv6 t137 = gm_l21;
                        F.ret = t137;
                        goto gm_fret;
                    }
gm_lb14:;
                }
gm_lb13:;
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
        void * t138 = F.l0;
        gm_t88rcucg1b7uk t139 = gm_l2;
        gm_closure t140 = ((gm_closure){(void *)gm_f_fn_2ofimib, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t141 = gm_f_make_lanes_nvcdpmd((void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t141;
        goto gm_fret;
    }
    void * t142 = F.l0;
    gm_tj2m9dbh1ekv6 t143 = gm_l5;
    uint32_t t144 = gm_f_scalar_at_ueuf00j((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l22 = t144;
    {
        {
            void * t145 = F.l0;
            gm_t88rcucg1b7uk t146 = gm_l2;
            gm_ts6oqppjh0ba3 t147 = F.l3;
            uint32_t t148 = F.l8;
            uint32_t t149 = F.l22;
            gm_t46lmulm8gaj3 t150 = gm_f_binary_simd_s46ttnb((void *)NULL, cx, NULL, t145, t146, t147, t148, t149);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l32 = t150;
            uint8_t t151 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
            if (!t151) {
                goto gm_lb16;
            }
            gm_tj2m9dbh1ekv6 t152 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l32));
            gm_l23 = t152;
            gm_tj2m9dbh1ekv6 t153 = gm_l23;
            F.ret = t153;
            goto gm_fret;
        }
gm_lb16:;
    }
gm_lb15:;
    void * t154 = F.l0;
    gm_t88rcucg1b7uk t155 = gm_l2;
    gm_closure t156 = ((gm_closure){(void *)gm_f_fn_7bi9nr5, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t157 = gm_f_make_lanes_nvcdpmd((void *)NULL, cx, NULL, t154, t155, t156);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t157;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_binary_r8736l2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5) {
    struct gm_fr_vector_binary_r8736l2 F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    gm_tj2m9dbh1ekv6 gm_l5; /* y */
    void * gm_l6; /* g */
    uint32_t gm_l10; /* v */
    uint32_t gm_l11; /* a */
    uint8_t gm_l13; /* plain */
    int64_t gm_l14; /* bits */
    uint32_t gm_l15; /* count */
    gm_t9qkh0rsooc8d gm_l16; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l17; /* <tmp> */
    uint32_t gm_l18; /* <tmp> */
    int64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    gm_tj2m9dbh1ekv6 gm_l21; /* r */
    gm_tj2m9dbh1ekv6 gm_l23; /* r */
    GM_STACK_CHECK(&F, 904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_tqcc6dmlne11b gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    gm_tf5srh4mp4b3i gm_l30;
    gm_t46lmulm8gaj3 gm_l31;
    gm_t46lmulm8gaj3 gm_l32;
    void * t18 = F.l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    gm_l6 = t19;
    void * t20 = gm_l6;
    gm_t88rcucg1b7uk t21 = gm_l2;
    gm_tismvprs8r13f t22;
    gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t22, (void *)NULL, cx, NULL, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t22;
    void * t23 = F.l0;
    gm_tj2m9dbh1ekv6 t24 = gm_l4;
    uint32_t t25 = gm_f_scalar_at_ueuf00j_s8bq5vr((void *)NULL, cx, NULL, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l8 = t25;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
            if (!t27) {
                goto gm_lb2;
            }
            gm_l25 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l25 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 51, 8);
    }
gm_lb1:;
    uint8_t t28 = gm_l25;
    if (t28) {
        gm_l24 = ((uint8_t)1);
    } else {
        gm_ts6oqppjh0ba3 t29 = F.l3;
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
        uint8_t t31 = (uint8_t)((t30 == ((uint8_t)6ULL)));
        gm_ts6oqppjh0ba3 t32;
        GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)6ULL));
        gm_l24 = t31;
    }
    uint8_t t33 = gm_l24;
    if (t33) {
        void * t34 = gm_l6;
        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
        gm_f_num_of_422e9hl_s8bq5vr((void *)&gm_l26, (void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
        if (t36) {
            gm_tuglhjjmj2g58 t37 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l26));
            F.l9 = t37;
        } else {
            gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 53, 34);
        }
        {
            {
                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                if (!t39) {
                    goto gm_lb5;
                }
                uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                gm_l10 = t40;
                uint32_t t41 = gm_l10;
                F.l12 = t41;
                goto gm_lb4;
            }
gm_lb5:;
            {
                uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
                if (!t43) {
                    goto gm_lb6;
                }
                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                gm_l11 = t44;
                void * t45 = F.l0;
                void * t46 = F.l0;
                uint32_t t47 = gm_l11;
                gm_t9qkh0rsooc8d t48;
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
                uint32_t t49 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t46, t48, t47, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t50 = F.l0;
                uint32_t t51 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t50, ((int64_t)-1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t52 = F.l0;
                uint32_t t53 = gm_l11;
                gm_t9qkh0rsooc8d t54;
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)7ULL));
                uint32_t t55 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t52, t54, t53, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                uint32_t t57 = gm_f_choose_sjtkeck_s8bq5vr((void *)NULL, cx, NULL, t45, t49, t51, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t57;
                goto gm_lb4;
            }
gm_lb6:;
            {
                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)0ULL));
                if (!t59) {
                    goto gm_lb7;
                }
                void * t60 = F.l0;
                uint32_t t61 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t60, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t61;
                goto gm_lb4;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 54, 19);
        }
gm_lb4:;
        gm_ts6oqppjh0ba3 t62 = F.l3;
        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&t62) + 0));
        uint8_t t64 = (uint8_t)((t63 == ((uint8_t)6ULL)));
        gm_ts6oqppjh0ba3 t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)6ULL));
        if (t64) {
            gm_l28 = ((uint8_t)1);
        } else {
            void * t66 = gm_l6;
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t66) + 432) + 2));
            uint8_t t68 = (uint8_t)!t67;
            gm_l28 = t68;
        }
        uint8_t t69 = gm_l28;
        if (t69) {
            gm_l27 = ((uint8_t)1);
        } else {
            gm_ts6oqppjh0ba3 t70 = F.l3;
            gm_t9qkh0rsooc8d t71;
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)1ULL));
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
            if (t73) {
                gm_t9qkh0rsooc8d t74 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t70) + 1));
                t73 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t74), ((uint8_t *)&t71));
            }
            uint8_t t75 = (uint8_t)(t73);
            gm_ts6oqppjh0ba3 t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76 + 1), t71);
            gm_l27 = t75;
        }
        uint8_t t77 = gm_l27;
        gm_l13 = t77;
        {
            {
                uint8_t t78 = gm_l13;
                if (!t78) {
                    goto gm_lb9;
                }
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 16));
                gm_tkpb4kplftgaa t80;
                GM_ST(uint64_t, ((uint8_t *)&t80 + 0), ((uint64_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t80 + 8), ((uint64_t)4ULL));
                GM_ST(uint64_t, ((uint8_t *)&t80 + 16), ((uint64_t)8ULL));
                uint8_t t81 = 0;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 0, ((uint8_t *)&t79))) t81 = 1;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 8, ((uint8_t *)&t79))) t81 = 1;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 16, ((uint8_t *)&t79))) t81 = 1;
                uint8_t t82 = (uint8_t)(t81);
                if (!t82) {
                    goto gm_lb9;
                }
                gm_tuglhjjmj2g58 t83 = F.l9;
                uint8_t t84 = gm_f_num_exact_7ijaaf4(GM_CONV(gm_cs2lqoac0a5ng4, t83));
                if (!t84) {
                    goto gm_lb9;
                }
                void * t85 = gm_l6;
                gm_t88rcucg1b7uk t86 = gm_l2;
                gm_tf5srh4mp4b3i t87 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l30 = t87;
                {
                    {
                        uint8_t t88 = (uint8_t)((((uint8_t *)&gm_l30))[8] != 0);
                        if (t88) {
                            goto gm_lb11;
                        }
                        gm_l29 = ((uint8_t)0);
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        gm_l29 = ((uint8_t)1);
                        goto gm_lb10;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 60, 63);
                }
gm_lb10:;
                uint8_t t89 = gm_l29;
                if (!t89) {
                    goto gm_lb9;
                }
                uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 4));
                int64_t t91 = (int64_t)t90;
                gm_l14 = t91;
                uint32_t t92 = F.l12;
                gm_l15 = t92;
                void * t93 = gm_l6;
                uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t93) + 432) + 2));
                if (t94) {
                    void * t95 = F.l0;
                    gm_t9qkh0rsooc8d t96;
                    GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)42ULL));
                    gm_l16 = t96;
                    gm_t9qkh0rsooc8d t97;
                    GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)9ULL));
                    gm_l17 = t97;
                    uint32_t t98 = F.l12;
                    gm_l18 = t98;
                    int64_t t99 = gm_l14;
                    gm_l19 = t99;
                    void * t100 = F.l0;
                    void * t101 = gm_l6;
                    void * t102 = GM_LD(void *, (((uint8_t *)t101) + 8));
                    void * t103 = (void *)(((uint8_t *)t102) + 8);
                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
                    gm_t9qkh0rsooc8d t105;
                    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)4ULL));
                    gm_b16_8 t106 = gm_f_show_kmjeh8s_s8bq5vr((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t107 = F.l1;
                    uint32_t t108 = gm_f_site_v0r04cv_s8bq5vr((void *)NULL, cx, NULL, t100, t105, t106, t107, ((uint32_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t108;
                    gm_t9qkh0rsooc8d t109 = gm_l16;
                    gm_t9qkh0rsooc8d t110 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                    gm_t9qkh0rsooc8d t111 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                    gm_t9qkh0rsooc8d t112 = gm_l17;
                    uint32_t t113 = gm_l18;
                    uint32_t t114 = gm_l20;
                    int64_t t115 = gm_l19;
                    gm_tv02ib90236ti t116;
                    GM_ST(uint8_t, (uint8_t *)&t116 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t116 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t116 + 28, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 0), t109);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 1), t110);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 2), t111);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 3), t112);
                    GM_ST(uint8_t, ((uint8_t *)&t116 + 4), ((uint8_t)1ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 8), t113);
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 12), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 16), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 20), t114);
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 24), ((uint32_t)0ULL));
                    GM_ST(int64_t, ((uint8_t *)&t116 + 32), t115);
                    uint32_t t117 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t95, &t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t118 = F.l0;
                    uint32_t t119 = F.l12;
                    int64_t t120 = gm_l14;
                    int64_t r121; bool o122 = __builtin_sub_overflow(t120, ((int64_t)1LL), &r121);
                    if (o122) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 63, 170);
                    int64_t t123 = r121;
                    gm_t9qkh0rsooc8d t124;
                    GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)12ULL));
                    uint32_t t125 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t118, t124, t119, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t125;
                }
                {
                    {
                        void * t126 = F.l0;
                        gm_t88rcucg1b7uk t127 = gm_l2;
                        gm_ts6oqppjh0ba3 t128 = F.l3;
                        uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&t128) + 0));
                        uint8_t t130 = (uint8_t)(!(t129 == ((uint8_t)6ULL)));
                        uint32_t t131 = F.l8;
                        uint32_t t132 = gm_l15;
                        gm_ts6oqppjh0ba3 t133;
                        GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)6ULL));
                        gm_t46lmulm8gaj3 t134 = gm_f_shift_simd_vv0btg0_s8bq5vr((void *)NULL, cx, NULL, t126, t127, t130, t131, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t134;
                        uint8_t t135 = (uint8_t)((((uint8_t *)&gm_l31))[8] != 0);
                        if (!t135) {
                            goto gm_lb14;
                        }
                        gm_tj2m9dbh1ekv6 t136 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l31));
                        gm_l21 = t136;
                        gm_tj2m9dbh1ekv6 t137 = gm_l21;
                        F.ret = t137;
                        goto gm_fret;
                    }
gm_lb14:;
                }
gm_lb13:;
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
        void * t138 = F.l0;
        gm_t88rcucg1b7uk t139 = gm_l2;
        gm_closure t140 = ((gm_closure){(void *)gm_f_fn_2ofimib, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t141 = gm_f_make_lanes_nvcdpmd_s8bq5vr((void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t141;
        goto gm_fret;
    }
    void * t142 = F.l0;
    gm_tj2m9dbh1ekv6 t143 = gm_l5;
    uint32_t t144 = gm_f_scalar_at_ueuf00j_s8bq5vr((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l22 = t144;
    {
        {
            void * t145 = F.l0;
            gm_t88rcucg1b7uk t146 = gm_l2;
            gm_ts6oqppjh0ba3 t147 = F.l3;
            uint32_t t148 = F.l8;
            uint32_t t149 = F.l22;
            gm_t46lmulm8gaj3 t150 = gm_f_binary_simd_s46ttnb_s8bq5vr((void *)NULL, cx, NULL, t145, t146, t147, t148, t149);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l32 = t150;
            uint8_t t151 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
            if (!t151) {
                goto gm_lb16;
            }
            gm_tj2m9dbh1ekv6 t152 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l32));
            gm_l23 = t152;
            gm_tj2m9dbh1ekv6 t153 = gm_l23;
            F.ret = t153;
            goto gm_fret;
        }
gm_lb16:;
    }
gm_lb15:;
    void * t154 = F.l0;
    gm_t88rcucg1b7uk t155 = gm_l2;
    gm_closure t156 = ((gm_closure){(void *)gm_f_fn_7bi9nr5, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t157 = gm_f_make_lanes_nvcdpmd_s8bq5vr((void *)NULL, cx, NULL, t154, t155, t156);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t157;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_binary_r8736l2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_tj2m9dbh1ekv6 a4, gm_tj2m9dbh1ekv6 a5) {
    struct gm_fr_vector_binary_r8736l2 F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    gm_tj2m9dbh1ekv6 gm_l5; /* y */
    void * gm_l6; /* g */
    uint32_t gm_l10; /* v */
    uint32_t gm_l11; /* a */
    uint8_t gm_l13; /* plain */
    int64_t gm_l14; /* bits */
    uint32_t gm_l15; /* count */
    gm_t9qkh0rsooc8d gm_l16; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l17; /* <tmp> */
    uint32_t gm_l18; /* <tmp> */
    int64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    gm_tj2m9dbh1ekv6 gm_l21; /* r */
    gm_tj2m9dbh1ekv6 gm_l23; /* r */
    GM_STACK_CHECK(&F, 904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_tqcc6dmlne11b gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    gm_tf5srh4mp4b3i gm_l30;
    gm_t46lmulm8gaj3 gm_l31;
    gm_t46lmulm8gaj3 gm_l32;
    void * t18 = F.l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    gm_l6 = t19;
    void * t20 = gm_l6;
    gm_t88rcucg1b7uk t21 = gm_l2;
    gm_tismvprs8r13f t22;
    gm_f_lanes_of_g09btv8_sso7d0d((void *)&t22, (void *)NULL, cx, NULL, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t22;
    void * t23 = F.l0;
    gm_tj2m9dbh1ekv6 t24 = gm_l4;
    uint32_t t25 = gm_f_scalar_at_ueuf00j_sso7d0d((void *)NULL, cx, NULL, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l8 = t25;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
            if (!t27) {
                goto gm_lb2;
            }
            gm_l25 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l25 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 51, 8);
    }
gm_lb1:;
    uint8_t t28 = gm_l25;
    if (t28) {
        gm_l24 = ((uint8_t)1);
    } else {
        gm_ts6oqppjh0ba3 t29 = F.l3;
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
        uint8_t t31 = (uint8_t)((t30 == ((uint8_t)6ULL)));
        gm_ts6oqppjh0ba3 t32;
        GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)6ULL));
        gm_l24 = t31;
    }
    uint8_t t33 = gm_l24;
    if (t33) {
        void * t34 = gm_l6;
        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
        gm_f_num_of_422e9hl_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
        if (t36) {
            gm_tuglhjjmj2g58 t37 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l26));
            F.l9 = t37;
        } else {
            gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 53, 34);
        }
        {
            {
                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                if (!t39) {
                    goto gm_lb5;
                }
                uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                gm_l10 = t40;
                uint32_t t41 = gm_l10;
                F.l12 = t41;
                goto gm_lb4;
            }
gm_lb5:;
            {
                uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
                if (!t43) {
                    goto gm_lb6;
                }
                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                gm_l11 = t44;
                void * t45 = F.l0;
                void * t46 = F.l0;
                uint32_t t47 = gm_l11;
                gm_t9qkh0rsooc8d t48;
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
                uint32_t t49 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t46, t48, t47, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t50 = F.l0;
                uint32_t t51 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t50, ((int64_t)-1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t52 = F.l0;
                uint32_t t53 = gm_l11;
                gm_t9qkh0rsooc8d t54;
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)7ULL));
                uint32_t t55 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t52, t54, t53, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                uint32_t t57 = gm_f_choose_sjtkeck_sso7d0d((void *)NULL, cx, NULL, t45, t49, t51, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t57;
                goto gm_lb4;
            }
gm_lb6:;
            {
                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)0ULL));
                if (!t59) {
                    goto gm_lb7;
                }
                void * t60 = F.l0;
                uint32_t t61 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t60, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t61;
                goto gm_lb4;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 54, 19);
        }
gm_lb4:;
        gm_ts6oqppjh0ba3 t62 = F.l3;
        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&t62) + 0));
        uint8_t t64 = (uint8_t)((t63 == ((uint8_t)6ULL)));
        gm_ts6oqppjh0ba3 t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)6ULL));
        if (t64) {
            gm_l28 = ((uint8_t)1);
        } else {
            void * t66 = gm_l6;
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t66) + 432) + 2));
            uint8_t t68 = (uint8_t)!t67;
            gm_l28 = t68;
        }
        uint8_t t69 = gm_l28;
        if (t69) {
            gm_l27 = ((uint8_t)1);
        } else {
            gm_ts6oqppjh0ba3 t70 = F.l3;
            gm_t9qkh0rsooc8d t71;
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)1ULL));
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
            if (t73) {
                gm_t9qkh0rsooc8d t74 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t70) + 1));
                t73 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t74), ((uint8_t *)&t71));
            }
            uint8_t t75 = (uint8_t)(t73);
            gm_ts6oqppjh0ba3 t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76 + 1), t71);
            gm_l27 = t75;
        }
        uint8_t t77 = gm_l27;
        gm_l13 = t77;
        {
            {
                uint8_t t78 = gm_l13;
                if (!t78) {
                    goto gm_lb9;
                }
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 16));
                gm_tkpb4kplftgaa t80;
                GM_ST(uint64_t, ((uint8_t *)&t80 + 0), ((uint64_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t80 + 8), ((uint64_t)4ULL));
                GM_ST(uint64_t, ((uint8_t *)&t80 + 16), ((uint64_t)8ULL));
                uint8_t t81 = 0;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 0, ((uint8_t *)&t79))) t81 = 1;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 8, ((uint8_t *)&t79))) t81 = 1;
                if (gm_eqb2nno7n67r(((uint8_t *)&t80) + 16, ((uint8_t *)&t79))) t81 = 1;
                uint8_t t82 = (uint8_t)(t81);
                if (!t82) {
                    goto gm_lb9;
                }
                gm_tuglhjjmj2g58 t83 = F.l9;
                uint8_t t84 = gm_f_num_exact_7ijaaf4(GM_CONV(gm_cs2lqoac0a5ng4, t83));
                if (!t84) {
                    goto gm_lb9;
                }
                void * t85 = gm_l6;
                gm_t88rcucg1b7uk t86 = gm_l2;
                gm_tf5srh4mp4b3i t87 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l30 = t87;
                {
                    {
                        uint8_t t88 = (uint8_t)((((uint8_t *)&gm_l30))[8] != 0);
                        if (t88) {
                            goto gm_lb11;
                        }
                        gm_l29 = ((uint8_t)0);
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        gm_l29 = ((uint8_t)1);
                        goto gm_lb10;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 60, 63);
                }
gm_lb10:;
                uint8_t t89 = gm_l29;
                if (!t89) {
                    goto gm_lb9;
                }
                uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 4));
                int64_t t91 = (int64_t)t90;
                gm_l14 = t91;
                uint32_t t92 = F.l12;
                gm_l15 = t92;
                void * t93 = gm_l6;
                uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t93) + 432) + 2));
                if (t94) {
                    void * t95 = F.l0;
                    gm_t9qkh0rsooc8d t96;
                    GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)42ULL));
                    gm_l16 = t96;
                    gm_t9qkh0rsooc8d t97;
                    GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)9ULL));
                    gm_l17 = t97;
                    uint32_t t98 = F.l12;
                    gm_l18 = t98;
                    int64_t t99 = gm_l14;
                    gm_l19 = t99;
                    void * t100 = F.l0;
                    void * t101 = gm_l6;
                    void * t102 = GM_LD(void *, (((uint8_t *)t101) + 8));
                    void * t103 = (void *)(((uint8_t *)t102) + 8);
                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
                    gm_t9qkh0rsooc8d t105;
                    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)4ULL));
                    gm_b16_8 t106 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t107 = F.l1;
                    uint32_t t108 = gm_f_site_v0r04cv_sso7d0d((void *)NULL, cx, NULL, t100, t105, t106, t107, ((uint32_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t108;
                    gm_t9qkh0rsooc8d t109 = gm_l16;
                    gm_t9qkh0rsooc8d t110 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                    gm_t9qkh0rsooc8d t111 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                    gm_t9qkh0rsooc8d t112 = gm_l17;
                    uint32_t t113 = gm_l18;
                    uint32_t t114 = gm_l20;
                    int64_t t115 = gm_l19;
                    gm_tv02ib90236ti t116;
                    GM_ST(uint8_t, (uint8_t *)&t116 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t116 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t116 + 28, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 0), t109);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 1), t110);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 2), t111);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 3), t112);
                    GM_ST(uint8_t, ((uint8_t *)&t116 + 4), ((uint8_t)1ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 8), t113);
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 12), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 16), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 20), t114);
                    GM_ST(uint32_t, ((uint8_t *)&t116 + 24), ((uint32_t)0ULL));
                    GM_ST(int64_t, ((uint8_t *)&t116 + 32), t115);
                    uint32_t t117 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t95, &t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t118 = F.l0;
                    uint32_t t119 = F.l12;
                    int64_t t120 = gm_l14;
                    int64_t r121; bool o122 = __builtin_sub_overflow(t120, ((int64_t)1LL), &r121);
                    if (o122) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 63, 170);
                    int64_t t123 = r121;
                    gm_t9qkh0rsooc8d t124;
                    GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)12ULL));
                    uint32_t t125 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t118, t124, t119, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t125;
                }
                {
                    {
                        void * t126 = F.l0;
                        gm_t88rcucg1b7uk t127 = gm_l2;
                        gm_ts6oqppjh0ba3 t128 = F.l3;
                        uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&t128) + 0));
                        uint8_t t130 = (uint8_t)(!(t129 == ((uint8_t)6ULL)));
                        uint32_t t131 = F.l8;
                        uint32_t t132 = gm_l15;
                        gm_ts6oqppjh0ba3 t133;
                        GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)6ULL));
                        gm_t46lmulm8gaj3 t134 = gm_f_shift_simd_vv0btg0_sso7d0d((void *)NULL, cx, NULL, t126, t127, t130, t131, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t134;
                        uint8_t t135 = (uint8_t)((((uint8_t *)&gm_l31))[8] != 0);
                        if (!t135) {
                            goto gm_lb14;
                        }
                        gm_tj2m9dbh1ekv6 t136 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l31));
                        gm_l21 = t136;
                        gm_tj2m9dbh1ekv6 t137 = gm_l21;
                        F.ret = t137;
                        goto gm_fret;
                    }
gm_lb14:;
                }
gm_lb13:;
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
        void * t138 = F.l0;
        gm_t88rcucg1b7uk t139 = gm_l2;
        gm_closure t140 = ((gm_closure){(void *)gm_f_fn_2ofimib, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t141 = gm_f_make_lanes_nvcdpmd_sso7d0d((void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t141;
        goto gm_fret;
    }
    void * t142 = F.l0;
    gm_tj2m9dbh1ekv6 t143 = gm_l5;
    uint32_t t144 = gm_f_scalar_at_ueuf00j_sso7d0d((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l22 = t144;
    {
        {
            void * t145 = F.l0;
            gm_t88rcucg1b7uk t146 = gm_l2;
            gm_ts6oqppjh0ba3 t147 = F.l3;
            uint32_t t148 = F.l8;
            uint32_t t149 = F.l22;
            gm_t46lmulm8gaj3 t150 = gm_f_binary_simd_s46ttnb_sso7d0d((void *)NULL, cx, NULL, t145, t146, t147, t148, t149);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l32 = t150;
            uint8_t t151 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
            if (!t151) {
                goto gm_lb16;
            }
            gm_tj2m9dbh1ekv6 t152 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l32));
            gm_l23 = t152;
            gm_tj2m9dbh1ekv6 t153 = gm_l23;
            F.ret = t153;
            goto gm_fret;
        }
gm_lb16:;
    }
gm_lb15:;
    void * t154 = F.l0;
    gm_t88rcucg1b7uk t155 = gm_l2;
    gm_closure t156 = ((gm_closure){(void *)gm_f_fn_7bi9nr5, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t157 = gm_f_make_lanes_nvcdpmd_sso7d0d((void *)NULL, cx, NULL, t154, t155, t156);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t157;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_builtin_a4muisf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_vector_builtin_a4muisf F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l4; /* tys */
    gm_b16_8 gm_l5; /* vals */
    gm_b16_8 gm_l6; /* lanes */
    void * gm_l7; /* g */
    gm_t88rcucg1b7uk gm_l8; /* vt */
    uint32_t gm_l11; /* p */
    gm_t46lmulm8gaj3 gm_l13; /* simd */
    gm_tj2m9dbh1ekv6 gm_l14; /* r */
    gm_t9qkh0rsooc8d gm_l19; /* lop */
    gm_closure gm_l22; /* one */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* k */
    uint32_t gm_l26; /* res */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* j */
    uint64_t gm_l30; /* k */
    uint32_t gm_l31; /* from */
    uint8_t gm_l33; /* load_ */
    uint32_t gm_l34; /* p */
    uint32_t gm_l35; /* n */
    gm_t9qkh0rsooc8d gm_l36; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l37; /* <tmp> */
    uint32_t gm_l38; /* <tmp> */
    int64_t gm_l39; /* <tmp> */
    uint32_t gm_l40; /* <tmp> */
    uint32_t gm_l41; /* res */
    GM_STACK_CHECK(&F, 2357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tj2m9dbh1ekv6 gm_l42;
    gm_t2lqu8jsj511d gm_l43;
    uint64_t gm_l44;
    gm_tcc1rq4n1avb2 gm_l45;
    gm_b16_8 gm_l46;
    {
        void * t77 = F.l0;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        gm_l7 = t78;
        gm_t15hmfia7l7vj t79 = F.l3;
        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
        uint8_t t81 = (uint8_t)((t80 == ((uint8_t)62ULL)));
        gm_t15hmfia7l7vj t82;
        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)62ULL));
        if (t81) {
            gm_t88rcucg1b7uk t83 = gm_l2;
            gm_l8 = t83;
        } else {
            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t85, gm_srcj2p0e46c0b51, 83, 39);
            gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t84) + (uintptr_t)((uint64_t)0ULL) * 4));
            gm_l8 = t86;
        }
        void * t87 = gm_l7;
        gm_t88rcucg1b7uk t88 = gm_l8;
        gm_tismvprs8r13f t89;
        gm_f_lanes_of_g09btv8((void *)&t89, (void *)NULL, cx, NULL, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t89;
        gm_t15hmfia7l7vj t90 = F.l3;
        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&t90) + 0));
        uint8_t t92 = (uint8_t)((t91 == ((uint8_t)62ULL)));
        gm_t15hmfia7l7vj t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)62ULL));
        if (t92) {
            F.l10 = ((uint32_t)4294967295ULL);
        } else {
            void * t94 = F.l0;
            void * t95 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t96, gm_srcj2p0e46c0b51, 85, 53);
            gm_tj2m9dbh1ekv6 t97 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t95) + (uintptr_t)((uint64_t)0ULL) * 8));
            uint32_t t98 = gm_f_scalar_at_ueuf00j((void *)NULL, cx, NULL, t94, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l10 = t98;
        }
        {
            {
                uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t100 = (t99 > ((uint64_t)1ULL));
                if (!t100) {
                    goto gm_lb2;
                }
                void * t101 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8) + 0));
                uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                if (!t104) {
                    goto gm_lb2;
                }
                uint32_t t105 = GM_LD(uint32_t, ((((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8) + 4));
                gm_l11 = t105;
                uint32_t t106 = gm_l11;
                F.l12 = t106;
                goto gm_lb1;
            }
gm_lb2:;
            F.l12 = ((uint32_t)4294967295ULL);
        }
gm_lb1:;
        {
            {
                {
                    {
                        uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)41ULL));
                        if (!t108) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t110 = (uint8_t)(t109 == ((uint8_t)42ULL));
                        if (!t110) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t112 = (uint8_t)(t111 == ((uint8_t)43ULL));
                        if (!t112) {
                            goto gm_lb8;
                        }
                        goto gm_lb5;
                    }
gm_lb8:;
                    {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)44ULL));
                        if (!t114) {
                            goto gm_lb9;
                        }
                        goto gm_lb5;
                    }
gm_lb9:;
                    {
                        uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t116 = (uint8_t)(t115 == ((uint8_t)45ULL));
                        if (!t116) {
                            goto gm_lb10;
                        }
                        goto gm_lb5;
                    }
gm_lb10:;
                    {
                        uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t118 = (uint8_t)(t117 == ((uint8_t)46ULL));
                        if (!t118) {
                            goto gm_lb11;
                        }
                        goto gm_lb5;
                    }
gm_lb11:;
                    goto gm_lb4;
                }
gm_lb5:;
                void * t119 = F.l0;
                gm_t88rcucg1b7uk t120 = gm_l2;
                gm_t88rcucg1b7uk t121 = gm_l8;
                gm_t15hmfia7l7vj t122 = F.l3;
                uint32_t t123 = F.l10;
                uint32_t t124 = F.l12;
                gm_t46lmulm8gaj3 t125 = gm_f_compare_simd_r8hjr61((void *)NULL, cx, NULL, t119, t120, t121, t122, t123, t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t125;
                goto gm_lb3;
            }
gm_lb4:;
            {
                {
                    {
                        uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t127 = (uint8_t)(t126 == ((uint8_t)50ULL));
                        if (!t127) {
                            goto gm_lb14;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    {
                        uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t129 = (uint8_t)(t128 == ((uint8_t)51ULL));
                        if (!t129) {
                            goto gm_lb15;
                        }
                        goto gm_lb13;
                    }
gm_lb15:;
                    {
                        uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t131 = (uint8_t)(t130 == ((uint8_t)53ULL));
                        if (!t131) {
                            goto gm_lb16;
                        }
                        goto gm_lb13;
                    }
gm_lb16:;
                    goto gm_lb12;
                }
gm_lb13:;
                void * t132 = F.l0;
                gm_t88rcucg1b7uk t133 = gm_l2;
                gm_t15hmfia7l7vj t134 = F.l3;
                uint64_t t135 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                uint32_t t136 = F.l10;
                gm_t46lmulm8gaj3 t137 = gm_f_mask_simd_n4ds4rk((void *)NULL, cx, NULL, t132, t133, t134, t135, t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t137;
                goto gm_lb3;
            }
gm_lb12:;
            {
                uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t139 = (uint8_t)(t138 == ((uint8_t)54ULL));
                if (!t139) {
                    goto gm_lb17;
                }
                void * t140 = F.l0;
                gm_t88rcucg1b7uk t141 = gm_l2;
                uint32_t t142 = F.l10;
                uint32_t t143 = F.l12;
                void * t144 = F.l0;
                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t146, gm_srcj2p0e46c0b51, 90, 56);
                gm_tj2m9dbh1ekv6 t147 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t145) + (uintptr_t)((uint64_t)2ULL) * 8));
                uint32_t t148 = gm_f_scalar_at_ueuf00j((void *)NULL, cx, NULL, t144, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t46lmulm8gaj3 t149 = gm_f_select_simd_k0r1eov((void *)NULL, cx, NULL, t140, t141, t142, t143, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t149;
                goto gm_lb3;
            }
gm_lb17:;
            {
                {
                    {
                        uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t151 = (uint8_t)(t150 == ((uint8_t)55ULL));
                        if (!t151) {
                            goto gm_lb20;
                        }
                        goto gm_lb19;
                    }
gm_lb20:;
                    {
                        uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t153 = (uint8_t)(t152 == ((uint8_t)56ULL));
                        if (!t153) {
                            goto gm_lb21;
                        }
                        goto gm_lb19;
                    }
gm_lb21:;
                    goto gm_lb18;
                }
gm_lb19:;
                void * t154 = F.l0;
                gm_t88rcucg1b7uk t155 = gm_l2;
                gm_t15hmfia7l7vj t156 = F.l3;
                uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&t156) + 0));
                uint8_t t158 = (uint8_t)((t157 == ((uint8_t)55ULL)));
                uint32_t t159 = F.l10;
                uint32_t t160 = F.l12;
                gm_t15hmfia7l7vj t161;
                GM_ST(uint8_t, (uint8_t *)&t161 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t161 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t161 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t161 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t161 + 0), ((uint8_t)55ULL));
                gm_t46lmulm8gaj3 t162 = gm_f_least_simd_kgm95at((void *)NULL, cx, NULL, t154, t155, t158, t159, t160);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t162;
                goto gm_lb3;
            }
gm_lb18:;
            {
                uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t164 = (uint8_t)(t163 == ((uint8_t)57ULL));
                if (!t164) {
                    goto gm_lb22;
                }
                void * t165 = F.l0;
                gm_t88rcucg1b7uk t166 = gm_l2;
                uint32_t t167 = F.l10;
                gm_t46lmulm8gaj3 t168 = gm_f_map_simd_lc14o5p((void *)NULL, cx, NULL, t165, t166, ((uint8_t)0), t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t168;
                goto gm_lb3;
            }
gm_lb22:;
            {
                uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t170 = (uint8_t)(t169 == ((uint8_t)59ULL));
                if (!t170) {
                    goto gm_lb23;
                }
                uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)&F.l3) + 4) + 0));
                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)0ULL));
                if (!t172) {
                    goto gm_lb23;
                }
                void * t173 = F.l0;
                gm_t88rcucg1b7uk t174 = gm_l2;
                uint32_t t175 = F.l10;
                gm_t46lmulm8gaj3 t176 = gm_f_map_simd_lc14o5p((void *)NULL, cx, NULL, t173, t174, ((uint8_t)1), t175);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t176;
                goto gm_lb3;
            }
gm_lb23:;
            {
                uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t178 = (uint8_t)(t177 == ((uint8_t)60ULL));
                if (!t178) {
                    goto gm_lb24;
                }
                void * t179 = F.l0;
                gm_t88rcucg1b7uk t180 = gm_l2;
                gm_t88rcucg1b7uk t181 = gm_l8;
                uint32_t t182 = F.l10;
                uint32_t t183 = F.l12;
                gm_b16_8 t184 = gm_l6;
                gm_t46lmulm8gaj3 t185 = gm_f_shuffle_simd_cok22be((void *)NULL, cx, NULL, t179, t180, t181, t182, t183, t184);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t185;
                goto gm_lb3;
            }
gm_lb24:;
            {
                gm_t46lmulm8gaj3 t186;
                memset(&t186, 0, sizeof t186);
                gm_l13 = t186;
                goto gm_lb3;
            }
gm_lb25:;
            gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 87, 18);
        }
gm_lb3:;
    }
    {
        {
            {
                uint8_t t187 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                if (!t187) {
                    goto gm_lb27;
                }
                gm_tj2m9dbh1ekv6 t188 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l13));
                gm_l14 = t188;
                gm_tj2m9dbh1ekv6 t189 = gm_l14;
                F.ret = t189;
                goto gm_fret;
            }
gm_lb27:;
        }
gm_lb26:;
        void * t190 = F.l0;
        uint32_t t191 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t190, ((uint64_t)16ULL), ((uint64_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t191;
        {
            {
                {
                    {
                        {
                            uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t193 = (uint8_t)(t192 == ((uint8_t)41ULL));
                            if (!t193) {
                                goto gm_lb31;
                            }
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t195 = (uint8_t)(t194 == ((uint8_t)42ULL));
                            if (!t195) {
                                goto gm_lb32;
                            }
                            goto gm_lb30;
                        }
gm_lb32:;
                        {
                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)43ULL));
                            if (!t197) {
                                goto gm_lb33;
                            }
                            goto gm_lb30;
                        }
gm_lb33:;
                        {
                            uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t199 = (uint8_t)(t198 == ((uint8_t)44ULL));
                            if (!t199) {
                                goto gm_lb34;
                            }
                            goto gm_lb30;
                        }
gm_lb34:;
                        {
                            uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t201 = (uint8_t)(t200 == ((uint8_t)45ULL));
                            if (!t201) {
                                goto gm_lb35;
                            }
                            goto gm_lb30;
                        }
gm_lb35:;
                        {
                            uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t203 = (uint8_t)(t202 == ((uint8_t)46ULL));
                            if (!t203) {
                                goto gm_lb36;
                            }
                            goto gm_lb30;
                        }
gm_lb36:;
                        goto gm_lb29;
                    }
gm_lb30:;
                    void * t204 = F.l0;
                    gm_t88rcucg1b7uk t205 = gm_l2;
                    gm_closure t206 = ((gm_closure){(void *)gm_f_fn_gcjmoi6, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t207 = gm_f_make_lanes_nvcdpmd((void *)NULL, cx, NULL, t204, t205, t206);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t207;
                    goto gm_lb28;
                }
gm_lb29:;
                {
                    {
                        {
                            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t209 = (uint8_t)(t208 == ((uint8_t)47ULL));
                            if (!t209) {
                                goto gm_lb39;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t211 = (uint8_t)(t210 == ((uint8_t)48ULL));
                            if (!t211) {
                                goto gm_lb40;
                            }
                            goto gm_lb38;
                        }
gm_lb40:;
                        {
                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)49ULL));
                            if (!t213) {
                                goto gm_lb41;
                            }
                            goto gm_lb38;
                        }
gm_lb41:;
                        goto gm_lb37;
                    }
gm_lb38:;
                    void * t214 = F.l0;
                    gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                    uint32_t t216 = F.l15;
                    void * t217 = F.l0;
                    void * t218 = (void *)((uint8_t *)&F.l9);
                    uint32_t t219 = F.l10;
                    void * t220 = F.l0;
                    uint32_t t221 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t220, ((int64_t)0LL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tj2m9dbh1ekv6 t222 = gm_f_lane_at_8ocbjeu((void *)NULL, cx, NULL, t217, t218, t219, t221);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t223 = gm_f_store_at_eiiu6iu((void *)NULL, cx, NULL, t214, t215, t216, t222, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t224 = F.l0;
                    uint64_t t225 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    uint64_t x228 = t225;
                    uint64_t r226 = (uint64_t)(x228 - ((uint64_t)1ULL)); bool o227 = r226 > x228;
                    if (o227) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 114, 25);
                    uint64_t t229 = r226;
                    gm_closure t230 = ((gm_closure){(void *)gm_f_fn_r7b36nr, (void *)&F.h, cx});
                    gm_b0_1 t231 = gm_f_each_lane_t007dc0((void *)NULL, cx, NULL, t224, t229, t230);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t232 = F.l0;
                    gm_t88rcucg1b7uk t233 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                    uint32_t t234 = F.l15;
                    gm_tj2m9dbh1ekv6 t235 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t232, t233, t234, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t235;
                    goto gm_lb28;
                }
gm_lb37:;
            }
            {
                {
                    {
                        {
                            uint8_t t236 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t237 = (uint8_t)(t236 == ((uint8_t)50ULL));
                            if (!t237) {
                                goto gm_lb44;
                            }
                            goto gm_lb43;
                        }
gm_lb44:;
                        {
                            uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t239 = (uint8_t)(t238 == ((uint8_t)51ULL));
                            if (!t239) {
                                goto gm_lb45;
                            }
                            goto gm_lb43;
                        }
gm_lb45:;
                        {
                            uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t241 = (uint8_t)(t240 == ((uint8_t)52ULL));
                            if (!t241) {
                                goto gm_lb46;
                            }
                            goto gm_lb43;
                        }
gm_lb46:;
                        {
                            uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t243 = (uint8_t)(t242 == ((uint8_t)53ULL));
                            if (!t243) {
                                goto gm_lb47;
                            }
                            goto gm_lb43;
                        }
gm_lb47:;
                        goto gm_lb42;
                    }
gm_lb43:;
                    void * t244 = F.l0;
                    gm_t88rcucg1b7uk t245 = gm_l2;
                    gm_t15hmfia7l7vj t246 = F.l3;
                    uint64_t t247 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    uint32_t t248 = F.l10;
                    gm_tj2m9dbh1ekv6 t249 = gm_f_mask_op_jsk34hg((void *)NULL, cx, NULL, t244, t245, t246, t247, t248);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t249;
                    goto gm_lb28;
                }
gm_lb42:;
                {
                    uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)54ULL));
                    if (!t251) {
                        goto gm_lb48;
                    }
                    void * t252 = gm_l7;
                    gm_t88rcucg1b7uk t253 = gm_l2;
                    gm_tismvprs8r13f t254;
                    gm_f_lanes_of_g09btv8((void *)&t254, (void *)NULL, cx, NULL, t252, t253);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t254;
                    void * t255 = F.l0;
                    void * t256 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t257, gm_srcj2p0e46c0b51, 124, 31);
                    gm_tj2m9dbh1ekv6 t258 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t256) + (uintptr_t)((uint64_t)2ULL) * 8));
                    uint32_t t259 = gm_f_scalar_at_ueuf00j((void *)NULL, cx, NULL, t255, t258);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l17 = t259;
                    void * t260 = F.l0;
                    gm_t88rcucg1b7uk t261 = gm_l2;
                    gm_closure t262 = ((gm_closure){(void *)gm_f_fn_cua61rt, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t263 = gm_f_make_lanes_nvcdpmd((void *)NULL, cx, NULL, t260, t261, t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t263;
                    goto gm_lb28;
                }
gm_lb48:;
                {
                    {
                        {
                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t265 = (uint8_t)(t264 == ((uint8_t)55ULL));
                            if (!t265) {
                                goto gm_lb51;
                            }
                            goto gm_lb50;
                        }
gm_lb51:;
                        {
                            uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t267 = (uint8_t)(t266 == ((uint8_t)56ULL));
                            if (!t267) {
                                goto gm_lb52;
                            }
                            goto gm_lb50;
                        }
gm_lb52:;
                        goto gm_lb49;
                    }
gm_lb50:;
                    void * t268 = F.l0;
                    gm_t88rcucg1b7uk t269 = gm_l2;
                    gm_closure t270 = ((gm_closure){(void *)gm_f_fn_jh7nc06, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t271 = gm_f_make_lanes_nvcdpmd((void *)NULL, cx, NULL, t268, t269, t270);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t271;
                    goto gm_lb28;
                }
gm_lb49:;
            }
            {
                {
                    {
                        {
                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t273 = (uint8_t)(t272 == ((uint8_t)57ULL));
                            if (!t273) {
                                goto gm_lb55;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                        {
                            uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)58ULL));
                            if (!t275) {
                                goto gm_lb56;
                            }
                            goto gm_lb54;
                        }
gm_lb56:;
                        {
                            uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)59ULL));
                            if (!t277) {
                                goto gm_lb57;
                            }
                            goto gm_lb54;
                        }
gm_lb57:;
                        goto gm_lb53;
                    }
gm_lb54:;
                    void * t278 = gm_l7;
                    gm_t88rcucg1b7uk t279 = gm_l2;
                    gm_tismvprs8r13f t280;
                    gm_f_lanes_of_g09btv8((void *)&t280, (void *)NULL, cx, NULL, t278, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l18 = t280;
                    {
                        {
                            uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t282 = (uint8_t)(t281 == ((uint8_t)57ULL));
                            if (!t282) {
                                goto gm_lb59;
                            }
                            gm_t15hmfia7l7vj t283;
                            GM_ST(uint8_t, (uint8_t *)&t283 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t283 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t283 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t283 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t283 + 0), ((uint8_t)20ULL));
                            F.l20 = t283;
                            goto gm_lb58;
                        }
gm_lb59:;
                        {
                            uint8_t t284 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t285 = (uint8_t)(t284 == ((uint8_t)58ULL));
                            if (!t285) {
                                goto gm_lb60;
                            }
                            gm_t15hmfia7l7vj t286;
                            GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t286 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)1ULL));
                            F.l20 = t286;
                            goto gm_lb58;
                        }
gm_lb60:;
                        {
                            uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t288 = (uint8_t)(t287 == ((uint8_t)59ULL));
                            if (!t288) {
                                goto gm_lb61;
                            }
                            gm_t9qkh0rsooc8d t289 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 4));
                            gm_l19 = t289;
                            gm_t9qkh0rsooc8d t290 = gm_l19;
                            gm_t15hmfia7l7vj t291 = gm_f_lane_scalar_hgnqjfe(t290);
                            F.l20 = t291;
                            goto gm_lb58;
                        }
gm_lb61:;
                        {
                            gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 134, 22);
                        }
gm_lb62:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 130, 38);
                    }
gm_lb58:;
                    void * t292 = F.l0;
                    gm_t88rcucg1b7uk t293 = gm_l2;
                    uint32_t t294 = gm_f_temp_slot_3guqtdo((void *)NULL, cx, NULL, t292, t293);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t294;
                    gm_closure t295 = ((gm_closure){(void *)gm_f_one_muppb3k, (void *)&F.h, cx});
                    gm_l22 = t295;
                    gm_l24 = ((uint64_t)0ULL);
                    uint64_t t296 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    gm_l23 = t296;
                    {
                        for (;;) {
                            uint64_t t298 = gm_l24;
                            uint64_t t299 = gm_l23;
                            uint8_t t300 = (t298 < t299);
                            if (!t300) {
                                goto gm_lb63;
                            }
                            {
                                {
                                    {
                                        uint64_t t301 = gm_l24;
                                        gm_l25 = t301;
                                        gm_closure t302 = gm_l22;
                                        void * t303 = F.l0;
                                        uint64_t t304 = gm_l25;
                                        if (!((uint64_t)(t304) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 138, 41);
                                        int64_t t305 = (int64_t)t304;
                                        uint32_t t306 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t303, t305);
                                        if (gm_unw.kind) {
                                            goto gm_ll297;
                                        }
                                        gm_closure t307 = t302;
                                        gm_node *ccx308 = t307.cx;
                                        gm_node cn309; { gm_node *f = gm_find(cx, 587034433); if (f) { cn309 = *f; cn309.next = ccx308; ccx308 = &cn309; } }
                                        gm_node cn310; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn310 = *f; cn310.next = ccx308; ccx308 = &cn310; } }
                                        void * t311 = t307.code;
                                        gm_b0_1 t312;
                                        if (GM_PTR_TAGGED(t311)) {
                                            ((void (*)(uint32_t))GM_PTR_UNTAG(t311))(t306);
                                        } else {
                                            t312 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t311)(t307.env, ccx308, NULL, t306);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll297;
                                        }
                                        goto gm_lb66;
                                    }
gm_lb67:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 138, 13);
                                }
gm_lb66:;
                            }
gm_lb65:;
                            uint64_t t313 = gm_l24;
                            uint64_t t314 = (uint64_t)((uint64_t)t313 + (uint64_t)((uint64_t)1ULL));
                            gm_l24 = t314;
                        }
                    }
                    goto gm_ls315;
gm_ll297:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb63; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb65; }
                    }
                    goto gm_lad;
gm_ls315:;
gm_lb63:;
                    uint32_t t316 = F.l21;
                    gm_tj2m9dbh1ekv6 t317;
                    GM_ST(uint8_t, (uint8_t *)&t317 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t317 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t317 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t317 + 4), t316);
                    gm_l42 = t317;
                    goto gm_lb28;
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)60ULL));
                    if (!t319) {
                        goto gm_lb68;
                    }
                    void * t320 = F.l0;
                    gm_t88rcucg1b7uk t321 = gm_l2;
                    uint32_t t322 = gm_f_temp_slot_3guqtdo((void *)NULL, cx, NULL, t320, t321);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t322;
                    gm_b16_8 t323 = gm_l6;
                    gm_l27 = t323;
                    gm_l28 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t325 = gm_l28;
                            uint64_t t326 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint8_t t327 = (t325 < t326);
                            if (!t327) {
                                goto gm_lb69;
                            }
                            {
                                uint64_t t328 = gm_l28;
                                void * t329 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                uint64_t t331 = gm_l28;
                                uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)t329) + (uintptr_t)t331 * 8));
                                gm_t2lqu8jsj511d t333;
                                GM_ST(uint64_t, ((uint8_t *)&t333 + 0), t328);
                                GM_ST(uint64_t, ((uint8_t *)&t333 + 8), t332);
                                gm_l43 = t333;
                                {
                                    {
                                        uint64_t t334 = GM_LD(uint64_t, ((uint8_t *)&gm_l43));
                                        gm_l29 = t334;
                                        uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                        gm_l30 = t335;
                                        uint64_t t336 = gm_l30;
                                        uint64_t t337 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                                        uint8_t t338 = (t336 >= t337);
                                        if (t338) {
                                            uint32_t t339 = F.l12;
                                            gm_l31 = t339;
                                        } else {
                                            uint32_t t340 = F.l10;
                                            gm_l31 = t340;
                                        }
                                        void * t341 = F.l0;
                                        gm_t88rcucg1b7uk t342 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                                        void * t343 = F.l0;
                                        uint32_t t344 = gm_l26;
                                        uint64_t t345 = gm_l29;
                                        uint64_t t346 = (uint64_t)t345;
                                        uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 16));
                                        uint64_t r348; bool o349 = __builtin_mul_overflow(t346, t347, &r348);
                                        if (o349) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 145, 50);
                                        uint64_t t350 = r348;
                                        uint32_t t351 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t343, t344, t350);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        void * t352 = F.l0;
                                        gm_t88rcucg1b7uk t353 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                                        uint32_t t354 = gm_l31;
                                        uint64_t t355 = gm_l30;
                                        uint64_t t356 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                                        if (t356 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 145, 93);
                                        uint64_t t357 = (uint64_t)(t355 % t356);
                                        uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 16));
                                        uint64_t r359; bool o360 = __builtin_mul_overflow(t357, t358, &r359);
                                        if (o360) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 145, 93);
                                        uint64_t t361 = r359;
                                        gm_tj2m9dbh1ekv6 t362 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t352, t353, t354, t361);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        gm_b0_1 t363 = gm_f_store_at_eiiu6iu((void *)NULL, cx, NULL, t341, t342, t351, t362, ((uint64_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        goto gm_lb72;
                                    }
gm_lb73:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 143, 13);
                                }
gm_lb72:;
                            }
gm_lb71:;
                            uint64_t t364 = gm_l28;
                            uint64_t t365 = (uint64_t)((uint64_t)t364 + (uint64_t)((uint64_t)1ULL));
                            gm_l28 = t365;
                        }
                    }
                    goto gm_ls366;
gm_ll324:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb69; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb71; }
                    }
                    goto gm_lad;
gm_ls366:;
gm_lb69:;
                    uint32_t t367 = gm_l26;
                    gm_tj2m9dbh1ekv6 t368;
                    GM_ST(uint8_t, (uint8_t *)&t368 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t368 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t368 + 4), t367);
                    gm_l42 = t368;
                    goto gm_lb28;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)61ULL));
                    if (!t370) {
                        goto gm_lb74;
                    }
                    void * t371 = gm_l7;
                    void * t372 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t373 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t373)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t373, gm_srcj2p0e46c0b51, 150, 30);
                    gm_t88rcucg1b7uk t374 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t372) + (uintptr_t)((uint64_t)1ULL) * 4));
                    gm_tismvprs8r13f t375;
                    gm_f_lanes_of_g09btv8((void *)&t375, (void *)NULL, cx, NULL, t371, t374);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l32 = t375;
                    void * t376 = F.l0;
                    gm_t88rcucg1b7uk t377 = gm_l2;
                    gm_closure t378 = ((gm_closure){(void *)gm_f_fn_ps03ud6, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t379 = gm_f_make_lanes_nvcdpmd((void *)NULL, cx, NULL, t376, t377, t378);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t379;
                    goto gm_lb28;
                }
gm_lb74:;
                {
                    gm_t15hmfia7l7vj t380 = F.l3;
                    uint8_t t381 = GM_LD(uint8_t, (((uint8_t *)&t380) + 0));
                    uint8_t t382 = (uint8_t)((t381 == ((uint8_t)62ULL)));
                    gm_t15hmfia7l7vj t383;
                    GM_ST(uint8_t, (uint8_t *)&t383 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t383 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t383 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t383 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t383 + 0), ((uint8_t)62ULL));
                    gm_l33 = t382;
                    void * t384 = F.l0;
                    void * t385 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t387 = gm_l33;
                    if (t387) {
                        gm_l44 = ((uint64_t)0ULL);
                    } else {
                        gm_l44 = ((uint64_t)1ULL);
                    }
                    uint64_t t388 = gm_l44;
                    if ((uintptr_t)t388 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t388, t386, gm_srcj2p0e46c0b51, 160, 37);
                    gm_tj2m9dbh1ekv6 t389 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t385) + (uintptr_t)t388 * 8));
                    gm_tcc1rq4n1avb2 t390 = gm_f_slice_parts_ntsi2ol((void *)NULL, cx, NULL, t384, t389);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l45 = t390;
                    uint32_t t391 = GM_LD(uint32_t, ((uint8_t *)&gm_l45));
                    gm_l34 = t391;
                    uint32_t t392 = GM_LD(uint32_t, (((uint8_t *)&gm_l45) + 4));
                    gm_l35 = t392;
                    void * t393 = gm_l7;
                    uint8_t t394 = GM_LD(uint8_t, ((((uint8_t *)t393) + 432) + 2));
                    if (t394) {
                        void * t395 = F.l0;
                        gm_t9qkh0rsooc8d t396;
                        GM_ST(uint8_t, ((uint8_t *)&t396 + 0), ((uint8_t)42ULL));
                        gm_l36 = t396;
                        gm_t9qkh0rsooc8d t397;
                        GM_ST(uint8_t, ((uint8_t *)&t397 + 0), ((uint8_t)6ULL));
                        gm_l37 = t397;
                        uint32_t t398 = gm_l35;
                        gm_l38 = t398;
                        uint64_t t399 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                        if (!((uint64_t)(t399) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 161, 79);
                        int64_t t400 = (int64_t)t399;
                        gm_l39 = t400;
                        void * t401 = F.l0;
                        uint8_t t402 = gm_l33;
                        gm_t9qkh0rsooc8d t403;
                        GM_ST(uint8_t, ((uint8_t *)&t403 + 0), ((uint8_t)7ULL));
                        if (t402) {
                            gm_b16_8 t404;
                            GM_ST(void *, (uint8_t *)&t404, (void *)(gm_sqfrv3g5v9m2n));
                            GM_ST(uintptr_t, (uint8_t *)&t404 + 8, (uintptr_t)(4));
                            gm_l46 = t404;
                        } else {
                            gm_b16_8 t405;
                            GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s0ugop4l95o1j));
                            GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(5));
                            gm_l46 = t405;
                        }
                        gm_b16_8 t406 = gm_l46;
                        gm_tl874t2atnlh3 t407 = F.l1;
                        uint64_t t408 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                        if (!((uint64_t)(t408) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 161, 149);
                        uint32_t t409 = (uint32_t)t408;
                        uint32_t t410 = gm_f_site_v0r04cv((void *)NULL, cx, NULL, t401, t403, t406, t407, t409);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t410;
                        gm_t9qkh0rsooc8d t411 = gm_l36;
                        gm_t9qkh0rsooc8d t412 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                        gm_t9qkh0rsooc8d t413 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                        gm_t9qkh0rsooc8d t414 = gm_l37;
                        uint32_t t415 = gm_l38;
                        uint32_t t416 = gm_l40;
                        int64_t t417 = gm_l39;
                        gm_tv02ib90236ti t418;
                        GM_ST(uint8_t, (uint8_t *)&t418 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t418 + 6, 0);
                        GM_ST(uint32_t, (uint8_t *)&t418 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 0), t411);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 1), t412);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 2), t413);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 3), t414);
                        GM_ST(uint8_t, ((uint8_t *)&t418 + 4), ((uint8_t)1ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 8), t415);
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 12), ((uint32_t)4294967295ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 16), ((uint32_t)4294967295ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 20), t416);
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 24), ((uint32_t)0ULL));
                        GM_ST(int64_t, ((uint8_t *)&t418 + 32), t417);
                        uint32_t t419 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t395, &t418);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t420 = gm_l33;
                    uint8_t t421 = (uint8_t)!t420;
                    if (t421) {
                        void * t422 = F.l0;
                        uint32_t t423 = gm_l34;
                        uint32_t t424 = F.l10;
                        void * t425 = gm_l7;
                        gm_t88rcucg1b7uk t426 = gm_l8;
                        uint64_t t427 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t425, t426);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t428 = gm_f_copy_mem_bs0tmiu((void *)NULL, cx, NULL, t422, t423, t424, t427);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tj2m9dbh1ekv6 t429;
                        GM_ST(uint8_t, (uint8_t *)&t429 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t429 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t429 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)0ULL));
                        F.ret = t429;
                        goto gm_fret;
                    }
                    void * t430 = F.l0;
                    gm_t88rcucg1b7uk t431 = gm_l2;
                    uint32_t t432 = gm_f_temp_slot_3guqtdo((void *)NULL, cx, NULL, t430, t431);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l41 = t432;
                    void * t433 = F.l0;
                    uint32_t t434 = gm_l41;
                    uint32_t t435 = gm_l34;
                    void * t436 = gm_l7;
                    gm_t88rcucg1b7uk t437 = gm_l2;
                    uint64_t t438 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t436, t437);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t439 = gm_f_copy_mem_bs0tmiu((void *)NULL, cx, NULL, t433, t434, t435, t438);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t440 = gm_l41;
                    gm_tj2m9dbh1ekv6 t441;
                    GM_ST(uint8_t, (uint8_t *)&t441 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t441 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t441 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t441 + 4), t440);
                    gm_l42 = t441;
                    goto gm_lb28;
                }
gm_lb75:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 99, 5);
            }
        }
gm_lb28:;
    }
    {
        gm_tj2m9dbh1ekv6 t442 = gm_l42;
        F.ret = t442;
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_builtin_a4muisf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_vector_builtin_a4muisf F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l4; /* tys */
    gm_b16_8 gm_l5; /* vals */
    gm_b16_8 gm_l6; /* lanes */
    void * gm_l7; /* g */
    gm_t88rcucg1b7uk gm_l8; /* vt */
    uint32_t gm_l11; /* p */
    gm_t46lmulm8gaj3 gm_l13; /* simd */
    gm_tj2m9dbh1ekv6 gm_l14; /* r */
    gm_t9qkh0rsooc8d gm_l19; /* lop */
    gm_closure gm_l22; /* one */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* k */
    uint32_t gm_l26; /* res */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* j */
    uint64_t gm_l30; /* k */
    uint32_t gm_l31; /* from */
    uint8_t gm_l33; /* load_ */
    uint32_t gm_l34; /* p */
    uint32_t gm_l35; /* n */
    gm_t9qkh0rsooc8d gm_l36; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l37; /* <tmp> */
    uint32_t gm_l38; /* <tmp> */
    int64_t gm_l39; /* <tmp> */
    uint32_t gm_l40; /* <tmp> */
    uint32_t gm_l41; /* res */
    GM_STACK_CHECK(&F, 2357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tj2m9dbh1ekv6 gm_l42;
    gm_t2lqu8jsj511d gm_l43;
    uint64_t gm_l44;
    gm_tcc1rq4n1avb2 gm_l45;
    gm_b16_8 gm_l46;
    {
        void * t77 = F.l0;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        gm_l7 = t78;
        gm_t15hmfia7l7vj t79 = F.l3;
        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
        uint8_t t81 = (uint8_t)((t80 == ((uint8_t)62ULL)));
        gm_t15hmfia7l7vj t82;
        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)62ULL));
        if (t81) {
            gm_t88rcucg1b7uk t83 = gm_l2;
            gm_l8 = t83;
        } else {
            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t85, gm_srcj2p0e46c0b51, 83, 39);
            gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t84) + (uintptr_t)((uint64_t)0ULL) * 4));
            gm_l8 = t86;
        }
        void * t87 = gm_l7;
        gm_t88rcucg1b7uk t88 = gm_l8;
        gm_tismvprs8r13f t89;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t89, (void *)NULL, cx, NULL, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t89;
        gm_t15hmfia7l7vj t90 = F.l3;
        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&t90) + 0));
        uint8_t t92 = (uint8_t)((t91 == ((uint8_t)62ULL)));
        gm_t15hmfia7l7vj t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)62ULL));
        if (t92) {
            F.l10 = ((uint32_t)4294967295ULL);
        } else {
            void * t94 = F.l0;
            void * t95 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t96, gm_srcj2p0e46c0b51, 85, 53);
            gm_tj2m9dbh1ekv6 t97 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t95) + (uintptr_t)((uint64_t)0ULL) * 8));
            uint32_t t98 = gm_f_scalar_at_ueuf00j_s8bq5vr((void *)NULL, cx, NULL, t94, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l10 = t98;
        }
        {
            {
                uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t100 = (t99 > ((uint64_t)1ULL));
                if (!t100) {
                    goto gm_lb2;
                }
                void * t101 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8) + 0));
                uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                if (!t104) {
                    goto gm_lb2;
                }
                uint32_t t105 = GM_LD(uint32_t, ((((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8) + 4));
                gm_l11 = t105;
                uint32_t t106 = gm_l11;
                F.l12 = t106;
                goto gm_lb1;
            }
gm_lb2:;
            F.l12 = ((uint32_t)4294967295ULL);
        }
gm_lb1:;
        {
            {
                {
                    {
                        uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)41ULL));
                        if (!t108) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t110 = (uint8_t)(t109 == ((uint8_t)42ULL));
                        if (!t110) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t112 = (uint8_t)(t111 == ((uint8_t)43ULL));
                        if (!t112) {
                            goto gm_lb8;
                        }
                        goto gm_lb5;
                    }
gm_lb8:;
                    {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)44ULL));
                        if (!t114) {
                            goto gm_lb9;
                        }
                        goto gm_lb5;
                    }
gm_lb9:;
                    {
                        uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t116 = (uint8_t)(t115 == ((uint8_t)45ULL));
                        if (!t116) {
                            goto gm_lb10;
                        }
                        goto gm_lb5;
                    }
gm_lb10:;
                    {
                        uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t118 = (uint8_t)(t117 == ((uint8_t)46ULL));
                        if (!t118) {
                            goto gm_lb11;
                        }
                        goto gm_lb5;
                    }
gm_lb11:;
                    goto gm_lb4;
                }
gm_lb5:;
                void * t119 = F.l0;
                gm_t88rcucg1b7uk t120 = gm_l2;
                gm_t88rcucg1b7uk t121 = gm_l8;
                gm_t15hmfia7l7vj t122 = F.l3;
                uint32_t t123 = F.l10;
                uint32_t t124 = F.l12;
                gm_t46lmulm8gaj3 t125 = gm_f_compare_simd_r8hjr61_s8bq5vr((void *)NULL, cx, NULL, t119, t120, t121, t122, t123, t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t125;
                goto gm_lb3;
            }
gm_lb4:;
            {
                {
                    {
                        uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t127 = (uint8_t)(t126 == ((uint8_t)50ULL));
                        if (!t127) {
                            goto gm_lb14;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    {
                        uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t129 = (uint8_t)(t128 == ((uint8_t)51ULL));
                        if (!t129) {
                            goto gm_lb15;
                        }
                        goto gm_lb13;
                    }
gm_lb15:;
                    {
                        uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t131 = (uint8_t)(t130 == ((uint8_t)53ULL));
                        if (!t131) {
                            goto gm_lb16;
                        }
                        goto gm_lb13;
                    }
gm_lb16:;
                    goto gm_lb12;
                }
gm_lb13:;
                void * t132 = F.l0;
                gm_t88rcucg1b7uk t133 = gm_l2;
                gm_t15hmfia7l7vj t134 = F.l3;
                uint64_t t135 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                uint32_t t136 = F.l10;
                gm_t46lmulm8gaj3 t137 = gm_f_mask_simd_n4ds4rk_s8bq5vr((void *)NULL, cx, NULL, t132, t133, t134, t135, t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t137;
                goto gm_lb3;
            }
gm_lb12:;
            {
                uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t139 = (uint8_t)(t138 == ((uint8_t)54ULL));
                if (!t139) {
                    goto gm_lb17;
                }
                void * t140 = F.l0;
                gm_t88rcucg1b7uk t141 = gm_l2;
                uint32_t t142 = F.l10;
                uint32_t t143 = F.l12;
                void * t144 = F.l0;
                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t146, gm_srcj2p0e46c0b51, 90, 56);
                gm_tj2m9dbh1ekv6 t147 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t145) + (uintptr_t)((uint64_t)2ULL) * 8));
                uint32_t t148 = gm_f_scalar_at_ueuf00j_s8bq5vr((void *)NULL, cx, NULL, t144, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t46lmulm8gaj3 t149 = gm_f_select_simd_k0r1eov_s8bq5vr((void *)NULL, cx, NULL, t140, t141, t142, t143, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t149;
                goto gm_lb3;
            }
gm_lb17:;
            {
                {
                    {
                        uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t151 = (uint8_t)(t150 == ((uint8_t)55ULL));
                        if (!t151) {
                            goto gm_lb20;
                        }
                        goto gm_lb19;
                    }
gm_lb20:;
                    {
                        uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t153 = (uint8_t)(t152 == ((uint8_t)56ULL));
                        if (!t153) {
                            goto gm_lb21;
                        }
                        goto gm_lb19;
                    }
gm_lb21:;
                    goto gm_lb18;
                }
gm_lb19:;
                void * t154 = F.l0;
                gm_t88rcucg1b7uk t155 = gm_l2;
                gm_t15hmfia7l7vj t156 = F.l3;
                uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&t156) + 0));
                uint8_t t158 = (uint8_t)((t157 == ((uint8_t)55ULL)));
                uint32_t t159 = F.l10;
                uint32_t t160 = F.l12;
                gm_t15hmfia7l7vj t161;
                GM_ST(uint8_t, (uint8_t *)&t161 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t161 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t161 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t161 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t161 + 0), ((uint8_t)55ULL));
                gm_t46lmulm8gaj3 t162 = gm_f_least_simd_kgm95at_s8bq5vr((void *)NULL, cx, NULL, t154, t155, t158, t159, t160);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t162;
                goto gm_lb3;
            }
gm_lb18:;
            {
                uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t164 = (uint8_t)(t163 == ((uint8_t)57ULL));
                if (!t164) {
                    goto gm_lb22;
                }
                void * t165 = F.l0;
                gm_t88rcucg1b7uk t166 = gm_l2;
                uint32_t t167 = F.l10;
                gm_t46lmulm8gaj3 t168 = gm_f_map_simd_lc14o5p_s8bq5vr((void *)NULL, cx, NULL, t165, t166, ((uint8_t)0), t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t168;
                goto gm_lb3;
            }
gm_lb22:;
            {
                uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t170 = (uint8_t)(t169 == ((uint8_t)59ULL));
                if (!t170) {
                    goto gm_lb23;
                }
                uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)&F.l3) + 4) + 0));
                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)0ULL));
                if (!t172) {
                    goto gm_lb23;
                }
                void * t173 = F.l0;
                gm_t88rcucg1b7uk t174 = gm_l2;
                uint32_t t175 = F.l10;
                gm_t46lmulm8gaj3 t176 = gm_f_map_simd_lc14o5p_s8bq5vr((void *)NULL, cx, NULL, t173, t174, ((uint8_t)1), t175);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t176;
                goto gm_lb3;
            }
gm_lb23:;
            {
                uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t178 = (uint8_t)(t177 == ((uint8_t)60ULL));
                if (!t178) {
                    goto gm_lb24;
                }
                void * t179 = F.l0;
                gm_t88rcucg1b7uk t180 = gm_l2;
                gm_t88rcucg1b7uk t181 = gm_l8;
                uint32_t t182 = F.l10;
                uint32_t t183 = F.l12;
                gm_b16_8 t184 = gm_l6;
                gm_t46lmulm8gaj3 t185 = gm_f_shuffle_simd_cok22be_s8bq5vr((void *)NULL, cx, NULL, t179, t180, t181, t182, t183, t184);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t185;
                goto gm_lb3;
            }
gm_lb24:;
            {
                gm_t46lmulm8gaj3 t186;
                memset(&t186, 0, sizeof t186);
                gm_l13 = t186;
                goto gm_lb3;
            }
gm_lb25:;
            gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 87, 18);
        }
gm_lb3:;
    }
    {
        {
            {
                uint8_t t187 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                if (!t187) {
                    goto gm_lb27;
                }
                gm_tj2m9dbh1ekv6 t188 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l13));
                gm_l14 = t188;
                gm_tj2m9dbh1ekv6 t189 = gm_l14;
                F.ret = t189;
                goto gm_fret;
            }
gm_lb27:;
        }
gm_lb26:;
        void * t190 = F.l0;
        uint32_t t191 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t190, ((uint64_t)16ULL), ((uint64_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t191;
        {
            {
                {
                    {
                        {
                            uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t193 = (uint8_t)(t192 == ((uint8_t)41ULL));
                            if (!t193) {
                                goto gm_lb31;
                            }
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t195 = (uint8_t)(t194 == ((uint8_t)42ULL));
                            if (!t195) {
                                goto gm_lb32;
                            }
                            goto gm_lb30;
                        }
gm_lb32:;
                        {
                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)43ULL));
                            if (!t197) {
                                goto gm_lb33;
                            }
                            goto gm_lb30;
                        }
gm_lb33:;
                        {
                            uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t199 = (uint8_t)(t198 == ((uint8_t)44ULL));
                            if (!t199) {
                                goto gm_lb34;
                            }
                            goto gm_lb30;
                        }
gm_lb34:;
                        {
                            uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t201 = (uint8_t)(t200 == ((uint8_t)45ULL));
                            if (!t201) {
                                goto gm_lb35;
                            }
                            goto gm_lb30;
                        }
gm_lb35:;
                        {
                            uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t203 = (uint8_t)(t202 == ((uint8_t)46ULL));
                            if (!t203) {
                                goto gm_lb36;
                            }
                            goto gm_lb30;
                        }
gm_lb36:;
                        goto gm_lb29;
                    }
gm_lb30:;
                    void * t204 = F.l0;
                    gm_t88rcucg1b7uk t205 = gm_l2;
                    gm_closure t206 = ((gm_closure){(void *)gm_f_fn_gcjmoi6, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t207 = gm_f_make_lanes_nvcdpmd_s8bq5vr((void *)NULL, cx, NULL, t204, t205, t206);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t207;
                    goto gm_lb28;
                }
gm_lb29:;
                {
                    {
                        {
                            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t209 = (uint8_t)(t208 == ((uint8_t)47ULL));
                            if (!t209) {
                                goto gm_lb39;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t211 = (uint8_t)(t210 == ((uint8_t)48ULL));
                            if (!t211) {
                                goto gm_lb40;
                            }
                            goto gm_lb38;
                        }
gm_lb40:;
                        {
                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)49ULL));
                            if (!t213) {
                                goto gm_lb41;
                            }
                            goto gm_lb38;
                        }
gm_lb41:;
                        goto gm_lb37;
                    }
gm_lb38:;
                    void * t214 = F.l0;
                    gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                    uint32_t t216 = F.l15;
                    void * t217 = F.l0;
                    void * t218 = (void *)((uint8_t *)&F.l9);
                    uint32_t t219 = F.l10;
                    void * t220 = F.l0;
                    uint32_t t221 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t220, ((int64_t)0LL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tj2m9dbh1ekv6 t222 = gm_f_lane_at_8ocbjeu_s8bq5vr((void *)NULL, cx, NULL, t217, t218, t219, t221);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t223 = gm_f_store_at_eiiu6iu_s8bq5vr((void *)NULL, cx, NULL, t214, t215, t216, t222, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t224 = F.l0;
                    uint64_t t225 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    uint64_t x228 = t225;
                    uint64_t r226 = (uint64_t)(x228 - ((uint64_t)1ULL)); bool o227 = r226 > x228;
                    if (o227) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 114, 25);
                    uint64_t t229 = r226;
                    gm_closure t230 = ((gm_closure){(void *)gm_f_fn_r7b36nr, (void *)&F.h, cx});
                    gm_b0_1 t231 = gm_f_each_lane_t007dc0_s8bq5vr((void *)NULL, cx, NULL, t224, t229, t230);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t232 = F.l0;
                    gm_t88rcucg1b7uk t233 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                    uint32_t t234 = F.l15;
                    gm_tj2m9dbh1ekv6 t235 = gm_f_value_at_22le8av_s8bq5vr((void *)NULL, cx, NULL, t232, t233, t234, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t235;
                    goto gm_lb28;
                }
gm_lb37:;
            }
            {
                {
                    {
                        {
                            uint8_t t236 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t237 = (uint8_t)(t236 == ((uint8_t)50ULL));
                            if (!t237) {
                                goto gm_lb44;
                            }
                            goto gm_lb43;
                        }
gm_lb44:;
                        {
                            uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t239 = (uint8_t)(t238 == ((uint8_t)51ULL));
                            if (!t239) {
                                goto gm_lb45;
                            }
                            goto gm_lb43;
                        }
gm_lb45:;
                        {
                            uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t241 = (uint8_t)(t240 == ((uint8_t)52ULL));
                            if (!t241) {
                                goto gm_lb46;
                            }
                            goto gm_lb43;
                        }
gm_lb46:;
                        {
                            uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t243 = (uint8_t)(t242 == ((uint8_t)53ULL));
                            if (!t243) {
                                goto gm_lb47;
                            }
                            goto gm_lb43;
                        }
gm_lb47:;
                        goto gm_lb42;
                    }
gm_lb43:;
                    void * t244 = F.l0;
                    gm_t88rcucg1b7uk t245 = gm_l2;
                    gm_t15hmfia7l7vj t246 = F.l3;
                    uint64_t t247 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    uint32_t t248 = F.l10;
                    gm_tj2m9dbh1ekv6 t249 = gm_f_mask_op_jsk34hg_s8bq5vr((void *)NULL, cx, NULL, t244, t245, t246, t247, t248);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t249;
                    goto gm_lb28;
                }
gm_lb42:;
                {
                    uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)54ULL));
                    if (!t251) {
                        goto gm_lb48;
                    }
                    void * t252 = gm_l7;
                    gm_t88rcucg1b7uk t253 = gm_l2;
                    gm_tismvprs8r13f t254;
                    gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t254, (void *)NULL, cx, NULL, t252, t253);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t254;
                    void * t255 = F.l0;
                    void * t256 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t257, gm_srcj2p0e46c0b51, 124, 31);
                    gm_tj2m9dbh1ekv6 t258 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t256) + (uintptr_t)((uint64_t)2ULL) * 8));
                    uint32_t t259 = gm_f_scalar_at_ueuf00j_s8bq5vr((void *)NULL, cx, NULL, t255, t258);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l17 = t259;
                    void * t260 = F.l0;
                    gm_t88rcucg1b7uk t261 = gm_l2;
                    gm_closure t262 = ((gm_closure){(void *)gm_f_fn_cua61rt, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t263 = gm_f_make_lanes_nvcdpmd_s8bq5vr((void *)NULL, cx, NULL, t260, t261, t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t263;
                    goto gm_lb28;
                }
gm_lb48:;
                {
                    {
                        {
                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t265 = (uint8_t)(t264 == ((uint8_t)55ULL));
                            if (!t265) {
                                goto gm_lb51;
                            }
                            goto gm_lb50;
                        }
gm_lb51:;
                        {
                            uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t267 = (uint8_t)(t266 == ((uint8_t)56ULL));
                            if (!t267) {
                                goto gm_lb52;
                            }
                            goto gm_lb50;
                        }
gm_lb52:;
                        goto gm_lb49;
                    }
gm_lb50:;
                    void * t268 = F.l0;
                    gm_t88rcucg1b7uk t269 = gm_l2;
                    gm_closure t270 = ((gm_closure){(void *)gm_f_fn_jh7nc06, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t271 = gm_f_make_lanes_nvcdpmd_s8bq5vr((void *)NULL, cx, NULL, t268, t269, t270);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t271;
                    goto gm_lb28;
                }
gm_lb49:;
            }
            {
                {
                    {
                        {
                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t273 = (uint8_t)(t272 == ((uint8_t)57ULL));
                            if (!t273) {
                                goto gm_lb55;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                        {
                            uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)58ULL));
                            if (!t275) {
                                goto gm_lb56;
                            }
                            goto gm_lb54;
                        }
gm_lb56:;
                        {
                            uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)59ULL));
                            if (!t277) {
                                goto gm_lb57;
                            }
                            goto gm_lb54;
                        }
gm_lb57:;
                        goto gm_lb53;
                    }
gm_lb54:;
                    void * t278 = gm_l7;
                    gm_t88rcucg1b7uk t279 = gm_l2;
                    gm_tismvprs8r13f t280;
                    gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t280, (void *)NULL, cx, NULL, t278, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l18 = t280;
                    {
                        {
                            uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t282 = (uint8_t)(t281 == ((uint8_t)57ULL));
                            if (!t282) {
                                goto gm_lb59;
                            }
                            gm_t15hmfia7l7vj t283;
                            GM_ST(uint8_t, (uint8_t *)&t283 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t283 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t283 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t283 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t283 + 0), ((uint8_t)20ULL));
                            F.l20 = t283;
                            goto gm_lb58;
                        }
gm_lb59:;
                        {
                            uint8_t t284 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t285 = (uint8_t)(t284 == ((uint8_t)58ULL));
                            if (!t285) {
                                goto gm_lb60;
                            }
                            gm_t15hmfia7l7vj t286;
                            GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t286 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)1ULL));
                            F.l20 = t286;
                            goto gm_lb58;
                        }
gm_lb60:;
                        {
                            uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t288 = (uint8_t)(t287 == ((uint8_t)59ULL));
                            if (!t288) {
                                goto gm_lb61;
                            }
                            gm_t9qkh0rsooc8d t289 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 4));
                            gm_l19 = t289;
                            gm_t9qkh0rsooc8d t290 = gm_l19;
                            gm_t15hmfia7l7vj t291 = gm_f_lane_scalar_hgnqjfe(t290);
                            F.l20 = t291;
                            goto gm_lb58;
                        }
gm_lb61:;
                        {
                            gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 134, 22);
                        }
gm_lb62:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 130, 38);
                    }
gm_lb58:;
                    void * t292 = F.l0;
                    gm_t88rcucg1b7uk t293 = gm_l2;
                    uint32_t t294 = gm_f_temp_slot_3guqtdo_s8bq5vr((void *)NULL, cx, NULL, t292, t293);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t294;
                    gm_closure t295 = ((gm_closure){(void *)gm_f_one_muppb3k, (void *)&F.h, cx});
                    gm_l22 = t295;
                    gm_l24 = ((uint64_t)0ULL);
                    uint64_t t296 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    gm_l23 = t296;
                    {
                        for (;;) {
                            uint64_t t298 = gm_l24;
                            uint64_t t299 = gm_l23;
                            uint8_t t300 = (t298 < t299);
                            if (!t300) {
                                goto gm_lb63;
                            }
                            {
                                {
                                    {
                                        uint64_t t301 = gm_l24;
                                        gm_l25 = t301;
                                        gm_closure t302 = gm_l22;
                                        void * t303 = F.l0;
                                        uint64_t t304 = gm_l25;
                                        if (!((uint64_t)(t304) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 138, 41);
                                        int64_t t305 = (int64_t)t304;
                                        uint32_t t306 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t303, t305);
                                        if (gm_unw.kind) {
                                            goto gm_ll297;
                                        }
                                        gm_closure t307 = t302;
                                        gm_node *ccx308 = t307.cx;
                                        gm_node cn309; { gm_node *f = gm_find(cx, 587034433); if (f) { cn309 = *f; cn309.next = ccx308; ccx308 = &cn309; } }
                                        gm_node cn310; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn310 = *f; cn310.next = ccx308; ccx308 = &cn310; } }
                                        void * t311 = t307.code;
                                        gm_b0_1 t312;
                                        if (GM_PTR_TAGGED(t311)) {
                                            ((void (*)(uint32_t))GM_PTR_UNTAG(t311))(t306);
                                        } else {
                                            t312 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t311)(t307.env, ccx308, NULL, t306);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll297;
                                        }
                                        goto gm_lb66;
                                    }
gm_lb67:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 138, 13);
                                }
gm_lb66:;
                            }
gm_lb65:;
                            uint64_t t313 = gm_l24;
                            uint64_t t314 = (uint64_t)((uint64_t)t313 + (uint64_t)((uint64_t)1ULL));
                            gm_l24 = t314;
                        }
                    }
                    goto gm_ls315;
gm_ll297:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb63; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb65; }
                    }
                    goto gm_lad;
gm_ls315:;
gm_lb63:;
                    uint32_t t316 = F.l21;
                    gm_tj2m9dbh1ekv6 t317;
                    GM_ST(uint8_t, (uint8_t *)&t317 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t317 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t317 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t317 + 4), t316);
                    gm_l42 = t317;
                    goto gm_lb28;
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)60ULL));
                    if (!t319) {
                        goto gm_lb68;
                    }
                    void * t320 = F.l0;
                    gm_t88rcucg1b7uk t321 = gm_l2;
                    uint32_t t322 = gm_f_temp_slot_3guqtdo_s8bq5vr((void *)NULL, cx, NULL, t320, t321);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t322;
                    gm_b16_8 t323 = gm_l6;
                    gm_l27 = t323;
                    gm_l28 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t325 = gm_l28;
                            uint64_t t326 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint8_t t327 = (t325 < t326);
                            if (!t327) {
                                goto gm_lb69;
                            }
                            {
                                uint64_t t328 = gm_l28;
                                void * t329 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                uint64_t t331 = gm_l28;
                                uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)t329) + (uintptr_t)t331 * 8));
                                gm_t2lqu8jsj511d t333;
                                GM_ST(uint64_t, ((uint8_t *)&t333 + 0), t328);
                                GM_ST(uint64_t, ((uint8_t *)&t333 + 8), t332);
                                gm_l43 = t333;
                                {
                                    {
                                        uint64_t t334 = GM_LD(uint64_t, ((uint8_t *)&gm_l43));
                                        gm_l29 = t334;
                                        uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                        gm_l30 = t335;
                                        uint64_t t336 = gm_l30;
                                        uint64_t t337 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                                        uint8_t t338 = (t336 >= t337);
                                        if (t338) {
                                            uint32_t t339 = F.l12;
                                            gm_l31 = t339;
                                        } else {
                                            uint32_t t340 = F.l10;
                                            gm_l31 = t340;
                                        }
                                        void * t341 = F.l0;
                                        gm_t88rcucg1b7uk t342 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                                        void * t343 = F.l0;
                                        uint32_t t344 = gm_l26;
                                        uint64_t t345 = gm_l29;
                                        uint64_t t346 = (uint64_t)t345;
                                        uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 16));
                                        uint64_t r348; bool o349 = __builtin_mul_overflow(t346, t347, &r348);
                                        if (o349) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 145, 50);
                                        uint64_t t350 = r348;
                                        uint32_t t351 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t343, t344, t350);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        void * t352 = F.l0;
                                        gm_t88rcucg1b7uk t353 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                                        uint32_t t354 = gm_l31;
                                        uint64_t t355 = gm_l30;
                                        uint64_t t356 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                                        if (t356 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 145, 93);
                                        uint64_t t357 = (uint64_t)(t355 % t356);
                                        uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 16));
                                        uint64_t r359; bool o360 = __builtin_mul_overflow(t357, t358, &r359);
                                        if (o360) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 145, 93);
                                        uint64_t t361 = r359;
                                        gm_tj2m9dbh1ekv6 t362 = gm_f_value_at_22le8av_s8bq5vr((void *)NULL, cx, NULL, t352, t353, t354, t361);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        gm_b0_1 t363 = gm_f_store_at_eiiu6iu_s8bq5vr((void *)NULL, cx, NULL, t341, t342, t351, t362, ((uint64_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        goto gm_lb72;
                                    }
gm_lb73:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 143, 13);
                                }
gm_lb72:;
                            }
gm_lb71:;
                            uint64_t t364 = gm_l28;
                            uint64_t t365 = (uint64_t)((uint64_t)t364 + (uint64_t)((uint64_t)1ULL));
                            gm_l28 = t365;
                        }
                    }
                    goto gm_ls366;
gm_ll324:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb69; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb71; }
                    }
                    goto gm_lad;
gm_ls366:;
gm_lb69:;
                    uint32_t t367 = gm_l26;
                    gm_tj2m9dbh1ekv6 t368;
                    GM_ST(uint8_t, (uint8_t *)&t368 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t368 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t368 + 4), t367);
                    gm_l42 = t368;
                    goto gm_lb28;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)61ULL));
                    if (!t370) {
                        goto gm_lb74;
                    }
                    void * t371 = gm_l7;
                    void * t372 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t373 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t373)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t373, gm_srcj2p0e46c0b51, 150, 30);
                    gm_t88rcucg1b7uk t374 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t372) + (uintptr_t)((uint64_t)1ULL) * 4));
                    gm_tismvprs8r13f t375;
                    gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t375, (void *)NULL, cx, NULL, t371, t374);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l32 = t375;
                    void * t376 = F.l0;
                    gm_t88rcucg1b7uk t377 = gm_l2;
                    gm_closure t378 = ((gm_closure){(void *)gm_f_fn_ps03ud6, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t379 = gm_f_make_lanes_nvcdpmd_s8bq5vr((void *)NULL, cx, NULL, t376, t377, t378);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t379;
                    goto gm_lb28;
                }
gm_lb74:;
                {
                    gm_t15hmfia7l7vj t380 = F.l3;
                    uint8_t t381 = GM_LD(uint8_t, (((uint8_t *)&t380) + 0));
                    uint8_t t382 = (uint8_t)((t381 == ((uint8_t)62ULL)));
                    gm_t15hmfia7l7vj t383;
                    GM_ST(uint8_t, (uint8_t *)&t383 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t383 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t383 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t383 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t383 + 0), ((uint8_t)62ULL));
                    gm_l33 = t382;
                    void * t384 = F.l0;
                    void * t385 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t387 = gm_l33;
                    if (t387) {
                        gm_l44 = ((uint64_t)0ULL);
                    } else {
                        gm_l44 = ((uint64_t)1ULL);
                    }
                    uint64_t t388 = gm_l44;
                    if ((uintptr_t)t388 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t388, t386, gm_srcj2p0e46c0b51, 160, 37);
                    gm_tj2m9dbh1ekv6 t389 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t385) + (uintptr_t)t388 * 8));
                    gm_tcc1rq4n1avb2 t390 = gm_f_slice_parts_ntsi2ol_s8bq5vr((void *)NULL, cx, NULL, t384, t389);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l45 = t390;
                    uint32_t t391 = GM_LD(uint32_t, ((uint8_t *)&gm_l45));
                    gm_l34 = t391;
                    uint32_t t392 = GM_LD(uint32_t, (((uint8_t *)&gm_l45) + 4));
                    gm_l35 = t392;
                    void * t393 = gm_l7;
                    uint8_t t394 = GM_LD(uint8_t, ((((uint8_t *)t393) + 432) + 2));
                    if (t394) {
                        void * t395 = F.l0;
                        gm_t9qkh0rsooc8d t396;
                        GM_ST(uint8_t, ((uint8_t *)&t396 + 0), ((uint8_t)42ULL));
                        gm_l36 = t396;
                        gm_t9qkh0rsooc8d t397;
                        GM_ST(uint8_t, ((uint8_t *)&t397 + 0), ((uint8_t)6ULL));
                        gm_l37 = t397;
                        uint32_t t398 = gm_l35;
                        gm_l38 = t398;
                        uint64_t t399 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                        if (!((uint64_t)(t399) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 161, 79);
                        int64_t t400 = (int64_t)t399;
                        gm_l39 = t400;
                        void * t401 = F.l0;
                        uint8_t t402 = gm_l33;
                        gm_t9qkh0rsooc8d t403;
                        GM_ST(uint8_t, ((uint8_t *)&t403 + 0), ((uint8_t)7ULL));
                        if (t402) {
                            gm_b16_8 t404;
                            GM_ST(void *, (uint8_t *)&t404, (void *)(gm_sqfrv3g5v9m2n));
                            GM_ST(uintptr_t, (uint8_t *)&t404 + 8, (uintptr_t)(4));
                            gm_l46 = t404;
                        } else {
                            gm_b16_8 t405;
                            GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s0ugop4l95o1j));
                            GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(5));
                            gm_l46 = t405;
                        }
                        gm_b16_8 t406 = gm_l46;
                        gm_tl874t2atnlh3 t407 = F.l1;
                        uint64_t t408 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                        if (!((uint64_t)(t408) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 161, 149);
                        uint32_t t409 = (uint32_t)t408;
                        uint32_t t410 = gm_f_site_v0r04cv_s8bq5vr((void *)NULL, cx, NULL, t401, t403, t406, t407, t409);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t410;
                        gm_t9qkh0rsooc8d t411 = gm_l36;
                        gm_t9qkh0rsooc8d t412 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                        gm_t9qkh0rsooc8d t413 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                        gm_t9qkh0rsooc8d t414 = gm_l37;
                        uint32_t t415 = gm_l38;
                        uint32_t t416 = gm_l40;
                        int64_t t417 = gm_l39;
                        gm_tv02ib90236ti t418;
                        GM_ST(uint8_t, (uint8_t *)&t418 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t418 + 6, 0);
                        GM_ST(uint32_t, (uint8_t *)&t418 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 0), t411);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 1), t412);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 2), t413);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 3), t414);
                        GM_ST(uint8_t, ((uint8_t *)&t418 + 4), ((uint8_t)1ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 8), t415);
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 12), ((uint32_t)4294967295ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 16), ((uint32_t)4294967295ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 20), t416);
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 24), ((uint32_t)0ULL));
                        GM_ST(int64_t, ((uint8_t *)&t418 + 32), t417);
                        uint32_t t419 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t395, &t418);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t420 = gm_l33;
                    uint8_t t421 = (uint8_t)!t420;
                    if (t421) {
                        void * t422 = F.l0;
                        uint32_t t423 = gm_l34;
                        uint32_t t424 = F.l10;
                        void * t425 = gm_l7;
                        gm_t88rcucg1b7uk t426 = gm_l8;
                        uint64_t t427 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t425, t426);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t428 = gm_f_copy_mem_bs0tmiu_s8bq5vr((void *)NULL, cx, NULL, t422, t423, t424, t427);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tj2m9dbh1ekv6 t429;
                        GM_ST(uint8_t, (uint8_t *)&t429 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t429 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t429 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)0ULL));
                        F.ret = t429;
                        goto gm_fret;
                    }
                    void * t430 = F.l0;
                    gm_t88rcucg1b7uk t431 = gm_l2;
                    uint32_t t432 = gm_f_temp_slot_3guqtdo_s8bq5vr((void *)NULL, cx, NULL, t430, t431);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l41 = t432;
                    void * t433 = F.l0;
                    uint32_t t434 = gm_l41;
                    uint32_t t435 = gm_l34;
                    void * t436 = gm_l7;
                    gm_t88rcucg1b7uk t437 = gm_l2;
                    uint64_t t438 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t436, t437);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t439 = gm_f_copy_mem_bs0tmiu_s8bq5vr((void *)NULL, cx, NULL, t433, t434, t435, t438);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t440 = gm_l41;
                    gm_tj2m9dbh1ekv6 t441;
                    GM_ST(uint8_t, (uint8_t *)&t441 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t441 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t441 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t441 + 4), t440);
                    gm_l42 = t441;
                    goto gm_lb28;
                }
gm_lb75:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 99, 5);
            }
        }
gm_lb28:;
    }
    {
        gm_tj2m9dbh1ekv6 t442 = gm_l42;
        F.ret = t442;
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_builtin_a4muisf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_vector_builtin_a4muisf F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l4; /* tys */
    gm_b16_8 gm_l5; /* vals */
    gm_b16_8 gm_l6; /* lanes */
    void * gm_l7; /* g */
    gm_t88rcucg1b7uk gm_l8; /* vt */
    uint32_t gm_l11; /* p */
    gm_t46lmulm8gaj3 gm_l13; /* simd */
    gm_tj2m9dbh1ekv6 gm_l14; /* r */
    gm_t9qkh0rsooc8d gm_l19; /* lop */
    gm_closure gm_l22; /* one */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* k */
    uint32_t gm_l26; /* res */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* j */
    uint64_t gm_l30; /* k */
    uint32_t gm_l31; /* from */
    uint8_t gm_l33; /* load_ */
    uint32_t gm_l34; /* p */
    uint32_t gm_l35; /* n */
    gm_t9qkh0rsooc8d gm_l36; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l37; /* <tmp> */
    uint32_t gm_l38; /* <tmp> */
    int64_t gm_l39; /* <tmp> */
    uint32_t gm_l40; /* <tmp> */
    uint32_t gm_l41; /* res */
    GM_STACK_CHECK(&F, 2357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tj2m9dbh1ekv6 gm_l42;
    gm_t2lqu8jsj511d gm_l43;
    uint64_t gm_l44;
    gm_tcc1rq4n1avb2 gm_l45;
    gm_b16_8 gm_l46;
    {
        void * t77 = F.l0;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        gm_l7 = t78;
        gm_t15hmfia7l7vj t79 = F.l3;
        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
        uint8_t t81 = (uint8_t)((t80 == ((uint8_t)62ULL)));
        gm_t15hmfia7l7vj t82;
        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)62ULL));
        if (t81) {
            gm_t88rcucg1b7uk t83 = gm_l2;
            gm_l8 = t83;
        } else {
            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t85, gm_srcj2p0e46c0b51, 83, 39);
            gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t84) + (uintptr_t)((uint64_t)0ULL) * 4));
            gm_l8 = t86;
        }
        void * t87 = gm_l7;
        gm_t88rcucg1b7uk t88 = gm_l8;
        gm_tismvprs8r13f t89;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&t89, (void *)NULL, cx, NULL, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t89;
        gm_t15hmfia7l7vj t90 = F.l3;
        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&t90) + 0));
        uint8_t t92 = (uint8_t)((t91 == ((uint8_t)62ULL)));
        gm_t15hmfia7l7vj t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)62ULL));
        if (t92) {
            F.l10 = ((uint32_t)4294967295ULL);
        } else {
            void * t94 = F.l0;
            void * t95 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t96, gm_srcj2p0e46c0b51, 85, 53);
            gm_tj2m9dbh1ekv6 t97 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t95) + (uintptr_t)((uint64_t)0ULL) * 8));
            uint32_t t98 = gm_f_scalar_at_ueuf00j_sso7d0d((void *)NULL, cx, NULL, t94, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l10 = t98;
        }
        {
            {
                uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t100 = (t99 > ((uint64_t)1ULL));
                if (!t100) {
                    goto gm_lb2;
                }
                void * t101 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8) + 0));
                uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                if (!t104) {
                    goto gm_lb2;
                }
                uint32_t t105 = GM_LD(uint32_t, ((((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8) + 4));
                gm_l11 = t105;
                uint32_t t106 = gm_l11;
                F.l12 = t106;
                goto gm_lb1;
            }
gm_lb2:;
            F.l12 = ((uint32_t)4294967295ULL);
        }
gm_lb1:;
        {
            {
                {
                    {
                        uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)41ULL));
                        if (!t108) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t110 = (uint8_t)(t109 == ((uint8_t)42ULL));
                        if (!t110) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t112 = (uint8_t)(t111 == ((uint8_t)43ULL));
                        if (!t112) {
                            goto gm_lb8;
                        }
                        goto gm_lb5;
                    }
gm_lb8:;
                    {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)44ULL));
                        if (!t114) {
                            goto gm_lb9;
                        }
                        goto gm_lb5;
                    }
gm_lb9:;
                    {
                        uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t116 = (uint8_t)(t115 == ((uint8_t)45ULL));
                        if (!t116) {
                            goto gm_lb10;
                        }
                        goto gm_lb5;
                    }
gm_lb10:;
                    {
                        uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t118 = (uint8_t)(t117 == ((uint8_t)46ULL));
                        if (!t118) {
                            goto gm_lb11;
                        }
                        goto gm_lb5;
                    }
gm_lb11:;
                    goto gm_lb4;
                }
gm_lb5:;
                void * t119 = F.l0;
                gm_t88rcucg1b7uk t120 = gm_l2;
                gm_t88rcucg1b7uk t121 = gm_l8;
                gm_t15hmfia7l7vj t122 = F.l3;
                uint32_t t123 = F.l10;
                uint32_t t124 = F.l12;
                gm_t46lmulm8gaj3 t125 = gm_f_compare_simd_r8hjr61_sso7d0d((void *)NULL, cx, NULL, t119, t120, t121, t122, t123, t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t125;
                goto gm_lb3;
            }
gm_lb4:;
            {
                {
                    {
                        uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t127 = (uint8_t)(t126 == ((uint8_t)50ULL));
                        if (!t127) {
                            goto gm_lb14;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    {
                        uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t129 = (uint8_t)(t128 == ((uint8_t)51ULL));
                        if (!t129) {
                            goto gm_lb15;
                        }
                        goto gm_lb13;
                    }
gm_lb15:;
                    {
                        uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t131 = (uint8_t)(t130 == ((uint8_t)53ULL));
                        if (!t131) {
                            goto gm_lb16;
                        }
                        goto gm_lb13;
                    }
gm_lb16:;
                    goto gm_lb12;
                }
gm_lb13:;
                void * t132 = F.l0;
                gm_t88rcucg1b7uk t133 = gm_l2;
                gm_t15hmfia7l7vj t134 = F.l3;
                uint64_t t135 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                uint32_t t136 = F.l10;
                gm_t46lmulm8gaj3 t137 = gm_f_mask_simd_n4ds4rk_sso7d0d((void *)NULL, cx, NULL, t132, t133, t134, t135, t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t137;
                goto gm_lb3;
            }
gm_lb12:;
            {
                uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t139 = (uint8_t)(t138 == ((uint8_t)54ULL));
                if (!t139) {
                    goto gm_lb17;
                }
                void * t140 = F.l0;
                gm_t88rcucg1b7uk t141 = gm_l2;
                uint32_t t142 = F.l10;
                uint32_t t143 = F.l12;
                void * t144 = F.l0;
                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t146, gm_srcj2p0e46c0b51, 90, 56);
                gm_tj2m9dbh1ekv6 t147 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t145) + (uintptr_t)((uint64_t)2ULL) * 8));
                uint32_t t148 = gm_f_scalar_at_ueuf00j_sso7d0d((void *)NULL, cx, NULL, t144, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t46lmulm8gaj3 t149 = gm_f_select_simd_k0r1eov_sso7d0d((void *)NULL, cx, NULL, t140, t141, t142, t143, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t149;
                goto gm_lb3;
            }
gm_lb17:;
            {
                {
                    {
                        uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t151 = (uint8_t)(t150 == ((uint8_t)55ULL));
                        if (!t151) {
                            goto gm_lb20;
                        }
                        goto gm_lb19;
                    }
gm_lb20:;
                    {
                        uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t153 = (uint8_t)(t152 == ((uint8_t)56ULL));
                        if (!t153) {
                            goto gm_lb21;
                        }
                        goto gm_lb19;
                    }
gm_lb21:;
                    goto gm_lb18;
                }
gm_lb19:;
                void * t154 = F.l0;
                gm_t88rcucg1b7uk t155 = gm_l2;
                gm_t15hmfia7l7vj t156 = F.l3;
                uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&t156) + 0));
                uint8_t t158 = (uint8_t)((t157 == ((uint8_t)55ULL)));
                uint32_t t159 = F.l10;
                uint32_t t160 = F.l12;
                gm_t15hmfia7l7vj t161;
                GM_ST(uint8_t, (uint8_t *)&t161 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t161 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t161 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t161 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t161 + 0), ((uint8_t)55ULL));
                gm_t46lmulm8gaj3 t162 = gm_f_least_simd_kgm95at_sso7d0d((void *)NULL, cx, NULL, t154, t155, t158, t159, t160);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t162;
                goto gm_lb3;
            }
gm_lb18:;
            {
                uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t164 = (uint8_t)(t163 == ((uint8_t)57ULL));
                if (!t164) {
                    goto gm_lb22;
                }
                void * t165 = F.l0;
                gm_t88rcucg1b7uk t166 = gm_l2;
                uint32_t t167 = F.l10;
                gm_t46lmulm8gaj3 t168 = gm_f_map_simd_lc14o5p_sso7d0d((void *)NULL, cx, NULL, t165, t166, ((uint8_t)0), t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t168;
                goto gm_lb3;
            }
gm_lb22:;
            {
                uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t170 = (uint8_t)(t169 == ((uint8_t)59ULL));
                if (!t170) {
                    goto gm_lb23;
                }
                uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)&F.l3) + 4) + 0));
                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)0ULL));
                if (!t172) {
                    goto gm_lb23;
                }
                void * t173 = F.l0;
                gm_t88rcucg1b7uk t174 = gm_l2;
                uint32_t t175 = F.l10;
                gm_t46lmulm8gaj3 t176 = gm_f_map_simd_lc14o5p_sso7d0d((void *)NULL, cx, NULL, t173, t174, ((uint8_t)1), t175);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t176;
                goto gm_lb3;
            }
gm_lb23:;
            {
                uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t178 = (uint8_t)(t177 == ((uint8_t)60ULL));
                if (!t178) {
                    goto gm_lb24;
                }
                void * t179 = F.l0;
                gm_t88rcucg1b7uk t180 = gm_l2;
                gm_t88rcucg1b7uk t181 = gm_l8;
                uint32_t t182 = F.l10;
                uint32_t t183 = F.l12;
                gm_b16_8 t184 = gm_l6;
                gm_t46lmulm8gaj3 t185 = gm_f_shuffle_simd_cok22be_sso7d0d((void *)NULL, cx, NULL, t179, t180, t181, t182, t183, t184);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t185;
                goto gm_lb3;
            }
gm_lb24:;
            {
                gm_t46lmulm8gaj3 t186;
                memset(&t186, 0, sizeof t186);
                gm_l13 = t186;
                goto gm_lb3;
            }
gm_lb25:;
            gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 87, 18);
        }
gm_lb3:;
    }
    {
        {
            {
                uint8_t t187 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                if (!t187) {
                    goto gm_lb27;
                }
                gm_tj2m9dbh1ekv6 t188 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l13));
                gm_l14 = t188;
                gm_tj2m9dbh1ekv6 t189 = gm_l14;
                F.ret = t189;
                goto gm_fret;
            }
gm_lb27:;
        }
gm_lb26:;
        void * t190 = F.l0;
        uint32_t t191 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t190, ((uint64_t)16ULL), ((uint64_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t191;
        {
            {
                {
                    {
                        {
                            uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t193 = (uint8_t)(t192 == ((uint8_t)41ULL));
                            if (!t193) {
                                goto gm_lb31;
                            }
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t195 = (uint8_t)(t194 == ((uint8_t)42ULL));
                            if (!t195) {
                                goto gm_lb32;
                            }
                            goto gm_lb30;
                        }
gm_lb32:;
                        {
                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)43ULL));
                            if (!t197) {
                                goto gm_lb33;
                            }
                            goto gm_lb30;
                        }
gm_lb33:;
                        {
                            uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t199 = (uint8_t)(t198 == ((uint8_t)44ULL));
                            if (!t199) {
                                goto gm_lb34;
                            }
                            goto gm_lb30;
                        }
gm_lb34:;
                        {
                            uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t201 = (uint8_t)(t200 == ((uint8_t)45ULL));
                            if (!t201) {
                                goto gm_lb35;
                            }
                            goto gm_lb30;
                        }
gm_lb35:;
                        {
                            uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t203 = (uint8_t)(t202 == ((uint8_t)46ULL));
                            if (!t203) {
                                goto gm_lb36;
                            }
                            goto gm_lb30;
                        }
gm_lb36:;
                        goto gm_lb29;
                    }
gm_lb30:;
                    void * t204 = F.l0;
                    gm_t88rcucg1b7uk t205 = gm_l2;
                    gm_closure t206 = ((gm_closure){(void *)gm_f_fn_gcjmoi6, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t207 = gm_f_make_lanes_nvcdpmd_sso7d0d((void *)NULL, cx, NULL, t204, t205, t206);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t207;
                    goto gm_lb28;
                }
gm_lb29:;
                {
                    {
                        {
                            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t209 = (uint8_t)(t208 == ((uint8_t)47ULL));
                            if (!t209) {
                                goto gm_lb39;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t211 = (uint8_t)(t210 == ((uint8_t)48ULL));
                            if (!t211) {
                                goto gm_lb40;
                            }
                            goto gm_lb38;
                        }
gm_lb40:;
                        {
                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)49ULL));
                            if (!t213) {
                                goto gm_lb41;
                            }
                            goto gm_lb38;
                        }
gm_lb41:;
                        goto gm_lb37;
                    }
gm_lb38:;
                    void * t214 = F.l0;
                    gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                    uint32_t t216 = F.l15;
                    void * t217 = F.l0;
                    void * t218 = (void *)((uint8_t *)&F.l9);
                    uint32_t t219 = F.l10;
                    void * t220 = F.l0;
                    uint32_t t221 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t220, ((int64_t)0LL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tj2m9dbh1ekv6 t222 = gm_f_lane_at_8ocbjeu_sso7d0d((void *)NULL, cx, NULL, t217, t218, t219, t221);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t223 = gm_f_store_at_eiiu6iu_sso7d0d((void *)NULL, cx, NULL, t214, t215, t216, t222, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t224 = F.l0;
                    uint64_t t225 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    uint64_t x228 = t225;
                    uint64_t r226 = (uint64_t)(x228 - ((uint64_t)1ULL)); bool o227 = r226 > x228;
                    if (o227) gm_trap("integer overflow in `-`", gm_srcj2p0e46c0b51, 114, 25);
                    uint64_t t229 = r226;
                    gm_closure t230 = ((gm_closure){(void *)gm_f_fn_r7b36nr, (void *)&F.h, cx});
                    gm_b0_1 t231 = gm_f_each_lane_t007dc0_sso7d0d((void *)NULL, cx, NULL, t224, t229, t230);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t232 = F.l0;
                    gm_t88rcucg1b7uk t233 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                    uint32_t t234 = F.l15;
                    gm_tj2m9dbh1ekv6 t235 = gm_f_value_at_22le8av_sso7d0d((void *)NULL, cx, NULL, t232, t233, t234, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t235;
                    goto gm_lb28;
                }
gm_lb37:;
            }
            {
                {
                    {
                        {
                            uint8_t t236 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t237 = (uint8_t)(t236 == ((uint8_t)50ULL));
                            if (!t237) {
                                goto gm_lb44;
                            }
                            goto gm_lb43;
                        }
gm_lb44:;
                        {
                            uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t239 = (uint8_t)(t238 == ((uint8_t)51ULL));
                            if (!t239) {
                                goto gm_lb45;
                            }
                            goto gm_lb43;
                        }
gm_lb45:;
                        {
                            uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t241 = (uint8_t)(t240 == ((uint8_t)52ULL));
                            if (!t241) {
                                goto gm_lb46;
                            }
                            goto gm_lb43;
                        }
gm_lb46:;
                        {
                            uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t243 = (uint8_t)(t242 == ((uint8_t)53ULL));
                            if (!t243) {
                                goto gm_lb47;
                            }
                            goto gm_lb43;
                        }
gm_lb47:;
                        goto gm_lb42;
                    }
gm_lb43:;
                    void * t244 = F.l0;
                    gm_t88rcucg1b7uk t245 = gm_l2;
                    gm_t15hmfia7l7vj t246 = F.l3;
                    uint64_t t247 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    uint32_t t248 = F.l10;
                    gm_tj2m9dbh1ekv6 t249 = gm_f_mask_op_jsk34hg_sso7d0d((void *)NULL, cx, NULL, t244, t245, t246, t247, t248);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t249;
                    goto gm_lb28;
                }
gm_lb42:;
                {
                    uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)54ULL));
                    if (!t251) {
                        goto gm_lb48;
                    }
                    void * t252 = gm_l7;
                    gm_t88rcucg1b7uk t253 = gm_l2;
                    gm_tismvprs8r13f t254;
                    gm_f_lanes_of_g09btv8_sso7d0d((void *)&t254, (void *)NULL, cx, NULL, t252, t253);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t254;
                    void * t255 = F.l0;
                    void * t256 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t257, gm_srcj2p0e46c0b51, 124, 31);
                    gm_tj2m9dbh1ekv6 t258 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t256) + (uintptr_t)((uint64_t)2ULL) * 8));
                    uint32_t t259 = gm_f_scalar_at_ueuf00j_sso7d0d((void *)NULL, cx, NULL, t255, t258);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l17 = t259;
                    void * t260 = F.l0;
                    gm_t88rcucg1b7uk t261 = gm_l2;
                    gm_closure t262 = ((gm_closure){(void *)gm_f_fn_cua61rt, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t263 = gm_f_make_lanes_nvcdpmd_sso7d0d((void *)NULL, cx, NULL, t260, t261, t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t263;
                    goto gm_lb28;
                }
gm_lb48:;
                {
                    {
                        {
                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t265 = (uint8_t)(t264 == ((uint8_t)55ULL));
                            if (!t265) {
                                goto gm_lb51;
                            }
                            goto gm_lb50;
                        }
gm_lb51:;
                        {
                            uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t267 = (uint8_t)(t266 == ((uint8_t)56ULL));
                            if (!t267) {
                                goto gm_lb52;
                            }
                            goto gm_lb50;
                        }
gm_lb52:;
                        goto gm_lb49;
                    }
gm_lb50:;
                    void * t268 = F.l0;
                    gm_t88rcucg1b7uk t269 = gm_l2;
                    gm_closure t270 = ((gm_closure){(void *)gm_f_fn_jh7nc06, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t271 = gm_f_make_lanes_nvcdpmd_sso7d0d((void *)NULL, cx, NULL, t268, t269, t270);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t271;
                    goto gm_lb28;
                }
gm_lb49:;
            }
            {
                {
                    {
                        {
                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t273 = (uint8_t)(t272 == ((uint8_t)57ULL));
                            if (!t273) {
                                goto gm_lb55;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                        {
                            uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)58ULL));
                            if (!t275) {
                                goto gm_lb56;
                            }
                            goto gm_lb54;
                        }
gm_lb56:;
                        {
                            uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)59ULL));
                            if (!t277) {
                                goto gm_lb57;
                            }
                            goto gm_lb54;
                        }
gm_lb57:;
                        goto gm_lb53;
                    }
gm_lb54:;
                    void * t278 = gm_l7;
                    gm_t88rcucg1b7uk t279 = gm_l2;
                    gm_tismvprs8r13f t280;
                    gm_f_lanes_of_g09btv8_sso7d0d((void *)&t280, (void *)NULL, cx, NULL, t278, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l18 = t280;
                    {
                        {
                            uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t282 = (uint8_t)(t281 == ((uint8_t)57ULL));
                            if (!t282) {
                                goto gm_lb59;
                            }
                            gm_t15hmfia7l7vj t283;
                            GM_ST(uint8_t, (uint8_t *)&t283 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t283 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t283 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t283 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t283 + 0), ((uint8_t)20ULL));
                            F.l20 = t283;
                            goto gm_lb58;
                        }
gm_lb59:;
                        {
                            uint8_t t284 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t285 = (uint8_t)(t284 == ((uint8_t)58ULL));
                            if (!t285) {
                                goto gm_lb60;
                            }
                            gm_t15hmfia7l7vj t286;
                            GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t286 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)1ULL));
                            F.l20 = t286;
                            goto gm_lb58;
                        }
gm_lb60:;
                        {
                            uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t288 = (uint8_t)(t287 == ((uint8_t)59ULL));
                            if (!t288) {
                                goto gm_lb61;
                            }
                            gm_t9qkh0rsooc8d t289 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 4));
                            gm_l19 = t289;
                            gm_t9qkh0rsooc8d t290 = gm_l19;
                            gm_t15hmfia7l7vj t291 = gm_f_lane_scalar_hgnqjfe(t290);
                            F.l20 = t291;
                            goto gm_lb58;
                        }
gm_lb61:;
                        {
                            gm_trap("reached `@unreachable()`", gm_srcj2p0e46c0b51, 134, 22);
                        }
gm_lb62:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 130, 38);
                    }
gm_lb58:;
                    void * t292 = F.l0;
                    gm_t88rcucg1b7uk t293 = gm_l2;
                    uint32_t t294 = gm_f_temp_slot_3guqtdo_sso7d0d((void *)NULL, cx, NULL, t292, t293);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t294;
                    gm_closure t295 = ((gm_closure){(void *)gm_f_one_muppb3k, (void *)&F.h, cx});
                    gm_l22 = t295;
                    gm_l24 = ((uint64_t)0ULL);
                    uint64_t t296 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                    gm_l23 = t296;
                    {
                        for (;;) {
                            uint64_t t298 = gm_l24;
                            uint64_t t299 = gm_l23;
                            uint8_t t300 = (t298 < t299);
                            if (!t300) {
                                goto gm_lb63;
                            }
                            {
                                {
                                    {
                                        uint64_t t301 = gm_l24;
                                        gm_l25 = t301;
                                        gm_closure t302 = gm_l22;
                                        void * t303 = F.l0;
                                        uint64_t t304 = gm_l25;
                                        if (!((uint64_t)(t304) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 138, 41);
                                        int64_t t305 = (int64_t)t304;
                                        uint32_t t306 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t303, t305);
                                        if (gm_unw.kind) {
                                            goto gm_ll297;
                                        }
                                        gm_closure t307 = t302;
                                        gm_node *ccx308 = t307.cx;
                                        gm_node cn309; { gm_node *f = gm_find(cx, 587034433); if (f) { cn309 = *f; cn309.next = ccx308; ccx308 = &cn309; } }
                                        gm_node cn310; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn310 = *f; cn310.next = ccx308; ccx308 = &cn310; } }
                                        void * t311 = t307.code;
                                        gm_b0_1 t312;
                                        if (GM_PTR_TAGGED(t311)) {
                                            ((void (*)(uint32_t))GM_PTR_UNTAG(t311))(t306);
                                        } else {
                                            t312 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t311)(t307.env, ccx308, NULL, t306);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll297;
                                        }
                                        goto gm_lb66;
                                    }
gm_lb67:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 138, 13);
                                }
gm_lb66:;
                            }
gm_lb65:;
                            uint64_t t313 = gm_l24;
                            uint64_t t314 = (uint64_t)((uint64_t)t313 + (uint64_t)((uint64_t)1ULL));
                            gm_l24 = t314;
                        }
                    }
                    goto gm_ls315;
gm_ll297:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb63; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb65; }
                    }
                    goto gm_lad;
gm_ls315:;
gm_lb63:;
                    uint32_t t316 = F.l21;
                    gm_tj2m9dbh1ekv6 t317;
                    GM_ST(uint8_t, (uint8_t *)&t317 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t317 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t317 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t317 + 4), t316);
                    gm_l42 = t317;
                    goto gm_lb28;
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)60ULL));
                    if (!t319) {
                        goto gm_lb68;
                    }
                    void * t320 = F.l0;
                    gm_t88rcucg1b7uk t321 = gm_l2;
                    uint32_t t322 = gm_f_temp_slot_3guqtdo_sso7d0d((void *)NULL, cx, NULL, t320, t321);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t322;
                    gm_b16_8 t323 = gm_l6;
                    gm_l27 = t323;
                    gm_l28 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t325 = gm_l28;
                            uint64_t t326 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint8_t t327 = (t325 < t326);
                            if (!t327) {
                                goto gm_lb69;
                            }
                            {
                                uint64_t t328 = gm_l28;
                                void * t329 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                uint64_t t331 = gm_l28;
                                uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)t329) + (uintptr_t)t331 * 8));
                                gm_t2lqu8jsj511d t333;
                                GM_ST(uint64_t, ((uint8_t *)&t333 + 0), t328);
                                GM_ST(uint64_t, ((uint8_t *)&t333 + 8), t332);
                                gm_l43 = t333;
                                {
                                    {
                                        uint64_t t334 = GM_LD(uint64_t, ((uint8_t *)&gm_l43));
                                        gm_l29 = t334;
                                        uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                        gm_l30 = t335;
                                        uint64_t t336 = gm_l30;
                                        uint64_t t337 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                                        uint8_t t338 = (t336 >= t337);
                                        if (t338) {
                                            uint32_t t339 = F.l12;
                                            gm_l31 = t339;
                                        } else {
                                            uint32_t t340 = F.l10;
                                            gm_l31 = t340;
                                        }
                                        void * t341 = F.l0;
                                        gm_t88rcucg1b7uk t342 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                                        void * t343 = F.l0;
                                        uint32_t t344 = gm_l26;
                                        uint64_t t345 = gm_l29;
                                        uint64_t t346 = (uint64_t)t345;
                                        uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 16));
                                        uint64_t r348; bool o349 = __builtin_mul_overflow(t346, t347, &r348);
                                        if (o349) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 145, 50);
                                        uint64_t t350 = r348;
                                        uint32_t t351 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t343, t344, t350);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        void * t352 = F.l0;
                                        gm_t88rcucg1b7uk t353 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 8));
                                        uint32_t t354 = gm_l31;
                                        uint64_t t355 = gm_l30;
                                        uint64_t t356 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                                        if (t356 == 0) gm_trap("division by zero", gm_srcj2p0e46c0b51, 145, 93);
                                        uint64_t t357 = (uint64_t)(t355 % t356);
                                        uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 16));
                                        uint64_t r359; bool o360 = __builtin_mul_overflow(t357, t358, &r359);
                                        if (o360) gm_trap("integer overflow in `*`", gm_srcj2p0e46c0b51, 145, 93);
                                        uint64_t t361 = r359;
                                        gm_tj2m9dbh1ekv6 t362 = gm_f_value_at_22le8av_sso7d0d((void *)NULL, cx, NULL, t352, t353, t354, t361);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        gm_b0_1 t363 = gm_f_store_at_eiiu6iu_sso7d0d((void *)NULL, cx, NULL, t341, t342, t351, t362, ((uint64_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        goto gm_lb72;
                                    }
gm_lb73:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 143, 13);
                                }
gm_lb72:;
                            }
gm_lb71:;
                            uint64_t t364 = gm_l28;
                            uint64_t t365 = (uint64_t)((uint64_t)t364 + (uint64_t)((uint64_t)1ULL));
                            gm_l28 = t365;
                        }
                    }
                    goto gm_ls366;
gm_ll324:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb69; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb71; }
                    }
                    goto gm_lad;
gm_ls366:;
gm_lb69:;
                    uint32_t t367 = gm_l26;
                    gm_tj2m9dbh1ekv6 t368;
                    GM_ST(uint8_t, (uint8_t *)&t368 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t368 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t368 + 4), t367);
                    gm_l42 = t368;
                    goto gm_lb28;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)61ULL));
                    if (!t370) {
                        goto gm_lb74;
                    }
                    void * t371 = gm_l7;
                    void * t372 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t373 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t373)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t373, gm_srcj2p0e46c0b51, 150, 30);
                    gm_t88rcucg1b7uk t374 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t372) + (uintptr_t)((uint64_t)1ULL) * 4));
                    gm_tismvprs8r13f t375;
                    gm_f_lanes_of_g09btv8_sso7d0d((void *)&t375, (void *)NULL, cx, NULL, t371, t374);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l32 = t375;
                    void * t376 = F.l0;
                    gm_t88rcucg1b7uk t377 = gm_l2;
                    gm_closure t378 = ((gm_closure){(void *)gm_f_fn_ps03ud6, (void *)&F.h, cx});
                    gm_tj2m9dbh1ekv6 t379 = gm_f_make_lanes_nvcdpmd_sso7d0d((void *)NULL, cx, NULL, t376, t377, t378);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l42 = t379;
                    goto gm_lb28;
                }
gm_lb74:;
                {
                    gm_t15hmfia7l7vj t380 = F.l3;
                    uint8_t t381 = GM_LD(uint8_t, (((uint8_t *)&t380) + 0));
                    uint8_t t382 = (uint8_t)((t381 == ((uint8_t)62ULL)));
                    gm_t15hmfia7l7vj t383;
                    GM_ST(uint8_t, (uint8_t *)&t383 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t383 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t383 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t383 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t383 + 0), ((uint8_t)62ULL));
                    gm_l33 = t382;
                    void * t384 = F.l0;
                    void * t385 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t387 = gm_l33;
                    if (t387) {
                        gm_l44 = ((uint64_t)0ULL);
                    } else {
                        gm_l44 = ((uint64_t)1ULL);
                    }
                    uint64_t t388 = gm_l44;
                    if ((uintptr_t)t388 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t388, t386, gm_srcj2p0e46c0b51, 160, 37);
                    gm_tj2m9dbh1ekv6 t389 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t385) + (uintptr_t)t388 * 8));
                    gm_tcc1rq4n1avb2 t390 = gm_f_slice_parts_ntsi2ol_sso7d0d((void *)NULL, cx, NULL, t384, t389);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l45 = t390;
                    uint32_t t391 = GM_LD(uint32_t, ((uint8_t *)&gm_l45));
                    gm_l34 = t391;
                    uint32_t t392 = GM_LD(uint32_t, (((uint8_t *)&gm_l45) + 4));
                    gm_l35 = t392;
                    void * t393 = gm_l7;
                    uint8_t t394 = GM_LD(uint8_t, ((((uint8_t *)t393) + 432) + 2));
                    if (t394) {
                        void * t395 = F.l0;
                        gm_t9qkh0rsooc8d t396;
                        GM_ST(uint8_t, ((uint8_t *)&t396 + 0), ((uint8_t)42ULL));
                        gm_l36 = t396;
                        gm_t9qkh0rsooc8d t397;
                        GM_ST(uint8_t, ((uint8_t *)&t397 + 0), ((uint8_t)6ULL));
                        gm_l37 = t397;
                        uint32_t t398 = gm_l35;
                        gm_l38 = t398;
                        uint64_t t399 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                        if (!((uint64_t)(t399) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 161, 79);
                        int64_t t400 = (int64_t)t399;
                        gm_l39 = t400;
                        void * t401 = F.l0;
                        uint8_t t402 = gm_l33;
                        gm_t9qkh0rsooc8d t403;
                        GM_ST(uint8_t, ((uint8_t *)&t403 + 0), ((uint8_t)7ULL));
                        if (t402) {
                            gm_b16_8 t404;
                            GM_ST(void *, (uint8_t *)&t404, (void *)(gm_sqfrv3g5v9m2n));
                            GM_ST(uintptr_t, (uint8_t *)&t404 + 8, (uintptr_t)(4));
                            gm_l46 = t404;
                        } else {
                            gm_b16_8 t405;
                            GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s0ugop4l95o1j));
                            GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(5));
                            gm_l46 = t405;
                        }
                        gm_b16_8 t406 = gm_l46;
                        gm_tl874t2atnlh3 t407 = F.l1;
                        uint64_t t408 = GM_LD(uint64_t, ((uint8_t *)&F.l9));
                        if (!((uint64_t)(t408) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj2p0e46c0b51, 161, 149);
                        uint32_t t409 = (uint32_t)t408;
                        uint32_t t410 = gm_f_site_v0r04cv_sso7d0d((void *)NULL, cx, NULL, t401, t403, t406, t407, t409);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t410;
                        gm_t9qkh0rsooc8d t411 = gm_l36;
                        gm_t9qkh0rsooc8d t412 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                        gm_t9qkh0rsooc8d t413 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                        gm_t9qkh0rsooc8d t414 = gm_l37;
                        uint32_t t415 = gm_l38;
                        uint32_t t416 = gm_l40;
                        int64_t t417 = gm_l39;
                        gm_tv02ib90236ti t418;
                        GM_ST(uint8_t, (uint8_t *)&t418 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t418 + 6, 0);
                        GM_ST(uint32_t, (uint8_t *)&t418 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 0), t411);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 1), t412);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 2), t413);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t418 + 3), t414);
                        GM_ST(uint8_t, ((uint8_t *)&t418 + 4), ((uint8_t)1ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 8), t415);
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 12), ((uint32_t)4294967295ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 16), ((uint32_t)4294967295ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 20), t416);
                        GM_ST(uint32_t, ((uint8_t *)&t418 + 24), ((uint32_t)0ULL));
                        GM_ST(int64_t, ((uint8_t *)&t418 + 32), t417);
                        uint32_t t419 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t395, &t418);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t420 = gm_l33;
                    uint8_t t421 = (uint8_t)!t420;
                    if (t421) {
                        void * t422 = F.l0;
                        uint32_t t423 = gm_l34;
                        uint32_t t424 = F.l10;
                        void * t425 = gm_l7;
                        gm_t88rcucg1b7uk t426 = gm_l8;
                        uint64_t t427 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t425, t426);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t428 = gm_f_copy_mem_bs0tmiu_sso7d0d((void *)NULL, cx, NULL, t422, t423, t424, t427);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tj2m9dbh1ekv6 t429;
                        GM_ST(uint8_t, (uint8_t *)&t429 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t429 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t429 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)0ULL));
                        F.ret = t429;
                        goto gm_fret;
                    }
                    void * t430 = F.l0;
                    gm_t88rcucg1b7uk t431 = gm_l2;
                    uint32_t t432 = gm_f_temp_slot_3guqtdo_sso7d0d((void *)NULL, cx, NULL, t430, t431);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l41 = t432;
                    void * t433 = F.l0;
                    uint32_t t434 = gm_l41;
                    uint32_t t435 = gm_l34;
                    void * t436 = gm_l7;
                    gm_t88rcucg1b7uk t437 = gm_l2;
                    uint64_t t438 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t436, t437);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t439 = gm_f_copy_mem_bs0tmiu_sso7d0d((void *)NULL, cx, NULL, t433, t434, t435, t438);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t440 = gm_l41;
                    gm_tj2m9dbh1ekv6 t441;
                    GM_ST(uint8_t, (uint8_t *)&t441 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t441 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t441 + 0), ((uint8_t)2ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t441 + 4), t440);
                    gm_l42 = t441;
                    goto gm_lb28;
                }
gm_lb75:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcj2p0e46c0b51, 99, 5);
            }
        }
gm_lb28:;
    }
    {
        gm_tj2m9dbh1ekv6 t442 = gm_l42;
        F.ret = t442;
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
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_unary_nenbgdp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4) {
    struct gm_fr_vector_unary_nenbgdp F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    gm_tj2m9dbh1ekv6 gm_l7; /* r */
    GM_STACK_CHECK(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_t46lmulm8gaj3 gm_l8;
    void * t4 = F.l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_t88rcucg1b7uk t6 = gm_l2;
    gm_tismvprs8r13f t7;
    gm_f_lanes_of_g09btv8((void *)&t7, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t7;
    void * t8 = F.l0;
    gm_tj2m9dbh1ekv6 t9 = gm_l4;
    uint32_t t10 = gm_f_scalar_at_ueuf00j((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t10;
    gm_t9qkh0rsooc8d t11 = F.l3;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
    if (t13) {
        {
            {
                void * t15 = F.l0;
                gm_t88rcucg1b7uk t16 = gm_l2;
                uint32_t t17 = F.l6;
                gm_t46lmulm8gaj3 t18 = gm_f_negate_simd_mt971ae((void *)NULL, cx, NULL, t15, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t18;
                uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t19) {
                    goto gm_lb2;
                }
                gm_tj2m9dbh1ekv6 t20 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l8));
                gm_l7 = t20;
                gm_tj2m9dbh1ekv6 t21 = gm_l7;
                F.ret = t21;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t22 = F.l0;
    gm_t88rcucg1b7uk t23 = gm_l2;
    gm_closure t24 = ((gm_closure){(void *)gm_f_fn_noce765, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t25 = gm_f_make_lanes_nvcdpmd((void *)NULL, cx, NULL, t22, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_unary_nenbgdp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4) {
    struct gm_fr_vector_unary_nenbgdp F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    gm_tj2m9dbh1ekv6 gm_l7; /* r */
    GM_STACK_CHECK(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_t46lmulm8gaj3 gm_l8;
    void * t4 = F.l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_t88rcucg1b7uk t6 = gm_l2;
    gm_tismvprs8r13f t7;
    gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t7, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t7;
    void * t8 = F.l0;
    gm_tj2m9dbh1ekv6 t9 = gm_l4;
    uint32_t t10 = gm_f_scalar_at_ueuf00j_s8bq5vr((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t10;
    gm_t9qkh0rsooc8d t11 = F.l3;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
    if (t13) {
        {
            {
                void * t15 = F.l0;
                gm_t88rcucg1b7uk t16 = gm_l2;
                uint32_t t17 = F.l6;
                gm_t46lmulm8gaj3 t18 = gm_f_negate_simd_mt971ae_s8bq5vr((void *)NULL, cx, NULL, t15, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t18;
                uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t19) {
                    goto gm_lb2;
                }
                gm_tj2m9dbh1ekv6 t20 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l8));
                gm_l7 = t20;
                gm_tj2m9dbh1ekv6 t21 = gm_l7;
                F.ret = t21;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t22 = F.l0;
    gm_t88rcucg1b7uk t23 = gm_l2;
    gm_closure t24 = ((gm_closure){(void *)gm_f_fn_noce765, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t25 = gm_f_make_lanes_nvcdpmd_s8bq5vr((void *)NULL, cx, NULL, t22, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_vector_unary_nenbgdp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_tj2m9dbh1ekv6 a4) {
    struct gm_fr_vector_unary_nenbgdp F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tj2m9dbh1ekv6 gm_l4; /* x */
    gm_tj2m9dbh1ekv6 gm_l7; /* r */
    GM_STACK_CHECK(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_t46lmulm8gaj3 gm_l8;
    void * t4 = F.l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_t88rcucg1b7uk t6 = gm_l2;
    gm_tismvprs8r13f t7;
    gm_f_lanes_of_g09btv8_sso7d0d((void *)&t7, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t7;
    void * t8 = F.l0;
    gm_tj2m9dbh1ekv6 t9 = gm_l4;
    uint32_t t10 = gm_f_scalar_at_ueuf00j_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t10;
    gm_t9qkh0rsooc8d t11 = F.l3;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
    if (t13) {
        {
            {
                void * t15 = F.l0;
                gm_t88rcucg1b7uk t16 = gm_l2;
                uint32_t t17 = F.l6;
                gm_t46lmulm8gaj3 t18 = gm_f_negate_simd_mt971ae_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t18;
                uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t19) {
                    goto gm_lb2;
                }
                gm_tj2m9dbh1ekv6 t20 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l8));
                gm_l7 = t20;
                gm_tj2m9dbh1ekv6 t21 = gm_l7;
                F.ret = t21;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t22 = F.l0;
    gm_t88rcucg1b7uk t23 = gm_l2;
    gm_closure t24 = ((gm_closure){(void *)gm_f_fn_noce765, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t25 = gm_f_make_lanes_nvcdpmd_sso7d0d((void *)NULL, cx, NULL, t22, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
