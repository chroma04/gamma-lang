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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3ie6k8k763_4_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint8_t p1[4]; int64_t f1; } gm_tgbk6guhht10s;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint32_t f0; uint8_t p1[4]; int64_t f1; int64_t f2; uint32_t f3; uint8_t p4[4]; int64_t f4; } gm_togk3mbep1tht;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_t5g5vgung6h6s;
typedef struct { gm_b16_8 f0; gm_tmn7n0n9raou5 f1; uint8_t f2; uint8_t f3; uint8_t p4[6]; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_t72botj6mlufl;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_tgbk6guhht10s f0; uint8_t f1; uint8_t pe[7]; } gm_tcqqnfnaj40fd;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tgbk6guhht10s) == 16 && _Alignof(gm_tgbk6guhht10s) == 8 && offsetof(gm_tgbk6guhht10s, f0) == 0 && offsetof(gm_tgbk6guhht10s, f1) == 8, "layout of `(u32, i64)`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
_Static_assert(sizeof(gm_togk3mbep1tht) == 40 && _Alignof(gm_togk3mbep1tht) == 8 && offsetof(gm_togk3mbep1tht, f0) == 0 && offsetof(gm_togk3mbep1tht, f1) == 8 && offsetof(gm_togk3mbep1tht, f2) == 16 && offsetof(gm_togk3mbep1tht, f3) == 24 && offsetof(gm_togk3mbep1tht, f4) == 32, "layout of `KnownCode`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; uint8_t p3[2]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; gm_trqfvmjtt4sij f9; gm_trqfvmjtt4sij f10; gm_trqfvmjtt4sij f11; gm_trqfvmjtt4sij f12; uint32_t f13; uint8_t f14; gm_t9qkh0rsooc8d f15; gm_t9qkh0rsooc8d f16; uint8_t f17; gm_tqs5p4n2tq19v f18; uint8_t f19; uint8_t pe[5]; } gm_t05bfjdquj5n0;
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t5g5vgung6h6s) == 32 && _Alignof(gm_t5g5vgung6h6s) == 8 && offsetof(gm_t5g5vgung6h6s, f0) == 0 && offsetof(gm_t5g5vgung6h6s, f1) == 8 && offsetof(gm_t5g5vgung6h6s, f2) == 24, "layout of `(u32, []u8, u32)`");
_Static_assert(sizeof(gm_t72botj6mlufl) == 56 && _Alignof(gm_t72botj6mlufl) == 8 && offsetof(gm_t72botj6mlufl, f0) == 0 && offsetof(gm_t72botj6mlufl, f1) == 16 && offsetof(gm_t72botj6mlufl, f2) == 24 && offsetof(gm_t72botj6mlufl, f3) == 25 && offsetof(gm_t72botj6mlufl, f4) == 32 && offsetof(gm_t72botj6mlufl, f5) == 48, "layout of `Sym`");
typedef struct { gm_tv02ib90236ti f0; uint8_t f1; uint8_t pe[7]; } gm_tbhf0gfmd0u1p;
_Static_assert(sizeof(gm_tcqqnfnaj40fd) == 24 && _Alignof(gm_tcqqnfnaj40fd) == 8 && offsetof(gm_tcqqnfnaj40fd, f0) == 0 && offsetof(gm_tcqqnfnaj40fd, f1) == 16, "layout of `?(u32, i64)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_t05bfjdquj5n0) == 424 && _Alignof(gm_t05bfjdquj5n0) == 8 && offsetof(gm_t05bfjdquj5n0, f0) == 0 && offsetof(gm_t05bfjdquj5n0, f1) == 4 && offsetof(gm_t05bfjdquj5n0, f2) == 5 && offsetof(gm_t05bfjdquj5n0, f3) == 8 && offsetof(gm_t05bfjdquj5n0, f4) == 48 && offsetof(gm_t05bfjdquj5n0, f5) == 88 && offsetof(gm_t05bfjdquj5n0, f6) == 128 && offsetof(gm_t05bfjdquj5n0, f7) == 168 && offsetof(gm_t05bfjdquj5n0, f8) == 208 && offsetof(gm_t05bfjdquj5n0, f9) == 248 && offsetof(gm_t05bfjdquj5n0, f10) == 288 && offsetof(gm_t05bfjdquj5n0, f11) == 328 && offsetof(gm_t05bfjdquj5n0, f12) == 368 && offsetof(gm_t05bfjdquj5n0, f13) == 408 && offsetof(gm_t05bfjdquj5n0, f14) == 412 && offsetof(gm_t05bfjdquj5n0, f15) == 413 && offsetof(gm_t05bfjdquj5n0, f16) == 414 && offsetof(gm_t05bfjdquj5n0, f17) == 415 && offsetof(gm_t05bfjdquj5n0, f18) == 416 && offsetof(gm_t05bfjdquj5n0, f19) == 418, "layout of `Fn`");
_Static_assert(sizeof(gm_tbhf0gfmd0u1p) == 48 && _Alignof(gm_tbhf0gfmd0u1p) == 8 && offsetof(gm_tbhf0gfmd0u1p, f0) == 0 && offsetof(gm_tbhf0gfmd0u1p, f1) == 40, "layout of `?Ins`");
struct gm_fr_args_of_c1jph0l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_asks_2dp3emo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_code_at_ch0in08 {
    gm_frame h;
    gm_tcqqnfnaj40fd ret;
};
struct gm_fr_code_in_b4mo83d {
    gm_frame h;
    gm_togk3mbep1tht l8; /* k */
    gm_tv02ib90236ti l9; /* c */
    gm_tcqqnfnaj40fd ret;
};
struct gm_fr_copy_for_81bm97m {
    gm_frame h;
    gm_t05bfjdquj5n0 l11; /* f */
    gm_t9805qtonbsag ret;
    gm_t05bfjdquj5n0 w1;
    gm_t05bfjdquj5n0 w3;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7td360b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_aqcnocd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_kge4ibg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_l0kcn5n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_e97ojtm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_hsff53e {
    gm_frame h;
    gm_togk3mbep1tht l7; /* y */
    uint8_t ret;
};
struct gm_fr_fn_onqnqla {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_pqlsl5b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_it_dp9sbi5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_known_fn_i671kfs {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_learn_final_r6pnk0g {
    gm_frame h;
    void * l0; /* m */
    void * l1; /* f */
    uint32_t l5; /* x */
    int64_t l6; /* through */
    void * l7; /* facts */
    gm_tv02ib90236ti l8; /* base */
    gm_b0_1 ret;
};
struct gm_fr_learn_rr8tcuh {
    gm_frame h;
    gm_togk3mbep1tht l11; /* k */
    gm_togk3mbep1tht l14; /* k */
    gm_b0_1 ret;
};
struct gm_fr_list_3qkvkpc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_push_45lgflu {
    gm_frame h;
    gm_togk3mbep1tht l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_gqnnrfd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_sgikgd8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_tkh9h5k {
    gm_frame h;
    gm_t05bfjdquj5n0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_btmvl8g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_egc4abo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_p6p5ugs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_t085vsd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_facts_cqlptje {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_specialize_calls_uvasquc {
    gm_frame h;
    gm_tv02ib90236ti l12; /* i */
    gm_trqfvmjtt4sij l15; /* facts */
    gm_togk3mbep1tht l26; /* x */
    gm_togk3mbep1tht l30; /* y */
    uint8_t ret;
};
struct gm_fr_stored_at_5eiqc1u {
    gm_frame h;
    void * l0; /* m */
    void * l1; /* f */
    uint32_t l4; /* s */
    int64_t l5; /* off */
    gm_closure l6; /* is_it */
    int64_t l7; /* out */
    int64_t l15; /* word */
    uint32_t l16; /* got */
    uint32_t ret;
};
struct gm_fr_truncate_4vsvfvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_word_mt_3257cp9 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint32_t gm_f_add_sym_fieqf8c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_add_sym_fieqf8c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_add_sym_fieqf8c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_args_of_c1jph0l(void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_asks_2dp3emo(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_before_gj9jb9i(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_before_gj9jb9i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_before_gj9jb9i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) void gm_f_before_m5vv33a(void * a0, uint32_t a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) void gm_f_code_at_ch0in08(void *gm_out, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_tcqqnfnaj40fd gm_f_code_at_ch0in08_c(void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_code_in_b4mo83d(void *gm_out, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_tcqqnfnaj40fd gm_f_code_in_b4mo83d_c(void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4);
__attribute__((aligned(4))) void gm_f_copy_fn_9fqg1m9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_copy_fn_9fqg1m9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_copy_fn_9fqg1m9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_copy_fn_9fqg1m9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_copy_for_81bm97m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, void * a4);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_copy_for_81bm97m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, void * a4);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_copy_for_81bm97m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, void * a4);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7td360b(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_aqcnocd(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kge4ibg(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_l0kcn5n(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_e97ojtm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_e97ojtm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_e97ojtm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_finished_0clq9ft(void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_fn_hsff53e(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_fn_onqnqla(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_pqlsl5b(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_for_each_operand_or5iqkt(void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_function_8o841uo(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_it_dp9sbi5(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_known_fn_i671kfs(void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_rr8tcuh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint8_t a6, void * a7);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_rr8tcuh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint8_t a6, void * a7);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_rr8tcuh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint8_t a6, void * a7);
inline __attribute__((aligned(4))) void gm_f_list_3qkvkpc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_3qkvkpc_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_3qkvkpc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_const_g80hg63(void *gm_out, void * a0, uint32_t a1, int64_t a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) uint64_t gm_f_mt_size_9s6dhbq(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_optimize_fn_pah7mp1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_optimize_fn_pah7mp1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_optimize_fn_pah7mp1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_45lgflu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_45lgflu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_45lgflu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gqnnrfd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gqnnrfd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gqnnrfd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_tkh9h5k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_tkh9h5k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_tkh9h5k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_btmvl8g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_btmvl8g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_btmvl8g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_egc4abo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_egc4abo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_egc4abo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t085vsd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t085vsd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t085vsd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_same_facts_cqlptje(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_specialize_calls_uvasquc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3);
__attribute__((aligned(4))) uint8_t gm_f_specialize_calls_uvasquc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3);
__attribute__((aligned(4))) uint8_t gm_f_specialize_calls_uvasquc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3);
__attribute__((aligned(4))) uint32_t gm_f_stored_at_5eiqc1u(void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, int64_t a5);
inline __attribute__((aligned(4))) void gm_f_truncate_4vsvfvc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_word_mt_3257cp9(void * a0);
extern const gm_c3ie6k8k763_4_t gm_c3ie6k8k763_4[1] __attribute__((aligned(8)));
extern const uint8_t gm_csu0hul0e35[1] __attribute__((aligned(1)));
extern void *const gm_hd3t1u951rul[];
extern void *const gm_hd3t1u951rul_s8bq5vr[];
extern void *const gm_hd3t1u951rul_sso7d0d[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcj26l5irr2klh[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_args_of_c1jph0l(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_args_of_c1jph0l F;
    void * gm_l0; /* f */
    void * gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 48));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 48) + 8));
    void * t5 = gm_l1;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 20));
    void * t7 = gm_l1;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 20));
    void * t9 = gm_l1;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t9) + 24));
    uint32_t r11; bool o12 = __builtin_add_overflow(t8, t10, &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srco6vk2t1k7lkg, 350, 68);
    uint32_t t13 = r11;
    uint64_t t14 = (uintptr_t)t6;
    uint64_t t15 = (uintptr_t)t13;
    if (t14 > t15 || t15 > (uintptr_t)t4) gm_trap_slice(t14, t15, t4, gm_srco6vk2t1k7lkg, 350, 56);
    uint64_t t16 = ((uintptr_t)t13) - (uintptr_t)t6;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(((uint8_t *)t3 + (uintptr_t)t6 * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(t16));
    F.ret = t17;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73v4ttb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7td360b(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7td360b F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 424)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_aqcnocd(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_aqcnocd F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kge4ibg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_kge4ibg F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_l0kcn5n(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_l0kcn5n F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s1lbe5s F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_e97ojtm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_e97ojtm F;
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
        gm_b0_1 t16 = gm_f_regrow_btmvl8g((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_e97ojtm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_e97ojtm F;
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
        gm_b0_1 t16 = gm_f_regrow_btmvl8g_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_e97ojtm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_e97ojtm F;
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
        gm_b0_1 t16 = gm_f_regrow_btmvl8g_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_pqlsl5b(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_pqlsl5b F;
    uint32_t gm_l0; /* o */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_closure t2 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l6));
    uint32_t t3 = gm_l0;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    uint8_t t7;
    if (GM_PTR_TAGGED(t6)) {
        t7 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t6))(t3);
    } else {
        t7 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t7) {
        int64_t t8 = GM_LD(int64_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l7));
        int64_t r9; bool o10 = __builtin_add_overflow(t8, ((int64_t)1LL), &r9);
        if (o10) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 198, 63);
        int64_t t11 = r9;
        GM_ST(int64_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l7), t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7) {
    struct gm_fr_learn_final_r6pnk0g F;
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    uint32_t gm_l4; /* s */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    F.l6 = a6;
    F.l7 = a7;
    void * t2 = F.l1;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint32_t t5 = gm_l4;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcj26l5irr2klh, 130, 13);
    memmove(((uint8_t *)&F.l8), (((uint8_t *)t3) + (uintptr_t)t5 * 40), 40);
    void * t6 = F.l1;
    uint32_t t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_hsff53e, (void *)&F.h, cx});
    gm_b0_1 t10 = gm_f_before_gj9jb9i((void *)NULL, cx, NULL, t6, t7, t8, t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7) {
    struct gm_fr_learn_final_r6pnk0g F;
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    uint32_t gm_l4; /* s */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    F.l6 = a6;
    F.l7 = a7;
    void * t2 = F.l1;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint32_t t5 = gm_l4;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcj26l5irr2klh, 130, 13);
    memmove(((uint8_t *)&F.l8), (((uint8_t *)t3) + (uintptr_t)t5 * 40), 40);
    void * t6 = F.l1;
    uint32_t t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_hsff53e, (void *)&F.h, cx});
    gm_b0_1 t10 = gm_f_before_gj9jb9i_s8bq5vr((void *)NULL, cx, NULL, t6, t7, t8, t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7) {
    struct gm_fr_learn_final_r6pnk0g F;
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    uint32_t gm_l4; /* s */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    F.l6 = a6;
    F.l7 = a7;
    void * t2 = F.l1;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint32_t t5 = gm_l4;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcj26l5irr2klh, 130, 13);
    memmove(((uint8_t *)&F.l8), (((uint8_t *)t3) + (uintptr_t)t5 * 40), 40);
    void * t6 = F.l1;
    uint32_t t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_hsff53e, (void *)&F.h, cx});
    gm_b0_1 t10 = gm_f_before_gj9jb9i_sso7d0d((void *)NULL, cx, NULL, t6, t7, t8, t9);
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
inline __attribute__((aligned(4))) void gm_f_list_3qkvkpc(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3qkvkpc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_l0kcn5n();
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
inline __attribute__((aligned(4))) void gm_f_list_3qkvkpc_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3qkvkpc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_l0kcn5n();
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
inline __attribute__((aligned(4))) void gm_f_list_3qkvkpc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3qkvkpc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_l0kcn5n();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_45lgflu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_45lgflu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_l0kcn5n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_btmvl8g((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_45lgflu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_45lgflu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_l0kcn5n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_btmvl8g_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_45lgflu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_45lgflu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_l0kcn5n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_btmvl8g_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gqnnrfd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_gqnnrfd F;
    void * gm_l0; /* l */
    gm_t5g5vgung6h6s gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_aqcnocd();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t085vsd((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gqnnrfd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_gqnnrfd F;
    void * gm_l0; /* l */
    gm_t5g5vgung6h6s gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_aqcnocd();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t085vsd_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gqnnrfd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_gqnnrfd F;
    void * gm_l0; /* l */
    gm_t5g5vgung6h6s gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_aqcnocd();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t085vsd_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_sgikgd8 F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kge4ibg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p6p5ugs((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tcc1rq4n1avb2 t15 = gm_l1;
    GM_ST(gm_tcc1rq4n1avb2, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_sgikgd8 F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kge4ibg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p6p5ugs_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tcc1rq4n1avb2 t15 = gm_l1;
    GM_ST(gm_tcc1rq4n1avb2, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_sgikgd8 F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kge4ibg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p6p5ugs_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tcc1rq4n1avb2 t15 = gm_l1;
    GM_ST(gm_tcc1rq4n1avb2, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_tkh9h5k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_tkh9h5k F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7td360b();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_egc4abo((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 424), ((uint8_t *)&F.l1), 424);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 424)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_tkh9h5k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_tkh9h5k F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7td360b();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_egc4abo_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 424), ((uint8_t *)&F.l1), 424);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 424)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_tkh9h5k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_tkh9h5k F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7td360b();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_egc4abo_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 424), ((uint8_t *)&F.l1), 424);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 424)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_btmvl8g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_btmvl8g F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_btmvl8g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_btmvl8g F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_btmvl8g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_btmvl8g F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_egc4abo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_egc4abo F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)424ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_egc4abo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_egc4abo F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)424ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_egc4abo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_egc4abo F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)424ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p6p5ugs F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p6p5ugs F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p6p5ugs F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t085vsd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t085vsd F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t085vsd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t085vsd F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t085vsd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t085vsd F;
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
inline __attribute__((aligned(4))) void gm_f_truncate_4vsvfvc(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_4vsvfvc F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_word_mt_3257cp9(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_word_mt_3257cp9 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 31u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 352));
    uint8_t t4 = ((t3 == ((uint64_t)4ULL)));
    if (t4) {
        gm_t9qkh0rsooc8d t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)5ULL));
        gm_l1 = t5;
    } else {
        gm_t9qkh0rsooc8d t6;
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)7ULL));
        gm_l1 = t6;
    }
    gm_t9qkh0rsooc8d t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_asks_2dp3emo(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_asks_2dp3emo F;
    void * gm_l0; /* f */
    void * gm_l1; /* x */
    uint32_t gm_l2; /* word */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* v */
    int64_t gm_l6; /* first */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* b */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* v */
    void * gm_l13; /* i */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 887u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint32_t)4294967295ULL);
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 88));
    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 88) + 8));
    void * t31 = gm_l0;
    void * t32 = GM_LD(void *, (((uint8_t *)t31) + 128));
    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 128) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t33, gm_srcj26l5irr2klh, 89, 23);
    uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 4));
    if ((uintptr_t)t34 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t34, t30, gm_srcj26l5irr2klh, 89, 14);
    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t29) + (uintptr_t)t34 * 88));
    gm_l3 = t35;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t36 = gm_l4;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t41 = gm_l4;
                {
                    {
                        uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 4));
                        gm_l5 = t42;
                        {
                            {
                                void * t43 = gm_l0;
                                void * t44 = GM_LD(void *, (((uint8_t *)t43) + 8));
                                uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 8) + 8));
                                uint32_t t46 = gm_l5;
                                if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_srcj26l5irr2klh, 89, 44);
                                gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t44) + (uintptr_t)t46 * 40));
                                uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&t47) + 0));
                                uint8_t t49 = (uint8_t)((t48 == ((uint8_t)6ULL)));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                void * t50 = gm_l0;
                                void * t51 = GM_LD(void *, (((uint8_t *)t50) + 8));
                                uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)t50) + 8) + 8));
                                uint32_t t53 = gm_l5;
                                if ((uintptr_t)t53 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t53, t52, gm_srcj26l5irr2klh, 89, 70);
                                uint32_t t54 = GM_LD(uint32_t, ((((uint8_t *)t51) + (uintptr_t)t53 * 40) + 20));
                                void * t55 = gm_l1;
                                uint32_t t56 = GM_LD(uint32_t, ((uint8_t *)t55));
                                uint8_t t57 = ((t54 == t56));
                                if (!t57) {
                                    goto gm_lb7;
                                }
                                uint32_t t58 = gm_l5;
                                gm_t9qkh0rsooc8d t59;
                                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)6ULL));
                                gm_l2 = t58;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 89, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t60 = gm_l4;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t61;
        }
    }
gm_lb1:;
    uint32_t t62 = gm_l2;
    uint8_t t63 = ((t62 == ((uint32_t)4294967295ULL)));
    if (t63) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t64 = gm_l1;
    int64_t t65 = GM_LD(int64_t, (((uint8_t *)t64) + 8));
    uint8_t t66 = ((t65 == ((int64_t)-1LL)));
    if (t66) {
        void * t67 = gm_l1;
        int64_t t68 = GM_LD(int64_t, (((uint8_t *)t67) + 16));
        gm_l6 = t68;
    } else {
        void * t69 = gm_l1;
        int64_t t70 = GM_LD(int64_t, (((uint8_t *)t69) + 8));
        gm_l6 = t70;
    }
    void * t71 = gm_l0;
    gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 128));
    gm_l7 = t72;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t73 = gm_l8;
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t75 = (t73 < t74);
            if (!t75) {
                goto gm_lb8;
            }
            {
                void * t76 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t78 = gm_l8;
                {
                    {
                        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4));
                        gm_l9 = t79;
                        void * t80 = gm_l0;
                        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 88));
                        uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 88) + 8));
                        uint32_t t83 = gm_l9;
                        if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_srcj26l5irr2klh, 93, 12);
                        uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t81) + (uintptr_t)t83 * 88) + 80));
                        if (t84) {
                            goto gm_lb10;
                        }
                        void * t85 = gm_l0;
                        void * t86 = GM_LD(void *, (((uint8_t *)t85) + 88));
                        uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)t85) + 88) + 8));
                        uint32_t t88 = gm_l9;
                        if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_srcj26l5irr2klh, 94, 18);
                        gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t86) + (uintptr_t)t88 * 88));
                        gm_l10 = t89;
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t90 = gm_l11;
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t92 = (t90 < t91);
                                if (!t92) {
                                    goto gm_lb13;
                                }
                                {
                                    void * t93 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t95 = gm_l11;
                                    {
                                        {
                                            uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t93) + (uintptr_t)t95 * 4));
                                            gm_l12 = t96;
                                            void * t97 = gm_l0;
                                            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 8));
                                            uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 8) + 8));
                                            uint32_t t100 = gm_l12;
                                            if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srcj26l5irr2klh, 95, 19);
                                            void * t101 = (void *)(((uint8_t *)t98) + (uintptr_t)t100 * 40);
                                            gm_l13 = t101;
                                            {
                                                {
                                                    void * t102 = gm_l13;
                                                    gm_t9qkh0rsooc8d t103 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t102));
                                                    uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&t103) + 0));
                                                    uint8_t t105 = (uint8_t)((t104 == ((uint8_t)43ULL)));
                                                    if (!t105) {
                                                        goto gm_lb19;
                                                    }
                                                    void * t106 = gm_l13;
                                                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t106) + 8));
                                                    uint32_t t108 = gm_l2;
                                                    uint8_t t109 = ((t107 == t108));
                                                    if (!t109) {
                                                        goto gm_lb19;
                                                    }
                                                    void * t110 = gm_l13;
                                                    uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)t110) + 12));
                                                    uint8_t t112 = ((t111 == ((uint32_t)4294967295ULL)));
                                                    if (!t112) {
                                                        goto gm_lb19;
                                                    }
                                                    void * t113 = gm_l13;
                                                    int64_t t114 = GM_LD(int64_t, (((uint8_t *)t113) + 32));
                                                    int64_t t115 = gm_l6;
                                                    uint8_t t116 = ((t114 == t115));
                                                    if (!t116) {
                                                        goto gm_lb19;
                                                    }
                                                    gm_t9qkh0rsooc8d t117;
                                                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)43ULL));
                                                    F.ret = ((uint8_t)1);
                                                    goto gm_fret;
                                                }
gm_lb19:;
                                            }
gm_lb18:;
                                            {
                                                {
                                                    void * t118 = gm_l13;
                                                    gm_t9qkh0rsooc8d t119 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t118));
                                                    uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&t119) + 0));
                                                    uint8_t t121 = (uint8_t)((t120 == ((uint8_t)47ULL)));
                                                    if (!t121) {
                                                        goto gm_lb21;
                                                    }
                                                    void * t122 = gm_l13;
                                                    uint32_t t123 = GM_LD(uint32_t, (((uint8_t *)t122) + 12));
                                                    uint32_t t124 = gm_l2;
                                                    uint8_t t125 = ((t123 == t124));
                                                    if (!t125) {
                                                        goto gm_lb21;
                                                    }
                                                    gm_t9qkh0rsooc8d t126;
                                                    GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)47ULL));
                                                    F.ret = ((uint8_t)1);
                                                    goto gm_fret;
                                                }
gm_lb21:;
                                            }
gm_lb20:;
                                            void * t127 = gm_l13;
                                            gm_t9qkh0rsooc8d t128 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t127));
                                            uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&t128) + 0));
                                            uint8_t t130 = (uint8_t)((t129 == ((uint8_t)65ULL)));
                                            gm_t9qkh0rsooc8d t131;
                                            GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)65ULL));
                                            if (t130) {
                                                void * t132 = gm_l0;
                                                void * t133 = gm_l13;
                                                gm_b16_8 t134 = gm_f_args_of_c1jph0l(t132, t133);
                                                gm_l14 = t134;
                                                gm_l15 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t135 = gm_l15;
                                                        uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                        uint8_t t137 = (t135 < t136);
                                                        if (!t137) {
                                                            goto gm_lb22;
                                                        }
                                                        {
                                                            void * t138 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                            uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                            uint64_t t140 = gm_l15;
                                                            {
                                                                {
                                                                    uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)t138) + (uintptr_t)t140 * 4));
                                                                    gm_l16 = t141;
                                                                    uint32_t t142 = gm_l16;
                                                                    uint32_t t143 = (uint32_t)~((uint32_t)3758096384ULL);
                                                                    uint32_t t144 = (uint32_t)(t142 & t143);
                                                                    uint32_t t145 = gm_l2;
                                                                    uint8_t t146 = ((t144 == t145));
                                                                    if (t146) {
                                                                        F.ret = ((uint8_t)1);
                                                                        goto gm_fret;
                                                                    }
                                                                    goto gm_lb25;
                                                                }
