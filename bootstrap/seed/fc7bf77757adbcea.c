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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c8nggig81m0_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgopk5hprtb_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_chb68ggkfpc_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; void * f2; } gm_t5r2drn9pjqkt;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; void * f4; } gm_t4tm0650nn5to;
_Static_assert(sizeof(gm_t5r2drn9pjqkt) == 24 && _Alignof(gm_t5r2drn9pjqkt) == 8 && offsetof(gm_t5r2drn9pjqkt, f0) == 0 && offsetof(gm_t5r2drn9pjqkt, f1) == 8 && offsetof(gm_t5r2drn9pjqkt, f2) == 16, "layout of `PendingBody`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tammvh1iespi3;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { uint64_t f0; gm_tiilmfd16v3fc f1; } gm_t4f5fr60fo50r;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t4tm0650nn5to) == 56 && _Alignof(gm_t4tm0650nn5to) == 8 && offsetof(gm_t4tm0650nn5to, f0) == 0 && offsetof(gm_t4tm0650nn5to, f1) == 16 && offsetof(gm_t4tm0650nn5to, f2) == 24 && offsetof(gm_t4tm0650nn5to, f3) == 40 && offsetof(gm_t4tm0650nn5to, f4) == 48, "layout of `OpInfo`");
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tammvh1iespi3) == 56 && _Alignof(gm_tammvh1iespi3) == 8 && offsetof(gm_tammvh1iespi3, f0) == 0 && offsetof(gm_tammvh1iespi3, f1) == 16 && offsetof(gm_tammvh1iespi3, f2) == 24 && offsetof(gm_tammvh1iespi3, f3) == 40, "layout of `EffectInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tnnjeerolos0a f0; gm_trqfvmjtt4sij f1; } gm_tdtrcq4ju76rh;
typedef struct { gm_t08olq97rscn3 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tema2sg9jt2g9;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
typedef struct { gm_tnpifv20irnph f0; uint8_t f1; uint8_t pe[7]; } gm_teseu4tn5o422;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
typedef struct { gm_tiilmfd16v3fc a[1]; } gm_tfe2ufaqq8re9;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tpv68m88f9lcr;
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4f5fr60fo50r) == 32 && _Alignof(gm_t4f5fr60fo50r) == 8 && offsetof(gm_t4f5fr60fo50r, f0) == 0 && offsetof(gm_t4f5fr60fo50r, f1) == 8, "layout of `(usize, EffectRef)`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdtrcq4ju76rh) == 48 && _Alignof(gm_tdtrcq4ju76rh) == 8 && offsetof(gm_tdtrcq4ju76rh, f0) == 0 && offsetof(gm_tdtrcq4ju76rh, f1) == 8, "layout of `ParamData`");
_Static_assert(sizeof(gm_tema2sg9jt2g9) == 88 && _Alignof(gm_tema2sg9jt2g9) == 8 && offsetof(gm_tema2sg9jt2g9, f0) == 0 && offsetof(gm_tema2sg9jt2g9, f1) == 32 && offsetof(gm_tema2sg9jt2g9, f2) == 40 && offsetof(gm_tema2sg9jt2g9, f3) == 56 && offsetof(gm_tema2sg9jt2g9, f4) == 64 && offsetof(gm_tema2sg9jt2g9, f5) == 72, "layout of `OpDecl`");
_Static_assert(sizeof(gm_teseu4tn5o422) == 24 && _Alignof(gm_teseu4tn5o422) == 8 && offsetof(gm_teseu4tn5o422, f0) == 0 && offsetof(gm_teseu4tn5o422, f1) == 16, "layout of `?EffectSet`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tfe2ufaqq8re9) == 24 && _Alignof(gm_tfe2ufaqq8re9) == 8 && offsetof(gm_tfe2ufaqq8re9, a) == 0, "layout of `[1]EffectRef`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(usize, ParamInfo)`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t p9[3]; gm_t9805qtonbsag f9; uint8_t p10[4]; uint64_t f10; gm_b16_8 f11; gm_b16_8 f12; gm_b16_8 f13; } gm_tl3kk5hlfr2df;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t428ue2u3hf5g v1; } f1; } gm_toa2vhe3l4hfr;
_Static_assert(sizeof(gm_tpv68m88f9lcr) == 56 && _Alignof(gm_tpv68m88f9lcr) == 8 && offsetof(gm_tpv68m88f9lcr, f0) == 0 && offsetof(gm_tpv68m88f9lcr, f1) == 32 && offsetof(gm_tpv68m88f9lcr, f2) == 40, "layout of `Constraint`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint64_t f0; gm_toa2vhe3l4hfr f1; } gm_tdr8bh2bm3fc8;
typedef struct { gm_tl3kk5hlfr2df f0; uint8_t f1; uint8_t pe[7]; } gm_te9r4j5mqom5p;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tl3kk5hlfr2df) == 200 && _Alignof(gm_tl3kk5hlfr2df) == 8 && offsetof(gm_tl3kk5hlfr2df, f0) == 0 && offsetof(gm_tl3kk5hlfr2df, f1) == 16 && offsetof(gm_tl3kk5hlfr2df, f2) == 32 && offsetof(gm_tl3kk5hlfr2df, f3) == 40 && offsetof(gm_tl3kk5hlfr2df, f4) == 56 && offsetof(gm_tl3kk5hlfr2df, f5) == 64 && offsetof(gm_tl3kk5hlfr2df, f6) == 80 && offsetof(gm_tl3kk5hlfr2df, f7) == 96 && offsetof(gm_tl3kk5hlfr2df, f8) == 128 && offsetof(gm_tl3kk5hlfr2df, f9) == 132 && offsetof(gm_tl3kk5hlfr2df, f10) == 144 && offsetof(gm_tl3kk5hlfr2df, f11) == 152 && offsetof(gm_tl3kk5hlfr2df, f12) == 168 && offsetof(gm_tl3kk5hlfr2df, f13) == 184, "layout of `FnSig`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_toa2vhe3l4hfr) == 40 && _Alignof(gm_toa2vhe3l4hfr) == 8 && offsetof(gm_toa2vhe3l4hfr, f0) == 0 && offsetof(gm_toa2vhe3l4hfr, f1) == 8, "layout of `GenericArg`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_tdr8bh2bm3fc8) == 48 && _Alignof(gm_tdr8bh2bm3fc8) == 8 && offsetof(gm_tdr8bh2bm3fc8, f0) == 0 && offsetof(gm_tdr8bh2bm3fc8, f1) == 8, "layout of `(usize, GenericArg)`");
_Static_assert(sizeof(gm_te9r4j5mqom5p) == 208 && _Alignof(gm_te9r4j5mqom5p) == 8 && offsetof(gm_te9r4j5mqom5p, f0) == 0 && offsetof(gm_te9r4j5mqom5p, f1) == 200, "layout of `?FnSig`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t6c63nqn0p47o v0; } f1; } gm_tpvb4j5d0u97f;
_Static_assert(sizeof(gm_tpvb4j5d0u97f) == 120 && _Alignof(gm_tpvb4j5d0u97f) == 8 && offsetof(gm_tpvb4j5d0u97f, f0) == 0 && offsetof(gm_tpvb4j5d0u97f, f1) == 8, "layout of `DeclState`");
struct gm_fr_add_fn_t4t83qh {
    gm_frame h;
    gm_tl3kk5hlfr2df l1; /* sig */
    gm_tdgfduqjheqdm l2; /* def */
    uint32_t ret;
};
struct gm_fr_arg_may_unify_d4uhoci {
    gm_frame h;
    gm_toa2vhe3l4hfr l1; /* a */
    gm_toa2vhe3l4hfr l2; /* b */
    uint8_t ret;
};
struct gm_fr_bare_effect_ref_a5ofmji {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* args */
    gm_tiilmfd16v3fc ret;
};
struct gm_fr_bodiless_def_u9kqo09 {
    gm_frame h;
    gm_tdgfduqjheqdm ret;
};
struct gm_fr_check_distinct_d4svq2h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_collect_terms_n8okg7m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_declare_effect_9n12hc8 {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* params */
    gm_tf2orqcrphmek l9; /* p */
    gm_trqfvmjtt4sij l18; /* ops */
    gm_tema2sg9jt2g9 l21; /* op */
    gm_trqfvmjtt4sij l22; /* op_params */
    gm_tf2orqcrphmek l25; /* p */
    gm_t6c63nqn0p47o ret;
};
struct gm_fr_declare_fn_6piolnr {
    gm_frame h;
    gm_tl3kk5hlfr2df l4; /* sig */
    gm_t5v0c8ia6a5mo l10; /* p */
    gm_t6c63nqn0p47o ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_effect_param_named_h2jeoo7 {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_effect_terms_bphj7th {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_1fu8oa9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_2k4643t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3jt8vgk_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6trg8r7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_93on7ms {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d0lhrvs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_eoluluh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fh7svmj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_he774nl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ito0pap {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_kgfehvr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lp0ck0u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_osbc35j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ot5ttb7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_p6mn4us {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_extend_74ac4hb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_teeh1mt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ovslcai {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_format_37dbjte {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4e7kcl2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6dj1oir {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h78agdq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hkr84is {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hlqjb25 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_kjp7rmf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_n6tblha {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ou539hh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u2rf7at {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uvukia4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vilpuor {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_effect_2msfvhg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fresh_param_442g4m9 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_has_splice_80pgqas {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_effect_sum_dd9le16 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_effects_kind_uutbf9u {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_site_8sr7vam {
    gm_frame h;
    gm_tet9guhev5r4u l2; /* i */
    uint8_t ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_084fcd6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5kg5cjm_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_a7rbkus {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_af74s0q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_qs7fohu {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vmvl81b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_may_coincide_f6v7r98 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_may_unify_8u40o1r {
    gm_frame h;
    gm_tlehlk3mrhb8h l3; /* ka */
    gm_tlehlk3mrhb8h l4; /* kb */
    gm_toa2vhe3l4hfr l54; /* p */
    uint8_t ret;
};
struct gm_fr_named_effect_set_s5gn1lr {
    gm_frame h;
    gm_teseu4tn5o422 ret;
};
struct gm_fr_namespace_owner_c3l764t {
    gm_frame h;
    gm_tn8h8p6g79tcs l13; /* v */
    gm_t9805qtonbsag ret;
};
struct gm_fr_new_literal_fn_oqjp4lg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_new_nested_fn_r5u4ioo {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_new_param_7010dt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_param_n8kgsdm {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_1arl00s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_472i7vl {
    gm_frame h;
    gm_tl3kk5hlfr2df l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_57kepgg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_700doiq {
    gm_frame h;
    gm_t4tm0650nn5to l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_bth3krn {
    gm_frame h;
    gm_tdtrcq4ju76rh l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d1r4h19 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_hv483nm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_o022ckl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_o8u01sh {
    gm_frame h;
    gm_t5v0c8ia6a5mo l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_puil3ql {
    gm_frame h;
    gm_tammvh1iespi3 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_roqi806 {
    gm_frame h;
    gm_tdgfduqjheqdm l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s5vr2a2 {
    gm_frame h;
    gm_toa2vhe3l4hfr l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_sp4si0f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_12ta4fr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4mbcm9u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4mifc6m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7sj41hq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_9a4nica {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_9c84ki2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_icepq2q {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_iloqstk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_lm3950p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_lq604tk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_m244brh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_qa970u6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_sh70ltr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_resolve_effect_arg_4h6q4qv {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_resolve_effect_list_uhjlh6o {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* terms */
    gm_tnpifv20irnph ret;
};
struct gm_fr_resolve_effect_ref_bggirs2 {
    gm_frame h;
    gm_trqfvmjtt4sij l13; /* targs */
    gm_t5si4verbkncp l19; /* t */
    gm_tqu3m2l3n8mnc ret;
};
struct gm_fr_resolve_effect_set_o7rc5od {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* v */
    gm_tnpifv20irnph ret;
};
struct gm_fr_resolve_fn_sig_pamuhve {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* params */
    gm_trqfvmjtt4sij l7; /* generics */
    gm_tf2orqcrphmek l12; /* p */
    gm_t5v0c8ia6a5mo l39; /* p */
    gm_t5v0c8ia6a5mo l42; /* q */
    gm_tpv68m88f9lcr l49; /* c */
    gm_te9r4j5mqom5p ret;
};
struct gm_fr_restore_scope_edqq1v8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_scope_mark_i3b2mvo {
    gm_frame h;
    gm_t66j1im9ip128 ret;
};
struct gm_fr_set_state_3j300fi {
    gm_frame h;
    gm_tpvb4j5d0u97f l2; /* v */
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
struct gm_fr_show_ref_aqt1t7c {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_splice_tj8iedl {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* args */
    gm_tiilmfd16v3fc ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_template_9o92cvv {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_truncate_7r782uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_daelje0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_dsb08pk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_type_ty_9ph2gbr {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_uses_native_inssqlq {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_d4uhoci(void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_d4uhoci_c(void * a0, gm_toa2vhe3l4hfr a1, gm_toa2vhe3l4hfr a2);
__attribute__((aligned(4))) void gm_f_bare_effect_ref_a5ofmji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_bare_effect_ref_a5ofmji_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_bodiless_def_u9kqo09(void *gm_out, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_tdgfduqjheqdm gm_f_bodiless_def_u9kqo09_c(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_distinct_d4svq2h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_distinct_d4svq2h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) int32_t gm_f_cmp_key_c6mirrv(void * a0, void * a1);
__attribute__((aligned(4))) int32_t gm_f_cmp_ref_8ntrqll(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_collect_terms_n8okg7m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_collect_terms_n8okg7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_comptime_type_message_937p2l2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_comptime_type_message_937p2l2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_comptime_type_problem_kslqu0q(void * a0, gm_csguankko4lmhd a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_constraint_s1juggf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_constraint_s1juggf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_declare_effect_9n12hc8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, const void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_declare_effect_9n12hc8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, const void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_declare_fn_6piolnr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_declare_fn_6piolnr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_method_candidate_e20bo1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_method_candidate_e20bo1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_effect_param_named_h2jeoo7(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_effect_set_vtcpipr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_effect_set_vtcpipr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_terms_bphj7th(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_terms_bphj7th_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1fu8oa9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2k4643t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_93on7ms(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d0lhrvs(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_eoluluh(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fh7svmj(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ito0pap(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kgfehvr(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lp0ck0u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_osbc35j(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ot5ttb7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p6mn4us(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_constraint_defer_52jt3m9(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_constraint_defer_52jt3m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_74ac4hb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_74ac4hb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37dbjte(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37dbjte_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4e7kcl2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4e7kcl2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6dj1oir(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6dj1oir_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h78agdq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h78agdq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hkr84is(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hkr84is_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlqjb25(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlqjb25_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kjp7rmf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kjp7rmf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6tblha(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6tblha_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ou539hh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ou539hh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u2rf7at(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u2rf7at_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uvukia4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uvukia4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vilpuor(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vilpuor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_effect_2msfvhg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_effect_2msfvhg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_has_splice_80pgqas(gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_effect_sum_dd9le16(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_is_effect_sum_dd9le16_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_effects_kind_uutbf9u(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_a7rbkus(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_a7rbkus_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qs7fohu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qs7fohu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_may_coincide_f6v7r98(void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_may_unify_8u40o1r(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_member_5fd2qm9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, uint64_t a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_member_5fd2qm9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, uint64_t a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_named_n1mcl3b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_named_n1mcl3b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_named_effect_set_s5gn1lr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_named_effect_set_s5gn1lr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_names_error_oet8t6b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_names_error_oet8t6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_namespace_owner_c3l764t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_namespace_owner_c3l764t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) uint32_t gm_f_new_literal_fn_oqjp4lg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint64_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tnpifv20irnph a6);
inline __attribute__((aligned(4))) uint32_t gm_f_new_literal_fn_oqjp4lg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint64_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tnpifv20irnph a6);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2);
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_not_first_class_dve75oi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_not_first_class_dve75oi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_param_n8kgsdm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_param_n8kgsdm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_57kepgg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_57kepgg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_700doiq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_700doiq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hv483nm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hv483nm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o022ckl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o022ckl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_puil3ql(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_puil3ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4si0f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4si0f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_12ta4fr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_12ta4fr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mifc6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mifc6m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9c84ki2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9c84ki2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_iloqstk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_iloqstk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lm3950p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lm3950p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sh70ltr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sh70ltr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_effect_arg_4h6q4qv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_effect_arg_4h6q4qv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_list_uhjlh6o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_list_uhjlh6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_effect_ref_bggirs2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_resolve_effect_ref_bggirs2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_set_o7rc5od(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_set_o7rc5od_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_fn_sig_pamuhve(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_resolve_fn_sig_pamuhve_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_type_jjodbei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_type_jjodbei_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_scope_mark_i3b2mvo(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_second_class_part_k6i54mk(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_splice_tj8iedl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_splice_tj8iedl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_param_3av4r8i(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const gm_c8nggig81m0_t gm_c8nggig81m0[1] __attribute__((aligned(8)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const gm_cgopk5hprtb_t gm_cgopk5hprtb[1] __attribute__((aligned(8)));
extern const gm_chb68ggkfpc_t gm_chb68ggkfpc[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0ad3307s8jmo[105];
extern const uint8_t gm_s0sivi9n1gpid[74];
extern const uint8_t gm_s21oa7eufb59l[58];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s43j3q24pq7de[26];
extern const uint8_t gm_s5agga61vhqnt[20];
extern const uint8_t gm_s8p6h6db1ftub[32];
extern const uint8_t gm_sa7gjgqof9s56[44];
extern const uint8_t gm_sa7j4ptirb62f[138];
extern const uint8_t gm_sa902c1tbtg0i[4];
extern const uint8_t gm_sa9e77lq9q04p[16];
extern const uint8_t gm_saaijhb2us085[61];
extern const uint8_t gm_sba4cjt08ps1i[58];
extern const uint8_t gm_sd0ituivocm5s[56];
extern const uint8_t gm_sdsd71bjtv81c[98];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfvsgjcg86bbl[45];
extern const uint8_t gm_sgb0oed9c3voo[5];
extern const uint8_t gm_sgbumttiou4de[8];
extern const uint8_t gm_sgmqtrfjl8vp3[52];
extern const uint8_t gm_shrjcq19uf7hi[78];
extern const uint8_t gm_si57nml2olpcu[109];
extern const uint8_t gm_sjljm9omp36ob[52];
extern const uint8_t gm_sjmk6gldfn3dv[155];
extern const uint8_t gm_sjn7r8164ej3q[132];
extern const uint8_t gm_sn0ac8j2fho01[22];
extern const uint8_t gm_snjq35j2j9d3c[113];
extern const uint8_t gm_sp929adkqo1cd[93];
extern const uint8_t gm_spfda095eoqse[34];
extern const uint8_t gm_spskd7qirpoe3[25];
extern const uint8_t gm_sq5p8t05ccn5h[24];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const uint8_t gm_sqmomekcvthk1[80];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcmhupam4se3h5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sreuoji88hidq[131];
extern const uint8_t gm_srrbkhseht8f5[22];
extern const uint8_t gm_sru9b7joelifi[61];
extern const uint8_t gm_sshv7blujc475[52];
extern const uint8_t gm_svurqcoqldl32[83];
extern const gm_tmpl gm_tpl1na3pd9egd42;
extern const gm_tmpl gm_tpl1trglbf33oss;
extern const gm_tmpl gm_tpl43224j8old0s;
extern const gm_tmpl gm_tpl5t4mm96lhl1f;
extern const gm_tmpl gm_tplegelorakvcn7;
extern const gm_tmpl gm_tplj4gqj9p0fguq;
extern const gm_tmpl gm_tpll1t63hmppo21;
extern const gm_tmpl gm_tpllg6ik7v6st8g;
extern const gm_tmpl gm_tpllij295ucsdin;
extern const gm_tmpl gm_tplm26197gg11b1;
extern const gm_tmpl gm_tplp7gdl2lerimh;
extern const gm_tmpl gm_tplukjghf5ng2te;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)1) return gm_eq9m6mvtmgde(a + 4, b + 4);
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_add_fn_t4t83qh F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 456);
        gm_b0_1 t4 = gm_f_push_472i7vl((void *)NULL, cx, NULL, t3, &(*(gm_tl3kk5hlfr2df *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 496);
        gm_b0_1 t7 = gm_f_push_roqi806((void *)NULL, cx, NULL, t6, &(*(gm_tdgfduqjheqdm *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 456) + 8));
    uint64_t x12 = t9;
    uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcmhupam4se3h5, 573, 6);
    uint64_t t13 = r10;
    if (!((uint64_t)(t13) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcmhupam4se3h5, 573, 5);
    uint32_t t14 = (uint32_t)t13;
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
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_add_fn_t4t83qh F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 456);
        gm_b0_1 t4 = gm_f_push_472i7vl_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tl3kk5hlfr2df *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 496);
        gm_b0_1 t7 = gm_f_push_roqi806_sso7d0d((void *)NULL, cx, NULL, t6, &(*(gm_tdgfduqjheqdm *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 456) + 8));
    uint64_t x12 = t9;
    uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcmhupam4se3h5, 573, 6);
    uint64_t t13 = r10;
    if (!((uint64_t)(t13) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcmhupam4se3h5, 573, 5);
    uint32_t t14 = (uint32_t)t13;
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
inline __attribute__((aligned(4))) void gm_f_bodiless_def_u9kqo09(void *gm_out, gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bodiless_def_u9kqo09 F;
    gm_t9qkh0rsooc8d gm_l0; /* kind */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t4 = gm_f_empty_slice_6trg8r7();
    gm_t9805qtonbsag t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 57, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 58, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 60, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 8), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 24), t4);
    GM_ST(void *, ((uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 40), ((void *)0));
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 48), t5);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tdgfduqjheqdm *)gm_out) + 56), ((uint8_t)0));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_effect_name_prpp0ip F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 224));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 224) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 351, 62);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_terms_bphj7th(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_effect_terms_bphj7th F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_qs7fohu((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_collect_terms_n8okg7m((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_terms_bphj7th_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_effect_terms_bphj7th F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_qs7fohu_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_collect_terms_n8okg7m_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_effects_r0iv3pv F;
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&t2));
    gm_tnpifv20irnph t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1fu8oa9(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1fu8oa9 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2k4643t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2k4643t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3jt8vgk_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6trg8r7 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_92arfe8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_93on7ms(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_93on7ms F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d0lhrvs(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d0lhrvs F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_eoluluh(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_eoluluh F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fh7svmj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fh7svmj F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_he774nl F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ito0pap(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ito0pap F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kgfehvr(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_kgfehvr F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lp0ck0u(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lp0ck0u F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_osbc35j(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_osbc35j F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ot5ttb7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ot5ttb7 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 200)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p6mn4us(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_p6mn4us F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_89glhjr F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_tl874t2atnlh3 t5 = gm_l1;
    gm_b16_8 t6 = gm_l2;
    gm_b0_1 t7 = gm_f_report_eardf07((void *)NULL, cx, NULL, t4, t5, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_89glhjr F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_tl874t2atnlh3 t5 = gm_l1;
    gm_b16_8 t6 = gm_l2;
    gm_b0_1 t7 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_74ac4hb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_74ac4hb F;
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
        gm_b0_1 t16 = gm_f_regrow_m244brh((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_74ac4hb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_74ac4hb F;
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
        gm_b0_1 t16 = gm_f_regrow_m244brh_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_teeh1mt F;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_ovslcai F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_teeh1mt(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37dbjte(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_37dbjte F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjljm9omp36ob));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplegelorakvcn7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37dbjte_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_37dbjte F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjljm9omp36ob));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplegelorakvcn7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4e7kcl2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4e7kcl2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snjq35j2j9d3c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(112));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplukjghf5ng2te), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4e7kcl2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4e7kcl2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snjq35j2j9d3c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(112));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplukjghf5ng2te), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6dj1oir(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6dj1oir F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s21oa7eufb59l));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllij295ucsdin), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6dj1oir_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6dj1oir F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s21oa7eufb59l));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllij295ucsdin), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h78agdq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h78agdq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sreuoji88hidq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(130));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllg6ik7v6st8g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h78agdq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h78agdq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sreuoji88hidq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(130));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllg6ik7v6st8g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hkr84is(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hkr84is F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shrjcq19uf7hi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(77));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5t4mm96lhl1f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hkr84is_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hkr84is F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shrjcq19uf7hi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(77));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5t4mm96lhl1f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlqjb25(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hlqjb25 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saaijhb2us085));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl1na3pd9egd42), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlqjb25_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hlqjb25 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saaijhb2us085));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl1na3pd9egd42), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kjp7rmf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kjp7rmf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5agga61vhqnt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll1t63hmppo21), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kjp7rmf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kjp7rmf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5agga61vhqnt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll1t63hmppo21), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6tblha(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_n6tblha F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s43j3q24pq7de));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplj4gqj9p0fguq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6tblha_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_n6tblha F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s43j3q24pq7de));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_2kt92vg_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplj4gqj9p0fguq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ou539hh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ou539hh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjn7r8164ej3q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(131));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1trglbf33oss), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ou539hh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ou539hh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjn7r8164ej3q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(131));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1trglbf33oss), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u2rf7at(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u2rf7at F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sru9b7joelifi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplm26197gg11b1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u2rf7at_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u2rf7at F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sru9b7joelifi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplm26197gg11b1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uvukia4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uvukia4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgmqtrfjl8vp3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp7gdl2lerimh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uvukia4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uvukia4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgmqtrfjl8vp3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp7gdl2lerimh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vilpuor(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vilpuor F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn0ac8j2fho01));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(21));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl43224j8old0s), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vilpuor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vilpuor F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn0ac8j2fho01));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(21));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl43224j8old0s), t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_effect_2msfvhg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fresh_effect_2msfvhg F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 224);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 224) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_src0ih77f43mhf2, 348, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0ih77f43mhf2, 348, 5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_effect_2msfvhg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fresh_effect_2msfvhg F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 224);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 224) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_src0ih77f43mhf2, 348, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0ih77f43mhf2, 348, 5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fresh_param_442g4m9 F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 264);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 264) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_src0ih77f43mhf2, 355, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0ih77f43mhf2, 355, 5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fresh_param_442g4m9 F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 264);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 264) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_src0ih77f43mhf2, 355, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0ih77f43mhf2, 355, 5);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_espvf96 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_ovslcai(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tf5srh4mp4b3i t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 16));
    gm_tf5srh4mp4b3i t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_effects_kind_uutbf9u(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_effects_kind_uutbf9u F;
    void * gm_l0; /* t */
    gm_t08olq97rscn3 gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)6ULL));
            if (!t6) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l1), ((((uint8_t *)t4) + 8) + 8), 32);
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sgbumttiou4de));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
            uint8_t t9 = (gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
            gm_l2 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l2 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t10 = gm_l2;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_site_8sr7vam F;
    void * gm_l0; /* p */
    void * gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    void * t4 = gm_l0;
    uint8_t t5 = (uint8_t)(GM_LD(void *, (((uint8_t *)t4) + 32)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)t4) + 32));
        gm_l1 = t6;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t7 = gm_l1;
            uint8_t t8 = GM_LD(uint8_t, ((((uint8_t *)t7) + 8) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)48ULL));
            if (!t9) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t7) + 8) + 8), 56);
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sa9e77lq9q04p));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(15));
            uint8_t t12 = (gm_eq0iqiubfm7e(((uint8_t *)&t10), ((uint8_t *)&t11)));
            gm_l3 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t13 = gm_l3;
    F.ret = t13;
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kg5cjm_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3jt8vgk_2();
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
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kg5cjm_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3jt8vgk_2();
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
inline __attribute__((aligned(4))) void gm_f_list_a7rbkus(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_a7rbkus F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p6mn4us();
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
inline __attribute__((aligned(4))) void gm_f_list_a7rbkus_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_a7rbkus F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p6mn4us();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_qs7fohu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qs7fohu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lp0ck0u();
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
inline __attribute__((aligned(4))) void gm_f_list_qs7fohu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qs7fohu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lp0ck0u();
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
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vmvl81b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fh7svmj();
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
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vmvl81b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fh7svmj();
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lookup_59juqoo F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* name */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 200));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 200) + 8));
    uint64_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcc2qutubarto1, 557, 78);
    void * t6 = (void *)((((uint8_t *)t3) + (uintptr_t)t5 * 192) + 56);
    gm_b16_8 t7 = gm_l2;
    gm_tf5srh4mp4b3i t8 = gm_f_get_espvf96(t6, t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_new_literal_fn_oqjp4lg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint64_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tnpifv20irnph a6) {
    struct gm_fr_new_literal_fn_oqjp4lg F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint64_t gm_l3; /* module */
    gm_b16_8 gm_l4; /* params */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tnpifv20irnph gm_l6; /* effects */
    GM_STACK_CHECK(&F, 173u);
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
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_tl874t2atnlh3 t4 = gm_l2;
    uint64_t t5 = gm_l3;
    gm_b16_8 t6 = gm_l4;
    gm_t88rcucg1b7uk t7 = gm_l5;
    gm_tnpifv20irnph t8 = gm_l6;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
    uint32_t t10 = gm_f_new_nested_fn_r5u4ioo((void *)NULL, cx, NULL, t2, t9, t3, t4, t5, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_literal_fn_oqjp4lg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint64_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tnpifv20irnph a6) {
    struct gm_fr_new_literal_fn_oqjp4lg F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint64_t gm_l3; /* module */
    gm_b16_8 gm_l4; /* params */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tnpifv20irnph gm_l6; /* effects */
    GM_STACK_CHECK(&F, 173u);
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
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_tl874t2atnlh3 t4 = gm_l2;
    uint64_t t5 = gm_l3;
    gm_b16_8 t6 = gm_l4;
    gm_t88rcucg1b7uk t7 = gm_l5;
    gm_tnpifv20irnph t8 = gm_l6;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
    uint32_t t10 = gm_f_new_nested_fn_r5u4ioo_sso7d0d((void *)NULL, cx, NULL, t2, t9, t3, t4, t5, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2) {
    struct gm_fr_new_param_7010dt4 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* name */
    gm_tnnjeerolos0a gm_l2; /* kind */
    uint32_t gm_l3; /* id */
    GM_STACK_CHECK(&F, 196u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b16_8 t4 = gm_l1;
    uint32_t t5 = gm_f_fresh_param_442g4m9((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t5;
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 1280);
        gm_tnnjeerolos0a t8 = gm_l2;
        gm_trqfvmjtt4sij t9;
        gm_f_list_5kg5cjm_2((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdtrcq4ju76rh t10;
        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 8), t9);
        gm_b0_1 t11 = gm_f_push_bth3krn((void *)NULL, cx, NULL, t7, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t12 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2) {
    struct gm_fr_new_param_7010dt4 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* name */
    gm_tnnjeerolos0a gm_l2; /* kind */
    uint32_t gm_l3; /* id */
    GM_STACK_CHECK(&F, 196u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b16_8 t4 = gm_l1;
    uint32_t t5 = gm_f_fresh_param_442g4m9_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t5;
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 1280);
        gm_tnnjeerolos0a t8 = gm_l2;
        gm_trqfvmjtt4sij t9;
        gm_f_list_5kg5cjm_2_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdtrcq4ju76rh t10;
        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 8), t9);
        gm_b0_1 t11 = gm_f_push_bth3krn_sso7d0d((void *)NULL, cx, NULL, t7, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t12 = gm_l3;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_param_n8kgsdm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_param_n8kgsdm F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)19ULL));
    GM_ST(uint32_t, ((uint8_t *)&t4 + 8), t3);
    gm_t88rcucg1b7uk t5 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_param_n8kgsdm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_param_n8kgsdm F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)19ULL));
    GM_ST(uint32_t, ((uint8_t *)&t4 + 8), t3);
    gm_t88rcucg1b7uk t5 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t4);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1arl00s F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_93on7ms();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qa970u6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1arl00s F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_93on7ms();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qa970u6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_472i7vl F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ot5ttb7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_icepq2q((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 200), ((uint8_t *)a1), 200);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 200)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_472i7vl F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ot5ttb7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_icepq2q_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 200), ((uint8_t *)a1), 200);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 200)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_57kepgg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_57kepgg F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lp0ck0u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sh70ltr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_57kepgg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_57kepgg F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lp0ck0u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sh70ltr_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_700doiq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_700doiq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p6mn4us();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_9c84ki2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_700doiq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_700doiq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p6mn4us();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_9c84ki2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bth3krn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2k4643t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_lq604tk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)a1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bth3krn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2k4643t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_lq604tk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)a1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_m244brh((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_m244brh_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hv483nm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_hv483nm F;
    void * gm_l0; /* l */
    gm_tep2drsl9408b gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_osbc35j();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_12ta4fr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hv483nm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_hv483nm F;
    void * gm_l0; /* l */
    gm_tep2drsl9408b gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_osbc35j();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_12ta4fr_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o022ckl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o022ckl F;
    void * gm_l0; /* l */
    gm_t5r2drn9pjqkt gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kgfehvr();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4mifc6m((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o022ckl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o022ckl F;
    void * gm_l0; /* l */
    gm_t5r2drn9pjqkt gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kgfehvr();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4mifc6m_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_puil3ql(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_puil3ql F;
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
        gm_b16_8 t9 = gm_f_empty_slice_eoluluh();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_iloqstk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_puil3ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_puil3ql F;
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
        gm_b16_8 t9 = gm_f_empty_slice_eoluluh();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_iloqstk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_roqi806 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1fu8oa9();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_9a4nica((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_roqi806 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1fu8oa9();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_9a4nica_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5vr2a2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4mbcm9u((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5vr2a2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4mbcm9u_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4si0f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_sp4si0f F;
    void * gm_l0; /* l */
    gm_tommf4j9upomc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d0lhrvs();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_lm3950p((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4si0f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_sp4si0f F;
    void * gm_l0; /* l */
    gm_tommf4j9upomc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d0lhrvs();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_lm3950p_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_12ta4fr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_12ta4fr F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_12ta4fr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_12ta4fr F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4mbcm9u F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4mbcm9u F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mifc6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4mifc6m F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mifc6m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4mifc6m F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_9a4nica F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_9a4nica F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9c84ki2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_9c84ki2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9c84ki2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_9c84ki2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_icepq2q F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)200ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_icepq2q F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)200ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_iloqstk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_iloqstk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_iloqstk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_iloqstk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lm3950p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_lm3950p F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lm3950p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_lm3950p F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_lq604tk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_lq604tk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_m244brh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_m244brh F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qa970u6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qa970u6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sh70ltr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sh70ltr F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sh70ltr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sh70ltr F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_eardf07 F;
    void * gm_l0; /* ds */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t4gut2c9fj1kt t5;
    gm_f_error_s6hn871((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_eardf07 F;
    void * gm_l0; /* ds */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t4gut2c9fj1kt t5;
    gm_f_error_s6hn871_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_scope_edqq1v8 F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* mark */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 1792);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1832);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1912);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1872);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_scope_mark_i3b2mvo(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_scope_mark_i3b2mvo F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1792) + 8));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 1832) + 8));
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 1912) + 8));
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 1872) + 8));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 8), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 16), t7);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 24), t9);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2) {
    struct gm_fr_set_state_3j300fi F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* id */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        gm_tpvb4j5d0u97f t4;
        gm_f_state_a5bnsjb((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, (((uint8_t *)t5) + 416));
        uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 416) + 8));
        uint64_t t8 = gm_l1;
        if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srclv0dcbbfhves, 855, 5);
        memmove((((uint8_t *)t6) + (uintptr_t)t8 * 120), ((uint8_t *)&F.l2), 120);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2) {
    struct gm_fr_set_state_3j300fi F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* id */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        gm_tpvb4j5d0u97f t4;
        gm_f_state_a5bnsjb_sso7d0d((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, (((uint8_t *)t5) + 416));
        uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 416) + 8));
        uint64_t t8 = gm_l1;
        if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srclv0dcbbfhves, 855, 5);
        memmove((((uint8_t *)t6) + (uintptr_t)t8 * 120), ((uint8_t *)&F.l2), 120);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
    gm_b16_8 t5 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_ref_aqt1t7c F;
    void * gm_l0; /* t */
    void * gm_l1; /* e */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 200u);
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
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_ref_aqt1t7c F;
    void * gm_l0; /* t */
    void * gm_l1; /* e */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 200u);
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
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) void gm_f_splice_tj8iedl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_splice_tj8iedl F;
    gm_t88rcucg1b7uk gm_l0; /* p */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_vmvl81b((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_t88rcucg1b7uk t4 = gm_l0;
        gm_toa2vhe3l4hfr t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 8), t4);
        gm_b0_1 t6 = gm_f_push_s5vr2a2((void *)NULL, cx, NULL, t3, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 0), ((uint32_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 8), t8);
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
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_template_9o92cvv F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 184));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 184) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 344, 56);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_7r782uc F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_daelje0 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_dsb08pk F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_upeumbt F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_type_ty_9ph2gbr F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)6ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_type_ty_9ph2gbr F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)6ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_2age34u F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_rcd2jln();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_b16_8 t5 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_t6j6smj7qoctu t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
    gm_tlehlk3mrhb8h t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t8 + 8), t7);
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t8);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_2age34u F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_rcd2jln();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_b16_8 t5 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_t6j6smj7qoctu t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
    gm_tlehlk3mrhb8h t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t8 + 8), t7);
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_uses_native_inssqlq F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (!gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 488);
        gm_tl874t2atnlh3 t7 = gm_l1;
        gm_b16_8 t8 = gm_l2;
        gm_tbgd14esf0jvi t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b0_1 t10 = gm_f_push_1arl00s((void *)NULL, cx, NULL, t6, &t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_uses_native_inssqlq F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (!gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 488);
        gm_tl874t2atnlh3 t7 = gm_l1;
        gm_b16_8 t8 = gm_l2;
        gm_tbgd14esf0jvi t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b0_1 t10 = gm_f_push_1arl00s_sso7d0d((void *)NULL, cx, NULL, t6, &t9);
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
extern __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
extern __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_d4uhoci(void * a0, const void * a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arg_may_unify_d4uhoci F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l3; /* x */
    gm_t88rcucg1b7uk gm_l4; /* y */
    gm_t428ue2u3hf5g gm_l5; /* x */
    gm_t428ue2u3hf5g gm_l6; /* y */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 314u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    memcpy(&F.l2, a2, sizeof F.l2);
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l1) + 8));
            gm_l3 = t19;
            {
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                    if (!t21) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 8));
                    gm_l4 = t22;
                    void * t23 = gm_l0;
                    gm_t88rcucg1b7uk t24 = gm_l3;
                    gm_t88rcucg1b7uk t25 = gm_l4;
                    uint8_t t26 = gm_f_may_unify_8u40o1r(t23, GM_CONV(gm_csguankko4lmhd, t24), GM_CONV(gm_csguankko4lmhd, t25));
                    gm_l9 = t26;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    void * t29 = gm_l0;
                    void * t30 = (void *)(((uint8_t *)t29) + 8);
                    gm_t88rcucg1b7uk t31 = gm_l3;
                    gm_f_kind_jcnt4hm((void *)&gm_l11, t30, GM_CONV(gm_csguankko4lmhd, t31));
                    {
                        {
                            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)19ULL));
                            if (!t33) {
                                goto gm_lb7;
                            }
                            gm_l10 = ((uint8_t)1);
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            gm_l10 = ((uint8_t)0);
                            goto gm_lb6;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 284, 22);
                    }
gm_lb6:;
                    uint8_t t34 = gm_l10;
                    gm_l9 = t34;
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 282, 17);
            }
gm_lb3:;
            uint8_t t35 = gm_l9;
            gm_l8 = t35;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)1ULL));
            if (!t37) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&gm_l5), (((uint8_t *)&F.l1) + 8), 32);
            {
                {
                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                    if (!t39) {
                        goto gm_lb11;
                    }
                    memmove(((uint8_t *)&gm_l6), (((uint8_t *)&F.l2) + 8), 32);
                    void * t40 = (void *)((uint8_t *)&gm_l5);
                    void * t41 = (void *)((uint8_t *)&gm_l6);
                    int32_t t42 = gm_f_cmp_key_c6mirrv(t40, t41);
                    uint8_t t43 = ((t42 == ((int32_t)0LL)));
                    gm_l12 = t43;
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                    if (!t45) {
                        goto gm_lb12;
                    }
                    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 8));
                    gm_l7 = t46;
                    void * t47 = gm_l0;
                    void * t48 = (void *)(((uint8_t *)t47) + 8);
                    gm_t88rcucg1b7uk t49 = gm_l7;
                    gm_f_kind_jcnt4hm((void *)&gm_l14, t48, GM_CONV(gm_csguankko4lmhd, t49));
                    {
                        {
                            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)19ULL));
                            if (!t51) {
                                goto gm_lb14;
                            }
                            gm_l13 = ((uint8_t)1);
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_l13 = ((uint8_t)0);
                            goto gm_lb13;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 288, 21);
                    }
gm_lb13:;
                    uint8_t t52 = gm_l13;
                    gm_l12 = t52;
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 286, 18);
            }
gm_lb10:;
            uint8_t t53 = gm_l12;
            gm_l8 = t53;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 281, 70);
    }
gm_lb1:;
    uint8_t t54 = gm_l8;
    F.ret = t54;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_d4uhoci_c(void * a0, gm_toa2vhe3l4hfr a1, gm_toa2vhe3l4hfr a2) { return gm_f_arg_may_unify_d4uhoci(a0, &a1, &a2); }
inline __attribute__((aligned(4))) void gm_f_bare_effect_ref_a5ofmji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_bare_effect_ref_a5ofmji F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* eff */
    gm_b16_8 gm_l2; /* params */
    uint8_t gm_l3; /* all_sets */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* p */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 584u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 1160));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 1160) + 8));
    uint32_t t15 = gm_l1;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcmhupam4se3h5, 465, 15);
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + (uintptr_t)t15 * 56) + 24));
    gm_l2 = t16;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t18 = (t17 > ((uint64_t)0ULL));
    gm_l3 = t18;
    gm_b16_8 t19 = gm_l2;
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t25 = gm_l5;
                {
                    {
                        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
                        gm_l6 = t26;
                        void * t27 = gm_l0;
                        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 1280));
                        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 1280) + 8));
                        uint32_t t30 = gm_l6;
                        if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srcmhupam4se3h5, 468, 12);
                        gm_tnnjeerolos0a t31 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t28) + (uintptr_t)t30 * 48));
                        uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t31) + 0));
                        uint8_t t33 = (uint8_t)(!(t32 == ((uint8_t)1ULL)));
                        gm_tnnjeerolos0a t34;
                        GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
                        if (t33) {
                            gm_l3 = ((uint8_t)0);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 467, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t35 = gm_l5;
            uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t36;
        }
    }
gm_lb1:;
    uint8_t t37 = gm_l3;
    uint8_t t38 = (uint8_t)!t37;
    if (t38) {
        uint32_t t39 = gm_l1;
        gm_b16_8 t40 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 0), t39);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 8), t41);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t42;
        gm_f_list_vmvl81b((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t42;
    }
    gm_b16_8 t43 = gm_l2;
    gm_l8 = t43;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t44 = gm_l9;
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb6;
            }
            {
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t49 = gm_l9;
                {
                    {
                        {
                            void * t50 = (void *)((uint8_t *)&F.l7);
                            void * t51 = gm_l0;
                            void * t52 = (void *)(((uint8_t *)t51) + 8);
                            gm_tnpifv20irnph t53 = gm_f_empty_effects_r0iv3pv();
                            gm_tlehlk3mrhb8h t54;
                            memset(&t54, 0, sizeof t54);
                            GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)25ULL));
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t54 + 8), t53);
                            gm_t88rcucg1b7uk t55 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t52, &t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_toa2vhe3l4hfr t56;
                            memset(&t56, 0, sizeof t56);
                            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t56 + 8), t55);
                            gm_b0_1 t57 = gm_f_push_s5vr2a2((void *)NULL, cx, NULL, t50, &t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 472, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t58 = gm_l9;
            uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t59;
        }
    }
gm_lb6:;
    {
        uint32_t t60 = gm_l1;
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 0), t60);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 8), t62);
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
inline __attribute__((aligned(4))) void gm_f_bare_effect_ref_a5ofmji_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_bare_effect_ref_a5ofmji F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* eff */
    gm_b16_8 gm_l2; /* params */
    uint8_t gm_l3; /* all_sets */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* p */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 584u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 1160));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 1160) + 8));
    uint32_t t15 = gm_l1;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcmhupam4se3h5, 465, 15);
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + (uintptr_t)t15 * 56) + 24));
    gm_l2 = t16;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t18 = (t17 > ((uint64_t)0ULL));
    gm_l3 = t18;
    gm_b16_8 t19 = gm_l2;
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t25 = gm_l5;
                {
                    {
                        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
                        gm_l6 = t26;
                        void * t27 = gm_l0;
                        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 1280));
                        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 1280) + 8));
                        uint32_t t30 = gm_l6;
                        if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srcmhupam4se3h5, 468, 12);
                        gm_tnnjeerolos0a t31 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t28) + (uintptr_t)t30 * 48));
                        uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t31) + 0));
                        uint8_t t33 = (uint8_t)(!(t32 == ((uint8_t)1ULL)));
                        gm_tnnjeerolos0a t34;
                        GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
                        if (t33) {
                            gm_l3 = ((uint8_t)0);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 467, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t35 = gm_l5;
            uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t36;
        }
    }
gm_lb1:;
    uint8_t t37 = gm_l3;
    uint8_t t38 = (uint8_t)!t37;
    if (t38) {
        uint32_t t39 = gm_l1;
        gm_b16_8 t40 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 0), t39);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 8), t41);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t42;
        gm_f_list_vmvl81b_sso7d0d((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t42;
    }
    gm_b16_8 t43 = gm_l2;
    gm_l8 = t43;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t44 = gm_l9;
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb6;
            }
            {
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t49 = gm_l9;
                {
                    {
                        {
                            void * t50 = (void *)((uint8_t *)&F.l7);
                            void * t51 = gm_l0;
                            void * t52 = (void *)(((uint8_t *)t51) + 8);
                            gm_tnpifv20irnph t53 = gm_f_empty_effects_r0iv3pv();
                            gm_tlehlk3mrhb8h t54;
                            memset(&t54, 0, sizeof t54);
                            GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)25ULL));
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t54 + 8), t53);
                            gm_t88rcucg1b7uk t55 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t52, &t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_toa2vhe3l4hfr t56;
                            memset(&t56, 0, sizeof t56);
                            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t56 + 8), t55);
                            gm_b0_1 t57 = gm_f_push_s5vr2a2_sso7d0d((void *)NULL, cx, NULL, t50, &t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 472, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t58 = gm_l9;
            uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t59;
        }
    }
gm_lb6:;
    {
        uint32_t t60 = gm_l1;
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 0), t60);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 8), t62);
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
extern __attribute__((aligned(4))) void gm_f_bodiless_def_u9kqo09(void *gm_out, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_tdgfduqjheqdm gm_f_bodiless_def_u9kqo09_c(gm_t9qkh0rsooc8d a0) { gm_tdgfduqjheqdm gm_r; gm_f_bodiless_def_u9kqo09(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_distinct_d4svq2h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_check_distinct_d4svq2h F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* refs */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_tiilmfd16v3fc gm_l6; /* a */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tiilmfd16v3fc gm_l9; /* b */
    GM_STACK_CHECK(&F, 603u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t4f5fr60fo50r gm_l10;
    gm_b16_8 t12 = gm_l2;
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
                {
                    uint64_t t16 = gm_l4;
                    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t19 = gm_l4;
                    gm_tiilmfd16v3fc t20 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)t17) + (uintptr_t)t19 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l10 + 0), t16);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l10 + 8), t20);
                }
                {
                    {
                        uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l5 = t21;
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l10) + 8), 24);
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t24 = gm_l5;
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 217, 23);
                        uint64_t t27 = r25;
                        uint64_t t28 = (uintptr_t)t27;
                        uint64_t t29 = (uintptr_t)t23;
                        if (t28 > t29 || t29 > (uintptr_t)t23) gm_trap_slice(t28, t29, t23, gm_srcmhupam4se3h5, 217, 18);
                        uint64_t t30 = ((uintptr_t)t23) - (uintptr_t)t27;
                        gm_b16_8 t31;
                        GM_ST(void *, (uint8_t *)&t31, (void *)(((uint8_t *)t22 + (uintptr_t)t27 * 24)));
                        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(t30));
                        gm_l7 = t31;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l8;
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t34 = (t32 < t33);
                                if (!t34) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t37 = gm_l8;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l9), (((uint8_t *)t35) + (uintptr_t)t37 * 24), 24);
                                            void * t38 = gm_l0;
                                            void * t39 = (void *)((uint8_t *)&gm_l6);
                                            void * t40 = (void *)((uint8_t *)&gm_l9);
                                            uint8_t t41 = gm_f_may_coincide_f6v7r98(t38, t39, t40);
                                            if (t41) {
                                                void * t42 = gm_l0;
                                                gm_tl874t2atnlh3 t43 = gm_l1;
                                                void * t44 = gm_l0;
                                                void * t45 = (void *)(((uint8_t *)t44) + 8);
                                                void * t46 = (void *)((uint8_t *)&gm_l6);
                                                gm_b16_8 t47 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t45, t46);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t48 = gm_l0;
                                                void * t49 = (void *)(((uint8_t *)t48) + 8);
                                                void * t50 = (void *)((uint8_t *)&gm_l9);
                                                gm_b16_8 t51 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t49, t50);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t52;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t47);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 16), t51);
                                                gm_b16_8 t53 = gm_f_format_4e7kcl2((void *)NULL, cx, NULL, &t52);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
                                                gm_b0_1 t55 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t42, t43, t54);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 217, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t56 = gm_l8;
                                uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                                gm_l8 = t57;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 216, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t58 = gm_l4;
            uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t59;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_distinct_d4svq2h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_check_distinct_d4svq2h F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* refs */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_tiilmfd16v3fc gm_l6; /* a */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tiilmfd16v3fc gm_l9; /* b */
    GM_STACK_CHECK(&F, 603u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t4f5fr60fo50r gm_l10;
    gm_b16_8 t12 = gm_l2;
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
                {
                    uint64_t t16 = gm_l4;
                    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t19 = gm_l4;
                    gm_tiilmfd16v3fc t20 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)t17) + (uintptr_t)t19 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l10 + 0), t16);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l10 + 8), t20);
                }
                {
                    {
                        uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l5 = t21;
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l10) + 8), 24);
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t24 = gm_l5;
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 217, 23);
                        uint64_t t27 = r25;
                        uint64_t t28 = (uintptr_t)t27;
                        uint64_t t29 = (uintptr_t)t23;
                        if (t28 > t29 || t29 > (uintptr_t)t23) gm_trap_slice(t28, t29, t23, gm_srcmhupam4se3h5, 217, 18);
                        uint64_t t30 = ((uintptr_t)t23) - (uintptr_t)t27;
                        gm_b16_8 t31;
                        GM_ST(void *, (uint8_t *)&t31, (void *)(((uint8_t *)t22 + (uintptr_t)t27 * 24)));
                        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(t30));
                        gm_l7 = t31;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l8;
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t34 = (t32 < t33);
                                if (!t34) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t37 = gm_l8;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l9), (((uint8_t *)t35) + (uintptr_t)t37 * 24), 24);
                                            void * t38 = gm_l0;
                                            void * t39 = (void *)((uint8_t *)&gm_l6);
                                            void * t40 = (void *)((uint8_t *)&gm_l9);
                                            uint8_t t41 = gm_f_may_coincide_f6v7r98(t38, t39, t40);
                                            if (t41) {
                                                void * t42 = gm_l0;
                                                gm_tl874t2atnlh3 t43 = gm_l1;
                                                void * t44 = gm_l0;
                                                void * t45 = (void *)(((uint8_t *)t44) + 8);
                                                void * t46 = (void *)((uint8_t *)&gm_l6);
                                                gm_b16_8 t47 = gm_f_show_ref_aqt1t7c_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t48 = gm_l0;
                                                void * t49 = (void *)(((uint8_t *)t48) + 8);
                                                void * t50 = (void *)((uint8_t *)&gm_l9);
                                                gm_b16_8 t51 = gm_f_show_ref_aqt1t7c_sso7d0d((void *)NULL, cx, NULL, t49, t50);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t52;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t47);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 16), t51);
                                                gm_b16_8 t53 = gm_f_format_4e7kcl2_sso7d0d((void *)NULL, cx, NULL, &t52);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
                                                gm_b0_1 t55 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t42, t43, t54);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 217, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t56 = gm_l8;
                                uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                                gm_l8 = t57;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 216, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t58 = gm_l4;
            uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t59;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_terms_n8okg7m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_collect_terms_n8okg7m F;
    void * gm_l0; /* e */
    void * gm_l1; /* out */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)13ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, (((((uint8_t *)t4) + 8) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, ((((((uint8_t *)t4) + 8) + 8) + 1) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            void * t11 = GM_LD(void *, (((((uint8_t *)t4) + 8) + 8) + 8));
            gm_l2 = t11;
            void * t12 = GM_LD(void *, (((((uint8_t *)t4) + 8) + 8) + 16));
            gm_l3 = t12;
            void * t13 = gm_l2;
            void * t14 = gm_l1;
            gm_b0_1 t15 = gm_f_collect_terms_n8okg7m((void *)NULL, cx, NULL, t13, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t16 = gm_l3;
            void * t17 = gm_l1;
            gm_b0_1 t18 = gm_f_collect_terms_n8okg7m((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t19 = gm_l1;
        void * t20 = gm_l0;
        gm_b0_1 t21 = gm_f_push_57kepgg((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_terms_n8okg7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_collect_terms_n8okg7m F;
    void * gm_l0; /* e */
    void * gm_l1; /* out */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)13ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, (((((uint8_t *)t4) + 8) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, ((((((uint8_t *)t4) + 8) + 8) + 1) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            void * t11 = GM_LD(void *, (((((uint8_t *)t4) + 8) + 8) + 8));
            gm_l2 = t11;
            void * t12 = GM_LD(void *, (((((uint8_t *)t4) + 8) + 8) + 16));
            gm_l3 = t12;
            void * t13 = gm_l2;
            void * t14 = gm_l1;
            gm_b0_1 t15 = gm_f_collect_terms_n8okg7m_sso7d0d((void *)NULL, cx, NULL, t13, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t16 = gm_l3;
            void * t17 = gm_l1;
            gm_b0_1 t18 = gm_f_collect_terms_n8okg7m_sso7d0d((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t19 = gm_l1;
        void * t20 = gm_l0;
        gm_b0_1 t21 = gm_f_push_57kepgg_sso7d0d((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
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
__attribute__((aligned(4))) void gm_f_declare_effect_9n12hc8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, const void * a3, void * a4) {
    struct gm_fr_declare_effect_9n12hc8 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    uint64_t gm_l2; /* decl */
    gm_t08olq97rscn3 gm_l3; /* name */
    void * gm_l4; /* lit */
    uint32_t gm_l5; /* eff */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint8_t gm_l10; /* is_type */
    uint8_t gm_l11; /* is_effects */
    void * gm_l12; /* t */
    gm_t08olq97rscn3 gm_l13; /* i */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t08olq97rscn3 gm_l16; /* n */
    uint32_t gm_l17; /* pid */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    gm_t88rcucg1b7uk gm_l26; /* ty */
    void * gm_l27; /* t */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_t08olq97rscn3 gm_l30; /* n */
    gm_t88rcucg1b7uk gm_l31; /* ret */
    void * gm_l32; /* r */
    void * gm_l33; /* d */
    GM_STACK_CHECK(&F, 2323u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_tnnjeerolos0a gm_l34;
    uint8_t gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    uint8_t gm_l37;
    gm_tlehlk3mrhb8h gm_l38;
    {
        void * t47 = gm_l0;
        void * t48 = (void *)(((uint8_t *)t47) + 8);
        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        uint32_t t50 = gm_f_fresh_effect_2msfvhg((void *)NULL, cx, NULL, t48, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t50;
        gm_trqfvmjtt4sij t51;
        gm_f_list_go2qg0b((void *)&t51, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t51;
        void * t52 = gm_l4;
        uint8_t t53 = (uint8_t)((((uint8_t *)t52))[16] != 0);
        if (t53) {
            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)t52));
            gm_l7 = t54;
        } else {
            gm_b16_8 t55 = gm_f_empty_slice_ito0pap();
            gm_l7 = t55;
        }
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t56 = gm_l8;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb1;
                }
                {
                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t61 = gm_l8;
                    {
                        {
                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t59) + (uintptr_t)t61 * 56), 56);
                            gm_l10 = ((uint8_t)0);
                            gm_l11 = ((uint8_t)0);
                            {
                                {
                                    uint8_t t62 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l9) + 24)) != 0);
                                    if (!t62) {
                                        goto gm_lb7;
                                    }
                                    void * t63 = GM_LD(void *, (((uint8_t *)&F.l9) + 24));
                                    gm_l12 = t63;
                                    {
                                        {
                                            void * t64 = gm_l12;
                                            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 8) + 0));
                                            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)6ULL));
                                            if (!t66) {
                                                goto gm_lb9;
                                            }
                                            memmove(((uint8_t *)&gm_l13), ((((uint8_t *)t64) + 8) + 8), 32);
                                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                            gm_b16_8 t68;
                                            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s2737i1iq57nf));
                                            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(4));
                                            uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                            gm_l10 = t69;
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    void * t70 = gm_l12;
                                    uint8_t t71 = gm_f_is_effects_kind_uutbf9u(t70);
                                    gm_l11 = t71;
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            {
                                {
                                    uint8_t t72 = gm_l10;
                                    uint8_t t73 = (uint8_t)!t72;
                                    if (!t73) {
                                        goto gm_lb11;
                                    }
                                    uint8_t t74 = gm_l11;
                                    uint8_t t75 = (uint8_t)!t74;
                                    if (!t75) {
                                        goto gm_lb11;
                                    }
                                    void * t76 = gm_l0;
                                    gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 40));
                                    gm_b16_8 t78;
                                    GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sp929adkqo1cd));
                                    GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(92));
                                    gm_b0_1 t79 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t76, t77, t78);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_l14 = t80;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t81 = gm_l15;
                                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t83 = (t81 < t82);
                                    if (!t83) {
                                        goto gm_lb12;
                                    }
                                    {
                                        void * t84 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t86 = gm_l15;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)t84) + (uintptr_t)t86 * 32), 32);
                                                }
                                                void * t87 = gm_l0;
                                                gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                                uint8_t t89 = gm_l11;
                                                if (t89) {
                                                    gm_tnnjeerolos0a t90;
                                                    GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)1ULL));
                                                    gm_l34 = t90;
                                                } else {
                                                    gm_tnnjeerolos0a t91;
                                                    GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)0ULL));
                                                    gm_l34 = t91;
                                                }
                                                gm_tnnjeerolos0a t92 = gm_l34;
                                                uint32_t t93 = gm_f_new_param_7010dt4((void *)NULL, cx, NULL, t87, t88, t92);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l17 = t93;
                                                void * t94 = (void *)((uint8_t *)&F.l6);
                                                uint32_t t95 = gm_l17;
                                                gm_b0_1 t96 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t94, t95);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                {
                                                    void * t97 = gm_l0;
                                                    void * t98 = (void *)(((uint8_t *)t97) + 1792);
                                                    gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                                    void * t100 = gm_l0;
                                                    void * t101 = (void *)(((uint8_t *)t100) + 8);
                                                    uint32_t t102 = gm_l17;
                                                    gm_t88rcucg1b7uk t103 = gm_f_param_n8kgsdm((void *)NULL, cx, NULL, t101, t102);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tep2drsl9408b t104;
                                                    GM_ST(uint32_t, (uint8_t *)&t104 + 20, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t104 + 0), t99);
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t104 + 16), t103);
                                                    gm_b0_1 t105 = gm_f_push_hv483nm((void *)NULL, cx, NULL, t98, &t104);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb15;
                                            }
gm_lb16:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 512, 9);
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t106 = gm_l15;
                                    uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t107;
                                }
                            }
gm_lb12:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 502, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t108 = gm_l8;
                uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t109;
            }
        }
gm_lb1:;
    }
    {
        void * t110 = gm_l0;
        void * t111 = (void *)(((uint8_t *)t110) + 1160);
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        uint64_t t113 = gm_l1;
        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t115 = gm_f_empty_slice_p6mn4us();
        gm_tammvh1iespi3 t116;
        GM_ST(gm_b16_8, ((uint8_t *)&t116 + 0), t112);
        GM_ST(uint64_t, ((uint8_t *)&t116 + 16), t113);
        GM_ST(gm_b16_8, ((uint8_t *)&t116 + 24), t114);
        GM_ST(gm_b16_8, ((uint8_t *)&t116 + 40), t115);
        gm_b0_1 t117 = gm_f_push_puil3ql((void *)NULL, cx, NULL, t111, &t116);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t118 = gm_l0;
        uint64_t t119 = gm_l2;
        uint32_t t120 = gm_l5;
        gm_t6c63nqn0p47o t121;
        memset(&t121, 0, sizeof t121);
        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)3ULL));
        GM_ST(uint32_t, ((uint8_t *)&t121 + 8), t120);
        gm_tpvb4j5d0u97f t122;
        GM_ST(uint8_t, (uint8_t *)&t122 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t122 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t122 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t6c63nqn0p47o, ((uint8_t *)&t122 + 8), t121);
        gm_b0_1 t123 = gm_f_set_state_3j300fi((void *)NULL, cx, NULL, t118, t119, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t124;
        gm_f_list_a7rbkus((void *)&t124, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t124;
        void * t125 = gm_l4;
        gm_b16_8 t126 = GM_LD(gm_b16_8, (((uint8_t *)t125) + 24));
        gm_l19 = t126;
        gm_l20 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t127 = gm_l20;
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint8_t t129 = (t127 < t128);
                if (!t129) {
                    goto gm_lb17;
                }
                {
                    void * t130 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t132 = gm_l20;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l21), (((uint8_t *)t130) + (uintptr_t)t132 * 88), 88);
                            }
                            {
                                gm_trqfvmjtt4sij t133;
                                gm_f_list_af74s0q((void *)&t133, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l22 = t133;
                            }
                            gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)&F.l21) + 40));
                            gm_l23 = t134;
                            gm_l24 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t135 = gm_l24;
                                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint8_t t137 = (t135 < t136);
                                    if (!t137) {
                                        goto gm_lb22;
                                    }
                                    {
                                        void * t138 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                        uint64_t t140 = gm_l24;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l25), (((uint8_t *)t138) + (uintptr_t)t140 * 56), 56);
                                                void * t141 = gm_l0;
                                                void * t142 = (void *)(((uint8_t *)t141) + 8);
                                                gm_t88rcucg1b7uk t143 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t142);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l26 = t143;
                                                {
                                                    {
                                                        uint8_t t144 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l25) + 24)) != 0);
                                                        if (!t144) {
                                                            goto gm_lb28;
                                                        }
                                                        void * t145 = GM_LD(void *, (((uint8_t *)&F.l25) + 24));
                                                        gm_l27 = t145;
                                                        void * t146 = gm_l0;
                                                        uint64_t t147 = gm_l1;
                                                        void * t148 = gm_l27;
                                                        gm_t88rcucg1b7uk t149 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t146, t147, t148);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l26 = t149;
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                    void * t150 = gm_l0;
                                                    gm_tl874t2atnlh3 t151 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l25) + 40));
                                                    gm_b16_8 t152;
                                                    GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s8p6h6db1ftub));
                                                    GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(31));
                                                    gm_b0_1 t153 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t150, t151, t152);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
gm_lb27:;
                                                {
                                                    {
                                                        gm_t9qkh0rsooc8d t154 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l21) + 32));
                                                        uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&t154) + 0));
                                                        uint8_t t156 = (uint8_t)((t155 == ((uint8_t)2ULL)));
                                                        if (!t156) {
                                                            goto gm_lb30;
                                                        }
                                                        void * t157 = gm_l0;
                                                        void * t158 = (void *)(((uint8_t *)t157) + 8);
                                                        gm_t88rcucg1b7uk t159 = gm_l26;
                                                        gm_t9qkh0rsooc8d t160;
                                                        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)2ULL));
                                                        gm_f_kind_jcnt4hm((void *)&gm_l36, t158, GM_CONV(gm_csguankko4lmhd, t159));
                                                        {
                                                            {
                                                                uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                                                                uint8_t t162 = (uint8_t)(t161 == ((uint8_t)15ULL));
                                                                if (!t162) {
                                                                    goto gm_lb32;
                                                                }
                                                                gm_l35 = ((uint8_t)1);
                                                                goto gm_lb31;
                                                            }
gm_lb32:;
                                                            {
                                                                gm_l35 = ((uint8_t)0);
                                                                goto gm_lb31;
                                                            }
gm_lb33:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 532, 36);
                                                        }
gm_lb31:;
                                                        uint8_t t163 = gm_l35;
                                                        if (!t163) {
                                                            goto gm_lb30;
                                                        }
                                                        void * t164 = gm_l0;
                                                        gm_tl874t2atnlh3 t165 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l25) + 40));
                                                        gm_b16_8 t166;
                                                        GM_ST(void *, (uint8_t *)&t166, (void *)(gm_sjmk6gldfn3dv));
                                                        GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(154));
                                                        gm_b0_1 t167 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t164, t165, t166);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb29;
                                                    }
gm_lb30:;
                                                }
gm_lb29:;
                                                gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                                gm_l28 = t168;
                                                gm_l29 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t169 = gm_l29;
                                                        uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                        uint8_t t171 = (t169 < t170);
                                                        if (!t171) {
                                                            goto gm_lb34;
                                                        }
                                                        {
                                                            void * t172 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                            uint64_t t174 = gm_l29;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&gm_l30), (((uint8_t *)t172) + (uintptr_t)t174 * 32), 32);
                                                                    }
                                                                    {
                                                                        void * t175 = (void *)((uint8_t *)&F.l22);
                                                                        gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l30));
                                                                        gm_t88rcucg1b7uk t177 = gm_l26;
                                                                        gm_tl874t2atnlh3 t178 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l30) + 16));
                                                                        gm_t9805qtonbsag t179;
                                                                        memset(&t179, 0, sizeof t179);
                                                                        gm_t5v0c8ia6a5mo t180;
                                                                        GM_ST(uint8_t, (uint8_t *)&t180 + 49, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t180 + 50, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t180 + 52, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t180 + 0), t176);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t180 + 16), t177);
                                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t180 + 20), t178);
                                                                        GM_ST(void *, ((uint8_t *)&t180 + 32), ((void *)0));
                                                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t180 + 40), t179);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t180 + 48), ((uint8_t)0));
                                                                        gm_b0_1 t181 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t175, &t180);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb37;
                                                                }
gm_lb38:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 535, 13);
                                                            }
gm_lb37:;
                                                        }
gm_lb36:;
                                                        uint64_t t182 = gm_l29;
                                                        uint64_t t183 = (uint64_t)((uint64_t)t182 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l29 = t183;
                                                    }
                                                }
gm_lb34:;
                                                goto gm_lb25;
                                            }
gm_lb26:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 524, 9);
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    uint64_t t184 = gm_l24;
                                    uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                                    gm_l24 = t185;
                                }
                            }
gm_lb22:;
                            void * t186 = gm_l0;
                            void * t187 = (void *)(((uint8_t *)t186) + 8);
                            gm_t88rcucg1b7uk t188 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t187);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t188;
                            {
                                {
                                    uint8_t t189 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l21) + 56)) != 0);
                                    if (!t189) {
                                        goto gm_lb40;
                                    }
                                    void * t190 = GM_LD(void *, (((uint8_t *)&F.l21) + 56));
                                    gm_l32 = t190;
                                    void * t191 = gm_l0;
                                    uint64_t t192 = gm_l1;
                                    void * t193 = gm_l32;
                                    gm_t88rcucg1b7uk t194 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t191, t192, t193);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l31 = t194;
                                    void * t195 = gm_l0;
                                    void * t196 = (void *)(((uint8_t *)t195) + 8);
                                    gm_t88rcucg1b7uk t197 = gm_l31;
                                    gm_f_kind_jcnt4hm((void *)&gm_l38, t196, GM_CONV(gm_csguankko4lmhd, t197));
                                    {
                                        {
                                            uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                            uint8_t t199 = (uint8_t)(t198 == ((uint8_t)15ULL));
                                            if (!t199) {
                                                goto gm_lb42;
                                            }
                                            gm_l37 = ((uint8_t)1);
                                            goto gm_lb41;
                                        }
gm_lb42:;
                                        {
                                            gm_l37 = ((uint8_t)0);
                                            goto gm_lb41;
                                        }
gm_lb43:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 542, 16);
                                    }
gm_lb41:;
                                    uint8_t t200 = gm_l37;
                                    if (t200) {
                                        void * t201 = gm_l0;
                                        void * t202 = gm_l32;
                                        gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t202) + 80));
                                        gm_b16_8 t204;
                                        GM_ST(void *, (uint8_t *)&t204, (void *)(gm_sa7j4ptirb62f));
                                        GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(137));
                                        gm_b0_1 t205 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t201, t203, t204);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb39;
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                            uint8_t t207 = (t206 > ((uint64_t)0ULL));
                            if (t207) {
                                void * t208 = gm_l0;
                                uint64_t t209 = gm_l1;
                                void * t210 = GM_LD(void *, ((uint8_t *)&F.l22));
                                uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t211)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t211, gm_srcmhupam4se3h5, 546, 76);
                                gm_t88rcucg1b7uk t212 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t210) + (uintptr_t)((uint64_t)0ULL) * 56) + 16));
                                gm_b0_1 t213 = gm_f_declare_method_candidate_e20bo1i((void *)NULL, cx, NULL, t208, t209, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l21)), t212);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t214 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l21) + 64)) != 0);
                                    if (!t214) {
                                        goto gm_lb45;
                                    }
                                    void * t215 = GM_LD(void *, (((uint8_t *)&F.l21) + 64));
                                    gm_l33 = t215;
                                    gm_t9qkh0rsooc8d t216 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l21) + 32));
                                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&t216) + 0));
                                    uint8_t t218 = (uint8_t)(!(t217 == ((uint8_t)0ULL)));
                                    gm_t9qkh0rsooc8d t219;
                                    GM_ST(uint8_t, ((uint8_t *)&t219 + 0), ((uint8_t)0ULL));
                                    if (t218) {
                                        void * t220 = gm_l0;
                                        void * t221 = gm_l33;
                                        gm_tl874t2atnlh3 t222 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t221) + 80));
                                        gm_b16_8 t223;
                                        GM_ST(void *, (uint8_t *)&t223, (void *)(gm_si57nml2olpcu));
                                        GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(108));
                                        gm_b0_1 t224 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t220, t222, t223);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb44;
                                }
gm_lb45:;
                            }
gm_lb44:;
                            {
                                void * t225 = (void *)((uint8_t *)&F.l18);
                                gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                gm_t9qkh0rsooc8d t227 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l21) + 32));
                                gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                                gm_t88rcucg1b7uk t229 = gm_l31;
                                void * t230 = GM_LD(void *, (((uint8_t *)&F.l21) + 64));
                                gm_t4tm0650nn5to t231;
                                GM_ST(uint8_t, (uint8_t *)&t231 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t231 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t231 + 20, 0);
                                GM_ST(uint32_t, (uint8_t *)&t231 + 44, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t231 + 0), t226);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t231 + 16), t227);
                                GM_ST(gm_b16_8, ((uint8_t *)&t231 + 24), t228);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t231 + 40), t229);
                                GM_ST(void *, ((uint8_t *)&t231 + 48), t230);
                                gm_b0_1 t232 = gm_f_push_700doiq((void *)NULL, cx, NULL, t225, &t231);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 522, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t233 = gm_l20;
                uint64_t t234 = (uint64_t)((uint64_t)t233 + (uint64_t)((uint64_t)1ULL));
                gm_l20 = t234;
            }
        }
gm_lb17:;
    }
    {
        void * t235 = gm_l0;
        void * t236 = (void *)(((uint8_t *)t235) + 1792);
        void * t237 = gm_l0;
        uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t237) + 1792) + 8));
        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
        uint64_t x242 = t238;
        uint64_t r240 = (uint64_t)(x242 - t239); bool o241 = r240 > x242;
        if (o241) gm_trap("integer overflow in `-`", gm_srcmhupam4se3h5, 552, 28);
        uint64_t t243 = r240;
        gm_f_truncate_7r782uc(t236, t243);
        void * t244 = gm_l0;
        void * t245 = GM_LD(void *, (((uint8_t *)t244) + 1160));
        uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t244) + 1160) + 8));
        uint32_t t247 = gm_l5;
        if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcmhupam4se3h5, 553, 5);
        gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
        GM_ST(gm_b16_8, ((((uint8_t *)t245) + (uintptr_t)t247 * 56) + 40), t248);
        uint32_t t249 = gm_l5;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)3ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t249);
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
__attribute__((aligned(4))) void gm_f_declare_effect_9n12hc8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, const void * a3, void * a4) {
    struct gm_fr_declare_effect_9n12hc8 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    uint64_t gm_l2; /* decl */
    gm_t08olq97rscn3 gm_l3; /* name */
    void * gm_l4; /* lit */
    uint32_t gm_l5; /* eff */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint8_t gm_l10; /* is_type */
    uint8_t gm_l11; /* is_effects */
    void * gm_l12; /* t */
    gm_t08olq97rscn3 gm_l13; /* i */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t08olq97rscn3 gm_l16; /* n */
    uint32_t gm_l17; /* pid */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    gm_t88rcucg1b7uk gm_l26; /* ty */
    void * gm_l27; /* t */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_t08olq97rscn3 gm_l30; /* n */
    gm_t88rcucg1b7uk gm_l31; /* ret */
    void * gm_l32; /* r */
    void * gm_l33; /* d */
    GM_STACK_CHECK(&F, 2323u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_tnnjeerolos0a gm_l34;
    uint8_t gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    uint8_t gm_l37;
    gm_tlehlk3mrhb8h gm_l38;
    {
        void * t47 = gm_l0;
        void * t48 = (void *)(((uint8_t *)t47) + 8);
        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        uint32_t t50 = gm_f_fresh_effect_2msfvhg_sso7d0d((void *)NULL, cx, NULL, t48, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t50;
        gm_trqfvmjtt4sij t51;
        gm_f_list_go2qg0b_sso7d0d((void *)&t51, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t51;
        void * t52 = gm_l4;
        uint8_t t53 = (uint8_t)((((uint8_t *)t52))[16] != 0);
        if (t53) {
            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)t52));
            gm_l7 = t54;
        } else {
            gm_b16_8 t55 = gm_f_empty_slice_ito0pap();
            gm_l7 = t55;
        }
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t56 = gm_l8;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb1;
                }
                {
                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t61 = gm_l8;
                    {
                        {
                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t59) + (uintptr_t)t61 * 56), 56);
                            gm_l10 = ((uint8_t)0);
                            gm_l11 = ((uint8_t)0);
                            {
                                {
                                    uint8_t t62 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l9) + 24)) != 0);
                                    if (!t62) {
                                        goto gm_lb7;
                                    }
                                    void * t63 = GM_LD(void *, (((uint8_t *)&F.l9) + 24));
                                    gm_l12 = t63;
                                    {
                                        {
                                            void * t64 = gm_l12;
                                            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 8) + 0));
                                            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)6ULL));
                                            if (!t66) {
                                                goto gm_lb9;
                                            }
                                            memmove(((uint8_t *)&gm_l13), ((((uint8_t *)t64) + 8) + 8), 32);
                                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                            gm_b16_8 t68;
                                            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s2737i1iq57nf));
                                            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(4));
                                            uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                            gm_l10 = t69;
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    void * t70 = gm_l12;
                                    uint8_t t71 = gm_f_is_effects_kind_uutbf9u(t70);
                                    gm_l11 = t71;
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            {
                                {
                                    uint8_t t72 = gm_l10;
                                    uint8_t t73 = (uint8_t)!t72;
                                    if (!t73) {
                                        goto gm_lb11;
                                    }
                                    uint8_t t74 = gm_l11;
                                    uint8_t t75 = (uint8_t)!t74;
                                    if (!t75) {
                                        goto gm_lb11;
                                    }
                                    void * t76 = gm_l0;
                                    gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 40));
                                    gm_b16_8 t78;
                                    GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sp929adkqo1cd));
                                    GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(92));
                                    gm_b0_1 t79 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t76, t77, t78);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_l14 = t80;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t81 = gm_l15;
                                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t83 = (t81 < t82);
                                    if (!t83) {
                                        goto gm_lb12;
                                    }
                                    {
                                        void * t84 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t86 = gm_l15;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)t84) + (uintptr_t)t86 * 32), 32);
                                                }
                                                void * t87 = gm_l0;
                                                gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                                uint8_t t89 = gm_l11;
                                                if (t89) {
                                                    gm_tnnjeerolos0a t90;
                                                    GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)1ULL));
                                                    gm_l34 = t90;
                                                } else {
                                                    gm_tnnjeerolos0a t91;
                                                    GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)0ULL));
                                                    gm_l34 = t91;
                                                }
                                                gm_tnnjeerolos0a t92 = gm_l34;
                                                uint32_t t93 = gm_f_new_param_7010dt4_sso7d0d((void *)NULL, cx, NULL, t87, t88, t92);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l17 = t93;
                                                void * t94 = (void *)((uint8_t *)&F.l6);
                                                uint32_t t95 = gm_l17;
                                                gm_b0_1 t96 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                {
                                                    void * t97 = gm_l0;
                                                    void * t98 = (void *)(((uint8_t *)t97) + 1792);
                                                    gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                                    void * t100 = gm_l0;
                                                    void * t101 = (void *)(((uint8_t *)t100) + 8);
                                                    uint32_t t102 = gm_l17;
                                                    gm_t88rcucg1b7uk t103 = gm_f_param_n8kgsdm_sso7d0d((void *)NULL, cx, NULL, t101, t102);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tep2drsl9408b t104;
                                                    GM_ST(uint32_t, (uint8_t *)&t104 + 20, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t104 + 0), t99);
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t104 + 16), t103);
                                                    gm_b0_1 t105 = gm_f_push_hv483nm_sso7d0d((void *)NULL, cx, NULL, t98, &t104);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb15;
                                            }
gm_lb16:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 512, 9);
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t106 = gm_l15;
                                    uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t107;
                                }
                            }
gm_lb12:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 502, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t108 = gm_l8;
                uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t109;
            }
        }
gm_lb1:;
    }
    {
        void * t110 = gm_l0;
        void * t111 = (void *)(((uint8_t *)t110) + 1160);
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        uint64_t t113 = gm_l1;
        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t115 = gm_f_empty_slice_p6mn4us();
        gm_tammvh1iespi3 t116;
        GM_ST(gm_b16_8, ((uint8_t *)&t116 + 0), t112);
        GM_ST(uint64_t, ((uint8_t *)&t116 + 16), t113);
        GM_ST(gm_b16_8, ((uint8_t *)&t116 + 24), t114);
        GM_ST(gm_b16_8, ((uint8_t *)&t116 + 40), t115);
        gm_b0_1 t117 = gm_f_push_puil3ql_sso7d0d((void *)NULL, cx, NULL, t111, &t116);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t118 = gm_l0;
        uint64_t t119 = gm_l2;
        uint32_t t120 = gm_l5;
        gm_t6c63nqn0p47o t121;
        memset(&t121, 0, sizeof t121);
        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)3ULL));
        GM_ST(uint32_t, ((uint8_t *)&t121 + 8), t120);
        gm_tpvb4j5d0u97f t122;
        GM_ST(uint8_t, (uint8_t *)&t122 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t122 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t122 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t6c63nqn0p47o, ((uint8_t *)&t122 + 8), t121);
        gm_b0_1 t123 = gm_f_set_state_3j300fi_sso7d0d((void *)NULL, cx, NULL, t118, t119, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t124;
        gm_f_list_a7rbkus_sso7d0d((void *)&t124, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t124;
        void * t125 = gm_l4;
        gm_b16_8 t126 = GM_LD(gm_b16_8, (((uint8_t *)t125) + 24));
        gm_l19 = t126;
        gm_l20 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t127 = gm_l20;
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint8_t t129 = (t127 < t128);
                if (!t129) {
                    goto gm_lb17;
                }
                {
                    void * t130 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t132 = gm_l20;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l21), (((uint8_t *)t130) + (uintptr_t)t132 * 88), 88);
                            }
                            {
                                gm_trqfvmjtt4sij t133;
                                gm_f_list_af74s0q_sso7d0d((void *)&t133, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l22 = t133;
                            }
                            gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)&F.l21) + 40));
                            gm_l23 = t134;
                            gm_l24 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t135 = gm_l24;
                                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint8_t t137 = (t135 < t136);
                                    if (!t137) {
                                        goto gm_lb22;
                                    }
                                    {
                                        void * t138 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                        uint64_t t140 = gm_l24;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l25), (((uint8_t *)t138) + (uintptr_t)t140 * 56), 56);
                                                void * t141 = gm_l0;
                                                void * t142 = (void *)(((uint8_t *)t141) + 8);
                                                gm_t88rcucg1b7uk t143 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t142);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l26 = t143;
                                                {
                                                    {
                                                        uint8_t t144 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l25) + 24)) != 0);
                                                        if (!t144) {
                                                            goto gm_lb28;
                                                        }
                                                        void * t145 = GM_LD(void *, (((uint8_t *)&F.l25) + 24));
                                                        gm_l27 = t145;
                                                        void * t146 = gm_l0;
                                                        uint64_t t147 = gm_l1;
                                                        void * t148 = gm_l27;
                                                        gm_t88rcucg1b7uk t149 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t146, t147, t148);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l26 = t149;
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                    void * t150 = gm_l0;
                                                    gm_tl874t2atnlh3 t151 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l25) + 40));
                                                    gm_b16_8 t152;
                                                    GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s8p6h6db1ftub));
                                                    GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(31));
                                                    gm_b0_1 t153 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t150, t151, t152);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
gm_lb27:;
                                                {
                                                    {
                                                        gm_t9qkh0rsooc8d t154 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l21) + 32));
                                                        uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&t154) + 0));
                                                        uint8_t t156 = (uint8_t)((t155 == ((uint8_t)2ULL)));
                                                        if (!t156) {
                                                            goto gm_lb30;
                                                        }
                                                        void * t157 = gm_l0;
                                                        void * t158 = (void *)(((uint8_t *)t157) + 8);
                                                        gm_t88rcucg1b7uk t159 = gm_l26;
                                                        gm_t9qkh0rsooc8d t160;
                                                        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)2ULL));
                                                        gm_f_kind_jcnt4hm((void *)&gm_l36, t158, GM_CONV(gm_csguankko4lmhd, t159));
                                                        {
                                                            {
                                                                uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                                                                uint8_t t162 = (uint8_t)(t161 == ((uint8_t)15ULL));
                                                                if (!t162) {
                                                                    goto gm_lb32;
                                                                }
                                                                gm_l35 = ((uint8_t)1);
                                                                goto gm_lb31;
                                                            }
gm_lb32:;
                                                            {
                                                                gm_l35 = ((uint8_t)0);
                                                                goto gm_lb31;
                                                            }
gm_lb33:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 532, 36);
                                                        }
gm_lb31:;
                                                        uint8_t t163 = gm_l35;
                                                        if (!t163) {
                                                            goto gm_lb30;
                                                        }
                                                        void * t164 = gm_l0;
                                                        gm_tl874t2atnlh3 t165 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l25) + 40));
                                                        gm_b16_8 t166;
                                                        GM_ST(void *, (uint8_t *)&t166, (void *)(gm_sjmk6gldfn3dv));
                                                        GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(154));
                                                        gm_b0_1 t167 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t164, t165, t166);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb29;
                                                    }
gm_lb30:;
                                                }
gm_lb29:;
                                                gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                                gm_l28 = t168;
                                                gm_l29 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t169 = gm_l29;
                                                        uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                        uint8_t t171 = (t169 < t170);
                                                        if (!t171) {
                                                            goto gm_lb34;
                                                        }
                                                        {
                                                            void * t172 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                            uint64_t t174 = gm_l29;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&gm_l30), (((uint8_t *)t172) + (uintptr_t)t174 * 32), 32);
                                                                    }
                                                                    {
                                                                        void * t175 = (void *)((uint8_t *)&F.l22);
                                                                        gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l30));
                                                                        gm_t88rcucg1b7uk t177 = gm_l26;
                                                                        gm_tl874t2atnlh3 t178 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l30) + 16));
                                                                        gm_t9805qtonbsag t179;
                                                                        memset(&t179, 0, sizeof t179);
                                                                        gm_t5v0c8ia6a5mo t180;
                                                                        GM_ST(uint8_t, (uint8_t *)&t180 + 49, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t180 + 50, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t180 + 52, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t180 + 0), t176);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t180 + 16), t177);
                                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t180 + 20), t178);
                                                                        GM_ST(void *, ((uint8_t *)&t180 + 32), ((void *)0));
                                                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t180 + 40), t179);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t180 + 48), ((uint8_t)0));
                                                                        gm_b0_1 t181 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t175, &t180);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb37;
                                                                }
gm_lb38:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 535, 13);
                                                            }
gm_lb37:;
                                                        }
gm_lb36:;
                                                        uint64_t t182 = gm_l29;
                                                        uint64_t t183 = (uint64_t)((uint64_t)t182 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l29 = t183;
                                                    }
                                                }
gm_lb34:;
                                                goto gm_lb25;
                                            }
gm_lb26:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 524, 9);
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    uint64_t t184 = gm_l24;
                                    uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                                    gm_l24 = t185;
                                }
                            }
gm_lb22:;
                            void * t186 = gm_l0;
                            void * t187 = (void *)(((uint8_t *)t186) + 8);
                            gm_t88rcucg1b7uk t188 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t187);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t188;
                            {
                                {
                                    uint8_t t189 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l21) + 56)) != 0);
                                    if (!t189) {
                                        goto gm_lb40;
                                    }
                                    void * t190 = GM_LD(void *, (((uint8_t *)&F.l21) + 56));
                                    gm_l32 = t190;
                                    void * t191 = gm_l0;
                                    uint64_t t192 = gm_l1;
                                    void * t193 = gm_l32;
                                    gm_t88rcucg1b7uk t194 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t191, t192, t193);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l31 = t194;
                                    void * t195 = gm_l0;
                                    void * t196 = (void *)(((uint8_t *)t195) + 8);
                                    gm_t88rcucg1b7uk t197 = gm_l31;
                                    gm_f_kind_jcnt4hm((void *)&gm_l38, t196, GM_CONV(gm_csguankko4lmhd, t197));
                                    {
                                        {
                                            uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                            uint8_t t199 = (uint8_t)(t198 == ((uint8_t)15ULL));
                                            if (!t199) {
                                                goto gm_lb42;
                                            }
                                            gm_l37 = ((uint8_t)1);
                                            goto gm_lb41;
                                        }
gm_lb42:;
                                        {
                                            gm_l37 = ((uint8_t)0);
                                            goto gm_lb41;
                                        }
gm_lb43:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 542, 16);
                                    }
gm_lb41:;
                                    uint8_t t200 = gm_l37;
                                    if (t200) {
                                        void * t201 = gm_l0;
                                        void * t202 = gm_l32;
                                        gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t202) + 80));
                                        gm_b16_8 t204;
                                        GM_ST(void *, (uint8_t *)&t204, (void *)(gm_sa7j4ptirb62f));
                                        GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(137));
                                        gm_b0_1 t205 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t201, t203, t204);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb39;
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                            uint8_t t207 = (t206 > ((uint64_t)0ULL));
                            if (t207) {
                                void * t208 = gm_l0;
                                uint64_t t209 = gm_l1;
                                void * t210 = GM_LD(void *, ((uint8_t *)&F.l22));
                                uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t211)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t211, gm_srcmhupam4se3h5, 546, 76);
                                gm_t88rcucg1b7uk t212 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t210) + (uintptr_t)((uint64_t)0ULL) * 56) + 16));
                                gm_b0_1 t213 = gm_f_declare_method_candidate_e20bo1i_sso7d0d((void *)NULL, cx, NULL, t208, t209, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l21)), t212);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t214 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l21) + 64)) != 0);
                                    if (!t214) {
                                        goto gm_lb45;
                                    }
                                    void * t215 = GM_LD(void *, (((uint8_t *)&F.l21) + 64));
                                    gm_l33 = t215;
                                    gm_t9qkh0rsooc8d t216 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l21) + 32));
                                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&t216) + 0));
                                    uint8_t t218 = (uint8_t)(!(t217 == ((uint8_t)0ULL)));
                                    gm_t9qkh0rsooc8d t219;
                                    GM_ST(uint8_t, ((uint8_t *)&t219 + 0), ((uint8_t)0ULL));
                                    if (t218) {
                                        void * t220 = gm_l0;
                                        void * t221 = gm_l33;
                                        gm_tl874t2atnlh3 t222 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t221) + 80));
                                        gm_b16_8 t223;
                                        GM_ST(void *, (uint8_t *)&t223, (void *)(gm_si57nml2olpcu));
                                        GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(108));
                                        gm_b0_1 t224 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t220, t222, t223);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb44;
                                }
gm_lb45:;
                            }
gm_lb44:;
                            {
                                void * t225 = (void *)((uint8_t *)&F.l18);
                                gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                gm_t9qkh0rsooc8d t227 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l21) + 32));
                                gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                                gm_t88rcucg1b7uk t229 = gm_l31;
                                void * t230 = GM_LD(void *, (((uint8_t *)&F.l21) + 64));
                                gm_t4tm0650nn5to t231;
                                GM_ST(uint8_t, (uint8_t *)&t231 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t231 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t231 + 20, 0);
                                GM_ST(uint32_t, (uint8_t *)&t231 + 44, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t231 + 0), t226);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t231 + 16), t227);
                                GM_ST(gm_b16_8, ((uint8_t *)&t231 + 24), t228);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t231 + 40), t229);
                                GM_ST(void *, ((uint8_t *)&t231 + 48), t230);
                                gm_b0_1 t232 = gm_f_push_700doiq_sso7d0d((void *)NULL, cx, NULL, t225, &t231);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 522, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t233 = gm_l20;
                uint64_t t234 = (uint64_t)((uint64_t)t233 + (uint64_t)((uint64_t)1ULL));
                gm_l20 = t234;
            }
        }
gm_lb17:;
    }
    {
        void * t235 = gm_l0;
        void * t236 = (void *)(((uint8_t *)t235) + 1792);
        void * t237 = gm_l0;
        uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t237) + 1792) + 8));
        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
        uint64_t x242 = t238;
        uint64_t r240 = (uint64_t)(x242 - t239); bool o241 = r240 > x242;
        if (o241) gm_trap("integer overflow in `-`", gm_srcmhupam4se3h5, 552, 28);
        uint64_t t243 = r240;
        gm_f_truncate_7r782uc(t236, t243);
        void * t244 = gm_l0;
        void * t245 = GM_LD(void *, (((uint8_t *)t244) + 1160));
        uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t244) + 1160) + 8));
        uint32_t t247 = gm_l5;
        if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcmhupam4se3h5, 553, 5);
        gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
        GM_ST(gm_b16_8, ((((uint8_t *)t245) + (uintptr_t)t247 * 56) + 40), t248);
        uint32_t t249 = gm_l5;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)3ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t249);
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
__attribute__((aligned(4))) void gm_f_declare_fn_6piolnr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_fn_6piolnr F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* lit */
    gm_t08olq97rscn3 gm_l5; /* member */
    gm_t9805qtonbsag gm_l6; /* owner */
    uint64_t gm_l7; /* dot */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l11; /* o */
    gm_t88rcucg1b7uk gm_l12; /* t */
    gm_t88rcucg1b7uk gm_l13; /* x */
    uint32_t gm_l14; /* a */
    uint32_t gm_l15; /* id */
    GM_STACK_CHECK(&F, 1505u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_te9r4j5mqom5p gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    {
        void * t18 = gm_l0;
        uint64_t t19 = gm_l1;
        void * t20 = gm_l3;
        void * t21 = (void *)((uint8_t *)t20);
        void * t22 = gm_l3;
        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t22) + 72));
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_f_resolve_fn_sig_pamuhve((void *)&gm_l16, (void *)NULL, cx, NULL, t18, t19, t21, ((uint8_t)1), t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l16))[200] != 0);
    if (t25) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l16), 200);
    } else {
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l2), 32);
    }
    gm_t9805qtonbsag t26;
    memset(&t26, 0, sizeof t26);
    gm_l6 = t26;
    {
        {
            gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_tf5srh4mp4b3i t28 = gm_f_index_of_hdeg351(t27, ((uint8_t)46ULL));
            gm_l17 = t28;
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l17))[8] != 0);
            if (!t29) {
                goto gm_lb2;
            }
            uint64_t t30 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
            gm_l7 = t30;
            {
                void * t31 = gm_l0;
                uint64_t t32 = gm_l1;
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t35 = gm_l7;
                uint64_t t36 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t37 = (uintptr_t)t35;
                if (t36 > t37 || t37 > (uintptr_t)t34) gm_trap_slice(t36, t37, t34, gm_srcmhupam4se3h5, 10, 49);
                uint64_t t38 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t33 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
                gm_t9805qtonbsag t40 = gm_f_namespace_owner_c3l764t((void *)NULL, cx, NULL, t31, t32, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t40;
            }
            {
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t43 = gm_l7;
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 11, 44);
                uint64_t t46 = r44;
                uint64_t t47 = (uintptr_t)t46;
                uint64_t t48 = (uintptr_t)t42;
                if (t47 > t48 || t48 > (uintptr_t)t42) gm_trap_slice(t47, t48, t42, gm_srcmhupam4se3h5, 11, 34);
                uint64_t t49 = ((uintptr_t)t42) - (uintptr_t)t46;
                gm_b16_8 t50;
                GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t41 + (uintptr_t)t46 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 0), t50);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5 + 16), t51);
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
    gm_l8 = t52;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t53 = gm_l9;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb3;
            }
            {
                void * t56 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t58 = gm_l9;
                {
                    {
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t56) + (uintptr_t)t58 * 56), 56);
                        {
                            {
                                uint8_t t59 = (uint8_t)(((((uint8_t *)&F.l10) + 40))[4] != 0);
                                if (t59) {
                                    goto gm_lb9;
                                }
                                gm_l18 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l18 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 14, 12);
                        }
gm_lb8:;
                        uint8_t t60 = gm_l18;
                        if (t60) {
                            {
                                {
                                    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                                    if (!t61) {
                                        goto gm_lb12;
                                    }
                                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                                    gm_l11 = t62;
                                    gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                    gm_l12 = t63;
                                    {
                                        {
                                            void * t64 = gm_l0;
                                            void * t65 = (void *)(((uint8_t *)t64) + 8);
                                            gm_t88rcucg1b7uk t66 = gm_l12;
                                            gm_f_kind_jcnt4hm((void *)&gm_l19, t65, GM_CONV(gm_csguankko4lmhd, t66));
                                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)8ULL));
                                            if (!t68) {
                                                goto gm_lb14;
                                            }
                                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 4));
                                            gm_l13 = t69;
                                            gm_t88rcucg1b7uk t70 = gm_l13;
                                            gm_l12 = t70;
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    {
                                        {
                                            {
                                                void * t71 = gm_l0;
                                                void * t72 = (void *)(((uint8_t *)t71) + 8);
                                                gm_t88rcucg1b7uk t73 = gm_l12;
                                                gm_f_kind_jcnt4hm((void *)&gm_l20, t72, GM_CONV(gm_csguankko4lmhd, t73));
                                            }
                                            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)17ULL));
                                            if (!t75) {
                                                goto gm_lb16;
                                            }
                                            uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 8));
                                            gm_l14 = t76;
                                            void * t77 = gm_l0;
                                            void * t78 = (void *)(((uint8_t *)t77) + 8);
                                            uint32_t t79 = gm_l14;
                                            uint32_t t80 = gm_f_template_9o92cvv(t78, t79);
                                            uint32_t t81 = gm_l11;
                                            uint8_t t82 = ((t80 == t81));
                                            if (!t82) {
                                                goto gm_lb16;
                                            }
                                            {
                                                void * t83 = gm_l0;
                                                uint64_t t84 = gm_l1;
                                                gm_t88rcucg1b7uk t85 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                                gm_b0_1 t86 = gm_f_declare_method_candidate_e20bo1i((void *)NULL, cx, NULL, t83, t84, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l5)), t85);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t87 = gm_l0;
                                uint64_t t88 = gm_l1;
                                gm_t88rcucg1b7uk t89 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                gm_b0_1 t90 = gm_f_declare_method_candidate_e20bo1i((void *)NULL, cx, NULL, t87, t88, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l5)), t89);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb11:;
                            goto gm_lb3;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 13, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t91 = gm_l9;
            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t92;
        }
    }
gm_lb3:;
    {
        void * t93 = gm_l0;
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_tl874t2atnlh3 t95 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        uint64_t t96 = gm_l1;
        gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
        gm_t88rcucg1b7uk t98 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
        gm_tnpifv20irnph t99 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l4) + 64));
        gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 80));
        gm_tqu3m2l3n8mnc t101;
        memset(&t101, 0, sizeof t101);
        gm_t9805qtonbsag t102;
        memset(&t102, 0, sizeof t102);
        gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
        gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
        gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
        gm_tl3kk5hlfr2df t106;
        GM_ST(uint32_t, (uint8_t *)&t106 + 28, 0);
        GM_ST(uint32_t, (uint8_t *)&t106 + 60, 0);
        GM_ST(uint8_t, (uint8_t *)&t106 + 129, 0);
        GM_ST(uint16_t, (uint8_t *)&t106 + 130, 0);
        GM_ST(uint32_t, (uint8_t *)&t106 + 140, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t94);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t106 + 16), t95);
        GM_ST(uint64_t, ((uint8_t *)&t106 + 32), t96);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 40), t97);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106 + 56), t98);
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t106 + 64), t99);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 80), t100);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t106 + 96), t101);
        GM_ST(uint8_t, ((uint8_t *)&t106 + 128), ((uint8_t)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t106 + 132), t102);
        GM_ST(uint64_t, ((uint8_t *)&t106 + 144), ((uint64_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 152), t103);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 168), t104);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 184), t105);
        gm_t9qkh0rsooc8d t107;
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)0ULL));
        gm_tdgfduqjheqdm t108;
        gm_f_bodiless_def_u9kqo09((void *)&t108, t107);
        uint32_t t109 = gm_f_add_fn_t4t83qh((void *)NULL, cx, NULL, t93, &t106, &t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t109;
    }
    {
        void * t110 = gm_l0;
        void * t111 = (void *)(((uint8_t *)t110) + 536);
        uint32_t t112 = gm_l15;
        uint64_t t113 = gm_l1;
        void * t114 = gm_l3;
        gm_t5r2drn9pjqkt t115;
        GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t115 + 0), t112);
        GM_ST(uint64_t, ((uint8_t *)&t115 + 8), t113);
        GM_ST(void *, ((uint8_t *)&t115 + 16), t114);
        gm_b0_1 t116 = gm_f_push_o022ckl((void *)NULL, cx, NULL, t111, &t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t117 = gm_l15;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)6ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t117);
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
__attribute__((aligned(4))) void gm_f_declare_fn_6piolnr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_fn_6piolnr F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* lit */
    gm_t08olq97rscn3 gm_l5; /* member */
    gm_t9805qtonbsag gm_l6; /* owner */
    uint64_t gm_l7; /* dot */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l11; /* o */
    gm_t88rcucg1b7uk gm_l12; /* t */
    gm_t88rcucg1b7uk gm_l13; /* x */
    uint32_t gm_l14; /* a */
    uint32_t gm_l15; /* id */
    GM_STACK_CHECK(&F, 1505u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_te9r4j5mqom5p gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    {
        void * t18 = gm_l0;
        uint64_t t19 = gm_l1;
        void * t20 = gm_l3;
        void * t21 = (void *)((uint8_t *)t20);
        void * t22 = gm_l3;
        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t22) + 72));
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_f_resolve_fn_sig_pamuhve_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t18, t19, t21, ((uint8_t)1), t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l16))[200] != 0);
    if (t25) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l16), 200);
    } else {
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l2), 32);
    }
    gm_t9805qtonbsag t26;
    memset(&t26, 0, sizeof t26);
    gm_l6 = t26;
    {
        {
            gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_tf5srh4mp4b3i t28 = gm_f_index_of_hdeg351(t27, ((uint8_t)46ULL));
            gm_l17 = t28;
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l17))[8] != 0);
            if (!t29) {
                goto gm_lb2;
            }
            uint64_t t30 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
            gm_l7 = t30;
            {
                void * t31 = gm_l0;
                uint64_t t32 = gm_l1;
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t35 = gm_l7;
                uint64_t t36 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t37 = (uintptr_t)t35;
                if (t36 > t37 || t37 > (uintptr_t)t34) gm_trap_slice(t36, t37, t34, gm_srcmhupam4se3h5, 10, 49);
                uint64_t t38 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t33 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
                gm_t9805qtonbsag t40 = gm_f_namespace_owner_c3l764t_sso7d0d((void *)NULL, cx, NULL, t31, t32, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t40;
            }
            {
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t43 = gm_l7;
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 11, 44);
                uint64_t t46 = r44;
                uint64_t t47 = (uintptr_t)t46;
                uint64_t t48 = (uintptr_t)t42;
                if (t47 > t48 || t48 > (uintptr_t)t42) gm_trap_slice(t47, t48, t42, gm_srcmhupam4se3h5, 11, 34);
                uint64_t t49 = ((uintptr_t)t42) - (uintptr_t)t46;
                gm_b16_8 t50;
                GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t41 + (uintptr_t)t46 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 0), t50);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5 + 16), t51);
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
    gm_l8 = t52;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t53 = gm_l9;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb3;
            }
            {
                void * t56 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t58 = gm_l9;
                {
                    {
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t56) + (uintptr_t)t58 * 56), 56);
                        {
                            {
                                uint8_t t59 = (uint8_t)(((((uint8_t *)&F.l10) + 40))[4] != 0);
                                if (t59) {
                                    goto gm_lb9;
                                }
                                gm_l18 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l18 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 14, 12);
                        }
gm_lb8:;
                        uint8_t t60 = gm_l18;
                        if (t60) {
                            {
                                {
                                    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                                    if (!t61) {
                                        goto gm_lb12;
                                    }
                                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                                    gm_l11 = t62;
                                    gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                    gm_l12 = t63;
                                    {
                                        {
                                            void * t64 = gm_l0;
                                            void * t65 = (void *)(((uint8_t *)t64) + 8);
                                            gm_t88rcucg1b7uk t66 = gm_l12;
                                            gm_f_kind_jcnt4hm((void *)&gm_l19, t65, GM_CONV(gm_csguankko4lmhd, t66));
                                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)8ULL));
                                            if (!t68) {
                                                goto gm_lb14;
                                            }
                                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 4));
                                            gm_l13 = t69;
                                            gm_t88rcucg1b7uk t70 = gm_l13;
                                            gm_l12 = t70;
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    {
                                        {
                                            {
                                                void * t71 = gm_l0;
                                                void * t72 = (void *)(((uint8_t *)t71) + 8);
                                                gm_t88rcucg1b7uk t73 = gm_l12;
                                                gm_f_kind_jcnt4hm((void *)&gm_l20, t72, GM_CONV(gm_csguankko4lmhd, t73));
                                            }
                                            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)17ULL));
                                            if (!t75) {
                                                goto gm_lb16;
                                            }
                                            uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 8));
                                            gm_l14 = t76;
                                            void * t77 = gm_l0;
                                            void * t78 = (void *)(((uint8_t *)t77) + 8);
                                            uint32_t t79 = gm_l14;
                                            uint32_t t80 = gm_f_template_9o92cvv(t78, t79);
                                            uint32_t t81 = gm_l11;
                                            uint8_t t82 = ((t80 == t81));
                                            if (!t82) {
                                                goto gm_lb16;
                                            }
                                            {
                                                void * t83 = gm_l0;
                                                uint64_t t84 = gm_l1;
                                                gm_t88rcucg1b7uk t85 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                                gm_b0_1 t86 = gm_f_declare_method_candidate_e20bo1i_sso7d0d((void *)NULL, cx, NULL, t83, t84, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l5)), t85);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t87 = gm_l0;
                                uint64_t t88 = gm_l1;
                                gm_t88rcucg1b7uk t89 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                gm_b0_1 t90 = gm_f_declare_method_candidate_e20bo1i_sso7d0d((void *)NULL, cx, NULL, t87, t88, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l5)), t89);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb11:;
                            goto gm_lb3;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 13, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t91 = gm_l9;
            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t92;
        }
    }
gm_lb3:;
    {
        void * t93 = gm_l0;
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_tl874t2atnlh3 t95 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        uint64_t t96 = gm_l1;
        gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
        gm_t88rcucg1b7uk t98 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
        gm_tnpifv20irnph t99 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l4) + 64));
        gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 80));
        gm_tqu3m2l3n8mnc t101;
        memset(&t101, 0, sizeof t101);
        gm_t9805qtonbsag t102;
        memset(&t102, 0, sizeof t102);
        gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
        gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
        gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
        gm_tl3kk5hlfr2df t106;
        GM_ST(uint32_t, (uint8_t *)&t106 + 28, 0);
        GM_ST(uint32_t, (uint8_t *)&t106 + 60, 0);
        GM_ST(uint8_t, (uint8_t *)&t106 + 129, 0);
        GM_ST(uint16_t, (uint8_t *)&t106 + 130, 0);
        GM_ST(uint32_t, (uint8_t *)&t106 + 140, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t94);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t106 + 16), t95);
        GM_ST(uint64_t, ((uint8_t *)&t106 + 32), t96);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 40), t97);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106 + 56), t98);
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t106 + 64), t99);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 80), t100);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t106 + 96), t101);
        GM_ST(uint8_t, ((uint8_t *)&t106 + 128), ((uint8_t)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t106 + 132), t102);
        GM_ST(uint64_t, ((uint8_t *)&t106 + 144), ((uint64_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 152), t103);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 168), t104);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 184), t105);
        gm_t9qkh0rsooc8d t107;
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)0ULL));
        gm_tdgfduqjheqdm t108;
        gm_f_bodiless_def_u9kqo09((void *)&t108, t107);
        uint32_t t109 = gm_f_add_fn_t4t83qh_sso7d0d((void *)NULL, cx, NULL, t93, &t106, &t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t109;
    }
    {
        void * t110 = gm_l0;
        void * t111 = (void *)(((uint8_t *)t110) + 536);
        uint32_t t112 = gm_l15;
        uint64_t t113 = gm_l1;
        void * t114 = gm_l3;
        gm_t5r2drn9pjqkt t115;
        GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t115 + 0), t112);
        GM_ST(uint64_t, ((uint8_t *)&t115 + 8), t113);
        GM_ST(void *, ((uint8_t *)&t115 + 16), t114);
        gm_b0_1 t116 = gm_f_push_o022ckl_sso7d0d((void *)NULL, cx, NULL, t111, &t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t117 = gm_l15;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)6ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t117);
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_effect_param_named_h2jeoo7(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_effect_param_named_h2jeoo7 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    gm_t08olq97rscn3 gm_l2; /* id */
    gm_t88rcucg1b7uk gm_l3; /* t */
    uint32_t gm_l4; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 331u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tkn42u7na3t81 gm_l5;
    gm_tkn42u7na3t81 gm_l6;
    gm_tkn42u7na3t81 gm_l7;
    gm_tlehlk3mrhb8h gm_l8;
    {
        {
            void * t6 = gm_l1;
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)6ULL));
            if (!t8) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t6) + 8) + 8), 32);
            void * t9 = gm_l0;
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_tkn42u7na3t81 t11 = gm_f_type_param_3av4r8i(t9, t10);
            gm_l6 = t11;
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
            if (t12) {
                gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
                gm_l3 = t13;
            } else {
                gm_tkn42u7na3t81 t14;
                memset(&t14, 0, sizeof t14);
                F.ret = t14;
                goto gm_fret;
            }
            {
                {
                    void * t15 = gm_l0;
                    void * t16 = (void *)(((uint8_t *)t15) + 8);
                    gm_t88rcucg1b7uk t17 = gm_l3;
                    gm_f_kind_jcnt4hm((void *)&gm_l8, t16, GM_CONV(gm_csguankko4lmhd, t17));
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)19ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l4 = t20;
                    void * t21 = gm_l0;
                    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 1280));
                    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 1280) + 8));
                    uint32_t t24 = gm_l4;
                    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcmhupam4se3h5, 481, 8);
                    gm_tnnjeerolos0a t25 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t22) + (uintptr_t)t24 * 48));
                    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&t25) + 0));
                    uint8_t t27 = (uint8_t)(!(t26 == ((uint8_t)1ULL)));
                    gm_tnnjeerolos0a t28;
                    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)1ULL));
                    if (t27) {
                        gm_tkn42u7na3t81 t29;
                        memset(&t29, 0, sizeof t29);
                        F.ret = t29;
                        goto gm_fret;
                    }
                    gm_t88rcucg1b7uk t30 = gm_l3;
                    gm_tkn42u7na3t81 t31;
                    GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t31), t30);
                    ((uint8_t *)&t31)[4] = 1;
                    gm_l7 = t31;
                    goto gm_lb3;
                }
gm_lb4:;
                gm_tkn42u7na3t81 t32;
                memset(&t32, 0, sizeof t32);
                F.ret = t32;
                goto gm_fret;
                gm_l7 = GM_ZERO(gm_tkn42u7na3t81);
            }
gm_lb3:;
            gm_tkn42u7na3t81 t33 = gm_l7;
            gm_l5 = t33;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tkn42u7na3t81 t34;
        memset(&t34, 0, sizeof t34);
        F.ret = t34;
        goto gm_fret;
        gm_l5 = GM_ZERO(gm_tkn42u7na3t81);
    }
gm_lb1:;
    gm_tkn42u7na3t81 t35 = gm_l5;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_effect_terms_bphj7th(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_effect_terms_bphj7th_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_splice_80pgqas(gm_tnpifv20irnph a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_splice_80pgqas F;
    gm_tnpifv20irnph gm_l0; /* set */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_tiilmfd16v3fc gm_l3; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l0));
    gm_l1 = t7;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l2;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t13 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&gm_l3), (((uint8_t *)t11) + (uintptr_t)t13 * 24), 24);
                        uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t15 = ((t14 == ((uint32_t)0ULL)));
                        if (t15) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 316, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l2;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t17;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_effect_sum_dd9le16(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_is_effect_sum_dd9le16 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    void * gm_l3; /* first */
    void * gm_l4; /* head */
    void * gm_l5; /* callee */
    gm_tf5srh4mp4b3i gm_l6; /* d */
    gm_t08olq97rscn3 gm_l7; /* id */
    void * gm_l8; /* base */
    gm_t08olq97rscn3 gm_l9; /* name */
    uint64_t gm_l10; /* m */
    uint64_t gm_l11; /* decl */
    GM_STACK_CHECK(&F, 586u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    uint8_t gm_l14;
    gm_t6c63nqn0p47o gm_l15;
    void * t15 = gm_l2;
    gm_b16_8 t16 = gm_f_effect_terms_bphj7th((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t16;
    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l12));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t18, gm_srcmhupam4se3h5, 354, 14);
    void * t19 = GM_LD(void *, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 8));
    gm_l3 = t19;
    void * t20 = gm_l3;
    gm_l4 = t20;
    {
        {
            void * t21 = gm_l3;
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)18ULL));
            if (!t23) {
                goto gm_lb2;
            }
            void * t24 = GM_LD(void *, ((((uint8_t *)t21) + 8) + 8));
            gm_l5 = t24;
            void * t25 = gm_l5;
            gm_l4 = t25;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t26;
    memset(&t26, 0, sizeof t26);
    gm_l6 = t26;
    void * t27 = gm_l4;
    {
        {
            uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)6ULL));
            if (!t29) {
                goto gm_lb4;
            }
            memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t27) + 8) + 8), 32);
            void * t30 = gm_l0;
            uint64_t t31 = gm_l1;
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_tf5srh4mp4b3i t33 = gm_f_lookup_module_name_cukfp7t((void *)NULL, cx, NULL, t30, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t33;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)21ULL));
            if (!t35) {
                goto gm_lb5;
            }
            void * t36 = GM_LD(void *, ((((uint8_t *)t27) + 8) + 8));
            gm_l8 = t36;
            memmove(((uint8_t *)&gm_l9), (((((uint8_t *)t27) + 8) + 8) + 8), 32);
            {
                {
                    void * t37 = gm_l0;
                    uint64_t t38 = gm_l1;
                    void * t39 = gm_l8;
                    gm_tf5srh4mp4b3i t40 = gm_f_module_named_n1mcl3b((void *)NULL, cx, NULL, t37, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t40;
                    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                    if (!t41) {
                        goto gm_lb7;
                    }
                    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                    gm_l10 = t42;
                    void * t43 = gm_l0;
                    uint64_t t44 = gm_l10;
                    uint64_t t45 = gm_l1;
                    gm_tf5srh4mp4b3i t46 = gm_f_module_member_5fd2qm9((void *)NULL, cx, NULL, t43, t44, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l9)), t45);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = t46;
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            goto gm_lb3;
        }
gm_lb5:;
        {
            goto gm_lb3;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 358, 5);
    }
gm_lb3:;
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t47) {
        uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l11 = t48;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t49 = gm_l0;
    uint64_t t50 = gm_l11;
    gm_f_resolve_decl_pus042v((void *)&gm_l15, (void *)NULL, cx, NULL, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
            if (!t52) {
                goto gm_lb10;
            }
            gm_l14 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb10:;
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)4ULL));
            if (!t54) {
                goto gm_lb11;
            }
            gm_l14 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb11:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)5ULL));
            if (!t56) {
                goto gm_lb12;
            }
            gm_l14 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb12:;
        {
            gm_l14 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 366, 5);
    }
gm_lb9:;
    uint8_t t57 = gm_l14;
    F.ret = t57;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_effect_sum_dd9le16_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_is_effect_sum_dd9le16 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    void * gm_l3; /* first */
    void * gm_l4; /* head */
    void * gm_l5; /* callee */
    gm_tf5srh4mp4b3i gm_l6; /* d */
    gm_t08olq97rscn3 gm_l7; /* id */
    void * gm_l8; /* base */
    gm_t08olq97rscn3 gm_l9; /* name */
    uint64_t gm_l10; /* m */
    uint64_t gm_l11; /* decl */
    GM_STACK_CHECK(&F, 586u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    uint8_t gm_l14;
    gm_t6c63nqn0p47o gm_l15;
    void * t15 = gm_l2;
    gm_b16_8 t16 = gm_f_effect_terms_bphj7th_sso7d0d((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t16;
    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l12));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t18, gm_srcmhupam4se3h5, 354, 14);
    void * t19 = GM_LD(void *, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 8));
    gm_l3 = t19;
    void * t20 = gm_l3;
    gm_l4 = t20;
    {
        {
            void * t21 = gm_l3;
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)18ULL));
            if (!t23) {
                goto gm_lb2;
            }
            void * t24 = GM_LD(void *, ((((uint8_t *)t21) + 8) + 8));
            gm_l5 = t24;
            void * t25 = gm_l5;
            gm_l4 = t25;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t26;
    memset(&t26, 0, sizeof t26);
    gm_l6 = t26;
    void * t27 = gm_l4;
    {
        {
            uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)6ULL));
            if (!t29) {
                goto gm_lb4;
            }
            memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t27) + 8) + 8), 32);
            void * t30 = gm_l0;
            uint64_t t31 = gm_l1;
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_tf5srh4mp4b3i t33 = gm_f_lookup_module_name_cukfp7t_sso7d0d((void *)NULL, cx, NULL, t30, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t33;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)21ULL));
            if (!t35) {
                goto gm_lb5;
            }
            void * t36 = GM_LD(void *, ((((uint8_t *)t27) + 8) + 8));
            gm_l8 = t36;
            memmove(((uint8_t *)&gm_l9), (((((uint8_t *)t27) + 8) + 8) + 8), 32);
            {
                {
                    void * t37 = gm_l0;
                    uint64_t t38 = gm_l1;
                    void * t39 = gm_l8;
                    gm_tf5srh4mp4b3i t40 = gm_f_module_named_n1mcl3b_sso7d0d((void *)NULL, cx, NULL, t37, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t40;
                    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                    if (!t41) {
                        goto gm_lb7;
                    }
                    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                    gm_l10 = t42;
                    void * t43 = gm_l0;
                    uint64_t t44 = gm_l10;
                    uint64_t t45 = gm_l1;
                    gm_tf5srh4mp4b3i t46 = gm_f_module_member_5fd2qm9_sso7d0d((void *)NULL, cx, NULL, t43, t44, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l9)), t45);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = t46;
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            goto gm_lb3;
        }
gm_lb5:;
        {
            goto gm_lb3;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 358, 5);
    }
gm_lb3:;
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t47) {
        uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l11 = t48;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t49 = gm_l0;
    uint64_t t50 = gm_l11;
    gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
            if (!t52) {
                goto gm_lb10;
            }
            gm_l14 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb10:;
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)4ULL));
            if (!t54) {
                goto gm_lb11;
            }
            gm_l14 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb11:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)5ULL));
            if (!t56) {
                goto gm_lb12;
            }
            gm_l14 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb12:;
        {
            gm_l14 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 366, 5);
    }
gm_lb9:;
    uint8_t t57 = gm_l14;
    F.ret = t57;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_effects_kind_uutbf9u(void * a0);
extern __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_may_coincide_f6v7r98(void * a0, void * a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_may_coincide_f6v7r98 F;
    void * gm_l0; /* s */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 253u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l6;
    void * t7 = gm_l1;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)t7));
    void * t9 = gm_l2;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint8_t t11 = (!(t8 == t10));
    if (t11) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t12 = gm_l1;
        void * t13 = gm_l2;
        int32_t t14 = gm_f_cmp_ref_8ntrqll(t12, t13);
        uint8_t t15 = ((t14 == ((int32_t)0LL)));
        gm_l6 = t15;
    }
    uint8_t t16 = gm_l6;
    if (t16) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    void * t17 = gm_l1;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
    void * t19 = gm_l2;
    uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t19) + 8) + 8));
    uint64_t t21 = (t18 < t20 ? t18 : t20);
    gm_l3 = t21;
    {
        for (;;) {
            uint64_t t22 = gm_l4;
            uint64_t t23 = gm_l3;
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t25 = gm_l4;
                        gm_l5 = t25;
                        {
                            void * t26 = gm_l0;
                            void * t27 = gm_l1;
                            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
                            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
                            uint64_t t30 = gm_l5;
                            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srcmhupam4se3h5, 228, 32);
                            void * t31 = gm_l2;
                            void * t32 = GM_LD(void *, (((uint8_t *)t31) + 8));
                            uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 8) + 8));
                            uint64_t t34 = gm_l5;
                            if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srcmhupam4se3h5, 228, 43);
                            uint8_t t35 = gm_f_arg_may_unify_d4uhoci(t26, &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t28) + (uintptr_t)t30 * 40)), &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t32) + (uintptr_t)t34 * 40)));
                            uint8_t t36 = (uint8_t)!t35;
                            if (t36) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 227, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l4;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t38;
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
__attribute__((aligned(4))) uint8_t gm_f_may_unify_8u40o1r(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_may_unify_8u40o1r F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    gm_t88rcucg1b7uk gm_l5; /* x */
    gm_t88rcucg1b7uk gm_l6; /* y */
    gm_t88rcucg1b7uk gm_l7; /* y */
    uint64_t gm_l8; /* m */
    gm_t88rcucg1b7uk gm_l9; /* x */
    gm_tnnjeerolos0a gm_l10; /* i */
    gm_t88rcucg1b7uk gm_l11; /* y */
    uint64_t gm_l12; /* n */
    gm_t88rcucg1b7uk gm_l13; /* y */
    gm_tnnjeerolos0a gm_l14; /* j */
    uint8_t gm_l15; /* c */
    gm_t88rcucg1b7uk gm_l16; /* x */
    uint8_t gm_l17; /* d */
    gm_t88rcucg1b7uk gm_l18; /* y */
    uint8_t gm_l19; /* c */
    gm_t88rcucg1b7uk gm_l20; /* x */
    uint8_t gm_l21; /* d */
    gm_t88rcucg1b7uk gm_l22; /* y */
    uint8_t gm_l23; /* c */
    gm_t88rcucg1b7uk gm_l24; /* x */
    uint8_t gm_l25; /* d */
    gm_t88rcucg1b7uk gm_l26; /* y */
    gm_t88rcucg1b7uk gm_l27; /* x */
    gm_t88rcucg1b7uk gm_l28; /* y */
    gm_t88rcucg1b7uk gm_l29; /* x */
    gm_t88rcucg1b7uk gm_l30; /* y */
    gm_t88rcucg1b7uk gm_l31; /* e1 */
    gm_t88rcucg1b7uk gm_l32; /* o1 */
    gm_t88rcucg1b7uk gm_l33; /* e2 */
    gm_t88rcucg1b7uk gm_l34; /* o2 */
    gm_b16_8 gm_l35; /* x */
    gm_b16_8 gm_l36; /* n */
    gm_b16_8 gm_l37; /* y */
    gm_b16_8 gm_l38; /* m */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_b16_8 gm_l42; /* nm */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    gm_t88rcucg1b7uk gm_l46; /* p */
    uint32_t gm_l47; /* x */
    gm_b16_8 gm_l48; /* xs */
    uint32_t gm_l49; /* y */
    gm_b16_8 gm_l50; /* ys */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* i */
    GM_STACK_CHECK(&F, 1606u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    gm_tf1bjg81u0glv gm_l65;
    gm_tlcm4lvu3g1a8 gm_l66;
    uint8_t gm_l67;
    gm_tdr8bh2bm3fc8 gm_l68;
    uint8_t gm_l69;
    uint8_t gm_l70;
    {
        gm_t88rcucg1b7uk t69 = gm_l1;
        gm_t88rcucg1b7uk t70 = gm_l2;
        uint8_t t71 = (gm_eq9m6mvtmgde(((uint8_t *)&t69), ((uint8_t *)&t70)));
        if (t71) {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
        void * t72 = gm_l0;
        void * t73 = (void *)(((uint8_t *)t72) + 8);
        gm_t88rcucg1b7uk t74 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&F.l3, t73, GM_CONV(gm_csguankko4lmhd, t74));
        void * t75 = gm_l0;
        void * t76 = (void *)(((uint8_t *)t75) + 8);
        gm_t88rcucg1b7uk t77 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&F.l4, t76, GM_CONV(gm_csguankko4lmhd, t77));
        {
            {
                uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t79 = (uint8_t)(t78 == ((uint8_t)19ULL));
                if (!t79) {
                    goto gm_lb2;
                }
                gm_l56 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l56 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 240, 8);
        }
gm_lb1:;
        uint8_t t80 = gm_l56;
        if (t80) {
            gm_l55 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)19ULL));
                    if (!t82) {
                        goto gm_lb5;
                    }
                    gm_l57 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l57 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 240, 27);
            }
gm_lb4:;
            uint8_t t83 = gm_l57;
            gm_l55 = t83;
        }
        uint8_t t84 = gm_l55;
        if (t84) {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
        {
            {
                {
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)20ULL));
                    if (!t86) {
                        goto gm_lb8;
                    }
                    gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l5 = t87;
                    {
                        {
                            {
                                {
                                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)20ULL));
                                    if (!t89) {
                                        goto gm_lb12;
                                    }
                                    gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                                    gm_l6 = t90;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)11ULL));
                                    if (!t92) {
                                        goto gm_lb13;
                                    }
                                    gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 8));
                                    gm_l6 = t93;
                                    goto gm_lb11;
                                }
gm_lb13:;
                                goto gm_lb10;
                            }
gm_lb11:;
                            void * t94 = gm_l0;
                            gm_t88rcucg1b7uk t95 = gm_l5;
                            gm_t88rcucg1b7uk t96 = gm_l6;
                            uint8_t t97 = gm_f_may_unify_8u40o1r(t94, GM_CONV(gm_csguankko4lmhd, t95), GM_CONV(gm_csguankko4lmhd, t96));
                            F.ret = t97;
                            goto gm_fret;
                        }
gm_lb10:;
                        {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 242, 30);
                    }
gm_lb9:;
                }
gm_lb8:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)11ULL));
                    if (!t99) {
                        goto gm_lb15;
                    }
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                    gm_l8 = t100;
                    gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 8));
                    gm_l9 = t101;
                    gm_tnnjeerolos0a t102 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&F.l3) + 8) + 12));
                    gm_l10 = t102;
                    {
                        {
                            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)20ULL));
                            if (!t104) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l11 = t105;
                            void * t106 = gm_l0;
                            gm_t88rcucg1b7uk t107 = gm_l9;
                            gm_t88rcucg1b7uk t108 = gm_l11;
                            uint8_t t109 = gm_f_may_unify_8u40o1r(t106, GM_CONV(gm_csguankko4lmhd, t107), GM_CONV(gm_csguankko4lmhd, t108));
                            F.ret = t109;
                            goto gm_fret;
                        }
gm_lb17:;
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)11ULL));
                            if (!t111) {
                                goto gm_lb18;
                            }
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            gm_l12 = t112;
                            gm_t88rcucg1b7uk t113 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 8));
                            gm_l13 = t113;
                            gm_tnnjeerolos0a t114 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&F.l4) + 8) + 12));
                            gm_l14 = t114;
                            uint64_t t115 = gm_l8;
                            uint64_t t116 = gm_l12;
                            uint8_t t117 = ((t115 == t116));
                            if (t117) {
                                gm_tnnjeerolos0a t118 = gm_l10;
                                gm_tnnjeerolos0a t119 = gm_l14;
                                uint8_t t120 = (gm_eqb2ul45tidi(((uint8_t *)&t118), ((uint8_t *)&t119)));
                                gm_l59 = t120;
                            } else {
                                gm_l59 = ((uint8_t)0);
                            }
                            uint8_t t121 = gm_l59;
                            if (t121) {
                                void * t122 = gm_l0;
                                gm_t88rcucg1b7uk t123 = gm_l9;
                                gm_t88rcucg1b7uk t124 = gm_l13;
                                uint8_t t125 = gm_f_may_unify_8u40o1r(t122, GM_CONV(gm_csguankko4lmhd, t123), GM_CONV(gm_csguankko4lmhd, t124));
                                gm_l58 = t125;
                            } else {
                                gm_l58 = ((uint8_t)0);
                            }
                            uint8_t t126 = gm_l58;
                            F.ret = t126;
                            goto gm_fret;
                        }
gm_lb18:;
                        {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 246, 28);
                    }
gm_lb16:;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t128 = (uint8_t)(t127 == ((uint8_t)8ULL));
                    if (!t128) {
                        goto gm_lb20;
                    }
                    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                    gm_l15 = t129;
                    gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l16 = t130;
                    {
                        {
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)8ULL));
                            if (!t132) {
                                goto gm_lb22;
                            }
                            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 8));
                            gm_l17 = t133;
                            gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l18 = t134;
                            uint8_t t135 = gm_l15;
                            uint8_t t136 = gm_l17;
                            uint8_t t137 = ((t135 == t136));
                            if (t137) {
                                void * t138 = gm_l0;
                                gm_t88rcucg1b7uk t139 = gm_l16;
                                gm_t88rcucg1b7uk t140 = gm_l18;
                                uint8_t t141 = gm_f_may_unify_8u40o1r(t138, GM_CONV(gm_csguankko4lmhd, t139), GM_CONV(gm_csguankko4lmhd, t140));
                                gm_l60 = t141;
                            } else {
                                gm_l60 = ((uint8_t)0);
                            }
                            uint8_t t142 = gm_l60;
                            F.ret = t142;
                            goto gm_fret;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    goto gm_lb7;
                }
gm_lb20:;
                {
                    uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t144 = (uint8_t)(t143 == ((uint8_t)10ULL));
                    if (!t144) {
                        goto gm_lb23;
                    }
                    uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                    gm_l19 = t145;
                    gm_t88rcucg1b7uk t146 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l20 = t146;
                    {
                        {
                            uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t148 = (uint8_t)(t147 == ((uint8_t)10ULL));
                            if (!t148) {
                                goto gm_lb25;
                            }
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 8));
                            gm_l21 = t149;
                            gm_t88rcucg1b7uk t150 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l22 = t150;
                            uint8_t t151 = gm_l19;
                            uint8_t t152 = gm_l21;
                            uint8_t t153 = ((t151 == t152));
                            if (t153) {
                                void * t154 = gm_l0;
                                gm_t88rcucg1b7uk t155 = gm_l20;
                                gm_t88rcucg1b7uk t156 = gm_l22;
                                uint8_t t157 = gm_f_may_unify_8u40o1r(t154, GM_CONV(gm_csguankko4lmhd, t155), GM_CONV(gm_csguankko4lmhd, t156));
                                gm_l61 = t157;
                            } else {
                                gm_l61 = ((uint8_t)0);
                            }
                            uint8_t t158 = gm_l61;
                            F.ret = t158;
                            goto gm_fret;
                        }
gm_lb25:;
                    }
gm_lb24:;
                    goto gm_lb7;
                }
gm_lb23:;
                {
                    uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t160 = (uint8_t)(t159 == ((uint8_t)9ULL));
                    if (!t160) {
                        goto gm_lb26;
                    }
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                    gm_l23 = t161;
                    gm_t88rcucg1b7uk t162 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l24 = t162;
                    {
                        {
                            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)9ULL));
                            if (!t164) {
                                goto gm_lb28;
                            }
                            uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 8));
                            gm_l25 = t165;
                            gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l26 = t166;
                            uint8_t t167 = gm_l23;
                            uint8_t t168 = gm_l25;
                            uint8_t t169 = ((t167 == t168));
                            if (t169) {
                                void * t170 = gm_l0;
                                gm_t88rcucg1b7uk t171 = gm_l24;
                                gm_t88rcucg1b7uk t172 = gm_l26;
                                uint8_t t173 = gm_f_may_unify_8u40o1r(t170, GM_CONV(gm_csguankko4lmhd, t171), GM_CONV(gm_csguankko4lmhd, t172));
                                gm_l62 = t173;
                            } else {
                                gm_l62 = ((uint8_t)0);
                            }
                            uint8_t t174 = gm_l62;
                            F.ret = t174;
                            goto gm_fret;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    goto gm_lb7;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)13ULL));
                    if (!t176) {
                        goto gm_lb29;
                    }
                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 8));
                    gm_l27 = t177;
                    {
                        {
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)13ULL));
                            if (!t179) {
                                goto gm_lb31;
                            }
                            gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 8));
                            gm_l28 = t180;
                            void * t181 = gm_l0;
                            gm_t88rcucg1b7uk t182 = gm_l27;
                            gm_t88rcucg1b7uk t183 = gm_l28;
                            uint8_t t184 = gm_f_may_unify_8u40o1r(t181, GM_CONV(gm_csguankko4lmhd, t182), GM_CONV(gm_csguankko4lmhd, t183));
                            F.ret = t184;
                            goto gm_fret;
                        }
gm_lb31:;
                    }
gm_lb30:;
                    goto gm_lb7;
                }
gm_lb29:;
                {
                    uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t186 = (uint8_t)(t185 == ((uint8_t)18ULL));
                    if (!t186) {
                        goto gm_lb32;
                    }
                    gm_t88rcucg1b7uk t187 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 8));
                    gm_l29 = t187;
                    {
                        {
                            uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t189 = (uint8_t)(t188 == ((uint8_t)18ULL));
                            if (!t189) {
                                goto gm_lb34;
                            }
                            gm_t88rcucg1b7uk t190 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 8));
                            gm_l30 = t190;
                            void * t191 = gm_l0;
                            gm_t88rcucg1b7uk t192 = gm_l29;
                            gm_t88rcucg1b7uk t193 = gm_l30;
                            uint8_t t194 = gm_f_may_unify_8u40o1r(t191, GM_CONV(gm_csguankko4lmhd, t192), GM_CONV(gm_csguankko4lmhd, t193));
                            F.ret = t194;
                            goto gm_fret;
                        }
gm_lb34:;
                    }
gm_lb33:;
                    goto gm_lb7;
                }
gm_lb32:;
                {
                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)14ULL));
                    if (!t196) {
                        goto gm_lb35;
                    }
                    gm_t88rcucg1b7uk t197 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 8));
                    gm_l31 = t197;
                    gm_t88rcucg1b7uk t198 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l32 = t198;
                    {
                        {
                            uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t200 = (uint8_t)(t199 == ((uint8_t)14ULL));
                            if (!t200) {
                                goto gm_lb37;
                            }
                            gm_t88rcucg1b7uk t201 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 8));
                            gm_l33 = t201;
                            gm_t88rcucg1b7uk t202 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l34 = t202;
                            void * t203 = gm_l0;
                            gm_t88rcucg1b7uk t204 = gm_l31;
                            gm_t88rcucg1b7uk t205 = gm_l33;
                            uint8_t t206 = gm_f_may_unify_8u40o1r(t203, GM_CONV(gm_csguankko4lmhd, t204), GM_CONV(gm_csguankko4lmhd, t205));
                            if (t206) {
                                void * t207 = gm_l0;
                                gm_t88rcucg1b7uk t208 = gm_l32;
                                gm_t88rcucg1b7uk t209 = gm_l34;
                                uint8_t t210 = gm_f_may_unify_8u40o1r(t207, GM_CONV(gm_csguankko4lmhd, t208), GM_CONV(gm_csguankko4lmhd, t209));
                                gm_l63 = t210;
                            } else {
                                gm_l63 = ((uint8_t)0);
                            }
                            uint8_t t211 = gm_l63;
                            F.ret = t211;
                            goto gm_fret;
                        }
gm_lb37:;
                    }
gm_lb36:;
                    goto gm_lb7;
                }
gm_lb35:;
                {
                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)12ULL));
                    if (!t213) {
                        goto gm_lb38;
                    }
                    gm_b16_8 t214 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                    gm_l35 = t214;
                    gm_b16_8 t215 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l3) + 8) + 16));
                    gm_l36 = t215;
                    {
                        {
                            uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t217 = (uint8_t)(t216 == ((uint8_t)12ULL));
                            if (!t217) {
                                goto gm_lb40;
                            }
                            gm_b16_8 t218 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 8));
                            gm_l37 = t218;
                            gm_b16_8 t219 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 8) + 16));
                            gm_l38 = t219;
                            uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                            uint8_t t222 = (!(t220 == t221));
                            if (t222) {
                                gm_l64 = ((uint8_t)1);
                            } else {
                                uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                uint8_t t225 = (!(t223 == t224));
                                gm_l64 = t225;
                            }
                            uint8_t t226 = gm_l64;
                            if (t226) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            gm_b16_8 t227 = gm_l36;
                            gm_l39 = t227;
                            gm_l40 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t228 = gm_l40;
                                    uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                    uint8_t t230 = (t228 < t229);
                                    if (!t230) {
                                        goto gm_lb41;
                                    }
                                    {
                                        uint64_t t231 = gm_l40;
                                        void * t232 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                        uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                        uint64_t t234 = gm_l40;
                                        gm_b16_8 t235 = GM_LD(gm_b16_8, (((uint8_t *)t232) + (uintptr_t)t234 * 16));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l65 + 0), t231);
                                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l65 + 8), t235);
                                        {
                                            {
                                                uint64_t t236 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                gm_l41 = t236;
                                                gm_b16_8 t237 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l65) + 8));
                                                gm_l42 = t237;
                                                gm_b16_8 t238 = gm_l42;
                                                void * t239 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                uint64_t t241 = gm_l41;
                                                if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srcmhupam4se3h5, 260, 30);
                                                gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t239) + (uintptr_t)t241 * 16));
                                                uint8_t t243 = (!gm_eq0iqiubfm7e(((uint8_t *)&t238), ((uint8_t *)&t242)));
                                                if (t243) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb44;
                                            }
gm_lb45:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 259, 13);
                                        }
gm_lb44:;
                                    }
gm_lb43:;
                                    uint64_t t244 = gm_l40;
                                    uint64_t t245 = (uint64_t)((uint64_t)t244 + (uint64_t)((uint64_t)1ULL));
                                    gm_l40 = t245;
                                }
                            }
gm_lb41:;
                            gm_b16_8 t246 = gm_l35;
                            gm_l43 = t246;
                            gm_l44 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t247 = gm_l44;
                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                    uint8_t t249 = (t247 < t248);
                                    if (!t249) {
                                        goto gm_lb46;
                                    }
                                    {
                                        uint64_t t250 = gm_l44;
                                        void * t251 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                        uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                        uint64_t t253 = gm_l44;
                                        gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t251) + (uintptr_t)t253 * 4));
                                        gm_tlcm4lvu3g1a8 t255;
                                        GM_ST(uint32_t, (uint8_t *)&t255 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t255 + 0), t250);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t255 + 8), t254);
                                        gm_l66 = t255;
                                        {
                                            {
                                                uint64_t t256 = GM_LD(uint64_t, ((uint8_t *)&gm_l66));
                                                gm_l45 = t256;
                                                gm_t88rcucg1b7uk t257 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l66) + 8));
                                                gm_l46 = t257;
                                                void * t258 = gm_l0;
                                                gm_t88rcucg1b7uk t259 = gm_l46;
                                                void * t260 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t262 = gm_l45;
                                                if ((uintptr_t)t262 >= (uintptr_t)(t261)) gm_trap_index((uintptr_t)t262, t261, gm_srcmhupam4se3h5, 263, 39);
                                                gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t260) + (uintptr_t)t262 * 4));
                                                uint8_t t264 = gm_f_may_unify_8u40o1r(t258, GM_CONV(gm_csguankko4lmhd, t259), GM_CONV(gm_csguankko4lmhd, t263));
                                                uint8_t t265 = (uint8_t)!t264;
                                                if (t265) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb49;
                                            }
gm_lb50:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 262, 13);
                                        }
gm_lb49:;
                                    }
gm_lb48:;
                                    uint64_t t266 = gm_l44;
                                    uint64_t t267 = (uint64_t)((uint64_t)t266 + (uint64_t)((uint64_t)1ULL));
                                    gm_l44 = t267;
                                }
                            }
gm_lb46:;
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
gm_lb40:;
                    }
gm_lb39:;
                    goto gm_lb7;
                }
gm_lb38:;
            }
            {
                {
                    uint8_t t268 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t269 = (uint8_t)(t268 == ((uint8_t)17ULL));
                    if (!t269) {
                        goto gm_lb51;
                    }
                    uint32_t t270 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 8));
                    gm_l47 = t270;
                    gm_b16_8 t271 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l3) + 8) + 8));
                    gm_l48 = t271;
                    {
                        {
                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t273 = (uint8_t)(t272 == ((uint8_t)17ULL));
                            if (!t273) {
                                goto gm_lb53;
                            }
                            uint32_t t274 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                            gm_l49 = t274;
                            gm_b16_8 t275 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 8) + 8));
                            gm_l50 = t275;
                            void * t276 = gm_l0;
                            void * t277 = (void *)(((uint8_t *)t276) + 8);
                            uint32_t t278 = gm_l47;
                            uint32_t t279 = gm_f_template_9o92cvv(t277, t278);
                            void * t280 = gm_l0;
                            void * t281 = (void *)(((uint8_t *)t280) + 8);
                            uint32_t t282 = gm_l49;
                            uint32_t t283 = gm_f_template_9o92cvv(t281, t282);
                            uint8_t t284 = (!(t279 == t283));
                            if (t284) {
                                gm_l67 = ((uint8_t)1);
                            } else {
                                uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                uint8_t t287 = (!(t285 == t286));
                                gm_l67 = t287;
                            }
                            uint8_t t288 = gm_l67;
                            if (t288) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            gm_b16_8 t289 = gm_l48;
                            gm_l51 = t289;
                            gm_l52 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t290 = gm_l52;
                                    uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                    uint8_t t292 = (t290 < t291);
                                    if (!t292) {
                                        goto gm_lb54;
                                    }
                                    {
                                        {
                                            uint64_t t293 = gm_l52;
                                            void * t294 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                            uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                            uint64_t t296 = gm_l52;
                                            gm_toa2vhe3l4hfr t297 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t294) + (uintptr_t)t296 * 40));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l68 + 0), t293);
                                            GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l68 + 8), t297);
                                        }
                                        {
                                            {
                                                uint64_t t298 = GM_LD(uint64_t, ((uint8_t *)&gm_l68));
                                                gm_l53 = t298;
                                                {
                                                    memmove(((uint8_t *)&F.l54), (((uint8_t *)&gm_l68) + 8), 40);
                                                }
                                                {
                                                    void * t299 = gm_l0;
                                                    void * t300 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                    uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                    uint64_t t302 = gm_l53;
                                                    if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srcmhupam4se3h5, 270, 43);
                                                    uint8_t t303 = gm_f_arg_may_unify_d4uhoci(t299, &(*(gm_toa2vhe3l4hfr *)((uint8_t *)&F.l54)), &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t300) + (uintptr_t)t302 * 40)));
                                                    uint8_t t304 = (uint8_t)!t303;
                                                    if (t304) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                }
                                                goto gm_lb57;
                                            }
gm_lb58:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 269, 13);
                                        }
gm_lb57:;
                                    }
gm_lb56:;
                                    uint64_t t305 = gm_l52;
                                    uint64_t t306 = (uint64_t)((uint64_t)t305 + (uint64_t)((uint64_t)1ULL));
                                    gm_l52 = t306;
                                }
                            }
gm_lb54:;
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
gm_lb53:;
                    }
gm_lb52:;
                    goto gm_lb7;
                }
gm_lb51:;
            }
            {
                {
                    uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t308 = (uint8_t)(t307 == ((uint8_t)15ULL));
                    if (!t308) {
                        goto gm_lb59;
                    }
                    {
                        {
                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t310 = (uint8_t)(t309 == ((uint8_t)15ULL));
                            if (!t310) {
                                goto gm_lb61;
                            }
                            gm_l69 = ((uint8_t)1);
                            goto gm_lb60;
                        }
gm_lb61:;
                        {
                            gm_l69 = ((uint8_t)0);
                            goto gm_lb60;
                        }
gm_lb62:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 274, 26);
                    }
gm_lb60:;
                    uint8_t t311 = gm_l69;
                    F.ret = t311;
                    goto gm_fret;
                }
gm_lb59:;
                {
                    uint8_t t312 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t313 = (uint8_t)(t312 == ((uint8_t)16ULL));
                    if (!t313) {
                        goto gm_lb63;
                    }
                    {
                        {
                            uint8_t t314 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t315 = (uint8_t)(t314 == ((uint8_t)16ULL));
                            if (!t315) {
                                goto gm_lb65;
                            }
                            gm_l70 = ((uint8_t)1);
                            goto gm_lb64;
                        }
gm_lb65:;
                        {
                            gm_l70 = ((uint8_t)0);
                            goto gm_lb64;
                        }
gm_lb66:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 275, 29);
                    }
gm_lb64:;
                    uint8_t t316 = gm_l70;
                    F.ret = t316;
                    goto gm_fret;
                }
gm_lb63:;
                {
                    goto gm_lb7;
                }
gm_lb67:;
                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 241, 5);
            }
        }
gm_lb7:;
    }
    {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_named_effect_set_s5gn1lr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_named_effect_set_s5gn1lr F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    uint64_t gm_l3; /* d */
    gm_t08olq97rscn3 gm_l4; /* id */
    void * gm_l5; /* base */
    gm_t08olq97rscn3 gm_l6; /* name */
    uint64_t gm_l7; /* m */
    gm_tnpifv20irnph gm_l8; /* set */
    GM_STACK_CHECK(&F, 569u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    uint64_t gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_teseu4tn5o422 gm_l14;
    gm_t6c63nqn0p47o gm_l15;
    gm_l3 = ((uint64_t)0ULL);
    void * t8 = gm_l2;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)6ULL));
            if (!t10) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t8) + 8) + 8), 32);
            void * t11 = gm_l0;
            uint64_t t12 = gm_l1;
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_tf5srh4mp4b3i t14 = gm_f_lookup_module_name_cukfp7t((void *)NULL, cx, NULL, t11, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t14;
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
            if (t15) {
                uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                gm_l9 = t16;
            } else {
                memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
                goto gm_fdone;
            }
            uint64_t t17 = gm_l9;
            gm_l3 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)21ULL));
            if (!t19) {
                goto gm_lb3;
            }
            void * t20 = GM_LD(void *, ((((uint8_t *)t8) + 8) + 8));
            gm_l5 = t20;
            {
                memmove(((uint8_t *)&gm_l6), (((((uint8_t *)t8) + 8) + 8) + 8), 32);
            }
            void * t21 = gm_l0;
            uint64_t t22 = gm_l1;
            void * t23 = gm_l5;
            gm_tf5srh4mp4b3i t24 = gm_f_module_named_n1mcl3b((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t24;
            uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
            if (t25) {
                uint64_t t26 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                gm_l7 = t26;
            } else {
                memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
                goto gm_fdone;
            }
            {
                void * t27 = gm_l0;
                uint64_t t28 = gm_l7;
                uint64_t t29 = gm_l1;
                gm_tf5srh4mp4b3i t30 = gm_f_module_member_5fd2qm9((void *)NULL, cx, NULL, t27, t28, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l6)), t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t30;
            }
            uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
            if (t31) {
                uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                gm_l12 = t32;
            } else {
                memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
                goto gm_fdone;
            }
            uint64_t t33 = gm_l12;
            gm_l3 = t33;
            goto gm_lb1;
        }
gm_lb3:;
        {
            memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
            goto gm_fdone;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 372, 5);
    }
gm_lb1:;
    {
        {
            {
                void * t34 = gm_l0;
                uint64_t t35 = gm_l3;
                gm_f_resolve_decl_pus042v((void *)&gm_l15, (void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)5ULL));
            if (!t37) {
                goto gm_lb6;
            }
            gm_tnpifv20irnph t38 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l15) + 8));
            gm_l8 = t38;
            {
                gm_tnpifv20irnph t39 = gm_l8;
                GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&gm_l14), t39);
                ((uint8_t *)&gm_l14)[16] = 1;
            }
            goto gm_lb5;
        }
gm_lb6:;
        memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
        goto gm_fdone;
        gm_l14 = GM_ZERO(gm_teseu4tn5o422);
    }
gm_lb5:;
    memmove(gm_out, ((uint8_t *)&gm_l14), 24);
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
inline __attribute__((aligned(4))) void gm_f_named_effect_set_s5gn1lr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_named_effect_set_s5gn1lr F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    uint64_t gm_l3; /* d */
    gm_t08olq97rscn3 gm_l4; /* id */
    void * gm_l5; /* base */
    gm_t08olq97rscn3 gm_l6; /* name */
    uint64_t gm_l7; /* m */
    gm_tnpifv20irnph gm_l8; /* set */
    GM_STACK_CHECK(&F, 569u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    uint64_t gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_teseu4tn5o422 gm_l14;
    gm_t6c63nqn0p47o gm_l15;
    gm_l3 = ((uint64_t)0ULL);
    void * t8 = gm_l2;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)6ULL));
            if (!t10) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t8) + 8) + 8), 32);
            void * t11 = gm_l0;
            uint64_t t12 = gm_l1;
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_tf5srh4mp4b3i t14 = gm_f_lookup_module_name_cukfp7t_sso7d0d((void *)NULL, cx, NULL, t11, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t14;
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
            if (t15) {
                uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                gm_l9 = t16;
            } else {
                memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
                goto gm_fdone;
            }
            uint64_t t17 = gm_l9;
            gm_l3 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)21ULL));
            if (!t19) {
                goto gm_lb3;
            }
            void * t20 = GM_LD(void *, ((((uint8_t *)t8) + 8) + 8));
            gm_l5 = t20;
            {
                memmove(((uint8_t *)&gm_l6), (((((uint8_t *)t8) + 8) + 8) + 8), 32);
            }
            void * t21 = gm_l0;
            uint64_t t22 = gm_l1;
            void * t23 = gm_l5;
            gm_tf5srh4mp4b3i t24 = gm_f_module_named_n1mcl3b_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t24;
            uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
            if (t25) {
                uint64_t t26 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                gm_l7 = t26;
            } else {
                memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
                goto gm_fdone;
            }
            {
                void * t27 = gm_l0;
                uint64_t t28 = gm_l7;
                uint64_t t29 = gm_l1;
                gm_tf5srh4mp4b3i t30 = gm_f_module_member_5fd2qm9_sso7d0d((void *)NULL, cx, NULL, t27, t28, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l6)), t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t30;
            }
            uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
            if (t31) {
                uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                gm_l12 = t32;
            } else {
                memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
                goto gm_fdone;
            }
            uint64_t t33 = gm_l12;
            gm_l3 = t33;
            goto gm_lb1;
        }
gm_lb3:;
        {
            memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
            goto gm_fdone;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 372, 5);
    }
gm_lb1:;
    {
        {
            {
                void * t34 = gm_l0;
                uint64_t t35 = gm_l3;
                gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)5ULL));
            if (!t37) {
                goto gm_lb6;
            }
            gm_tnpifv20irnph t38 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l15) + 8));
            gm_l8 = t38;
            {
                gm_tnpifv20irnph t39 = gm_l8;
                GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&gm_l14), t39);
                ((uint8_t *)&gm_l14)[16] = 1;
            }
            goto gm_lb5;
        }
gm_lb6:;
        memset(&(*(gm_teseu4tn5o422 *)gm_out), 0, sizeof (*(gm_teseu4tn5o422 *)gm_out));
        goto gm_fdone;
        gm_l14 = GM_ZERO(gm_teseu4tn5o422);
    }
gm_lb5:;
    memmove(gm_out, ((uint8_t *)&gm_l14), 24);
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
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_namespace_owner_c3l764t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, gm_b16_8 a3) {
    struct gm_fr_namespace_owner_c3l764t F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    gm_b16_8 gm_l3; /* owner */
    gm_b16_8 gm_l4; /* member */
    uint64_t gm_l5; /* d */
    uint32_t gm_l6; /* id */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint32_t gm_l8; /* a */
    uint32_t gm_l9; /* g */
    gm_tcmkompbl09il gm_l10; /* u */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 1600u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l14;
    gm_t6c63nqn0p47o gm_l15;
    gm_tlehlk3mrhb8h gm_l16;
    void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    if (o20) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 35, 25);
    uint64_t t21 = r19;
    uint64_t t22 = (uintptr_t)t21;
    uint64_t t23 = (uintptr_t)t17;
    if (t22 > t23 || t23 > (uintptr_t)t17) gm_trap_slice(t22, t23, t17, gm_srcmhupam4se3h5, 35, 15);
    uint64_t t24 = ((uintptr_t)t17) - (uintptr_t)t21;
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t16 + (uintptr_t)t21 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l4 = t25;
    void * t26 = gm_l0;
    void * t27 = GM_LD(void *, ((uint8_t *)t26));
    uint64_t t28 = gm_l1;
    gm_b16_8 t29 = gm_l3;
    gm_tf5srh4mp4b3i t30 = gm_f_lookup_59juqoo(t27, t28, t29);
    gm_l14 = t30;
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t31) {
        uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l5 = t32;
    } else {
        void * t33 = gm_l0;
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        gm_b16_8 t35 = gm_l3;
        gm_tnpifv20irnph t36;
        GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t35);
        gm_b16_8 t37 = gm_f_format_h78agdq((void *)NULL, cx, NULL, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
        gm_b0_1 t39 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t33, t34, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    gm_l6 = ((uint32_t)0ULL);
    {
        void * t41 = gm_l0;
        uint64_t t42 = gm_l5;
        gm_f_resolve_decl_pus042v((void *)&gm_l15, (void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)0ULL));
            if (!t44) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
            gm_l7 = t45;
            {
                {
                    void * t46 = gm_l0;
                    void * t47 = (void *)(((uint8_t *)t46) + 8);
                    gm_t88rcucg1b7uk t48 = gm_l7;
                    gm_f_kind_jcnt4hm((void *)&gm_l16, t47, GM_CONV(gm_csguankko4lmhd, t48));
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)17ULL));
                    if (!t50) {
                        goto gm_lb4;
                    }
                    uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                    gm_l8 = t51;
                    void * t52 = gm_l0;
                    void * t53 = (void *)(((uint8_t *)t52) + 8);
                    uint32_t t54 = gm_l8;
                    uint32_t t55 = gm_f_template_9o92cvv(t53, t54);
                    gm_l6 = t55;
                    goto gm_lb3;
                }
gm_lb4:;
                void * t56 = gm_l0;
                gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
                gm_b16_8 t58 = gm_l3;
                gm_b16_8 t59 = gm_l4;
                gm_t6j6smj7qoctu t60;
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t58);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t59);
                gm_b16_8 t61 = gm_f_format_hkr84is((void *)NULL, cx, NULL, &t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
                gm_b0_1 t63 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t56, t57, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t64;
                memset(&t64, 0, sizeof t64);
                F.ret = t64;
                goto gm_fret;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
            if (!t66) {
                goto gm_lb5;
            }
            uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
            gm_l9 = t67;
            uint32_t t68 = gm_l9;
            gm_l6 = t68;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)12ULL));
            if (!t70) {
                goto gm_lb6;
            }
            gm_t9805qtonbsag t71;
            memset(&t71, 0, sizeof t71);
            F.ret = t71;
            goto gm_fret;
        }
gm_lb6:;
        {
            void * t72 = gm_l0;
            gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
            gm_b16_8 t74 = gm_l3;
            gm_b16_8 t75 = gm_l4;
            gm_t6j6smj7qoctu t76;
            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t74);
            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 16), t75);
            gm_b16_8 t77 = gm_f_format_u2rf7at((void *)NULL, cx, NULL, &t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            gm_b0_1 t79 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t72, t73, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t80;
            memset(&t80, 0, sizeof t80);
            F.ret = t80;
            goto gm_fret;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 41, 5);
    }
gm_lb1:;
    void * t81 = gm_l0;
    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 1200));
    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 1200) + 8));
    uint32_t t84 = gm_l6;
    if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srcmhupam4se3h5, 56, 8);
    uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t82) + (uintptr_t)t84 * 208) + 16));
    uint64_t t86 = gm_l1;
    uint8_t t87 = (!(t85 == t86));
    if (t87) {
        void * t88 = gm_l0;
        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        gm_b16_8 t90 = gm_l3;
        gm_tnpifv20irnph t91;
        GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t90);
        gm_b16_8 t92 = gm_f_format_ou539hh((void *)NULL, cx, NULL, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
        gm_b0_1 t94 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t88, t89, t93);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t95;
        memset(&t95, 0, sizeof t95);
        F.ret = t95;
        goto gm_fret;
    }
    {
        {
            void * t96 = gm_l0;
            void * t97 = GM_LD(void *, (((uint8_t *)t96) + 1200));
            uint64_t t98 = GM_LD(uint64_t, ((((uint8_t *)t96) + 1200) + 8));
            uint32_t t99 = gm_l6;
            if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_srcmhupam4se3h5, 60, 20);
            uint8_t t100 = GM_LD(uint8_t, (((((uint8_t *)t97) + (uintptr_t)t99 * 208) + 24) + 0));
            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)1ULL));
            if (!t101) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&gm_l10), (((((uint8_t *)t97) + (uintptr_t)t99 * 208) + 24) + 8), 24);
            gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
            gm_l11 = t102;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t103 = gm_l12;
                    uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t105 = (t103 < t104);
                    if (!t105) {
                        goto gm_lb10;
                    }
                    {
                        void * t106 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t108 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t106) + (uintptr_t)t108 * 72), 72);
                                gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b16_8 t110 = gm_l4;
                                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                                if (t111) {
                                    void * t112 = gm_l0;
                                    gm_tl874t2atnlh3 t113 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
                                    gm_b16_8 t114 = gm_l3;
                                    gm_b16_8 t115 = gm_l4;
                                    gm_b16_8 t116 = gm_l3;
                                    gm_b16_8 t117 = gm_l4;
                                    gm_t0uuhaljsf410 t118;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t114);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 16), t115);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 32), t116);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 48), t117);
                                    gm_b16_8 t119 = gm_f_format_hlqjb25((void *)NULL, cx, NULL, &t118);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                    gm_b0_1 t121 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t112, t113, t120);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9805qtonbsag t122;
                                    memset(&t122, 0, sizeof t122);
                                    F.ret = t122;
                                    goto gm_fret;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 61, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t123 = gm_l12;
                    uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t124;
                }
            }
gm_lb10:;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        gm_b16_8 t125 = gm_l4;
        gm_b16_8 t126;
        GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sgb0oed9c3voo));
        GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(4));
        gm_b16_8 t127;
        GM_ST(void *, (uint8_t *)&t127, (void *)(gm_sqfrv3g5v9m2n));
        GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t128;
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 16), t127);
        uint8_t t129 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t128) + 0, ((uint8_t *)&t125))) t129 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t128) + 16, ((uint8_t *)&t125))) t129 = 1;
        uint8_t t130 = (uint8_t)(t129);
        if (t130) {
            void * t131 = gm_l0;
            gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
            gm_b16_8 t133 = gm_l3;
            gm_b16_8 t134 = gm_l4;
            gm_t6j6smj7qoctu t135;
            GM_ST(gm_b16_8, ((uint8_t *)&t135 + 0), t133);
            GM_ST(gm_b16_8, ((uint8_t *)&t135 + 16), t134);
            gm_b16_8 t136 = gm_f_format_6dj1oir((void *)NULL, cx, NULL, &t135);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
            gm_b0_1 t138 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t131, t132, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t139;
            memset(&t139, 0, sizeof t139);
            F.ret = t139;
            goto gm_fret;
        }
    }
    uint32_t t140 = gm_l6;
    gm_t9805qtonbsag t141;
    GM_ST(uint8_t, (uint8_t *)&t141 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t141 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t141), t140);
    ((uint8_t *)&t141)[4] = 1;
    F.ret = t141;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_namespace_owner_c3l764t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, gm_b16_8 a3) {
    struct gm_fr_namespace_owner_c3l764t F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    gm_b16_8 gm_l3; /* owner */
    gm_b16_8 gm_l4; /* member */
    uint64_t gm_l5; /* d */
    uint32_t gm_l6; /* id */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint32_t gm_l8; /* a */
    uint32_t gm_l9; /* g */
    gm_tcmkompbl09il gm_l10; /* u */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 1600u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l14;
    gm_t6c63nqn0p47o gm_l15;
    gm_tlehlk3mrhb8h gm_l16;
    void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    if (o20) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 35, 25);
    uint64_t t21 = r19;
    uint64_t t22 = (uintptr_t)t21;
    uint64_t t23 = (uintptr_t)t17;
    if (t22 > t23 || t23 > (uintptr_t)t17) gm_trap_slice(t22, t23, t17, gm_srcmhupam4se3h5, 35, 15);
    uint64_t t24 = ((uintptr_t)t17) - (uintptr_t)t21;
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t16 + (uintptr_t)t21 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l4 = t25;
    void * t26 = gm_l0;
    void * t27 = GM_LD(void *, ((uint8_t *)t26));
    uint64_t t28 = gm_l1;
    gm_b16_8 t29 = gm_l3;
    gm_tf5srh4mp4b3i t30 = gm_f_lookup_59juqoo(t27, t28, t29);
    gm_l14 = t30;
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t31) {
        uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l5 = t32;
    } else {
        void * t33 = gm_l0;
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        gm_b16_8 t35 = gm_l3;
        gm_tnpifv20irnph t36;
        GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t35);
        gm_b16_8 t37 = gm_f_format_h78agdq_sso7d0d((void *)NULL, cx, NULL, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
        gm_b0_1 t39 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t33, t34, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    gm_l6 = ((uint32_t)0ULL);
    {
        void * t41 = gm_l0;
        uint64_t t42 = gm_l5;
        gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)0ULL));
            if (!t44) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
            gm_l7 = t45;
            {
                {
                    void * t46 = gm_l0;
                    void * t47 = (void *)(((uint8_t *)t46) + 8);
                    gm_t88rcucg1b7uk t48 = gm_l7;
                    gm_f_kind_jcnt4hm((void *)&gm_l16, t47, GM_CONV(gm_csguankko4lmhd, t48));
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)17ULL));
                    if (!t50) {
                        goto gm_lb4;
                    }
                    uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                    gm_l8 = t51;
                    void * t52 = gm_l0;
                    void * t53 = (void *)(((uint8_t *)t52) + 8);
                    uint32_t t54 = gm_l8;
                    uint32_t t55 = gm_f_template_9o92cvv(t53, t54);
                    gm_l6 = t55;
                    goto gm_lb3;
                }
gm_lb4:;
                void * t56 = gm_l0;
                gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
                gm_b16_8 t58 = gm_l3;
                gm_b16_8 t59 = gm_l4;
                gm_t6j6smj7qoctu t60;
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t58);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t59);
                gm_b16_8 t61 = gm_f_format_hkr84is_sso7d0d((void *)NULL, cx, NULL, &t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
                gm_b0_1 t63 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t56, t57, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t64;
                memset(&t64, 0, sizeof t64);
                F.ret = t64;
                goto gm_fret;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
            if (!t66) {
                goto gm_lb5;
            }
            uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
            gm_l9 = t67;
            uint32_t t68 = gm_l9;
            gm_l6 = t68;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)12ULL));
            if (!t70) {
                goto gm_lb6;
            }
            gm_t9805qtonbsag t71;
            memset(&t71, 0, sizeof t71);
            F.ret = t71;
            goto gm_fret;
        }
gm_lb6:;
        {
            void * t72 = gm_l0;
            gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
            gm_b16_8 t74 = gm_l3;
            gm_b16_8 t75 = gm_l4;
            gm_t6j6smj7qoctu t76;
            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t74);
            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 16), t75);
            gm_b16_8 t77 = gm_f_format_u2rf7at_sso7d0d((void *)NULL, cx, NULL, &t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            gm_b0_1 t79 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t72, t73, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t80;
            memset(&t80, 0, sizeof t80);
            F.ret = t80;
            goto gm_fret;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 41, 5);
    }
gm_lb1:;
    void * t81 = gm_l0;
    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 1200));
    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 1200) + 8));
    uint32_t t84 = gm_l6;
    if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srcmhupam4se3h5, 56, 8);
    uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t82) + (uintptr_t)t84 * 208) + 16));
    uint64_t t86 = gm_l1;
    uint8_t t87 = (!(t85 == t86));
    if (t87) {
        void * t88 = gm_l0;
        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        gm_b16_8 t90 = gm_l3;
        gm_tnpifv20irnph t91;
        GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t90);
        gm_b16_8 t92 = gm_f_format_ou539hh_sso7d0d((void *)NULL, cx, NULL, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
        gm_b0_1 t94 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t88, t89, t93);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t95;
        memset(&t95, 0, sizeof t95);
        F.ret = t95;
        goto gm_fret;
    }
    {
        {
            void * t96 = gm_l0;
            void * t97 = GM_LD(void *, (((uint8_t *)t96) + 1200));
            uint64_t t98 = GM_LD(uint64_t, ((((uint8_t *)t96) + 1200) + 8));
            uint32_t t99 = gm_l6;
            if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_srcmhupam4se3h5, 60, 20);
            uint8_t t100 = GM_LD(uint8_t, (((((uint8_t *)t97) + (uintptr_t)t99 * 208) + 24) + 0));
            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)1ULL));
            if (!t101) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&gm_l10), (((((uint8_t *)t97) + (uintptr_t)t99 * 208) + 24) + 8), 24);
            gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
            gm_l11 = t102;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t103 = gm_l12;
                    uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t105 = (t103 < t104);
                    if (!t105) {
                        goto gm_lb10;
                    }
                    {
                        void * t106 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t108 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t106) + (uintptr_t)t108 * 72), 72);
                                gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b16_8 t110 = gm_l4;
                                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                                if (t111) {
                                    void * t112 = gm_l0;
                                    gm_tl874t2atnlh3 t113 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
                                    gm_b16_8 t114 = gm_l3;
                                    gm_b16_8 t115 = gm_l4;
                                    gm_b16_8 t116 = gm_l3;
                                    gm_b16_8 t117 = gm_l4;
                                    gm_t0uuhaljsf410 t118;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t114);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 16), t115);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 32), t116);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 48), t117);
                                    gm_b16_8 t119 = gm_f_format_hlqjb25_sso7d0d((void *)NULL, cx, NULL, &t118);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                    gm_b0_1 t121 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t112, t113, t120);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9805qtonbsag t122;
                                    memset(&t122, 0, sizeof t122);
                                    F.ret = t122;
                                    goto gm_fret;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 61, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t123 = gm_l12;
                    uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t124;
                }
            }
gm_lb10:;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        gm_b16_8 t125 = gm_l4;
        gm_b16_8 t126;
        GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sgb0oed9c3voo));
        GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(4));
        gm_b16_8 t127;
        GM_ST(void *, (uint8_t *)&t127, (void *)(gm_sqfrv3g5v9m2n));
        GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t128;
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 16), t127);
        uint8_t t129 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t128) + 0, ((uint8_t *)&t125))) t129 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t128) + 16, ((uint8_t *)&t125))) t129 = 1;
        uint8_t t130 = (uint8_t)(t129);
        if (t130) {
            void * t131 = gm_l0;
            gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
            gm_b16_8 t133 = gm_l3;
            gm_b16_8 t134 = gm_l4;
            gm_t6j6smj7qoctu t135;
            GM_ST(gm_b16_8, ((uint8_t *)&t135 + 0), t133);
            GM_ST(gm_b16_8, ((uint8_t *)&t135 + 16), t134);
            gm_b16_8 t136 = gm_f_format_6dj1oir_sso7d0d((void *)NULL, cx, NULL, &t135);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
            gm_b0_1 t138 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t131, t132, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t139;
            memset(&t139, 0, sizeof t139);
            F.ret = t139;
            goto gm_fret;
        }
    }
    uint32_t t140 = gm_l6;
    gm_t9805qtonbsag t141;
    GM_ST(uint8_t, (uint8_t *)&t141 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t141 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t141), t140);
    ((uint8_t *)&t141)[4] = 1;
    F.ret = t141;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_new_literal_fn_oqjp4lg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint64_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tnpifv20irnph a6);
extern __attribute__((aligned(4))) uint32_t gm_f_new_literal_fn_oqjp4lg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint64_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tnpifv20irnph a6);
inline __attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7) {
    struct gm_fr_new_nested_fn_r5u4ioo F;
    void * gm_l0; /* s */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    gm_b16_8 gm_l2; /* name */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint64_t gm_l4; /* module */
    gm_b16_8 gm_l5; /* params */
    gm_t88rcucg1b7uk gm_l6; /* ret */
    gm_tnpifv20irnph gm_l7; /* effects */
    GM_STACK_CHECK(&F, 542u);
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
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    gm_tl874t2atnlh3 t4 = gm_l3;
    uint64_t t5 = gm_l4;
    gm_b16_8 t6 = gm_l5;
    gm_t88rcucg1b7uk t7 = gm_l6;
    gm_tnpifv20irnph t8 = gm_l7;
    gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
    gm_tqu3m2l3n8mnc t10;
    memset(&t10, 0, sizeof t10);
    gm_t9805qtonbsag t11;
    memset(&t11, 0, sizeof t11);
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
    gm_tl3kk5hlfr2df t15;
    GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 60, 0);
    GM_ST(uint8_t, (uint8_t *)&t15 + 129, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 130, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 140, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t3);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t15 + 16), t4);
    GM_ST(uint64_t, ((uint8_t *)&t15 + 32), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 40), t6);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t15 + 56), t7);
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t15 + 64), t8);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 80), t9);
    GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t15 + 96), t10);
    GM_ST(uint8_t, ((uint8_t *)&t15 + 128), ((uint8_t)0));
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t15 + 132), t11);
    GM_ST(uint64_t, ((uint8_t *)&t15 + 144), ((uint64_t)0ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 152), t12);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 168), t13);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 184), t14);
    gm_t9qkh0rsooc8d t16 = gm_l1;
    gm_tdgfduqjheqdm t17;
    gm_f_bodiless_def_u9kqo09((void *)&t17, t16);
    uint32_t t18 = gm_f_add_fn_t4t83qh((void *)NULL, cx, NULL, t2, &t15, &t17);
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7) {
    struct gm_fr_new_nested_fn_r5u4ioo F;
    void * gm_l0; /* s */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    gm_b16_8 gm_l2; /* name */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint64_t gm_l4; /* module */
    gm_b16_8 gm_l5; /* params */
    gm_t88rcucg1b7uk gm_l6; /* ret */
    gm_tnpifv20irnph gm_l7; /* effects */
    GM_STACK_CHECK(&F, 542u);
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
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    gm_tl874t2atnlh3 t4 = gm_l3;
    uint64_t t5 = gm_l4;
    gm_b16_8 t6 = gm_l5;
    gm_t88rcucg1b7uk t7 = gm_l6;
    gm_tnpifv20irnph t8 = gm_l7;
    gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
    gm_tqu3m2l3n8mnc t10;
    memset(&t10, 0, sizeof t10);
    gm_t9805qtonbsag t11;
    memset(&t11, 0, sizeof t11);
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
    gm_tl3kk5hlfr2df t15;
    GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 60, 0);
    GM_ST(uint8_t, (uint8_t *)&t15 + 129, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 130, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 140, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t3);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t15 + 16), t4);
    GM_ST(uint64_t, ((uint8_t *)&t15 + 32), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 40), t6);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t15 + 56), t7);
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t15 + 64), t8);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 80), t9);
    GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t15 + 96), t10);
    GM_ST(uint8_t, ((uint8_t *)&t15 + 128), ((uint8_t)0));
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t15 + 132), t11);
    GM_ST(uint64_t, ((uint8_t *)&t15 + 144), ((uint64_t)0ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 152), t12);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 168), t13);
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 184), t14);
    gm_t9qkh0rsooc8d t16 = gm_l1;
    gm_tdgfduqjheqdm t17;
    gm_f_bodiless_def_u9kqo09((void *)&t17, t16);
    uint32_t t18 = gm_f_add_fn_t4t83qh_sso7d0d((void *)NULL, cx, NULL, t2, &t15, &t17);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_effect_arg_4h6q4qv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_resolve_effect_arg_4h6q4qv F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_t88rcucg1b7uk gm_l3; /* p */
    gm_tnpifv20irnph gm_l4; /* set */
    gm_tnpifv20irnph gm_l5; /* set */
    gm_tiilmfd16v3fc gm_l6; /* r */
    gm_tfe2ufaqq8re9 gm_l7; /* <temporary array> */
    GM_STACK_CHECK(&F, 743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l8;
    gm_teseu4tn5o422 gm_l9;
    uint8_t gm_l10;
    gm_tqu3m2l3n8mnc gm_l11;
    {
        {
            void * t9 = gm_l0;
            void * t10 = gm_l2;
            gm_tkn42u7na3t81 t11 = gm_f_effect_param_named_h2jeoo7(t9, t10);
            gm_l8 = t11;
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
            gm_l3 = t13;
            gm_t88rcucg1b7uk t14 = gm_l3;
            F.ret = t14;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t15 = gm_l0;
                uint64_t t16 = gm_l1;
                void * t17 = gm_l2;
                gm_f_named_effect_set_s5gn1lr((void *)&gm_l9, (void *)NULL, cx, NULL, t15, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (!t18) {
                goto gm_lb4;
            }
            gm_tnpifv20irnph t19 = GM_LD(gm_tnpifv20irnph, ((uint8_t *)&gm_l9));
            gm_l4 = t19;
            {
                void * t20 = gm_l0;
                void * t21 = (void *)(((uint8_t *)t20) + 8);
                gm_tnpifv20irnph t22 = gm_l4;
                gm_tlehlk3mrhb8h t23;
                memset(&t23, 0, sizeof t23);
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)25ULL));
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t23 + 8), t22);
                gm_t88rcucg1b7uk t24 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t21, &t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t24;
                goto gm_fret;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    void * t25 = gm_l2;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
            if (!t27) {
                goto gm_lb6;
            }
            uint8_t t28 = GM_LD(uint8_t, (((((uint8_t *)t25) + 8) + 8) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
            if (!t29) {
                goto gm_lb6;
            }
            uint8_t t30 = GM_LD(uint8_t, ((((((uint8_t *)t25) + 8) + 8) + 1) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
            if (!t31) {
                goto gm_lb6;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb6:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb5;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 490, 8);
    }
gm_lb5:;
    uint8_t t32 = gm_l10;
    if (t32) {
        void * t33 = gm_l0;
        uint64_t t34 = gm_l1;
        void * t35 = gm_l2;
        gm_b16_8 t36 = gm_f_effect_terms_bphj7th((void *)NULL, cx, NULL, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
        gm_tnpifv20irnph t38 = gm_f_resolve_effect_set_o7rc5od((void *)NULL, cx, NULL, t33, t34, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t38;
        void * t39 = gm_l0;
        void * t40 = (void *)(((uint8_t *)t39) + 8);
        gm_tnpifv20irnph t41 = gm_l5;
        gm_tlehlk3mrhb8h t42;
        memset(&t42, 0, sizeof t42);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)25ULL));
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t42 + 8), t41);
        gm_t88rcucg1b7uk t43 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t40, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t43;
        goto gm_fret;
    }
    {
        void * t44 = gm_l0;
        uint64_t t45 = gm_l1;
        void * t46 = gm_l2;
        gm_f_resolve_effect_ref_bggirs2((void *)&gm_l11, (void *)NULL, cx, NULL, t44, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l11))[24] != 0);
    if (t47) {
        memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l11), 24);
    } else {
        void * t48 = gm_l0;
        void * t49 = (void *)(((uint8_t *)t48) + 8);
        gm_t88rcucg1b7uk t50 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t50;
        goto gm_fret;
    }
    {
        void * t51 = gm_l0;
        void * t52 = (void *)(((uint8_t *)t51) + 8);
        gm_tiilmfd16v3fc t53 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l6));
        gm_tfe2ufaqq8re9 t54;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t54 + 0), t53);
        gm_l7 = t54;
        void * t55 = (void *)((uint8_t *)&gm_l7);
        uint64_t t56 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t55 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
        gm_tnpifv20irnph t58 = gm_f_effect_set_vtcpipr((void *)NULL, cx, NULL, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlehlk3mrhb8h t59;
        memset(&t59, 0, sizeof t59);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)25ULL));
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t59 + 8), t58);
        gm_t88rcucg1b7uk t60 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t52, &t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t60;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_effect_arg_4h6q4qv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_resolve_effect_arg_4h6q4qv F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_t88rcucg1b7uk gm_l3; /* p */
    gm_tnpifv20irnph gm_l4; /* set */
    gm_tnpifv20irnph gm_l5; /* set */
    gm_tiilmfd16v3fc gm_l6; /* r */
    gm_tfe2ufaqq8re9 gm_l7; /* <temporary array> */
    GM_STACK_CHECK(&F, 743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l8;
    gm_teseu4tn5o422 gm_l9;
    uint8_t gm_l10;
    gm_tqu3m2l3n8mnc gm_l11;
    {
        {
            void * t9 = gm_l0;
            void * t10 = gm_l2;
            gm_tkn42u7na3t81 t11 = gm_f_effect_param_named_h2jeoo7(t9, t10);
            gm_l8 = t11;
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
            gm_l3 = t13;
            gm_t88rcucg1b7uk t14 = gm_l3;
            F.ret = t14;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t15 = gm_l0;
                uint64_t t16 = gm_l1;
                void * t17 = gm_l2;
                gm_f_named_effect_set_s5gn1lr_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t15, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (!t18) {
                goto gm_lb4;
            }
            gm_tnpifv20irnph t19 = GM_LD(gm_tnpifv20irnph, ((uint8_t *)&gm_l9));
            gm_l4 = t19;
            {
                void * t20 = gm_l0;
                void * t21 = (void *)(((uint8_t *)t20) + 8);
                gm_tnpifv20irnph t22 = gm_l4;
                gm_tlehlk3mrhb8h t23;
                memset(&t23, 0, sizeof t23);
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)25ULL));
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t23 + 8), t22);
                gm_t88rcucg1b7uk t24 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t21, &t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t24;
                goto gm_fret;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    void * t25 = gm_l2;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
            if (!t27) {
                goto gm_lb6;
            }
            uint8_t t28 = GM_LD(uint8_t, (((((uint8_t *)t25) + 8) + 8) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
            if (!t29) {
                goto gm_lb6;
            }
            uint8_t t30 = GM_LD(uint8_t, ((((((uint8_t *)t25) + 8) + 8) + 1) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
            if (!t31) {
                goto gm_lb6;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb6:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb5;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 490, 8);
    }
gm_lb5:;
    uint8_t t32 = gm_l10;
    if (t32) {
        void * t33 = gm_l0;
        uint64_t t34 = gm_l1;
        void * t35 = gm_l2;
        gm_b16_8 t36 = gm_f_effect_terms_bphj7th_sso7d0d((void *)NULL, cx, NULL, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
        gm_tnpifv20irnph t38 = gm_f_resolve_effect_set_o7rc5od_sso7d0d((void *)NULL, cx, NULL, t33, t34, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t38;
        void * t39 = gm_l0;
        void * t40 = (void *)(((uint8_t *)t39) + 8);
        gm_tnpifv20irnph t41 = gm_l5;
        gm_tlehlk3mrhb8h t42;
        memset(&t42, 0, sizeof t42);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)25ULL));
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t42 + 8), t41);
        gm_t88rcucg1b7uk t43 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t40, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t43;
        goto gm_fret;
    }
    {
        void * t44 = gm_l0;
        uint64_t t45 = gm_l1;
        void * t46 = gm_l2;
        gm_f_resolve_effect_ref_bggirs2_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t44, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l11))[24] != 0);
    if (t47) {
        memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l11), 24);
    } else {
        void * t48 = gm_l0;
        void * t49 = (void *)(((uint8_t *)t48) + 8);
        gm_t88rcucg1b7uk t50 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t50;
        goto gm_fret;
    }
    {
        void * t51 = gm_l0;
        void * t52 = (void *)(((uint8_t *)t51) + 8);
        gm_tiilmfd16v3fc t53 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l6));
        gm_tfe2ufaqq8re9 t54;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t54 + 0), t53);
        gm_l7 = t54;
        void * t55 = (void *)((uint8_t *)&gm_l7);
        uint64_t t56 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t55 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
        gm_tnpifv20irnph t58 = gm_f_effect_set_vtcpipr_sso7d0d((void *)NULL, cx, NULL, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlehlk3mrhb8h t59;
        memset(&t59, 0, sizeof t59);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)25ULL));
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t59 + 8), t58);
        gm_t88rcucg1b7uk t60 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t52, &t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t60;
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_list_uhjlh6o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_resolve_effect_list_uhjlh6o F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* list_ */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_qs7fohu((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l4 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l5;
            uint64_t t10 = gm_l4;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l5;
                        gm_l6 = t12;
                        void * t13 = (void *)((uint8_t *)&F.l3);
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t16 = gm_l6;
                        void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 96);
                        gm_b0_1 t18 = gm_f_push_57kepgg((void *)NULL, cx, NULL, t13, t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 347, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l5;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t20;
        }
    }
gm_lb1:;
    void * t21 = gm_l0;
    uint64_t t22 = gm_l1;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_tnpifv20irnph t25 = gm_f_resolve_effect_set_o7rc5od((void *)NULL, cx, NULL, t21, t22, t24);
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_list_uhjlh6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_resolve_effect_list_uhjlh6o F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* list_ */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_qs7fohu_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l4 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l5;
            uint64_t t10 = gm_l4;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l5;
                        gm_l6 = t12;
                        void * t13 = (void *)((uint8_t *)&F.l3);
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t16 = gm_l6;
                        void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 96);
                        gm_b0_1 t18 = gm_f_push_57kepgg_sso7d0d((void *)NULL, cx, NULL, t13, t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 347, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l5;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t20;
        }
    }
gm_lb1:;
    void * t21 = gm_l0;
    uint64_t t22 = gm_l1;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_tnpifv20irnph t25 = gm_f_resolve_effect_set_o7rc5od_sso7d0d((void *)NULL, cx, NULL, t21, t22, t24);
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
__attribute__((aligned(4))) void gm_f_resolve_effect_ref_bggirs2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_resolve_effect_ref_bggirs2 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_t88rcucg1b7uk gm_l3; /* p */
    void * gm_l4; /* callee */
    gm_b16_8 gm_l5; /* args */
    gm_tiilmfd16v3fc gm_l6; /* base */
    gm_b16_8 gm_l7; /* params */
    uint64_t gm_l8; /* required */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint32_t gm_l12; /* p */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint32_t gm_l17; /* p */
    void * gm_l18; /* a */
    gm_t88rcucg1b7uk gm_l20; /* ty */
    gm_t88rcucg1b7uk gm_l21; /* part */
    gm_t08olq97rscn3 gm_l22; /* id */
    uint64_t gm_l23; /* d */
    uint32_t gm_l24; /* eff */
    gm_tiilmfd16v3fc gm_l25; /* r */
    void * gm_l26; /* base */
    gm_t08olq97rscn3 gm_l27; /* name */
    uint64_t gm_l28; /* m */
    uint64_t gm_l29; /* d */
    uint32_t gm_l30; /* eff */
    gm_tiilmfd16v3fc gm_l31; /* r */
    GM_STACK_CHECK(&F, 2828u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l32;
    gm_tqu3m2l3n8mnc gm_l33;
    gm_tn68el8d14vku gm_l34;
    uint8_t gm_l35;
    gm_tn68el8d14vku gm_l36;
    gm_tkn42u7na3t81 gm_l37;
    gm_tf5srh4mp4b3i gm_l38;
    gm_t6c63nqn0p47o gm_l39;
    gm_tf5srh4mp4b3i gm_l40;
    gm_tf5srh4mp4b3i gm_l41;
    gm_t6c63nqn0p47o gm_l42;
    {
        {
            {
                void * t37 = gm_l0;
                void * t38 = gm_l2;
                gm_tkn42u7na3t81 t39 = gm_f_effect_param_named_h2jeoo7(t37, t38);
                gm_l32 = t39;
                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l32))[4] != 0);
                if (!t40) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l32));
                gm_l3 = t41;
                void * t42 = gm_l0;
                void * t43 = gm_l2;
                gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 80));
                void * t45 = gm_l0;
                gm_t88rcucg1b7uk t46 = gm_l3;
                gm_b16_8 t47 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t48;
                GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                gm_b16_8 t49 = gm_f_format_uvukia4((void *)NULL, cx, NULL, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
                gm_b0_1 t51 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t42, t44, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                goto gm_fdone;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t52 = gm_l2;
                uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)t52) + 8) + 0));
                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)18ULL));
                if (!t54) {
                    goto gm_lb4;
                }
                void * t55 = GM_LD(void *, ((((uint8_t *)t52) + 8) + 8));
                gm_l4 = t55;
                gm_b16_8 t56 = GM_LD(gm_b16_8, (((((uint8_t *)t52) + 8) + 8) + 8));
                gm_l5 = t56;
                {
                    void * t57 = gm_l0;
                    uint64_t t58 = gm_l1;
                    void * t59 = gm_l4;
                    gm_f_resolve_effect_ref_bggirs2((void *)&gm_l33, (void *)NULL, cx, NULL, t57, t58, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l33))[24] != 0);
                if (t60) {
                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l33), 24);
                } else {
                    memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                    goto gm_fdone;
                }
                void * t61 = gm_l0;
                void * t62 = GM_LD(void *, (((uint8_t *)t61) + 1160));
                uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 1160) + 8));
                uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                if ((uintptr_t)t64 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t64, t63, gm_srcmhupam4se3h5, 392, 19);
                gm_b16_8 t65 = GM_LD(gm_b16_8, ((((uint8_t *)t62) + (uintptr_t)t64 * 56) + 24));
                gm_l7 = t65;
                gm_l8 = ((uint64_t)0ULL);
                gm_b16_8 t66 = gm_l7;
                gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                gm_l9 = t67;
                gm_l10 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t68 = gm_l10;
                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint8_t t70 = (t68 < t69);
                        if (!t70) {
                            goto gm_lb5;
                        }
                        {
                            uint64_t t71 = gm_l10;
                            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            uint64_t t74 = gm_l10;
                            uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                            gm_tn68el8d14vku t76;
                            GM_ST(uint32_t, (uint8_t *)&t76 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t76 + 0), t71);
                            GM_ST(uint32_t, ((uint8_t *)&t76 + 8), t75);
                            gm_l34 = t76;
                            {
                                {
                                    uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                    gm_l11 = t77;
                                    uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)&gm_l34) + 8));
                                    gm_l12 = t78;
                                    void * t79 = gm_l0;
                                    void * t80 = GM_LD(void *, (((uint8_t *)t79) + 1280));
                                    uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t79) + 1280) + 8));
                                    uint32_t t82 = gm_l12;
                                    if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcmhupam4se3h5, 396, 16);
                                    gm_tnnjeerolos0a t83 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t80) + (uintptr_t)t82 * 48));
                                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&t83) + 0));
                                    uint8_t t85 = (uint8_t)(!(t84 == ((uint8_t)1ULL)));
                                    gm_tnnjeerolos0a t86;
                                    GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
                                    if (t85) {
                                        uint64_t t87 = gm_l11;
                                        uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                                        if (o89) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 396, 62);
                                        uint64_t t90 = r88;
                                        gm_l8 = t90;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 395, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t91 = gm_l10;
                        uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                        gm_l10 = t92;
                    }
                }
gm_lb5:;
                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t95 = (t93 > t94);
                if (t95) {
                    gm_l35 = ((uint8_t)1);
                } else {
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t97 = gm_l8;
                    uint8_t t98 = (t96 < t97);
                    gm_l35 = t98;
                }
                uint8_t t99 = gm_l35;
                if (t99) {
                    {
                        void * t100 = gm_l0;
                        void * t101 = gm_l2;
                        gm_tl874t2atnlh3 t102 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t101) + 80));
                        void * t103 = gm_l0;
                        void * t104 = (void *)(((uint8_t *)t103) + 8);
                        uint32_t t105 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                        gm_b16_8 t106 = gm_f_effect_name_prpp0ip(t104, t105);
                        uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        gm_t3877pk7lv748 t108;
                        GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t106);
                        GM_ST(uint64_t, ((uint8_t *)&t108 + 16), t107);
                        gm_b16_8 t109 = gm_f_format_n6tblha((void *)NULL, cx, NULL, &t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                        gm_b0_1 t111 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t100, t102, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
                }
                {
                    gm_trqfvmjtt4sij t112;
                    gm_f_list_vmvl81b((void *)&t112, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l13 = t112;
                }
                gm_b16_8 t113 = gm_l7;
                gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
                gm_l14 = t114;
                gm_l15 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t115 = gm_l15;
                        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb10;
                        }
                        {
                            uint64_t t118 = gm_l15;
                            void * t119 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t121 = gm_l15;
                            uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)t119) + (uintptr_t)t121 * 4));
                            gm_tn68el8d14vku t123;
                            GM_ST(uint32_t, (uint8_t *)&t123 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t123 + 0), t118);
                            GM_ST(uint32_t, ((uint8_t *)&t123 + 8), t122);
                            gm_l36 = t123;
                            {
                                {
                                    uint64_t t124 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                    gm_l16 = t124;
                                    uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                                    gm_l17 = t125;
                                    uint64_t t126 = gm_l16;
                                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint8_t t128 = (t126 >= t127);
                                    if (t128) {
                                        {
                                            void * t129 = (void *)((uint8_t *)&F.l13);
                                            void * t130 = gm_l0;
                                            void * t131 = (void *)(((uint8_t *)t130) + 8);
                                            gm_tnpifv20irnph t132 = gm_f_empty_effects_r0iv3pv();
                                            gm_tlehlk3mrhb8h t133;
                                            memset(&t133, 0, sizeof t133);
                                            GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)25ULL));
                                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t133 + 8), t132);
                                            gm_t88rcucg1b7uk t134 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t131, &t133);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_toa2vhe3l4hfr t135;
                                            memset(&t135, 0, sizeof t135);
                                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t135 + 8), t134);
                                            gm_b0_1 t136 = gm_f_push_s5vr2a2((void *)NULL, cx, NULL, t129, &t135);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb12;
                                    }
                                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t139 = gm_l16;
                                    void * t140 = (void *)(((uint8_t *)t137) + (uintptr_t)t139 * 152);
                                    gm_l18 = t140;
                                    {
                                        {
                                            void * t141 = gm_l18;
                                            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)t141) + 0));
                                            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)0ULL));
                                            if (!t143) {
                                                goto gm_lb16;
                                            }
                                            memmove(((uint8_t *)&F.l19), (((uint8_t *)t141) + 8), 96);
                                            void * t144 = gm_l0;
                                            void * t145 = GM_LD(void *, (((uint8_t *)t144) + 1280));
                                            uint64_t t146 = GM_LD(uint64_t, ((((uint8_t *)t144) + 1280) + 8));
                                            uint32_t t147 = gm_l17;
                                            if ((uintptr_t)t147 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t147, t146, gm_srcmhupam4se3h5, 413, 16);
                                            gm_tnnjeerolos0a t148 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t145) + (uintptr_t)t147 * 48));
                                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)&t148) + 0));
                                            uint8_t t150 = (uint8_t)((t149 == ((uint8_t)1ULL)));
                                            gm_tnnjeerolos0a t151;
                                            GM_ST(uint8_t, (uint8_t *)&t151 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t151 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t151 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)1ULL));
                                            if (t150) {
                                                void * t152 = (void *)((uint8_t *)&F.l13);
                                                void * t153 = gm_l0;
                                                uint64_t t154 = gm_l1;
                                                void * t155 = (void *)((uint8_t *)&F.l19);
                                                gm_t88rcucg1b7uk t156 = gm_f_resolve_effect_arg_4h6q4qv((void *)NULL, cx, NULL, t153, t154, t155);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_toa2vhe3l4hfr t157;
                                                memset(&t157, 0, sizeof t157);
                                                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)0ULL));
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t157 + 8), t156);
                                                gm_b0_1 t158 = gm_f_push_s5vr2a2((void *)NULL, cx, NULL, t152, &t157);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                void * t159 = gm_l0;
                                                uint64_t t160 = gm_l1;
                                                void * t161 = (void *)((uint8_t *)&F.l19);
                                                gm_t88rcucg1b7uk t162 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t159, t160, t161);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l20 = t162;
                                                {
                                                    {
                                                        void * t163 = gm_l0;
                                                        gm_t88rcucg1b7uk t164 = gm_l20;
                                                        gm_tkn42u7na3t81 t165 = gm_f_second_class_part_k6i54mk(t163, GM_CONV(gm_csguankko4lmhd, t164));
                                                        gm_l37 = t165;
                                                        uint8_t t166 = (uint8_t)((((uint8_t *)&gm_l37))[4] != 0);
                                                        if (!t166) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_t88rcucg1b7uk t167 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l37));
                                                        gm_l21 = t167;
                                                        void * t168 = gm_l0;
                                                        gm_tl874t2atnlh3 t169 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l19) + 80));
                                                        void * t170 = gm_l0;
                                                        gm_t88rcucg1b7uk t171 = gm_l20;
                                                        gm_t88rcucg1b7uk t172 = gm_l21;
                                                        gm_b16_8 t173 = gm_f_not_first_class_dve75oi((void *)NULL, cx, NULL, t170, t171, t172);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t174 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t168, t169, t173);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                void * t175 = (void *)((uint8_t *)&F.l13);
                                                gm_t88rcucg1b7uk t176 = gm_l20;
                                                gm_toa2vhe3l4hfr t177;
                                                memset(&t177, 0, sizeof t177);
                                                GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)0ULL));
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t177 + 8), t176);
                                                gm_b0_1 t178 = gm_f_push_s5vr2a2((void *)NULL, cx, NULL, t175, &t177);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        void * t179 = gm_l0;
                                        void * t180 = gm_l18;
                                        gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 136));
                                        gm_b16_8 t182;
                                        GM_ST(void *, (uint8_t *)&t182, (void *)(gm_spskd7qirpoe3));
                                        GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(24));
                                        gm_b0_1 t183 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t179, t181, t182);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb15:;
                                    goto gm_lb13;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 403, 9);
                            }
gm_lb13:;
                        }
gm_lb12:;
                        uint64_t t184 = gm_l15;
                        uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t185;
                    }
                }
gm_lb10:;
                {
                    uint32_t t186 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                    gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                    gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                    gm_tiilmfd16v3fc t189;
                    GM_ST(uint32_t, (uint8_t *)&t189 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t189 + 0), t186);
                    GM_ST(gm_b16_8, ((uint8_t *)&t189 + 8), t188);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t189);
                    ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                    goto gm_fdone;
                }
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        {
            {
                {
                    void * t190 = gm_l2;
                    uint8_t t191 = GM_LD(uint8_t, ((((uint8_t *)t190) + 8) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)6ULL));
                    if (!t192) {
                        goto gm_lb20;
                    }
                    memmove(((uint8_t *)&gm_l22), ((((uint8_t *)t190) + 8) + 8), 32);
                }
                void * t193 = gm_l0;
                uint64_t t194 = gm_l1;
                gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                gm_tf5srh4mp4b3i t196 = gm_f_lookup_module_name_cukfp7t((void *)NULL, cx, NULL, t193, t194, t195);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l38 = t196;
                uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l38))[8] != 0);
                if (t197) {
                    uint64_t t198 = GM_LD(uint64_t, ((uint8_t *)&gm_l38));
                    gm_l23 = t198;
                } else {
                    void * t199 = gm_l0;
                    void * t200 = gm_l2;
                    gm_tl874t2atnlh3 t201 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t200) + 80));
                    gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                    gm_tnpifv20irnph t203;
                    GM_ST(gm_b16_8, ((uint8_t *)&t203 + 0), t202);
                    gm_b16_8 t204 = gm_f_format_kjp7rmf((void *)NULL, cx, NULL, t203);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&t204));
                    gm_b0_1 t206 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t199, t201, t205);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                    goto gm_fdone;
                }
                {
                    void * t207 = gm_l0;
                    uint64_t t208 = gm_l23;
                    gm_f_resolve_decl_pus042v((void *)&gm_l39, (void *)NULL, cx, NULL, t207, t208);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    {
                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t210 = (uint8_t)(t209 == ((uint8_t)3ULL));
                        if (!t210) {
                            goto gm_lb22;
                        }
                        uint32_t t211 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + 8));
                        gm_l24 = t211;
                        {
                            void * t212 = gm_l0;
                            uint32_t t213 = gm_l24;
                            gm_tiilmfd16v3fc t214;
                            gm_f_bare_effect_ref_a5ofmji((void *)&t214, (void *)NULL, cx, NULL, t212, t213);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t214);
                            ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb22:;
                    {
                        uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t216 = (uint8_t)(t215 == ((uint8_t)4ULL));
                        if (!t216) {
                            goto gm_lb23;
                        }
                        {
                            memmove(((uint8_t *)&gm_l25), (((uint8_t *)&gm_l39) + 8), 24);
                        }
                        {
                            gm_tiilmfd16v3fc t217 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l25));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t217);
                            ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb23:;
                    {
                        uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t219 = (uint8_t)(t218 == ((uint8_t)12ULL));
                        if (!t219) {
                            goto gm_lb24;
                        }
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb24:;
                    {
                        uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t221 = (uint8_t)(t220 == ((uint8_t)5ULL));
                        if (!t221) {
                            goto gm_lb25;
                        }
                        void * t222 = gm_l0;
                        void * t223 = gm_l2;
                        gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t223) + 80));
                        gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                        gm_tnpifv20irnph t226;
                        GM_ST(gm_b16_8, ((uint8_t *)&t226 + 0), t225);
                        gm_b16_8 t227 = gm_f_format_37dbjte((void *)NULL, cx, NULL, t226);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&t227));
                        gm_b0_1 t229 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t222, t224, t228);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb25:;
                    {
                        void * t230 = gm_l0;
                        void * t231 = gm_l2;
                        gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t231) + 80));
                        gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                        gm_tnpifv20irnph t234;
                        GM_ST(gm_b16_8, ((uint8_t *)&t234 + 0), t233);
                        gm_b16_8 t235 = gm_f_format_vilpuor((void *)NULL, cx, NULL, t234);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                        gm_b0_1 t237 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t230, t232, t236);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb26:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 428, 9);
                }
gm_lb21:;
            }
gm_lb20:;
        }
gm_lb19:;
    }
    {
        {
            {
                void * t238 = gm_l2;
                uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)t238) + 8) + 0));
                uint8_t t240 = (uint8_t)(t239 == ((uint8_t)21ULL));
                if (!t240) {
                    goto gm_lb28;
                }
                void * t241 = GM_LD(void *, ((((uint8_t *)t238) + 8) + 8));
                gm_l26 = t241;
                memmove(((uint8_t *)&gm_l27), (((((uint8_t *)t238) + 8) + 8) + 8), 32);
                {
                    {
                        void * t242 = gm_l0;
                        uint64_t t243 = gm_l1;
                        void * t244 = gm_l26;
                        gm_tf5srh4mp4b3i t245 = gm_f_module_named_n1mcl3b((void *)NULL, cx, NULL, t242, t243, t244);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t245;
                        uint8_t t246 = (uint8_t)((((uint8_t *)&gm_l40))[8] != 0);
                        if (!t246) {
                            goto gm_lb30;
                        }
                        uint64_t t247 = GM_LD(uint64_t, ((uint8_t *)&gm_l40));
                        gm_l28 = t247;
                        {
                            void * t248 = gm_l0;
                            uint64_t t249 = gm_l28;
                            uint64_t t250 = gm_l1;
                            gm_tf5srh4mp4b3i t251 = gm_f_module_member_5fd2qm9((void *)NULL, cx, NULL, t248, t249, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l27)), t250);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l41 = t251;
                        }
                        uint8_t t252 = (uint8_t)((((uint8_t *)&gm_l41))[8] != 0);
                        if (t252) {
                            uint64_t t253 = GM_LD(uint64_t, ((uint8_t *)&gm_l41));
                            gm_l29 = t253;
                        } else {
                            memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                            goto gm_fdone;
                        }
                        {
                            void * t254 = gm_l0;
                            uint64_t t255 = gm_l29;
                            gm_f_resolve_decl_pus042v((void *)&gm_l42, (void *)NULL, cx, NULL, t254, t255);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t256 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t257 = (uint8_t)(t256 == ((uint8_t)3ULL));
                                if (!t257) {
                                    goto gm_lb32;
                                }
                                uint32_t t258 = GM_LD(uint32_t, (((uint8_t *)&gm_l42) + 8));
                                gm_l30 = t258;
                                {
                                    void * t259 = gm_l0;
                                    uint32_t t260 = gm_l30;
                                    gm_tiilmfd16v3fc t261;
                                    gm_f_bare_effect_ref_a5ofmji((void *)&t261, (void *)NULL, cx, NULL, t259, t260);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t261);
                                    ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                                    goto gm_fdone;
                                }
                            }
gm_lb32:;
                            {
                                uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t263 = (uint8_t)(t262 == ((uint8_t)4ULL));
                                if (!t263) {
                                    goto gm_lb33;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l31), (((uint8_t *)&gm_l42) + 8), 24);
                                }
                                {
                                    gm_tiilmfd16v3fc t264 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l31));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t264);
                                    ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                                    goto gm_fdone;
                                }
                            }
gm_lb33:;
                            {
                                uint8_t t265 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t266 = (uint8_t)(t265 == ((uint8_t)12ULL));
                                if (!t266) {
                                    goto gm_lb34;
                                }
                                memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb34:;
                            {
                                void * t267 = gm_l0;
                                void * t268 = gm_l2;
                                gm_tl874t2atnlh3 t269 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t268) + 80));
                                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                gm_tnpifv20irnph t271;
                                GM_ST(gm_b16_8, ((uint8_t *)&t271 + 0), t270);
                                gm_b16_8 t272 = gm_f_format_vilpuor((void *)NULL, cx, NULL, t271);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                                gm_b0_1 t274 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t267, t269, t273);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb35:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 446, 13);
                        }
gm_lb31:;
                    }
gm_lb30:;
                }
gm_lb29:;
                void * t275 = gm_l0;
                uint64_t t276 = gm_l1;
                void * t277 = gm_l26;
                uint8_t t278 = gm_f_names_error_oet8t6b((void *)NULL, cx, NULL, t275, t276, t277);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t278) {
                    memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb27;
            }
gm_lb28:;
        }
gm_lb27:;
    }
    {
        void * t279 = gm_l0;
        void * t280 = gm_l2;
        gm_tl874t2atnlh3 t281 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t280) + 80));
        gm_b16_8 t282;
        GM_ST(void *, (uint8_t *)&t282, (void *)(gm_sq5p8t05ccn5h));
        GM_ST(uintptr_t, (uint8_t *)&t282 + 8, (uintptr_t)(23));
        gm_b0_1 t283 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t279, t281, t282);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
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
__attribute__((aligned(4))) void gm_f_resolve_effect_ref_bggirs2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_resolve_effect_ref_bggirs2 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_t88rcucg1b7uk gm_l3; /* p */
    void * gm_l4; /* callee */
    gm_b16_8 gm_l5; /* args */
    gm_tiilmfd16v3fc gm_l6; /* base */
    gm_b16_8 gm_l7; /* params */
    uint64_t gm_l8; /* required */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint32_t gm_l12; /* p */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint32_t gm_l17; /* p */
    void * gm_l18; /* a */
    gm_t88rcucg1b7uk gm_l20; /* ty */
    gm_t88rcucg1b7uk gm_l21; /* part */
    gm_t08olq97rscn3 gm_l22; /* id */
    uint64_t gm_l23; /* d */
    uint32_t gm_l24; /* eff */
    gm_tiilmfd16v3fc gm_l25; /* r */
    void * gm_l26; /* base */
    gm_t08olq97rscn3 gm_l27; /* name */
    uint64_t gm_l28; /* m */
    uint64_t gm_l29; /* d */
    uint32_t gm_l30; /* eff */
    gm_tiilmfd16v3fc gm_l31; /* r */
    GM_STACK_CHECK(&F, 2828u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l32;
    gm_tqu3m2l3n8mnc gm_l33;
    gm_tn68el8d14vku gm_l34;
    uint8_t gm_l35;
    gm_tn68el8d14vku gm_l36;
    gm_tkn42u7na3t81 gm_l37;
    gm_tf5srh4mp4b3i gm_l38;
    gm_t6c63nqn0p47o gm_l39;
    gm_tf5srh4mp4b3i gm_l40;
    gm_tf5srh4mp4b3i gm_l41;
    gm_t6c63nqn0p47o gm_l42;
    {
        {
            {
                void * t37 = gm_l0;
                void * t38 = gm_l2;
                gm_tkn42u7na3t81 t39 = gm_f_effect_param_named_h2jeoo7(t37, t38);
                gm_l32 = t39;
                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l32))[4] != 0);
                if (!t40) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l32));
                gm_l3 = t41;
                void * t42 = gm_l0;
                void * t43 = gm_l2;
                gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 80));
                void * t45 = gm_l0;
                gm_t88rcucg1b7uk t46 = gm_l3;
                gm_b16_8 t47 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t48;
                GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                gm_b16_8 t49 = gm_f_format_uvukia4_sso7d0d((void *)NULL, cx, NULL, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
                gm_b0_1 t51 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t42, t44, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                goto gm_fdone;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t52 = gm_l2;
                uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)t52) + 8) + 0));
                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)18ULL));
                if (!t54) {
                    goto gm_lb4;
                }
                void * t55 = GM_LD(void *, ((((uint8_t *)t52) + 8) + 8));
                gm_l4 = t55;
                gm_b16_8 t56 = GM_LD(gm_b16_8, (((((uint8_t *)t52) + 8) + 8) + 8));
                gm_l5 = t56;
                {
                    void * t57 = gm_l0;
                    uint64_t t58 = gm_l1;
                    void * t59 = gm_l4;
                    gm_f_resolve_effect_ref_bggirs2_sso7d0d((void *)&gm_l33, (void *)NULL, cx, NULL, t57, t58, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l33))[24] != 0);
                if (t60) {
                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l33), 24);
                } else {
                    memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                    goto gm_fdone;
                }
                void * t61 = gm_l0;
                void * t62 = GM_LD(void *, (((uint8_t *)t61) + 1160));
                uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 1160) + 8));
                uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                if ((uintptr_t)t64 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t64, t63, gm_srcmhupam4se3h5, 392, 19);
                gm_b16_8 t65 = GM_LD(gm_b16_8, ((((uint8_t *)t62) + (uintptr_t)t64 * 56) + 24));
                gm_l7 = t65;
                gm_l8 = ((uint64_t)0ULL);
                gm_b16_8 t66 = gm_l7;
                gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                gm_l9 = t67;
                gm_l10 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t68 = gm_l10;
                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint8_t t70 = (t68 < t69);
                        if (!t70) {
                            goto gm_lb5;
                        }
                        {
                            uint64_t t71 = gm_l10;
                            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            uint64_t t74 = gm_l10;
                            uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                            gm_tn68el8d14vku t76;
                            GM_ST(uint32_t, (uint8_t *)&t76 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t76 + 0), t71);
                            GM_ST(uint32_t, ((uint8_t *)&t76 + 8), t75);
                            gm_l34 = t76;
                            {
                                {
                                    uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                    gm_l11 = t77;
                                    uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)&gm_l34) + 8));
                                    gm_l12 = t78;
                                    void * t79 = gm_l0;
                                    void * t80 = GM_LD(void *, (((uint8_t *)t79) + 1280));
                                    uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t79) + 1280) + 8));
                                    uint32_t t82 = gm_l12;
                                    if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcmhupam4se3h5, 396, 16);
                                    gm_tnnjeerolos0a t83 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t80) + (uintptr_t)t82 * 48));
                                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&t83) + 0));
                                    uint8_t t85 = (uint8_t)(!(t84 == ((uint8_t)1ULL)));
                                    gm_tnnjeerolos0a t86;
                                    GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
                                    if (t85) {
                                        uint64_t t87 = gm_l11;
                                        uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                                        if (o89) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 396, 62);
                                        uint64_t t90 = r88;
                                        gm_l8 = t90;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 395, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t91 = gm_l10;
                        uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                        gm_l10 = t92;
                    }
                }
gm_lb5:;
                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t95 = (t93 > t94);
                if (t95) {
                    gm_l35 = ((uint8_t)1);
                } else {
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t97 = gm_l8;
                    uint8_t t98 = (t96 < t97);
                    gm_l35 = t98;
                }
                uint8_t t99 = gm_l35;
                if (t99) {
                    {
                        void * t100 = gm_l0;
                        void * t101 = gm_l2;
                        gm_tl874t2atnlh3 t102 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t101) + 80));
                        void * t103 = gm_l0;
                        void * t104 = (void *)(((uint8_t *)t103) + 8);
                        uint32_t t105 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                        gm_b16_8 t106 = gm_f_effect_name_prpp0ip(t104, t105);
                        uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        gm_t3877pk7lv748 t108;
                        GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t106);
                        GM_ST(uint64_t, ((uint8_t *)&t108 + 16), t107);
                        gm_b16_8 t109 = gm_f_format_n6tblha_sso7d0d((void *)NULL, cx, NULL, &t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                        gm_b0_1 t111 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t100, t102, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
                }
                {
                    gm_trqfvmjtt4sij t112;
                    gm_f_list_vmvl81b_sso7d0d((void *)&t112, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l13 = t112;
                }
                gm_b16_8 t113 = gm_l7;
                gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
                gm_l14 = t114;
                gm_l15 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t115 = gm_l15;
                        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb10;
                        }
                        {
                            uint64_t t118 = gm_l15;
                            void * t119 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t121 = gm_l15;
                            uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)t119) + (uintptr_t)t121 * 4));
                            gm_tn68el8d14vku t123;
                            GM_ST(uint32_t, (uint8_t *)&t123 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t123 + 0), t118);
                            GM_ST(uint32_t, ((uint8_t *)&t123 + 8), t122);
                            gm_l36 = t123;
                            {
                                {
                                    uint64_t t124 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                    gm_l16 = t124;
                                    uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                                    gm_l17 = t125;
                                    uint64_t t126 = gm_l16;
                                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint8_t t128 = (t126 >= t127);
                                    if (t128) {
                                        {
                                            void * t129 = (void *)((uint8_t *)&F.l13);
                                            void * t130 = gm_l0;
                                            void * t131 = (void *)(((uint8_t *)t130) + 8);
                                            gm_tnpifv20irnph t132 = gm_f_empty_effects_r0iv3pv();
                                            gm_tlehlk3mrhb8h t133;
                                            memset(&t133, 0, sizeof t133);
                                            GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)25ULL));
                                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t133 + 8), t132);
                                            gm_t88rcucg1b7uk t134 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t131, &t133);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_toa2vhe3l4hfr t135;
                                            memset(&t135, 0, sizeof t135);
                                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t135 + 8), t134);
                                            gm_b0_1 t136 = gm_f_push_s5vr2a2_sso7d0d((void *)NULL, cx, NULL, t129, &t135);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb12;
                                    }
                                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t139 = gm_l16;
                                    void * t140 = (void *)(((uint8_t *)t137) + (uintptr_t)t139 * 152);
                                    gm_l18 = t140;
                                    {
                                        {
                                            void * t141 = gm_l18;
                                            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)t141) + 0));
                                            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)0ULL));
                                            if (!t143) {
                                                goto gm_lb16;
                                            }
                                            memmove(((uint8_t *)&F.l19), (((uint8_t *)t141) + 8), 96);
                                            void * t144 = gm_l0;
                                            void * t145 = GM_LD(void *, (((uint8_t *)t144) + 1280));
                                            uint64_t t146 = GM_LD(uint64_t, ((((uint8_t *)t144) + 1280) + 8));
                                            uint32_t t147 = gm_l17;
                                            if ((uintptr_t)t147 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t147, t146, gm_srcmhupam4se3h5, 413, 16);
                                            gm_tnnjeerolos0a t148 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t145) + (uintptr_t)t147 * 48));
                                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)&t148) + 0));
                                            uint8_t t150 = (uint8_t)((t149 == ((uint8_t)1ULL)));
                                            gm_tnnjeerolos0a t151;
                                            GM_ST(uint8_t, (uint8_t *)&t151 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t151 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t151 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)1ULL));
                                            if (t150) {
                                                void * t152 = (void *)((uint8_t *)&F.l13);
                                                void * t153 = gm_l0;
                                                uint64_t t154 = gm_l1;
                                                void * t155 = (void *)((uint8_t *)&F.l19);
                                                gm_t88rcucg1b7uk t156 = gm_f_resolve_effect_arg_4h6q4qv_sso7d0d((void *)NULL, cx, NULL, t153, t154, t155);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_toa2vhe3l4hfr t157;
                                                memset(&t157, 0, sizeof t157);
                                                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)0ULL));
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t157 + 8), t156);
                                                gm_b0_1 t158 = gm_f_push_s5vr2a2_sso7d0d((void *)NULL, cx, NULL, t152, &t157);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                void * t159 = gm_l0;
                                                uint64_t t160 = gm_l1;
                                                void * t161 = (void *)((uint8_t *)&F.l19);
                                                gm_t88rcucg1b7uk t162 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t159, t160, t161);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l20 = t162;
                                                {
                                                    {
                                                        void * t163 = gm_l0;
                                                        gm_t88rcucg1b7uk t164 = gm_l20;
                                                        gm_tkn42u7na3t81 t165 = gm_f_second_class_part_k6i54mk(t163, GM_CONV(gm_csguankko4lmhd, t164));
                                                        gm_l37 = t165;
                                                        uint8_t t166 = (uint8_t)((((uint8_t *)&gm_l37))[4] != 0);
                                                        if (!t166) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_t88rcucg1b7uk t167 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l37));
                                                        gm_l21 = t167;
                                                        void * t168 = gm_l0;
                                                        gm_tl874t2atnlh3 t169 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l19) + 80));
                                                        void * t170 = gm_l0;
                                                        gm_t88rcucg1b7uk t171 = gm_l20;
                                                        gm_t88rcucg1b7uk t172 = gm_l21;
                                                        gm_b16_8 t173 = gm_f_not_first_class_dve75oi_sso7d0d((void *)NULL, cx, NULL, t170, t171, t172);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t174 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t168, t169, t173);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                void * t175 = (void *)((uint8_t *)&F.l13);
                                                gm_t88rcucg1b7uk t176 = gm_l20;
                                                gm_toa2vhe3l4hfr t177;
                                                memset(&t177, 0, sizeof t177);
                                                GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)0ULL));
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t177 + 8), t176);
                                                gm_b0_1 t178 = gm_f_push_s5vr2a2_sso7d0d((void *)NULL, cx, NULL, t175, &t177);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        void * t179 = gm_l0;
                                        void * t180 = gm_l18;
                                        gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 136));
                                        gm_b16_8 t182;
                                        GM_ST(void *, (uint8_t *)&t182, (void *)(gm_spskd7qirpoe3));
                                        GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(24));
                                        gm_b0_1 t183 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t179, t181, t182);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb15:;
                                    goto gm_lb13;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 403, 9);
                            }
gm_lb13:;
                        }
gm_lb12:;
                        uint64_t t184 = gm_l15;
                        uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t185;
                    }
                }
gm_lb10:;
                {
                    uint32_t t186 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                    gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                    gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                    gm_tiilmfd16v3fc t189;
                    GM_ST(uint32_t, (uint8_t *)&t189 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t189 + 0), t186);
                    GM_ST(gm_b16_8, ((uint8_t *)&t189 + 8), t188);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t189);
                    ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                    goto gm_fdone;
                }
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        {
            {
                {
                    void * t190 = gm_l2;
                    uint8_t t191 = GM_LD(uint8_t, ((((uint8_t *)t190) + 8) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)6ULL));
                    if (!t192) {
                        goto gm_lb20;
                    }
                    memmove(((uint8_t *)&gm_l22), ((((uint8_t *)t190) + 8) + 8), 32);
                }
                void * t193 = gm_l0;
                uint64_t t194 = gm_l1;
                gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                gm_tf5srh4mp4b3i t196 = gm_f_lookup_module_name_cukfp7t_sso7d0d((void *)NULL, cx, NULL, t193, t194, t195);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l38 = t196;
                uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l38))[8] != 0);
                if (t197) {
                    uint64_t t198 = GM_LD(uint64_t, ((uint8_t *)&gm_l38));
                    gm_l23 = t198;
                } else {
                    void * t199 = gm_l0;
                    void * t200 = gm_l2;
                    gm_tl874t2atnlh3 t201 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t200) + 80));
                    gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                    gm_tnpifv20irnph t203;
                    GM_ST(gm_b16_8, ((uint8_t *)&t203 + 0), t202);
                    gm_b16_8 t204 = gm_f_format_kjp7rmf_sso7d0d((void *)NULL, cx, NULL, t203);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&t204));
                    gm_b0_1 t206 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t199, t201, t205);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                    goto gm_fdone;
                }
                {
                    void * t207 = gm_l0;
                    uint64_t t208 = gm_l23;
                    gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l39, (void *)NULL, cx, NULL, t207, t208);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    {
                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t210 = (uint8_t)(t209 == ((uint8_t)3ULL));
                        if (!t210) {
                            goto gm_lb22;
                        }
                        uint32_t t211 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + 8));
                        gm_l24 = t211;
                        {
                            void * t212 = gm_l0;
                            uint32_t t213 = gm_l24;
                            gm_tiilmfd16v3fc t214;
                            gm_f_bare_effect_ref_a5ofmji_sso7d0d((void *)&t214, (void *)NULL, cx, NULL, t212, t213);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t214);
                            ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb22:;
                    {
                        uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t216 = (uint8_t)(t215 == ((uint8_t)4ULL));
                        if (!t216) {
                            goto gm_lb23;
                        }
                        {
                            memmove(((uint8_t *)&gm_l25), (((uint8_t *)&gm_l39) + 8), 24);
                        }
                        {
                            gm_tiilmfd16v3fc t217 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l25));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t217);
                            ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb23:;
                    {
                        uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t219 = (uint8_t)(t218 == ((uint8_t)12ULL));
                        if (!t219) {
                            goto gm_lb24;
                        }
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb24:;
                    {
                        uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                        uint8_t t221 = (uint8_t)(t220 == ((uint8_t)5ULL));
                        if (!t221) {
                            goto gm_lb25;
                        }
                        void * t222 = gm_l0;
                        void * t223 = gm_l2;
                        gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t223) + 80));
                        gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                        gm_tnpifv20irnph t226;
                        GM_ST(gm_b16_8, ((uint8_t *)&t226 + 0), t225);
                        gm_b16_8 t227 = gm_f_format_37dbjte_sso7d0d((void *)NULL, cx, NULL, t226);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&t227));
                        gm_b0_1 t229 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t222, t224, t228);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb25:;
                    {
                        void * t230 = gm_l0;
                        void * t231 = gm_l2;
                        gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t231) + 80));
                        gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                        gm_tnpifv20irnph t234;
                        GM_ST(gm_b16_8, ((uint8_t *)&t234 + 0), t233);
                        gm_b16_8 t235 = gm_f_format_vilpuor_sso7d0d((void *)NULL, cx, NULL, t234);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                        gm_b0_1 t237 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t230, t232, t236);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb26:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 428, 9);
                }
gm_lb21:;
            }
gm_lb20:;
        }
gm_lb19:;
    }
    {
        {
            {
                void * t238 = gm_l2;
                uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)t238) + 8) + 0));
                uint8_t t240 = (uint8_t)(t239 == ((uint8_t)21ULL));
                if (!t240) {
                    goto gm_lb28;
                }
                void * t241 = GM_LD(void *, ((((uint8_t *)t238) + 8) + 8));
                gm_l26 = t241;
                memmove(((uint8_t *)&gm_l27), (((((uint8_t *)t238) + 8) + 8) + 8), 32);
                {
                    {
                        void * t242 = gm_l0;
                        uint64_t t243 = gm_l1;
                        void * t244 = gm_l26;
                        gm_tf5srh4mp4b3i t245 = gm_f_module_named_n1mcl3b_sso7d0d((void *)NULL, cx, NULL, t242, t243, t244);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t245;
                        uint8_t t246 = (uint8_t)((((uint8_t *)&gm_l40))[8] != 0);
                        if (!t246) {
                            goto gm_lb30;
                        }
                        uint64_t t247 = GM_LD(uint64_t, ((uint8_t *)&gm_l40));
                        gm_l28 = t247;
                        {
                            void * t248 = gm_l0;
                            uint64_t t249 = gm_l28;
                            uint64_t t250 = gm_l1;
                            gm_tf5srh4mp4b3i t251 = gm_f_module_member_5fd2qm9_sso7d0d((void *)NULL, cx, NULL, t248, t249, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l27)), t250);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l41 = t251;
                        }
                        uint8_t t252 = (uint8_t)((((uint8_t *)&gm_l41))[8] != 0);
                        if (t252) {
                            uint64_t t253 = GM_LD(uint64_t, ((uint8_t *)&gm_l41));
                            gm_l29 = t253;
                        } else {
                            memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                            goto gm_fdone;
                        }
                        {
                            void * t254 = gm_l0;
                            uint64_t t255 = gm_l29;
                            gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l42, (void *)NULL, cx, NULL, t254, t255);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t256 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t257 = (uint8_t)(t256 == ((uint8_t)3ULL));
                                if (!t257) {
                                    goto gm_lb32;
                                }
                                uint32_t t258 = GM_LD(uint32_t, (((uint8_t *)&gm_l42) + 8));
                                gm_l30 = t258;
                                {
                                    void * t259 = gm_l0;
                                    uint32_t t260 = gm_l30;
                                    gm_tiilmfd16v3fc t261;
                                    gm_f_bare_effect_ref_a5ofmji_sso7d0d((void *)&t261, (void *)NULL, cx, NULL, t259, t260);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t261);
                                    ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                                    goto gm_fdone;
                                }
                            }
gm_lb32:;
                            {
                                uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t263 = (uint8_t)(t262 == ((uint8_t)4ULL));
                                if (!t263) {
                                    goto gm_lb33;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l31), (((uint8_t *)&gm_l42) + 8), 24);
                                }
                                {
                                    gm_tiilmfd16v3fc t264 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l31));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
                                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t264);
                                    ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
                                    goto gm_fdone;
                                }
                            }
gm_lb33:;
                            {
                                uint8_t t265 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t266 = (uint8_t)(t265 == ((uint8_t)12ULL));
                                if (!t266) {
                                    goto gm_lb34;
                                }
                                memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb34:;
                            {
                                void * t267 = gm_l0;
                                void * t268 = gm_l2;
                                gm_tl874t2atnlh3 t269 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t268) + 80));
                                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                gm_tnpifv20irnph t271;
                                GM_ST(gm_b16_8, ((uint8_t *)&t271 + 0), t270);
                                gm_b16_8 t272 = gm_f_format_vilpuor_sso7d0d((void *)NULL, cx, NULL, t271);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                                gm_b0_1 t274 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t267, t269, t273);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb35:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 446, 13);
                        }
gm_lb31:;
                    }
gm_lb30:;
                }
gm_lb29:;
                void * t275 = gm_l0;
                uint64_t t276 = gm_l1;
                void * t277 = gm_l26;
                uint8_t t278 = gm_f_names_error_oet8t6b_sso7d0d((void *)NULL, cx, NULL, t275, t276, t277);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t278) {
                    memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb27;
            }
gm_lb28:;
        }
gm_lb27:;
    }
    {
        void * t279 = gm_l0;
        void * t280 = gm_l2;
        gm_tl874t2atnlh3 t281 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t280) + 80));
        gm_b16_8 t282;
        GM_ST(void *, (uint8_t *)&t282, (void *)(gm_sq5p8t05ccn5h));
        GM_ST(uintptr_t, (uint8_t *)&t282 + 8, (uintptr_t)(23));
        gm_b0_1 t283 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t279, t281, t282);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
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
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_set_o7rc5od(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_resolve_effect_set_o7rc5od F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* terms */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l6; /* e */
    gm_t88rcucg1b7uk gm_l7; /* p */
    uint64_t gm_l8; /* from */
    gm_tnpifv20irnph gm_l9; /* set */
    gm_tiilmfd16v3fc gm_l10; /* r */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_tiilmfd16v3fc gm_l13; /* r */
    GM_STACK_CHECK(&F, 826u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l14;
    gm_teseu4tn5o422 gm_l15;
    gm_tqu3m2l3n8mnc gm_l16;
    gm_trqfvmjtt4sij t18;
    gm_f_list_084fcd6((void *)&t18, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t18;
    gm_b16_8 t19 = gm_l2;
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t25 = gm_l5;
                {
                    {
                        void * t26 = GM_LD(void *, (((uint8_t *)t23) + (uintptr_t)t25 * 8));
                        gm_l6 = t26;
                        {
                            {
                                void * t27 = gm_l0;
                                void * t28 = gm_l6;
                                gm_tkn42u7na3t81 t29 = gm_f_effect_param_named_h2jeoo7(t27, t28);
                                gm_l14 = t29;
                                uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
                                if (!t30) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l14));
                                gm_l7 = t31;
                                void * t32 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t33 = gm_l7;
                                gm_tiilmfd16v3fc t34;
                                gm_f_splice_tj8iedl((void *)&t34, (void *)NULL, cx, NULL, t33);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t35 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t32, &t34);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        gm_l8 = t36;
                        {
                            {
                                void * t37 = gm_l0;
                                uint64_t t38 = gm_l1;
                                void * t39 = gm_l6;
                                gm_f_named_effect_set_s5gn1lr((void *)&gm_l15, (void *)NULL, cx, NULL, t37, t38, t39);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
                                if (!t40) {
                                    goto gm_lb9;
                                }
                                gm_tnpifv20irnph t41 = GM_LD(gm_tnpifv20irnph, ((uint8_t *)&gm_l15));
                                gm_l9 = t41;
                                void * t42 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                                gm_b0_1 t44 = gm_f_extend_74ac4hb((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                {
                                    {
                                        void * t45 = gm_l0;
                                        uint64_t t46 = gm_l1;
                                        void * t47 = gm_l6;
                                        gm_f_resolve_effect_ref_bggirs2((void *)&gm_l16, (void *)NULL, cx, NULL, t45, t46, t47);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l16))[24] != 0);
                                    if (!t48) {
                                        goto gm_lb11;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l16), 24);
                                    }
                                    {
                                        void * t49 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t50 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t49, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l10)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                        }
gm_lb8:;
                        void * t51 = GM_LD(void *, ((uint8_t *)&F.l3));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        uint64_t t53 = gm_l8;
                        uint64_t t54 = (uintptr_t)t53;
                        uint64_t t55 = (uintptr_t)t52;
                        if (t54 > t55 || t55 > (uintptr_t)t52) gm_trap_slice(t54, t55, t52, gm_srcmhupam4se3h5, 337, 18);
                        uint64_t t56 = ((uintptr_t)t52) - (uintptr_t)t53;
                        gm_b16_8 t57;
                        GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t51 + (uintptr_t)t53 * 24)));
                        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
                        gm_l11 = t57;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t58 = gm_l12;
                                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t60 = (t58 < t59);
                                if (!t60) {
                                    goto gm_lb12;
                                }
                                {
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t63 = gm_l12;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l13), (((uint8_t *)t61) + (uintptr_t)t63 * 24), 24);
                                            void * t64 = gm_l0;
                                            void * t65 = (void *)(((uint8_t *)t64) + 8);
                                            uint32_t t66 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                                            gm_b16_8 t67 = gm_f_effect_name_prpp0ip(t65, t66);
                                            gm_b16_8 t68;
                                            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sa902c1tbtg0i));
                                            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(3));
                                            uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                            if (t69) {
                                                void * t70 = gm_l0;
                                                void * t71 = GM_LD(void *, ((uint8_t *)t70));
                                                void * t72 = gm_l6;
                                                gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t72) + 80));
                                                gm_b16_8 t74;
                                                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_srrbkhseht8f5));
                                                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(21));
                                                gm_b0_1 t75 = gm_f_uses_native_inssqlq((void *)NULL, cx, NULL, t71, t73, t74);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 337, 9);
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                uint64_t t76 = gm_l12;
                                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                                gm_l12 = t77;
                            }
                        }
gm_lb12:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 326, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t78 = gm_l5;
            uint64_t t79 = (uint64_t)((uint64_t)t78 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t79;
        }
    }
gm_lb1:;
    gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
    gm_tnpifv20irnph t82 = gm_f_effect_set_vtcpipr((void *)NULL, cx, NULL, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t82;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_set_o7rc5od_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_resolve_effect_set_o7rc5od F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* terms */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l6; /* e */
    gm_t88rcucg1b7uk gm_l7; /* p */
    uint64_t gm_l8; /* from */
    gm_tnpifv20irnph gm_l9; /* set */
    gm_tiilmfd16v3fc gm_l10; /* r */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_tiilmfd16v3fc gm_l13; /* r */
    GM_STACK_CHECK(&F, 826u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l14;
    gm_teseu4tn5o422 gm_l15;
    gm_tqu3m2l3n8mnc gm_l16;
    gm_trqfvmjtt4sij t18;
    gm_f_list_084fcd6_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t18;
    gm_b16_8 t19 = gm_l2;
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t25 = gm_l5;
                {
                    {
                        void * t26 = GM_LD(void *, (((uint8_t *)t23) + (uintptr_t)t25 * 8));
                        gm_l6 = t26;
                        {
                            {
                                void * t27 = gm_l0;
                                void * t28 = gm_l6;
                                gm_tkn42u7na3t81 t29 = gm_f_effect_param_named_h2jeoo7(t27, t28);
                                gm_l14 = t29;
                                uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
                                if (!t30) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l14));
                                gm_l7 = t31;
                                void * t32 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t33 = gm_l7;
                                gm_tiilmfd16v3fc t34;
                                gm_f_splice_tj8iedl_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, t33);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t35 = gm_f_push_d1r4h19_sso7d0d((void *)NULL, cx, NULL, t32, &t34);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        gm_l8 = t36;
                        {
                            {
                                void * t37 = gm_l0;
                                uint64_t t38 = gm_l1;
                                void * t39 = gm_l6;
                                gm_f_named_effect_set_s5gn1lr_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t37, t38, t39);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
                                if (!t40) {
                                    goto gm_lb9;
                                }
                                gm_tnpifv20irnph t41 = GM_LD(gm_tnpifv20irnph, ((uint8_t *)&gm_l15));
                                gm_l9 = t41;
                                void * t42 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                                gm_b0_1 t44 = gm_f_extend_74ac4hb_sso7d0d((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                {
                                    {
                                        void * t45 = gm_l0;
                                        uint64_t t46 = gm_l1;
                                        void * t47 = gm_l6;
                                        gm_f_resolve_effect_ref_bggirs2_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t45, t46, t47);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l16))[24] != 0);
                                    if (!t48) {
                                        goto gm_lb11;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l16), 24);
                                    }
                                    {
                                        void * t49 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t50 = gm_f_push_d1r4h19_sso7d0d((void *)NULL, cx, NULL, t49, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l10)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                        }
gm_lb8:;
                        void * t51 = GM_LD(void *, ((uint8_t *)&F.l3));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        uint64_t t53 = gm_l8;
                        uint64_t t54 = (uintptr_t)t53;
                        uint64_t t55 = (uintptr_t)t52;
                        if (t54 > t55 || t55 > (uintptr_t)t52) gm_trap_slice(t54, t55, t52, gm_srcmhupam4se3h5, 337, 18);
                        uint64_t t56 = ((uintptr_t)t52) - (uintptr_t)t53;
                        gm_b16_8 t57;
                        GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t51 + (uintptr_t)t53 * 24)));
                        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
                        gm_l11 = t57;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t58 = gm_l12;
                                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t60 = (t58 < t59);
                                if (!t60) {
                                    goto gm_lb12;
                                }
                                {
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t63 = gm_l12;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l13), (((uint8_t *)t61) + (uintptr_t)t63 * 24), 24);
                                            void * t64 = gm_l0;
                                            void * t65 = (void *)(((uint8_t *)t64) + 8);
                                            uint32_t t66 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                                            gm_b16_8 t67 = gm_f_effect_name_prpp0ip(t65, t66);
                                            gm_b16_8 t68;
                                            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sa902c1tbtg0i));
                                            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(3));
                                            uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                            if (t69) {
                                                void * t70 = gm_l0;
                                                void * t71 = GM_LD(void *, ((uint8_t *)t70));
                                                void * t72 = gm_l6;
                                                gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t72) + 80));
                                                gm_b16_8 t74;
                                                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_srrbkhseht8f5));
                                                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(21));
                                                gm_b0_1 t75 = gm_f_uses_native_inssqlq_sso7d0d((void *)NULL, cx, NULL, t71, t73, t74);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 337, 9);
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                uint64_t t76 = gm_l12;
                                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                                gm_l12 = t77;
                            }
                        }
gm_lb12:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 326, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t78 = gm_l5;
            uint64_t t79 = (uint64_t)((uint64_t)t78 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t79;
        }
    }
gm_lb1:;
    gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
    gm_tnpifv20irnph t82 = gm_f_effect_set_vtcpipr_sso7d0d((void *)NULL, cx, NULL, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t82;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_resolve_fn_sig_pamuhve(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3, gm_b16_8 a4) {
    struct gm_fr_resolve_fn_sig_pamuhve F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* sig */
    uint8_t gm_l3; /* literal */
    gm_b16_8 gm_l4; /* where_ */
    uint8_t gm_l5; /* ok */
    uint8_t gm_l8; /* seen_default */
    gm_t66j1im9ip128 gm_l9; /* mark */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    void * gm_l13; /* ty_expr */
    gm_t08olq97rscn3 gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l15; /* ty */
    gm_t88rcucg1b7uk gm_l16; /* bad */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    gm_t08olq97rscn3 gm_l19; /* n */
    uint32_t gm_l20; /* pid */
    void * gm_l21; /* ty_expr */
    uint8_t gm_l22; /* is_effects */
    uint8_t gm_l23; /* is_type */
    gm_t08olq97rscn3 gm_l24; /* i */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    gm_t08olq97rscn3 gm_l27; /* n */
    uint32_t gm_l28; /* pid */
    gm_t88rcucg1b7uk gm_l29; /* ty */
    uint8_t gm_l30; /* rest */
    gm_b16_8 gm_l31; /* names */
    uint8_t gm_l32; /* ok_ty */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_t08olq97rscn3 gm_l35; /* n */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* r */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_t88rcucg1b7uk gm_l43; /* ret */
    void * gm_l44; /* r */
    gm_tnpifv20irnph gm_l45; /* effects */
    gm_b16_8 gm_l46; /* list_ */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    GM_STACK_CHECK(&F, 3681u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l50;
    uint8_t gm_l51;
    gm_tkn42u7na3t81 gm_l52;
    uint8_t gm_l53;
    gm_tnnjeerolos0a gm_l54;
    uint8_t gm_l55;
    gm_tlehlk3mrhb8h gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    gm_tgsvmddj3e85e gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    gm_tlehlk3mrhb8h gm_l63;
    {
        gm_l5 = ((uint8_t)1);
        gm_trqfvmjtt4sij t67;
        gm_f_list_af74s0q((void *)&t67, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t67;
        gm_trqfvmjtt4sij t68;
        gm_f_list_go2qg0b((void *)&t68, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t68;
        gm_l8 = ((uint8_t)0);
        void * t69 = gm_l0;
        void * t70 = gm_l0;
        uint32_t t71 = GM_LD(uint32_t, (((uint8_t *)t70) + 2080));
        uint32_t r72; bool o73 = __builtin_add_overflow(t71, ((uint32_t)1ULL), &r72);
        if (o73) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 89, 5);
        uint32_t t74 = r72;
        GM_ST(uint32_t, (((uint8_t *)t69) + 2080), t74);
        void * t75 = gm_l0;
        gm_f_scope_mark_i3b2mvo((void *)&gm_l9, t75);
        void * t76 = gm_l2;
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)t76));
        gm_l10 = t77;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t78 = gm_l11;
                    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t80 = (t78 < t79);
                    if (!t80) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t81 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t83 = gm_l11;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l12), (((uint8_t *)t81) + (uintptr_t)t83 * 56), 56);
                                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 16));
                                            if (t84) {
                                                uint8_t t85 = gm_l3;
                                                uint8_t t86 = (uint8_t)!t85;
                                                if (t86) {
                                                    void * t87 = gm_l0;
                                                    gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t89;
                                                    GM_ST(void *, (uint8_t *)&t89, (void *)(gm_sshv7blujc475));
                                                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(51));
                                                    gm_b0_1 t90 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t87, t88, t89);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                uint8_t t91 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 24)) != 0);
                                                if (t91) {
                                                    void * t92 = GM_LD(void *, (((uint8_t *)&F.l12) + 24));
                                                    gm_l13 = t92;
                                                } else {
                                                    void * t93 = gm_l0;
                                                    gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t95;
                                                    GM_ST(void *, (uint8_t *)&t95, (void *)(gm_sd0ituivocm5s));
                                                    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(55));
                                                    gm_b0_1 t96 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t93, t94, t95);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                void * t97 = gm_l13;
                                                uint8_t t98 = gm_f_is_effects_kind_uutbf9u(t97);
                                                if (t98) {
                                                    gm_l50 = ((uint8_t)1);
                                                } else {
                                                    {
                                                        {
                                                            void * t99 = gm_l13;
                                                            uint8_t t100 = GM_LD(uint8_t, ((((uint8_t *)t99) + 8) + 0));
                                                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)6ULL));
                                                            if (!t101) {
                                                                goto gm_lb7;
                                                            }
                                                            memmove(((uint8_t *)&gm_l14), ((((uint8_t *)t99) + 8) + 8), 32);
                                                            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                                                            gm_b16_8 t103;
                                                            GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s2737i1iq57nf));
                                                            GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(4));
                                                            uint8_t t104 = (gm_eq0iqiubfm7e(((uint8_t *)&t102), ((uint8_t *)&t103)));
                                                            gm_l51 = t104;
                                                            goto gm_lb6;
                                                        }
gm_lb7:;
                                                        gm_l51 = ((uint8_t)0);
                                                    }
gm_lb6:;
                                                    uint8_t t105 = gm_l51;
                                                    gm_l50 = t105;
                                                }
                                                uint8_t t106 = gm_l50;
                                                if (t106) {
                                                    void * t107 = gm_l0;
                                                    gm_tl874t2atnlh3 t108 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t109;
                                                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_sqmomekcvthk1));
                                                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(79));
                                                    gm_b0_1 t110 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t107, t108, t109);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                void * t111 = gm_l0;
                                                uint64_t t112 = gm_l1;
                                                void * t113 = gm_l13;
                                                gm_t88rcucg1b7uk t114 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t111, t112, t113);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l15 = t114;
                                                {
                                                    {
                                                        void * t115 = gm_l0;
                                                        gm_t88rcucg1b7uk t116 = gm_l15;
                                                        gm_tkn42u7na3t81 t117 = gm_f_comptime_type_problem_kslqu0q(t115, GM_CONV(gm_csguankko4lmhd, t116), ((uint8_t)1));
                                                        gm_l52 = t117;
                                                        uint8_t t118 = (uint8_t)((((uint8_t *)&gm_l52))[4] != 0);
                                                        if (!t118) {
                                                            goto gm_lb9;
                                                        }
                                                        gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l52));
                                                        gm_l16 = t119;
                                                        void * t120 = gm_l0;
                                                        void * t121 = gm_l13;
                                                        gm_tl874t2atnlh3 t122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t121) + 80));
                                                        void * t123 = gm_l0;
                                                        gm_t88rcucg1b7uk t124 = gm_l15;
                                                        gm_t88rcucg1b7uk t125 = gm_l16;
                                                        gm_b16_8 t126 = gm_f_comptime_type_message_937p2l2((void *)NULL, cx, NULL, t123, t124, t125);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t127 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t120, t122, t126);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l5 = ((uint8_t)0);
                                                        goto gm_lb3;
                                                    }
gm_lb9:;
                                                }
gm_lb8:;
                                                gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                gm_l17 = t128;
                                                gm_l18 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t129 = gm_l18;
                                                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                        uint8_t t131 = (t129 < t130);
                                                        if (!t131) {
                                                            goto gm_lb10;
                                                        }
                                                        {
                                                            void * t132 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                            uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                            uint64_t t134 = gm_l18;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&gm_l19), (((uint8_t *)t132) + (uintptr_t)t134 * 32), 32);
                                                                    }
                                                                    void * t135 = gm_l0;
                                                                    gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                                                                    gm_t88rcucg1b7uk t137 = gm_l15;
                                                                    gm_tnnjeerolos0a t138;
                                                                    GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                                                                    GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)2ULL));
                                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t138 + 4), t137);
                                                                    uint32_t t139 = gm_f_new_param_7010dt4((void *)NULL, cx, NULL, t135, t136, t138);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l20 = t139;
                                                                    void * t140 = (void *)((uint8_t *)&F.l7);
                                                                    uint32_t t141 = gm_l20;
                                                                    gm_b0_1 t142 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t140, t141);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    {
                                                                        void * t143 = gm_l0;
                                                                        void * t144 = (void *)(((uint8_t *)t143) + 1832);
                                                                        gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                                                                        uint32_t t146 = gm_l20;
                                                                        gm_tommf4j9upomc t147;
                                                                        GM_ST(uint32_t, (uint8_t *)&t147 + 20, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t145);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t147 + 16), t146);
                                                                        gm_b0_1 t148 = gm_f_push_sp4si0f((void *)NULL, cx, NULL, t144, &t147);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        void * t149 = (void *)((uint8_t *)&F.l6);
                                                                        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                                                                        gm_t88rcucg1b7uk t151 = gm_l15;
                                                                        gm_tl874t2atnlh3 t152 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l19) + 16));
                                                                        void * t153 = GM_LD(void *, (((uint8_t *)&F.l12) + 32));
                                                                        uint32_t t154 = gm_l20;
                                                                        gm_t9805qtonbsag t155;
                                                                        GM_ST(uint8_t, (uint8_t *)&t155 + 5, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t155 + 6, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t155), t154);
                                                                        ((uint8_t *)&t155)[4] = 1;
                                                                        gm_t5v0c8ia6a5mo t156;
                                                                        GM_ST(uint8_t, (uint8_t *)&t156 + 49, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t156 + 50, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t156 + 52, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t156 + 0), t150);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t156 + 16), t151);
                                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t156 + 20), t152);
                                                                        GM_ST(void *, ((uint8_t *)&t156 + 32), t153);
                                                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t156 + 40), t155);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t156 + 48), ((uint8_t)0));
                                                                        gm_b0_1 t157 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t149, &t156);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb13;
                                                                }
gm_lb14:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 115, 13);
                                                            }
gm_lb13:;
                                                        }
gm_lb12:;
                                                        uint64_t t158 = gm_l18;
                                                        uint64_t t159 = (uint64_t)((uint64_t)t158 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l18 = t159;
                                                    }
                                                }
gm_lb10:;
                                                goto gm_lb3;
                                            }
                                        }
                                        {
                                            uint8_t t160 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 24)) != 0);
                                            if (t160) {
                                                void * t161 = GM_LD(void *, (((uint8_t *)&F.l12) + 24));
                                                gm_l21 = t161;
                                            } else {
                                                void * t162 = gm_l0;
                                                gm_tl874t2atnlh3 t163 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                gm_b16_8 t164;
                                                GM_ST(void *, (uint8_t *)&t164, (void *)(gm_spfda095eoqse));
                                                GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(33));
                                                gm_b0_1 t165 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t162, t163, t164);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l5 = ((uint8_t)0);
                                                goto gm_lb3;
                                            }
                                            void * t166 = gm_l21;
                                            uint8_t t167 = gm_f_is_effects_kind_uutbf9u(t166);
                                            gm_l22 = t167;
                                            gm_l23 = ((uint8_t)0);
                                            {
                                                {
                                                    void * t168 = gm_l21;
                                                    uint8_t t169 = GM_LD(uint8_t, ((((uint8_t *)t168) + 8) + 0));
                                                    uint8_t t170 = (uint8_t)(t169 == ((uint8_t)6ULL));
                                                    if (!t170) {
                                                        goto gm_lb16;
                                                    }
                                                    memmove(((uint8_t *)&gm_l24), ((((uint8_t *)t168) + 8) + 8), 32);
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                                                    gm_b16_8 t172;
                                                    GM_ST(void *, (uint8_t *)&t172, (void *)(gm_s2737i1iq57nf));
                                                    GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(4));
                                                    uint8_t t173 = (gm_eq0iqiubfm7e(((uint8_t *)&t171), ((uint8_t *)&t172)));
                                                    gm_l23 = t173;
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint8_t t174 = gm_l22;
                                            if (t174) {
                                                gm_l53 = ((uint8_t)1);
                                            } else {
                                                uint8_t t175 = gm_l23;
                                                gm_l53 = t175;
                                            }
                                            uint8_t t176 = gm_l53;
                                            if (t176) {
                                                uint8_t t177 = gm_l3;
                                                uint8_t t178 = (uint8_t)!t177;
                                                if (t178) {
                                                    void * t179 = gm_l0;
                                                    void * t180 = gm_l21;
                                                    gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 80));
                                                    gm_b16_8 t182;
                                                    GM_ST(void *, (uint8_t *)&t182, (void *)(gm_sa7gjgqof9s56));
                                                    GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(43));
                                                    gm_b0_1 t183 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t179, t181, t182);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                gm_l25 = t184;
                                                gm_l26 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t185 = gm_l26;
                                                        uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                        uint8_t t187 = (t185 < t186);
                                                        if (!t187) {
                                                            goto gm_lb17;
                                                        }
                                                        {
                                                            void * t188 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                            uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                            uint64_t t190 = gm_l26;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&gm_l27), (((uint8_t *)t188) + (uintptr_t)t190 * 32), 32);
                                                                    }
                                                                    void * t191 = gm_l0;
                                                                    gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                                    uint8_t t193 = gm_l22;
                                                                    if (t193) {
                                                                        gm_tnnjeerolos0a t194;
                                                                        GM_ST(uint8_t, (uint8_t *)&t194 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t194 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t194 + 4, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)1ULL));
                                                                        gm_l54 = t194;
                                                                    } else {
                                                                        gm_tnnjeerolos0a t195;
                                                                        GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)0ULL));
                                                                        gm_l54 = t195;
                                                                    }
                                                                    gm_tnnjeerolos0a t196 = gm_l54;
                                                                    uint32_t t197 = gm_f_new_param_7010dt4((void *)NULL, cx, NULL, t191, t192, t196);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l28 = t197;
                                                                    void * t198 = (void *)((uint8_t *)&F.l7);
                                                                    uint32_t t199 = gm_l28;
                                                                    gm_b0_1 t200 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t198, t199);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    {
                                                                        void * t201 = gm_l0;
                                                                        void * t202 = (void *)(((uint8_t *)t201) + 1792);
                                                                        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                                        void * t204 = gm_l0;
                                                                        void * t205 = (void *)(((uint8_t *)t204) + 8);
                                                                        uint32_t t206 = gm_l28;
                                                                        gm_t88rcucg1b7uk t207 = gm_f_param_n8kgsdm((void *)NULL, cx, NULL, t205, t206);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tep2drsl9408b t208;
                                                                        GM_ST(uint32_t, (uint8_t *)&t208 + 20, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t208 + 0), t203);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t208 + 16), t207);
                                                                        gm_b0_1 t209 = gm_f_push_hv483nm((void *)NULL, cx, NULL, t202, &t208);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        void * t210 = (void *)((uint8_t *)&F.l6);
                                                                        gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                                        void * t212 = gm_l0;
                                                                        void * t213 = (void *)(((uint8_t *)t212) + 8);
                                                                        gm_t88rcucg1b7uk t214 = gm_f_type_ty_9ph2gbr((void *)NULL, cx, NULL, t213);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tl874t2atnlh3 t215 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                                        uint32_t t216 = gm_l28;
                                                                        gm_t9805qtonbsag t217;
                                                                        GM_ST(uint8_t, (uint8_t *)&t217 + 5, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t217 + 6, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t217), t216);
                                                                        ((uint8_t *)&t217)[4] = 1;
                                                                        gm_t5v0c8ia6a5mo t218;
                                                                        GM_ST(uint8_t, (uint8_t *)&t218 + 49, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t218 + 50, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t218 + 52, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 0), t211);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t218 + 16), t214);
                                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t218 + 20), t215);
                                                                        GM_ST(void *, ((uint8_t *)&t218 + 32), ((void *)0));
                                                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t218 + 40), t217);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t218 + 48), ((uint8_t)0));
                                                                        gm_b0_1 t219 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t210, &t218);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb20;
                                                                }
gm_lb21:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 139, 13);
                                                            }
gm_lb20:;
                                                        }
gm_lb19:;
                                                        uint64_t t220 = gm_l26;
                                                        uint64_t t221 = (uint64_t)((uint64_t)t220 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l26 = t221;
                                                    }
                                                }
gm_lb17:;
                                                goto gm_lb3;
                                            }
                                        }
                                        {
                                            void * t222 = gm_l0;
                                            uint64_t t223 = gm_l1;
                                            void * t224 = gm_l21;
                                            gm_t88rcucg1b7uk t225 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t222, t223, t224);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l29 = t225;
                                            {
                                                {
                                                    uint8_t t226 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 32)) != 0);
                                                    if (t226) {
                                                        goto gm_lb23;
                                                    }
                                                    gm_l55 = ((uint8_t)0);
                                                    goto gm_lb22;
                                                }
gm_lb23:;
                                                {
                                                    gm_l55 = ((uint8_t)1);
                                                    goto gm_lb22;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 148, 12);
                                            }
gm_lb22:;
                                            uint8_t t227 = gm_l55;
                                            if (t227) {
                                                gm_l8 = ((uint8_t)1);
                                            } else {
                                                {
                                                    {
                                                        uint8_t t228 = gm_l8;
                                                        if (!t228) {
                                                            goto gm_lb26;
                                                        }
                                                        uint8_t t229 = gm_l3;
                                                        if (!t229) {
                                                            goto gm_lb26;
                                                        }
                                                        void * t230 = gm_l0;
                                                        gm_tl874t2atnlh3 t231 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                        gm_b16_8 t232;
                                                        GM_ST(void *, (uint8_t *)&t232, (void *)(gm_s0sivi9n1gpid));
                                                        GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(73));
                                                        gm_b0_1 t233 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t230, t231, t232);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb25;
                                                    }
gm_lb26:;
                                                }
gm_lb25:;
                                            }
                                            uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                            uint8_t t235 = ((t234 == ((uint64_t)0ULL)));
                                            if (t235) {
                                                void * t236 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t237;
                                                GM_ST(void *, (uint8_t *)&t237, (void *)(gm_sfdbfrv46lihd));
                                                GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(1));
                                                gm_t88rcucg1b7uk t238 = gm_l29;
                                                gm_tl874t2atnlh3 t239 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                gm_t9805qtonbsag t240;
                                                memset(&t240, 0, sizeof t240);
                                                gm_t5v0c8ia6a5mo t241;
                                                GM_ST(uint8_t, (uint8_t *)&t241 + 49, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t241 + 50, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t241 + 52, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t241 + 0), t237);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t241 + 16), t238);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t241 + 20), t239);
                                                GM_ST(void *, ((uint8_t *)&t241 + 32), ((void *)0));
                                                GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t241 + 40), t240);
                                                GM_ST(uint8_t, ((uint8_t *)&t241 + 48), ((uint8_t)0));
                                                gm_b0_1 t242 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t236, &t241);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            gm_l30 = ((uint8_t)0);
                                            uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 17));
                                            if (t243) {
                                                void * t244 = gm_l0;
                                                void * t245 = (void *)(((uint8_t *)t244) + 8);
                                                gm_t88rcucg1b7uk t246 = gm_l29;
                                                gm_f_kind_jcnt4hm((void *)&gm_l56, t245, GM_CONV(gm_csguankko4lmhd, t246));
                                                {
                                                    {
                                                        uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 0));
                                                        uint8_t t248 = (uint8_t)(t247 == ((uint8_t)12ULL));
                                                        if (!t248) {
                                                            goto gm_lb28;
                                                        }
                                                        gm_b16_8 t249 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l56) + 8) + 16));
                                                        gm_l31 = t249;
                                                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                        uint8_t t251 = ((t250 == ((uint64_t)0ULL)));
                                                        gm_l32 = t251;
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 0));
                                                                uint8_t t253 = (uint8_t)(t252 == ((uint8_t)19ULL));
                                                                if (!t253) {
                                                                    goto gm_lb31;
                                                                }
                                                                goto gm_lb30;
                                                            }
gm_lb31:;
                                                            {
                                                                uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 0));
                                                                uint8_t t255 = (uint8_t)(t254 == ((uint8_t)27ULL));
                                                                if (!t255) {
                                                                    goto gm_lb32;
                                                                }
                                                                goto gm_lb30;
                                                            }
gm_lb32:;
                                                            goto gm_lb29;
                                                        }
gm_lb30:;
                                                        gm_l32 = ((uint8_t)1);
                                                        goto gm_lb27;
                                                    }
gm_lb29:;
                                                    {
                                                        gm_l32 = ((uint8_t)0);
                                                        goto gm_lb27;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 159, 22);
                                                }
gm_lb27:;
                                                uint8_t t256 = gm_l3;
                                                uint8_t t257 = (uint8_t)!t256;
                                                if (t257) {
                                                    void * t258 = gm_l0;
                                                    gm_tl874t2atnlh3 t259 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t260;
                                                    GM_ST(void *, (uint8_t *)&t260, (void *)(gm_sfvsgjcg86bbl));
                                                    GM_ST(uintptr_t, (uint8_t *)&t260 + 8, (uintptr_t)(44));
                                                    gm_b0_1 t261 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t258, t259, t260);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                } else {
                                                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                                    uint8_t t263 = (!(t262 == ((uint64_t)1ULL)));
                                                    if (t263) {
                                                        gm_l58 = ((uint8_t)1);
                                                    } else {
                                                        {
                                                            {
                                                                uint8_t t264 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 32)) != 0);
                                                                if (t264) {
                                                                    goto gm_lb35;
                                                                }
                                                                gm_l59 = ((uint8_t)0);
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            {
                                                                gm_l59 = ((uint8_t)1);
                                                                goto gm_lb34;
                                                            }
gm_lb36:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 167, 47);
                                                        }
gm_lb34:;
                                                        uint8_t t265 = gm_l59;
                                                        gm_l58 = t265;
                                                    }
                                                    uint8_t t266 = gm_l58;
                                                    if (t266) {
                                                        gm_l57 = ((uint8_t)1);
                                                    } else {
                                                        uint8_t t267 = gm_l32;
                                                        uint8_t t268 = (uint8_t)!t267;
                                                        gm_l57 = t268;
                                                    }
                                                    uint8_t t269 = gm_l57;
                                                    if (t269) {
                                                        void * t270 = gm_l0;
                                                        gm_tl874t2atnlh3 t271 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                        gm_b16_8 t272;
                                                        GM_ST(void *, (uint8_t *)&t272, (void *)(gm_s0ad3307s8jmo));
                                                        GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(104));
                                                        gm_b0_1 t273 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t270, t271, t272);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l5 = ((uint8_t)0);
                                                    } else {
                                                        gm_l30 = ((uint8_t)1);
                                                    }
                                                }
                                            }
                                        }
                                        {
                                            gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                            gm_l33 = t274;
                                            gm_l34 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t275 = gm_l34;
                                                    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    uint8_t t277 = (t275 < t276);
                                                    if (!t277) {
                                                        goto gm_lb37;
                                                    }
                                                    {
                                                        void * t278 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                        uint64_t t280 = gm_l34;
                                                        {
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&gm_l35), (((uint8_t *)t278) + (uintptr_t)t280 * 32), 32);
                                                                }
                                                                {
                                                                    void * t281 = (void *)((uint8_t *)&F.l6);
                                                                    gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l35));
                                                                    gm_t88rcucg1b7uk t283 = gm_l29;
                                                                    gm_tl874t2atnlh3 t284 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l35) + 16));
                                                                    void * t285 = GM_LD(void *, (((uint8_t *)&F.l12) + 32));
                                                                    gm_t9805qtonbsag t286;
                                                                    memset(&t286, 0, sizeof t286);
                                                                    uint8_t t287 = gm_l30;
                                                                    gm_t5v0c8ia6a5mo t288;
                                                                    GM_ST(uint8_t, (uint8_t *)&t288 + 49, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&t288 + 50, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&t288 + 52, 0);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t288 + 0), t282);
                                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t288 + 16), t283);
                                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t288 + 20), t284);
                                                                    GM_ST(void *, ((uint8_t *)&t288 + 32), t285);
                                                                    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t288 + 40), t286);
                                                                    GM_ST(uint8_t, ((uint8_t *)&t288 + 48), t287);
                                                                    gm_b0_1 t289 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t281, &t288);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb40;
                                                            }
gm_lb41:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 174, 9);
                                                        }
gm_lb40:;
                                                    }
gm_lb39:;
                                                    uint64_t t290 = gm_l34;
                                                    uint64_t t291 = (uint64_t)((uint64_t)t290 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l34 = t291;
                                                }
                                            }
gm_lb37:;
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 91, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t292 = gm_l11;
                    uint64_t t293 = (uint64_t)((uint64_t)t292 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t293;
                }
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t295 = GM_LD(gm_b16_8, ((uint8_t *)&t294));
        gm_l36 = t295;
        gm_l37 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t296 = gm_l37;
                uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                uint8_t t298 = (t296 < t297);
                if (!t298) {
                    goto gm_lb42;
                }
                {
                    {
                        uint64_t t299 = gm_l37;
                        void * t300 = GM_LD(void *, ((uint8_t *)&gm_l36));
                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                        uint64_t t302 = gm_l37;
                        gm_t5v0c8ia6a5mo t303 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t300) + (uintptr_t)t302 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l60 + 0), t299);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l60 + 8), t303);
                    }
                    {
                        {
                            uint64_t t304 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                            gm_l38 = t304;
                            memmove(((uint8_t *)&F.l39), (((uint8_t *)&gm_l60) + 8), 56);
                            uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 48));
                            uint8_t t306 = (uint8_t)!t305;
                            if (t306) {
                                goto gm_lb44;
                            }
                            void * t307 = GM_LD(void *, ((uint8_t *)&F.l6));
                            uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                            uint64_t t309 = gm_l38;
                            uint64_t r310; bool o311 = __builtin_add_overflow(t309, ((uint64_t)1ULL), &r310);
                            if (o311) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 181, 25);
                            uint64_t t312 = r310;
                            uint64_t t313 = (uintptr_t)t312;
                            uint64_t t314 = (uintptr_t)t308;
                            if (t313 > t314 || t314 > (uintptr_t)t308) gm_trap_slice(t313, t314, t308, gm_srcmhupam4se3h5, 181, 18);
                            uint64_t t315 = ((uintptr_t)t308) - (uintptr_t)t312;
                            gm_b16_8 t316;
                            GM_ST(void *, (uint8_t *)&t316, (void *)(((uint8_t *)t307 + (uintptr_t)t312 * 56)));
                            GM_ST(uintptr_t, (uint8_t *)&t316 + 8, (uintptr_t)(t315));
                            gm_l40 = t316;
                            gm_l41 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t317 = gm_l41;
                                    uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                    uint8_t t319 = (t317 < t318);
                                    if (!t319) {
                                        goto gm_lb47;
                                    }
                                    {
                                        void * t320 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                        uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                        uint64_t t322 = gm_l41;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l42), (((uint8_t *)t320) + (uintptr_t)t322 * 56), 56);
                                                uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&F.l42) + 48));
                                                if (t323) {
                                                    gm_l61 = ((uint8_t)1);
                                                } else {
                                                    void * t324 = (void *)((uint8_t *)&F.l42);
                                                    uint8_t t325 = gm_f_is_site_8sr7vam(t324);
                                                    uint8_t t326 = (uint8_t)!t325;
                                                    gm_l61 = t326;
                                                }
                                                uint8_t t327 = gm_l61;
                                                if (t327) {
                                                    void * t328 = gm_l0;
                                                    gm_tl874t2atnlh3 t329 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l39) + 20));
                                                    gm_b16_8 t330;
                                                    GM_ST(void *, (uint8_t *)&t330, (void *)(gm_svurqcoqldl32));
                                                    GM_ST(uintptr_t, (uint8_t *)&t330 + 8, (uintptr_t)(82));
                                                    gm_b0_1 t331 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t328, t329, t330);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb47;
                                                }
                                                goto gm_lb50;
                                            }
gm_lb51:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 181, 9);
                                        }
gm_lb50:;
                                    }
gm_lb49:;
                                    uint64_t t332 = gm_l41;
                                    uint64_t t333 = (uint64_t)((uint64_t)t332 + (uint64_t)((uint64_t)1ULL));
                                    gm_l41 = t333;
                                }
                            }
gm_lb47:;
                            goto gm_lb42;
                        }
gm_lb46:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 179, 5);
                    }
gm_lb45:;
                }
gm_lb44:;
                uint64_t t334 = gm_l37;
                uint64_t t335 = (uint64_t)((uint64_t)t334 + (uint64_t)((uint64_t)1ULL));
                gm_l37 = t335;
            }
        }
gm_lb42:;
    }
    {
        {
            {
                void * t336 = gm_l2;
                uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)t336) + 16));
                if (!t337) {
                    goto gm_lb53;
                }
                void * t338 = gm_l0;
                uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)t338) + 1664));
                uint8_t t340 = (uint8_t)!t339;
                if (!t340) {
                    goto gm_lb53;
                }
                void * t341 = gm_l0;
                void * t342 = gm_l2;
                gm_tl874t2atnlh3 t343 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t342) + 56));
                gm_b16_8 t344;
                GM_ST(void *, (uint8_t *)&t344, (void *)(gm_sba4cjt08ps1i));
                GM_ST(uintptr_t, (uint8_t *)&t344 + 8, (uintptr_t)(57));
                gm_b0_1 t345 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t341, t343, t344);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = ((uint8_t)0);
                goto gm_lb52;
            }
gm_lb53:;
        }
gm_lb52:;
        void * t346 = gm_l0;
        void * t347 = (void *)(((uint8_t *)t346) + 8);
        gm_t88rcucg1b7uk t348 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t347);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l43 = t348;
        {
            {
                void * t349 = gm_l2;
                uint8_t t350 = (uint8_t)(GM_LD(void *, (((uint8_t *)t349) + 24)) != 0);
                if (!t350) {
                    goto gm_lb55;
                }
                void * t351 = GM_LD(void *, (((uint8_t *)t349) + 24));
                gm_l44 = t351;
                void * t352 = gm_l0;
                uint64_t t353 = gm_l1;
                void * t354 = gm_l44;
                gm_t88rcucg1b7uk t355 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t352, t353, t354);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l43 = t355;
                void * t356 = gm_l0;
                void * t357 = (void *)(((uint8_t *)t356) + 8);
                gm_t88rcucg1b7uk t358 = gm_l43;
                gm_f_kind_jcnt4hm((void *)&gm_l63, t357, GM_CONV(gm_csguankko4lmhd, t358));
                {
                    {
                        uint8_t t359 = GM_LD(uint8_t, (((uint8_t *)&gm_l63) + 0));
                        uint8_t t360 = (uint8_t)(t359 == ((uint8_t)15ULL));
                        if (!t360) {
                            goto gm_lb57;
                        }
                        gm_l62 = ((uint8_t)1);
                        goto gm_lb56;
                    }
gm_lb57:;
                    {
                        gm_l62 = ((uint8_t)0);
                        goto gm_lb56;
                    }
gm_lb58:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 197, 12);
                }
gm_lb56:;
                uint8_t t361 = gm_l62;
                if (t361) {
                    void * t362 = gm_l0;
                    void * t363 = gm_l44;
                    gm_tl874t2atnlh3 t364 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t363) + 80));
                    gm_b16_8 t365;
                    GM_ST(void *, (uint8_t *)&t365, (void *)(gm_sdsd71bjtv81c));
                    GM_ST(uintptr_t, (uint8_t *)&t365 + 8, (uintptr_t)(97));
                    gm_b0_1 t366 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t362, t364, t365);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb54;
            }
gm_lb55:;
        }
gm_lb54:;
        gm_tnpifv20irnph t367 = gm_f_empty_effects_r0iv3pv();
        gm_l45 = t367;
        {
            {
                void * t368 = gm_l2;
                uint8_t t369 = (uint8_t)(((((uint8_t *)t368) + 32))[16] != 0);
                if (!t369) {
                    goto gm_lb60;
                }
                gm_b16_8 t370 = GM_LD(gm_b16_8, (((uint8_t *)t368) + 32));
                gm_l46 = t370;
                void * t371 = gm_l0;
                uint64_t t372 = gm_l1;
                gm_b16_8 t373 = gm_l46;
                gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&t373));
                gm_tnpifv20irnph t375 = gm_f_resolve_effect_list_uhjlh6o((void *)NULL, cx, NULL, t371, t372, t374);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l45 = t375;
                goto gm_lb59;
            }
gm_lb60:;
        }
gm_lb59:;
    }
    {
        gm_b16_8 t376 = gm_l4;
        gm_l47 = t376;
        gm_l48 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t377 = gm_l48;
                uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                uint8_t t379 = (t377 < t378);
                if (!t379) {
                    goto gm_lb61;
                }
                {
                    void * t380 = GM_LD(void *, ((uint8_t *)&gm_l47));
                    uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                    uint64_t t382 = gm_l48;
                    {
                        {
                            memmove(((uint8_t *)&F.l49), (((uint8_t *)t380) + (uintptr_t)t382 * 56), 56);
                            void * t383 = gm_l0;
                            uint64_t t384 = gm_l1;
                            void * t385 = (void *)((uint8_t *)&F.l49);
                            gm_b0_1 t386 = gm_f_declare_constraint_s1juggf((void *)NULL, cx, NULL, t383, t384, t385);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 203, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t387 = gm_l48;
                uint64_t t388 = (uint64_t)((uint64_t)t387 + (uint64_t)((uint64_t)1ULL));
                gm_l48 = t388;
            }
        }
gm_lb61:;
        void * t389 = gm_l0;
        gm_b0_1 t390 = gm_f_end_constraint_defer_52jt3m9((void *)NULL, cx, NULL, t389);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t391 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
        uint8_t t392 = (t391 > ((uint64_t)0ULL));
        if (t392) {
            void * t393 = gm_l0;
            void * t394 = gm_l2;
            gm_tl874t2atnlh3 t395 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t394) + 56));
            gm_b16_8 t396 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l45));
            gm_b0_1 t397 = gm_f_check_distinct_d4svq2h((void *)NULL, cx, NULL, t393, t395, t396);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t398 = gm_l0;
        gm_f_restore_scope_edqq1v8(t398, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l9)));
        uint8_t t399 = gm_l5;
        uint8_t t400 = (uint8_t)!t399;
        if (t400) {
            memset(&(*(gm_te9r4j5mqom5p *)gm_out), 0, sizeof (*(gm_te9r4j5mqom5p *)gm_out));
            goto gm_fdone;
        }
        gm_b16_8 t401;
        GM_ST(void *, (uint8_t *)&t401, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t401 + 8, (uintptr_t)(0));
        void * t402 = gm_l2;
        gm_tl874t2atnlh3 t403 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t402) + 56));
        uint64_t t404 = gm_l1;
        gm_b16_8 t405 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_t88rcucg1b7uk t406 = gm_l43;
        gm_tnpifv20irnph t407 = gm_l45;
        gm_b16_8 t408 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_tqu3m2l3n8mnc t409;
        memset(&t409, 0, sizeof t409);
        gm_t9805qtonbsag t410;
        memset(&t410, 0, sizeof t410);
        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
        gm_b16_8 t412 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
        gm_tl3kk5hlfr2df t414;
        GM_ST(uint32_t, (uint8_t *)&t414 + 28, 0);
        GM_ST(uint32_t, (uint8_t *)&t414 + 60, 0);
        GM_ST(uint8_t, (uint8_t *)&t414 + 129, 0);
        GM_ST(uint16_t, (uint8_t *)&t414 + 130, 0);
        GM_ST(uint32_t, (uint8_t *)&t414 + 140, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 0), t401);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t414 + 16), t403);
        GM_ST(uint64_t, ((uint8_t *)&t414 + 32), t404);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 40), t405);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t414 + 56), t406);
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t414 + 64), t407);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 80), t408);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t414 + 96), t409);
        GM_ST(uint8_t, ((uint8_t *)&t414 + 128), ((uint8_t)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t414 + 132), t410);
        GM_ST(uint64_t, ((uint8_t *)&t414 + 144), ((uint64_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 152), t411);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 168), t412);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 184), t413);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out) + 201, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out) + 202, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out) + 204, 0);
        GM_ST(gm_tl3kk5hlfr2df, ((uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out)), t414);
        ((uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out))[200] = 1;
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
__attribute__((aligned(4))) void gm_f_resolve_fn_sig_pamuhve_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3, gm_b16_8 a4) {
    struct gm_fr_resolve_fn_sig_pamuhve F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* sig */
    uint8_t gm_l3; /* literal */
    gm_b16_8 gm_l4; /* where_ */
    uint8_t gm_l5; /* ok */
    uint8_t gm_l8; /* seen_default */
    gm_t66j1im9ip128 gm_l9; /* mark */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    void * gm_l13; /* ty_expr */
    gm_t08olq97rscn3 gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l15; /* ty */
    gm_t88rcucg1b7uk gm_l16; /* bad */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    gm_t08olq97rscn3 gm_l19; /* n */
    uint32_t gm_l20; /* pid */
    void * gm_l21; /* ty_expr */
    uint8_t gm_l22; /* is_effects */
    uint8_t gm_l23; /* is_type */
    gm_t08olq97rscn3 gm_l24; /* i */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    gm_t08olq97rscn3 gm_l27; /* n */
    uint32_t gm_l28; /* pid */
    gm_t88rcucg1b7uk gm_l29; /* ty */
    uint8_t gm_l30; /* rest */
    gm_b16_8 gm_l31; /* names */
    uint8_t gm_l32; /* ok_ty */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_t08olq97rscn3 gm_l35; /* n */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* r */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_t88rcucg1b7uk gm_l43; /* ret */
    void * gm_l44; /* r */
    gm_tnpifv20irnph gm_l45; /* effects */
    gm_b16_8 gm_l46; /* list_ */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    GM_STACK_CHECK(&F, 3681u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l50;
    uint8_t gm_l51;
    gm_tkn42u7na3t81 gm_l52;
    uint8_t gm_l53;
    gm_tnnjeerolos0a gm_l54;
    uint8_t gm_l55;
    gm_tlehlk3mrhb8h gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    gm_tgsvmddj3e85e gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    gm_tlehlk3mrhb8h gm_l63;
    {
        gm_l5 = ((uint8_t)1);
        gm_trqfvmjtt4sij t67;
        gm_f_list_af74s0q_sso7d0d((void *)&t67, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t67;
        gm_trqfvmjtt4sij t68;
        gm_f_list_go2qg0b_sso7d0d((void *)&t68, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t68;
        gm_l8 = ((uint8_t)0);
        void * t69 = gm_l0;
        void * t70 = gm_l0;
        uint32_t t71 = GM_LD(uint32_t, (((uint8_t *)t70) + 2080));
        uint32_t r72; bool o73 = __builtin_add_overflow(t71, ((uint32_t)1ULL), &r72);
        if (o73) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 89, 5);
        uint32_t t74 = r72;
        GM_ST(uint32_t, (((uint8_t *)t69) + 2080), t74);
        void * t75 = gm_l0;
        gm_f_scope_mark_i3b2mvo((void *)&gm_l9, t75);
        void * t76 = gm_l2;
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)t76));
        gm_l10 = t77;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t78 = gm_l11;
                    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t80 = (t78 < t79);
                    if (!t80) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t81 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t83 = gm_l11;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l12), (((uint8_t *)t81) + (uintptr_t)t83 * 56), 56);
                                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 16));
                                            if (t84) {
                                                uint8_t t85 = gm_l3;
                                                uint8_t t86 = (uint8_t)!t85;
                                                if (t86) {
                                                    void * t87 = gm_l0;
                                                    gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t89;
                                                    GM_ST(void *, (uint8_t *)&t89, (void *)(gm_sshv7blujc475));
                                                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(51));
                                                    gm_b0_1 t90 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t87, t88, t89);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                uint8_t t91 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 24)) != 0);
                                                if (t91) {
                                                    void * t92 = GM_LD(void *, (((uint8_t *)&F.l12) + 24));
                                                    gm_l13 = t92;
                                                } else {
                                                    void * t93 = gm_l0;
                                                    gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t95;
                                                    GM_ST(void *, (uint8_t *)&t95, (void *)(gm_sd0ituivocm5s));
                                                    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(55));
                                                    gm_b0_1 t96 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t93, t94, t95);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                void * t97 = gm_l13;
                                                uint8_t t98 = gm_f_is_effects_kind_uutbf9u(t97);
                                                if (t98) {
                                                    gm_l50 = ((uint8_t)1);
                                                } else {
                                                    {
                                                        {
                                                            void * t99 = gm_l13;
                                                            uint8_t t100 = GM_LD(uint8_t, ((((uint8_t *)t99) + 8) + 0));
                                                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)6ULL));
                                                            if (!t101) {
                                                                goto gm_lb7;
                                                            }
                                                            memmove(((uint8_t *)&gm_l14), ((((uint8_t *)t99) + 8) + 8), 32);
                                                            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                                                            gm_b16_8 t103;
                                                            GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s2737i1iq57nf));
                                                            GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(4));
                                                            uint8_t t104 = (gm_eq0iqiubfm7e(((uint8_t *)&t102), ((uint8_t *)&t103)));
                                                            gm_l51 = t104;
                                                            goto gm_lb6;
                                                        }
gm_lb7:;
                                                        gm_l51 = ((uint8_t)0);
                                                    }
gm_lb6:;
                                                    uint8_t t105 = gm_l51;
                                                    gm_l50 = t105;
                                                }
                                                uint8_t t106 = gm_l50;
                                                if (t106) {
                                                    void * t107 = gm_l0;
                                                    gm_tl874t2atnlh3 t108 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t109;
                                                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_sqmomekcvthk1));
                                                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(79));
                                                    gm_b0_1 t110 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t107, t108, t109);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                void * t111 = gm_l0;
                                                uint64_t t112 = gm_l1;
                                                void * t113 = gm_l13;
                                                gm_t88rcucg1b7uk t114 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t111, t112, t113);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l15 = t114;
                                                {
                                                    {
                                                        void * t115 = gm_l0;
                                                        gm_t88rcucg1b7uk t116 = gm_l15;
                                                        gm_tkn42u7na3t81 t117 = gm_f_comptime_type_problem_kslqu0q(t115, GM_CONV(gm_csguankko4lmhd, t116), ((uint8_t)1));
                                                        gm_l52 = t117;
                                                        uint8_t t118 = (uint8_t)((((uint8_t *)&gm_l52))[4] != 0);
                                                        if (!t118) {
                                                            goto gm_lb9;
                                                        }
                                                        gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l52));
                                                        gm_l16 = t119;
                                                        void * t120 = gm_l0;
                                                        void * t121 = gm_l13;
                                                        gm_tl874t2atnlh3 t122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t121) + 80));
                                                        void * t123 = gm_l0;
                                                        gm_t88rcucg1b7uk t124 = gm_l15;
                                                        gm_t88rcucg1b7uk t125 = gm_l16;
                                                        gm_b16_8 t126 = gm_f_comptime_type_message_937p2l2_sso7d0d((void *)NULL, cx, NULL, t123, t124, t125);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t127 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t120, t122, t126);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l5 = ((uint8_t)0);
                                                        goto gm_lb3;
                                                    }
gm_lb9:;
                                                }
gm_lb8:;
                                                gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                gm_l17 = t128;
                                                gm_l18 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t129 = gm_l18;
                                                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                        uint8_t t131 = (t129 < t130);
                                                        if (!t131) {
                                                            goto gm_lb10;
                                                        }
                                                        {
                                                            void * t132 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                            uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                            uint64_t t134 = gm_l18;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&gm_l19), (((uint8_t *)t132) + (uintptr_t)t134 * 32), 32);
                                                                    }
                                                                    void * t135 = gm_l0;
                                                                    gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                                                                    gm_t88rcucg1b7uk t137 = gm_l15;
                                                                    gm_tnnjeerolos0a t138;
                                                                    GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                                                                    GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)2ULL));
                                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t138 + 4), t137);
                                                                    uint32_t t139 = gm_f_new_param_7010dt4_sso7d0d((void *)NULL, cx, NULL, t135, t136, t138);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l20 = t139;
                                                                    void * t140 = (void *)((uint8_t *)&F.l7);
                                                                    uint32_t t141 = gm_l20;
                                                                    gm_b0_1 t142 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t140, t141);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    {
                                                                        void * t143 = gm_l0;
                                                                        void * t144 = (void *)(((uint8_t *)t143) + 1832);
                                                                        gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                                                                        uint32_t t146 = gm_l20;
                                                                        gm_tommf4j9upomc t147;
                                                                        GM_ST(uint32_t, (uint8_t *)&t147 + 20, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t145);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t147 + 16), t146);
                                                                        gm_b0_1 t148 = gm_f_push_sp4si0f_sso7d0d((void *)NULL, cx, NULL, t144, &t147);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        void * t149 = (void *)((uint8_t *)&F.l6);
                                                                        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                                                                        gm_t88rcucg1b7uk t151 = gm_l15;
                                                                        gm_tl874t2atnlh3 t152 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l19) + 16));
                                                                        void * t153 = GM_LD(void *, (((uint8_t *)&F.l12) + 32));
                                                                        uint32_t t154 = gm_l20;
                                                                        gm_t9805qtonbsag t155;
                                                                        GM_ST(uint8_t, (uint8_t *)&t155 + 5, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t155 + 6, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t155), t154);
                                                                        ((uint8_t *)&t155)[4] = 1;
                                                                        gm_t5v0c8ia6a5mo t156;
                                                                        GM_ST(uint8_t, (uint8_t *)&t156 + 49, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t156 + 50, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t156 + 52, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t156 + 0), t150);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t156 + 16), t151);
                                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t156 + 20), t152);
                                                                        GM_ST(void *, ((uint8_t *)&t156 + 32), t153);
                                                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t156 + 40), t155);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t156 + 48), ((uint8_t)0));
                                                                        gm_b0_1 t157 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t149, &t156);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb13;
                                                                }
gm_lb14:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 115, 13);
                                                            }
gm_lb13:;
                                                        }
gm_lb12:;
                                                        uint64_t t158 = gm_l18;
                                                        uint64_t t159 = (uint64_t)((uint64_t)t158 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l18 = t159;
                                                    }
                                                }
gm_lb10:;
                                                goto gm_lb3;
                                            }
                                        }
                                        {
                                            uint8_t t160 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 24)) != 0);
                                            if (t160) {
                                                void * t161 = GM_LD(void *, (((uint8_t *)&F.l12) + 24));
                                                gm_l21 = t161;
                                            } else {
                                                void * t162 = gm_l0;
                                                gm_tl874t2atnlh3 t163 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                gm_b16_8 t164;
                                                GM_ST(void *, (uint8_t *)&t164, (void *)(gm_spfda095eoqse));
                                                GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(33));
                                                gm_b0_1 t165 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t162, t163, t164);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l5 = ((uint8_t)0);
                                                goto gm_lb3;
                                            }
                                            void * t166 = gm_l21;
                                            uint8_t t167 = gm_f_is_effects_kind_uutbf9u(t166);
                                            gm_l22 = t167;
                                            gm_l23 = ((uint8_t)0);
                                            {
                                                {
                                                    void * t168 = gm_l21;
                                                    uint8_t t169 = GM_LD(uint8_t, ((((uint8_t *)t168) + 8) + 0));
                                                    uint8_t t170 = (uint8_t)(t169 == ((uint8_t)6ULL));
                                                    if (!t170) {
                                                        goto gm_lb16;
                                                    }
                                                    memmove(((uint8_t *)&gm_l24), ((((uint8_t *)t168) + 8) + 8), 32);
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                                                    gm_b16_8 t172;
                                                    GM_ST(void *, (uint8_t *)&t172, (void *)(gm_s2737i1iq57nf));
                                                    GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(4));
                                                    uint8_t t173 = (gm_eq0iqiubfm7e(((uint8_t *)&t171), ((uint8_t *)&t172)));
                                                    gm_l23 = t173;
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint8_t t174 = gm_l22;
                                            if (t174) {
                                                gm_l53 = ((uint8_t)1);
                                            } else {
                                                uint8_t t175 = gm_l23;
                                                gm_l53 = t175;
                                            }
                                            uint8_t t176 = gm_l53;
                                            if (t176) {
                                                uint8_t t177 = gm_l3;
                                                uint8_t t178 = (uint8_t)!t177;
                                                if (t178) {
                                                    void * t179 = gm_l0;
                                                    void * t180 = gm_l21;
                                                    gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 80));
                                                    gm_b16_8 t182;
                                                    GM_ST(void *, (uint8_t *)&t182, (void *)(gm_sa7gjgqof9s56));
                                                    GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(43));
                                                    gm_b0_1 t183 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t179, t181, t182);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb3;
                                                }
                                                gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                gm_l25 = t184;
                                                gm_l26 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t185 = gm_l26;
                                                        uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                        uint8_t t187 = (t185 < t186);
                                                        if (!t187) {
                                                            goto gm_lb17;
                                                        }
                                                        {
                                                            void * t188 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                            uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                            uint64_t t190 = gm_l26;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&gm_l27), (((uint8_t *)t188) + (uintptr_t)t190 * 32), 32);
                                                                    }
                                                                    void * t191 = gm_l0;
                                                                    gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                                    uint8_t t193 = gm_l22;
                                                                    if (t193) {
                                                                        gm_tnnjeerolos0a t194;
                                                                        GM_ST(uint8_t, (uint8_t *)&t194 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t194 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t194 + 4, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)1ULL));
                                                                        gm_l54 = t194;
                                                                    } else {
                                                                        gm_tnnjeerolos0a t195;
                                                                        GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)0ULL));
                                                                        gm_l54 = t195;
                                                                    }
                                                                    gm_tnnjeerolos0a t196 = gm_l54;
                                                                    uint32_t t197 = gm_f_new_param_7010dt4_sso7d0d((void *)NULL, cx, NULL, t191, t192, t196);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l28 = t197;
                                                                    void * t198 = (void *)((uint8_t *)&F.l7);
                                                                    uint32_t t199 = gm_l28;
                                                                    gm_b0_1 t200 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t198, t199);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    {
                                                                        void * t201 = gm_l0;
                                                                        void * t202 = (void *)(((uint8_t *)t201) + 1792);
                                                                        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                                        void * t204 = gm_l0;
                                                                        void * t205 = (void *)(((uint8_t *)t204) + 8);
                                                                        uint32_t t206 = gm_l28;
                                                                        gm_t88rcucg1b7uk t207 = gm_f_param_n8kgsdm_sso7d0d((void *)NULL, cx, NULL, t205, t206);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tep2drsl9408b t208;
                                                                        GM_ST(uint32_t, (uint8_t *)&t208 + 20, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t208 + 0), t203);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t208 + 16), t207);
                                                                        gm_b0_1 t209 = gm_f_push_hv483nm_sso7d0d((void *)NULL, cx, NULL, t202, &t208);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        void * t210 = (void *)((uint8_t *)&F.l6);
                                                                        gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                                        void * t212 = gm_l0;
                                                                        void * t213 = (void *)(((uint8_t *)t212) + 8);
                                                                        gm_t88rcucg1b7uk t214 = gm_f_type_ty_9ph2gbr_sso7d0d((void *)NULL, cx, NULL, t213);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tl874t2atnlh3 t215 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                                        uint32_t t216 = gm_l28;
                                                                        gm_t9805qtonbsag t217;
                                                                        GM_ST(uint8_t, (uint8_t *)&t217 + 5, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t217 + 6, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t217), t216);
                                                                        ((uint8_t *)&t217)[4] = 1;
                                                                        gm_t5v0c8ia6a5mo t218;
                                                                        GM_ST(uint8_t, (uint8_t *)&t218 + 49, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t218 + 50, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t218 + 52, 0);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 0), t211);
                                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t218 + 16), t214);
                                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t218 + 20), t215);
                                                                        GM_ST(void *, ((uint8_t *)&t218 + 32), ((void *)0));
                                                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t218 + 40), t217);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t218 + 48), ((uint8_t)0));
                                                                        gm_b0_1 t219 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t210, &t218);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb20;
                                                                }
gm_lb21:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 139, 13);
                                                            }
gm_lb20:;
                                                        }
gm_lb19:;
                                                        uint64_t t220 = gm_l26;
                                                        uint64_t t221 = (uint64_t)((uint64_t)t220 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l26 = t221;
                                                    }
                                                }
gm_lb17:;
                                                goto gm_lb3;
                                            }
                                        }
                                        {
                                            void * t222 = gm_l0;
                                            uint64_t t223 = gm_l1;
                                            void * t224 = gm_l21;
                                            gm_t88rcucg1b7uk t225 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t222, t223, t224);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l29 = t225;
                                            {
                                                {
                                                    uint8_t t226 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 32)) != 0);
                                                    if (t226) {
                                                        goto gm_lb23;
                                                    }
                                                    gm_l55 = ((uint8_t)0);
                                                    goto gm_lb22;
                                                }
gm_lb23:;
                                                {
                                                    gm_l55 = ((uint8_t)1);
                                                    goto gm_lb22;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 148, 12);
                                            }
gm_lb22:;
                                            uint8_t t227 = gm_l55;
                                            if (t227) {
                                                gm_l8 = ((uint8_t)1);
                                            } else {
                                                {
                                                    {
                                                        uint8_t t228 = gm_l8;
                                                        if (!t228) {
                                                            goto gm_lb26;
                                                        }
                                                        uint8_t t229 = gm_l3;
                                                        if (!t229) {
                                                            goto gm_lb26;
                                                        }
                                                        void * t230 = gm_l0;
                                                        gm_tl874t2atnlh3 t231 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                        gm_b16_8 t232;
                                                        GM_ST(void *, (uint8_t *)&t232, (void *)(gm_s0sivi9n1gpid));
                                                        GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(73));
                                                        gm_b0_1 t233 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t230, t231, t232);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb25;
                                                    }
gm_lb26:;
                                                }
gm_lb25:;
                                            }
                                            uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                            uint8_t t235 = ((t234 == ((uint64_t)0ULL)));
                                            if (t235) {
                                                void * t236 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t237;
                                                GM_ST(void *, (uint8_t *)&t237, (void *)(gm_sfdbfrv46lihd));
                                                GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(1));
                                                gm_t88rcucg1b7uk t238 = gm_l29;
                                                gm_tl874t2atnlh3 t239 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                gm_t9805qtonbsag t240;
                                                memset(&t240, 0, sizeof t240);
                                                gm_t5v0c8ia6a5mo t241;
                                                GM_ST(uint8_t, (uint8_t *)&t241 + 49, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t241 + 50, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t241 + 52, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t241 + 0), t237);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t241 + 16), t238);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t241 + 20), t239);
                                                GM_ST(void *, ((uint8_t *)&t241 + 32), ((void *)0));
                                                GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t241 + 40), t240);
                                                GM_ST(uint8_t, ((uint8_t *)&t241 + 48), ((uint8_t)0));
                                                gm_b0_1 t242 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t236, &t241);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            gm_l30 = ((uint8_t)0);
                                            uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 17));
                                            if (t243) {
                                                void * t244 = gm_l0;
                                                void * t245 = (void *)(((uint8_t *)t244) + 8);
                                                gm_t88rcucg1b7uk t246 = gm_l29;
                                                gm_f_kind_jcnt4hm((void *)&gm_l56, t245, GM_CONV(gm_csguankko4lmhd, t246));
                                                {
                                                    {
                                                        uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 0));
                                                        uint8_t t248 = (uint8_t)(t247 == ((uint8_t)12ULL));
                                                        if (!t248) {
                                                            goto gm_lb28;
                                                        }
                                                        gm_b16_8 t249 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l56) + 8) + 16));
                                                        gm_l31 = t249;
                                                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                        uint8_t t251 = ((t250 == ((uint64_t)0ULL)));
                                                        gm_l32 = t251;
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 0));
                                                                uint8_t t253 = (uint8_t)(t252 == ((uint8_t)19ULL));
                                                                if (!t253) {
                                                                    goto gm_lb31;
                                                                }
                                                                goto gm_lb30;
                                                            }
gm_lb31:;
                                                            {
                                                                uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 0));
                                                                uint8_t t255 = (uint8_t)(t254 == ((uint8_t)27ULL));
                                                                if (!t255) {
                                                                    goto gm_lb32;
                                                                }
                                                                goto gm_lb30;
                                                            }
gm_lb32:;
                                                            goto gm_lb29;
                                                        }
gm_lb30:;
                                                        gm_l32 = ((uint8_t)1);
                                                        goto gm_lb27;
                                                    }
gm_lb29:;
                                                    {
                                                        gm_l32 = ((uint8_t)0);
                                                        goto gm_lb27;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 159, 22);
                                                }
gm_lb27:;
                                                uint8_t t256 = gm_l3;
                                                uint8_t t257 = (uint8_t)!t256;
                                                if (t257) {
                                                    void * t258 = gm_l0;
                                                    gm_tl874t2atnlh3 t259 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                    gm_b16_8 t260;
                                                    GM_ST(void *, (uint8_t *)&t260, (void *)(gm_sfvsgjcg86bbl));
                                                    GM_ST(uintptr_t, (uint8_t *)&t260 + 8, (uintptr_t)(44));
                                                    gm_b0_1 t261 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t258, t259, t260);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                } else {
                                                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                                    uint8_t t263 = (!(t262 == ((uint64_t)1ULL)));
                                                    if (t263) {
                                                        gm_l58 = ((uint8_t)1);
                                                    } else {
                                                        {
                                                            {
                                                                uint8_t t264 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l12) + 32)) != 0);
                                                                if (t264) {
                                                                    goto gm_lb35;
                                                                }
                                                                gm_l59 = ((uint8_t)0);
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            {
                                                                gm_l59 = ((uint8_t)1);
                                                                goto gm_lb34;
                                                            }
gm_lb36:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 167, 47);
                                                        }
gm_lb34:;
                                                        uint8_t t265 = gm_l59;
                                                        gm_l58 = t265;
                                                    }
                                                    uint8_t t266 = gm_l58;
                                                    if (t266) {
                                                        gm_l57 = ((uint8_t)1);
                                                    } else {
                                                        uint8_t t267 = gm_l32;
                                                        uint8_t t268 = (uint8_t)!t267;
                                                        gm_l57 = t268;
                                                    }
                                                    uint8_t t269 = gm_l57;
                                                    if (t269) {
                                                        void * t270 = gm_l0;
                                                        gm_tl874t2atnlh3 t271 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 40));
                                                        gm_b16_8 t272;
                                                        GM_ST(void *, (uint8_t *)&t272, (void *)(gm_s0ad3307s8jmo));
                                                        GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(104));
                                                        gm_b0_1 t273 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t270, t271, t272);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l5 = ((uint8_t)0);
                                                    } else {
                                                        gm_l30 = ((uint8_t)1);
                                                    }
                                                }
                                            }
                                        }
                                        {
                                            gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                            gm_l33 = t274;
                                            gm_l34 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t275 = gm_l34;
                                                    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    uint8_t t277 = (t275 < t276);
                                                    if (!t277) {
                                                        goto gm_lb37;
                                                    }
                                                    {
                                                        void * t278 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                        uint64_t t280 = gm_l34;
                                                        {
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&gm_l35), (((uint8_t *)t278) + (uintptr_t)t280 * 32), 32);
                                                                }
                                                                {
                                                                    void * t281 = (void *)((uint8_t *)&F.l6);
                                                                    gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l35));
                                                                    gm_t88rcucg1b7uk t283 = gm_l29;
                                                                    gm_tl874t2atnlh3 t284 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l35) + 16));
                                                                    void * t285 = GM_LD(void *, (((uint8_t *)&F.l12) + 32));
                                                                    gm_t9805qtonbsag t286;
                                                                    memset(&t286, 0, sizeof t286);
                                                                    uint8_t t287 = gm_l30;
                                                                    gm_t5v0c8ia6a5mo t288;
                                                                    GM_ST(uint8_t, (uint8_t *)&t288 + 49, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&t288 + 50, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&t288 + 52, 0);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t288 + 0), t282);
                                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t288 + 16), t283);
                                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t288 + 20), t284);
                                                                    GM_ST(void *, ((uint8_t *)&t288 + 32), t285);
                                                                    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t288 + 40), t286);
                                                                    GM_ST(uint8_t, ((uint8_t *)&t288 + 48), t287);
                                                                    gm_b0_1 t289 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t281, &t288);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb40;
                                                            }
gm_lb41:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 174, 9);
                                                        }
gm_lb40:;
                                                    }
gm_lb39:;
                                                    uint64_t t290 = gm_l34;
                                                    uint64_t t291 = (uint64_t)((uint64_t)t290 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l34 = t291;
                                                }
                                            }
gm_lb37:;
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 91, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t292 = gm_l11;
                    uint64_t t293 = (uint64_t)((uint64_t)t292 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t293;
                }
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t295 = GM_LD(gm_b16_8, ((uint8_t *)&t294));
        gm_l36 = t295;
        gm_l37 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t296 = gm_l37;
                uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                uint8_t t298 = (t296 < t297);
                if (!t298) {
                    goto gm_lb42;
                }
                {
                    {
                        uint64_t t299 = gm_l37;
                        void * t300 = GM_LD(void *, ((uint8_t *)&gm_l36));
                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                        uint64_t t302 = gm_l37;
                        gm_t5v0c8ia6a5mo t303 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t300) + (uintptr_t)t302 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l60 + 0), t299);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l60 + 8), t303);
                    }
                    {
                        {
                            uint64_t t304 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                            gm_l38 = t304;
                            memmove(((uint8_t *)&F.l39), (((uint8_t *)&gm_l60) + 8), 56);
                            uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 48));
                            uint8_t t306 = (uint8_t)!t305;
                            if (t306) {
                                goto gm_lb44;
                            }
                            void * t307 = GM_LD(void *, ((uint8_t *)&F.l6));
                            uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                            uint64_t t309 = gm_l38;
                            uint64_t r310; bool o311 = __builtin_add_overflow(t309, ((uint64_t)1ULL), &r310);
                            if (o311) gm_trap("integer overflow in `+`", gm_srcmhupam4se3h5, 181, 25);
                            uint64_t t312 = r310;
                            uint64_t t313 = (uintptr_t)t312;
                            uint64_t t314 = (uintptr_t)t308;
                            if (t313 > t314 || t314 > (uintptr_t)t308) gm_trap_slice(t313, t314, t308, gm_srcmhupam4se3h5, 181, 18);
                            uint64_t t315 = ((uintptr_t)t308) - (uintptr_t)t312;
                            gm_b16_8 t316;
                            GM_ST(void *, (uint8_t *)&t316, (void *)(((uint8_t *)t307 + (uintptr_t)t312 * 56)));
                            GM_ST(uintptr_t, (uint8_t *)&t316 + 8, (uintptr_t)(t315));
                            gm_l40 = t316;
                            gm_l41 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t317 = gm_l41;
                                    uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                    uint8_t t319 = (t317 < t318);
                                    if (!t319) {
                                        goto gm_lb47;
                                    }
                                    {
                                        void * t320 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                        uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                        uint64_t t322 = gm_l41;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l42), (((uint8_t *)t320) + (uintptr_t)t322 * 56), 56);
                                                uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&F.l42) + 48));
                                                if (t323) {
                                                    gm_l61 = ((uint8_t)1);
                                                } else {
                                                    void * t324 = (void *)((uint8_t *)&F.l42);
                                                    uint8_t t325 = gm_f_is_site_8sr7vam(t324);
                                                    uint8_t t326 = (uint8_t)!t325;
                                                    gm_l61 = t326;
                                                }
                                                uint8_t t327 = gm_l61;
                                                if (t327) {
                                                    void * t328 = gm_l0;
                                                    gm_tl874t2atnlh3 t329 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l39) + 20));
                                                    gm_b16_8 t330;
                                                    GM_ST(void *, (uint8_t *)&t330, (void *)(gm_svurqcoqldl32));
                                                    GM_ST(uintptr_t, (uint8_t *)&t330 + 8, (uintptr_t)(82));
                                                    gm_b0_1 t331 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t328, t329, t330);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l5 = ((uint8_t)0);
                                                    goto gm_lb47;
                                                }
                                                goto gm_lb50;
                                            }
gm_lb51:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 181, 9);
                                        }
gm_lb50:;
                                    }
gm_lb49:;
                                    uint64_t t332 = gm_l41;
                                    uint64_t t333 = (uint64_t)((uint64_t)t332 + (uint64_t)((uint64_t)1ULL));
                                    gm_l41 = t333;
                                }
                            }
gm_lb47:;
                            goto gm_lb42;
                        }
gm_lb46:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 179, 5);
                    }
gm_lb45:;
                }
gm_lb44:;
                uint64_t t334 = gm_l37;
                uint64_t t335 = (uint64_t)((uint64_t)t334 + (uint64_t)((uint64_t)1ULL));
                gm_l37 = t335;
            }
        }
gm_lb42:;
    }
    {
        {
            {
                void * t336 = gm_l2;
                uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)t336) + 16));
                if (!t337) {
                    goto gm_lb53;
                }
                void * t338 = gm_l0;
                uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)t338) + 1664));
                uint8_t t340 = (uint8_t)!t339;
                if (!t340) {
                    goto gm_lb53;
                }
                void * t341 = gm_l0;
                void * t342 = gm_l2;
                gm_tl874t2atnlh3 t343 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t342) + 56));
                gm_b16_8 t344;
                GM_ST(void *, (uint8_t *)&t344, (void *)(gm_sba4cjt08ps1i));
                GM_ST(uintptr_t, (uint8_t *)&t344 + 8, (uintptr_t)(57));
                gm_b0_1 t345 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t341, t343, t344);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = ((uint8_t)0);
                goto gm_lb52;
            }
gm_lb53:;
        }
gm_lb52:;
        void * t346 = gm_l0;
        void * t347 = (void *)(((uint8_t *)t346) + 8);
        gm_t88rcucg1b7uk t348 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t347);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l43 = t348;
        {
            {
                void * t349 = gm_l2;
                uint8_t t350 = (uint8_t)(GM_LD(void *, (((uint8_t *)t349) + 24)) != 0);
                if (!t350) {
                    goto gm_lb55;
                }
                void * t351 = GM_LD(void *, (((uint8_t *)t349) + 24));
                gm_l44 = t351;
                void * t352 = gm_l0;
                uint64_t t353 = gm_l1;
                void * t354 = gm_l44;
                gm_t88rcucg1b7uk t355 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t352, t353, t354);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l43 = t355;
                void * t356 = gm_l0;
                void * t357 = (void *)(((uint8_t *)t356) + 8);
                gm_t88rcucg1b7uk t358 = gm_l43;
                gm_f_kind_jcnt4hm((void *)&gm_l63, t357, GM_CONV(gm_csguankko4lmhd, t358));
                {
                    {
                        uint8_t t359 = GM_LD(uint8_t, (((uint8_t *)&gm_l63) + 0));
                        uint8_t t360 = (uint8_t)(t359 == ((uint8_t)15ULL));
                        if (!t360) {
                            goto gm_lb57;
                        }
                        gm_l62 = ((uint8_t)1);
                        goto gm_lb56;
                    }
gm_lb57:;
                    {
                        gm_l62 = ((uint8_t)0);
                        goto gm_lb56;
                    }
gm_lb58:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 197, 12);
                }
gm_lb56:;
                uint8_t t361 = gm_l62;
                if (t361) {
                    void * t362 = gm_l0;
                    void * t363 = gm_l44;
                    gm_tl874t2atnlh3 t364 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t363) + 80));
                    gm_b16_8 t365;
                    GM_ST(void *, (uint8_t *)&t365, (void *)(gm_sdsd71bjtv81c));
                    GM_ST(uintptr_t, (uint8_t *)&t365 + 8, (uintptr_t)(97));
                    gm_b0_1 t366 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t362, t364, t365);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb54;
            }
gm_lb55:;
        }
gm_lb54:;
        gm_tnpifv20irnph t367 = gm_f_empty_effects_r0iv3pv();
        gm_l45 = t367;
        {
            {
                void * t368 = gm_l2;
                uint8_t t369 = (uint8_t)(((((uint8_t *)t368) + 32))[16] != 0);
                if (!t369) {
                    goto gm_lb60;
                }
                gm_b16_8 t370 = GM_LD(gm_b16_8, (((uint8_t *)t368) + 32));
                gm_l46 = t370;
                void * t371 = gm_l0;
                uint64_t t372 = gm_l1;
                gm_b16_8 t373 = gm_l46;
                gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&t373));
                gm_tnpifv20irnph t375 = gm_f_resolve_effect_list_uhjlh6o_sso7d0d((void *)NULL, cx, NULL, t371, t372, t374);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l45 = t375;
                goto gm_lb59;
            }
gm_lb60:;
        }
gm_lb59:;
    }
    {
        gm_b16_8 t376 = gm_l4;
        gm_l47 = t376;
        gm_l48 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t377 = gm_l48;
                uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                uint8_t t379 = (t377 < t378);
                if (!t379) {
                    goto gm_lb61;
                }
                {
                    void * t380 = GM_LD(void *, ((uint8_t *)&gm_l47));
                    uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                    uint64_t t382 = gm_l48;
                    {
                        {
                            memmove(((uint8_t *)&F.l49), (((uint8_t *)t380) + (uintptr_t)t382 * 56), 56);
                            void * t383 = gm_l0;
                            uint64_t t384 = gm_l1;
                            void * t385 = (void *)((uint8_t *)&F.l49);
                            gm_b0_1 t386 = gm_f_declare_constraint_s1juggf_sso7d0d((void *)NULL, cx, NULL, t383, t384, t385);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmhupam4se3h5, 203, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t387 = gm_l48;
                uint64_t t388 = (uint64_t)((uint64_t)t387 + (uint64_t)((uint64_t)1ULL));
                gm_l48 = t388;
            }
        }
gm_lb61:;
        void * t389 = gm_l0;
        gm_b0_1 t390 = gm_f_end_constraint_defer_52jt3m9_sso7d0d((void *)NULL, cx, NULL, t389);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t391 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
        uint8_t t392 = (t391 > ((uint64_t)0ULL));
        if (t392) {
            void * t393 = gm_l0;
            void * t394 = gm_l2;
            gm_tl874t2atnlh3 t395 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t394) + 56));
            gm_b16_8 t396 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l45));
            gm_b0_1 t397 = gm_f_check_distinct_d4svq2h_sso7d0d((void *)NULL, cx, NULL, t393, t395, t396);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t398 = gm_l0;
        gm_f_restore_scope_edqq1v8(t398, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l9)));
        uint8_t t399 = gm_l5;
        uint8_t t400 = (uint8_t)!t399;
        if (t400) {
            memset(&(*(gm_te9r4j5mqom5p *)gm_out), 0, sizeof (*(gm_te9r4j5mqom5p *)gm_out));
            goto gm_fdone;
        }
        gm_b16_8 t401;
        GM_ST(void *, (uint8_t *)&t401, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t401 + 8, (uintptr_t)(0));
        void * t402 = gm_l2;
        gm_tl874t2atnlh3 t403 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t402) + 56));
        uint64_t t404 = gm_l1;
        gm_b16_8 t405 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_t88rcucg1b7uk t406 = gm_l43;
        gm_tnpifv20irnph t407 = gm_l45;
        gm_b16_8 t408 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_tqu3m2l3n8mnc t409;
        memset(&t409, 0, sizeof t409);
        gm_t9805qtonbsag t410;
        memset(&t410, 0, sizeof t410);
        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
        gm_b16_8 t412 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
        gm_tl3kk5hlfr2df t414;
        GM_ST(uint32_t, (uint8_t *)&t414 + 28, 0);
        GM_ST(uint32_t, (uint8_t *)&t414 + 60, 0);
        GM_ST(uint8_t, (uint8_t *)&t414 + 129, 0);
        GM_ST(uint16_t, (uint8_t *)&t414 + 130, 0);
        GM_ST(uint32_t, (uint8_t *)&t414 + 140, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 0), t401);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t414 + 16), t403);
        GM_ST(uint64_t, ((uint8_t *)&t414 + 32), t404);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 40), t405);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t414 + 56), t406);
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t414 + 64), t407);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 80), t408);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t414 + 96), t409);
        GM_ST(uint8_t, ((uint8_t *)&t414 + 128), ((uint8_t)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t414 + 132), t410);
        GM_ST(uint64_t, ((uint8_t *)&t414 + 144), ((uint64_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 152), t411);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 168), t412);
        GM_ST(gm_b16_8, ((uint8_t *)&t414 + 184), t413);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out) + 201, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out) + 202, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out) + 204, 0);
        GM_ST(gm_tl3kk5hlfr2df, ((uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out)), t414);
        ((uint8_t *)&(*(gm_te9r4j5mqom5p *)gm_out))[200] = 1;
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