gm_lb26:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 98, 32);
                                                            }
gm_lb25:;
                                                        }
gm_lb24:;
                                                        uint64_t t147 = gm_l15;
                                                        uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l15 = t148;
                                                    }
                                                }
gm_lb22:;
                                            }
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 94, 9);
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                uint64_t t149 = gm_l11;
                                uint64_t t150 = (uint64_t)((uint64_t)t149 + (uint64_t)((uint64_t)1ULL));
                                gm_l11 = t150;
                            }
                        }
gm_lb13:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 92, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t151 = gm_l8;
            uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t152;
        }
    }
gm_lb8:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_code_at_ch0in08(void *gm_out, void * a0, void * a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_code_at_ch0in08 F;
    void * gm_l0; /* m */
    void * gm_l1; /* f */
    uint32_t gm_l2; /* v */
    void * gm_l3; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tcqqnfnaj40fd gm_l4;
    void * t4 = gm_l1;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 8));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 8) + 8));
    uint32_t t7 = gm_l2;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcj26l5irr2klh, 164, 11);
    void * t8 = (void *)(((uint8_t *)t5) + (uintptr_t)t7 * 40);
    gm_l3 = t8;
    {
        {
            void * t9 = gm_l3;
            gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t9));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
            uint8_t t12 = (uint8_t)((t11 == ((uint8_t)4ULL)));
            if (!t12) {
                goto gm_lb2;
            }
            void * t13 = gm_l0;
            void * t14 = gm_l3;
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 20));
            gm_t9qkh0rsooc8d t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)4ULL));
            uint8_t t17 = gm_f_is_function_8o841uo(t13, t15);
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = gm_l3;
            uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t18) + 20));
            void * t20 = gm_l3;
            int64_t t21 = GM_LD(int64_t, (((uint8_t *)t20) + 32));
            gm_tgbk6guhht10s t22;
            GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t22 + 0), t19);
            GM_ST(int64_t, ((uint8_t *)&t22 + 8), t21);
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
            GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&gm_l4), t22);
            ((uint8_t *)&gm_l4)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        memset(&gm_l4, 0, sizeof gm_l4);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l4), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tcqqnfnaj40fd gm_f_code_at_ch0in08_c(void * a0, void * a1, uint32_t a2) { gm_tcqqnfnaj40fd gm_r; gm_f_code_at_ch0in08(&gm_r, a0, a1, a2); return gm_r; }
__attribute__((aligned(4))) void gm_f_code_in_b4mo83d(void *gm_out, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_code_in_b4mo83d F;
    void * gm_l0; /* m */
    void * gm_l1; /* f */
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    uint32_t gm_l4; /* arg */
    void * gm_l5; /* x */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l10; /* v */
    GM_STACK_CHECK(&F, 558u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tcqqnfnaj40fd gm_l11;
    gm_tbhf0gfmd0u1p gm_l12;
    gm_tcqqnfnaj40fd gm_l13;
    gm_tcqqnfnaj40fd gm_l14;
    void * t16 = gm_l1;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 8));
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 8) + 8));
    uint32_t t19 = gm_l4;
    if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcj26l5irr2klh, 171, 11);
    void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 40);
    gm_l5 = t20;
    void * t21 = gm_l5;
    {
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)6ULL));
            if (!t23) {
                goto gm_lb2;
            }
            void * t24 = gm_l1;
            gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 368));
            gm_l6 = t25;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb3;
                    }
                    {
                        void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t31 = gm_l7;
                        {
                            {
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)t29) + (uintptr_t)t31 * 40), 40);
                                {
                                    {
                                        uint32_t t32 = GM_LD(uint32_t, ((uint8_t *)&F.l8));
                                        void * t33 = gm_l5;
                                        uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)t33) + 20));
                                        uint8_t t35 = ((t32 == t34));
                                        if (!t35) {
                                            goto gm_lb9;
                                        }
                                        int64_t t36 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 8));
                                        uint8_t t37 = ((t36 == ((int64_t)-1LL)));
                                        if (!t37) {
                                            goto gm_lb9;
                                        }
                                        int64_t t38 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 16));
                                        uint8_t t39 = ((t38 == ((int64_t)0LL)));
                                        if (!t39) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 24));
                                        int64_t t41 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 32));
                                        gm_tgbk6guhht10s t42;
                                        GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t42 + 0), t40);
                                        GM_ST(int64_t, ((uint8_t *)&t42 + 8), t41);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 20, 0);
                                        GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out)), t42);
                                        ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out))[16] = 1;
                                        goto gm_fdone;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 174, 13);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t43 = gm_l7;
                    uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t44;
                }
            }
gm_lb3:;
            memset(&gm_l11, 0, sizeof gm_l11);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t21) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)4ULL));
            if (!t46) {
                goto gm_lb10;
            }
            {
                void * t47 = gm_l0;
                void * t48 = gm_l5;
                uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t48) + 20));
                void * t50 = gm_l5;
                int64_t t51 = GM_LD(int64_t, (((uint8_t *)t50) + 32));
                void * t52 = gm_l0;
                gm_t9qkh0rsooc8d t53 = gm_f_word_mt_3257cp9(t52);
                gm_f_load_const_g80hg63((void *)&gm_l12, t47, t49, t51, t53);
            }
            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l12))[40] != 0);
            if (t54) {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l12), 40);
            } else {
                memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l9));
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&t55) + 0));
                    uint8_t t57 = (uint8_t)((t56 == ((uint8_t)4ULL)));
                    if (!t57) {
                        goto gm_lb12;
                    }
                    void * t58 = gm_l0;
                    uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 20));
                    gm_t9qkh0rsooc8d t60;
                    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)4ULL));
                    uint8_t t61 = gm_f_is_function_8o841uo(t58, t59);
                    if (!t61) {
                        goto gm_lb12;
                    }
                    uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 20));
                    int64_t t63 = GM_LD(int64_t, (((uint8_t *)&F.l9) + 32));
                    gm_tgbk6guhht10s t64;
                    GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t64 + 0), t62);
                    GM_ST(int64_t, ((uint8_t *)&t64 + 8), t63);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 20, 0);
                    GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&gm_l13), t64);
                    ((uint8_t *)&gm_l13)[16] = 1;
                    goto gm_lb11;
                }
gm_lb12:;
                memset(&gm_l13, 0, sizeof gm_l13);
            }
gm_lb11:;
            {
                memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l13), 24);
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t21) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)3ULL));
            if (!t66) {
                goto gm_lb13;
            }
            void * t67 = gm_l0;
            void * t68 = gm_l1;
            uint32_t t69 = gm_l2;
            uint64_t t70 = gm_l3;
            void * t71 = gm_l5;
            uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)t71) + 20));
            void * t73 = gm_l5;
            int64_t t74 = GM_LD(int64_t, (((uint8_t *)t73) + 32));
            uint32_t t75 = gm_f_stored_at_5eiqc1u(t67, t68, t69, t70, t72, t74);
            gm_l10 = t75;
            uint32_t t76 = gm_l10;
            uint8_t t77 = ((t76 == ((uint32_t)4294967295ULL)));
            if (t77) {
                memset(&gm_l14, 0, sizeof gm_l14);
            } else {
                void * t78 = gm_l0;
                void * t79 = gm_l1;
                uint32_t t80 = gm_l10;
                gm_f_code_at_ch0in08((void *)&gm_l14, t78, t79, t80);
            }
            memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l14), 24);
            goto gm_lb1;
        }
gm_lb13:;
        {
            memset(&gm_l11, 0, sizeof gm_l11);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 172, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l11), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tcqqnfnaj40fd gm_f_code_in_b4mo83d_c(void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4) { gm_tcqqnfnaj40fd gm_r; gm_f_code_in_b4mo83d(&gm_r, a0, a1, a2, a3, a4); return gm_r; }
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_copy_for_81bm97m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, void * a4) {
    struct gm_fr_copy_for_81bm97m F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* c */
    gm_b16_8 gm_l2; /* facts */
    void * gm_l3; /* opts */
    void * gm_l4; /* text */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t5g5vgung6h6s gm_l7; /* x */
    void * gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    uint32_t gm_l10; /* s */
    GM_STACK_CHECK(&F, 2819u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_t05bfjdquj5n0 gm_l14;
    gm_t05bfjdquj5n0 gm_l15;
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 216));
    gm_l5 = t13;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l6;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t19 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)t17) + (uintptr_t)t19 * 32), 32);
                        uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                        uint64_t t21 = (uint64_t)t20;
                        uint64_t t22 = gm_l1;
                        uint8_t t23 = (!(t21 == t22));
                        if (t23) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                            gm_b16_8 t25 = gm_l2;
                            uint8_t t26 = gm_f_same_facts_cqlptje(t24, t25);
                            uint8_t t27 = (uint8_t)!t26;
                            gm_l12 = t27;
                        }
                        uint8_t t28 = gm_l12;
                        if (t28) {
                            goto gm_lb3;
                        }
                        void * t29 = gm_l0;
                        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 176));
                        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 176) + 8));
                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 24));
                        if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srcj26l5irr2klh, 236, 9);
                        void * t33 = (void *)(((uint8_t *)t30) + (uintptr_t)t32 * 4);
                        gm_l8 = t33;
                        void * t34 = gm_l8;
                        void * t35 = gm_l8;
                        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)t35));
                        uint32_t r37; bool o38 = __builtin_add_overflow(t36, ((uint32_t)1ULL), &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 236, 9);
                        uint32_t t39 = r37;
                        GM_ST(uint32_t, ((uint8_t *)t34), t39);
                        void * t40 = gm_l0;
                        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 8));
                        void * t42 = GM_LD(void *, ((uint8_t *)t41));
                        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t41) + 8));
                        uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 24));
                        if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcj26l5irr2klh, 237, 16);
                        uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t44 * 424));
                        gm_t9805qtonbsag t46;
                        GM_ST(uint8_t, (uint8_t *)&t46 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t46 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t46), t45);
                        ((uint8_t *)&t46)[4] = 1;
                        F.ret = t46;
                        goto gm_fret;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 234, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l6;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t48;
        }
    }
gm_lb1:;
    void * t49 = gm_l0;
    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 56));
    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 56) + 8));
    uint64_t t52 = gm_l1;
    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcj26l5irr2klh, 239, 8);
    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
    uint8_t t54 = (t53 > ((uint64_t)600ULL));
    if (t54) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t55 = gm_l0;
        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 304));
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 56));
        uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 56) + 8));
        uint64_t t60 = gm_l1;
        if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srcj26l5irr2klh, 239, 43);
        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8));
        uint64_t r62; bool o63 = __builtin_add_overflow(t56, t61, &r62);
        if (o63) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 239, 33);
        uint64_t t64 = r62;
        void * t65 = gm_l0;
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t65) + 296));
        if (((uint64_t)5ULL) == 0) gm_trap("division by zero", gm_srcj26l5irr2klh, 239, 69);
        uint64_t t67 = (uint64_t)(t66 / ((uint64_t)5ULL));
        uint64_t r68; bool o69 = __builtin_add_overflow(((uint64_t)4000ULL), t67, &r68);
        if (o69) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 239, 55);
        uint64_t t70 = r68;
        uint8_t t71 = (t64 > t70);
        gm_l13 = t71;
    }
    uint8_t t72 = gm_l13;
    if (t72) {
        gm_t9805qtonbsag t73;
        memset(&t73, 0, sizeof t73);
        F.ret = t73;
        goto gm_fret;
    }
    void * t74 = gm_l0;
    void * t75 = gm_l0;
    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 304));
    void * t77 = gm_l0;
    void * t78 = GM_LD(void *, (((uint8_t *)t77) + 56));
    uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t77) + 56) + 8));
    uint64_t t80 = gm_l1;
    if ((uintptr_t)t80 >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)t80, t79, gm_srcj26l5irr2klh, 240, 16);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)t78) + (uintptr_t)t80 * 8));
    uint64_t r82; bool o83 = __builtin_add_overflow(t76, t81, &r82);
    if (o83) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 240, 5);
    uint64_t t84 = r82;
    GM_ST(uint64_t, (((uint8_t *)t74) + 304), t84);
    void * t85 = gm_l0;
    void * t86 = GM_LD(void *, (((uint8_t *)t85) + 8));
    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
    gm_l9 = t87;
    {
        void * t88 = gm_l0;
        void * t89 = GM_LD(void *, ((uint8_t *)t88));
        void * t90 = gm_l0;
        void * t91 = GM_LD(void *, ((uint8_t *)t90));
        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 16));
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 16) + 8));
        void * t94 = gm_l0;
        void * t95 = GM_LD(void *, (((uint8_t *)t94) + 8));
        void * t96 = GM_LD(void *, ((uint8_t *)t95));
        uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t95) + 8));
        uint64_t t98 = gm_l1;
        if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srcj26l5irr2klh, 242, 41);
        uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)t96) + (uintptr_t)t98 * 424));
        if ((uintptr_t)t99 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t99, t93, gm_srcj26l5irr2klh, 242, 32);
        gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t92) + (uintptr_t)t99 * 56));
        gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3ie6k8k763_4));
        gm_tmn7n0n9raou5 t102;
        GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)0ULL));
        gm_t72botj6mlufl t103;
        GM_ST(uint16_t, (uint8_t *)&t103 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 28, 0);
        GM_ST(uint8_t, (uint8_t *)&t103 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t103 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t100);
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t103 + 16), t102);
        GM_ST(uint8_t, ((uint8_t *)&t103 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t103 + 25), ((uint8_t)0));
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 32), t101);
        GM_ST(uint8_t, ((uint8_t *)&t103 + 48), ((uint8_t)0));
        uint32_t t104 = gm_f_add_sym_fieqf8c((void *)NULL, cx, NULL, t89, &t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t104;
    }
    {
        void * t105 = gm_l0;
        void * t106 = GM_LD(void *, (((uint8_t *)t105) + 8));
        void * t107 = GM_LD(void *, ((uint8_t *)t106));
        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t106) + 8));
        uint64_t t109 = gm_l1;
        if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srcj26l5irr2klh, 243, 10);
        void * t110 = (void *)(((uint8_t *)t107) + (uintptr_t)t109 * 424);
        gm_t05bfjdquj5n0 t111;
        gm_f_copy_fn_9fqg1m9((void *)&t111, (void *)NULL, cx, NULL, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t111;
    }
    uint32_t t112 = gm_l10;
    GM_ST(uint32_t, ((uint8_t *)&F.l11), t112);
    void * t113 = (void *)(((uint8_t *)&F.l11) + 368);
    gm_b16_8 t114 = gm_l2;
    gm_b0_1 t115 = gm_f_extend_e97ojtm((void *)NULL, cx, NULL, t113, t114);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t116 = gm_l0;
        void * t117 = GM_LD(void *, (((uint8_t *)t116) + 8));
        {
            void * t118 = gm_l0;
            void * t119 = GM_LD(void *, ((uint8_t *)t118));
            gm_t3mf58gv9kf3n t120 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)t119));
            gm_t3mf58gv9kf3n t121 = t120;
            gm_node wn122 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t121, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            void * t125 = (void *)((uint8_t *)&F.l11);
            gm_f_copy_fn_9fqg1m9_sso7d0d((void *)&gm_l14, (void *)NULL, (&wn122), NULL, t125);
            if (gm_unw.kind) {
                goto gm_ll124;
            }
        }
        goto gm_ls126;
gm_ll124:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we123; }
        goto gm_lad;
gm_ls126:;
gm_lb6:;
        F.w1 = gm_l14;
we123:;
        gm_l14 = F.w1;
        gm_b0_1 t127 = gm_f_push_tkh9h5k((void *)NULL, cx, NULL, t117, &(*(gm_t05bfjdquj5n0 *)((uint8_t *)&gm_l14)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t128 = gm_l0;
            uint64_t t129 = GM_LD(uint64_t, ((((uint8_t *)t128) + 16) + 8));
            uint32_t t130 = gm_l10;
            uint64_t t131 = (uint64_t)t130;
            uint8_t t132 = (t129 <= t131);
            if (!t132) {
                goto gm_lb7;
            }
            {
                void * t133 = gm_l0;
                void * t134 = (void *)(((uint8_t *)t133) + 16);
                gm_b0_1 t135 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t134, ((uint32_t)4294967295ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb9:;
        }
    }
gm_lb7:;
    void * t136 = gm_l0;
    void * t137 = GM_LD(void *, (((uint8_t *)t136) + 16));
    uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 16) + 8));
    uint32_t t139 = gm_l10;
    if ((uintptr_t)t139 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t139, t138, gm_srcj26l5irr2klh, 249, 5);
    uint64_t t140 = gm_l9;
    if (!((uint64_t)(t140) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 249, 18);
    uint32_t t141 = (uint32_t)t140;
    GM_ST(uint32_t, (((uint8_t *)t137) + (uintptr_t)t139 * 4), t141);
    void * t142 = gm_l0;
    void * t143 = (void *)(((uint8_t *)t142) + 56);
    gm_b0_1 t144 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t143, ((uint64_t)18446744073709551615ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t145 = gm_l0;
    void * t146 = (void *)(((uint8_t *)t145) + 96);
    gm_b0_1 t147 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t146, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t148 = gm_l0;
    void * t149 = (void *)(((uint8_t *)t148) + 136);
    gm_b0_1 t150 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t149, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t151 = gm_l0;
    void * t152 = (void *)(((uint8_t *)t151) + 176);
    gm_b0_1 t153 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t152, ((uint32_t)1ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t154 = gm_l0;
        void * t155 = (void *)(((uint8_t *)t154) + 216);
        uint64_t t156 = gm_l1;
        if (!((uint64_t)(t156) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 254, 30);
        uint32_t t157 = (uint32_t)t156;
        void * t158 = gm_l0;
        void * t159 = GM_LD(void *, (((uint8_t *)t158) + 8));
        void * t160 = GM_LD(void *, ((uint8_t *)t159));
        uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)t159) + 8));
        uint64_t t162 = gm_l9;
        if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srcj26l5irr2klh, 254, 48);
        gm_b16_8 t163 = GM_LD(gm_b16_8, ((((uint8_t *)t160) + (uintptr_t)t162 * 424) + 368));
        gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
        uint64_t t165 = gm_l9;
        if (!((uint64_t)(t165) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 254, 75);
        uint32_t t166 = (uint32_t)t165;
        gm_t5g5vgung6h6s t167;
        GM_ST(uint32_t, (uint8_t *)&t167 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t167 + 28, 0);
        GM_ST(uint32_t, ((uint8_t *)&t167 + 0), t157);
        GM_ST(gm_b16_8, ((uint8_t *)&t167 + 8), t164);
        GM_ST(uint32_t, ((uint8_t *)&t167 + 24), t166);
        gm_b0_1 t168 = gm_f_push_gqnnrfd((void *)NULL, cx, NULL, t155, &t167);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t169 = gm_l0;
    void * t170 = (void *)(((uint8_t *)t169) + 256);
    uint32_t t171 = gm_l10;
    void * t172 = gm_l0;
    void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
    void * t174 = GM_LD(void *, ((uint8_t *)t173));
    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)t173) + 8));
    uint64_t t176 = gm_l1;
    if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srcj26l5irr2klh, 255, 24);
    uint32_t t177 = GM_LD(uint32_t, (((uint8_t *)t174) + (uintptr_t)t176 * 424));
    gm_tcc1rq4n1avb2 t178;
    GM_ST(uint32_t, ((uint8_t *)&t178 + 0), t171);
    GM_ST(uint32_t, ((uint8_t *)&t178 + 4), t177);
    gm_b0_1 t179 = gm_f_push_sgikgd8((void *)NULL, cx, NULL, t170, t178);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t180 = gm_l0;
    void * t181 = (void *)((uint8_t *)&F.l11);
    void * t182 = gm_l3;
    uint64_t t183 = gm_l9;
    void * t184 = gm_l4;
    gm_b0_1 t185 = gm_f_optimize_fn_pah7mp1((void *)NULL, cx, NULL, t180, t181, t182, t183, t184);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t186 = gm_l0;
        void * t187 = GM_LD(void *, (((uint8_t *)t186) + 8));
        void * t188 = GM_LD(void *, ((uint8_t *)t187));
        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)t187) + 8));
        uint64_t t190 = gm_l9;
        if ((uintptr_t)t190 >= (uintptr_t)(t189)) gm_trap_index((uintptr_t)t190, t189, gm_srcj26l5irr2klh, 257, 5);
        {
            void * t191 = gm_l0;
            void * t192 = GM_LD(void *, ((uint8_t *)t191));
            gm_t3mf58gv9kf3n t193 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)t192));
            gm_t3mf58gv9kf3n t194 = t193;
            gm_node wn195 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t194, .hctx = cx, .with_frame = &F.h, .with_label = 3, .result = (void *)&F.w3, .fw = NULL, .next = cx};
            void * t198 = (void *)((uint8_t *)&F.l11);
            gm_f_copy_fn_9fqg1m9_sso7d0d((void *)&gm_l15, (void *)NULL, (&wn195), NULL, t198);
            if (gm_unw.kind) {
                goto gm_ll197;
            }
        }
        goto gm_ls199;
gm_ll197:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 3) {
        gm_unw.kind = GM_NONE; goto we196; }
        goto gm_lad;
gm_ls199:;
gm_lb10:;
        F.w3 = gm_l15;
we196:;
        gm_l15 = F.w3;
        memmove((((uint8_t *)t188) + (uintptr_t)t190 * 424), ((uint8_t *)&gm_l15), 424);
    }
    void * t200 = gm_l0;
    uint64_t t201 = gm_l9;
    void * t202 = gm_l0;
    void * t203 = GM_LD(void *, (((uint8_t *)t202) + 8));
    void * t204 = GM_LD(void *, ((uint8_t *)t203));
    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + 8));
    uint64_t t206 = gm_l9;
    if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_srcj26l5irr2klh, 258, 20);
    void * t207 = (void *)(((uint8_t *)t204) + (uintptr_t)t206 * 424);
    gm_f_finished_0clq9ft(t200, t201, t207);
    uint32_t t208 = gm_l10;
    gm_t9805qtonbsag t209;
    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t209), t208);
    ((uint8_t *)&t209)[4] = 1;
    F.ret = t209;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_copy_for_81bm97m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, void * a4) {
    struct gm_fr_copy_for_81bm97m F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* c */
    gm_b16_8 gm_l2; /* facts */
    void * gm_l3; /* opts */
    void * gm_l4; /* text */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t5g5vgung6h6s gm_l7; /* x */
    void * gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    uint32_t gm_l10; /* s */
    GM_STACK_CHECK(&F, 2819u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_t05bfjdquj5n0 gm_l14;
    gm_t05bfjdquj5n0 gm_l15;
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 216));
    gm_l5 = t13;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l6;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t19 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)t17) + (uintptr_t)t19 * 32), 32);
                        uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                        uint64_t t21 = (uint64_t)t20;
                        uint64_t t22 = gm_l1;
                        uint8_t t23 = (!(t21 == t22));
                        if (t23) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                            gm_b16_8 t25 = gm_l2;
                            uint8_t t26 = gm_f_same_facts_cqlptje(t24, t25);
                            uint8_t t27 = (uint8_t)!t26;
                            gm_l12 = t27;
                        }
                        uint8_t t28 = gm_l12;
                        if (t28) {
                            goto gm_lb3;
                        }
                        void * t29 = gm_l0;
                        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 176));
                        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 176) + 8));
                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 24));
                        if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srcj26l5irr2klh, 236, 9);
                        void * t33 = (void *)(((uint8_t *)t30) + (uintptr_t)t32 * 4);
                        gm_l8 = t33;
                        void * t34 = gm_l8;
                        void * t35 = gm_l8;
                        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)t35));
                        uint32_t r37; bool o38 = __builtin_add_overflow(t36, ((uint32_t)1ULL), &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 236, 9);
                        uint32_t t39 = r37;
                        GM_ST(uint32_t, ((uint8_t *)t34), t39);
                        void * t40 = gm_l0;
                        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 8));
                        void * t42 = GM_LD(void *, ((uint8_t *)t41));
                        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t41) + 8));
                        uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 24));
                        if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcj26l5irr2klh, 237, 16);
                        uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t44 * 424));
                        gm_t9805qtonbsag t46;
                        GM_ST(uint8_t, (uint8_t *)&t46 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t46 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t46), t45);
                        ((uint8_t *)&t46)[4] = 1;
                        F.ret = t46;
                        goto gm_fret;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 234, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l6;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t48;
        }
    }
gm_lb1:;
    void * t49 = gm_l0;
    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 56));
    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 56) + 8));
    uint64_t t52 = gm_l1;
    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcj26l5irr2klh, 239, 8);
    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
    uint8_t t54 = (t53 > ((uint64_t)600ULL));
    if (t54) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t55 = gm_l0;
        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 304));
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 56));
        uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 56) + 8));
        uint64_t t60 = gm_l1;
        if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srcj26l5irr2klh, 239, 43);
        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8));
        uint64_t r62; bool o63 = __builtin_add_overflow(t56, t61, &r62);
        if (o63) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 239, 33);
        uint64_t t64 = r62;
        void * t65 = gm_l0;
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t65) + 296));
        if (((uint64_t)5ULL) == 0) gm_trap("division by zero", gm_srcj26l5irr2klh, 239, 69);
        uint64_t t67 = (uint64_t)(t66 / ((uint64_t)5ULL));
        uint64_t r68; bool o69 = __builtin_add_overflow(((uint64_t)4000ULL), t67, &r68);
        if (o69) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 239, 55);
        uint64_t t70 = r68;
        uint8_t t71 = (t64 > t70);
        gm_l13 = t71;
    }
    uint8_t t72 = gm_l13;
    if (t72) {
        gm_t9805qtonbsag t73;
        memset(&t73, 0, sizeof t73);
        F.ret = t73;
        goto gm_fret;
    }
    void * t74 = gm_l0;
    void * t75 = gm_l0;
    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 304));
    void * t77 = gm_l0;
    void * t78 = GM_LD(void *, (((uint8_t *)t77) + 56));
    uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t77) + 56) + 8));
    uint64_t t80 = gm_l1;
    if ((uintptr_t)t80 >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)t80, t79, gm_srcj26l5irr2klh, 240, 16);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)t78) + (uintptr_t)t80 * 8));
    uint64_t r82; bool o83 = __builtin_add_overflow(t76, t81, &r82);
    if (o83) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 240, 5);
    uint64_t t84 = r82;
    GM_ST(uint64_t, (((uint8_t *)t74) + 304), t84);
    void * t85 = gm_l0;
    void * t86 = GM_LD(void *, (((uint8_t *)t85) + 8));
    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
    gm_l9 = t87;
    {
        void * t88 = gm_l0;
        void * t89 = GM_LD(void *, ((uint8_t *)t88));
        void * t90 = gm_l0;
        void * t91 = GM_LD(void *, ((uint8_t *)t90));
        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 16));
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 16) + 8));
        void * t94 = gm_l0;
        void * t95 = GM_LD(void *, (((uint8_t *)t94) + 8));
        void * t96 = GM_LD(void *, ((uint8_t *)t95));
        uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t95) + 8));
        uint64_t t98 = gm_l1;
        if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srcj26l5irr2klh, 242, 41);
        uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)t96) + (uintptr_t)t98 * 424));
        if ((uintptr_t)t99 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t99, t93, gm_srcj26l5irr2klh, 242, 32);
        gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t92) + (uintptr_t)t99 * 56));
        gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3ie6k8k763_4));
        gm_tmn7n0n9raou5 t102;
        GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)0ULL));
        gm_t72botj6mlufl t103;
        GM_ST(uint16_t, (uint8_t *)&t103 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 28, 0);
        GM_ST(uint8_t, (uint8_t *)&t103 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t103 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t100);
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t103 + 16), t102);
        GM_ST(uint8_t, ((uint8_t *)&t103 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t103 + 25), ((uint8_t)0));
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 32), t101);
        GM_ST(uint8_t, ((uint8_t *)&t103 + 48), ((uint8_t)0));
        uint32_t t104 = gm_f_add_sym_fieqf8c_s8bq5vr((void *)NULL, cx, NULL, t89, &t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t104;
    }
    {
        void * t105 = gm_l0;
        void * t106 = GM_LD(void *, (((uint8_t *)t105) + 8));
        void * t107 = GM_LD(void *, ((uint8_t *)t106));
        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t106) + 8));
        uint64_t t109 = gm_l1;
        if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srcj26l5irr2klh, 243, 10);
        void * t110 = (void *)(((uint8_t *)t107) + (uintptr_t)t109 * 424);
        gm_t05bfjdquj5n0 t111;
        gm_f_copy_fn_9fqg1m9_s8bq5vr((void *)&t111, (void *)NULL, cx, NULL, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t111;
    }
    uint32_t t112 = gm_l10;
    GM_ST(uint32_t, ((uint8_t *)&F.l11), t112);
    void * t113 = (void *)(((uint8_t *)&F.l11) + 368);
    gm_b16_8 t114 = gm_l2;
    gm_b0_1 t115 = gm_f_extend_e97ojtm_s8bq5vr((void *)NULL, cx, NULL, t113, t114);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t116 = gm_l0;
        void * t117 = GM_LD(void *, (((uint8_t *)t116) + 8));
        {
            void * t118 = gm_l0;
            void * t119 = GM_LD(void *, ((uint8_t *)t118));
            gm_t3mf58gv9kf3n t120 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)t119));
            gm_t3mf58gv9kf3n t121 = t120;
            gm_node wn122 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_s8bq5vr, .env = (void *)&t121, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            void * t125 = (void *)((uint8_t *)&F.l11);
            gm_f_copy_fn_9fqg1m9_s3ehn79((void *)&gm_l14, (void *)NULL, (&wn122), NULL, t125);
            if (gm_unw.kind) {
                goto gm_ll124;
            }
        }
        goto gm_ls126;
gm_ll124:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we123; }
        goto gm_lad;
gm_ls126:;
gm_lb6:;
        F.w1 = gm_l14;
we123:;
        gm_l14 = F.w1;
        gm_b0_1 t127 = gm_f_push_tkh9h5k_s8bq5vr((void *)NULL, cx, NULL, t117, &(*(gm_t05bfjdquj5n0 *)((uint8_t *)&gm_l14)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t128 = gm_l0;
            uint64_t t129 = GM_LD(uint64_t, ((((uint8_t *)t128) + 16) + 8));
            uint32_t t130 = gm_l10;
            uint64_t t131 = (uint64_t)t130;
            uint8_t t132 = (t129 <= t131);
            if (!t132) {
                goto gm_lb7;
            }
            {
                void * t133 = gm_l0;
                void * t134 = (void *)(((uint8_t *)t133) + 16);
                gm_b0_1 t135 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t134, ((uint32_t)4294967295ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb9:;
        }
    }
gm_lb7:;
    void * t136 = gm_l0;
    void * t137 = GM_LD(void *, (((uint8_t *)t136) + 16));
    uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 16) + 8));
    uint32_t t139 = gm_l10;
    if ((uintptr_t)t139 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t139, t138, gm_srcj26l5irr2klh, 249, 5);
    uint64_t t140 = gm_l9;
    if (!((uint64_t)(t140) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 249, 18);
    uint32_t t141 = (uint32_t)t140;
    GM_ST(uint32_t, (((uint8_t *)t137) + (uintptr_t)t139 * 4), t141);
    void * t142 = gm_l0;
    void * t143 = (void *)(((uint8_t *)t142) + 56);
    gm_b0_1 t144 = gm_f_push_ucgmlo2_s8bq5vr((void *)NULL, cx, NULL, t143, ((uint64_t)18446744073709551615ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t145 = gm_l0;
    void * t146 = (void *)(((uint8_t *)t145) + 96);
    gm_b0_1 t147 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t146, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t148 = gm_l0;
    void * t149 = (void *)(((uint8_t *)t148) + 136);
    gm_b0_1 t150 = gm_f_push_vd1290p_s8bq5vr((void *)NULL, cx, NULL, t149, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t151 = gm_l0;
    void * t152 = (void *)(((uint8_t *)t151) + 176);
    gm_b0_1 t153 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t152, ((uint32_t)1ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t154 = gm_l0;
        void * t155 = (void *)(((uint8_t *)t154) + 216);
        uint64_t t156 = gm_l1;
        if (!((uint64_t)(t156) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 254, 30);
        uint32_t t157 = (uint32_t)t156;
        void * t158 = gm_l0;
        void * t159 = GM_LD(void *, (((uint8_t *)t158) + 8));
        void * t160 = GM_LD(void *, ((uint8_t *)t159));
        uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)t159) + 8));
        uint64_t t162 = gm_l9;
        if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srcj26l5irr2klh, 254, 48);
        gm_b16_8 t163 = GM_LD(gm_b16_8, ((((uint8_t *)t160) + (uintptr_t)t162 * 424) + 368));
        gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
        uint64_t t165 = gm_l9;
        if (!((uint64_t)(t165) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 254, 75);
        uint32_t t166 = (uint32_t)t165;
        gm_t5g5vgung6h6s t167;
        GM_ST(uint32_t, (uint8_t *)&t167 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t167 + 28, 0);
        GM_ST(uint32_t, ((uint8_t *)&t167 + 0), t157);
        GM_ST(gm_b16_8, ((uint8_t *)&t167 + 8), t164);
        GM_ST(uint32_t, ((uint8_t *)&t167 + 24), t166);
        gm_b0_1 t168 = gm_f_push_gqnnrfd_s8bq5vr((void *)NULL, cx, NULL, t155, &t167);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t169 = gm_l0;
    void * t170 = (void *)(((uint8_t *)t169) + 256);
    uint32_t t171 = gm_l10;
    void * t172 = gm_l0;
    void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
    void * t174 = GM_LD(void *, ((uint8_t *)t173));
    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)t173) + 8));
    uint64_t t176 = gm_l1;
    if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srcj26l5irr2klh, 255, 24);
    uint32_t t177 = GM_LD(uint32_t, (((uint8_t *)t174) + (uintptr_t)t176 * 424));
    gm_tcc1rq4n1avb2 t178;
    GM_ST(uint32_t, ((uint8_t *)&t178 + 0), t171);
    GM_ST(uint32_t, ((uint8_t *)&t178 + 4), t177);
    gm_b0_1 t179 = gm_f_push_sgikgd8_s8bq5vr((void *)NULL, cx, NULL, t170, t178);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t180 = gm_l0;
    void * t181 = (void *)((uint8_t *)&F.l11);
    void * t182 = gm_l3;
    uint64_t t183 = gm_l9;
    void * t184 = gm_l4;
    gm_b0_1 t185 = gm_f_optimize_fn_pah7mp1_s8bq5vr((void *)NULL, cx, NULL, t180, t181, t182, t183, t184);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t186 = gm_l0;
        void * t187 = GM_LD(void *, (((uint8_t *)t186) + 8));
        void * t188 = GM_LD(void *, ((uint8_t *)t187));
        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)t187) + 8));
        uint64_t t190 = gm_l9;
        if ((uintptr_t)t190 >= (uintptr_t)(t189)) gm_trap_index((uintptr_t)t190, t189, gm_srcj26l5irr2klh, 257, 5);
        {
            void * t191 = gm_l0;
            void * t192 = GM_LD(void *, ((uint8_t *)t191));
            gm_t3mf58gv9kf3n t193 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)t192));
            gm_t3mf58gv9kf3n t194 = t193;
            gm_node wn195 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_s8bq5vr, .env = (void *)&t194, .hctx = cx, .with_frame = &F.h, .with_label = 3, .result = (void *)&F.w3, .fw = NULL, .next = cx};
            void * t198 = (void *)((uint8_t *)&F.l11);
            gm_f_copy_fn_9fqg1m9_s3ehn79((void *)&gm_l15, (void *)NULL, (&wn195), NULL, t198);
            if (gm_unw.kind) {
                goto gm_ll197;
            }
        }
        goto gm_ls199;
gm_ll197:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 3) {
        gm_unw.kind = GM_NONE; goto we196; }
        goto gm_lad;
gm_ls199:;
gm_lb10:;
        F.w3 = gm_l15;
we196:;
        gm_l15 = F.w3;
        memmove((((uint8_t *)t188) + (uintptr_t)t190 * 424), ((uint8_t *)&gm_l15), 424);
    }
    void * t200 = gm_l0;
    uint64_t t201 = gm_l9;
    void * t202 = gm_l0;
    void * t203 = GM_LD(void *, (((uint8_t *)t202) + 8));
    void * t204 = GM_LD(void *, ((uint8_t *)t203));
    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + 8));
    uint64_t t206 = gm_l9;
    if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_srcj26l5irr2klh, 258, 20);
    void * t207 = (void *)(((uint8_t *)t204) + (uintptr_t)t206 * 424);
    gm_f_finished_0clq9ft(t200, t201, t207);
    uint32_t t208 = gm_l10;
    gm_t9805qtonbsag t209;
    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t209), t208);
    ((uint8_t *)&t209)[4] = 1;
    F.ret = t209;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_copy_for_81bm97m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, void * a4) {
    struct gm_fr_copy_for_81bm97m F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* c */
    gm_b16_8 gm_l2; /* facts */
    void * gm_l3; /* opts */
    void * gm_l4; /* text */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t5g5vgung6h6s gm_l7; /* x */
    void * gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    uint32_t gm_l10; /* s */
    GM_STACK_CHECK(&F, 2819u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_t05bfjdquj5n0 gm_l14;
    gm_t05bfjdquj5n0 gm_l15;
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 216));
    gm_l5 = t13;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l6;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t19 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)t17) + (uintptr_t)t19 * 32), 32);
                        uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                        uint64_t t21 = (uint64_t)t20;
                        uint64_t t22 = gm_l1;
                        uint8_t t23 = (!(t21 == t22));
                        if (t23) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                            gm_b16_8 t25 = gm_l2;
                            uint8_t t26 = gm_f_same_facts_cqlptje(t24, t25);
                            uint8_t t27 = (uint8_t)!t26;
                            gm_l12 = t27;
                        }
                        uint8_t t28 = gm_l12;
                        if (t28) {
                            goto gm_lb3;
                        }
                        void * t29 = gm_l0;
                        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 176));
                        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 176) + 8));
                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 24));
                        if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srcj26l5irr2klh, 236, 9);
                        void * t33 = (void *)(((uint8_t *)t30) + (uintptr_t)t32 * 4);
                        gm_l8 = t33;
                        void * t34 = gm_l8;
                        void * t35 = gm_l8;
                        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)t35));
                        uint32_t r37; bool o38 = __builtin_add_overflow(t36, ((uint32_t)1ULL), &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 236, 9);
                        uint32_t t39 = r37;
                        GM_ST(uint32_t, ((uint8_t *)t34), t39);
                        void * t40 = gm_l0;
                        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 8));
                        void * t42 = GM_LD(void *, ((uint8_t *)t41));
                        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t41) + 8));
                        uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 24));
                        if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcj26l5irr2klh, 237, 16);
                        uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t44 * 424));
                        gm_t9805qtonbsag t46;
                        GM_ST(uint8_t, (uint8_t *)&t46 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t46 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t46), t45);
                        ((uint8_t *)&t46)[4] = 1;
                        F.ret = t46;
                        goto gm_fret;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 234, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l6;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t48;
        }
    }
gm_lb1:;
    void * t49 = gm_l0;
    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 56));
    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 56) + 8));
    uint64_t t52 = gm_l1;
    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcj26l5irr2klh, 239, 8);
    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
    uint8_t t54 = (t53 > ((uint64_t)600ULL));
    if (t54) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t55 = gm_l0;
        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 304));
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 56));
        uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 56) + 8));
        uint64_t t60 = gm_l1;
        if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srcj26l5irr2klh, 239, 43);
        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8));
        uint64_t r62; bool o63 = __builtin_add_overflow(t56, t61, &r62);
        if (o63) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 239, 33);
        uint64_t t64 = r62;
        void * t65 = gm_l0;
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t65) + 296));
        if (((uint64_t)5ULL) == 0) gm_trap("division by zero", gm_srcj26l5irr2klh, 239, 69);
        uint64_t t67 = (uint64_t)(t66 / ((uint64_t)5ULL));
        uint64_t r68; bool o69 = __builtin_add_overflow(((uint64_t)4000ULL), t67, &r68);
        if (o69) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 239, 55);
        uint64_t t70 = r68;
        uint8_t t71 = (t64 > t70);
        gm_l13 = t71;
    }
    uint8_t t72 = gm_l13;
    if (t72) {
        gm_t9805qtonbsag t73;
        memset(&t73, 0, sizeof t73);
        F.ret = t73;
        goto gm_fret;
    }
    void * t74 = gm_l0;
    void * t75 = gm_l0;
    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 304));
    void * t77 = gm_l0;
    void * t78 = GM_LD(void *, (((uint8_t *)t77) + 56));
    uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t77) + 56) + 8));
    uint64_t t80 = gm_l1;
    if ((uintptr_t)t80 >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)t80, t79, gm_srcj26l5irr2klh, 240, 16);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)t78) + (uintptr_t)t80 * 8));
    uint64_t r82; bool o83 = __builtin_add_overflow(t76, t81, &r82);
    if (o83) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 240, 5);
    uint64_t t84 = r82;
    GM_ST(uint64_t, (((uint8_t *)t74) + 304), t84);
    void * t85 = gm_l0;
    void * t86 = GM_LD(void *, (((uint8_t *)t85) + 8));
    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
    gm_l9 = t87;
    {
        void * t88 = gm_l0;
        void * t89 = GM_LD(void *, ((uint8_t *)t88));
        void * t90 = gm_l0;
        void * t91 = GM_LD(void *, ((uint8_t *)t90));
        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 16));
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 16) + 8));
        void * t94 = gm_l0;
        void * t95 = GM_LD(void *, (((uint8_t *)t94) + 8));
        void * t96 = GM_LD(void *, ((uint8_t *)t95));
        uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t95) + 8));
        uint64_t t98 = gm_l1;
        if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srcj26l5irr2klh, 242, 41);
        uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)t96) + (uintptr_t)t98 * 424));
        if ((uintptr_t)t99 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t99, t93, gm_srcj26l5irr2klh, 242, 32);
        gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t92) + (uintptr_t)t99 * 56));
        gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3ie6k8k763_4));
        gm_tmn7n0n9raou5 t102;
        GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)0ULL));
        gm_t72botj6mlufl t103;
        GM_ST(uint16_t, (uint8_t *)&t103 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 28, 0);
        GM_ST(uint8_t, (uint8_t *)&t103 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t103 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t100);
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t103 + 16), t102);
        GM_ST(uint8_t, ((uint8_t *)&t103 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t103 + 25), ((uint8_t)0));
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 32), t101);
        GM_ST(uint8_t, ((uint8_t *)&t103 + 48), ((uint8_t)0));
        uint32_t t104 = gm_f_add_sym_fieqf8c_sso7d0d((void *)NULL, cx, NULL, t89, &t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t104;
    }
    {
        void * t105 = gm_l0;
        void * t106 = GM_LD(void *, (((uint8_t *)t105) + 8));
        void * t107 = GM_LD(void *, ((uint8_t *)t106));
        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t106) + 8));
        uint64_t t109 = gm_l1;
        if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srcj26l5irr2klh, 243, 10);
        void * t110 = (void *)(((uint8_t *)t107) + (uintptr_t)t109 * 424);
        gm_t05bfjdquj5n0 t111;
        gm_f_copy_fn_9fqg1m9_sso7d0d((void *)&t111, (void *)NULL, cx, NULL, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t111;
    }
    uint32_t t112 = gm_l10;
    GM_ST(uint32_t, ((uint8_t *)&F.l11), t112);
    void * t113 = (void *)(((uint8_t *)&F.l11) + 368);
    gm_b16_8 t114 = gm_l2;
    gm_b0_1 t115 = gm_f_extend_e97ojtm_sso7d0d((void *)NULL, cx, NULL, t113, t114);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t116 = gm_l0;
        void * t117 = GM_LD(void *, (((uint8_t *)t116) + 8));
        {
            void * t118 = gm_l0;
            void * t119 = GM_LD(void *, ((uint8_t *)t118));
            gm_t3mf58gv9kf3n t120 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)t119));
            gm_t3mf58gv9kf3n t121 = t120;
            gm_node wn122 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_sso7d0d, .env = (void *)&t121, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            void * t125 = (void *)((uint8_t *)&F.l11);
            gm_f_copy_fn_9fqg1m9_s8bq5vr((void *)&gm_l14, (void *)NULL, (&wn122), NULL, t125);
            if (gm_unw.kind) {
                goto gm_ll124;
            }
        }
        goto gm_ls126;
gm_ll124:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we123; }
        goto gm_lad;
gm_ls126:;
gm_lb6:;
        F.w1 = gm_l14;
we123:;
        gm_l14 = F.w1;
        gm_b0_1 t127 = gm_f_push_tkh9h5k_sso7d0d((void *)NULL, cx, NULL, t117, &(*(gm_t05bfjdquj5n0 *)((uint8_t *)&gm_l14)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t128 = gm_l0;
            uint64_t t129 = GM_LD(uint64_t, ((((uint8_t *)t128) + 16) + 8));
            uint32_t t130 = gm_l10;
            uint64_t t131 = (uint64_t)t130;
            uint8_t t132 = (t129 <= t131);
            if (!t132) {
                goto gm_lb7;
            }
            {
                void * t133 = gm_l0;
                void * t134 = (void *)(((uint8_t *)t133) + 16);
                gm_b0_1 t135 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t134, ((uint32_t)4294967295ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb9:;
        }
    }
gm_lb7:;
    void * t136 = gm_l0;
    void * t137 = GM_LD(void *, (((uint8_t *)t136) + 16));
    uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 16) + 8));
    uint32_t t139 = gm_l10;
    if ((uintptr_t)t139 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t139, t138, gm_srcj26l5irr2klh, 249, 5);
    uint64_t t140 = gm_l9;
    if (!((uint64_t)(t140) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 249, 18);
    uint32_t t141 = (uint32_t)t140;
    GM_ST(uint32_t, (((uint8_t *)t137) + (uintptr_t)t139 * 4), t141);
    void * t142 = gm_l0;
    void * t143 = (void *)(((uint8_t *)t142) + 56);
    gm_b0_1 t144 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t143, ((uint64_t)18446744073709551615ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t145 = gm_l0;
    void * t146 = (void *)(((uint8_t *)t145) + 96);
    gm_b0_1 t147 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t146, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t148 = gm_l0;
    void * t149 = (void *)(((uint8_t *)t148) + 136);
    gm_b0_1 t150 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t149, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t151 = gm_l0;
    void * t152 = (void *)(((uint8_t *)t151) + 176);
    gm_b0_1 t153 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t152, ((uint32_t)1ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t154 = gm_l0;
        void * t155 = (void *)(((uint8_t *)t154) + 216);
        uint64_t t156 = gm_l1;
        if (!((uint64_t)(t156) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 254, 30);
        uint32_t t157 = (uint32_t)t156;
        void * t158 = gm_l0;
        void * t159 = GM_LD(void *, (((uint8_t *)t158) + 8));
        void * t160 = GM_LD(void *, ((uint8_t *)t159));
        uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)t159) + 8));
        uint64_t t162 = gm_l9;
        if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srcj26l5irr2klh, 254, 48);
        gm_b16_8 t163 = GM_LD(gm_b16_8, ((((uint8_t *)t160) + (uintptr_t)t162 * 424) + 368));
        gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
        uint64_t t165 = gm_l9;
        if (!((uint64_t)(t165) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 254, 75);
        uint32_t t166 = (uint32_t)t165;
        gm_t5g5vgung6h6s t167;
        GM_ST(uint32_t, (uint8_t *)&t167 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t167 + 28, 0);
        GM_ST(uint32_t, ((uint8_t *)&t167 + 0), t157);
        GM_ST(gm_b16_8, ((uint8_t *)&t167 + 8), t164);
        GM_ST(uint32_t, ((uint8_t *)&t167 + 24), t166);
        gm_b0_1 t168 = gm_f_push_gqnnrfd_sso7d0d((void *)NULL, cx, NULL, t155, &t167);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t169 = gm_l0;
    void * t170 = (void *)(((uint8_t *)t169) + 256);
    uint32_t t171 = gm_l10;
    void * t172 = gm_l0;
    void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
    void * t174 = GM_LD(void *, ((uint8_t *)t173));
    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)t173) + 8));
    uint64_t t176 = gm_l1;
    if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srcj26l5irr2klh, 255, 24);
    uint32_t t177 = GM_LD(uint32_t, (((uint8_t *)t174) + (uintptr_t)t176 * 424));
    gm_tcc1rq4n1avb2 t178;
    GM_ST(uint32_t, ((uint8_t *)&t178 + 0), t171);
    GM_ST(uint32_t, ((uint8_t *)&t178 + 4), t177);
    gm_b0_1 t179 = gm_f_push_sgikgd8_sso7d0d((void *)NULL, cx, NULL, t170, t178);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t180 = gm_l0;
    void * t181 = (void *)((uint8_t *)&F.l11);
    void * t182 = gm_l3;
    uint64_t t183 = gm_l9;
    void * t184 = gm_l4;
    gm_b0_1 t185 = gm_f_optimize_fn_pah7mp1_sso7d0d((void *)NULL, cx, NULL, t180, t181, t182, t183, t184);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t186 = gm_l0;
        void * t187 = GM_LD(void *, (((uint8_t *)t186) + 8));
        void * t188 = GM_LD(void *, ((uint8_t *)t187));
        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)t187) + 8));
        uint64_t t190 = gm_l9;
        if ((uintptr_t)t190 >= (uintptr_t)(t189)) gm_trap_index((uintptr_t)t190, t189, gm_srcj26l5irr2klh, 257, 5);
        {
            void * t191 = gm_l0;
            void * t192 = GM_LD(void *, ((uint8_t *)t191));
            gm_t3mf58gv9kf3n t193 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)t192));
            gm_t3mf58gv9kf3n t194 = t193;
            gm_node wn195 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_sso7d0d, .env = (void *)&t194, .hctx = cx, .with_frame = &F.h, .with_label = 3, .result = (void *)&F.w3, .fw = NULL, .next = cx};
            void * t198 = (void *)((uint8_t *)&F.l11);
            gm_f_copy_fn_9fqg1m9_s8bq5vr((void *)&gm_l15, (void *)NULL, (&wn195), NULL, t198);
            if (gm_unw.kind) {
                goto gm_ll197;
            }
        }
        goto gm_ls199;
gm_ll197:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 3) {
        gm_unw.kind = GM_NONE; goto we196; }
        goto gm_lad;
gm_ls199:;
gm_lb10:;
        F.w3 = gm_l15;
we196:;
        gm_l15 = F.w3;
        memmove((((uint8_t *)t188) + (uintptr_t)t190 * 424), ((uint8_t *)&gm_l15), 424);
    }
    void * t200 = gm_l0;
    uint64_t t201 = gm_l9;
    void * t202 = gm_l0;
    void * t203 = GM_LD(void *, (((uint8_t *)t202) + 8));
    void * t204 = GM_LD(void *, ((uint8_t *)t203));
    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + 8));
    uint64_t t206 = gm_l9;
    if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_srcj26l5irr2klh, 258, 20);
    void * t207 = (void *)(((uint8_t *)t204) + (uintptr_t)t206 * 424);
    gm_f_finished_0clq9ft(t200, t201, t207);
    uint32_t t208 = gm_l10;
    gm_t9805qtonbsag t209;
    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t209), t208);
    ((uint8_t *)&t209)[4] = 1;
    F.ret = t209;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_fn_hsff53e(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1) {
    struct gm_fr_fn_hsff53e F;
    uint32_t gm_l0; /* c */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* i */
    int64_t gm_l3; /* off */
    gm_tcqqnfnaj40fd gm_l4; /* found */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tgbk6guhht10s gm_l8; /* y */
    GM_STACK_CHECK(&F, 783u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l9;
    int64_t gm_l10;
    void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l1));
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 8));
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l1));
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 88));
    uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 88) + 8));
    uint32_t t21 = gm_l0;
    if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcj26l5irr2klh, 132, 21);
    void * t22 = GM_LD(void *, (((uint8_t *)t19) + (uintptr_t)t21 * 88));
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t19) + (uintptr_t)t21 * 88) + 8));
    uint64_t t24 = gm_l1;
    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcj26l5irr2klh, 132, 21);
    uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)t22) + (uintptr_t)t24 * 4));
    if ((uintptr_t)t25 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t25, t17, gm_srcj26l5irr2klh, 132, 15);
    void * t26 = (void *)(((uint8_t *)t16) + (uintptr_t)t25 * 40);
    gm_l2 = t26;
    {
        {
            void * t27 = gm_l2;
            gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t27));
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)44ULL));
            gm_t9qkh0rsooc8d t30;
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)47ULL));
            gm_t0am46iohlpol t31;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 0), t29);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 1), t30);
            uint8_t t32 = 0;
            if (gm_eqskds3peaki(((uint8_t *)&t31) + 0, ((uint8_t *)&t28))) t32 = 1;
            if (gm_eqskds3peaki(((uint8_t *)&t31) + 1, ((uint8_t *)&t28))) t32 = 1;
            uint8_t t33 = (uint8_t)(t32);
            if (!t33) {
                goto gm_lb2;
            }
            void * t34 = gm_l2;
            gm_t9qkh0rsooc8d t35 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t34) + 2));
            gm_t9qkh0rsooc8d t36 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_csu0hul0e35));
            uint8_t t37 = (gm_eqo89coao8kc(((uint8_t *)&t35), ((uint8_t *)&t36)));
            if (!t37) {
                goto gm_lb2;
            }
            void * t38 = gm_l2;
            uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t38) + 12));
            void * t40 = gm_l2;
            gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t40));
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&t41) + 0));
            uint8_t t43 = (uint8_t)((t42 == ((uint8_t)44ULL)));
            gm_t9qkh0rsooc8d t44;
            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)44ULL));
            if (t43) {
                gm_l9 = ((uint32_t)4294967295ULL);
            } else {
                void * t45 = gm_l2;
                uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t45) + 12));
                gm_l9 = t46;
            }
            uint32_t t47 = gm_l9;
            uint8_t t48 = ((t39 == t47));
            if (!t48) {
                goto gm_lb2;
            }
            void * t49 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l1));
            void * t50 = GM_LD(void *, (((uint8_t *)t49) + 8));
            uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 8) + 8));
            void * t52 = gm_l2;
            uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t52) + 8));
            if ((uintptr_t)t53 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t53, t51, gm_srcj26l5irr2klh, 133, 110);
            gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t50) + (uintptr_t)t53 * 40));
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&t54) + 0));
            uint8_t t56 = (uint8_t)((t55 == ((uint8_t)3ULL)));
            if (!t56) {
                goto gm_lb2;
            }
            void * t57 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l1));
            void * t58 = GM_LD(void *, (((uint8_t *)t57) + 8));
            uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 8) + 8));
            void * t60 = gm_l2;
            uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)t60) + 8));
            if ((uintptr_t)t61 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t61, t59, gm_srcj26l5irr2klh, 133, 137);
            uint32_t t62 = GM_LD(uint32_t, ((((uint8_t *)t58) + (uintptr_t)t61 * 40) + 20));
            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l8) + 20));
            uint8_t t64 = ((t62 == t63));
            if (!t64) {
                goto gm_lb2;
            }
            void * t65 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l1));
            void * t66 = GM_LD(void *, (((uint8_t *)t65) + 8));
            uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)t65) + 8) + 8));
            void * t68 = gm_l2;
            uint32_t t69 = GM_LD(uint32_t, (((uint8_t *)t68) + 8));
            if ((uintptr_t)t69 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t69, t67, gm_srcj26l5irr2klh, 134, 20);
            int64_t t70 = GM_LD(int64_t, ((((uint8_t *)t66) + (uintptr_t)t69 * 40) + 32));
            void * t71 = gm_l2;
            gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t71));
            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
            uint8_t t74 = (uint8_t)((t73 == ((uint8_t)44ULL)));
            gm_t9qkh0rsooc8d t75;
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)3ULL));
            gm_t9qkh0rsooc8d t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)44ULL));
            if (t74) {
                void * t77 = gm_l2;
                int64_t t78 = GM_LD(int64_t, (((uint8_t *)t77) + 32));
                gm_l10 = t78;
            } else {
                gm_l10 = ((int64_t)0LL);
            }
            int64_t t79 = gm_l10;
            int64_t r80; bool o81 = __builtin_add_overflow(t70, t79, &r80);
            if (o81) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 134, 20);
            int64_t t82 = r80;
            int64_t t83 = GM_LD(int64_t, (((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l8) + 32));
            int64_t r84; bool o85 = __builtin_sub_overflow(t82, t83, &r84);
            if (o85) gm_trap("integer overflow in `-`", gm_srcj26l5irr2klh, 134, 20);
            int64_t t86 = r84;
            gm_l3 = t86;
            memset(&gm_l4, 0, sizeof gm_l4);
            void * t87 = gm_l2;
            gm_t9qkh0rsooc8d t88 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t87));
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&t88) + 0));
            uint8_t t90 = (uint8_t)((t89 == ((uint8_t)47ULL)));
            gm_t9qkh0rsooc8d t91;
            GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)47ULL));
            if (t90) {
                void * t92 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l0));
                void * t93 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l1));
                uint32_t t94 = gm_l0;
                uint64_t t95 = gm_l1;
                void * t96 = gm_l2;
                uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)t96) + 12));
                gm_f_code_in_b4mo83d((void *)&gm_l4, t92, t93, t94, t95, t97);
            } else {
                {
                    {
                        void * t98 = gm_l2;
                        uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)t98) + 16));
                        uint8_t t100 = (!(t99 == ((uint32_t)4294967295ULL)));
                        if (!t100) {
                            goto gm_lb4;
                        }
                        void * t101 = gm_l2;
                        gm_t9qkh0rsooc8d t102 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t101) + 1));
                        void * t103 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l0));
                        gm_t9qkh0rsooc8d t104 = gm_f_word_mt_3257cp9(t103);
                        uint8_t t105 = (gm_eqo89coao8kc(((uint8_t *)&t102), ((uint8_t *)&t104)));
                        if (!t105) {
                            goto gm_lb4;
                        }
                        void * t106 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l0));
                        void * t107 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l1));
                        void * t108 = gm_l2;
                        uint32_t t109 = GM_LD(uint32_t, (((uint8_t *)t108) + 16));
                        gm_f_code_at_ch0in08((void *)&gm_l4, t106, t107, t109);
                        goto gm_lb3;
                    }
gm_lb4:;
                }
gm_lb3:;
            }
            void * t110 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l7));
            gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)t110));
            gm_l5 = t111;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t112 = gm_l6;
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t114 = (t112 < t113);
                    if (!t114) {
                        goto gm_lb5;
                    }
                    {
                        void * t115 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t117 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t115) + (uintptr_t)t117 * 40), 40);
                                {
                                    {
                                        uint32_t t118 = GM_LD(uint32_t, ((uint8_t *)&F.l7));
                                        uint32_t t119 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l5));
                                        uint8_t t120 = ((t118 == t119));
                                        if (!t120) {
                                            goto gm_lb11;
                                        }
                                        int64_t t121 = GM_LD(int64_t, (((uint8_t *)&F.l7) + 8));
                                        int64_t t122 = GM_LD(int64_t, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l6));
                                        uint8_t t123 = ((t121 == t122));
                                        if (!t123) {
                                            goto gm_lb11;
                                        }
                                        int64_t t124 = GM_LD(int64_t, (((uint8_t *)&F.l7) + 16));
                                        int64_t t125 = gm_l3;
                                        uint8_t t126 = ((t124 == t125));
                                        if (!t126) {
                                            goto gm_lb11;
                                        }
                                        memset(&gm_l4, 0, sizeof gm_l4);
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 137, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t127 = gm_l6;
                    uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t128;
                }
            }
gm_lb5:;
            {
                {
                    uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
                    if (!t129) {
                        goto gm_lb13;
                    }
                    gm_tgbk6guhht10s t130 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l4));
                    gm_l8 = t130;
                    void * t131 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l7));
                    uint32_t t132 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l5));
                    int64_t t133 = GM_LD(int64_t, ((uint8_t *)&((struct gm_fr_learn_final_r6pnk0g *)((&F.h)->up))->l6));
                    int64_t t134 = gm_l3;
                    uint32_t t135 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                    int64_t t136 = GM_LD(int64_t, (((uint8_t *)&gm_l8) + 8));
                    gm_togk3mbep1tht t137;
                    GM_ST(uint32_t, (uint8_t *)&t137 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 28, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t137 + 0), t132);
                    GM_ST(int64_t, ((uint8_t *)&t137 + 8), t133);
                    GM_ST(int64_t, ((uint8_t *)&t137 + 16), t134);
                    GM_ST(uint32_t, ((uint8_t *)&t137 + 24), t135);
                    GM_ST(int64_t, ((uint8_t *)&t137 + 32), t136);
                    gm_b0_1 t138 = gm_f_push_45lgflu((void *)NULL, cx, NULL, t131, &t137);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb12;
                }
gm_lb13:;
            }
gm_lb12:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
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
__attribute__((aligned(4))) uint8_t gm_f_fn_onqnqla(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1) {
    struct gm_fr_fn_onqnqla F;
    uint32_t gm_l0; /* c */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* i */
    int64_t gm_l3; /* d */
    GM_STACK_CHECK(&F, 582u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l1));
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
    void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l1));
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 88));
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 88) + 8));
    uint32_t t23 = gm_l0;
    if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcj26l5irr2klh, 205, 21);
    void * t24 = GM_LD(void *, (((uint8_t *)t21) + (uintptr_t)t23 * 88));
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t21) + (uintptr_t)t23 * 88) + 8));
    uint64_t t26 = gm_l1;
    if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcj26l5irr2klh, 205, 21);
    uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
    if ((uintptr_t)t27 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t27, t19, gm_srcj26l5irr2klh, 205, 15);
    void * t28 = (void *)(((uint8_t *)t18) + (uintptr_t)t27 * 40);
    gm_l2 = t28;
    void * t29 = gm_l2;
    {
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)44ULL));
            if (!t31) {
                goto gm_lb2;
            }
            gm_closure t32 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l6));
            void * t33 = gm_l2;
            uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)t33) + 8));
            gm_closure t35 = t32;
            gm_node *ccx36 = t35.cx;
            void * t37 = t35.code;
            uint8_t t38;
            if (GM_PTR_TAGGED(t37)) {
                t38 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t37))(t34);
            } else {
                t38 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t37)(t35.env, ccx36, NULL, t34);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t39 = (uint8_t)!t38;
            if (t39) {
                void * t40 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l1));
                void * t41 = GM_LD(void *, (((uint8_t *)t40) + 8));
                uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 8) + 8));
                void * t43 = gm_l2;
                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t43) + 8));
                if ((uintptr_t)t44 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t44, t42, gm_srcj26l5irr2klh, 208, 44);
                gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t41) + (uintptr_t)t44 * 40));
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&t45) + 0));
                uint8_t t47 = (uint8_t)((t46 == ((uint8_t)3ULL)));
                gm_t9qkh0rsooc8d t48;
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)3ULL));
                if (t47) {
                    gm_l5 = ((uint8_t)1);
                } else {
                    int64_t t49 = GM_LD(int64_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l7));
                    uint8_t t50 = (t49 <= ((int64_t)1LL));
                    gm_l5 = t50;
                }
                uint8_t t51 = gm_l5;
                F.ret = t51;
                goto gm_fret;
            }
            void * t52 = gm_l2;
            uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t52) + 12));
            uint8_t t54 = (!(t53 == ((uint32_t)4294967295ULL)));
            if (t54) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t55 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l1));
            void * t56 = GM_LD(void *, (((uint8_t *)t55) + 8));
            uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 8) + 8));
            void * t58 = gm_l2;
            uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 8));
            if ((uintptr_t)t59 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t59, t57, gm_srcj26l5irr2klh, 210, 22);
            int64_t t60 = GM_LD(int64_t, ((((uint8_t *)t56) + (uintptr_t)t59 * 40) + 32));
            void * t61 = gm_l2;
            int64_t t62 = GM_LD(int64_t, (((uint8_t *)t61) + 32));
            int64_t r63; bool o64 = __builtin_add_overflow(t60, t62, &r63);
            if (o64) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 210, 22);
            int64_t t65 = r63;
            int64_t t66 = GM_LD(int64_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l5));
            int64_t r67; bool o68 = __builtin_sub_overflow(t65, t66, &r67);
            if (o68) gm_trap("integer overflow in `-`", gm_srcj26l5irr2klh, 210, 22);
            int64_t t69 = r67;
            gm_l3 = t69;
            {
                {
                    int64_t t70 = gm_l3;
                    uint8_t t71 = ((t70 == ((int64_t)0LL)));
                    if (!t71) {
                        goto gm_lb4;
                    }
                    void * t72 = gm_l2;
                    gm_t9qkh0rsooc8d t73 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t72) + 1));
                    void * t74 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l0));
                    gm_t9qkh0rsooc8d t75 = gm_f_word_mt_3257cp9(t74);
                    uint8_t t76 = (gm_eqo89coao8kc(((uint8_t *)&t73), ((uint8_t *)&t75)));
                    if (!t76) {
                        goto gm_lb4;
                    }
                    void * t77 = gm_l2;
                    uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)t77) + 16));
                    GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l16), t78);
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            int64_t t79 = gm_l3;
            void * t80 = gm_l2;
            gm_t9qkh0rsooc8d t81 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t80) + 1));
            uint64_t t82 = gm_f_mt_size_9s6dhbq(t81);
            if (!((uint64_t)(t82) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 212, 21);
            int64_t t83 = (int64_t)t82;
            int64_t r84; bool o85 = __builtin_add_overflow(t79, t83, &r84);
            if (o85) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 212, 17);
            int64_t t86 = r84;
            uint8_t t87 = (t86 <= ((int64_t)0LL));
            if (t87) {
                gm_l6 = ((uint8_t)1);
            } else {
                int64_t t88 = gm_l3;
                int64_t t89 = GM_LD(int64_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l15));
                uint8_t t90 = (t88 >= t89);
                gm_l6 = t90;
            }
            uint8_t t91 = gm_l6;
            gm_l4 = t91;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t93 = (uint8_t)(t92 == ((uint8_t)47ULL));
                    if (!t93) {
                        goto gm_lb7;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)48ULL));
                    if (!t95) {
                        goto gm_lb8;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                goto gm_lb5;
            }
gm_lb6:;
            void * t96 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l1));
            void * t97 = GM_LD(void *, (((uint8_t *)t96) + 8));
            uint64_t t98 = GM_LD(uint64_t, ((((uint8_t *)t96) + 8) + 8));
            void * t99 = gm_l2;
            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)t99) + 8));
            if ((uintptr_t)t100 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t100, t98, gm_srcj26l5irr2klh, 214, 37);
            gm_t9qkh0rsooc8d t101 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t97) + (uintptr_t)t100 * 40));
            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&t101) + 0));
            uint8_t t103 = (uint8_t)((t102 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t104;
            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)3ULL));
            if (t103) {
                gm_closure t105 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l6));
                void * t106 = gm_l2;
                uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t106) + 8));
                gm_closure t108 = t105;
                gm_node *ccx109 = t108.cx;
                void * t110 = t108.code;
                uint8_t t111;
                if (GM_PTR_TAGGED(t110)) {
                    t111 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t110))(t107);
                } else {
                    t111 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t110)(t108.env, ccx109, NULL, t107);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t112 = (uint8_t)!t111;
                gm_l7 = t112;
            } else {
                gm_l7 = ((uint8_t)0);
            }
            uint8_t t113 = gm_l7;
            gm_l4 = t113;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t115 = (uint8_t)(t114 == ((uint8_t)65ULL));
                    if (!t115) {
                        goto gm_lb11;
                    }
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)67ULL));
                    if (!t117) {
                        goto gm_lb12;
                    }
                    goto gm_lb10;
                }
gm_lb12:;
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)68ULL));
                    if (!t119) {
                        goto gm_lb13;
                    }
                    goto gm_lb10;
                }
gm_lb13:;
                {
                    uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t121 = (uint8_t)(t120 == ((uint8_t)69ULL));
                    if (!t121) {
                        goto gm_lb14;
                    }
                    goto gm_lb10;
                }
gm_lb14:;
                goto gm_lb9;
            }
gm_lb10:;
            int64_t t122 = GM_LD(int64_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l7));
            uint8_t t123 = (t122 <= ((int64_t)1LL));
            gm_l4 = t123;
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 206, 9);
    }
gm_lb1:;
    uint8_t t124 = gm_l4;
    F.ret = t124;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_pqlsl5b(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_it_dp9sbi5(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_is_it_dp9sbi5 F;
    uint32_t gm_l0; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (!(t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l1));
        void * t5 = GM_LD(void *, (((uint8_t *)t4) + 8));
        uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 8) + 8));
        uint32_t t7 = gm_l0;
        if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcj26l5irr2klh, 192, 54);
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t5) + (uintptr_t)t7 * 40));
        uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&t8) + 0));
        uint8_t t10 = (uint8_t)((t9 == ((uint8_t)3ULL)));
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)3ULL));
        gm_l2 = t10;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t12 = gm_l2;
    if (t12) {
        void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l1));
        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 8) + 8));
        uint32_t t16 = gm_l0;
        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcj26l5irr2klh, 192, 79);
        uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)t14) + (uintptr_t)t16 * 40) + 20));
        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_stored_at_5eiqc1u *)((&F.h)->up))->l4));
        uint8_t t19 = ((t17 == t18));
        gm_l1 = t19;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t20 = gm_l1;
    F.ret = t20;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_known_fn_i671kfs(void * a0, int64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_known_fn_i671kfs F;
    void * gm_l0; /* p */
    int64_t gm_l1; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 223u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    int64_t t2 = gm_l1;
    uint8_t t3 = (t2 < ((int64_t)0LL));
    if (t3) {
        gm_l3 = ((uint8_t)1);
    } else {
        int64_t t4 = gm_l1;
        if (!((int64_t)(t4) >= 0)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 82, 17);
        uint64_t t5 = (uint64_t)t4;
        void * t6 = gm_l0;
        uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 16) + 8));
        uint8_t t8 = (t5 >= t7);
        gm_l3 = t8;
    }
    uint8_t t9 = gm_l3;
    if (t9) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 16));
        uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 16) + 8));
        int64_t t13 = gm_l1;
        if (!((int64_t)(t13) >= 0)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 82, 55);
        uint64_t t14 = (uint64_t)t13;
        if ((uintptr_t)t14 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t14, t12, gm_srcj26l5irr2klh, 82, 47);
        uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t11) + (uintptr_t)t14 * 4));
        uint8_t t16 = ((t15 == ((uint32_t)4294967295ULL)));
        gm_l2 = t16;
    }
    uint8_t t17 = gm_l2;
    if (t17) {
        gm_tf5srh4mp4b3i t18;
        memset(&t18, 0, sizeof t18);
        F.ret = t18;
        goto gm_fret;
    }
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 16));
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 16) + 8));
    int64_t t22 = gm_l1;
    if (!((int64_t)(t22) >= 0)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 83, 19);
    uint64_t t23 = (uint64_t)t22;
    if ((uintptr_t)t23 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t23, t21, gm_srcj26l5irr2klh, 83, 11);
    uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t23 * 4));
    uint64_t t25 = (uint64_t)t24;
    gm_tf5srh4mp4b3i t26;
    GM_ST(uint8_t, (uint8_t *)&t26 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t26 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t26), t25);
    ((uint8_t *)&t26)[8] = 1;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_learn_final_r6pnk0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, int64_t a6, void * a7);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_rr8tcuh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint8_t a6, void * a7) {
    struct gm_fr_learn_rr8tcuh F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    uint32_t gm_l4; /* arg */
    uint32_t gm_l5; /* x */
    uint8_t gm_l6; /* value */
    void * gm_l7; /* facts */
    void * gm_l8; /* a */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_tgbk6guhht10s gm_l15; /* y */
    int64_t gm_l16; /* word */
    uint32_t gm_l17; /* context */
    GM_STACK_CHECK(&F, 1073u);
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
    uint8_t gm_l18;
    gm_tcqqnfnaj40fd gm_l19;
    void * t26 = gm_l1;
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
    uint32_t t29 = gm_l4;
    if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcj26l5irr2klh, 107, 11);
    void * t30 = (void *)(((uint8_t *)t27) + (uintptr_t)t29 * 40);
    gm_l8 = t30;
    void * t31 = gm_l8;
    {
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)6ULL));
            if (!t33) {
                goto gm_lb2;
            }
            void * t34 = gm_l1;
            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 368));
            gm_l9 = t35;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t36 = gm_l10;
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t38 = (t36 < t37);
                    if (!t38) {
                        goto gm_lb3;
                    }
                    {
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t41 = gm_l10;
                        {
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t39) + (uintptr_t)t41 * 40), 40);
                                uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                void * t43 = gm_l8;
                                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t43) + 20));
                                uint8_t t45 = ((t42 == t44));
                                if (t45) {
                                    void * t46 = gm_l7;
                                    uint32_t t47 = gm_l5;
                                    int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 8));
                                    int64_t t49 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 16));
                                    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 24));
                                    int64_t t51 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 32));
                                    gm_togk3mbep1tht t52;
                                    GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t52 + 28, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 0), t47);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 8), t48);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 16), t49);
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 24), t50);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 32), t51);
                                    gm_b0_1 t53 = gm_f_push_45lgflu((void *)NULL, cx, NULL, t46, &t52);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 110, 19);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t54 = gm_l10;
                    uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t55;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)43ULL));
            if (!t57) {
                goto gm_lb8;
            }
            void * t58 = gm_l8;
            uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 12));
            uint8_t t60 = (!(t59 == ((uint32_t)4294967295ULL)));
            if (t60) {
                gm_l18 = ((uint8_t)1);
            } else {
                void * t61 = gm_l1;
                void * t62 = GM_LD(void *, (((uint8_t *)t61) + 8));
                uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 8) + 8));
                void * t64 = gm_l8;
                uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t64) + 8));
                if ((uintptr_t)t65 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t65, t63, gm_srcj26l5irr2klh, 112, 35);
                gm_t9qkh0rsooc8d t66 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t62) + (uintptr_t)t65 * 40));
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&t66) + 0));
                uint8_t t68 = (uint8_t)(!(t67 == ((uint8_t)6ULL)));
                gm_t9qkh0rsooc8d t69;
                GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)6ULL));
                gm_l18 = t68;
            }
            uint8_t t70 = gm_l18;
            if (t70) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t71 = gm_l1;
            gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 368));
            gm_l12 = t72;
            gm_l13 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t73 = gm_l13;
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint8_t t75 = (t73 < t74);
                    if (!t75) {
                        goto gm_lb9;
                    }
                    {
                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint64_t t78 = gm_l13;
                        {
                            {
                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t76) + (uintptr_t)t78 * 40), 40);
                                {
                                    {
                                        uint32_t t79 = GM_LD(uint32_t, ((uint8_t *)&F.l14));
                                        void * t80 = gm_l1;
                                        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 8));
                                        uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 8) + 8));
                                        void * t83 = gm_l8;
                                        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)t83) + 8));
                                        if ((uintptr_t)t84 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t84, t82, gm_srcj26l5irr2klh, 113, 46);
                                        uint32_t t85 = GM_LD(uint32_t, ((((uint8_t *)t81) + (uintptr_t)t84 * 40) + 20));
                                        uint8_t t86 = ((t79 == t85));
                                        if (!t86) {
                                            goto gm_lb15;
                                        }
                                        int64_t t87 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 8));
                                        void * t88 = gm_l8;
                                        int64_t t89 = GM_LD(int64_t, (((uint8_t *)t88) + 32));
                                        uint8_t t90 = ((t87 == t89));
                                        if (!t90) {
                                            goto gm_lb15;
                                        }
                                        void * t91 = gm_l7;
                                        uint32_t t92 = gm_l5;
                                        int64_t t93 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 16));
                                        uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 24));
                                        int64_t t95 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 32));
                                        gm_togk3mbep1tht t96;
                                        GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t96 + 28, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t92);
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 8), ((int64_t)-1LL));
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 16), t93);
                                        GM_ST(uint32_t, ((uint8_t *)&t96 + 24), t94);
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 32), t95);
                                        gm_b0_1 t97 = gm_f_push_45lgflu((void *)NULL, cx, NULL, t91, &t96);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 113, 13);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t98 = gm_l13;
                    uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t99;
                }
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb8:;
        {
            {
                {
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)4ULL));
                    if (!t101) {
                        goto gm_lb18;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)3ULL));
                    if (!t103) {
                        goto gm_lb19;
                    }
                    goto gm_lb17;
                }
gm_lb19:;
                goto gm_lb16;
            }
gm_lb17:;
            void * t104 = gm_l8;
            gm_t9qkh0rsooc8d t105 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t104));
            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&t105) + 0));
            uint8_t t107 = (uint8_t)((t106 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t108;
            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)3ULL));
            if (t107) {
                void * t109 = gm_l0;
                void * t110 = GM_LD(void *, ((uint8_t *)t109));
                void * t111 = gm_l1;
                uint32_t t112 = gm_l2;
                uint64_t t113 = gm_l3;
                uint32_t t114 = gm_l4;
                uint32_t t115 = gm_l5;
                void * t116 = gm_l7;
                gm_b0_1 t117 = gm_f_learn_final_r6pnk0g((void *)NULL, cx, NULL, t110, t111, t112, t113, t114, t115, ((int64_t)-1LL), t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t118 = gm_l6;
            uint8_t t119 = (uint8_t)!t118;
            if (t119) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        void * t120 = gm_l0;
                        void * t121 = GM_LD(void *, ((uint8_t *)t120));
                        void * t122 = gm_l1;
                        uint32_t t123 = gm_l2;
                        uint64_t t124 = gm_l3;
                        uint32_t t125 = gm_l4;
                        gm_f_code_in_b4mo83d((void *)&gm_l19, t121, t122, t123, t124, t125);
                    }
                    uint8_t t126 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (!t126) {
                        goto gm_lb21;
                    }
                    gm_tgbk6guhht10s t127 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l19));
                    gm_l15 = t127;
                    {
                        void * t128 = gm_l7;
                        uint32_t t129 = gm_l5;
                        uint32_t t130 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                        int64_t t131 = GM_LD(int64_t, (((uint8_t *)&gm_l15) + 8));
                        gm_togk3mbep1tht t132;
                        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t132 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t132 + 0), t129);
                        GM_ST(int64_t, ((uint8_t *)&t132 + 8), ((int64_t)-1LL));
                        GM_ST(int64_t, ((uint8_t *)&t132 + 16), ((int64_t)0LL));
                        GM_ST(uint32_t, ((uint8_t *)&t132 + 24), t130);
                        GM_ST(int64_t, ((uint8_t *)&t132 + 32), t131);
                        gm_b0_1 t133 = gm_f_push_45lgflu((void *)NULL, cx, NULL, t128, &t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb20;
                }
gm_lb21:;
            }
gm_lb20:;
            void * t134 = gm_l8;
            gm_t9qkh0rsooc8d t135 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t134));
            uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&t135) + 0));
            uint8_t t137 = (uint8_t)(!(t136 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t138;
            GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)3ULL));
            if (t137) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t139 = gm_l0;
            void * t140 = GM_LD(void *, ((uint8_t *)t139));
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 352));
            if (!((uint64_t)(t141) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 120, 21);
            int64_t t142 = (int64_t)t141;
            gm_l16 = t142;
            void * t143 = gm_l0;
            void * t144 = GM_LD(void *, ((uint8_t *)t143));
            void * t145 = gm_l1;
            uint32_t t146 = gm_l2;
            uint64_t t147 = gm_l3;
            void * t148 = gm_l8;
            uint32_t t149 = GM_LD(uint32_t, (((uint8_t *)t148) + 20));
            void * t150 = gm_l8;
            int64_t t151 = GM_LD(int64_t, (((uint8_t *)t150) + 32));
            int64_t t152 = gm_l16;
            int64_t r153; bool o154 = __builtin_add_overflow(t151, t152, &r153);
            if (o154) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 121, 54);
            int64_t t155 = r153;
            uint32_t t156 = gm_f_stored_at_5eiqc1u(t144, t145, t146, t147, t149, t155);
            gm_l17 = t156;
            {
                {
                    uint32_t t157 = gm_l17;
                    uint8_t t158 = (!(t157 == ((uint32_t)4294967295ULL)));
                    if (!t158) {
                        goto gm_lb23;
                    }
                    void * t159 = gm_l1;
                    void * t160 = GM_LD(void *, (((uint8_t *)t159) + 8));
                    uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t159) + 8) + 8));
                    uint32_t t162 = gm_l17;
                    if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srcj26l5irr2klh, 122, 40);
                    gm_t9qkh0rsooc8d t163 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t160) + (uintptr_t)t162 * 40));
                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&t163) + 0));
                    uint8_t t165 = (uint8_t)((t164 == ((uint8_t)3ULL)));
                    if (!t165) {
                        goto gm_lb23;
                    }
                    void * t166 = gm_l0;
                    void * t167 = GM_LD(void *, ((uint8_t *)t166));
                    void * t168 = gm_l1;
                    uint32_t t169 = gm_l2;
                    uint64_t t170 = gm_l3;
                    uint32_t t171 = gm_l17;
                    uint32_t t172 = gm_l5;
                    int64_t t173 = gm_l16;
                    void * t174 = gm_l7;
                    gm_t9qkh0rsooc8d t175;
                    GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)3ULL));
                    gm_b0_1 t176 = gm_f_learn_final_r6pnk0g((void *)NULL, cx, NULL, t167, t168, t169, t170, t171, t172, t173, t174);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb22;
                }
gm_lb23:;
            }
gm_lb22:;
            goto gm_lb1;
        }
gm_lb16:;
        {
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 108, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_rr8tcuh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint8_t a6, void * a7) {
    struct gm_fr_learn_rr8tcuh F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    uint32_t gm_l4; /* arg */
    uint32_t gm_l5; /* x */
    uint8_t gm_l6; /* value */
    void * gm_l7; /* facts */
    void * gm_l8; /* a */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_tgbk6guhht10s gm_l15; /* y */
    int64_t gm_l16; /* word */
    uint32_t gm_l17; /* context */
    GM_STACK_CHECK(&F, 1073u);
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
    uint8_t gm_l18;
    gm_tcqqnfnaj40fd gm_l19;
    void * t26 = gm_l1;
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
    uint32_t t29 = gm_l4;
    if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcj26l5irr2klh, 107, 11);
    void * t30 = (void *)(((uint8_t *)t27) + (uintptr_t)t29 * 40);
    gm_l8 = t30;
    void * t31 = gm_l8;
    {
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)6ULL));
            if (!t33) {
                goto gm_lb2;
            }
            void * t34 = gm_l1;
            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 368));
            gm_l9 = t35;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t36 = gm_l10;
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t38 = (t36 < t37);
                    if (!t38) {
                        goto gm_lb3;
                    }
                    {
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t41 = gm_l10;
                        {
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t39) + (uintptr_t)t41 * 40), 40);
                                uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                void * t43 = gm_l8;
                                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t43) + 20));
                                uint8_t t45 = ((t42 == t44));
                                if (t45) {
                                    void * t46 = gm_l7;
                                    uint32_t t47 = gm_l5;
                                    int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 8));
                                    int64_t t49 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 16));
                                    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 24));
                                    int64_t t51 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 32));
                                    gm_togk3mbep1tht t52;
                                    GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t52 + 28, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 0), t47);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 8), t48);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 16), t49);
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 24), t50);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 32), t51);
                                    gm_b0_1 t53 = gm_f_push_45lgflu_s8bq5vr((void *)NULL, cx, NULL, t46, &t52);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 110, 19);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t54 = gm_l10;
                    uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t55;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)43ULL));
            if (!t57) {
                goto gm_lb8;
            }
            void * t58 = gm_l8;
            uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 12));
            uint8_t t60 = (!(t59 == ((uint32_t)4294967295ULL)));
            if (t60) {
                gm_l18 = ((uint8_t)1);
            } else {
                void * t61 = gm_l1;
                void * t62 = GM_LD(void *, (((uint8_t *)t61) + 8));
                uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 8) + 8));
                void * t64 = gm_l8;
                uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t64) + 8));
                if ((uintptr_t)t65 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t65, t63, gm_srcj26l5irr2klh, 112, 35);
                gm_t9qkh0rsooc8d t66 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t62) + (uintptr_t)t65 * 40));
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&t66) + 0));
                uint8_t t68 = (uint8_t)(!(t67 == ((uint8_t)6ULL)));
                gm_t9qkh0rsooc8d t69;
                GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)6ULL));
                gm_l18 = t68;
            }
            uint8_t t70 = gm_l18;
            if (t70) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t71 = gm_l1;
            gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 368));
            gm_l12 = t72;
            gm_l13 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t73 = gm_l13;
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint8_t t75 = (t73 < t74);
                    if (!t75) {
                        goto gm_lb9;
                    }
                    {
                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint64_t t78 = gm_l13;
                        {
                            {
                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t76) + (uintptr_t)t78 * 40), 40);
                                {
                                    {
                                        uint32_t t79 = GM_LD(uint32_t, ((uint8_t *)&F.l14));
                                        void * t80 = gm_l1;
                                        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 8));
                                        uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 8) + 8));
                                        void * t83 = gm_l8;
                                        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)t83) + 8));
                                        if ((uintptr_t)t84 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t84, t82, gm_srcj26l5irr2klh, 113, 46);
                                        uint32_t t85 = GM_LD(uint32_t, ((((uint8_t *)t81) + (uintptr_t)t84 * 40) + 20));
                                        uint8_t t86 = ((t79 == t85));
                                        if (!t86) {
                                            goto gm_lb15;
                                        }
                                        int64_t t87 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 8));
                                        void * t88 = gm_l8;
                                        int64_t t89 = GM_LD(int64_t, (((uint8_t *)t88) + 32));
                                        uint8_t t90 = ((t87 == t89));
                                        if (!t90) {
                                            goto gm_lb15;
                                        }
                                        void * t91 = gm_l7;
                                        uint32_t t92 = gm_l5;
                                        int64_t t93 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 16));
                                        uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 24));
                                        int64_t t95 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 32));
                                        gm_togk3mbep1tht t96;
                                        GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t96 + 28, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t92);
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 8), ((int64_t)-1LL));
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 16), t93);
                                        GM_ST(uint32_t, ((uint8_t *)&t96 + 24), t94);
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 32), t95);
                                        gm_b0_1 t97 = gm_f_push_45lgflu_s8bq5vr((void *)NULL, cx, NULL, t91, &t96);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 113, 13);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t98 = gm_l13;
                    uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t99;
                }
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb8:;
        {
            {
                {
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)4ULL));
                    if (!t101) {
                        goto gm_lb18;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)3ULL));
                    if (!t103) {
                        goto gm_lb19;
                    }
                    goto gm_lb17;
                }
gm_lb19:;
                goto gm_lb16;
            }
gm_lb17:;
            void * t104 = gm_l8;
            gm_t9qkh0rsooc8d t105 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t104));
            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&t105) + 0));
            uint8_t t107 = (uint8_t)((t106 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t108;
            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)3ULL));
            if (t107) {
                void * t109 = gm_l0;
                void * t110 = GM_LD(void *, ((uint8_t *)t109));
                void * t111 = gm_l1;
                uint32_t t112 = gm_l2;
                uint64_t t113 = gm_l3;
                uint32_t t114 = gm_l4;
                uint32_t t115 = gm_l5;
                void * t116 = gm_l7;
                gm_b0_1 t117 = gm_f_learn_final_r6pnk0g_s8bq5vr((void *)NULL, cx, NULL, t110, t111, t112, t113, t114, t115, ((int64_t)-1LL), t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t118 = gm_l6;
            uint8_t t119 = (uint8_t)!t118;
            if (t119) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        void * t120 = gm_l0;
                        void * t121 = GM_LD(void *, ((uint8_t *)t120));
                        void * t122 = gm_l1;
                        uint32_t t123 = gm_l2;
                        uint64_t t124 = gm_l3;
                        uint32_t t125 = gm_l4;
                        gm_f_code_in_b4mo83d((void *)&gm_l19, t121, t122, t123, t124, t125);
                    }
                    uint8_t t126 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (!t126) {
                        goto gm_lb21;
                    }
                    gm_tgbk6guhht10s t127 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l19));
                    gm_l15 = t127;
                    {
                        void * t128 = gm_l7;
                        uint32_t t129 = gm_l5;
                        uint32_t t130 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                        int64_t t131 = GM_LD(int64_t, (((uint8_t *)&gm_l15) + 8));
                        gm_togk3mbep1tht t132;
                        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t132 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t132 + 0), t129);
                        GM_ST(int64_t, ((uint8_t *)&t132 + 8), ((int64_t)-1LL));
                        GM_ST(int64_t, ((uint8_t *)&t132 + 16), ((int64_t)0LL));
                        GM_ST(uint32_t, ((uint8_t *)&t132 + 24), t130);
                        GM_ST(int64_t, ((uint8_t *)&t132 + 32), t131);
                        gm_b0_1 t133 = gm_f_push_45lgflu_s8bq5vr((void *)NULL, cx, NULL, t128, &t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb20;
                }
gm_lb21:;
            }
gm_lb20:;
            void * t134 = gm_l8;
            gm_t9qkh0rsooc8d t135 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t134));
            uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&t135) + 0));
            uint8_t t137 = (uint8_t)(!(t136 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t138;
            GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)3ULL));
            if (t137) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t139 = gm_l0;
            void * t140 = GM_LD(void *, ((uint8_t *)t139));
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 352));
            if (!((uint64_t)(t141) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 120, 21);
            int64_t t142 = (int64_t)t141;
            gm_l16 = t142;
            void * t143 = gm_l0;
            void * t144 = GM_LD(void *, ((uint8_t *)t143));
            void * t145 = gm_l1;
            uint32_t t146 = gm_l2;
            uint64_t t147 = gm_l3;
            void * t148 = gm_l8;
            uint32_t t149 = GM_LD(uint32_t, (((uint8_t *)t148) + 20));
            void * t150 = gm_l8;
            int64_t t151 = GM_LD(int64_t, (((uint8_t *)t150) + 32));
            int64_t t152 = gm_l16;
            int64_t r153; bool o154 = __builtin_add_overflow(t151, t152, &r153);
            if (o154) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 121, 54);
            int64_t t155 = r153;
            uint32_t t156 = gm_f_stored_at_5eiqc1u(t144, t145, t146, t147, t149, t155);
            gm_l17 = t156;
            {
                {
                    uint32_t t157 = gm_l17;
                    uint8_t t158 = (!(t157 == ((uint32_t)4294967295ULL)));
                    if (!t158) {
                        goto gm_lb23;
                    }
                    void * t159 = gm_l1;
                    void * t160 = GM_LD(void *, (((uint8_t *)t159) + 8));
                    uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t159) + 8) + 8));
                    uint32_t t162 = gm_l17;
                    if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srcj26l5irr2klh, 122, 40);
                    gm_t9qkh0rsooc8d t163 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t160) + (uintptr_t)t162 * 40));
                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&t163) + 0));
                    uint8_t t165 = (uint8_t)((t164 == ((uint8_t)3ULL)));
                    if (!t165) {
                        goto gm_lb23;
                    }
                    void * t166 = gm_l0;
                    void * t167 = GM_LD(void *, ((uint8_t *)t166));
                    void * t168 = gm_l1;
                    uint32_t t169 = gm_l2;
                    uint64_t t170 = gm_l3;
                    uint32_t t171 = gm_l17;
                    uint32_t t172 = gm_l5;
                    int64_t t173 = gm_l16;
                    void * t174 = gm_l7;
                    gm_t9qkh0rsooc8d t175;
                    GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)3ULL));
                    gm_b0_1 t176 = gm_f_learn_final_r6pnk0g_s8bq5vr((void *)NULL, cx, NULL, t167, t168, t169, t170, t171, t172, t173, t174);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb22;
                }
gm_lb23:;
            }
gm_lb22:;
            goto gm_lb1;
        }
gm_lb16:;
        {
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 108, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_rr8tcuh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint8_t a6, void * a7) {
    struct gm_fr_learn_rr8tcuh F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    uint32_t gm_l4; /* arg */
    uint32_t gm_l5; /* x */
    uint8_t gm_l6; /* value */
    void * gm_l7; /* facts */
    void * gm_l8; /* a */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_tgbk6guhht10s gm_l15; /* y */
    int64_t gm_l16; /* word */
    uint32_t gm_l17; /* context */
    GM_STACK_CHECK(&F, 1073u);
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
    uint8_t gm_l18;
    gm_tcqqnfnaj40fd gm_l19;
    void * t26 = gm_l1;
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
    uint32_t t29 = gm_l4;
    if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcj26l5irr2klh, 107, 11);
    void * t30 = (void *)(((uint8_t *)t27) + (uintptr_t)t29 * 40);
    gm_l8 = t30;
    void * t31 = gm_l8;
    {
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)6ULL));
            if (!t33) {
                goto gm_lb2;
            }
            void * t34 = gm_l1;
            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 368));
            gm_l9 = t35;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t36 = gm_l10;
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t38 = (t36 < t37);
                    if (!t38) {
                        goto gm_lb3;
                    }
                    {
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t41 = gm_l10;
                        {
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t39) + (uintptr_t)t41 * 40), 40);
                                uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                void * t43 = gm_l8;
                                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t43) + 20));
                                uint8_t t45 = ((t42 == t44));
                                if (t45) {
                                    void * t46 = gm_l7;
                                    uint32_t t47 = gm_l5;
                                    int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 8));
                                    int64_t t49 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 16));
                                    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 24));
                                    int64_t t51 = GM_LD(int64_t, (((uint8_t *)&F.l11) + 32));
                                    gm_togk3mbep1tht t52;
                                    GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t52 + 28, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 0), t47);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 8), t48);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 16), t49);
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 24), t50);
                                    GM_ST(int64_t, ((uint8_t *)&t52 + 32), t51);
                                    gm_b0_1 t53 = gm_f_push_45lgflu_sso7d0d((void *)NULL, cx, NULL, t46, &t52);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 110, 19);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t54 = gm_l10;
                    uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t55;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)43ULL));
            if (!t57) {
                goto gm_lb8;
            }
            void * t58 = gm_l8;
            uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 12));
            uint8_t t60 = (!(t59 == ((uint32_t)4294967295ULL)));
            if (t60) {
                gm_l18 = ((uint8_t)1);
            } else {
                void * t61 = gm_l1;
                void * t62 = GM_LD(void *, (((uint8_t *)t61) + 8));
                uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 8) + 8));
                void * t64 = gm_l8;
                uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t64) + 8));
                if ((uintptr_t)t65 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t65, t63, gm_srcj26l5irr2klh, 112, 35);
                gm_t9qkh0rsooc8d t66 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t62) + (uintptr_t)t65 * 40));
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&t66) + 0));
                uint8_t t68 = (uint8_t)(!(t67 == ((uint8_t)6ULL)));
                gm_t9qkh0rsooc8d t69;
                GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)6ULL));
                gm_l18 = t68;
            }
            uint8_t t70 = gm_l18;
            if (t70) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t71 = gm_l1;
            gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 368));
            gm_l12 = t72;
            gm_l13 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t73 = gm_l13;
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint8_t t75 = (t73 < t74);
                    if (!t75) {
                        goto gm_lb9;
                    }
                    {
                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint64_t t78 = gm_l13;
                        {
                            {
                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t76) + (uintptr_t)t78 * 40), 40);
                                {
                                    {
                                        uint32_t t79 = GM_LD(uint32_t, ((uint8_t *)&F.l14));
                                        void * t80 = gm_l1;
                                        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 8));
                                        uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 8) + 8));
                                        void * t83 = gm_l8;
                                        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)t83) + 8));
                                        if ((uintptr_t)t84 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t84, t82, gm_srcj26l5irr2klh, 113, 46);
                                        uint32_t t85 = GM_LD(uint32_t, ((((uint8_t *)t81) + (uintptr_t)t84 * 40) + 20));
                                        uint8_t t86 = ((t79 == t85));
                                        if (!t86) {
                                            goto gm_lb15;
                                        }
                                        int64_t t87 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 8));
                                        void * t88 = gm_l8;
                                        int64_t t89 = GM_LD(int64_t, (((uint8_t *)t88) + 32));
                                        uint8_t t90 = ((t87 == t89));
                                        if (!t90) {
                                            goto gm_lb15;
                                        }
                                        void * t91 = gm_l7;
                                        uint32_t t92 = gm_l5;
                                        int64_t t93 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 16));
                                        uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 24));
                                        int64_t t95 = GM_LD(int64_t, (((uint8_t *)&F.l14) + 32));
                                        gm_togk3mbep1tht t96;
                                        GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t96 + 28, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t92);
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 8), ((int64_t)-1LL));
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 16), t93);
                                        GM_ST(uint32_t, ((uint8_t *)&t96 + 24), t94);
                                        GM_ST(int64_t, ((uint8_t *)&t96 + 32), t95);
                                        gm_b0_1 t97 = gm_f_push_45lgflu_sso7d0d((void *)NULL, cx, NULL, t91, &t96);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 113, 13);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t98 = gm_l13;
                    uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t99;
                }
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb8:;
        {
            {
                {
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)4ULL));
                    if (!t101) {
                        goto gm_lb18;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)3ULL));
                    if (!t103) {
                        goto gm_lb19;
                    }
                    goto gm_lb17;
                }
gm_lb19:;
                goto gm_lb16;
            }
gm_lb17:;
            void * t104 = gm_l8;
            gm_t9qkh0rsooc8d t105 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t104));
            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&t105) + 0));
            uint8_t t107 = (uint8_t)((t106 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t108;
            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)3ULL));
            if (t107) {
                void * t109 = gm_l0;
                void * t110 = GM_LD(void *, ((uint8_t *)t109));
                void * t111 = gm_l1;
                uint32_t t112 = gm_l2;
                uint64_t t113 = gm_l3;
                uint32_t t114 = gm_l4;
                uint32_t t115 = gm_l5;
                void * t116 = gm_l7;
                gm_b0_1 t117 = gm_f_learn_final_r6pnk0g_sso7d0d((void *)NULL, cx, NULL, t110, t111, t112, t113, t114, t115, ((int64_t)-1LL), t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t118 = gm_l6;
            uint8_t t119 = (uint8_t)!t118;
            if (t119) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        void * t120 = gm_l0;
                        void * t121 = GM_LD(void *, ((uint8_t *)t120));
                        void * t122 = gm_l1;
                        uint32_t t123 = gm_l2;
                        uint64_t t124 = gm_l3;
                        uint32_t t125 = gm_l4;
                        gm_f_code_in_b4mo83d((void *)&gm_l19, t121, t122, t123, t124, t125);
                    }
                    uint8_t t126 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (!t126) {
                        goto gm_lb21;
                    }
                    gm_tgbk6guhht10s t127 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l19));
                    gm_l15 = t127;
                    {
                        void * t128 = gm_l7;
                        uint32_t t129 = gm_l5;
                        uint32_t t130 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                        int64_t t131 = GM_LD(int64_t, (((uint8_t *)&gm_l15) + 8));
                        gm_togk3mbep1tht t132;
                        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t132 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t132 + 0), t129);
                        GM_ST(int64_t, ((uint8_t *)&t132 + 8), ((int64_t)-1LL));
                        GM_ST(int64_t, ((uint8_t *)&t132 + 16), ((int64_t)0LL));
                        GM_ST(uint32_t, ((uint8_t *)&t132 + 24), t130);
                        GM_ST(int64_t, ((uint8_t *)&t132 + 32), t131);
                        gm_b0_1 t133 = gm_f_push_45lgflu_sso7d0d((void *)NULL, cx, NULL, t128, &t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb20;
                }
gm_lb21:;
            }
gm_lb20:;
            void * t134 = gm_l8;
            gm_t9qkh0rsooc8d t135 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t134));
            uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&t135) + 0));
            uint8_t t137 = (uint8_t)(!(t136 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t138;
            GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)3ULL));
            if (t137) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t139 = gm_l0;
            void * t140 = GM_LD(void *, ((uint8_t *)t139));
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 352));
            if (!((uint64_t)(t141) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 120, 21);
            int64_t t142 = (int64_t)t141;
            gm_l16 = t142;
            void * t143 = gm_l0;
            void * t144 = GM_LD(void *, ((uint8_t *)t143));
            void * t145 = gm_l1;
            uint32_t t146 = gm_l2;
            uint64_t t147 = gm_l3;
            void * t148 = gm_l8;
            uint32_t t149 = GM_LD(uint32_t, (((uint8_t *)t148) + 20));
            void * t150 = gm_l8;
            int64_t t151 = GM_LD(int64_t, (((uint8_t *)t150) + 32));
            int64_t t152 = gm_l16;
            int64_t r153; bool o154 = __builtin_add_overflow(t151, t152, &r153);
            if (o154) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 121, 54);
            int64_t t155 = r153;
            uint32_t t156 = gm_f_stored_at_5eiqc1u(t144, t145, t146, t147, t149, t155);
            gm_l17 = t156;
            {
                {
                    uint32_t t157 = gm_l17;
                    uint8_t t158 = (!(t157 == ((uint32_t)4294967295ULL)));
                    if (!t158) {
                        goto gm_lb23;
                    }
                    void * t159 = gm_l1;
                    void * t160 = GM_LD(void *, (((uint8_t *)t159) + 8));
                    uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t159) + 8) + 8));
                    uint32_t t162 = gm_l17;
                    if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srcj26l5irr2klh, 122, 40);
                    gm_t9qkh0rsooc8d t163 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t160) + (uintptr_t)t162 * 40));
                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&t163) + 0));
                    uint8_t t165 = (uint8_t)((t164 == ((uint8_t)3ULL)));
                    if (!t165) {
                        goto gm_lb23;
                    }
                    void * t166 = gm_l0;
                    void * t167 = GM_LD(void *, ((uint8_t *)t166));
                    void * t168 = gm_l1;
                    uint32_t t169 = gm_l2;
                    uint64_t t170 = gm_l3;
                    uint32_t t171 = gm_l17;
                    uint32_t t172 = gm_l5;
                    int64_t t173 = gm_l16;
                    void * t174 = gm_l7;
                    gm_t9qkh0rsooc8d t175;
                    GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)3ULL));
                    gm_b0_1 t176 = gm_f_learn_final_r6pnk0g_sso7d0d((void *)NULL, cx, NULL, t167, t168, t169, t170, t171, t172, t173, t174);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb22;
                }
gm_lb23:;
            }
gm_lb22:;
            goto gm_lb1;
        }
gm_lb16:;
        {
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 108, 5);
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
__attribute__((aligned(4))) uint8_t gm_f_same_facts_cqlptje(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_facts_cqlptje F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    void * gm_l5; /* x */
    void * gm_l6; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 653u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t14 = (!(t12 == t13));
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t15;
    {
        {
            uint64_t t16 = gm_l3;
            uint64_t t17 = gm_l2;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb6;
            }
            uint64_t t19 = (uint64_t)((uint64_t)t17 - (uint64_t)((uint64_t)1ULL));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb6;
            }
            for (;;) {
                uint64_t t22 = gm_l3;
                uint64_t t23 = gm_l2;
                uint8_t t24 = (t22 < t23);
                if (!t24) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t25 = gm_l3;
                            gm_l4 = t25;
                            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t28 = gm_l4;
                            void * t29 = (void *)(((uint8_t *)t26) + (uintptr_t)t28 * 40);
                            gm_l5 = t29;
                            void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t32 = gm_l4;
                            void * t33 = (void *)(((uint8_t *)t30) + (uintptr_t)t32 * 40);
                            gm_l6 = t33;
                            void * t34 = gm_l5;
                            uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)t34));
                            void * t36 = gm_l6;
                            uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)t36));
                            uint8_t t38 = (!(t35 == t37));
                            if (t38) {
                                gm_l10 = ((uint8_t)1);
                            } else {
                                void * t39 = gm_l5;
                                int64_t t40 = GM_LD(int64_t, (((uint8_t *)t39) + 8));
                                void * t41 = gm_l6;
                                int64_t t42 = GM_LD(int64_t, (((uint8_t *)t41) + 8));
                                uint8_t t43 = (!(t40 == t42));
                                gm_l10 = t43;
                            }
                            uint8_t t44 = gm_l10;
                            if (t44) {
                                gm_l9 = ((uint8_t)1);
                            } else {
                                void * t45 = gm_l5;
                                int64_t t46 = GM_LD(int64_t, (((uint8_t *)t45) + 16));
                                void * t47 = gm_l6;
                                int64_t t48 = GM_LD(int64_t, (((uint8_t *)t47) + 16));
                                uint8_t t49 = (!(t46 == t48));
                                gm_l9 = t49;
                            }
                            uint8_t t50 = gm_l9;
                            if (t50) {
                                gm_l8 = ((uint8_t)1);
                            } else {
                                void * t51 = gm_l5;
                                uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t51) + 24));
                                void * t53 = gm_l6;
                                uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t53) + 24));
                                uint8_t t55 = (!(t52 == t54));
                                gm_l8 = t55;
                            }
                            uint8_t t56 = gm_l8;
                            if (t56) {
                                gm_l7 = ((uint8_t)1);
                            } else {
                                void * t57 = gm_l5;
                                int64_t t58 = GM_LD(int64_t, (((uint8_t *)t57) + 32));
                                void * t59 = gm_l6;
                                int64_t t60 = GM_LD(int64_t, (((uint8_t *)t59) + 32));
                                uint8_t t61 = (!(t58 == t60));
                                gm_l7 = t61;
                            }
                            uint8_t t62 = gm_l7;
                            if (t62) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            goto gm_lb8;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 224, 5);
                    }
gm_lb8:;
                }
gm_lb7:;
                uint64_t t63 = gm_l3;
                uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t64;
            }
        }
gm_lb6:;
        for (;;) {
            uint64_t t65 = gm_l3;
            uint64_t t66 = gm_l2;
            uint8_t t67 = (t65 < t66);
            if (!t67) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t68 = gm_l3;
                        gm_l4 = t68;
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t71 = gm_l4;
                        void * t72 = (void *)(((uint8_t *)t69) + (uintptr_t)t71 * 40);
                        gm_l5 = t72;
                        void * t73 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t75 = gm_l4;
                        if ((uintptr_t)t75 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t75, t74, gm_srcj26l5irr2klh, 226, 15);
                        void * t76 = (void *)(((uint8_t *)t73) + (uintptr_t)t75 * 40);
                        gm_l6 = t76;
                        void * t77 = gm_l5;
                        uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)t77));
                        void * t79 = gm_l6;
                        uint32_t t80 = GM_LD(uint32_t, ((uint8_t *)t79));
                        uint8_t t81 = (!(t78 == t80));
                        if (t81) {
                            gm_l10 = ((uint8_t)1);
                        } else {
                            void * t82 = gm_l5;
                            int64_t t83 = GM_LD(int64_t, (((uint8_t *)t82) + 8));
                            void * t84 = gm_l6;
                            int64_t t85 = GM_LD(int64_t, (((uint8_t *)t84) + 8));
                            uint8_t t86 = (!(t83 == t85));
                            gm_l10 = t86;
                        }
                        uint8_t t87 = gm_l10;
                        if (t87) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            void * t88 = gm_l5;
                            int64_t t89 = GM_LD(int64_t, (((uint8_t *)t88) + 16));
                            void * t90 = gm_l6;
                            int64_t t91 = GM_LD(int64_t, (((uint8_t *)t90) + 16));
                            uint8_t t92 = (!(t89 == t91));
                            gm_l9 = t92;
                        }
                        uint8_t t93 = gm_l9;
                        if (t93) {
                            gm_l8 = ((uint8_t)1);
                        } else {
                            void * t94 = gm_l5;
                            uint32_t t95 = GM_LD(uint32_t, (((uint8_t *)t94) + 24));
                            void * t96 = gm_l6;
                            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)t96) + 24));
                            uint8_t t98 = (!(t95 == t97));
                            gm_l8 = t98;
                        }
                        uint8_t t99 = gm_l8;
                        if (t99) {
                            gm_l7 = ((uint8_t)1);
                        } else {
                            void * t100 = gm_l5;
                            int64_t t101 = GM_LD(int64_t, (((uint8_t *)t100) + 32));
                            void * t102 = gm_l6;
                            int64_t t103 = GM_LD(int64_t, (((uint8_t *)t102) + 32));
                            uint8_t t104 = (!(t101 == t103));
                            gm_l7 = t104;
                        }
                        uint8_t t105 = gm_l7;
                        if (t105) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 224, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t106 = gm_l3;
            uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t107;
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
__attribute__((aligned(4))) uint8_t gm_f_specialize_calls_uvasquc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3) {
    struct gm_fr_specialize_calls_uvasquc F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    void * gm_l2; /* opts */
    void * gm_l3; /* text */
    uint8_t gm_l4; /* any */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* b */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint32_t gm_l11; /* v */
    uint64_t gm_l13; /* to */
    uint64_t gm_l14; /* c */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t5g5vgung6h6s gm_l18; /* x */
    uint32_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    uint32_t gm_l21; /* x */
    uint64_t gm_l22; /* kept */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* j */
    uint8_t gm_l27; /* new */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l31; /* s */
    GM_STACK_CHECK(&F, 1776u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l32;
    uint8_t gm_l33;
    gm_tf5srh4mp4b3i gm_l34;
    uint8_t gm_l35;
    gm_tf5srh4mp4b3i gm_l36;
    uint8_t gm_l37;
    gm_t9805qtonbsag gm_l38;
    {
        gm_l4 = ((uint8_t)0);
        void * t37 = gm_l1;
        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 128));
        gm_l5 = t38;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t39 = gm_l6;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t41 = (t39 < t40);
                    if (!t41) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t44 = gm_l6;
                            {
                                {
                                    {
                                        {
                                            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t44 * 4));
                                            gm_l7 = t45;
                                            void * t46 = gm_l1;
                                            void * t47 = GM_LD(void *, (((uint8_t *)t46) + 88));
                                            uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 88) + 8));
                                            uint32_t t49 = gm_l7;
                                            if ((uintptr_t)t49 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t49, t48, gm_srcj26l5irr2klh, 46, 12);
                                            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t47) + (uintptr_t)t49 * 88) + 80));
                                            if (t50) {
                                                goto gm_lb3;
                                            }
                                            void * t51 = gm_l1;
                                            void * t52 = GM_LD(void *, (((uint8_t *)t51) + 88));
                                            uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 88) + 8));
                                            uint32_t t54 = gm_l7;
                                            if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcj26l5irr2klh, 47, 31);
                                            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t52) + (uintptr_t)t54 * 88));
                                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                            gm_l8 = t56;
                                            gm_l9 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t57 = gm_l9;
                                                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint8_t t59 = (t57 < t58);
                                                        if (!t59) {
                                                            goto gm_lb6;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t60 = gm_l9;
                                                                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                                uint64_t t63 = gm_l9;
                                                                uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t61) + (uintptr_t)t63 * 4));
                                                                gm_tn68el8d14vku t65;
                                                                GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t60);
                                                                GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
                                                                gm_l32 = t65;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint64_t t66 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                                                                gm_l10 = t66;
                                                                                uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&gm_l32) + 8));
                                                                                gm_l11 = t67;
                                                                                void * t68 = gm_l1;
                                                                                void * t69 = GM_LD(void *, (((uint8_t *)t68) + 8));
                                                                                uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 8) + 8));
                                                                                uint32_t t71 = gm_l11;
                                                                                if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcj26l5irr2klh, 48, 18);
                                                                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t69) + (uintptr_t)t71 * 40), 40);
                                                                                gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l12));
                                                                                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
                                                                                uint8_t t74 = (uint8_t)(!(t73 == ((uint8_t)65ULL)));
                                                                                gm_t9qkh0rsooc8d t75;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)65ULL));
                                                                                if (t74) {
                                                                                    gm_l33 = ((uint8_t)1);
                                                                                } else {
                                                                                    uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 8));
                                                                                    uint8_t t77 = (!(t76 == ((uint32_t)4294967295ULL)));
                                                                                    gm_l33 = t77;
                                                                                }
                                                                                uint8_t t78 = gm_l33;
                                                                                if (t78) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t79 = gm_l0;
                                                                                int64_t t80 = GM_LD(int64_t, (((uint8_t *)&F.l12) + 32));
                                                                                gm_tf5srh4mp4b3i t81 = gm_f_known_fn_i671kfs(t79, t80);
                                                                                gm_l34 = t81;
                                                                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l34))[8] != 0);
                                                                                if (t82) {
                                                                                    uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                                                                    gm_l13 = t83;
                                                                                } else {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t84 = gm_l0;
                                                                                void * t85 = GM_LD(void *, (((uint8_t *)t84) + 56));
                                                                                uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 56) + 8));
                                                                                uint64_t t87 = gm_l13;
                                                                                if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcj26l5irr2klh, 51, 16);
                                                                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                                                                                uint8_t t89 = ((t88 == ((uint64_t)18446744073709551615ULL)));
                                                                                if (t89) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                uint64_t t90 = gm_l13;
                                                                                gm_l14 = t90;
                                                                                gm_trqfvmjtt4sij t91;
                                                                                gm_f_list_3qkvkpc((void *)&t91, (void *)NULL, cx, NULL);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                F.l15 = t91;
                                                                                void * t92 = gm_l0;
                                                                                gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t92) + 216));
                                                                                gm_l16 = t93;
                                                                                gm_l17 = ((uint64_t)0ULL);
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t94 = gm_l17;
                                                                                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        uint8_t t96 = (t94 < t95);
                                                                                        if (!t96) {
                                                                                            goto gm_lb11;
                                                                                        }
                                                                                        {
                                                                                            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                            uint64_t t99 = gm_l17;
                                                                                            {
                                                                                                {
                                                                                                    memmove(((uint8_t *)&gm_l18), (((uint8_t *)t97) + (uintptr_t)t99 * 32), 32);
                                                                                                    uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&gm_l18) + 24));
                                                                                                    uint64_t t101 = (uint64_t)t100;
                                                                                                    uint64_t t102 = gm_l13;
                                                                                                    uint8_t t103 = ((t101 == t102));
                                                                                                    if (t103) {
                                                                                                        uint32_t t104 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                                                                                        uint64_t t105 = (uint64_t)t104;
                                                                                                        gm_l14 = t105;
                                                                                                    }
                                                                                                    goto gm_lb14;
                                                                                                }
gm_lb15:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 55, 13);
                                                                                            }
gm_lb14:;
                                                                                        }
gm_lb13:;
                                                                                        uint64_t t106 = gm_l17;
                                                                                        uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l17 = t107;
                                                                                    }
                                                                                }
gm_lb11:;
                                                                            }
                                                                            {
                                                                                void * t108 = (void *)((uint8_t *)&F.l15);
                                                                                void * t109 = gm_l0;
                                                                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                                                                void * t111 = GM_LD(void *, ((uint8_t *)t110));
                                                                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                                                                                uint64_t t113 = gm_l13;
                                                                                if ((uintptr_t)t113 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t113, t112, gm_srcj26l5irr2klh, 56, 26);
                                                                                gm_b16_8 t114 = GM_LD(gm_b16_8, ((((uint8_t *)t111) + (uintptr_t)t113 * 424) + 368));
                                                                                gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                                                                                gm_b0_1 t116 = gm_f_extend_e97ojtm((void *)NULL, cx, NULL, t108, t115);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_l20 = ((uint32_t)0ULL);
                                                                                uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 24));
                                                                                gm_l19 = t117;
                                                                                {
                                                                                    for (;;) {
                                                                                        uint32_t t118 = gm_l20;
                                                                                        uint32_t t119 = gm_l19;
                                                                                        uint8_t t120 = (t118 < t119);
                                                                                        if (!t120) {
                                                                                            goto gm_lb16;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                {
                                                                                                    uint32_t t121 = gm_l20;
                                                                                                    gm_l21 = t121;
                                                                                                    void * t122 = gm_l1;
                                                                                                    void * t123 = GM_LD(void *, (((uint8_t *)t122) + 48));
                                                                                                    uint64_t t124 = GM_LD(uint64_t, ((((uint8_t *)t122) + 48) + 8));
                                                                                                    uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 20));
                                                                                                    uint32_t t126 = gm_l21;
                                                                                                    uint32_t r127; bool o128 = __builtin_add_overflow(t125, t126, &r127);
                                                                                                    if (o128) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 58, 27);
                                                                                                    uint32_t t129 = r127;
                                                                                                    if ((uintptr_t)t129 >= (uintptr_t)(t124)) gm_trap_index((uintptr_t)t129, t124, gm_srcj26l5irr2klh, 58, 20);
                                                                                                    uint32_t t130 = GM_LD(uint32_t, (((uint8_t *)t123) + (uintptr_t)t129 * 4));
                                                                                                    uint8_t t131 = (!(t130 == ((uint32_t)4294967295ULL)));
                                                                                                    if (t131) {
                                                                                                        void * t132 = gm_l0;
                                                                                                        void * t133 = gm_l1;
                                                                                                        uint32_t t134 = gm_l7;
                                                                                                        uint64_t t135 = gm_l10;
                                                                                                        void * t136 = gm_l1;
                                                                                                        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 48));
                                                                                                        uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 48) + 8));
                                                                                                        uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 20));
                                                                                                        uint32_t t140 = gm_l21;
                                                                                                        uint32_t r141; bool o142 = __builtin_add_overflow(t139, t140, &r141);
                                                                                                        if (o142) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 58, 74);
                                                                                                        uint32_t t143 = r141;
                                                                                                        if ((uintptr_t)t143 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t143, t138, gm_srcj26l5irr2klh, 58, 67);
                                                                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t137) + (uintptr_t)t143 * 4));
                                                                                                        uint32_t t145 = (uint32_t)~((uint32_t)3758096384ULL);
                                                                                                        uint32_t t146 = (uint32_t)(t144 & t145);
                                                                                                        uint32_t t147 = gm_l21;
                                                                                                        void * t148 = gm_l0;
                                                                                                        void * t149 = GM_LD(void *, (((uint8_t *)t148) + 8));
                                                                                                        void * t150 = GM_LD(void *, ((uint8_t *)t149));
                                                                                                        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)t149) + 8));
                                                                                                        uint64_t t152 = gm_l14;
                                                                                                        if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_srcj26l5irr2klh, 58, 100);
                                                                                                        gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t150) + (uintptr_t)t152 * 424) + 328));
                                                                                                        gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                                                                                        uint32_t t155 = gm_l21;
                                                                                                        gm_tf5srh4mp4b3i t156 = gm_f_index_of_41b084m(t154, t155);
                                                                                                        gm_l36 = t156;
                                                                                                        {
                                                                                                            {
                                                                                                                uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l36))[8] != 0);
                                                                                                                if (t157) {
                                                                                                                    goto gm_lb22;
                                                                                                                }
                                                                                                                gm_l35 = ((uint8_t)0);
                                                                                                                goto gm_lb21;
                                                                                                            }
gm_lb22:;
                                                                                                            {
                                                                                                                gm_l35 = ((uint8_t)1);
                                                                                                                goto gm_lb21;
                                                                                                            }
gm_lb23:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 58, 100);
                                                                                                        }
gm_lb21:;
                                                                                                        uint8_t t158 = gm_l35;
                                                                                                        void * t159 = (void *)((uint8_t *)&F.l15);
                                                                                                        gm_b0_1 t160 = gm_f_learn_rr8tcuh((void *)NULL, cx, NULL, t132, t133, t134, t135, t146, t147, t158, t159);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_lad;
                                                                                                        }
                                                                                                    }
                                                                                                    goto gm_lb19;
                                                                                                }
gm_lb20:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 57, 13);
                                                                                            }
gm_lb19:;
                                                                                        }
gm_lb18:;
                                                                                        uint32_t t161 = gm_l20;
                                                                                        uint32_t t162 = (uint32_t)((uint32_t)t161 + (uint32_t)((uint32_t)1ULL));
                                                                                        gm_l20 = t162;
                                                                                    }
                                                                                }
gm_lb16:;
                                                                            }
                                                                            {
                                                                                void * t163 = gm_l0;
                                                                                void * t164 = GM_LD(void *, (((uint8_t *)t163) + 8));
                                                                                void * t165 = GM_LD(void *, ((uint8_t *)t164));
                                                                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t164) + 8));
                                                                                uint64_t t167 = gm_l13;
                                                                                if ((uintptr_t)t167 >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)t167, t166, gm_srcj26l5irr2klh, 60, 21);
                                                                                uint64_t t168 = GM_LD(uint64_t, (((((uint8_t *)t165) + (uintptr_t)t167 * 424) + 368) + 8));
                                                                                gm_l22 = t168;
                                                                                uint64_t t169 = gm_l22;
                                                                                gm_l24 = t169;
                                                                                uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                gm_l23 = t170;
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t171 = gm_l24;
                                                                                        uint64_t t172 = gm_l23;
                                                                                        uint8_t t173 = (t171 < t172);
                                                                                        if (!t173) {
                                                                                            goto gm_lb24;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                {
                                                                                                    uint64_t t174 = gm_l24;
                                                                                                    gm_l25 = t174;
                                                                                                    void * t175 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                    uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                    uint64_t t177 = gm_l25;
                                                                                                    if ((uintptr_t)t177 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t177, t176, gm_srcj26l5irr2klh, 62, 22);
                                                                                                    memmove(((uint8_t *)&F.l26), (((uint8_t *)t175) + (uintptr_t)t177 * 40), 40);
                                                                                                    uint64_t t178 = gm_l22;
                                                                                                    uint8_t t179 = (t178 < ((uint64_t)6ULL));
                                                                                                    if (t179) {
                                                                                                        void * t180 = gm_l0;
                                                                                                        void * t181 = GM_LD(void *, (((uint8_t *)t180) + 8));
                                                                                                        void * t182 = GM_LD(void *, ((uint8_t *)t181));
                                                                                                        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)t181) + 8));
                                                                                                        uint64_t t184 = gm_l14;
                                                                                                        if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcj26l5irr2klh, 63, 52);
                                                                                                        void * t185 = (void *)(((uint8_t *)t182) + (uintptr_t)t184 * 424);
                                                                                                        void * t186 = (void *)((uint8_t *)&F.l26);
                                                                                                        uint8_t t187 = gm_f_asks_2dp3emo(t185, t186);
                                                                                                        gm_l37 = t187;
                                                                                                    } else {
                                                                                                        gm_l37 = ((uint8_t)0);
                                                                                                    }
                                                                                                    uint8_t t188 = gm_l37;
                                                                                                    gm_l27 = t188;
                                                                                                    void * t189 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                    uint64_t t191 = gm_l22;
                                                                                                    uint64_t t192 = (uintptr_t)((uint64_t)0ULL);
                                                                                                    uint64_t t193 = (uintptr_t)t191;
                                                                                                    if (t192 > t193 || t193 > (uintptr_t)t190) gm_trap_slice(t192, t193, t190, gm_srcj26l5irr2klh, 64, 26);
                                                                                                    uint64_t t194 = ((uintptr_t)t191) - (uintptr_t)((uint64_t)0ULL);
                                                                                                    gm_b16_8 t195;
                                                                                                    GM_ST(void *, (uint8_t *)&t195, (void *)(((uint8_t *)t189 + (uintptr_t)((uint64_t)0ULL) * 40)));
                                                                                                    GM_ST(uintptr_t, (uint8_t *)&t195 + 8, (uintptr_t)(t194));
                                                                                                    gm_l28 = t195;
                                                                                                    gm_l29 = ((uint64_t)0ULL);
                                                                                                    {
                                                                                                        for (;;) {
                                                                                                            uint64_t t196 = gm_l29;
                                                                                                            uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                                                            uint8_t t198 = (t196 < t197);
                                                                                                            if (!t198) {
                                                                                                                goto gm_lb29;
                                                                                                            }
                                                                                                            {
                                                                                                                void * t199 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                                                                                uint64_t t200 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                                                                uint64_t t201 = gm_l29;
                                                                                                                {
                                                                                                                    {
                                                                                                                        memmove(((uint8_t *)&F.l30), (((uint8_t *)t199) + (uintptr_t)t201 * 40), 40);
                                                                                                                        {
                                                                                                                            {
                                                                                                                                uint32_t t202 = GM_LD(uint32_t, ((uint8_t *)&F.l30));
                                                                                                                                uint32_t t203 = GM_LD(uint32_t, ((uint8_t *)&F.l26));
                                                                                                                                uint8_t t204 = ((t202 == t203));
                                                                                                                                if (!t204) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                int64_t t205 = GM_LD(int64_t, (((uint8_t *)&F.l30) + 8));
                                                                                                                                int64_t t206 = GM_LD(int64_t, (((uint8_t *)&F.l26) + 8));
                                                                                                                                uint8_t t207 = ((t205 == t206));
                                                                                                                                if (!t207) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                int64_t t208 = GM_LD(int64_t, (((uint8_t *)&F.l30) + 16));
                                                                                                                                int64_t t209 = GM_LD(int64_t, (((uint8_t *)&F.l26) + 16));
                                                                                                                                uint8_t t210 = ((t208 == t209));
                                                                                                                                if (!t210) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                gm_l27 = ((uint8_t)0);
                                                                                                                                goto gm_lb34;
                                                                                                                            }
gm_lb35:;
                                                                                                                        }
gm_lb34:;
                                                                                                                        goto gm_lb32;
                                                                                                                    }
gm_lb33:;
                                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 64, 17);
                                                                                                                }
gm_lb32:;
                                                                                                            }
gm_lb31:;
                                                                                                            uint64_t t211 = gm_l29;
                                                                                                            uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                                                                                                            gm_l29 = t212;
                                                                                                        }
                                                                                                    }
gm_lb29:;
                                                                                                    uint8_t t213 = gm_l27;
                                                                                                    if (t213) {
                                                                                                        void * t214 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                        uint64_t t216 = gm_l22;
                                                                                                        if ((uintptr_t)t216 >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)t216, t215, gm_srcj26l5irr2klh, 66, 21);
                                                                                                        memmove((((uint8_t *)t214) + (uintptr_t)t216 * 40), ((uint8_t *)&F.l26), 40);
                                                                                                        uint64_t t217 = gm_l22;
                                                                                                        uint64_t r218; bool o219 = __builtin_add_overflow(t217, ((uint64_t)1ULL), &r218);
                                                                                                        if (o219) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 67, 21);
                                                                                                        uint64_t t220 = r218;
                                                                                                        gm_l22 = t220;
                                                                                                    }
                                                                                                    goto gm_lb27;
                                                                                                }
gm_lb28:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 61, 13);
                                                                                            }
gm_lb27:;
                                                                                        }
gm_lb26:;
                                                                                        uint64_t t221 = gm_l24;
                                                                                        uint64_t t222 = (uint64_t)((uint64_t)t221 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l24 = t222;
                                                                                    }
                                                                                }
gm_lb24:;
                                                                            }
                                                                            {
                                                                                uint64_t t223 = gm_l22;
                                                                                void * t224 = gm_l0;
                                                                                void * t225 = GM_LD(void *, (((uint8_t *)t224) + 8));
                                                                                void * t226 = GM_LD(void *, ((uint8_t *)t225));
                                                                                uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)t225) + 8));
                                                                                uint64_t t228 = gm_l13;
                                                                                if ((uintptr_t)t228 >= (uintptr_t)(t227)) gm_trap_index((uintptr_t)t228, t227, gm_srcj26l5irr2klh, 70, 24);
                                                                                uint64_t t229 = GM_LD(uint64_t, (((((uint8_t *)t226) + (uintptr_t)t228 * 424) + 368) + 8));
                                                                                uint8_t t230 = ((t223 == t229));
                                                                                if (t230) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t231 = (void *)((uint8_t *)&F.l15);
                                                                                uint64_t t232 = gm_l22;
                                                                                gm_f_truncate_4vsvfvc(t231, t232);
                                                                                void * t233 = gm_l0;
                                                                                uint64_t t234 = gm_l14;
                                                                                gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                                                                gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                                                                                void * t237 = gm_l2;
                                                                                void * t238 = gm_l3;
                                                                                gm_t9805qtonbsag t239 = gm_f_copy_for_81bm97m((void *)NULL, cx, NULL, t233, t234, t236, t237, t238);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_l38 = t239;
                                                                                uint8_t t240 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                                                                                if (t240) {
                                                                                    uint32_t t241 = GM_LD(uint32_t, ((uint8_t *)&gm_l38));
                                                                                    gm_l31 = t241;
                                                                                } else {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t242 = gm_l1;
                                                                                void * t243 = GM_LD(void *, (((uint8_t *)t242) + 8));
                                                                                uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)t242) + 8) + 8));
                                                                                uint32_t t245 = gm_l11;
                                                                                if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_srcj26l5irr2klh, 73, 13);
                                                                                uint32_t t246 = gm_l31;
                                                                                int64_t t247 = (int64_t)t246;
                                                                                GM_ST(int64_t, ((((uint8_t *)t243) + (uintptr_t)t245 * 40) + 32), t247);
                                                                                gm_l4 = ((uint8_t)1);
                                                                                goto gm_lb9;
                                                                            }
                                                                        }
gm_lb10:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 47, 9);
                                                                    }
                                                                }
gm_lb9:;
                                                            }
                                                        }
gm_lb8:;
                                                    }
                                                    {
                                                        uint64_t t248 = gm_l9;
                                                        uint64_t t249 = (uint64_t)((uint64_t)t248 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l9 = t249;
                                                    }
                                                }
                                            }
gm_lb6:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 45, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t250 = gm_l6;
                    uint64_t t251 = (uint64_t)((uint64_t)t250 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t251;
                }
            }
        }
gm_lb1:;
    }
    {
        uint8_t t252 = gm_l4;
        F.ret = t252;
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
__attribute__((aligned(4))) uint8_t gm_f_specialize_calls_uvasquc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3) {
    struct gm_fr_specialize_calls_uvasquc F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    void * gm_l2; /* opts */
    void * gm_l3; /* text */
    uint8_t gm_l4; /* any */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* b */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint32_t gm_l11; /* v */
    uint64_t gm_l13; /* to */
    uint64_t gm_l14; /* c */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t5g5vgung6h6s gm_l18; /* x */
    uint32_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    uint32_t gm_l21; /* x */
    uint64_t gm_l22; /* kept */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* j */
    uint8_t gm_l27; /* new */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l31; /* s */
    GM_STACK_CHECK(&F, 1776u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l32;
    uint8_t gm_l33;
    gm_tf5srh4mp4b3i gm_l34;
    uint8_t gm_l35;
    gm_tf5srh4mp4b3i gm_l36;
    uint8_t gm_l37;
    gm_t9805qtonbsag gm_l38;
    {
        gm_l4 = ((uint8_t)0);
        void * t37 = gm_l1;
        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 128));
        gm_l5 = t38;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t39 = gm_l6;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t41 = (t39 < t40);
                    if (!t41) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t44 = gm_l6;
                            {
                                {
                                    {
                                        {
                                            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t44 * 4));
                                            gm_l7 = t45;
                                            void * t46 = gm_l1;
                                            void * t47 = GM_LD(void *, (((uint8_t *)t46) + 88));
                                            uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 88) + 8));
                                            uint32_t t49 = gm_l7;
                                            if ((uintptr_t)t49 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t49, t48, gm_srcj26l5irr2klh, 46, 12);
                                            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t47) + (uintptr_t)t49 * 88) + 80));
                                            if (t50) {
                                                goto gm_lb3;
                                            }
                                            void * t51 = gm_l1;
                                            void * t52 = GM_LD(void *, (((uint8_t *)t51) + 88));
                                            uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 88) + 8));
                                            uint32_t t54 = gm_l7;
                                            if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcj26l5irr2klh, 47, 31);
                                            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t52) + (uintptr_t)t54 * 88));
                                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                            gm_l8 = t56;
                                            gm_l9 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t57 = gm_l9;
                                                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint8_t t59 = (t57 < t58);
                                                        if (!t59) {
                                                            goto gm_lb6;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t60 = gm_l9;
                                                                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                                uint64_t t63 = gm_l9;
                                                                uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t61) + (uintptr_t)t63 * 4));
                                                                gm_tn68el8d14vku t65;
                                                                GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t60);
                                                                GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
                                                                gm_l32 = t65;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint64_t t66 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                                                                gm_l10 = t66;
                                                                                uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&gm_l32) + 8));
                                                                                gm_l11 = t67;
                                                                                void * t68 = gm_l1;
                                                                                void * t69 = GM_LD(void *, (((uint8_t *)t68) + 8));
                                                                                uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 8) + 8));
                                                                                uint32_t t71 = gm_l11;
                                                                                if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcj26l5irr2klh, 48, 18);
                                                                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t69) + (uintptr_t)t71 * 40), 40);
                                                                                gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l12));
                                                                                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
                                                                                uint8_t t74 = (uint8_t)(!(t73 == ((uint8_t)65ULL)));
                                                                                gm_t9qkh0rsooc8d t75;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)65ULL));
                                                                                if (t74) {
                                                                                    gm_l33 = ((uint8_t)1);
                                                                                } else {
                                                                                    uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 8));
                                                                                    uint8_t t77 = (!(t76 == ((uint32_t)4294967295ULL)));
                                                                                    gm_l33 = t77;
                                                                                }
                                                                                uint8_t t78 = gm_l33;
                                                                                if (t78) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t79 = gm_l0;
                                                                                int64_t t80 = GM_LD(int64_t, (((uint8_t *)&F.l12) + 32));
                                                                                gm_tf5srh4mp4b3i t81 = gm_f_known_fn_i671kfs(t79, t80);
                                                                                gm_l34 = t81;
                                                                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l34))[8] != 0);
                                                                                if (t82) {
                                                                                    uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                                                                    gm_l13 = t83;
                                                                                } else {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t84 = gm_l0;
                                                                                void * t85 = GM_LD(void *, (((uint8_t *)t84) + 56));
                                                                                uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 56) + 8));
                                                                                uint64_t t87 = gm_l13;
                                                                                if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcj26l5irr2klh, 51, 16);
                                                                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                                                                                uint8_t t89 = ((t88 == ((uint64_t)18446744073709551615ULL)));
                                                                                if (t89) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                uint64_t t90 = gm_l13;
                                                                                gm_l14 = t90;
                                                                                gm_trqfvmjtt4sij t91;
                                                                                gm_f_list_3qkvkpc_s8bq5vr((void *)&t91, (void *)NULL, cx, NULL);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                F.l15 = t91;
                                                                                void * t92 = gm_l0;
                                                                                gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t92) + 216));
                                                                                gm_l16 = t93;
                                                                                gm_l17 = ((uint64_t)0ULL);
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t94 = gm_l17;
                                                                                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        uint8_t t96 = (t94 < t95);
                                                                                        if (!t96) {
                                                                                            goto gm_lb11;
                                                                                        }
                                                                                        {
                                                                                            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                            uint64_t t99 = gm_l17;
                                                                                            {
                                                                                                {
                                                                                                    memmove(((uint8_t *)&gm_l18), (((uint8_t *)t97) + (uintptr_t)t99 * 32), 32);
                                                                                                    uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&gm_l18) + 24));
                                                                                                    uint64_t t101 = (uint64_t)t100;
                                                                                                    uint64_t t102 = gm_l13;
                                                                                                    uint8_t t103 = ((t101 == t102));
                                                                                                    if (t103) {
                                                                                                        uint32_t t104 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                                                                                        uint64_t t105 = (uint64_t)t104;
                                                                                                        gm_l14 = t105;
                                                                                                    }
                                                                                                    goto gm_lb14;
                                                                                                }
gm_lb15:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 55, 13);
                                                                                            }
gm_lb14:;
                                                                                        }
gm_lb13:;
                                                                                        uint64_t t106 = gm_l17;
                                                                                        uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l17 = t107;
                                                                                    }
                                                                                }
gm_lb11:;
                                                                            }
                                                                            {
                                                                                void * t108 = (void *)((uint8_t *)&F.l15);
                                                                                void * t109 = gm_l0;
                                                                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                                                                void * t111 = GM_LD(void *, ((uint8_t *)t110));
                                                                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                                                                                uint64_t t113 = gm_l13;
                                                                                if ((uintptr_t)t113 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t113, t112, gm_srcj26l5irr2klh, 56, 26);
                                                                                gm_b16_8 t114 = GM_LD(gm_b16_8, ((((uint8_t *)t111) + (uintptr_t)t113 * 424) + 368));
                                                                                gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                                                                                gm_b0_1 t116 = gm_f_extend_e97ojtm_s8bq5vr((void *)NULL, cx, NULL, t108, t115);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_l20 = ((uint32_t)0ULL);
                                                                                uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 24));
                                                                                gm_l19 = t117;
                                                                                {
                                                                                    for (;;) {
                                                                                        uint32_t t118 = gm_l20;
                                                                                        uint32_t t119 = gm_l19;
                                                                                        uint8_t t120 = (t118 < t119);
                                                                                        if (!t120) {
                                                                                            goto gm_lb16;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                {
                                                                                                    uint32_t t121 = gm_l20;
                                                                                                    gm_l21 = t121;
                                                                                                    void * t122 = gm_l1;
                                                                                                    void * t123 = GM_LD(void *, (((uint8_t *)t122) + 48));
                                                                                                    uint64_t t124 = GM_LD(uint64_t, ((((uint8_t *)t122) + 48) + 8));
                                                                                                    uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 20));
                                                                                                    uint32_t t126 = gm_l21;
                                                                                                    uint32_t r127; bool o128 = __builtin_add_overflow(t125, t126, &r127);
                                                                                                    if (o128) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 58, 27);
                                                                                                    uint32_t t129 = r127;
                                                                                                    if ((uintptr_t)t129 >= (uintptr_t)(t124)) gm_trap_index((uintptr_t)t129, t124, gm_srcj26l5irr2klh, 58, 20);
                                                                                                    uint32_t t130 = GM_LD(uint32_t, (((uint8_t *)t123) + (uintptr_t)t129 * 4));
                                                                                                    uint8_t t131 = (!(t130 == ((uint32_t)4294967295ULL)));
                                                                                                    if (t131) {
                                                                                                        void * t132 = gm_l0;
                                                                                                        void * t133 = gm_l1;
                                                                                                        uint32_t t134 = gm_l7;
                                                                                                        uint64_t t135 = gm_l10;
                                                                                                        void * t136 = gm_l1;
                                                                                                        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 48));
                                                                                                        uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 48) + 8));
                                                                                                        uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 20));
                                                                                                        uint32_t t140 = gm_l21;
                                                                                                        uint32_t r141; bool o142 = __builtin_add_overflow(t139, t140, &r141);
                                                                                                        if (o142) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 58, 74);
                                                                                                        uint32_t t143 = r141;
                                                                                                        if ((uintptr_t)t143 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t143, t138, gm_srcj26l5irr2klh, 58, 67);
                                                                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t137) + (uintptr_t)t143 * 4));
                                                                                                        uint32_t t145 = (uint32_t)~((uint32_t)3758096384ULL);
                                                                                                        uint32_t t146 = (uint32_t)(t144 & t145);
                                                                                                        uint32_t t147 = gm_l21;
                                                                                                        void * t148 = gm_l0;
                                                                                                        void * t149 = GM_LD(void *, (((uint8_t *)t148) + 8));
                                                                                                        void * t150 = GM_LD(void *, ((uint8_t *)t149));
                                                                                                        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)t149) + 8));
                                                                                                        uint64_t t152 = gm_l14;
                                                                                                        if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_srcj26l5irr2klh, 58, 100);
                                                                                                        gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t150) + (uintptr_t)t152 * 424) + 328));
                                                                                                        gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                                                                                        uint32_t t155 = gm_l21;
                                                                                                        gm_tf5srh4mp4b3i t156 = gm_f_index_of_41b084m(t154, t155);
                                                                                                        gm_l36 = t156;
                                                                                                        {
                                                                                                            {
                                                                                                                uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l36))[8] != 0);
                                                                                                                if (t157) {
                                                                                                                    goto gm_lb22;
                                                                                                                }
                                                                                                                gm_l35 = ((uint8_t)0);
                                                                                                                goto gm_lb21;
                                                                                                            }
gm_lb22:;
                                                                                                            {
                                                                                                                gm_l35 = ((uint8_t)1);
                                                                                                                goto gm_lb21;
                                                                                                            }
gm_lb23:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 58, 100);
                                                                                                        }
gm_lb21:;
                                                                                                        uint8_t t158 = gm_l35;
                                                                                                        void * t159 = (void *)((uint8_t *)&F.l15);
                                                                                                        gm_b0_1 t160 = gm_f_learn_rr8tcuh_s8bq5vr((void *)NULL, cx, NULL, t132, t133, t134, t135, t146, t147, t158, t159);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_lad;
                                                                                                        }
                                                                                                    }
                                                                                                    goto gm_lb19;
                                                                                                }
gm_lb20:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 57, 13);
                                                                                            }
gm_lb19:;
                                                                                        }
gm_lb18:;
                                                                                        uint32_t t161 = gm_l20;
                                                                                        uint32_t t162 = (uint32_t)((uint32_t)t161 + (uint32_t)((uint32_t)1ULL));
                                                                                        gm_l20 = t162;
                                                                                    }
                                                                                }
gm_lb16:;
                                                                            }
                                                                            {
                                                                                void * t163 = gm_l0;
                                                                                void * t164 = GM_LD(void *, (((uint8_t *)t163) + 8));
                                                                                void * t165 = GM_LD(void *, ((uint8_t *)t164));
                                                                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t164) + 8));
                                                                                uint64_t t167 = gm_l13;
                                                                                if ((uintptr_t)t167 >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)t167, t166, gm_srcj26l5irr2klh, 60, 21);
                                                                                uint64_t t168 = GM_LD(uint64_t, (((((uint8_t *)t165) + (uintptr_t)t167 * 424) + 368) + 8));
                                                                                gm_l22 = t168;
                                                                                uint64_t t169 = gm_l22;
                                                                                gm_l24 = t169;
                                                                                uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                gm_l23 = t170;
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t171 = gm_l24;
                                                                                        uint64_t t172 = gm_l23;
                                                                                        uint8_t t173 = (t171 < t172);
                                                                                        if (!t173) {
                                                                                            goto gm_lb24;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                {
                                                                                                    uint64_t t174 = gm_l24;
                                                                                                    gm_l25 = t174;
                                                                                                    void * t175 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                    uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                    uint64_t t177 = gm_l25;
                                                                                                    if ((uintptr_t)t177 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t177, t176, gm_srcj26l5irr2klh, 62, 22);
                                                                                                    memmove(((uint8_t *)&F.l26), (((uint8_t *)t175) + (uintptr_t)t177 * 40), 40);
                                                                                                    uint64_t t178 = gm_l22;
                                                                                                    uint8_t t179 = (t178 < ((uint64_t)6ULL));
                                                                                                    if (t179) {
                                                                                                        void * t180 = gm_l0;
                                                                                                        void * t181 = GM_LD(void *, (((uint8_t *)t180) + 8));
                                                                                                        void * t182 = GM_LD(void *, ((uint8_t *)t181));
                                                                                                        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)t181) + 8));
                                                                                                        uint64_t t184 = gm_l14;
                                                                                                        if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcj26l5irr2klh, 63, 52);
                                                                                                        void * t185 = (void *)(((uint8_t *)t182) + (uintptr_t)t184 * 424);
                                                                                                        void * t186 = (void *)((uint8_t *)&F.l26);
                                                                                                        uint8_t t187 = gm_f_asks_2dp3emo(t185, t186);
                                                                                                        gm_l37 = t187;
                                                                                                    } else {
                                                                                                        gm_l37 = ((uint8_t)0);
                                                                                                    }
                                                                                                    uint8_t t188 = gm_l37;
                                                                                                    gm_l27 = t188;
                                                                                                    void * t189 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                    uint64_t t191 = gm_l22;
                                                                                                    uint64_t t192 = (uintptr_t)((uint64_t)0ULL);
                                                                                                    uint64_t t193 = (uintptr_t)t191;
                                                                                                    if (t192 > t193 || t193 > (uintptr_t)t190) gm_trap_slice(t192, t193, t190, gm_srcj26l5irr2klh, 64, 26);
                                                                                                    uint64_t t194 = ((uintptr_t)t191) - (uintptr_t)((uint64_t)0ULL);
                                                                                                    gm_b16_8 t195;
                                                                                                    GM_ST(void *, (uint8_t *)&t195, (void *)(((uint8_t *)t189 + (uintptr_t)((uint64_t)0ULL) * 40)));
                                                                                                    GM_ST(uintptr_t, (uint8_t *)&t195 + 8, (uintptr_t)(t194));
                                                                                                    gm_l28 = t195;
                                                                                                    gm_l29 = ((uint64_t)0ULL);
                                                                                                    {
                                                                                                        for (;;) {
                                                                                                            uint64_t t196 = gm_l29;
                                                                                                            uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                                                            uint8_t t198 = (t196 < t197);
                                                                                                            if (!t198) {
                                                                                                                goto gm_lb29;
                                                                                                            }
                                                                                                            {
                                                                                                                void * t199 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                                                                                uint64_t t200 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                                                                uint64_t t201 = gm_l29;
                                                                                                                {
                                                                                                                    {
                                                                                                                        memmove(((uint8_t *)&F.l30), (((uint8_t *)t199) + (uintptr_t)t201 * 40), 40);
                                                                                                                        {
                                                                                                                            {
                                                                                                                                uint32_t t202 = GM_LD(uint32_t, ((uint8_t *)&F.l30));
                                                                                                                                uint32_t t203 = GM_LD(uint32_t, ((uint8_t *)&F.l26));
                                                                                                                                uint8_t t204 = ((t202 == t203));
                                                                                                                                if (!t204) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                int64_t t205 = GM_LD(int64_t, (((uint8_t *)&F.l30) + 8));
                                                                                                                                int64_t t206 = GM_LD(int64_t, (((uint8_t *)&F.l26) + 8));
                                                                                                                                uint8_t t207 = ((t205 == t206));
                                                                                                                                if (!t207) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                int64_t t208 = GM_LD(int64_t, (((uint8_t *)&F.l30) + 16));
                                                                                                                                int64_t t209 = GM_LD(int64_t, (((uint8_t *)&F.l26) + 16));
                                                                                                                                uint8_t t210 = ((t208 == t209));
                                                                                                                                if (!t210) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                gm_l27 = ((uint8_t)0);
                                                                                                                                goto gm_lb34;
                                                                                                                            }
gm_lb35:;
                                                                                                                        }
gm_lb34:;
                                                                                                                        goto gm_lb32;
                                                                                                                    }
gm_lb33:;
                                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 64, 17);
                                                                                                                }
gm_lb32:;
                                                                                                            }
gm_lb31:;
                                                                                                            uint64_t t211 = gm_l29;
                                                                                                            uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                                                                                                            gm_l29 = t212;
                                                                                                        }
                                                                                                    }
gm_lb29:;
                                                                                                    uint8_t t213 = gm_l27;
                                                                                                    if (t213) {
                                                                                                        void * t214 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                        uint64_t t216 = gm_l22;
                                                                                                        if ((uintptr_t)t216 >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)t216, t215, gm_srcj26l5irr2klh, 66, 21);
                                                                                                        memmove((((uint8_t *)t214) + (uintptr_t)t216 * 40), ((uint8_t *)&F.l26), 40);
                                                                                                        uint64_t t217 = gm_l22;
                                                                                                        uint64_t r218; bool o219 = __builtin_add_overflow(t217, ((uint64_t)1ULL), &r218);
                                                                                                        if (o219) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 67, 21);
                                                                                                        uint64_t t220 = r218;
                                                                                                        gm_l22 = t220;
                                                                                                    }
                                                                                                    goto gm_lb27;
                                                                                                }
gm_lb28:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 61, 13);
                                                                                            }
gm_lb27:;
                                                                                        }
gm_lb26:;
                                                                                        uint64_t t221 = gm_l24;
                                                                                        uint64_t t222 = (uint64_t)((uint64_t)t221 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l24 = t222;
                                                                                    }
                                                                                }
gm_lb24:;
                                                                            }
                                                                            {
                                                                                uint64_t t223 = gm_l22;
                                                                                void * t224 = gm_l0;
                                                                                void * t225 = GM_LD(void *, (((uint8_t *)t224) + 8));
                                                                                void * t226 = GM_LD(void *, ((uint8_t *)t225));
                                                                                uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)t225) + 8));
                                                                                uint64_t t228 = gm_l13;
                                                                                if ((uintptr_t)t228 >= (uintptr_t)(t227)) gm_trap_index((uintptr_t)t228, t227, gm_srcj26l5irr2klh, 70, 24);
                                                                                uint64_t t229 = GM_LD(uint64_t, (((((uint8_t *)t226) + (uintptr_t)t228 * 424) + 368) + 8));
                                                                                uint8_t t230 = ((t223 == t229));
                                                                                if (t230) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t231 = (void *)((uint8_t *)&F.l15);
                                                                                uint64_t t232 = gm_l22;
                                                                                gm_f_truncate_4vsvfvc(t231, t232);
                                                                                void * t233 = gm_l0;
                                                                                uint64_t t234 = gm_l14;
                                                                                gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                                                                gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                                                                                void * t237 = gm_l2;
                                                                                void * t238 = gm_l3;
                                                                                gm_t9805qtonbsag t239 = gm_f_copy_for_81bm97m_s8bq5vr((void *)NULL, cx, NULL, t233, t234, t236, t237, t238);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_l38 = t239;
                                                                                uint8_t t240 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                                                                                if (t240) {
                                                                                    uint32_t t241 = GM_LD(uint32_t, ((uint8_t *)&gm_l38));
                                                                                    gm_l31 = t241;
                                                                                } else {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t242 = gm_l1;
                                                                                void * t243 = GM_LD(void *, (((uint8_t *)t242) + 8));
                                                                                uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)t242) + 8) + 8));
                                                                                uint32_t t245 = gm_l11;
                                                                                if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_srcj26l5irr2klh, 73, 13);
                                                                                uint32_t t246 = gm_l31;
                                                                                int64_t t247 = (int64_t)t246;
                                                                                GM_ST(int64_t, ((((uint8_t *)t243) + (uintptr_t)t245 * 40) + 32), t247);
                                                                                gm_l4 = ((uint8_t)1);
                                                                                goto gm_lb9;
                                                                            }
                                                                        }
gm_lb10:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 47, 9);
                                                                    }
                                                                }
gm_lb9:;
                                                            }
                                                        }
gm_lb8:;
                                                    }
                                                    {
                                                        uint64_t t248 = gm_l9;
                                                        uint64_t t249 = (uint64_t)((uint64_t)t248 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l9 = t249;
                                                    }
                                                }
                                            }
gm_lb6:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 45, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t250 = gm_l6;
                    uint64_t t251 = (uint64_t)((uint64_t)t250 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t251;
                }
            }
        }
gm_lb1:;
    }
    {
        uint8_t t252 = gm_l4;
        F.ret = t252;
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
__attribute__((aligned(4))) uint8_t gm_f_specialize_calls_uvasquc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3) {
    struct gm_fr_specialize_calls_uvasquc F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    void * gm_l2; /* opts */
    void * gm_l3; /* text */
    uint8_t gm_l4; /* any */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* b */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint32_t gm_l11; /* v */
    uint64_t gm_l13; /* to */
    uint64_t gm_l14; /* c */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t5g5vgung6h6s gm_l18; /* x */
    uint32_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    uint32_t gm_l21; /* x */
    uint64_t gm_l22; /* kept */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* j */
    uint8_t gm_l27; /* new */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l31; /* s */
    GM_STACK_CHECK(&F, 1776u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l32;
    uint8_t gm_l33;
    gm_tf5srh4mp4b3i gm_l34;
    uint8_t gm_l35;
    gm_tf5srh4mp4b3i gm_l36;
    uint8_t gm_l37;
    gm_t9805qtonbsag gm_l38;
    {
        gm_l4 = ((uint8_t)0);
        void * t37 = gm_l1;
        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 128));
        gm_l5 = t38;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t39 = gm_l6;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t41 = (t39 < t40);
                    if (!t41) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t44 = gm_l6;
                            {
                                {
                                    {
                                        {
                                            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t44 * 4));
                                            gm_l7 = t45;
                                            void * t46 = gm_l1;
                                            void * t47 = GM_LD(void *, (((uint8_t *)t46) + 88));
                                            uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 88) + 8));
                                            uint32_t t49 = gm_l7;
                                            if ((uintptr_t)t49 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t49, t48, gm_srcj26l5irr2klh, 46, 12);
                                            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t47) + (uintptr_t)t49 * 88) + 80));
                                            if (t50) {
                                                goto gm_lb3;
                                            }
                                            void * t51 = gm_l1;
                                            void * t52 = GM_LD(void *, (((uint8_t *)t51) + 88));
                                            uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 88) + 8));
                                            uint32_t t54 = gm_l7;
                                            if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcj26l5irr2klh, 47, 31);
                                            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t52) + (uintptr_t)t54 * 88));
                                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                            gm_l8 = t56;
                                            gm_l9 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t57 = gm_l9;
                                                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint8_t t59 = (t57 < t58);
                                                        if (!t59) {
                                                            goto gm_lb6;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t60 = gm_l9;
                                                                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                                uint64_t t63 = gm_l9;
                                                                uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t61) + (uintptr_t)t63 * 4));
                                                                gm_tn68el8d14vku t65;
                                                                GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t60);
                                                                GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
                                                                gm_l32 = t65;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint64_t t66 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                                                                gm_l10 = t66;
                                                                                uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&gm_l32) + 8));
                                                                                gm_l11 = t67;
                                                                                void * t68 = gm_l1;
                                                                                void * t69 = GM_LD(void *, (((uint8_t *)t68) + 8));
                                                                                uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 8) + 8));
                                                                                uint32_t t71 = gm_l11;
                                                                                if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcj26l5irr2klh, 48, 18);
                                                                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t69) + (uintptr_t)t71 * 40), 40);
                                                                                gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l12));
                                                                                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
                                                                                uint8_t t74 = (uint8_t)(!(t73 == ((uint8_t)65ULL)));
                                                                                gm_t9qkh0rsooc8d t75;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)65ULL));
                                                                                if (t74) {
                                                                                    gm_l33 = ((uint8_t)1);
                                                                                } else {
                                                                                    uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 8));
                                                                                    uint8_t t77 = (!(t76 == ((uint32_t)4294967295ULL)));
                                                                                    gm_l33 = t77;
                                                                                }
                                                                                uint8_t t78 = gm_l33;
                                                                                if (t78) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t79 = gm_l0;
                                                                                int64_t t80 = GM_LD(int64_t, (((uint8_t *)&F.l12) + 32));
                                                                                gm_tf5srh4mp4b3i t81 = gm_f_known_fn_i671kfs(t79, t80);
                                                                                gm_l34 = t81;
                                                                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l34))[8] != 0);
                                                                                if (t82) {
                                                                                    uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                                                                    gm_l13 = t83;
                                                                                } else {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t84 = gm_l0;
                                                                                void * t85 = GM_LD(void *, (((uint8_t *)t84) + 56));
                                                                                uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 56) + 8));
                                                                                uint64_t t87 = gm_l13;
                                                                                if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcj26l5irr2klh, 51, 16);
                                                                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                                                                                uint8_t t89 = ((t88 == ((uint64_t)18446744073709551615ULL)));
                                                                                if (t89) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                uint64_t t90 = gm_l13;
                                                                                gm_l14 = t90;
                                                                                gm_trqfvmjtt4sij t91;
                                                                                gm_f_list_3qkvkpc_sso7d0d((void *)&t91, (void *)NULL, cx, NULL);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                F.l15 = t91;
                                                                                void * t92 = gm_l0;
                                                                                gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t92) + 216));
                                                                                gm_l16 = t93;
                                                                                gm_l17 = ((uint64_t)0ULL);
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t94 = gm_l17;
                                                                                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        uint8_t t96 = (t94 < t95);
                                                                                        if (!t96) {
                                                                                            goto gm_lb11;
                                                                                        }
                                                                                        {
                                                                                            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                            uint64_t t99 = gm_l17;
                                                                                            {
                                                                                                {
                                                                                                    memmove(((uint8_t *)&gm_l18), (((uint8_t *)t97) + (uintptr_t)t99 * 32), 32);
                                                                                                    uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&gm_l18) + 24));
                                                                                                    uint64_t t101 = (uint64_t)t100;
                                                                                                    uint64_t t102 = gm_l13;
                                                                                                    uint8_t t103 = ((t101 == t102));
                                                                                                    if (t103) {
                                                                                                        uint32_t t104 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                                                                                        uint64_t t105 = (uint64_t)t104;
                                                                                                        gm_l14 = t105;
                                                                                                    }
                                                                                                    goto gm_lb14;
                                                                                                }
gm_lb15:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 55, 13);
                                                                                            }
gm_lb14:;
                                                                                        }
gm_lb13:;
                                                                                        uint64_t t106 = gm_l17;
                                                                                        uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l17 = t107;
                                                                                    }
                                                                                }
gm_lb11:;
                                                                            }
                                                                            {
                                                                                void * t108 = (void *)((uint8_t *)&F.l15);
                                                                                void * t109 = gm_l0;
                                                                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                                                                void * t111 = GM_LD(void *, ((uint8_t *)t110));
                                                                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                                                                                uint64_t t113 = gm_l13;
                                                                                if ((uintptr_t)t113 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t113, t112, gm_srcj26l5irr2klh, 56, 26);
                                                                                gm_b16_8 t114 = GM_LD(gm_b16_8, ((((uint8_t *)t111) + (uintptr_t)t113 * 424) + 368));
                                                                                gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                                                                                gm_b0_1 t116 = gm_f_extend_e97ojtm_sso7d0d((void *)NULL, cx, NULL, t108, t115);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_l20 = ((uint32_t)0ULL);
                                                                                uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 24));
                                                                                gm_l19 = t117;
                                                                                {
                                                                                    for (;;) {
                                                                                        uint32_t t118 = gm_l20;
                                                                                        uint32_t t119 = gm_l19;
                                                                                        uint8_t t120 = (t118 < t119);
                                                                                        if (!t120) {
                                                                                            goto gm_lb16;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                {
                                                                                                    uint32_t t121 = gm_l20;
                                                                                                    gm_l21 = t121;
                                                                                                    void * t122 = gm_l1;
                                                                                                    void * t123 = GM_LD(void *, (((uint8_t *)t122) + 48));
                                                                                                    uint64_t t124 = GM_LD(uint64_t, ((((uint8_t *)t122) + 48) + 8));
                                                                                                    uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 20));
                                                                                                    uint32_t t126 = gm_l21;
                                                                                                    uint32_t r127; bool o128 = __builtin_add_overflow(t125, t126, &r127);
                                                                                                    if (o128) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 58, 27);
                                                                                                    uint32_t t129 = r127;
                                                                                                    if ((uintptr_t)t129 >= (uintptr_t)(t124)) gm_trap_index((uintptr_t)t129, t124, gm_srcj26l5irr2klh, 58, 20);
                                                                                                    uint32_t t130 = GM_LD(uint32_t, (((uint8_t *)t123) + (uintptr_t)t129 * 4));
                                                                                                    uint8_t t131 = (!(t130 == ((uint32_t)4294967295ULL)));
                                                                                                    if (t131) {
                                                                                                        void * t132 = gm_l0;
                                                                                                        void * t133 = gm_l1;
                                                                                                        uint32_t t134 = gm_l7;
                                                                                                        uint64_t t135 = gm_l10;
                                                                                                        void * t136 = gm_l1;
                                                                                                        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 48));
                                                                                                        uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 48) + 8));
                                                                                                        uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 20));
                                                                                                        uint32_t t140 = gm_l21;
                                                                                                        uint32_t r141; bool o142 = __builtin_add_overflow(t139, t140, &r141);
                                                                                                        if (o142) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 58, 74);
                                                                                                        uint32_t t143 = r141;
                                                                                                        if ((uintptr_t)t143 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t143, t138, gm_srcj26l5irr2klh, 58, 67);
                                                                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t137) + (uintptr_t)t143 * 4));
                                                                                                        uint32_t t145 = (uint32_t)~((uint32_t)3758096384ULL);
                                                                                                        uint32_t t146 = (uint32_t)(t144 & t145);
                                                                                                        uint32_t t147 = gm_l21;
                                                                                                        void * t148 = gm_l0;
                                                                                                        void * t149 = GM_LD(void *, (((uint8_t *)t148) + 8));
                                                                                                        void * t150 = GM_LD(void *, ((uint8_t *)t149));
                                                                                                        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)t149) + 8));
                                                                                                        uint64_t t152 = gm_l14;
                                                                                                        if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_srcj26l5irr2klh, 58, 100);
                                                                                                        gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t150) + (uintptr_t)t152 * 424) + 328));
                                                                                                        gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                                                                                        uint32_t t155 = gm_l21;
                                                                                                        gm_tf5srh4mp4b3i t156 = gm_f_index_of_41b084m(t154, t155);
                                                                                                        gm_l36 = t156;
                                                                                                        {
                                                                                                            {
                                                                                                                uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l36))[8] != 0);
                                                                                                                if (t157) {
                                                                                                                    goto gm_lb22;
                                                                                                                }
                                                                                                                gm_l35 = ((uint8_t)0);
                                                                                                                goto gm_lb21;
                                                                                                            }
gm_lb22:;
                                                                                                            {
                                                                                                                gm_l35 = ((uint8_t)1);
                                                                                                                goto gm_lb21;
                                                                                                            }
gm_lb23:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 58, 100);
                                                                                                        }
gm_lb21:;
                                                                                                        uint8_t t158 = gm_l35;
                                                                                                        void * t159 = (void *)((uint8_t *)&F.l15);
                                                                                                        gm_b0_1 t160 = gm_f_learn_rr8tcuh_sso7d0d((void *)NULL, cx, NULL, t132, t133, t134, t135, t146, t147, t158, t159);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_lad;
                                                                                                        }
                                                                                                    }
                                                                                                    goto gm_lb19;
                                                                                                }
gm_lb20:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 57, 13);
                                                                                            }
gm_lb19:;
                                                                                        }
gm_lb18:;
                                                                                        uint32_t t161 = gm_l20;
                                                                                        uint32_t t162 = (uint32_t)((uint32_t)t161 + (uint32_t)((uint32_t)1ULL));
                                                                                        gm_l20 = t162;
                                                                                    }
                                                                                }
gm_lb16:;
                                                                            }
                                                                            {
                                                                                void * t163 = gm_l0;
                                                                                void * t164 = GM_LD(void *, (((uint8_t *)t163) + 8));
                                                                                void * t165 = GM_LD(void *, ((uint8_t *)t164));
                                                                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t164) + 8));
                                                                                uint64_t t167 = gm_l13;
                                                                                if ((uintptr_t)t167 >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)t167, t166, gm_srcj26l5irr2klh, 60, 21);
                                                                                uint64_t t168 = GM_LD(uint64_t, (((((uint8_t *)t165) + (uintptr_t)t167 * 424) + 368) + 8));
                                                                                gm_l22 = t168;
                                                                                uint64_t t169 = gm_l22;
                                                                                gm_l24 = t169;
                                                                                uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                gm_l23 = t170;
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t171 = gm_l24;
                                                                                        uint64_t t172 = gm_l23;
                                                                                        uint8_t t173 = (t171 < t172);
                                                                                        if (!t173) {
                                                                                            goto gm_lb24;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                {
                                                                                                    uint64_t t174 = gm_l24;
                                                                                                    gm_l25 = t174;
                                                                                                    void * t175 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                    uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                    uint64_t t177 = gm_l25;
                                                                                                    if ((uintptr_t)t177 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t177, t176, gm_srcj26l5irr2klh, 62, 22);
                                                                                                    memmove(((uint8_t *)&F.l26), (((uint8_t *)t175) + (uintptr_t)t177 * 40), 40);
                                                                                                    uint64_t t178 = gm_l22;
                                                                                                    uint8_t t179 = (t178 < ((uint64_t)6ULL));
                                                                                                    if (t179) {
                                                                                                        void * t180 = gm_l0;
                                                                                                        void * t181 = GM_LD(void *, (((uint8_t *)t180) + 8));
                                                                                                        void * t182 = GM_LD(void *, ((uint8_t *)t181));
                                                                                                        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)t181) + 8));
                                                                                                        uint64_t t184 = gm_l14;
                                                                                                        if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcj26l5irr2klh, 63, 52);
                                                                                                        void * t185 = (void *)(((uint8_t *)t182) + (uintptr_t)t184 * 424);
                                                                                                        void * t186 = (void *)((uint8_t *)&F.l26);
                                                                                                        uint8_t t187 = gm_f_asks_2dp3emo(t185, t186);
                                                                                                        gm_l37 = t187;
                                                                                                    } else {
                                                                                                        gm_l37 = ((uint8_t)0);
                                                                                                    }
                                                                                                    uint8_t t188 = gm_l37;
                                                                                                    gm_l27 = t188;
                                                                                                    void * t189 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                    uint64_t t191 = gm_l22;
                                                                                                    uint64_t t192 = (uintptr_t)((uint64_t)0ULL);
                                                                                                    uint64_t t193 = (uintptr_t)t191;
                                                                                                    if (t192 > t193 || t193 > (uintptr_t)t190) gm_trap_slice(t192, t193, t190, gm_srcj26l5irr2klh, 64, 26);
                                                                                                    uint64_t t194 = ((uintptr_t)t191) - (uintptr_t)((uint64_t)0ULL);
                                                                                                    gm_b16_8 t195;
                                                                                                    GM_ST(void *, (uint8_t *)&t195, (void *)(((uint8_t *)t189 + (uintptr_t)((uint64_t)0ULL) * 40)));
                                                                                                    GM_ST(uintptr_t, (uint8_t *)&t195 + 8, (uintptr_t)(t194));
                                                                                                    gm_l28 = t195;
                                                                                                    gm_l29 = ((uint64_t)0ULL);
                                                                                                    {
                                                                                                        for (;;) {
                                                                                                            uint64_t t196 = gm_l29;
                                                                                                            uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                                                            uint8_t t198 = (t196 < t197);
                                                                                                            if (!t198) {
                                                                                                                goto gm_lb29;
                                                                                                            }
                                                                                                            {
                                                                                                                void * t199 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                                                                                uint64_t t200 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                                                                uint64_t t201 = gm_l29;
                                                                                                                {
                                                                                                                    {
                                                                                                                        memmove(((uint8_t *)&F.l30), (((uint8_t *)t199) + (uintptr_t)t201 * 40), 40);
                                                                                                                        {
                                                                                                                            {
                                                                                                                                uint32_t t202 = GM_LD(uint32_t, ((uint8_t *)&F.l30));
                                                                                                                                uint32_t t203 = GM_LD(uint32_t, ((uint8_t *)&F.l26));
                                                                                                                                uint8_t t204 = ((t202 == t203));
                                                                                                                                if (!t204) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                int64_t t205 = GM_LD(int64_t, (((uint8_t *)&F.l30) + 8));
                                                                                                                                int64_t t206 = GM_LD(int64_t, (((uint8_t *)&F.l26) + 8));
                                                                                                                                uint8_t t207 = ((t205 == t206));
                                                                                                                                if (!t207) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                int64_t t208 = GM_LD(int64_t, (((uint8_t *)&F.l30) + 16));
                                                                                                                                int64_t t209 = GM_LD(int64_t, (((uint8_t *)&F.l26) + 16));
                                                                                                                                uint8_t t210 = ((t208 == t209));
                                                                                                                                if (!t210) {
                                                                                                                                    goto gm_lb35;
                                                                                                                                }
                                                                                                                                gm_l27 = ((uint8_t)0);
                                                                                                                                goto gm_lb34;
                                                                                                                            }
gm_lb35:;
                                                                                                                        }
gm_lb34:;
                                                                                                                        goto gm_lb32;
                                                                                                                    }
gm_lb33:;
                                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 64, 17);
                                                                                                                }
gm_lb32:;
                                                                                                            }
gm_lb31:;
                                                                                                            uint64_t t211 = gm_l29;
                                                                                                            uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                                                                                                            gm_l29 = t212;
                                                                                                        }
                                                                                                    }
gm_lb29:;
                                                                                                    uint8_t t213 = gm_l27;
                                                                                                    if (t213) {
                                                                                                        void * t214 = GM_LD(void *, ((uint8_t *)&F.l15));
                                                                                                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                                                                                        uint64_t t216 = gm_l22;
                                                                                                        if ((uintptr_t)t216 >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)t216, t215, gm_srcj26l5irr2klh, 66, 21);
                                                                                                        memmove((((uint8_t *)t214) + (uintptr_t)t216 * 40), ((uint8_t *)&F.l26), 40);
                                                                                                        uint64_t t217 = gm_l22;
                                                                                                        uint64_t r218; bool o219 = __builtin_add_overflow(t217, ((uint64_t)1ULL), &r218);
                                                                                                        if (o219) gm_trap("integer overflow in `+`", gm_srcj26l5irr2klh, 67, 21);
                                                                                                        uint64_t t220 = r218;
                                                                                                        gm_l22 = t220;
                                                                                                    }
                                                                                                    goto gm_lb27;
                                                                                                }
gm_lb28:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 61, 13);
                                                                                            }
gm_lb27:;
                                                                                        }
gm_lb26:;
                                                                                        uint64_t t221 = gm_l24;
                                                                                        uint64_t t222 = (uint64_t)((uint64_t)t221 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l24 = t222;
                                                                                    }
                                                                                }
gm_lb24:;
                                                                            }
                                                                            {
                                                                                uint64_t t223 = gm_l22;
                                                                                void * t224 = gm_l0;
                                                                                void * t225 = GM_LD(void *, (((uint8_t *)t224) + 8));
                                                                                void * t226 = GM_LD(void *, ((uint8_t *)t225));
                                                                                uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)t225) + 8));
                                                                                uint64_t t228 = gm_l13;
                                                                                if ((uintptr_t)t228 >= (uintptr_t)(t227)) gm_trap_index((uintptr_t)t228, t227, gm_srcj26l5irr2klh, 70, 24);
                                                                                uint64_t t229 = GM_LD(uint64_t, (((((uint8_t *)t226) + (uintptr_t)t228 * 424) + 368) + 8));
                                                                                uint8_t t230 = ((t223 == t229));
                                                                                if (t230) {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t231 = (void *)((uint8_t *)&F.l15);
                                                                                uint64_t t232 = gm_l22;
                                                                                gm_f_truncate_4vsvfvc(t231, t232);
                                                                                void * t233 = gm_l0;
                                                                                uint64_t t234 = gm_l14;
                                                                                gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                                                                gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                                                                                void * t237 = gm_l2;
                                                                                void * t238 = gm_l3;
                                                                                gm_t9805qtonbsag t239 = gm_f_copy_for_81bm97m_sso7d0d((void *)NULL, cx, NULL, t233, t234, t236, t237, t238);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_l38 = t239;
                                                                                uint8_t t240 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                                                                                if (t240) {
                                                                                    uint32_t t241 = GM_LD(uint32_t, ((uint8_t *)&gm_l38));
                                                                                    gm_l31 = t241;
                                                                                } else {
                                                                                    goto gm_lb8;
                                                                                }
                                                                                void * t242 = gm_l1;
                                                                                void * t243 = GM_LD(void *, (((uint8_t *)t242) + 8));
                                                                                uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)t242) + 8) + 8));
                                                                                uint32_t t245 = gm_l11;
                                                                                if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_srcj26l5irr2klh, 73, 13);
                                                                                uint32_t t246 = gm_l31;
                                                                                int64_t t247 = (int64_t)t246;
                                                                                GM_ST(int64_t, ((((uint8_t *)t243) + (uintptr_t)t245 * 40) + 32), t247);
                                                                                gm_l4 = ((uint8_t)1);
                                                                                goto gm_lb9;
                                                                            }
                                                                        }
gm_lb10:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 47, 9);
                                                                    }
                                                                }
gm_lb9:;
                                                            }
                                                        }
gm_lb8:;
                                                    }
                                                    {
                                                        uint64_t t248 = gm_l9;
                                                        uint64_t t249 = (uint64_t)((uint64_t)t248 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l9 = t249;
                                                    }
                                                }
                                            }
gm_lb6:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 45, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t250 = gm_l6;
                    uint64_t t251 = (uint64_t)((uint64_t)t250 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t251;
                }
            }
        }
gm_lb1:;
    }
    {
        uint8_t t252 = gm_l4;
        F.ret = t252;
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
__attribute__((aligned(4))) uint32_t gm_f_stored_at_5eiqc1u(void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, int64_t a5) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stored_at_5eiqc1u F;
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* at */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* c */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* v */
    void * gm_l14; /* i */
    GM_STACK_CHECK(&F, 546u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    F.l5 = a5;
    gm_closure t14 = ((gm_closure){(void *)gm_f_is_it_dp9sbi5, (void *)&F.h, cx});
    F.l6 = t14;
    F.l7 = ((int64_t)0LL);
    void * t15 = F.l1;
    gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t15) + 128));
    gm_l8 = t16;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l9;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t23 = gm_l9;
                {
                    {
                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                        gm_l10 = t24;
                        void * t25 = F.l1;
                        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 88));
                        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 88) + 8));
                        uint32_t t28 = gm_l10;
                        if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcj26l5irr2klh, 196, 18);
                        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t26) + (uintptr_t)t28 * 88));
                        gm_l11 = t29;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t31 = gm_l12;
                                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t33 = (t31 < t32);
                                if (!t33) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t36 = gm_l12;
                                    {
                                        {
                                            uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                                            gm_l13 = t37;
                                            void * t38 = F.l1;
                                            void * t39 = GM_LD(void *, (((uint8_t *)t38) + 8));
                                            uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 8) + 8));
                                            uint32_t t41 = gm_l13;
                                            if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcj26l5irr2klh, 197, 19);
                                            void * t42 = (void *)(((uint8_t *)t39) + (uintptr_t)t41 * 40);
                                            gm_l14 = t42;
                                            void * t43 = F.l1;
                                            void * t44 = gm_l14;
                                            gm_closure t45 = ((gm_closure){(void *)gm_f_fn_pqlsl5b, (void *)&F.h, cx});
                                            gm_f_for_each_operand_or5iqkt(t43, t44, t45);
                                            if (gm_unw.kind) {
                                                goto gm_ll30;
                                            }
                                            {
                                                {
                                                    void * t46 = gm_l14;
                                                    gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t46));
                                                    gm_t9qkh0rsooc8d t48;
                                                    GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)43ULL));
                                                    gm_t9qkh0rsooc8d t49;
                                                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)44ULL));
                                                    gm_t0am46iohlpol t50;
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 0), t48);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 1), t49);
                                                    uint8_t t51 = 0;
                                                    if (gm_eqskds3peaki(((uint8_t *)&t50) + 0, ((uint8_t *)&t47))) t51 = 1;
                                                    if (gm_eqskds3peaki(((uint8_t *)&t50) + 1, ((uint8_t *)&t47))) t51 = 1;
                                                    uint8_t t52 = (uint8_t)(t51);
                                                    if (!t52) {
                                                        goto gm_lb12;
                                                    }
                                                    gm_closure t53 = F.l6;
                                                    void * t54 = gm_l14;
                                                    uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t54) + 8));
                                                    gm_closure t56 = t53;
                                                    gm_node *ccx57 = t56.cx;
                                                    void * t58 = t56.code;
                                                    uint8_t t59;
                                                    if (GM_PTR_TAGGED(t58)) {
                                                        t59 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t58))(t55);
                                                    } else {
                                                        t59 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t58)(t56.env, ccx57, NULL, t55);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll30;
                                                    }
                                                    if (!t59) {
                                                        goto gm_lb12;
                                                    }
                                                    int64_t t60 = F.l7;
                                                    int64_t r61; bool o62 = __builtin_sub_overflow(t60, ((int64_t)1LL), &r61);
                                                    if (o62) gm_trap("integer overflow in `-`", gm_srcj26l5irr2klh, 199, 57);
                                                    int64_t t63 = r61;
                                                    F.l7 = t63;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 196, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t64 = gm_l12;
                                uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                gm_l12 = t65;
                            }
                        }
                        goto gm_ls66;
gm_ll30:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb6; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb8; }
                        }
                        goto gm_ll17;
gm_ls66:;
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj26l5irr2klh, 195, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l9;
            uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t68;
        }
    }
    goto gm_ls69;
gm_ll17:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls69:;
gm_lb1:;
    void * t70 = F.l0;
    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)t70) + 352));
    if (!((uint64_t)(t71) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcj26l5irr2klh, 202, 13);
    int64_t t72 = (int64_t)t71;
    F.l15 = t72;
    F.l16 = ((uint32_t)4294967295ULL);
    void * t73 = F.l1;
    uint32_t t74 = gm_l2;
    uint64_t t75 = gm_l3;
    gm_closure t76 = ((gm_closure){(void *)gm_f_fn_onqnqla, (void *)&F.h, cx});
    gm_f_before_m5vv33a(t73, t74, t75, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t77 = F.l16;
    F.ret = t77;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_word_mt_3257cp9(void * a0);
