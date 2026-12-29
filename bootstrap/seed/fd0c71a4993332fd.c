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
typedef struct gm_csssvru8fpqlpu { int64_t f0; int64_t f1; } gm_csssvru8fpqlpu;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int64_t a[3]; } gm_t7vno1ieejig6;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { int64_t f0; int64_t f1; } gm_tnbj29n9esf70;
typedef struct { uint32_t a[3]; } gm_tnvjvq9sj1ue3;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csssvru8fpqlpu) == 16 && _Alignof(gm_csssvru8fpqlpu) == 8 && offsetof(gm_csssvru8fpqlpu, f0) == 0 && offsetof(gm_csssvru8fpqlpu, f1) == 8, "layout of `Range64`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t7vno1ieejig6) == 24 && _Alignof(gm_t7vno1ieejig6) == 8 && offsetof(gm_t7vno1ieejig6, a) == 0, "layout of `[3]i64`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; } gm_t8d5d2ep1fo6t;
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_tnvjvq9sj1ue3 f0; uint8_t p1[4]; gm_t7vno1ieejig6 f1; uint8_t f2; uint8_t p3[7]; int64_t f3; int64_t f4; } gm_thukncdqfrg3l;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
_Static_assert(sizeof(gm_tnbj29n9esf70) == 16 && _Alignof(gm_tnbj29n9esf70) == 8 && offsetof(gm_tnbj29n9esf70, f0) == 0 && offsetof(gm_tnbj29n9esf70, f1) == 8, "layout of `(i64, i64)`");
_Static_assert(sizeof(gm_tnvjvq9sj1ue3) == 12 && _Alignof(gm_tnvjvq9sj1ue3) == 4 && offsetof(gm_tnvjvq9sj1ue3, a) == 0, "layout of `[3]u32`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
typedef struct { uint32_t f0; uint32_t f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; uint32_t f3; uint32_t f4; gm_t9qkh0rsooc8d f5; gm_t9qkh0rsooc8d f6; uint8_t f7; uint8_t pe[1]; } gm_tv5o6dr8l0us0;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tnbj29n9esf70 f1; } gm_tvmpu3ad9d6v5;
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_thukncdqfrg3l f1; uint64_t f2; uint8_t f3; uint8_t pe[7]; } gm_t69l2j1rmmd08;
_Static_assert(sizeof(gm_t8d5d2ep1fo6t) == 4 && _Alignof(gm_t8d5d2ep1fo6t) == 1 && offsetof(gm_t8d5d2ep1fo6t, f0) == 0 && offsetof(gm_t8d5d2ep1fo6t, f1) == 1 && offsetof(gm_t8d5d2ep1fo6t, f2) == 2 && offsetof(gm_t8d5d2ep1fo6t, f3) == 3, "layout of `(Punct, Punct, Punct, Punct)`");
typedef struct { gm_trqfvmjtt4sij f0; gm_ti1pf1a08scv7 f1; gm_ti1pf1a08scv7 f2; } gm_t9j1of8uoqp74;
typedef struct { gm_thukncdqfrg3l f0; uint32_t f1; uint8_t p2[4]; int64_t f2; uint8_t f3; uint8_t pe[7]; } gm_tfolnq7mlog4n;
_Static_assert(sizeof(gm_thukncdqfrg3l) == 64 && _Alignof(gm_thukncdqfrg3l) == 8 && offsetof(gm_thukncdqfrg3l, f0) == 0 && offsetof(gm_thukncdqfrg3l, f1) == 16 && offsetof(gm_thukncdqfrg3l, f2) == 40 && offsetof(gm_thukncdqfrg3l, f3) == 48 && offsetof(gm_thukncdqfrg3l, f4) == 56, "layout of `Affine`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
typedef struct { gm_thukncdqfrg3l f0; int64_t f1; } gm_tl899ol21htlr;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_thukncdqfrg3l f0; uint8_t f1; uint8_t pe[7]; } gm_ttuei6b20gect;
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_tv5o6dr8l0us0) == 24 && _Alignof(gm_tv5o6dr8l0us0) == 4 && offsetof(gm_tv5o6dr8l0us0, f0) == 0 && offsetof(gm_tv5o6dr8l0us0, f1) == 4 && offsetof(gm_tv5o6dr8l0us0, f2) == 8 && offsetof(gm_tv5o6dr8l0us0, f3) == 12 && offsetof(gm_tv5o6dr8l0us0, f4) == 16 && offsetof(gm_tv5o6dr8l0us0, f5) == 20 && offsetof(gm_tv5o6dr8l0us0, f6) == 21 && offsetof(gm_tv5o6dr8l0us0, f7) == 22, "layout of `Sum`");
_Static_assert(sizeof(gm_tvmpu3ad9d6v5) == 24 && _Alignof(gm_tvmpu3ad9d6v5) == 8 && offsetof(gm_tvmpu3ad9d6v5, f0) == 0 && offsetof(gm_tvmpu3ad9d6v5, f1) == 8, "layout of `Slot(u32, Range64)`");
_Static_assert(sizeof(gm_t69l2j1rmmd08) == 88 && _Alignof(gm_t69l2j1rmmd08) == 8 && offsetof(gm_t69l2j1rmmd08, f0) == 0 && offsetof(gm_t69l2j1rmmd08, f1) == 8 && offsetof(gm_t69l2j1rmmd08, f2) == 72 && offsetof(gm_t69l2j1rmmd08, f3) == 80, "layout of `Touch`");
_Static_assert(sizeof(gm_t9j1of8uoqp74) == 168 && _Alignof(gm_t9j1of8uoqp74) == 8 && offsetof(gm_t9j1of8uoqp74, f0) == 0 && offsetof(gm_t9j1of8uoqp74, f1) == 40 && offsetof(gm_t9j1of8uoqp74, f2) == 104, "layout of `Round`");
_Static_assert(sizeof(gm_tfolnq7mlog4n) == 88 && _Alignof(gm_tfolnq7mlog4n) == 8 && offsetof(gm_tfolnq7mlog4n, f0) == 0 && offsetof(gm_tfolnq7mlog4n, f1) == 64 && offsetof(gm_tfolnq7mlog4n, f2) == 72 && offsetof(gm_tfolnq7mlog4n, f3) == 80, "layout of `Bound`");
_Static_assert(sizeof(gm_tl899ol21htlr) == 72 && _Alignof(gm_tl899ol21htlr) == 8 && offsetof(gm_tl899ol21htlr, f0) == 0 && offsetof(gm_tl899ol21htlr, f1) == 64, "layout of `Floor`");
_Static_assert(sizeof(gm_ttuei6b20gect) == 72 && _Alignof(gm_ttuei6b20gect) == 8 && offsetof(gm_ttuei6b20gect, f0) == 0 && offsetof(gm_ttuei6b20gect, f1) == 64, "layout of `?Affine`");
struct gm_fr_avoids_mpt25fc {
    gm_frame h;
    void * l0; /* r */
    uint32_t l3; /* b */
    gm_ti1pf1a08scv7 l5; /* seen */
    gm_trqfvmjtt4sij l6; /* work */
    uint8_t ret;
};
struct gm_fr_both_hold_0f1ucu0 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_copied_rmmradr {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fcinhvp {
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
struct gm_fr_empty_slice_l0kg21i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n44tb4r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_sc53cu2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_5a73mq6 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_9n9d55l {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_e31atda {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_checks_628iom1 {
    gm_frame h;
    gm_tv02ib90236ti l4; /* i */
    gm_tv02ib90236ti l6; /* c */
    gm_thukncdqfrg3l l8; /* a */
    uint8_t ret;
};
struct gm_fr_find_hashed_cbp0cv5 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_k5ap8tj {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_l8701d4 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hb6lt4h {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_iegifbl {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_flatten_6jvbt03 {
    gm_frame h;
    void * l2; /* dom */
    gm_t9j1of8uoqp74 l5; /* r */
    gm_trqfvmjtt4sij l20; /* from */
    gm_trqfvmjtt4sij l25; /* ways */
    gm_tv02ib90236ti l37; /* i */
    gm_tv02ib90236ti l50; /* t */
    uint8_t ret;
};
struct gm_fr_fn_4igrkui {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_b1hf3tu_16 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_27 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_28 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_trfu4bu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_get_dk5gh28 {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_get_q3uemcr {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_7ncmhk5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_9ub9tad {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_gsr5sn1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_70470jk {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_8lre197 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hot_rkdr4ka {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_invent_icumm4c {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_is_bound_d4iemip {
    gm_frame h;
    gm_tv02ib90236ti l2; /* i */
    gm_thukncdqfrg3l l3; /* a */
    uint8_t ret;
};
struct gm_fr_is_fixed_or_none_26uibme {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_float_mt_r8s24bo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_pick_8rqqp1d {
    gm_frame h;
    gm_tv02ib90236ti l2; /* i */
    gm_tv02ib90236ti l4; /* c */
    uint8_t ret;
};
struct gm_fr_is_remat_hp629pm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_tested_b4nbo6c {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_wide_h4viaqh {
    gm_frame h;
    gm_tv02ib90236ti l8; /* i */
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_len_0uv0g9s {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_negated_l0fc37b {
    gm_frame h;
    gm_tv02ib90236ti l2; /* i */
    uint32_t ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_note_straight_iopmt00 {
    gm_frame h;
    gm_tv02ib90236ti l2; /* i */
    gm_thukncdqfrg3l l3; /* a */
    gm_thukncdqfrg3l l4; /* b */
    gm_b0_1 ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_push_61b25nh {
    gm_frame h;
    gm_tl899ol21htlr l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_6fomkur {
    gm_frame h;
    gm_tfolnq7mlog4n l1; /* x */
    gm_b0_1 ret;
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
struct gm_fr_put_33kejrs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_t9h4ms4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_v6g5pup {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reads_ahead_8pr9tps {
    gm_frame h;
    gm_t69l2j1rmmd08 l3; /* t */
    uint8_t ret;
};
struct gm_fr_reads_of_oo1uoas {
    gm_frame h;
    gm_tv02ib90236ti l6; /* i */
    uint64_t ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5dhp5la {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_n36dcm2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_8hbo1q9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_settles_80egp13 {
    gm_frame h;
    gm_tv02ib90236ti l2; /* i */
    uint8_t ret;
};
struct gm_fr_sort_by_egbtonb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_out_cnk4snr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stands_osap5j2 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_ur5of0j {
    gm_frame h;
    gm_tv02ib90236ti l2; /* i */
    gm_tv02ib90236ti ret;
};
struct gm_fr_way_in7tp2t {
    gm_frame h;
    gm_tv02ib90236ti l4; /* t */
    gm_t9805qtonbsag ret;
};
inline bool gm_eq6v4d8iuf5n(const uint8_t *a, const uint8_t *b);
inline bool gm_eqa1ut6jr0fc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b);
inline bool gm_eqsqt22rph28(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_affine_mbovgtp(void *gm_out, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_at_end_il7hk9v(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_at_start_0otvdso(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_avoids_mpt25fc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint8_t gm_f_avoids_mpt25fc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint8_t gm_f_avoids_mpt25fc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint32_t gm_f_both_hold_0f1ucu0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_both_hold_0f1ucu0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_both_hold_0f1ucu0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_const_of_nsm1q4e(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fcinhvp(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_l0kg21i(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n44tb4r(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_sc53cu2(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5a73mq6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5a73mq6_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5a73mq6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_find_checks_628iom1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_find_checks_628iom1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_find_checks_628iom1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_cbp0cv5(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_l8701d4(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hb6lt4h(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_flatten_6jvbt03(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3);
__attribute__((aligned(4))) uint8_t gm_f_flatten_6jvbt03_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3);
__attribute__((aligned(4))) uint8_t gm_f_flatten_6jvbt03_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4igrkui(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_28(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_trfu4bu(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_dk5gh28(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9ub9tad(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9ub9tad_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9ub9tad_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_70470jk(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_70470jk_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_70470jk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_8lre197(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_hot_rkdr4ka(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint8_t gm_f_in_lanes_oab4iar(gm_csssvru8fpqlpu a0, uint64_t a1, uint8_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_introsort_l0ks50g(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_bool_val_svuae7k(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_is_bound_d4iemip(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_bound_d4iemip_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_bound_d4iemip_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_fixed_or_none_26uibme(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_fixed_vce74sm(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_mt_r8s24bo(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) uint8_t gm_f_is_pick_8rqqp1d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_pick_8rqqp1d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_pick_8rqqp1d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_pure_ik3hok8(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_remat_hp629pm(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_sum_sf9rn7t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_sum_sf9rn7t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_sum_sf9rn7t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_tested_b4nbo6c(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_wide_h4viaqh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_wide_h4viaqh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_wide_h4viaqh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_word_egsndlo(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_len_0uv0g9s(void * a0);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) uint64_t gm_f_mt_size_9s6dhbq(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_negate_cc_31ktj0u(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) uint32_t gm_f_negated_l0fc37b(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_negated_l0fc37b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_negated_l0fc37b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_straight_iopmt00(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_straight_iopmt00_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_straight_iopmt00_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_61b25nh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_61b25nh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_61b25nh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6fomkur(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6fomkur_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6fomkur_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t9h4ms4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t9h4ms4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t9h4ms4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) gm_csssvru8fpqlpu gm_f_range_of_3ff22im(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_reads_ahead_8pr9tps(void * a0);
__attribute__((aligned(4))) uint64_t gm_f_reads_of_oo1uoas(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5dhp5la(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5dhp5la_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5dhp5la_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n36dcm2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n36dcm2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n36dcm2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint32_t gm_f_remove_10muhi8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_settles_80egp13(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_egbtonb(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_sort_out_cnk4snr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_sort_out_cnk4snr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_sort_out_cnk4snr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_stands_osap5j2(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) void * gm_f_terminator_vfgmu2g(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_view_ur5of0j(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tv02ib90236ti gm_f_view_ur5of0j_c(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_in7tp2t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_in7tp2t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_in7tp2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
extern const uint8_t gm_c83rhrch6ft[24] __attribute__((aligned(8)));
extern const uint8_t gm_cc7le0gq85n[16] __attribute__((aligned(8)));
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcegq43u5q468e[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eq6v4d8iuf5n(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqsqt22rph28(a + 0, b + 0)) return false;
    if (!gm_eqsqt22rph28(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqa1ut6jr0fc(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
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
inline bool gm_eqsqt22rph28(const uint8_t *a, const uint8_t *b) {
    return GM_LD(int64_t, a) == GM_LD(int64_t, b);
}
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_copied_rmmradr F;
    gm_b16_8 gm_l0; /* xs */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t5 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t7 = gm_l0;
    gm_b0_1 t8 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_copied_rmmradr F;
    gm_b16_8 gm_l0; /* xs */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t5 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t7 = gm_l0;
    gm_b0_1 t8 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_copied_rmmradr F;
    gm_b16_8 gm_l0; /* xs */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t5 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t7 = gm_l0;
    gm_b0_1 t8 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fcinhvp(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fcinhvp F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_l0kg21i(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_l0kg21i F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n44tb4r(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n44tb4r F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_sc53cu2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_sc53cu2 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5a73mq6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2) {
    struct gm_fr_entry_5a73mq6 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tnbj29n9esf70 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_l8701d4(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_9ub9tad((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l1;
        gm_tnbj29n9esf70 t64 = gm_l2;
        gm_tvmpu3ad9d6v5 t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tnbj29n9esf70, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tvmpu3ad9d6v5, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 8);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5a73mq6_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2) {
    struct gm_fr_entry_5a73mq6 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tnbj29n9esf70 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_l8701d4(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_9ub9tad_s8bq5vr((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l1;
        gm_tnbj29n9esf70 t64 = gm_l2;
        gm_tvmpu3ad9d6v5 t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tnbj29n9esf70, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tvmpu3ad9d6v5, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 8);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5a73mq6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2) {
    struct gm_fr_entry_5a73mq6 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tnbj29n9esf70 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_l8701d4(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_9ub9tad_sso7d0d((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l1;
        gm_tnbj29n9esf70 t64 = gm_l2;
        gm_tvmpu3ad9d6v5 t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tnbj29n9esf70, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tvmpu3ad9d6v5, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 8);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_entry_9n9d55l F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 511u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_cbp0cv5(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_gsr5sn1((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_t9805qtonbsag t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_entry_9n9d55l F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 511u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_cbp0cv5(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_gsr5sn1_s8bq5vr((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_t9805qtonbsag t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_entry_9n9d55l F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 511u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_cbp0cv5(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_gsr5sn1_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_t9805qtonbsag t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5_s8bq5vr((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_cbp0cv5(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_cbp0cv5 F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 8);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_td9pjmr(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_k5ap8tj F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 8);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_td9pjmr(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_l8701d4(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_l8701d4 F;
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
                            uint8_t t62 = gm_f_key_eq_td9pjmr(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hb6lt4h(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hb6lt4h F;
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
    uint64_t t11 = gm_f_key_hash_nkn0rq8(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_cbp0cv5(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_iegifbl F;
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
    uint64_t t11 = gm_f_key_hash_nkn0rq8(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_k5ap8tj(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4igrkui(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_4igrkui F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_flatten_6jvbt03 *)((&F.h)->up))->l2));
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)t5));
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_srcegq43u5q468e, 101, 34);
    uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t6 * 4));
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_flatten_6jvbt03 *)((&F.h)->up))->l2));
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 40));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 40) + 8));
    void * t11 = gm_l1;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    if ((uintptr_t)t12 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t12, t10, gm_srcegq43u5q468e, 101, 48);
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)t9) + (uintptr_t)t12 * 4));
    uint8_t t14 = (t7 < t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_16 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 4 != 0) gm_trap_misaligned((uintptr_t)t2, 4, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_27 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 4 != 0) gm_trap_misaligned((uintptr_t)t2, 4, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_28(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_28 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_dk5gh28(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_dk5gh28 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 118u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_hb6lt4h(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tqs5p4n2tq19v t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 8) + 4));
    gm_tqs5p4n2tq19v t13;
    GM_ST(uint8_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[1] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_q3uemcr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_iegifbl(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 8) + 4));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9ub9tad(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_9ub9tad F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_28));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9ub9tad_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_9ub9tad F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_28));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9ub9tad_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_9ub9tad F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_28));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_gsr5sn1 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_16));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_gsr5sn1 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_16));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_gsr5sn1 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_16));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_70470jk_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_70470jk F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_n44tb4r();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_70470jk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_70470jk F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_n44tb4r();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_8lre197 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_sc53cu2();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_8lre197 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_sc53cu2();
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
inline __attribute__((aligned(4))) uint8_t gm_f_hot_rkdr4ka(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_hot_rkdr4ka F;
    uint32_t gm_l0; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_tf5srh4mp4b3i gm_l2;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_flatten_6jvbt03 *)((&F.h)->up))->l5));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    uint32_t t7 = gm_l0;
    gm_tf5srh4mp4b3i t8 = gm_f_index_of_41b084m(t6, t7);
    gm_l2 = t8;
    {
        {
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 103, 34);
    }
gm_lb1:;
    uint8_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_invent_icumm4c F;
    void * gm_l0; /* z */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 24);
    uint32_t t7 = gm_l2;
    gm_b0_1 t8 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 168);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_put_v6g5pup((void *)NULL, cx, NULL, t10, t11, ((uint8_t)1));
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
inline __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_invent_icumm4c F;
    void * gm_l0; /* z */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 24);
    uint32_t t7 = gm_l2;
    gm_b0_1 t8 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 168);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_put_v6g5pup_s8bq5vr((void *)NULL, cx, NULL, t10, t11, ((uint8_t)1));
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
inline __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_invent_icumm4c F;
    void * gm_l0; /* z */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 24);
    uint32_t t7 = gm_l2;
    gm_b0_1 t8 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 168);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_put_v6g5pup_sso7d0d((void *)NULL, cx, NULL, t10, t11, ((uint8_t)1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_fixed_or_none_26uibme(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_fixed_or_none_26uibme F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint32_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint8_t t6 = gm_f_is_fixed_vce74sm(t4, t5);
        gm_l2 = t6;
    }
    uint8_t t7 = gm_l2;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_mt_r8s24bo(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_mt_r8s24bo F;
    gm_t9qkh0rsooc8d gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)8ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)10ULL));
    gm_tk22flr9mh3ql t6;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 1), t4);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 2), t5);
    uint8_t t7 = 0;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 0, ((uint8_t *)&t2))) t7 = 1;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 1, ((uint8_t *)&t2))) t7 = 1;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 2, ((uint8_t *)&t2))) t7 = 1;
    uint8_t t8 = (uint8_t)(t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_remat_hp629pm(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_remat_hp629pm F;
    void * gm_l0; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 29u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t2));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)1ULL));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)3ULL));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)4ULL));
    gm_t8d5d2ep1fo6t t8;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 0), t4);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 1), t5);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 2), t6);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 3), t7);
    uint8_t t9 = 0;
    if (gm_eqskds3peaki(((uint8_t *)&t8) + 0, ((uint8_t *)&t3))) t9 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t8) + 1, ((uint8_t *)&t3))) t9 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t8) + 2, ((uint8_t *)&t3))) t9 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t8) + 3, ((uint8_t *)&t3))) t9 = 1;
    uint8_t t10 = (uint8_t)(t9);
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_tested_b4nbo6c(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_tested_b4nbo6c F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    void * t5 = gm_l0;
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t5) + 504));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    uint32_t t8 = gm_l1;
    gm_tf5srh4mp4b3i t9 = gm_f_index_of_41b084m(t7, t8);
    gm_l3 = t9;
    {
        {
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
            if (t10) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 298, 58);
    }
gm_lb1:;
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_td9pjmr F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 101u);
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
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)t13));
    uint8_t t15 = ((t12 == t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_nkn0rq8 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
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
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash467d5cm1d5(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_len_0uv0g9s(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_len_0uv0g9s F;
    void * gm_l0; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 24));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_570g79n F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    uint32_t gm_l2; /* x */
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
        gm_t9805qtonbsag t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l1;
    uint64_t x13 = t10;
    uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t14 = r11;
    if ((uintptr_t)t14 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t14, t9, gm_srcrgc9bkquf6nr, 148, 10);
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t14 * 4));
    gm_l2 = t15;
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
    uint64_t t20 = gm_l1;
    uint64_t x23 = t20;
    uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t24 = r21;
    uint64_t t25 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t19) gm_trap_slice(t25, t26, t19, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t28);
    uint32_t t29 = gm_l2;
    gm_t9805qtonbsag t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t30), t29);
    ((uint8_t *)&t30)[4] = 1;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_61b25nh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_61b25nh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_l0kg21i();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_n36dcm2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_61b25nh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_61b25nh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_l0kg21i();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_n36dcm2_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_61b25nh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_61b25nh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_l0kg21i();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_n36dcm2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6fomkur(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_6fomkur F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fcinhvp();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5dhp5la((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)a1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6fomkur_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_6fomkur F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fcinhvp();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5dhp5la_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)a1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6fomkur_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_6fomkur F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fcinhvp();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5dhp5la_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)a1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t9h4ms4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2) {
    struct gm_fr_put_t9h4ms4 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tnbj29n9esf70 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tnbj29n9esf70 t4 = gm_l2;
    gm_f_entry_5a73mq6((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tnbj29n9esf70 t7 = gm_l2;
        GM_ST(gm_tnbj29n9esf70, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t9h4ms4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2) {
    struct gm_fr_put_t9h4ms4 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tnbj29n9esf70 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tnbj29n9esf70 t4 = gm_l2;
    gm_f_entry_5a73mq6_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tnbj29n9esf70 t7 = gm_l2;
        GM_ST(gm_tnbj29n9esf70, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t9h4ms4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tnbj29n9esf70 a2) {
    struct gm_fr_put_t9h4ms4 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tnbj29n9esf70 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tnbj29n9esf70 t4 = gm_l2;
    gm_f_entry_5a73mq6_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tnbj29n9esf70 t7 = gm_l2;
        GM_ST(gm_tnbj29n9esf70, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_put_v6g5pup F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_9n9d55l((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_put_v6g5pup F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_9n9d55l_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_put_v6g5pup F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_9n9d55l_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5dhp5la(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5dhp5la F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5dhp5la_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5dhp5la F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5dhp5la_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5dhp5la F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n36dcm2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_n36dcm2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n36dcm2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_n36dcm2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n36dcm2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_n36dcm2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) void gm_f_sort_by_egbtonb(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_egbtonb F;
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
    gm_f_introsort_l0ks50g(t2, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_stands_osap5j2(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stands_osap5j2 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l4;
    uint32_t t5 = gm_l1;
    gm_l2 = t5;
    {
        for (;;) {
            void * t6 = gm_l0;
            void * t7 = (void *)(((uint8_t *)t6) + 232);
            uint32_t t8 = gm_l2;
            gm_t9805qtonbsag t9 = gm_f_get_q3uemcr(t7, t8);
            gm_l4 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
            if (!t10) {
                goto gm_lb1;
            }
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            gm_l3 = t11;
            {
                uint32_t t12 = gm_l3;
                gm_l2 = t12;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint32_t t13 = gm_l2;
    F.ret = t13;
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
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline __attribute__((aligned(4))) uint8_t gm_f_avoids_mpt25fc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_avoids_mpt25fc F;
    void * gm_l1; /* f */
    uint32_t gm_l2; /* d */
    uint32_t gm_l4; /* last */
    uint8_t gm_l7; /* found */
    uint32_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l9;
    uint32_t t5 = F.l3;
    uint32_t t6 = gm_l4;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        gm_ti1pf1a08scv7 t8;
        gm_f_hash_map_70470jk((void *)&t8, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t8;
    }
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_go2qg0b((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t9;
    }
    void * t10 = (void *)((uint8_t *)&F.l6);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint8_t)0);
    {
        for (;;) {
            void * t14 = (void *)((uint8_t *)&F.l6);
            gm_t9805qtonbsag t15 = gm_f_pop_570g79n(t14);
            gm_l9 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (!t16) {
                goto gm_lb1;
            }
            uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
            gm_l8 = t17;
            {
                uint32_t t18 = gm_l8;
                uint32_t t19 = gm_l4;
                uint8_t t20 = ((t18 == t19));
                if (t20) {
                    gm_l7 = ((uint8_t)1);
                }
                void * t21 = gm_l1;
                void * t22 = gm_l1;
                uint32_t t23 = gm_l8;
                void * t24 = gm_f_terminator_vfgmu2g(t22, t23);
                gm_closure t25 = ((gm_closure){(void *)gm_f_fn_trfu4bu, (void *)&F.h, cx});
                gm_b0_1 t26 = gm_f_for_each_target_sfeq8sn((void *)NULL, cx, NULL, t21, t24, t25);
                if (gm_unw.kind) {
                    goto gm_ll13;
                }
            }
gm_lb3:;
        }
    }
    goto gm_ls27;
gm_ll13:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls27:;
gm_lb1:;
    uint8_t t28 = gm_l7;
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_avoids_mpt25fc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_avoids_mpt25fc F;
    void * gm_l1; /* f */
    uint32_t gm_l2; /* d */
    uint32_t gm_l4; /* last */
    uint8_t gm_l7; /* found */
    uint32_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l9;
    uint32_t t5 = F.l3;
    uint32_t t6 = gm_l4;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        gm_ti1pf1a08scv7 t8;
        gm_f_hash_map_70470jk_s8bq5vr((void *)&t8, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t8;
    }
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t9;
    }
    void * t10 = (void *)((uint8_t *)&F.l6);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint8_t)0);
    {
        for (;;) {
            void * t14 = (void *)((uint8_t *)&F.l6);
            gm_t9805qtonbsag t15 = gm_f_pop_570g79n(t14);
            gm_l9 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (!t16) {
                goto gm_lb1;
            }
            uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
            gm_l8 = t17;
            {
                uint32_t t18 = gm_l8;
                uint32_t t19 = gm_l4;
                uint8_t t20 = ((t18 == t19));
                if (t20) {
                    gm_l7 = ((uint8_t)1);
                }
                void * t21 = gm_l1;
                void * t22 = gm_l1;
                uint32_t t23 = gm_l8;
                void * t24 = gm_f_terminator_vfgmu2g(t22, t23);
                gm_closure t25 = ((gm_closure){(void *)gm_f_fn_trfu4bu, (void *)&F.h, cx});
                gm_b0_1 t26 = gm_f_for_each_target_sfeq8sn_s8bq5vr((void *)NULL, cx, NULL, t21, t24, t25);
                if (gm_unw.kind) {
                    goto gm_ll13;
                }
            }
gm_lb3:;
        }
    }
    goto gm_ls27;
gm_ll13:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls27:;
gm_lb1:;
    uint8_t t28 = gm_l7;
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_avoids_mpt25fc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_avoids_mpt25fc F;
    void * gm_l1; /* f */
    uint32_t gm_l2; /* d */
    uint32_t gm_l4; /* last */
    uint8_t gm_l7; /* found */
    uint32_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l9;
    uint32_t t5 = F.l3;
    uint32_t t6 = gm_l4;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        gm_ti1pf1a08scv7 t8;
        gm_f_hash_map_70470jk_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t8;
    }
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_go2qg0b_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t9;
    }
    void * t10 = (void *)((uint8_t *)&F.l6);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint8_t)0);
    {
        for (;;) {
            void * t14 = (void *)((uint8_t *)&F.l6);
            gm_t9805qtonbsag t15 = gm_f_pop_570g79n(t14);
            gm_l9 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (!t16) {
                goto gm_lb1;
            }
            uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
            gm_l8 = t17;
            {
                uint32_t t18 = gm_l8;
                uint32_t t19 = gm_l4;
                uint8_t t20 = ((t18 == t19));
                if (t20) {
                    gm_l7 = ((uint8_t)1);
                }
                void * t21 = gm_l1;
                void * t22 = gm_l1;
                uint32_t t23 = gm_l8;
                void * t24 = gm_f_terminator_vfgmu2g(t22, t23);
                gm_closure t25 = ((gm_closure){(void *)gm_f_fn_trfu4bu, (void *)&F.h, cx});
                gm_b0_1 t26 = gm_f_for_each_target_sfeq8sn_sso7d0d((void *)NULL, cx, NULL, t21, t24, t25);
                if (gm_unw.kind) {
                    goto gm_ll13;
                }
            }
gm_lb3:;
        }
    }
    goto gm_ls27;
gm_ll13:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls27:;
gm_lb1:;
    uint8_t t28 = gm_l7;
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_both_hold_0f1ucu0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_both_hold_0f1ucu0 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* b */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l3;
    uint32_t gm_l4;
    uint8_t gm_l5;
    uint32_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        uint32_t t4 = gm_l2;
        gm_l3 = t4;
    } else {
        uint32_t t5 = gm_l2;
        uint8_t t6 = ((t5 == ((uint32_t)4294967295ULL)));
        if (t6) {
            gm_l5 = ((uint8_t)1);
        } else {
            uint32_t t7 = gm_l1;
            uint32_t t8 = gm_l2;
            uint8_t t9 = ((t7 == t8));
            gm_l5 = t9;
        }
        uint8_t t10 = gm_l5;
        if (t10) {
            uint32_t t11 = gm_l1;
            gm_l4 = t11;
        } else {
            void * t12 = gm_l0;
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
            gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
            gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
            uint32_t t16 = gm_l1;
            uint32_t t17 = gm_l2;
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
            gm_tv02ib90236ti t19;
            GM_ST(uint8_t, (uint8_t *)&t19 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t19 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t19 + 28, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 0), t18);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 1), t13);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 2), t14);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 3), t15);
            GM_ST(uint8_t, ((uint8_t *)&t19 + 4), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t16);
            GM_ST(uint32_t, ((uint8_t *)&t19 + 12), t17);
            GM_ST(uint32_t, ((uint8_t *)&t19 + 16), ((uint32_t)4294967295ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 20), ((uint32_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 24), ((uint32_t)0ULL));
            GM_ST(int64_t, ((uint8_t *)&t19 + 32), ((int64_t)0LL));
            uint32_t t20 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t12, &t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
        }
        uint32_t t21 = gm_l4;
        gm_l3 = t21;
    }
    uint32_t t22 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_both_hold_0f1ucu0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_both_hold_0f1ucu0 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* b */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l3;
    uint32_t gm_l4;
    uint8_t gm_l5;
    uint32_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        uint32_t t4 = gm_l2;
        gm_l3 = t4;
    } else {
        uint32_t t5 = gm_l2;
        uint8_t t6 = ((t5 == ((uint32_t)4294967295ULL)));
        if (t6) {
            gm_l5 = ((uint8_t)1);
        } else {
            uint32_t t7 = gm_l1;
            uint32_t t8 = gm_l2;
            uint8_t t9 = ((t7 == t8));
            gm_l5 = t9;
        }
        uint8_t t10 = gm_l5;
        if (t10) {
            uint32_t t11 = gm_l1;
            gm_l4 = t11;
        } else {
            void * t12 = gm_l0;
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
            gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
            gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
            uint32_t t16 = gm_l1;
            uint32_t t17 = gm_l2;
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
            gm_tv02ib90236ti t19;
            GM_ST(uint8_t, (uint8_t *)&t19 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t19 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t19 + 28, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 0), t18);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 1), t13);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 2), t14);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 3), t15);
            GM_ST(uint8_t, ((uint8_t *)&t19 + 4), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t16);
            GM_ST(uint32_t, ((uint8_t *)&t19 + 12), t17);
            GM_ST(uint32_t, ((uint8_t *)&t19 + 16), ((uint32_t)4294967295ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 20), ((uint32_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 24), ((uint32_t)0ULL));
            GM_ST(int64_t, ((uint8_t *)&t19 + 32), ((int64_t)0LL));
            uint32_t t20 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t12, &t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
        }
        uint32_t t21 = gm_l4;
        gm_l3 = t21;
    }
    uint32_t t22 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_both_hold_0f1ucu0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_both_hold_0f1ucu0 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* b */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l3;
    uint32_t gm_l4;
    uint8_t gm_l5;
    uint32_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        uint32_t t4 = gm_l2;
        gm_l3 = t4;
    } else {
        uint32_t t5 = gm_l2;
        uint8_t t6 = ((t5 == ((uint32_t)4294967295ULL)));
        if (t6) {
            gm_l5 = ((uint8_t)1);
        } else {
            uint32_t t7 = gm_l1;
            uint32_t t8 = gm_l2;
            uint8_t t9 = ((t7 == t8));
            gm_l5 = t9;
        }
        uint8_t t10 = gm_l5;
        if (t10) {
            uint32_t t11 = gm_l1;
            gm_l4 = t11;
        } else {
            void * t12 = gm_l0;
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
            gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
            gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
            uint32_t t16 = gm_l1;
            uint32_t t17 = gm_l2;
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
            gm_tv02ib90236ti t19;
            GM_ST(uint8_t, (uint8_t *)&t19 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t19 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t19 + 28, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 0), t18);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 1), t13);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 2), t14);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 3), t15);
            GM_ST(uint8_t, ((uint8_t *)&t19 + 4), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t16);
            GM_ST(uint32_t, ((uint8_t *)&t19 + 12), t17);
            GM_ST(uint32_t, ((uint8_t *)&t19 + 16), ((uint32_t)4294967295ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 20), ((uint32_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t19 + 24), ((uint32_t)0ULL));
            GM_ST(int64_t, ((uint8_t *)&t19 + 32), ((int64_t)0LL));
            uint32_t t20 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t12, &t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
        }
        uint32_t t21 = gm_l4;
        gm_l3 = t21;
    }
    uint32_t t22 = gm_l3;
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
__attribute__((aligned(4))) uint8_t gm_f_find_checks_628iom1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_find_checks_628iom1 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint32_t gm_l3; /* v */
    uint32_t gm_l5; /* guard */
    uint32_t gm_l7; /* x */
    int64_t gm_l9; /* k */
    GM_STACK_CHECK(&F, 1126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij gm_l10;
    gm_t9805qtonbsag gm_l11;
    uint32_t gm_l12;
    gm_ttuei6b20gect gm_l13;
    gm_t913bb735pvt5 gm_l14;
    gm_t913bb735pvt5 gm_l15;
    void * t21 = gm_l0;
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 24));
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
    gm_f_copied_rmmradr((void *)&gm_l10, (void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
    gm_l1 = t24;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l2;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t30 = gm_l2;
                {
                    {
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        gm_l3 = t31;
                        void * t32 = gm_l0;
                        uint32_t t33 = gm_l3;
                        gm_tv02ib90236ti t34;
                        gm_f_view_ur5of0j((void *)&t34, t32, t33);
                        F.l4 = t34;
                        void * t35 = gm_l0;
                        void * t36 = (void *)(((uint8_t *)t35) + 296);
                        uint32_t t37 = gm_l3;
                        gm_t9805qtonbsag t38 = gm_f_get_q3uemcr(t36, t37);
                        gm_l11 = t38;
                        uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                        if (t39) {
                            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                            gm_l5 = t40;
                        } else {
                            gm_l5 = ((uint32_t)4294967295ULL);
                        }
                        {
                            {
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)42ULL));
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                {
                                    gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                    gm_t9qkh0rsooc8d t44 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
                                    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                                    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                    int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
                                    gm_t9qkh0rsooc8d t49;
                                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)35ULL));
                                    GM_ST(uint8_t, (uint8_t *)&F.l6 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l6 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l6 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 0), t49);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 1), t43);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 2), t44);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 3), t45);
                                    GM_ST(uint8_t, ((uint8_t *)&F.l6 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 8), t46);
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 12), t47);
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&F.l6 + 32), t48);
                                }
                                {
                                    void * t50 = gm_l0;
                                    uint32_t t51 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t50, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l6)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l7 = t51;
                                }
                                void * t52 = gm_l0;
                                uint32_t t53 = gm_l7;
                                uint8_t t54 = gm_f_is_bound_d4iemip((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t54) {
                                    goto gm_lb3;
                                }
                                void * t55 = gm_l0;
                                uint32_t t56 = gm_l5;
                                uint32_t t57 = gm_l7;
                                uint32_t t58 = gm_f_both_hold_0f1ucu0((void *)NULL, cx, NULL, t55, t56, t57);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l7 = t58;
                                void * t59 = gm_l0;
                                void * t60 = (void *)(((uint8_t *)t59) + 464);
                                uint32_t t61 = gm_l7;
                                gm_b0_1 t62 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    {
                                        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t64 = (uint8_t)(t63 == ((uint8_t)39ULL));
                                        if (!t64) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t66 = (uint8_t)(t65 == ((uint8_t)40ULL));
                                        if (!t66) {
                                            goto gm_lb11;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)41ULL));
                                        if (!t68) {
                                            goto gm_lb12;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb12:;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                uint32_t t69 = gm_l3;
                                void * t70 = gm_l0;
                                void * t71 = gm_l0;
                                uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)t71) + 20));
                                uint32_t t73 = gm_f_at_end_il7hk9v(t70, t72);
                                uint8_t t74 = ((t69 == t73));
                                if (t74) {
                                    goto gm_lb3;
                                }
                                void * t75 = gm_l0;
                                void * t76 = (void *)((uint8_t *)&F.l4);
                                uint8_t t77 = gm_f_is_word_egsndlo(t75, t76);
                                if (t77) {
                                    void * t78 = gm_l0;
                                    gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                    uint8_t t81 = (uint8_t)((t80 == ((uint8_t)40ULL)));
                                    gm_t9qkh0rsooc8d t82;
                                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)40ULL));
                                    if (t81) {
                                        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                                        gm_l12 = t83;
                                    } else {
                                        uint32_t t84 = gm_l3;
                                        gm_l12 = t84;
                                    }
                                    uint32_t t85 = gm_l12;
                                    gm_f_affine_mbovgtp((void *)&gm_l13, t78, t85, ((uint32_t)0ULL));
                                    uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l13))[64] != 0);
                                    if (t86) {
                                        memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l13), 64);
                                    } else {
                                        gm_tnvjvq9sj1ue3 t87;
                                        for (size_t i88 = 0; i88 < 3; i88++) GM_ST(uint32_t, (uint8_t *)&t87 + i88 * 4, ((uint32_t)4294967295ULL));
                                        gm_t7vno1ieejig6 t89 = GM_LD(gm_t7vno1ieejig6, ((uint8_t *)gm_c83rhrch6ft));
                                        GM_ST(uint32_t, (uint8_t *)&F.l8 + 12, 0);
                                        GM_ST(uint8_t, (uint8_t *)&F.l8 + 41, 0);
                                        GM_ST(uint16_t, (uint8_t *)&F.l8 + 42, 0);
                                        GM_ST(uint32_t, (uint8_t *)&F.l8 + 44, 0);
                                        GM_ST(gm_tnvjvq9sj1ue3, ((uint8_t *)&F.l8 + 0), t87);
                                        GM_ST(gm_t7vno1ieejig6, ((uint8_t *)&F.l8 + 16), t89);
                                        GM_ST(uint8_t, ((uint8_t *)&F.l8 + 40), ((uint8_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&F.l8 + 48), ((int64_t)0LL));
                                        GM_ST(int64_t, ((uint8_t *)&F.l8 + 56), ((int64_t)0LL));
                                    }
                                    {
                                        {
                                            int64_t t90 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 48));
                                            uint8_t t91 = ((t90 == ((int64_t)1LL)));
                                            if (!t91) {
                                                goto gm_lb14;
                                            }
                                            int64_t t92 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                            if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 276, 49);
                                            int64_t t93 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
                                            uint8_t t94 = (t92 >= t93);
                                            if (!t94) {
                                                goto gm_lb14;
                                            }
                                            int64_t t95 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                            uint8_t t96 = (t95 <= ((int64_t)1073741824LL));
                                            if (!t96) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                            uint8_t t98 = ((t97 == ((uint32_t)4294967295ULL)));
                                            if (t98) {
                                                int64_t t99 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
                                                gm_t913bb735pvt5 t100;
                                                GM_ST(uint8_t, (uint8_t *)&t100 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t100 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t100 + 12, 0);
                                                GM_ST(int64_t, ((uint8_t *)&t100), t99);
                                                ((uint8_t *)&t100)[8] = 1;
                                                gm_l14 = t100;
                                            } else {
                                                void * t101 = gm_l0;
                                                void * t102 = GM_LD(void *, ((uint8_t *)t101));
                                                uint32_t t103 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                                gm_t913bb735pvt5 t104 = gm_f_const_of_nsm1q4e(t102, t103);
                                                gm_l14 = t104;
                                            }
                                            gm_t913bb735pvt5 t105 = gm_l14;
                                            gm_l15 = t105;
                                            uint8_t t106 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                            if (t106) {
                                                int64_t t107 = GM_LD(int64_t, ((uint8_t *)&gm_l15));
                                                gm_l9 = t107;
                                            } else {
                                                int64_t r108; bool o109 = __builtin_add_overflow(((int64_t)1073741824LL), ((int64_t)1LL), &r108);
                                                if (o109) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 278, 83);
                                                int64_t t110 = r108;
                                                gm_l9 = t110;
                                            }
                                            {
                                                {
                                                    gm_t9qkh0rsooc8d t111 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&t111) + 0));
                                                    uint8_t t113 = (uint8_t)((t112 == ((uint8_t)39ULL)));
                                                    if (!t113) {
                                                        goto gm_lb16;
                                                    }
                                                    int64_t t114 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                                    uint8_t t115 = (t114 >= ((int64_t)0LL));
                                                    if (!t115) {
                                                        goto gm_lb16;
                                                    }
                                                    {
                                                        void * t116 = gm_l0;
                                                        void * t117 = (void *)(((uint8_t *)t116) + 968);
                                                        gm_thukncdqfrg3l t118 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l8));
                                                        gm_tfolnq7mlog4n t119;
                                                        GM_ST(uint32_t, (uint8_t *)&t119 + 68, 0);
                                                        GM_ST(uint8_t, (uint8_t *)&t119 + 81, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t119 + 82, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t119 + 84, 0);
                                                        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t119 + 0), t118);
                                                        GM_ST(uint32_t, ((uint8_t *)&t119 + 64), ((uint32_t)4294967295ULL));
                                                        GM_ST(int64_t, ((uint8_t *)&t119 + 72), ((int64_t)0LL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t119 + 80), ((uint8_t)1));
                                                        gm_b0_1 t120 = gm_f_push_6fomkur((void *)NULL, cx, NULL, t117, &t119);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb3;
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            {
                                                {
                                                    gm_t9qkh0rsooc8d t121 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t121) + 0));
                                                    uint8_t t123 = (uint8_t)((t122 == ((uint8_t)40ULL)));
                                                    if (!t123) {
                                                        goto gm_lb18;
                                                    }
                                                    int64_t t124 = gm_l9;
                                                    uint8_t t125 = (t124 >= ((int64_t)0LL));
                                                    if (!t125) {
                                                        goto gm_lb18;
                                                    }
                                                    int64_t t126 = gm_l9;
                                                    uint8_t t127 = (t126 <= ((int64_t)1073741824LL));
                                                    if (!t127) {
                                                        goto gm_lb18;
                                                    }
                                                    {
                                                        void * t128 = gm_l0;
                                                        void * t129 = (void *)(((uint8_t *)t128) + 1008);
                                                        int64_t t130 = gm_l9;
                                                        gm_thukncdqfrg3l t131 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l8));
                                                        gm_tl899ol21htlr t132;
                                                        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t132 + 0), t131);
                                                        GM_ST(int64_t, ((uint8_t *)&t132 + 64), t130);
                                                        gm_b0_1 t133 = gm_f_push_61b25nh((void *)NULL, cx, NULL, t129, &t132);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb3;
                                                }
gm_lb18:;
                                            }
gm_lb17:;
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                }
                                void * t134 = gm_l0;
                                void * t135 = (void *)(((uint8_t *)t134) + 504);
                                uint32_t t136 = gm_l3;
                                gm_b0_1 t137 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t135, t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 264, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 261, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t138 = gm_l2;
            uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t139;
        }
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
__attribute__((aligned(4))) uint8_t gm_f_find_checks_628iom1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_find_checks_628iom1 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint32_t gm_l3; /* v */
    uint32_t gm_l5; /* guard */
    uint32_t gm_l7; /* x */
    int64_t gm_l9; /* k */
    GM_STACK_CHECK(&F, 1126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij gm_l10;
    gm_t9805qtonbsag gm_l11;
    uint32_t gm_l12;
    gm_ttuei6b20gect gm_l13;
    gm_t913bb735pvt5 gm_l14;
    gm_t913bb735pvt5 gm_l15;
    void * t21 = gm_l0;
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 24));
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
    gm_f_copied_rmmradr_s8bq5vr((void *)&gm_l10, (void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
    gm_l1 = t24;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l2;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t30 = gm_l2;
                {
                    {
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        gm_l3 = t31;
                        void * t32 = gm_l0;
                        uint32_t t33 = gm_l3;
                        gm_tv02ib90236ti t34;
                        gm_f_view_ur5of0j((void *)&t34, t32, t33);
                        F.l4 = t34;
                        void * t35 = gm_l0;
                        void * t36 = (void *)(((uint8_t *)t35) + 296);
                        uint32_t t37 = gm_l3;
                        gm_t9805qtonbsag t38 = gm_f_get_q3uemcr(t36, t37);
                        gm_l11 = t38;
                        uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                        if (t39) {
                            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                            gm_l5 = t40;
                        } else {
                            gm_l5 = ((uint32_t)4294967295ULL);
                        }
                        {
                            {
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)42ULL));
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                {
                                    gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                    gm_t9qkh0rsooc8d t44 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
                                    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                                    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                    int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
                                    gm_t9qkh0rsooc8d t49;
                                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)35ULL));
                                    GM_ST(uint8_t, (uint8_t *)&F.l6 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l6 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l6 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 0), t49);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 1), t43);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 2), t44);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 3), t45);
                                    GM_ST(uint8_t, ((uint8_t *)&F.l6 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 8), t46);
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 12), t47);
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&F.l6 + 32), t48);
                                }
                                {
                                    void * t50 = gm_l0;
                                    uint32_t t51 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t50, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l6)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l7 = t51;
                                }
                                void * t52 = gm_l0;
                                uint32_t t53 = gm_l7;
                                uint8_t t54 = gm_f_is_bound_d4iemip_s8bq5vr((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t54) {
                                    goto gm_lb3;
                                }
                                void * t55 = gm_l0;
                                uint32_t t56 = gm_l5;
                                uint32_t t57 = gm_l7;
                                uint32_t t58 = gm_f_both_hold_0f1ucu0_s8bq5vr((void *)NULL, cx, NULL, t55, t56, t57);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l7 = t58;
                                void * t59 = gm_l0;
                                void * t60 = (void *)(((uint8_t *)t59) + 464);
                                uint32_t t61 = gm_l7;
                                gm_b0_1 t62 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    {
                                        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t64 = (uint8_t)(t63 == ((uint8_t)39ULL));
                                        if (!t64) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t66 = (uint8_t)(t65 == ((uint8_t)40ULL));
                                        if (!t66) {
                                            goto gm_lb11;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)41ULL));
                                        if (!t68) {
                                            goto gm_lb12;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb12:;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                uint32_t t69 = gm_l3;
                                void * t70 = gm_l0;
                                void * t71 = gm_l0;
                                uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)t71) + 20));
                                uint32_t t73 = gm_f_at_end_il7hk9v(t70, t72);
                                uint8_t t74 = ((t69 == t73));
                                if (t74) {
                                    goto gm_lb3;
                                }
                                void * t75 = gm_l0;
                                void * t76 = (void *)((uint8_t *)&F.l4);
                                uint8_t t77 = gm_f_is_word_egsndlo(t75, t76);
                                if (t77) {
                                    void * t78 = gm_l0;
                                    gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                    uint8_t t81 = (uint8_t)((t80 == ((uint8_t)40ULL)));
                                    gm_t9qkh0rsooc8d t82;
                                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)40ULL));
                                    if (t81) {
                                        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                                        gm_l12 = t83;
                                    } else {
                                        uint32_t t84 = gm_l3;
                                        gm_l12 = t84;
                                    }
                                    uint32_t t85 = gm_l12;
                                    gm_f_affine_mbovgtp((void *)&gm_l13, t78, t85, ((uint32_t)0ULL));
                                    uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l13))[64] != 0);
                                    if (t86) {
                                        memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l13), 64);
                                    } else {
                                        gm_tnvjvq9sj1ue3 t87;
                                        for (size_t i88 = 0; i88 < 3; i88++) GM_ST(uint32_t, (uint8_t *)&t87 + i88 * 4, ((uint32_t)4294967295ULL));
                                        gm_t7vno1ieejig6 t89 = GM_LD(gm_t7vno1ieejig6, ((uint8_t *)gm_c83rhrch6ft));
                                        GM_ST(uint32_t, (uint8_t *)&F.l8 + 12, 0);
                                        GM_ST(uint8_t, (uint8_t *)&F.l8 + 41, 0);
                                        GM_ST(uint16_t, (uint8_t *)&F.l8 + 42, 0);
                                        GM_ST(uint32_t, (uint8_t *)&F.l8 + 44, 0);
                                        GM_ST(gm_tnvjvq9sj1ue3, ((uint8_t *)&F.l8 + 0), t87);
                                        GM_ST(gm_t7vno1ieejig6, ((uint8_t *)&F.l8 + 16), t89);
                                        GM_ST(uint8_t, ((uint8_t *)&F.l8 + 40), ((uint8_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&F.l8 + 48), ((int64_t)0LL));
                                        GM_ST(int64_t, ((uint8_t *)&F.l8 + 56), ((int64_t)0LL));
                                    }
                                    {
                                        {
                                            int64_t t90 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 48));
                                            uint8_t t91 = ((t90 == ((int64_t)1LL)));
                                            if (!t91) {
                                                goto gm_lb14;
                                            }
                                            int64_t t92 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                            if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 276, 49);
                                            int64_t t93 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
                                            uint8_t t94 = (t92 >= t93);
                                            if (!t94) {
                                                goto gm_lb14;
                                            }
                                            int64_t t95 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                            uint8_t t96 = (t95 <= ((int64_t)1073741824LL));
                                            if (!t96) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                            uint8_t t98 = ((t97 == ((uint32_t)4294967295ULL)));
                                            if (t98) {
                                                int64_t t99 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
                                                gm_t913bb735pvt5 t100;
                                                GM_ST(uint8_t, (uint8_t *)&t100 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t100 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t100 + 12, 0);
                                                GM_ST(int64_t, ((uint8_t *)&t100), t99);
                                                ((uint8_t *)&t100)[8] = 1;
                                                gm_l14 = t100;
                                            } else {
                                                void * t101 = gm_l0;
                                                void * t102 = GM_LD(void *, ((uint8_t *)t101));
                                                uint32_t t103 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                                gm_t913bb735pvt5 t104 = gm_f_const_of_nsm1q4e(t102, t103);
                                                gm_l14 = t104;
                                            }
                                            gm_t913bb735pvt5 t105 = gm_l14;
                                            gm_l15 = t105;
                                            uint8_t t106 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                            if (t106) {
                                                int64_t t107 = GM_LD(int64_t, ((uint8_t *)&gm_l15));
                                                gm_l9 = t107;
                                            } else {
                                                int64_t r108; bool o109 = __builtin_add_overflow(((int64_t)1073741824LL), ((int64_t)1LL), &r108);
                                                if (o109) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 278, 83);
                                                int64_t t110 = r108;
                                                gm_l9 = t110;
                                            }
                                            {
                                                {
                                                    gm_t9qkh0rsooc8d t111 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&t111) + 0));
                                                    uint8_t t113 = (uint8_t)((t112 == ((uint8_t)39ULL)));
                                                    if (!t113) {
                                                        goto gm_lb16;
                                                    }
                                                    int64_t t114 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                                    uint8_t t115 = (t114 >= ((int64_t)0LL));
                                                    if (!t115) {
                                                        goto gm_lb16;
                                                    }
                                                    {
                                                        void * t116 = gm_l0;
                                                        void * t117 = (void *)(((uint8_t *)t116) + 968);
                                                        gm_thukncdqfrg3l t118 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l8));
                                                        gm_tfolnq7mlog4n t119;
                                                        GM_ST(uint32_t, (uint8_t *)&t119 + 68, 0);
                                                        GM_ST(uint8_t, (uint8_t *)&t119 + 81, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t119 + 82, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t119 + 84, 0);
                                                        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t119 + 0), t118);
                                                        GM_ST(uint32_t, ((uint8_t *)&t119 + 64), ((uint32_t)4294967295ULL));
                                                        GM_ST(int64_t, ((uint8_t *)&t119 + 72), ((int64_t)0LL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t119 + 80), ((uint8_t)1));
                                                        gm_b0_1 t120 = gm_f_push_6fomkur_s8bq5vr((void *)NULL, cx, NULL, t117, &t119);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb3;
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            {
                                                {
                                                    gm_t9qkh0rsooc8d t121 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t121) + 0));
                                                    uint8_t t123 = (uint8_t)((t122 == ((uint8_t)40ULL)));
                                                    if (!t123) {
                                                        goto gm_lb18;
                                                    }
                                                    int64_t t124 = gm_l9;
                                                    uint8_t t125 = (t124 >= ((int64_t)0LL));
                                                    if (!t125) {
                                                        goto gm_lb18;
                                                    }
                                                    int64_t t126 = gm_l9;
                                                    uint8_t t127 = (t126 <= ((int64_t)1073741824LL));
                                                    if (!t127) {
                                                        goto gm_lb18;
                                                    }
                                                    {
                                                        void * t128 = gm_l0;
                                                        void * t129 = (void *)(((uint8_t *)t128) + 1008);
                                                        int64_t t130 = gm_l9;
                                                        gm_thukncdqfrg3l t131 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l8));
                                                        gm_tl899ol21htlr t132;
                                                        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t132 + 0), t131);
                                                        GM_ST(int64_t, ((uint8_t *)&t132 + 64), t130);
                                                        gm_b0_1 t133 = gm_f_push_61b25nh_s8bq5vr((void *)NULL, cx, NULL, t129, &t132);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb3;
                                                }
gm_lb18:;
                                            }
gm_lb17:;
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                }
                                void * t134 = gm_l0;
                                void * t135 = (void *)(((uint8_t *)t134) + 504);
                                uint32_t t136 = gm_l3;
                                gm_b0_1 t137 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t135, t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 264, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 261, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t138 = gm_l2;
            uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t139;
        }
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
__attribute__((aligned(4))) uint8_t gm_f_find_checks_628iom1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_find_checks_628iom1 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint32_t gm_l3; /* v */
    uint32_t gm_l5; /* guard */
    uint32_t gm_l7; /* x */
    int64_t gm_l9; /* k */
    GM_STACK_CHECK(&F, 1126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij gm_l10;
    gm_t9805qtonbsag gm_l11;
    uint32_t gm_l12;
    gm_ttuei6b20gect gm_l13;
    gm_t913bb735pvt5 gm_l14;
    gm_t913bb735pvt5 gm_l15;
    void * t21 = gm_l0;
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 24));
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
    gm_f_copied_rmmradr_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
    gm_l1 = t24;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l2;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t30 = gm_l2;
                {
                    {
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        gm_l3 = t31;
                        void * t32 = gm_l0;
                        uint32_t t33 = gm_l3;
                        gm_tv02ib90236ti t34;
                        gm_f_view_ur5of0j((void *)&t34, t32, t33);
                        F.l4 = t34;
                        void * t35 = gm_l0;
                        void * t36 = (void *)(((uint8_t *)t35) + 296);
                        uint32_t t37 = gm_l3;
                        gm_t9805qtonbsag t38 = gm_f_get_q3uemcr(t36, t37);
                        gm_l11 = t38;
                        uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                        if (t39) {
                            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                            gm_l5 = t40;
                        } else {
                            gm_l5 = ((uint32_t)4294967295ULL);
                        }
                        {
                            {
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)42ULL));
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                {
                                    gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                    gm_t9qkh0rsooc8d t44 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
                                    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                                    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                    int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
                                    gm_t9qkh0rsooc8d t49;
                                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)35ULL));
                                    GM_ST(uint8_t, (uint8_t *)&F.l6 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l6 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l6 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 0), t49);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 1), t43);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 2), t44);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l6 + 3), t45);
                                    GM_ST(uint8_t, ((uint8_t *)&F.l6 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 8), t46);
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 12), t47);
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l6 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&F.l6 + 32), t48);
                                }
                                {
                                    void * t50 = gm_l0;
                                    uint32_t t51 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t50, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l6)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l7 = t51;
                                }
                                void * t52 = gm_l0;
                                uint32_t t53 = gm_l7;
                                uint8_t t54 = gm_f_is_bound_d4iemip_sso7d0d((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t54) {
                                    goto gm_lb3;
                                }
                                void * t55 = gm_l0;
                                uint32_t t56 = gm_l5;
                                uint32_t t57 = gm_l7;
                                uint32_t t58 = gm_f_both_hold_0f1ucu0_sso7d0d((void *)NULL, cx, NULL, t55, t56, t57);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l7 = t58;
                                void * t59 = gm_l0;
                                void * t60 = (void *)(((uint8_t *)t59) + 464);
                                uint32_t t61 = gm_l7;
                                gm_b0_1 t62 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    {
                                        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t64 = (uint8_t)(t63 == ((uint8_t)39ULL));
                                        if (!t64) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t66 = (uint8_t)(t65 == ((uint8_t)40ULL));
                                        if (!t66) {
                                            goto gm_lb11;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)41ULL));
                                        if (!t68) {
                                            goto gm_lb12;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb12:;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                uint32_t t69 = gm_l3;
                                void * t70 = gm_l0;
                                void * t71 = gm_l0;
                                uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)t71) + 20));
                                uint32_t t73 = gm_f_at_end_il7hk9v(t70, t72);
                                uint8_t t74 = ((t69 == t73));
                                if (t74) {
                                    goto gm_lb3;
                                }
                                void * t75 = gm_l0;
                                void * t76 = (void *)((uint8_t *)&F.l4);
                                uint8_t t77 = gm_f_is_word_egsndlo(t75, t76);
                                if (t77) {
                                    void * t78 = gm_l0;
                                    gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                    uint8_t t81 = (uint8_t)((t80 == ((uint8_t)40ULL)));
                                    gm_t9qkh0rsooc8d t82;
                                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)40ULL));
                                    if (t81) {
                                        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                                        gm_l12 = t83;
                                    } else {
                                        uint32_t t84 = gm_l3;
                                        gm_l12 = t84;
                                    }
                                    uint32_t t85 = gm_l12;
                                    gm_f_affine_mbovgtp((void *)&gm_l13, t78, t85, ((uint32_t)0ULL));
                                    uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l13))[64] != 0);
                                    if (t86) {
                                        memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l13), 64);
                                    } else {
                                        gm_tnvjvq9sj1ue3 t87;
                                        for (size_t i88 = 0; i88 < 3; i88++) GM_ST(uint32_t, (uint8_t *)&t87 + i88 * 4, ((uint32_t)4294967295ULL));
                                        gm_t7vno1ieejig6 t89 = GM_LD(gm_t7vno1ieejig6, ((uint8_t *)gm_c83rhrch6ft));
                                        GM_ST(uint32_t, (uint8_t *)&F.l8 + 12, 0);
                                        GM_ST(uint8_t, (uint8_t *)&F.l8 + 41, 0);
                                        GM_ST(uint16_t, (uint8_t *)&F.l8 + 42, 0);
                                        GM_ST(uint32_t, (uint8_t *)&F.l8 + 44, 0);
                                        GM_ST(gm_tnvjvq9sj1ue3, ((uint8_t *)&F.l8 + 0), t87);
                                        GM_ST(gm_t7vno1ieejig6, ((uint8_t *)&F.l8 + 16), t89);
                                        GM_ST(uint8_t, ((uint8_t *)&F.l8 + 40), ((uint8_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&F.l8 + 48), ((int64_t)0LL));
                                        GM_ST(int64_t, ((uint8_t *)&F.l8 + 56), ((int64_t)0LL));
                                    }
                                    {
                                        {
                                            int64_t t90 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 48));
                                            uint8_t t91 = ((t90 == ((int64_t)1LL)));
                                            if (!t91) {
                                                goto gm_lb14;
                                            }
                                            int64_t t92 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                            if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 276, 49);
                                            int64_t t93 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
                                            uint8_t t94 = (t92 >= t93);
                                            if (!t94) {
                                                goto gm_lb14;
                                            }
                                            int64_t t95 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                            uint8_t t96 = (t95 <= ((int64_t)1073741824LL));
                                            if (!t96) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                            uint8_t t98 = ((t97 == ((uint32_t)4294967295ULL)));
                                            if (t98) {
                                                int64_t t99 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
                                                gm_t913bb735pvt5 t100;
                                                GM_ST(uint8_t, (uint8_t *)&t100 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t100 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t100 + 12, 0);
                                                GM_ST(int64_t, ((uint8_t *)&t100), t99);
                                                ((uint8_t *)&t100)[8] = 1;
                                                gm_l14 = t100;
                                            } else {
                                                void * t101 = gm_l0;
                                                void * t102 = GM_LD(void *, ((uint8_t *)t101));
                                                uint32_t t103 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
                                                gm_t913bb735pvt5 t104 = gm_f_const_of_nsm1q4e(t102, t103);
                                                gm_l14 = t104;
                                            }
                                            gm_t913bb735pvt5 t105 = gm_l14;
                                            gm_l15 = t105;
                                            uint8_t t106 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                            if (t106) {
                                                int64_t t107 = GM_LD(int64_t, ((uint8_t *)&gm_l15));
                                                gm_l9 = t107;
                                            } else {
                                                int64_t r108; bool o109 = __builtin_add_overflow(((int64_t)1073741824LL), ((int64_t)1LL), &r108);
                                                if (o109) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 278, 83);
                                                int64_t t110 = r108;
                                                gm_l9 = t110;
                                            }
                                            {
                                                {
                                                    gm_t9qkh0rsooc8d t111 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&t111) + 0));
                                                    uint8_t t113 = (uint8_t)((t112 == ((uint8_t)39ULL)));
                                                    if (!t113) {
                                                        goto gm_lb16;
                                                    }
                                                    int64_t t114 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 56));
                                                    uint8_t t115 = (t114 >= ((int64_t)0LL));
                                                    if (!t115) {
                                                        goto gm_lb16;
                                                    }
                                                    {
                                                        void * t116 = gm_l0;
                                                        void * t117 = (void *)(((uint8_t *)t116) + 968);
                                                        gm_thukncdqfrg3l t118 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l8));
                                                        gm_tfolnq7mlog4n t119;
                                                        GM_ST(uint32_t, (uint8_t *)&t119 + 68, 0);
                                                        GM_ST(uint8_t, (uint8_t *)&t119 + 81, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t119 + 82, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t119 + 84, 0);
                                                        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t119 + 0), t118);
                                                        GM_ST(uint32_t, ((uint8_t *)&t119 + 64), ((uint32_t)4294967295ULL));
                                                        GM_ST(int64_t, ((uint8_t *)&t119 + 72), ((int64_t)0LL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t119 + 80), ((uint8_t)1));
                                                        gm_b0_1 t120 = gm_f_push_6fomkur_sso7d0d((void *)NULL, cx, NULL, t117, &t119);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb3;
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            {
                                                {
                                                    gm_t9qkh0rsooc8d t121 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t121) + 0));
                                                    uint8_t t123 = (uint8_t)((t122 == ((uint8_t)40ULL)));
                                                    if (!t123) {
                                                        goto gm_lb18;
                                                    }
                                                    int64_t t124 = gm_l9;
                                                    uint8_t t125 = (t124 >= ((int64_t)0LL));
                                                    if (!t125) {
                                                        goto gm_lb18;
                                                    }
                                                    int64_t t126 = gm_l9;
                                                    uint8_t t127 = (t126 <= ((int64_t)1073741824LL));
                                                    if (!t127) {
                                                        goto gm_lb18;
                                                    }
                                                    {
                                                        void * t128 = gm_l0;
                                                        void * t129 = (void *)(((uint8_t *)t128) + 1008);
                                                        int64_t t130 = gm_l9;
                                                        gm_thukncdqfrg3l t131 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l8));
                                                        gm_tl899ol21htlr t132;
                                                        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t132 + 0), t131);
                                                        GM_ST(int64_t, ((uint8_t *)&t132 + 64), t130);
                                                        gm_b0_1 t133 = gm_f_push_61b25nh_sso7d0d((void *)NULL, cx, NULL, t129, &t132);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb3;
                                                }
gm_lb18:;
                                            }
gm_lb17:;
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                }
                                void * t134 = gm_l0;
                                void * t135 = (void *)(((uint8_t *)t134) + 504);
                                uint32_t t136 = gm_l3;
                                gm_b0_1 t137 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t135, t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 264, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 261, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t138 = gm_l2;
            uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t139;
        }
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
__attribute__((aligned(4))) uint8_t gm_f_flatten_6jvbt03(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3) {
    struct gm_fr_flatten_6jvbt03 F;
    void * gm_l0; /* z */
    void * gm_l1; /* l */
    uint32_t gm_l3; /* first */
    void * gm_l4; /* f */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* b */
    gm_closure gm_l10; /* hot */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* b */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* v */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* b */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* p */
    uint32_t gm_l24; /* cond */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint32_t gm_l28; /* p */
    uint32_t gm_l29; /* w */
    uint32_t gm_l30; /* d */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* w */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* v */
    uint32_t gm_l38; /* x */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* k */
    uint32_t gm_l42; /* p */
    uint32_t gm_l43; /* a */
    uint32_t gm_l44; /* y */
    gm_b16_8 gm_l45; /* xs */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint32_t gm_l48; /* v */
    void * gm_l49; /* i */
    uint32_t gm_l51; /* c */
    uint8_t gm_l52; /* x */
    uint8_t gm_l53; /* y */
    uint32_t gm_l54; /* to */
    void * gm_l55; /* out */
    GM_STACK_CHECK(&F, 4032u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    gm_t9805qtonbsag gm_l60;
    gm_t9805qtonbsag gm_l61;
    uint32_t gm_l62;
    uint8_t gm_l63;
    gm_tn68el8d14vku gm_l64;
    gm_tf5srh4mp4b3i gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint32_t gm_l68;
    uint32_t gm_l69;
    uint8_t gm_l70;
    gm_tf5srh4mp4b3i gm_l71;
    {
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, ((uint8_t *)t73));
        gm_l4 = t74;
        gm_trqfvmjtt4sij t75;
        gm_f_list_go2qg0b((void *)&t75, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t76;
        gm_f_hash_map_8lre197((void *)&t76, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t77;
        gm_f_hash_map_8lre197((void *)&t77, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9j1of8uoqp74 t78;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t78 + 0), t75);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t78 + 40), t76);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t78 + 104), t77);
        F.l5 = t78;
        gm_l6 = ((uint64_t)0ULL);
        void * t79 = gm_l1;
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)t79) + 8));
        gm_l7 = t80;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t82 = gm_l8;
                uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t84 = (t82 < t83);
                if (!t84) {
                    goto gm_lb1;
                }
                {
                    void * t85 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t87 = gm_l8;
                    {
                        {
                            uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)t85) + (uintptr_t)t87 * 4));
                            gm_l9 = t88;
                            void * t89 = gm_l4;
                            void * t90 = GM_LD(void *, (((uint8_t *)t89) + 88));
                            uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 88) + 8));
                            uint32_t t92 = gm_l9;
                            if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcegq43u5q468e, 96, 12);
                            uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t90) + (uintptr_t)t92 * 88) + 80));
                            if (t93) {
                                gm_l56 = ((uint8_t)1);
                            } else {
                                uint32_t t94 = gm_l9;
                                void * t95 = gm_l0;
                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t95) + 8));
                                uint8_t t97 = ((t94 == t96));
                                gm_l56 = t97;
                            }
                            uint8_t t98 = gm_l56;
                            if (t98) {
                                goto gm_lb3;
                            }
                            void * t99 = (void *)((uint8_t *)&F.l5);
                            uint32_t t100 = gm_l9;
                            gm_b0_1 t101 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t99, t100);
                            if (gm_unw.kind) {
                                goto gm_ll81;
                            }
                            uint64_t t102 = gm_l6;
                            void * t103 = gm_l4;
                            void * t104 = GM_LD(void *, (((uint8_t *)t103) + 88));
                            uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t103) + 88) + 8));
                            uint32_t t106 = gm_l9;
                            if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcegq43u5q468e, 98, 14);
                            uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)t104) + (uintptr_t)t106 * 88) + 8));
                            uint64_t r108; bool o109 = __builtin_add_overflow(t102, t107, &r108);
                            if (o109) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 98, 9);
                            uint64_t t110 = r108;
                            gm_l6 = t110;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 95, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t111 = gm_l8;
                uint64_t t112 = (uint64_t)((uint64_t)t111 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t112;
            }
        }
        goto gm_ls113;
gm_ll81:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls113:;
gm_lb1:;
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)0ULL)));
        if (t115) {
            gm_l58 = ((uint8_t)1);
        } else {
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
            uint8_t t117 = (t116 > ((uint64_t)16ULL));
            gm_l58 = t117;
        }
    }
    {
        uint8_t t118 = gm_l58;
        if (t118) {
            gm_l57 = ((uint8_t)1);
        } else {
            uint64_t t119 = gm_l6;
            uint64_t r120; bool o121 = __builtin_mul_overflow(((uint64_t)60ULL), ((uint64_t)3ULL), &r120);
            if (o121) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 100, 61);
            uint64_t t122 = r120;
            uint8_t t123 = (t119 > t122);
            gm_l57 = t123;
        }
        uint8_t t124 = gm_l57;
        if (t124) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_closure t126 = ((gm_closure){(void *)gm_f_fn_4igrkui, (void *)&F.h, cx});
        gm_f_sort_by_egbtonb(t125, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t127 = GM_LD(void *, ((uint8_t *)&F.l5));
        uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t128, gm_srcegq43u5q468e, 102, 8);
        uint32_t t129 = GM_LD(uint32_t, (((uint8_t *)t127) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t t130 = gm_l3;
        uint8_t t131 = (!(t129 == t130));
        if (t131) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_closure t132 = ((gm_closure){(void *)gm_f_hot_rkdr4ka, (void *)&F.h, cx});
        gm_l10 = t132;
        gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l11 = t133;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t135 = gm_l12;
                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t137 = (t135 < t136);
                if (!t137) {
                    goto gm_lb6;
                }
                {
                    void * t138 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t140 = gm_l12;
                    {
                        {
                            uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)t138) + (uintptr_t)t140 * 4));
                            gm_l13 = t141;
                            void * t142 = gm_l4;
                            void * t143 = GM_LD(void *, (((uint8_t *)t142) + 88));
                            uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t142) + 88) + 8));
                            uint32_t t145 = gm_l13;
                            if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_srcegq43u5q468e, 104, 34);
                            gm_b16_8 t146 = GM_LD(gm_b16_8, (((uint8_t *)t143) + (uintptr_t)t145 * 88));
                            gm_l14 = t146;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t148 = gm_l15;
                                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t150 = (t148 < t149);
                                    if (!t150) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t153 = gm_l15;
                                        {
                                            {
                                                uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)t151) + (uintptr_t)t153 * 4));
                                                gm_l16 = t154;
                                                void * t155 = gm_l0;
                                                void * t156 = (void *)(((uint8_t *)t155) + 168);
                                                uint32_t t157 = gm_l16;
                                                gm_b0_1 t158 = gm_f_put_v6g5pup((void *)NULL, cx, NULL, t156, t157, ((uint8_t)1));
                                                if (gm_unw.kind) {
                                                    goto gm_ll147;
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 104, 25);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t159 = gm_l15;
                                    uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t160;
                                }
                            }
                            goto gm_ls161;
gm_ll147:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll134;
gm_ls161:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 104, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t162 = gm_l12;
                uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t163;
            }
        }
        goto gm_ls164;
gm_ll134:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls164:;
gm_lb6:;
    }
    {
        gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l17 = t165;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t167 = gm_l18;
                    uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t169 = (t167 < t168);
                    if (!t169) {
                        goto gm_lb16;
                    }
                    {
                        {
                            void * t170 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t172 = gm_l18;
                            {
                                {
                                    {
                                        {
                                            uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                            gm_l19 = t173;
                                            gm_trqfvmjtt4sij t174;
                                            gm_f_list_go2qg0b((void *)&t174, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll166;
                                            }
                                            F.l20 = t174;
                                            void * t175 = gm_l4;
                                            void * t176 = GM_LD(void *, (((uint8_t *)t175) + 88));
                                            uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 88) + 8));
                                            uint32_t t178 = gm_l19;
                                            if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_srcegq43u5q468e, 108, 18);
                                            gm_b16_8 t179 = GM_LD(gm_b16_8, ((((uint8_t *)t176) + (uintptr_t)t178 * 88) + 40));
                                            gm_l21 = t179;
                                            gm_l22 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t181 = gm_l22;
                                                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                    uint8_t t183 = (t181 < t182);
                                                    if (!t183) {
                                                        goto gm_lb21;
                                                    }
                                                    {
                                                        void * t184 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                        uint64_t t186 = gm_l22;
                                                        {
                                                            {
                                                                uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)t184) + (uintptr_t)t186 * 4));
                                                                gm_l23 = t187;
                                                                uint32_t t188 = gm_l23;
                                                                void * t189 = gm_l0;
                                                                uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t189) + 8));
                                                                uint8_t t191 = ((t188 == t190));
                                                                if (t191) {
                                                                    gm_l59 = ((uint8_t)1);
                                                                } else {
                                                                    gm_closure t192 = gm_l10;
                                                                    uint32_t t193 = gm_l23;
                                                                    gm_closure t194 = t192;
                                                                    gm_node *ccx195 = t194.cx;
                                                                    void * t196 = t194.code;
                                                                    uint8_t t197;
                                                                    if (GM_PTR_TAGGED(t196)) {
                                                                        t197 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t196))(t193);
                                                                    } else {
                                                                        t197 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t196)(t194.env, ccx195, NULL, t193);
                                                                    }
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll180;
                                                                    }
                                                                    gm_l59 = t197;
                                                                }
                                                                uint8_t t198 = gm_l59;
                                                                if (t198) {
                                                                    void * t199 = (void *)((uint8_t *)&F.l20);
                                                                    uint32_t t200 = gm_l23;
                                                                    gm_b0_1 t201 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t199, t200);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll180;
                                                                    }
                                                                } else {
                                                                    void * t202 = gm_l4;
                                                                    void * t203 = GM_LD(void *, (((uint8_t *)t202) + 88));
                                                                    uint64_t t204 = GM_LD(uint64_t, ((((uint8_t *)t202) + 88) + 8));
                                                                    uint32_t t205 = gm_l23;
                                                                    if ((uintptr_t)t205 >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)t205, t204, gm_srcegq43u5q468e, 108, 92);
                                                                    uint8_t t206 = GM_LD(uint8_t, ((((uint8_t *)t203) + (uintptr_t)t205 * 88) + 80));
                                                                    uint8_t t207 = (uint8_t)!t206;
                                                                    if (t207) {
                                                                        F.ret = ((uint8_t)0);
                                                                        goto gm_fret;
                                                                    }
                                                                }
                                                                goto gm_lb24;
                                                            }
gm_lb25:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 108, 9);
                                                        }
gm_lb24:;
                                                    }
gm_lb23:;
                                                    uint64_t t208 = gm_l22;
                                                    uint64_t t209 = (uint64_t)((uint64_t)t208 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l22 = t209;
                                                }
                                            }
                                            goto gm_ls210;
gm_ll180:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            }
                                            goto gm_ll166;
gm_ls210:;
gm_lb21:;
                                            gm_l24 = ((uint32_t)4294967295ULL);
                                            uint32_t t211 = gm_l19;
                                            uint32_t t212 = gm_l3;
                                            uint8_t t213 = (!(t211 == t212));
                                            if (t213) {
                                                {
                                                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                    uint8_t t215 = ((t214 == ((uint64_t)0ULL)));
                                                    if (t215) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    gm_trqfvmjtt4sij t216;
                                                    gm_f_list_go2qg0b((void *)&t216, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    F.l25 = t216;
                                                    gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                    gm_l26 = t217;
                                                    gm_l27 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t219 = gm_l27;
                                                            uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                            uint8_t t221 = (t219 < t220);
                                                            if (!t221) {
                                                                goto gm_lb26;
                                                            }
                                                            {
                                                                void * t222 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                                uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                                uint64_t t224 = gm_l27;
                                                                {
                                                                    {
                                                                        uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t222) + (uintptr_t)t224 * 4));
                                                                        gm_l28 = t225;
                                                                        void * t226 = (void *)((uint8_t *)&F.l5);
                                                                        void * t227 = gm_l0;
                                                                        uint32_t t228 = gm_l28;
                                                                        uint32_t t229 = gm_l19;
                                                                        gm_t9805qtonbsag t230 = gm_f_way_in7tp2t((void *)NULL, cx, NULL, t226, t227, t228, t229);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll218;
                                                                        }
                                                                        gm_l60 = t230;
                                                                        uint8_t t231 = (uint8_t)((((uint8_t *)&gm_l60))[4] != 0);
                                                                        if (t231) {
                                                                            uint32_t t232 = GM_LD(uint32_t, ((uint8_t *)&gm_l60));
                                                                            gm_l29 = t232;
                                                                        } else {
                                                                            F.ret = ((uint8_t)0);
                                                                            goto gm_fret;
                                                                        }
                                                                        void * t233 = (void *)((uint8_t *)&F.l25);
                                                                        uint32_t t234 = gm_l29;
                                                                        gm_b0_1 t235 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t233, t234);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll218;
                                                                        }
                                                                        goto gm_lb29;
                                                                    }
gm_lb30:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 113, 13);
                                                                }
gm_lb29:;
                                                            }
gm_lb28:;
                                                            uint64_t t236 = gm_l27;
                                                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l27 = t237;
                                                        }
                                                    }
                                                    goto gm_ls238;
gm_ll218:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb26; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb28; }
                                                    }
                                                    goto gm_ll166;
gm_ls238:;
gm_lb26:;
                                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                    uint8_t t240 = ((t239 == ((uint64_t)1ULL)));
                                                    if (t240) {
                                                        void * t241 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t242)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t242, gm_srcegq43u5q468e, 117, 39);
                                                        uint32_t t243 = GM_LD(uint32_t, (((uint8_t *)t241) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                        gm_l24 = t243;
                                                    } else {
                                                        void * t244 = F.l2;
                                                        void * t245 = GM_LD(void *, (((uint8_t *)t244) + 56));
                                                        uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t244) + 56) + 8));
                                                        uint32_t t247 = gm_l19;
                                                        if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcegq43u5q468e, 119, 22);
                                                        uint32_t t248 = GM_LD(uint32_t, (((uint8_t *)t245) + (uintptr_t)t247 * 4));
                                                        gm_l30 = t248;
                                                        {
                                                            {
                                                                gm_closure t249 = gm_l10;
                                                                uint32_t t250 = gm_l30;
                                                                gm_closure t251 = t249;
                                                                gm_node *ccx252 = t251.cx;
                                                                void * t253 = t251.code;
                                                                uint8_t t254;
                                                                if (GM_PTR_TAGGED(t253)) {
                                                                    t254 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t253))(t250);
                                                                } else {
                                                                    t254 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t253)(t251.env, ccx252, NULL, t250);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                if (!t254) {
                                                                    goto gm_lb32;
                                                                }
                                                                void * t255 = (void *)((uint8_t *)&F.l5);
                                                                void * t256 = gm_l4;
                                                                uint32_t t257 = gm_l30;
                                                                uint32_t t258 = gm_l19;
                                                                void * t259 = gm_l0;
                                                                uint32_t t260 = GM_LD(uint32_t, (((uint8_t *)t259) + 12));
                                                                uint8_t t261 = gm_f_avoids_mpt25fc((void *)NULL, cx, NULL, t255, t256, t257, t258, t260);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                uint8_t t262 = (uint8_t)!t261;
                                                                if (!t262) {
                                                                    goto gm_lb32;
                                                                }
                                                                void * t263 = (void *)(((uint8_t *)&F.l5) + 40);
                                                                uint32_t t264 = gm_l30;
                                                                gm_t9805qtonbsag t265 = gm_f_get_q3uemcr(t263, t264);
                                                                gm_l61 = t265;
                                                                uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l61))[4] != 0);
                                                                if (!t266) gm_trap("unwrap of null", gm_srcegq43u5q468e, 120, 71);
                                                                uint32_t t267 = GM_LD(uint32_t, ((uint8_t *)&gm_l61));
                                                                gm_l24 = t267;
                                                                goto gm_lb31;
                                                            }
gm_lb32:;
                                                            void * t268 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t269)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t269, gm_srcegq43u5q468e, 121, 28);
                                                            uint32_t t270 = GM_LD(uint32_t, (((uint8_t *)t268) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                            gm_l24 = t270;
                                                            void * t271 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                            uint64_t t273 = (uintptr_t)((uint64_t)1ULL);
                                                            uint64_t t274 = (uintptr_t)t272;
                                                            if (t273 > t274 || t274 > (uintptr_t)t272) gm_trap_slice(t273, t274, t272, gm_srcegq43u5q468e, 122, 30);
                                                            uint64_t t275 = ((uintptr_t)t272) - (uintptr_t)((uint64_t)1ULL);
                                                            gm_b16_8 t276;
                                                            GM_ST(void *, (uint8_t *)&t276, (void *)(((uint8_t *)t271 + (uintptr_t)((uint64_t)1ULL) * 4)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(t275));
                                                            gm_l31 = t276;
                                                            gm_l32 = ((uint64_t)0ULL);
                                                            {
                                                                for (;;) {
                                                                    uint64_t t278 = gm_l32;
                                                                    uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                    uint8_t t280 = (t278 < t279);
                                                                    if (!t280) {
                                                                        goto gm_lb33;
                                                                    }
                                                                    {
                                                                        void * t281 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                                        uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                        uint64_t t283 = gm_l32;
                                                                        {
                                                                            {
                                                                                uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)t281) + (uintptr_t)t283 * 4));
                                                                                gm_l33 = t284;
                                                                                uint32_t t285 = gm_l24;
                                                                                uint8_t t286 = ((t285 == ((uint32_t)4294967295ULL)));
                                                                                if (t286) {
                                                                                    gm_l63 = ((uint8_t)1);
                                                                                } else {
                                                                                    uint32_t t287 = gm_l33;
                                                                                    uint8_t t288 = ((t287 == ((uint32_t)4294967295ULL)));
                                                                                    gm_l63 = t288;
                                                                                }
                                                                                uint8_t t289 = gm_l63;
                                                                                if (t289) {
                                                                                    gm_l62 = ((uint32_t)4294967295ULL);
                                                                                } else {
                                                                                    void * t290 = gm_l0;
                                                                                    gm_t9qkh0rsooc8d t291 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                                    gm_t9qkh0rsooc8d t292 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                    gm_t9qkh0rsooc8d t293 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                    uint32_t t294 = gm_l24;
                                                                                    uint32_t t295 = gm_l33;
                                                                                    gm_t9qkh0rsooc8d t296;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)13ULL));
                                                                                    gm_tv02ib90236ti t297;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t297 + 5, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t297 + 6, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t297 + 28, 0);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 0), t296);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 1), t291);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 2), t292);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 3), t293);
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t297 + 4), ((uint8_t)1ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 8), t294);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 12), t295);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 16), ((uint32_t)4294967295ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 20), ((uint32_t)0ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 24), ((uint32_t)0ULL));
                                                                                    GM_ST(int64_t, ((uint8_t *)&t297 + 32), ((int64_t)0LL));
                                                                                    uint32_t t298 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t290, &t297);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll277;
                                                                                    }
                                                                                    gm_l62 = t298;
                                                                                }
                                                                                uint32_t t299 = gm_l62;
                                                                                gm_l24 = t299;
                                                                                goto gm_lb36;
                                                                            }
gm_lb37:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 122, 21);
                                                                        }
gm_lb36:;
                                                                    }
gm_lb35:;
                                                                    uint64_t t300 = gm_l32;
                                                                    uint64_t t301 = (uint64_t)((uint64_t)t300 + (uint64_t)((uint64_t)1ULL));
                                                                    gm_l32 = t301;
                                                                }
                                                            }
                                                            goto gm_ls302;
gm_ll277:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb35; }
                                                            }
                                                            goto gm_ll166;
gm_ls302:;
gm_lb33:;
                                                        }
gm_lb31:;
                                                    }
                                                }
                                                {
                                                    void * t303 = gm_l4;
                                                    void * t304 = GM_LD(void *, (((uint8_t *)t303) + 88));
                                                    uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)t303) + 88) + 8));
                                                    uint32_t t306 = gm_l19;
                                                    if ((uintptr_t)t306 >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)t306, t305, gm_srcegq43u5q468e, 125, 22);
                                                    gm_b16_8 t307 = GM_LD(gm_b16_8, (((uint8_t *)t304) + (uintptr_t)t306 * 88));
                                                    gm_l34 = t307;
                                                    gm_l35 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t309 = gm_l35;
                                                            uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                            uint8_t t311 = (t309 < t310);
                                                            if (!t311) {
                                                                goto gm_lb38;
                                                            }
                                                            {
                                                                void * t312 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                                uint64_t t314 = gm_l35;
                                                                {
                                                                    {
                                                                        uint32_t t315 = GM_LD(uint32_t, (((uint8_t *)t312) + (uintptr_t)t314 * 4));
                                                                        gm_l36 = t315;
                                                                        void * t316 = gm_l4;
                                                                        void * t317 = GM_LD(void *, (((uint8_t *)t316) + 8));
                                                                        uint64_t t318 = GM_LD(uint64_t, ((((uint8_t *)t316) + 8) + 8));
                                                                        uint32_t t319 = gm_l36;
                                                                        if ((uintptr_t)t319 >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)t319, t318, gm_srcegq43u5q468e, 126, 22);
                                                                        memmove(((uint8_t *)&F.l37), (((uint8_t *)t317) + (uintptr_t)t319 * 40), 40);
                                                                        gm_t9qkh0rsooc8d t320 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l37));
                                                                        uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&t320) + 0));
                                                                        uint8_t t322 = (uint8_t)(!(t321 == ((uint8_t)7ULL)));
                                                                        gm_t9qkh0rsooc8d t323;
                                                                        GM_ST(uint8_t, ((uint8_t *)&t323 + 0), ((uint8_t)7ULL));
                                                                        if (t322) {
                                                                            goto gm_lb38;
                                                                        }
                                                                        gm_l38 = ((uint32_t)4294967295ULL);
                                                                        gm_b16_8 t324 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                        gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&t324));
                                                                        gm_l39 = t325;
                                                                        gm_l40 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t327 = gm_l40;
                                                                                uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                                uint8_t t329 = (t327 < t328);
                                                                                if (!t329) {
                                                                                    goto gm_lb43;
                                                                                }
                                                                                {
                                                                                    uint64_t t330 = gm_l40;
                                                                                    void * t331 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                                                    uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                                    uint64_t t333 = gm_l40;
                                                                                    uint32_t t334 = GM_LD(uint32_t, (((uint8_t *)t331) + (uintptr_t)t333 * 4));
                                                                                    gm_tn68el8d14vku t335;
                                                                                    GM_ST(uint32_t, (uint8_t *)&t335 + 12, 0);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t335 + 0), t330);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t335 + 8), t334);
                                                                                    gm_l64 = t335;
                                                                                    {
                                                                                        {
                                                                                            uint64_t t336 = GM_LD(uint64_t, ((uint8_t *)&gm_l64));
                                                                                            gm_l41 = t336;
                                                                                            uint32_t t337 = GM_LD(uint32_t, (((uint8_t *)&gm_l64) + 8));
                                                                                            gm_l42 = t337;
                                                                                            void * t338 = gm_l4;
                                                                                            void * t339 = GM_LD(void *, (((uint8_t *)t338) + 48));
                                                                                            uint64_t t340 = GM_LD(uint64_t, ((((uint8_t *)t338) + 48) + 8));
                                                                                            uint32_t t341 = GM_LD(uint32_t, (((uint8_t *)&F.l37) + 20));
                                                                                            void * t342 = gm_l4;
                                                                                            void * t343 = GM_LD(void *, (((uint8_t *)t342) + 88));
                                                                                            uint64_t t344 = GM_LD(uint64_t, ((((uint8_t *)t342) + 88) + 8));
                                                                                            uint32_t t345 = gm_l19;
                                                                                            if ((uintptr_t)t345 >= (uintptr_t)(t344)) gm_trap_index((uintptr_t)t345, t344, gm_srcegq43u5q468e, 130, 39);
                                                                                            gm_b16_8 t346 = GM_LD(gm_b16_8, ((((uint8_t *)t343) + (uintptr_t)t345 * 88) + 40));
                                                                                            gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&t346));
                                                                                            uint32_t t348 = gm_l42;
                                                                                            gm_tf5srh4mp4b3i t349 = gm_f_index_of_41b084m(t347, t348);
                                                                                            gm_l65 = t349;
                                                                                            uint8_t t350 = (uint8_t)((((uint8_t *)&gm_l65))[8] != 0);
                                                                                            if (!t350) gm_trap("unwrap of null", gm_srcegq43u5q468e, 130, 39);
                                                                                            uint64_t t351 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                                                            if (!((uint64_t)(t351) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcegq43u5q468e, 130, 39);
                                                                                            uint32_t t352 = (uint32_t)t351;
                                                                                            uint32_t r353; bool o354 = __builtin_add_overflow(t341, t352, &r353);
                                                                                            if (o354) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 130, 33);
                                                                                            uint32_t t355 = r353;
                                                                                            if ((uintptr_t)t355 >= (uintptr_t)(t340)) gm_trap_index((uintptr_t)t355, t340, gm_srcegq43u5q468e, 130, 26);
                                                                                            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)t339) + (uintptr_t)t355 * 4));
                                                                                            gm_l43 = t356;
                                                                                            uint32_t t357 = gm_l43;
                                                                                            uint8_t t358 = ((t357 == ((uint32_t)4294967295ULL)));
                                                                                            if (t358) {
                                                                                                F.ret = ((uint8_t)0);
                                                                                                goto gm_fret;
                                                                                            }
                                                                                            void * t359 = gm_l0;
                                                                                            uint32_t t360 = gm_l43;
                                                                                            uint32_t t361 = gm_f_stands_osap5j2(t359, t360);
                                                                                            gm_l44 = t361;
                                                                                            uint32_t t362 = gm_l38;
                                                                                            uint8_t t363 = ((t362 == ((uint32_t)4294967295ULL)));
                                                                                            if (t363) {
                                                                                                gm_l66 = ((uint8_t)1);
                                                                                            } else {
                                                                                                uint32_t t364 = gm_l38;
                                                                                                uint32_t t365 = gm_l44;
                                                                                                uint8_t t366 = ((t364 == t365));
                                                                                                gm_l66 = t366;
                                                                                            }
                                                                                            uint8_t t367 = gm_l66;
                                                                                            if (t367) {
                                                                                                uint32_t t368 = gm_l44;
                                                                                                gm_l38 = t368;
                                                                                            } else {
                                                                                                void * t369 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                                uint64_t t371 = gm_l41;
                                                                                                if ((uintptr_t)t371 >= (uintptr_t)(t370)) gm_trap_index((uintptr_t)t371, t370, gm_srcegq43u5q468e, 134, 28);
                                                                                                uint32_t t372 = GM_LD(uint32_t, (((uint8_t *)t369) + (uintptr_t)t371 * 4));
                                                                                                uint8_t t373 = ((t372 == ((uint32_t)4294967295ULL)));
                                                                                                if (t373) {
                                                                                                    F.ret = ((uint8_t)0);
                                                                                                    goto gm_fret;
                                                                                                }
                                                                                                void * t374 = gm_l0;
                                                                                                gm_t9qkh0rsooc8d t375 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l37) + 1));
                                                                                                gm_t9qkh0rsooc8d t376 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                                gm_t9qkh0rsooc8d t377 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                                uint32_t t378 = gm_l44;
                                                                                                uint32_t t379 = gm_l38;
                                                                                                void * t380 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                                uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                                uint64_t t382 = gm_l41;
                                                                                                if ((uintptr_t)t382 >= (uintptr_t)(t381)) gm_trap_index((uintptr_t)t382, t381, gm_srcegq43u5q468e, 135, 77);
                                                                                                uint32_t t383 = GM_LD(uint32_t, (((uint8_t *)t380) + (uintptr_t)t382 * 4));
                                                                                                gm_t9qkh0rsooc8d t384;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)37ULL));
                                                                                                gm_tv02ib90236ti t385;
                                                                                                GM_ST(uint8_t, (uint8_t *)&t385 + 5, 0);
                                                                                                GM_ST(uint16_t, (uint8_t *)&t385 + 6, 0);
                                                                                                GM_ST(uint32_t, (uint8_t *)&t385 + 28, 0);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 0), t384);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 1), t375);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 2), t376);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 3), t377);
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t385 + 4), ((uint8_t)1ULL));
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 8), t378);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 12), t379);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 16), t383);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 20), ((uint32_t)0ULL));
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 24), ((uint32_t)0ULL));
                                                                                                GM_ST(int64_t, ((uint8_t *)&t385 + 32), ((int64_t)0LL));
                                                                                                uint32_t t386 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t374, &t385);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_ll326;
                                                                                                }
                                                                                                gm_l38 = t386;
                                                                                            }
                                                                                            goto gm_lb46;
                                                                                        }
gm_lb47:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 129, 17);
                                                                                    }
gm_lb46:;
                                                                                }
gm_lb45:;
                                                                                uint64_t t387 = gm_l40;
                                                                                uint64_t t388 = (uint64_t)((uint64_t)t387 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l40 = t388;
                                                                            }
                                                                        }
                                                                        goto gm_ls389;
gm_ll326:;
                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                        gm_unw.kind = GM_NONE; goto gm_lb43; }
                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                        gm_unw.kind = GM_NONE; goto gm_lb45; }
                                                                        }
                                                                        goto gm_ll308;
gm_ls389:;
gm_lb43:;
                                                                        void * t390 = gm_l0;
                                                                        void * t391 = (void *)(((uint8_t *)t390) + 232);
                                                                        uint32_t t392 = gm_l36;
                                                                        uint32_t t393 = gm_l38;
                                                                        gm_b0_1 t394 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t391, t392, t393);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll308;
                                                                        }
                                                                        goto gm_lb41;
                                                                    }
gm_lb42:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 125, 13);
                                                                }
gm_lb41:;
                                                            }
gm_lb40:;
                                                            uint64_t t395 = gm_l35;
                                                            uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l35 = t396;
                                                        }
                                                    }
                                                    goto gm_ls397;
gm_ll308:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb38; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb40; }
                                                    }
                                                    goto gm_ll166;
gm_ls397:;
gm_lb38:;
                                                }
                                            } else {
                                                uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                uint8_t t399 = (!(t398 == ((uint64_t)1ULL)));
                                                if (t399) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                            }
                                        }
                                        {
                                            void * t400 = (void *)(((uint8_t *)&F.l5) + 40);
                                            uint32_t t401 = gm_l19;
                                            uint32_t t402 = gm_l24;
                                            gm_b0_1 t403 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t400, t401, t402);
                                            if (gm_unw.kind) {
                                                goto gm_ll166;
                                            }
                                            void * t404 = gm_l4;
                                            void * t405 = GM_LD(void *, (((uint8_t *)t404) + 88));
                                            uint64_t t406 = GM_LD(uint64_t, ((((uint8_t *)t404) + 88) + 8));
                                            uint32_t t407 = gm_l19;
                                            if ((uintptr_t)t407 >= (uintptr_t)(t406)) gm_trap_index((uintptr_t)t407, t406, gm_srcegq43u5q468e, 142, 15);
                                            gm_b16_8 t408 = GM_LD(gm_b16_8, (((uint8_t *)t405) + (uintptr_t)t407 * 88));
                                            gm_l45 = t408;
                                            void * t409 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t x414 = t411;
                                            uint64_t r412 = (uint64_t)(x414 - ((uint64_t)1ULL)); bool o413 = r412 > x414;
                                            if (o413) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 143, 23);
                                            uint64_t t415 = r412;
                                            uint64_t t416 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t417 = (uintptr_t)t415;
                                            if (t416 > t417 || t417 > (uintptr_t)t410) gm_trap_slice(t416, t417, t410, gm_srcegq43u5q468e, 143, 18);
                                            uint64_t t418 = ((uintptr_t)t415) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t419;
                                            GM_ST(void *, (uint8_t *)&t419, (void *)(((uint8_t *)t409 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t419 + 8, (uintptr_t)(t418));
                                            gm_l46 = t419;
                                            gm_l47 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t421 = gm_l47;
                                                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                    uint8_t t423 = (t421 < t422);
                                                    if (!t423) {
                                                        goto gm_lb48;
                                                    }
                                                    {
                                                        void * t424 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                                        uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                        uint64_t t426 = gm_l47;
                                                        {
                                                            {
                                                                uint32_t t427 = GM_LD(uint32_t, (((uint8_t *)t424) + (uintptr_t)t426 * 4));
                                                                gm_l48 = t427;
                                                                void * t428 = gm_l4;
                                                                void * t429 = GM_LD(void *, (((uint8_t *)t428) + 8));
                                                                uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)t428) + 8) + 8));
                                                                uint32_t t431 = gm_l48;
                                                                if ((uintptr_t)t431 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t431, t430, gm_srcegq43u5q468e, 144, 19);
                                                                void * t432 = (void *)(((uint8_t *)t429) + (uintptr_t)t431 * 40);
                                                                gm_l49 = t432;
                                                                void * t433 = gm_l49;
                                                                gm_t9qkh0rsooc8d t434 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t433));
                                                                gm_t9qkh0rsooc8d t435;
                                                                GM_ST(uint8_t, ((uint8_t *)&t435 + 0), ((uint8_t)7ULL));
                                                                gm_t9qkh0rsooc8d t436;
                                                                GM_ST(uint8_t, ((uint8_t *)&t436 + 0), ((uint8_t)71ULL));
                                                                gm_t0am46iohlpol t437;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t437 + 0), t435);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t437 + 1), t436);
                                                                uint8_t t438 = 0;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t437) + 0, ((uint8_t *)&t434))) t438 = 1;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t437) + 1, ((uint8_t *)&t434))) t438 = 1;
                                                                uint8_t t439 = (uint8_t)(t438);
                                                                if (t439) {
                                                                    goto gm_lb50;
                                                                }
                                                                void * t440 = gm_l0;
                                                                uint32_t t441 = gm_l48;
                                                                uint8_t t442 = gm_f_settles_80egp13(t440, t441);
                                                                if (t442) {
                                                                    void * t443 = gm_l0;
                                                                    void * t444 = (void *)(((uint8_t *)t443) + 64);
                                                                    uint32_t t445 = gm_l48;
                                                                    gm_b0_1 t446 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t444, t445);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                    void * t447 = gm_l0;
                                                                    void * t448 = (void *)(((uint8_t *)t447) + 104);
                                                                    uint32_t t449 = gm_l48;
                                                                    gm_b0_1 t450 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t448, t449, ((uint32_t)4294967295ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                    goto gm_lb50;
                                                                }
                                                                void * t451 = gm_l0;
                                                                uint32_t t452 = gm_l48;
                                                                gm_b0_1 t453 = gm_f_note_straight_iopmt00((void *)NULL, cx, NULL, t451, t452);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll420;
                                                                }
                                                                void * t454 = gm_l0;
                                                                void * t455 = (void *)(((uint8_t *)t454) + 24);
                                                                uint32_t t456 = gm_l48;
                                                                gm_b0_1 t457 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t455, t456);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll420;
                                                                }
                                                                uint32_t t458 = gm_l24;
                                                                uint8_t t459 = (!(t458 == ((uint32_t)4294967295ULL)));
                                                                if (t459) {
                                                                    void * t460 = gm_l0;
                                                                    void * t461 = (void *)(((uint8_t *)t460) + 296);
                                                                    uint32_t t462 = gm_l48;
                                                                    uint32_t t463 = gm_l24;
                                                                    gm_b0_1 t464 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t461, t462, t463);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                }
                                                                void * t465 = gm_l0;
                                                                uint64_t t466 = GM_LD(uint64_t, ((((uint8_t *)t465) + 424) + 8));
                                                                uint8_t t467 = (t466 > ((uint64_t)0ULL));
                                                                if (t467) {
                                                                    void * t468 = gm_l0;
                                                                    void * t469 = (void *)(((uint8_t *)t468) + 360);
                                                                    uint32_t t470 = gm_l48;
                                                                    gm_b0_1 t471 = gm_f_put_v6g5pup((void *)NULL, cx, NULL, t469, t470, ((uint8_t)1));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                }
                                                                goto gm_lb51;
                                                            }
gm_lb52:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 143, 9);
                                                        }
gm_lb51:;
                                                    }
gm_lb50:;
                                                    uint64_t t472 = gm_l47;
                                                    uint64_t t473 = (uint64_t)((uint64_t)t472 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l47 = t473;
                                                }
                                            }
                                            goto gm_ls474;
gm_ll420:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb48; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb50; }
                                            }
                                            goto gm_ll166;
gm_ls474:;
gm_lb48:;
                                        }
                                        {
                                            void * t475 = gm_l0;
                                            void * t476 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t x481 = t478;
                                            uint64_t r479 = (uint64_t)(x481 - ((uint64_t)1ULL)); bool o480 = r479 > x481;
                                            if (o480) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 156, 24);
                                            uint64_t t482 = r479;
                                            if ((uintptr_t)t482 >= (uintptr_t)(t477)) gm_trap_index((uintptr_t)t482, t477, gm_srcegq43u5q468e, 156, 21);
                                            uint32_t t483 = GM_LD(uint32_t, (((uint8_t *)t476) + (uintptr_t)t482 * 4));
                                            gm_f_view_ur5of0j((void *)&F.l50, t475, t483);
                                            {
                                                {
                                                    uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)72ULL));
                                                    if (!t485) {
                                                        goto gm_lb54;
                                                    }
                                                    uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    void * t487 = gm_l0;
                                                    uint32_t t488 = GM_LD(uint32_t, (((uint8_t *)t487) + 8));
                                                    uint8_t t489 = ((t486 == t488));
                                                    if (t489) {
                                                        uint32_t t490 = gm_l19;
                                                        void * t491 = gm_l0;
                                                        uint32_t t492 = GM_LD(uint32_t, (((uint8_t *)t491) + 12));
                                                        uint8_t t493 = (!(t490 == t492));
                                                        if (t493) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    } else {
                                                        gm_closure t494 = gm_l10;
                                                        uint32_t t495 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                        gm_closure t496 = t494;
                                                        gm_node *ccx497 = t496.cx;
                                                        void * t498 = t496.code;
                                                        uint8_t t499;
                                                        if (GM_PTR_TAGGED(t498)) {
                                                            t499 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t498))(t495);
                                                        } else {
                                                            t499 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t498)(t496.env, ccx497, NULL, t495);
                                                        }
                                                        if (gm_unw.kind) {
                                                            goto gm_ll166;
                                                        }
                                                        uint8_t t500 = (uint8_t)!t499;
                                                        if (t500) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    }
                                                    goto gm_lb53;
                                                }
gm_lb54:;
                                                {
                                                    {
                                                        {
                                                            uint8_t t501 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t502 = (uint8_t)(t501 == ((uint8_t)73ULL));
                                                            if (!t502) {
                                                                goto gm_lb57;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb57:;
                                                        {
                                                            uint8_t t503 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t504 = (uint8_t)(t503 == ((uint8_t)74ULL));
                                                            if (!t504) {
                                                                goto gm_lb58;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb58:;
                                                        {
                                                            uint8_t t505 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t506 = (uint8_t)(t505 == ((uint8_t)75ULL));
                                                            if (!t506) {
                                                                goto gm_lb59;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb59:;
                                                        goto gm_lb55;
                                                    }
gm_lb56:;
                                                    uint32_t t507 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    uint32_t t508 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                    uint8_t t509 = ((t507 == t508));
                                                    if (t509) {
                                                        gm_l67 = ((uint8_t)1);
                                                    } else {
                                                        uint32_t t510 = gm_l19;
                                                        void * t511 = gm_l0;
                                                        uint32_t t512 = GM_LD(uint32_t, (((uint8_t *)t511) + 12));
                                                        uint8_t t513 = ((t510 == t512));
                                                        gm_l67 = t513;
                                                    }
                                                    uint8_t t514 = gm_l67;
                                                    if (t514) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t516 = (uint8_t)(t515 == ((uint8_t)73ULL));
                                                            if (!t516) {
                                                                goto gm_lb61;
                                                            }
                                                            void * t517 = gm_l4;
                                                            uint32_t t518 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint8_t t519 = gm_f_is_bool_val_svuae7k(t517, t518, ((uint32_t)0ULL));
                                                            if (t519) {
                                                                uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                                gm_l68 = t520;
                                                            } else {
                                                                void * t521 = gm_l0;
                                                                gm_t9qkh0rsooc8d t522 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                gm_t9qkh0rsooc8d t523 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                uint32_t t524 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                                gm_t9qkh0rsooc8d t525;
                                                                GM_ST(uint8_t, ((uint8_t *)&t525 + 0), ((uint8_t)35ULL));
                                                                gm_t9qkh0rsooc8d t526;
                                                                GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)1ULL));
                                                                gm_tv02ib90236ti t527;
                                                                GM_ST(uint8_t, (uint8_t *)&t527 + 5, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t527 + 6, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t527 + 28, 0);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 0), t525);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 1), t522);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 2), t523);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 3), t526);
                                                                GM_ST(uint8_t, ((uint8_t *)&t527 + 4), ((uint8_t)1ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 8), t524);
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 12), ((uint32_t)4294967295ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 16), ((uint32_t)4294967295ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 20), ((uint32_t)0ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 24), ((uint32_t)0ULL));
                                                                GM_ST(int64_t, ((uint8_t *)&t527 + 32), ((int64_t)0LL));
                                                                uint32_t t528 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t521, &t527);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                gm_l68 = t528;
                                                            }
                                                            uint32_t t529 = gm_l68;
                                                            gm_l51 = t529;
                                                            goto gm_lb60;
                                                        }
gm_lb61:;
                                                        {
                                                            uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t531 = (uint8_t)(t530 == ((uint8_t)74ULL));
                                                            if (!t531) {
                                                                goto gm_lb62;
                                                            }
                                                            void * t532 = gm_l0;
                                                            gm_t9qkh0rsooc8d t533 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                            gm_t9qkh0rsooc8d t534 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                            gm_t9qkh0rsooc8d t535 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 3));
                                                            uint32_t t536 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint32_t t537 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 12));
                                                            int64_t t538 = GM_LD(int64_t, (((uint8_t *)&F.l50) + 32));
                                                            gm_t9qkh0rsooc8d t539;
                                                            GM_ST(uint8_t, ((uint8_t *)&t539 + 0), ((uint8_t)35ULL));
                                                            gm_tv02ib90236ti t540;
                                                            GM_ST(uint8_t, (uint8_t *)&t540 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t540 + 6, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t540 + 28, 0);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 0), t539);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 1), t533);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 2), t534);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 3), t535);
                                                            GM_ST(uint8_t, ((uint8_t *)&t540 + 4), ((uint8_t)1ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 8), t536);
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 12), t537);
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 16), ((uint32_t)4294967295ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 20), ((uint32_t)0ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 24), ((uint32_t)0ULL));
                                                            GM_ST(int64_t, ((uint8_t *)&t540 + 32), t538);
                                                            uint32_t t541 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t532, &t540);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            gm_l51 = t541;
                                                            goto gm_lb60;
                                                        }
gm_lb62:;
                                                        {
                                                            void * t542 = gm_l0;
                                                            gm_t9qkh0rsooc8d t543 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 1));
                                                            gm_t9qkh0rsooc8d t544 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                            gm_t9qkh0rsooc8d t545 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 3));
                                                            uint32_t t546 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint32_t t547 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 12));
                                                            gm_t9qkh0rsooc8d t548;
                                                            GM_ST(uint8_t, ((uint8_t *)&t548 + 0), ((uint8_t)36ULL));
                                                            gm_tv02ib90236ti t549;
                                                            GM_ST(uint8_t, (uint8_t *)&t549 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t549 + 6, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t549 + 28, 0);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 0), t548);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 1), t543);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 2), t544);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 3), t545);
                                                            GM_ST(uint8_t, ((uint8_t *)&t549 + 4), ((uint8_t)1ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 8), t546);
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 12), t547);
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 16), ((uint32_t)4294967295ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 20), ((uint32_t)0ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 24), ((uint32_t)0ULL));
                                                            GM_ST(int64_t, ((uint8_t *)&t549 + 32), ((int64_t)0LL));
                                                            uint32_t t550 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t542, &t549);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            gm_l51 = t550;
                                                            goto gm_lb60;
                                                        }
gm_lb63:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 165, 22);
                                                    }
gm_lb60:;
                                                    void * t551 = (void *)(((uint8_t *)&F.l5) + 104);
                                                    uint32_t t552 = gm_l19;
                                                    uint32_t t553 = gm_l51;
                                                    gm_b0_1 t554 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t551, t552, t553);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_closure t555 = gm_l10;
                                                    uint32_t t556 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    gm_closure t557 = t555;
                                                    gm_node *ccx558 = t557.cx;
                                                    void * t559 = t557.code;
                                                    uint8_t t560;
                                                    if (GM_PTR_TAGGED(t559)) {
                                                        t560 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t559))(t556);
                                                    } else {
                                                        t560 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t559)(t557.env, ccx558, NULL, t556);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l52 = t560;
                                                    gm_closure t561 = gm_l10;
                                                    uint32_t t562 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                    gm_closure t563 = t561;
                                                    gm_node *ccx564 = t563.cx;
                                                    void * t565 = t563.code;
                                                    uint8_t t566;
                                                    if (GM_PTR_TAGGED(t565)) {
                                                        t566 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t565))(t562);
                                                    } else {
                                                        t566 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t565)(t563.env, ccx564, NULL, t562);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l53 = t566;
                                                    uint8_t t567 = gm_l52;
                                                    uint8_t t568 = gm_l53;
                                                    uint8_t t569 = ((t567 == t568));
                                                    if (t569) {
                                                        uint8_t t570 = gm_l52;
                                                        uint8_t t571 = (uint8_t)!t570;
                                                        if (t571) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                        goto gm_lb18;
                                                    }
                                                    uint8_t t572 = gm_l52;
                                                    if (t572) {
                                                        void * t573 = gm_l0;
                                                        uint32_t t574 = gm_l51;
                                                        uint32_t t575 = gm_f_negated_l0fc37b((void *)NULL, cx, NULL, t573, t574);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll166;
                                                        }
                                                        gm_l69 = t575;
                                                    } else {
                                                        uint32_t t576 = gm_l51;
                                                        gm_l69 = t576;
                                                    }
                                                    uint32_t t577 = gm_l69;
                                                    gm_l51 = t577;
                                                    uint8_t t578 = gm_l52;
                                                    if (t578) {
                                                        uint32_t t579 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                        gm_l54 = t579;
                                                    } else {
                                                        uint32_t t580 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                        gm_l54 = t580;
                                                    }
                                                    {
                                                        {
                                                            uint32_t t581 = gm_l24;
                                                            uint8_t t582 = ((t581 == ((uint32_t)4294967295ULL)));
                                                            if (!t582) {
                                                                goto gm_lb65;
                                                            }
                                                            void * t583 = gm_l0;
                                                            uint32_t t584 = gm_l51;
                                                            uint8_t t585 = gm_f_is_bound_d4iemip((void *)NULL, cx, NULL, t583, t584);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            if (!t585) {
                                                                goto gm_lb65;
                                                            }
                                                            goto gm_lb18;
                                                        }
gm_lb65:;
                                                    }
gm_lb64:;
                                                    void * t586 = gm_l0;
                                                    uint32_t t587 = gm_l24;
                                                    uint32_t t588 = gm_l51;
                                                    uint32_t t589 = gm_f_both_hold_0f1ucu0((void *)NULL, cx, NULL, t586, t587, t588);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l51 = t589;
                                                    {
                                                        {
                                                            void * t590 = gm_l1;
                                                            gm_b16_8 t591 = GM_LD(gm_b16_8, (((uint8_t *)t590) + 8));
                                                            gm_b16_8 t592 = GM_LD(gm_b16_8, ((uint8_t *)&t591));
                                                            uint32_t t593 = gm_l54;
                                                            gm_tf5srh4mp4b3i t594 = gm_f_index_of_41b084m(t592, t593);
                                                            gm_l71 = t594;
                                                            {
                                                                {
                                                                    uint8_t t595 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
                                                                    if (t595) {
                                                                        goto gm_lb69;
                                                                    }
                                                                    gm_l70 = ((uint8_t)1);
                                                                    goto gm_lb68;
                                                                }
gm_lb69:;
                                                                {
                                                                    gm_l70 = ((uint8_t)0);
                                                                    goto gm_lb68;
                                                                }
gm_lb70:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 182, 27);
                                                            }
gm_lb68:;
                                                            uint8_t t596 = gm_l70;
                                                            if (!t596) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t597 = gm_l4;
                                                            uint32_t t598 = gm_l54;
                                                            void * t599 = gm_f_terminator_vfgmu2g(t597, t598);
                                                            gm_t9qkh0rsooc8d t600 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t599));
                                                            gm_t9qkh0rsooc8d t601;
                                                            GM_ST(uint8_t, ((uint8_t *)&t601 + 0), ((uint8_t)79ULL));
                                                            gm_t9qkh0rsooc8d t602;
                                                            GM_ST(uint8_t, ((uint8_t *)&t602 + 0), ((uint8_t)80ULL));
                                                            gm_t0am46iohlpol t603;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t603 + 0), t601);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t603 + 1), t602);
                                                            uint8_t t604 = 0;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t603) + 0, ((uint8_t *)&t600))) t604 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t603) + 1, ((uint8_t *)&t600))) t604 = 1;
                                                            uint8_t t605 = (uint8_t)(!t604);
                                                            if (!t605) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t606 = gm_l0;
                                                            void * t607 = (void *)(((uint8_t *)t606) + 424);
                                                            gm_l55 = t607;
                                                            goto gm_lb66;
                                                        }
gm_lb67:;
                                                        void * t608 = gm_l0;
                                                        void * t609 = (void *)(((uint8_t *)t608) + 464);
                                                        gm_l55 = t609;
                                                    }
gm_lb66:;
                                                    void * t610 = gm_l55;
                                                    uint32_t t611 = gm_l51;
                                                    gm_b0_1 t612 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t610, t611);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    goto gm_lb53;
                                                }
gm_lb55:;
                                                {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
gm_lb71:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 157, 9);
                                            }
gm_lb53:;
                                        }
                                        {
                                            goto gm_lb19;
                                        }
                                    }
gm_lb20:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 105, 5);
                                }
                            }
gm_lb19:;
                        }
                    }
gm_lb18:;
                }
                {
                    uint64_t t613 = gm_l18;
                    uint64_t t614 = (uint64_t)((uint64_t)t613 + (uint64_t)((uint64_t)1ULL));
                    gm_l18 = t614;
                }
            }
        }
        goto gm_ls615;
gm_ll166:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls615:;
gm_lb16:;
    }
    {
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_flatten_6jvbt03_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3) {
    struct gm_fr_flatten_6jvbt03 F;
    void * gm_l0; /* z */
    void * gm_l1; /* l */
    uint32_t gm_l3; /* first */
    void * gm_l4; /* f */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* b */
    gm_closure gm_l10; /* hot */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* b */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* v */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* b */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* p */
    uint32_t gm_l24; /* cond */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint32_t gm_l28; /* p */
    uint32_t gm_l29; /* w */
    uint32_t gm_l30; /* d */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* w */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* v */
    uint32_t gm_l38; /* x */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* k */
    uint32_t gm_l42; /* p */
    uint32_t gm_l43; /* a */
    uint32_t gm_l44; /* y */
    gm_b16_8 gm_l45; /* xs */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint32_t gm_l48; /* v */
    void * gm_l49; /* i */
    uint32_t gm_l51; /* c */
    uint8_t gm_l52; /* x */
    uint8_t gm_l53; /* y */
    uint32_t gm_l54; /* to */
    void * gm_l55; /* out */
    GM_STACK_CHECK(&F, 4032u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    gm_t9805qtonbsag gm_l60;
    gm_t9805qtonbsag gm_l61;
    uint32_t gm_l62;
    uint8_t gm_l63;
    gm_tn68el8d14vku gm_l64;
    gm_tf5srh4mp4b3i gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint32_t gm_l68;
    uint32_t gm_l69;
    uint8_t gm_l70;
    gm_tf5srh4mp4b3i gm_l71;
    {
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, ((uint8_t *)t73));
        gm_l4 = t74;
        gm_trqfvmjtt4sij t75;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t75, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t76;
        gm_f_hash_map_8lre197_s8bq5vr((void *)&t76, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t77;
        gm_f_hash_map_8lre197_s8bq5vr((void *)&t77, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9j1of8uoqp74 t78;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t78 + 0), t75);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t78 + 40), t76);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t78 + 104), t77);
        F.l5 = t78;
        gm_l6 = ((uint64_t)0ULL);
        void * t79 = gm_l1;
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)t79) + 8));
        gm_l7 = t80;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t82 = gm_l8;
                uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t84 = (t82 < t83);
                if (!t84) {
                    goto gm_lb1;
                }
                {
                    void * t85 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t87 = gm_l8;
                    {
                        {
                            uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)t85) + (uintptr_t)t87 * 4));
                            gm_l9 = t88;
                            void * t89 = gm_l4;
                            void * t90 = GM_LD(void *, (((uint8_t *)t89) + 88));
                            uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 88) + 8));
                            uint32_t t92 = gm_l9;
                            if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcegq43u5q468e, 96, 12);
                            uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t90) + (uintptr_t)t92 * 88) + 80));
                            if (t93) {
                                gm_l56 = ((uint8_t)1);
                            } else {
                                uint32_t t94 = gm_l9;
                                void * t95 = gm_l0;
                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t95) + 8));
                                uint8_t t97 = ((t94 == t96));
                                gm_l56 = t97;
                            }
                            uint8_t t98 = gm_l56;
                            if (t98) {
                                goto gm_lb3;
                            }
                            void * t99 = (void *)((uint8_t *)&F.l5);
                            uint32_t t100 = gm_l9;
                            gm_b0_1 t101 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t99, t100);
                            if (gm_unw.kind) {
                                goto gm_ll81;
                            }
                            uint64_t t102 = gm_l6;
                            void * t103 = gm_l4;
                            void * t104 = GM_LD(void *, (((uint8_t *)t103) + 88));
                            uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t103) + 88) + 8));
                            uint32_t t106 = gm_l9;
                            if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcegq43u5q468e, 98, 14);
                            uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)t104) + (uintptr_t)t106 * 88) + 8));
                            uint64_t r108; bool o109 = __builtin_add_overflow(t102, t107, &r108);
                            if (o109) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 98, 9);
                            uint64_t t110 = r108;
                            gm_l6 = t110;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 95, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t111 = gm_l8;
                uint64_t t112 = (uint64_t)((uint64_t)t111 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t112;
            }
        }
        goto gm_ls113;
gm_ll81:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls113:;
gm_lb1:;
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)0ULL)));
        if (t115) {
            gm_l58 = ((uint8_t)1);
        } else {
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
            uint8_t t117 = (t116 > ((uint64_t)16ULL));
            gm_l58 = t117;
        }
    }
    {
        uint8_t t118 = gm_l58;
        if (t118) {
            gm_l57 = ((uint8_t)1);
        } else {
            uint64_t t119 = gm_l6;
            uint64_t r120; bool o121 = __builtin_mul_overflow(((uint64_t)60ULL), ((uint64_t)3ULL), &r120);
            if (o121) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 100, 61);
            uint64_t t122 = r120;
            uint8_t t123 = (t119 > t122);
            gm_l57 = t123;
        }
        uint8_t t124 = gm_l57;
        if (t124) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_closure t126 = ((gm_closure){(void *)gm_f_fn_4igrkui, (void *)&F.h, cx});
        gm_f_sort_by_egbtonb(t125, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t127 = GM_LD(void *, ((uint8_t *)&F.l5));
        uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t128, gm_srcegq43u5q468e, 102, 8);
        uint32_t t129 = GM_LD(uint32_t, (((uint8_t *)t127) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t t130 = gm_l3;
        uint8_t t131 = (!(t129 == t130));
        if (t131) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_closure t132 = ((gm_closure){(void *)gm_f_hot_rkdr4ka, (void *)&F.h, cx});
        gm_l10 = t132;
        gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l11 = t133;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t135 = gm_l12;
                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t137 = (t135 < t136);
                if (!t137) {
                    goto gm_lb6;
                }
                {
                    void * t138 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t140 = gm_l12;
                    {
                        {
                            uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)t138) + (uintptr_t)t140 * 4));
                            gm_l13 = t141;
                            void * t142 = gm_l4;
                            void * t143 = GM_LD(void *, (((uint8_t *)t142) + 88));
                            uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t142) + 88) + 8));
                            uint32_t t145 = gm_l13;
                            if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_srcegq43u5q468e, 104, 34);
                            gm_b16_8 t146 = GM_LD(gm_b16_8, (((uint8_t *)t143) + (uintptr_t)t145 * 88));
                            gm_l14 = t146;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t148 = gm_l15;
                                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t150 = (t148 < t149);
                                    if (!t150) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t153 = gm_l15;
                                        {
                                            {
                                                uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)t151) + (uintptr_t)t153 * 4));
                                                gm_l16 = t154;
                                                void * t155 = gm_l0;
                                                void * t156 = (void *)(((uint8_t *)t155) + 168);
                                                uint32_t t157 = gm_l16;
                                                gm_b0_1 t158 = gm_f_put_v6g5pup_s8bq5vr((void *)NULL, cx, NULL, t156, t157, ((uint8_t)1));
                                                if (gm_unw.kind) {
                                                    goto gm_ll147;
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 104, 25);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t159 = gm_l15;
                                    uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t160;
                                }
                            }
                            goto gm_ls161;
gm_ll147:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll134;
gm_ls161:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 104, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t162 = gm_l12;
                uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t163;
            }
        }
        goto gm_ls164;
gm_ll134:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls164:;
gm_lb6:;
    }
    {
        gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l17 = t165;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t167 = gm_l18;
                    uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t169 = (t167 < t168);
                    if (!t169) {
                        goto gm_lb16;
                    }
                    {
                        {
                            void * t170 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t172 = gm_l18;
                            {
                                {
                                    {
                                        {
                                            uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                            gm_l19 = t173;
                                            gm_trqfvmjtt4sij t174;
                                            gm_f_list_go2qg0b_s8bq5vr((void *)&t174, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll166;
                                            }
                                            F.l20 = t174;
                                            void * t175 = gm_l4;
                                            void * t176 = GM_LD(void *, (((uint8_t *)t175) + 88));
                                            uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 88) + 8));
                                            uint32_t t178 = gm_l19;
                                            if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_srcegq43u5q468e, 108, 18);
                                            gm_b16_8 t179 = GM_LD(gm_b16_8, ((((uint8_t *)t176) + (uintptr_t)t178 * 88) + 40));
                                            gm_l21 = t179;
                                            gm_l22 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t181 = gm_l22;
                                                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                    uint8_t t183 = (t181 < t182);
                                                    if (!t183) {
                                                        goto gm_lb21;
                                                    }
                                                    {
                                                        void * t184 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                        uint64_t t186 = gm_l22;
                                                        {
                                                            {
                                                                uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)t184) + (uintptr_t)t186 * 4));
                                                                gm_l23 = t187;
                                                                uint32_t t188 = gm_l23;
                                                                void * t189 = gm_l0;
                                                                uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t189) + 8));
                                                                uint8_t t191 = ((t188 == t190));
                                                                if (t191) {
                                                                    gm_l59 = ((uint8_t)1);
                                                                } else {
                                                                    gm_closure t192 = gm_l10;
                                                                    uint32_t t193 = gm_l23;
                                                                    gm_closure t194 = t192;
                                                                    gm_node *ccx195 = t194.cx;
                                                                    void * t196 = t194.code;
                                                                    uint8_t t197;
                                                                    if (GM_PTR_TAGGED(t196)) {
                                                                        t197 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t196))(t193);
                                                                    } else {
                                                                        t197 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t196)(t194.env, ccx195, NULL, t193);
                                                                    }
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll180;
                                                                    }
                                                                    gm_l59 = t197;
                                                                }
                                                                uint8_t t198 = gm_l59;
                                                                if (t198) {
                                                                    void * t199 = (void *)((uint8_t *)&F.l20);
                                                                    uint32_t t200 = gm_l23;
                                                                    gm_b0_1 t201 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t199, t200);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll180;
                                                                    }
                                                                } else {
                                                                    void * t202 = gm_l4;
                                                                    void * t203 = GM_LD(void *, (((uint8_t *)t202) + 88));
                                                                    uint64_t t204 = GM_LD(uint64_t, ((((uint8_t *)t202) + 88) + 8));
                                                                    uint32_t t205 = gm_l23;
                                                                    if ((uintptr_t)t205 >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)t205, t204, gm_srcegq43u5q468e, 108, 92);
                                                                    uint8_t t206 = GM_LD(uint8_t, ((((uint8_t *)t203) + (uintptr_t)t205 * 88) + 80));
                                                                    uint8_t t207 = (uint8_t)!t206;
                                                                    if (t207) {
                                                                        F.ret = ((uint8_t)0);
                                                                        goto gm_fret;
                                                                    }
                                                                }
                                                                goto gm_lb24;
                                                            }
gm_lb25:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 108, 9);
                                                        }
gm_lb24:;
                                                    }
gm_lb23:;
                                                    uint64_t t208 = gm_l22;
                                                    uint64_t t209 = (uint64_t)((uint64_t)t208 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l22 = t209;
                                                }
                                            }
                                            goto gm_ls210;
gm_ll180:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            }
                                            goto gm_ll166;
gm_ls210:;
gm_lb21:;
                                            gm_l24 = ((uint32_t)4294967295ULL);
                                            uint32_t t211 = gm_l19;
                                            uint32_t t212 = gm_l3;
                                            uint8_t t213 = (!(t211 == t212));
                                            if (t213) {
                                                {
                                                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                    uint8_t t215 = ((t214 == ((uint64_t)0ULL)));
                                                    if (t215) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    gm_trqfvmjtt4sij t216;
                                                    gm_f_list_go2qg0b_s8bq5vr((void *)&t216, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    F.l25 = t216;
                                                    gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                    gm_l26 = t217;
                                                    gm_l27 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t219 = gm_l27;
                                                            uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                            uint8_t t221 = (t219 < t220);
                                                            if (!t221) {
                                                                goto gm_lb26;
                                                            }
                                                            {
                                                                void * t222 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                                uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                                uint64_t t224 = gm_l27;
                                                                {
                                                                    {
                                                                        uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t222) + (uintptr_t)t224 * 4));
                                                                        gm_l28 = t225;
                                                                        void * t226 = (void *)((uint8_t *)&F.l5);
                                                                        void * t227 = gm_l0;
                                                                        uint32_t t228 = gm_l28;
                                                                        uint32_t t229 = gm_l19;
                                                                        gm_t9805qtonbsag t230 = gm_f_way_in7tp2t_s8bq5vr((void *)NULL, cx, NULL, t226, t227, t228, t229);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll218;
                                                                        }
                                                                        gm_l60 = t230;
                                                                        uint8_t t231 = (uint8_t)((((uint8_t *)&gm_l60))[4] != 0);
                                                                        if (t231) {
                                                                            uint32_t t232 = GM_LD(uint32_t, ((uint8_t *)&gm_l60));
                                                                            gm_l29 = t232;
                                                                        } else {
                                                                            F.ret = ((uint8_t)0);
                                                                            goto gm_fret;
                                                                        }
                                                                        void * t233 = (void *)((uint8_t *)&F.l25);
                                                                        uint32_t t234 = gm_l29;
                                                                        gm_b0_1 t235 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t233, t234);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll218;
                                                                        }
                                                                        goto gm_lb29;
                                                                    }
gm_lb30:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 113, 13);
                                                                }
gm_lb29:;
                                                            }
gm_lb28:;
                                                            uint64_t t236 = gm_l27;
                                                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l27 = t237;
                                                        }
                                                    }
                                                    goto gm_ls238;
gm_ll218:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb26; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb28; }
                                                    }
                                                    goto gm_ll166;
gm_ls238:;
gm_lb26:;
                                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                    uint8_t t240 = ((t239 == ((uint64_t)1ULL)));
                                                    if (t240) {
                                                        void * t241 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t242)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t242, gm_srcegq43u5q468e, 117, 39);
                                                        uint32_t t243 = GM_LD(uint32_t, (((uint8_t *)t241) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                        gm_l24 = t243;
                                                    } else {
                                                        void * t244 = F.l2;
                                                        void * t245 = GM_LD(void *, (((uint8_t *)t244) + 56));
                                                        uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t244) + 56) + 8));
                                                        uint32_t t247 = gm_l19;
                                                        if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcegq43u5q468e, 119, 22);
                                                        uint32_t t248 = GM_LD(uint32_t, (((uint8_t *)t245) + (uintptr_t)t247 * 4));
                                                        gm_l30 = t248;
                                                        {
                                                            {
                                                                gm_closure t249 = gm_l10;
                                                                uint32_t t250 = gm_l30;
                                                                gm_closure t251 = t249;
                                                                gm_node *ccx252 = t251.cx;
                                                                void * t253 = t251.code;
                                                                uint8_t t254;
                                                                if (GM_PTR_TAGGED(t253)) {
                                                                    t254 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t253))(t250);
                                                                } else {
                                                                    t254 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t253)(t251.env, ccx252, NULL, t250);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                if (!t254) {
                                                                    goto gm_lb32;
                                                                }
                                                                void * t255 = (void *)((uint8_t *)&F.l5);
                                                                void * t256 = gm_l4;
                                                                uint32_t t257 = gm_l30;
                                                                uint32_t t258 = gm_l19;
                                                                void * t259 = gm_l0;
                                                                uint32_t t260 = GM_LD(uint32_t, (((uint8_t *)t259) + 12));
                                                                uint8_t t261 = gm_f_avoids_mpt25fc_s8bq5vr((void *)NULL, cx, NULL, t255, t256, t257, t258, t260);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                uint8_t t262 = (uint8_t)!t261;
                                                                if (!t262) {
                                                                    goto gm_lb32;
                                                                }
                                                                void * t263 = (void *)(((uint8_t *)&F.l5) + 40);
                                                                uint32_t t264 = gm_l30;
                                                                gm_t9805qtonbsag t265 = gm_f_get_q3uemcr(t263, t264);
                                                                gm_l61 = t265;
                                                                uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l61))[4] != 0);
                                                                if (!t266) gm_trap("unwrap of null", gm_srcegq43u5q468e, 120, 71);
                                                                uint32_t t267 = GM_LD(uint32_t, ((uint8_t *)&gm_l61));
                                                                gm_l24 = t267;
                                                                goto gm_lb31;
                                                            }
gm_lb32:;
                                                            void * t268 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t269)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t269, gm_srcegq43u5q468e, 121, 28);
                                                            uint32_t t270 = GM_LD(uint32_t, (((uint8_t *)t268) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                            gm_l24 = t270;
                                                            void * t271 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                            uint64_t t273 = (uintptr_t)((uint64_t)1ULL);
                                                            uint64_t t274 = (uintptr_t)t272;
                                                            if (t273 > t274 || t274 > (uintptr_t)t272) gm_trap_slice(t273, t274, t272, gm_srcegq43u5q468e, 122, 30);
                                                            uint64_t t275 = ((uintptr_t)t272) - (uintptr_t)((uint64_t)1ULL);
                                                            gm_b16_8 t276;
                                                            GM_ST(void *, (uint8_t *)&t276, (void *)(((uint8_t *)t271 + (uintptr_t)((uint64_t)1ULL) * 4)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(t275));
                                                            gm_l31 = t276;
                                                            gm_l32 = ((uint64_t)0ULL);
                                                            {
                                                                for (;;) {
                                                                    uint64_t t278 = gm_l32;
                                                                    uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                    uint8_t t280 = (t278 < t279);
                                                                    if (!t280) {
                                                                        goto gm_lb33;
                                                                    }
                                                                    {
                                                                        void * t281 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                                        uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                        uint64_t t283 = gm_l32;
                                                                        {
                                                                            {
                                                                                uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)t281) + (uintptr_t)t283 * 4));
                                                                                gm_l33 = t284;
                                                                                uint32_t t285 = gm_l24;
                                                                                uint8_t t286 = ((t285 == ((uint32_t)4294967295ULL)));
                                                                                if (t286) {
                                                                                    gm_l63 = ((uint8_t)1);
                                                                                } else {
                                                                                    uint32_t t287 = gm_l33;
                                                                                    uint8_t t288 = ((t287 == ((uint32_t)4294967295ULL)));
                                                                                    gm_l63 = t288;
                                                                                }
                                                                                uint8_t t289 = gm_l63;
                                                                                if (t289) {
                                                                                    gm_l62 = ((uint32_t)4294967295ULL);
                                                                                } else {
                                                                                    void * t290 = gm_l0;
                                                                                    gm_t9qkh0rsooc8d t291 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                                    gm_t9qkh0rsooc8d t292 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                    gm_t9qkh0rsooc8d t293 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                    uint32_t t294 = gm_l24;
                                                                                    uint32_t t295 = gm_l33;
                                                                                    gm_t9qkh0rsooc8d t296;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)13ULL));
                                                                                    gm_tv02ib90236ti t297;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t297 + 5, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t297 + 6, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t297 + 28, 0);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 0), t296);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 1), t291);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 2), t292);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 3), t293);
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t297 + 4), ((uint8_t)1ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 8), t294);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 12), t295);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 16), ((uint32_t)4294967295ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 20), ((uint32_t)0ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 24), ((uint32_t)0ULL));
                                                                                    GM_ST(int64_t, ((uint8_t *)&t297 + 32), ((int64_t)0LL));
                                                                                    uint32_t t298 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t290, &t297);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll277;
                                                                                    }
                                                                                    gm_l62 = t298;
                                                                                }
                                                                                uint32_t t299 = gm_l62;
                                                                                gm_l24 = t299;
                                                                                goto gm_lb36;
                                                                            }
gm_lb37:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 122, 21);
                                                                        }
gm_lb36:;
                                                                    }
gm_lb35:;
                                                                    uint64_t t300 = gm_l32;
                                                                    uint64_t t301 = (uint64_t)((uint64_t)t300 + (uint64_t)((uint64_t)1ULL));
                                                                    gm_l32 = t301;
                                                                }
                                                            }
                                                            goto gm_ls302;
gm_ll277:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb35; }
                                                            }
                                                            goto gm_ll166;
gm_ls302:;
gm_lb33:;
                                                        }
gm_lb31:;
                                                    }
                                                }
                                                {
                                                    void * t303 = gm_l4;
                                                    void * t304 = GM_LD(void *, (((uint8_t *)t303) + 88));
                                                    uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)t303) + 88) + 8));
                                                    uint32_t t306 = gm_l19;
                                                    if ((uintptr_t)t306 >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)t306, t305, gm_srcegq43u5q468e, 125, 22);
                                                    gm_b16_8 t307 = GM_LD(gm_b16_8, (((uint8_t *)t304) + (uintptr_t)t306 * 88));
                                                    gm_l34 = t307;
                                                    gm_l35 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t309 = gm_l35;
                                                            uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                            uint8_t t311 = (t309 < t310);
                                                            if (!t311) {
                                                                goto gm_lb38;
                                                            }
                                                            {
                                                                void * t312 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                                uint64_t t314 = gm_l35;
                                                                {
                                                                    {
                                                                        uint32_t t315 = GM_LD(uint32_t, (((uint8_t *)t312) + (uintptr_t)t314 * 4));
                                                                        gm_l36 = t315;
                                                                        void * t316 = gm_l4;
                                                                        void * t317 = GM_LD(void *, (((uint8_t *)t316) + 8));
                                                                        uint64_t t318 = GM_LD(uint64_t, ((((uint8_t *)t316) + 8) + 8));
                                                                        uint32_t t319 = gm_l36;
                                                                        if ((uintptr_t)t319 >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)t319, t318, gm_srcegq43u5q468e, 126, 22);
                                                                        memmove(((uint8_t *)&F.l37), (((uint8_t *)t317) + (uintptr_t)t319 * 40), 40);
                                                                        gm_t9qkh0rsooc8d t320 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l37));
                                                                        uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&t320) + 0));
                                                                        uint8_t t322 = (uint8_t)(!(t321 == ((uint8_t)7ULL)));
                                                                        gm_t9qkh0rsooc8d t323;
                                                                        GM_ST(uint8_t, ((uint8_t *)&t323 + 0), ((uint8_t)7ULL));
                                                                        if (t322) {
                                                                            goto gm_lb38;
                                                                        }
                                                                        gm_l38 = ((uint32_t)4294967295ULL);
                                                                        gm_b16_8 t324 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                        gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&t324));
                                                                        gm_l39 = t325;
                                                                        gm_l40 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t327 = gm_l40;
                                                                                uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                                uint8_t t329 = (t327 < t328);
                                                                                if (!t329) {
                                                                                    goto gm_lb43;
                                                                                }
                                                                                {
                                                                                    uint64_t t330 = gm_l40;
                                                                                    void * t331 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                                                    uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                                    uint64_t t333 = gm_l40;
                                                                                    uint32_t t334 = GM_LD(uint32_t, (((uint8_t *)t331) + (uintptr_t)t333 * 4));
                                                                                    gm_tn68el8d14vku t335;
                                                                                    GM_ST(uint32_t, (uint8_t *)&t335 + 12, 0);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t335 + 0), t330);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t335 + 8), t334);
                                                                                    gm_l64 = t335;
                                                                                    {
                                                                                        {
                                                                                            uint64_t t336 = GM_LD(uint64_t, ((uint8_t *)&gm_l64));
                                                                                            gm_l41 = t336;
                                                                                            uint32_t t337 = GM_LD(uint32_t, (((uint8_t *)&gm_l64) + 8));
                                                                                            gm_l42 = t337;
                                                                                            void * t338 = gm_l4;
                                                                                            void * t339 = GM_LD(void *, (((uint8_t *)t338) + 48));
                                                                                            uint64_t t340 = GM_LD(uint64_t, ((((uint8_t *)t338) + 48) + 8));
                                                                                            uint32_t t341 = GM_LD(uint32_t, (((uint8_t *)&F.l37) + 20));
                                                                                            void * t342 = gm_l4;
                                                                                            void * t343 = GM_LD(void *, (((uint8_t *)t342) + 88));
                                                                                            uint64_t t344 = GM_LD(uint64_t, ((((uint8_t *)t342) + 88) + 8));
                                                                                            uint32_t t345 = gm_l19;
                                                                                            if ((uintptr_t)t345 >= (uintptr_t)(t344)) gm_trap_index((uintptr_t)t345, t344, gm_srcegq43u5q468e, 130, 39);
                                                                                            gm_b16_8 t346 = GM_LD(gm_b16_8, ((((uint8_t *)t343) + (uintptr_t)t345 * 88) + 40));
                                                                                            gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&t346));
                                                                                            uint32_t t348 = gm_l42;
                                                                                            gm_tf5srh4mp4b3i t349 = gm_f_index_of_41b084m(t347, t348);
                                                                                            gm_l65 = t349;
                                                                                            uint8_t t350 = (uint8_t)((((uint8_t *)&gm_l65))[8] != 0);
                                                                                            if (!t350) gm_trap("unwrap of null", gm_srcegq43u5q468e, 130, 39);
                                                                                            uint64_t t351 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                                                            if (!((uint64_t)(t351) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcegq43u5q468e, 130, 39);
                                                                                            uint32_t t352 = (uint32_t)t351;
                                                                                            uint32_t r353; bool o354 = __builtin_add_overflow(t341, t352, &r353);
                                                                                            if (o354) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 130, 33);
                                                                                            uint32_t t355 = r353;
                                                                                            if ((uintptr_t)t355 >= (uintptr_t)(t340)) gm_trap_index((uintptr_t)t355, t340, gm_srcegq43u5q468e, 130, 26);
                                                                                            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)t339) + (uintptr_t)t355 * 4));
                                                                                            gm_l43 = t356;
                                                                                            uint32_t t357 = gm_l43;
                                                                                            uint8_t t358 = ((t357 == ((uint32_t)4294967295ULL)));
                                                                                            if (t358) {
                                                                                                F.ret = ((uint8_t)0);
                                                                                                goto gm_fret;
                                                                                            }
                                                                                            void * t359 = gm_l0;
                                                                                            uint32_t t360 = gm_l43;
                                                                                            uint32_t t361 = gm_f_stands_osap5j2(t359, t360);
                                                                                            gm_l44 = t361;
                                                                                            uint32_t t362 = gm_l38;
                                                                                            uint8_t t363 = ((t362 == ((uint32_t)4294967295ULL)));
                                                                                            if (t363) {
                                                                                                gm_l66 = ((uint8_t)1);
                                                                                            } else {
                                                                                                uint32_t t364 = gm_l38;
                                                                                                uint32_t t365 = gm_l44;
                                                                                                uint8_t t366 = ((t364 == t365));
                                                                                                gm_l66 = t366;
                                                                                            }
                                                                                            uint8_t t367 = gm_l66;
                                                                                            if (t367) {
                                                                                                uint32_t t368 = gm_l44;
                                                                                                gm_l38 = t368;
                                                                                            } else {
                                                                                                void * t369 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                                uint64_t t371 = gm_l41;
                                                                                                if ((uintptr_t)t371 >= (uintptr_t)(t370)) gm_trap_index((uintptr_t)t371, t370, gm_srcegq43u5q468e, 134, 28);
                                                                                                uint32_t t372 = GM_LD(uint32_t, (((uint8_t *)t369) + (uintptr_t)t371 * 4));
                                                                                                uint8_t t373 = ((t372 == ((uint32_t)4294967295ULL)));
                                                                                                if (t373) {
                                                                                                    F.ret = ((uint8_t)0);
                                                                                                    goto gm_fret;
                                                                                                }
                                                                                                void * t374 = gm_l0;
                                                                                                gm_t9qkh0rsooc8d t375 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l37) + 1));
                                                                                                gm_t9qkh0rsooc8d t376 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                                gm_t9qkh0rsooc8d t377 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                                uint32_t t378 = gm_l44;
                                                                                                uint32_t t379 = gm_l38;
                                                                                                void * t380 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                                uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                                uint64_t t382 = gm_l41;
                                                                                                if ((uintptr_t)t382 >= (uintptr_t)(t381)) gm_trap_index((uintptr_t)t382, t381, gm_srcegq43u5q468e, 135, 77);
                                                                                                uint32_t t383 = GM_LD(uint32_t, (((uint8_t *)t380) + (uintptr_t)t382 * 4));
                                                                                                gm_t9qkh0rsooc8d t384;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)37ULL));
                                                                                                gm_tv02ib90236ti t385;
                                                                                                GM_ST(uint8_t, (uint8_t *)&t385 + 5, 0);
                                                                                                GM_ST(uint16_t, (uint8_t *)&t385 + 6, 0);
                                                                                                GM_ST(uint32_t, (uint8_t *)&t385 + 28, 0);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 0), t384);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 1), t375);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 2), t376);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 3), t377);
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t385 + 4), ((uint8_t)1ULL));
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 8), t378);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 12), t379);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 16), t383);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 20), ((uint32_t)0ULL));
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 24), ((uint32_t)0ULL));
                                                                                                GM_ST(int64_t, ((uint8_t *)&t385 + 32), ((int64_t)0LL));
                                                                                                uint32_t t386 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t374, &t385);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_ll326;
                                                                                                }
                                                                                                gm_l38 = t386;
                                                                                            }
                                                                                            goto gm_lb46;
                                                                                        }
gm_lb47:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 129, 17);
                                                                                    }
gm_lb46:;
                                                                                }
gm_lb45:;
                                                                                uint64_t t387 = gm_l40;
                                                                                uint64_t t388 = (uint64_t)((uint64_t)t387 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l40 = t388;
                                                                            }
                                                                        }
                                                                        goto gm_ls389;
gm_ll326:;
                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                        gm_unw.kind = GM_NONE; goto gm_lb43; }
                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                        gm_unw.kind = GM_NONE; goto gm_lb45; }
                                                                        }
                                                                        goto gm_ll308;
gm_ls389:;
gm_lb43:;
                                                                        void * t390 = gm_l0;
                                                                        void * t391 = (void *)(((uint8_t *)t390) + 232);
                                                                        uint32_t t392 = gm_l36;
                                                                        uint32_t t393 = gm_l38;
                                                                        gm_b0_1 t394 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t391, t392, t393);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll308;
                                                                        }
                                                                        goto gm_lb41;
                                                                    }
gm_lb42:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 125, 13);
                                                                }
gm_lb41:;
                                                            }
gm_lb40:;
                                                            uint64_t t395 = gm_l35;
                                                            uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l35 = t396;
                                                        }
                                                    }
                                                    goto gm_ls397;
gm_ll308:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb38; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb40; }
                                                    }
                                                    goto gm_ll166;
gm_ls397:;
gm_lb38:;
                                                }
                                            } else {
                                                uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                uint8_t t399 = (!(t398 == ((uint64_t)1ULL)));
                                                if (t399) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                            }
                                        }
                                        {
                                            void * t400 = (void *)(((uint8_t *)&F.l5) + 40);
                                            uint32_t t401 = gm_l19;
                                            uint32_t t402 = gm_l24;
                                            gm_b0_1 t403 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t400, t401, t402);
                                            if (gm_unw.kind) {
                                                goto gm_ll166;
                                            }
                                            void * t404 = gm_l4;
                                            void * t405 = GM_LD(void *, (((uint8_t *)t404) + 88));
                                            uint64_t t406 = GM_LD(uint64_t, ((((uint8_t *)t404) + 88) + 8));
                                            uint32_t t407 = gm_l19;
                                            if ((uintptr_t)t407 >= (uintptr_t)(t406)) gm_trap_index((uintptr_t)t407, t406, gm_srcegq43u5q468e, 142, 15);
                                            gm_b16_8 t408 = GM_LD(gm_b16_8, (((uint8_t *)t405) + (uintptr_t)t407 * 88));
                                            gm_l45 = t408;
                                            void * t409 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t x414 = t411;
                                            uint64_t r412 = (uint64_t)(x414 - ((uint64_t)1ULL)); bool o413 = r412 > x414;
                                            if (o413) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 143, 23);
                                            uint64_t t415 = r412;
                                            uint64_t t416 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t417 = (uintptr_t)t415;
                                            if (t416 > t417 || t417 > (uintptr_t)t410) gm_trap_slice(t416, t417, t410, gm_srcegq43u5q468e, 143, 18);
                                            uint64_t t418 = ((uintptr_t)t415) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t419;
                                            GM_ST(void *, (uint8_t *)&t419, (void *)(((uint8_t *)t409 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t419 + 8, (uintptr_t)(t418));
                                            gm_l46 = t419;
                                            gm_l47 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t421 = gm_l47;
                                                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                    uint8_t t423 = (t421 < t422);
                                                    if (!t423) {
                                                        goto gm_lb48;
                                                    }
                                                    {
                                                        void * t424 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                                        uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                        uint64_t t426 = gm_l47;
                                                        {
                                                            {
                                                                uint32_t t427 = GM_LD(uint32_t, (((uint8_t *)t424) + (uintptr_t)t426 * 4));
                                                                gm_l48 = t427;
                                                                void * t428 = gm_l4;
                                                                void * t429 = GM_LD(void *, (((uint8_t *)t428) + 8));
                                                                uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)t428) + 8) + 8));
                                                                uint32_t t431 = gm_l48;
                                                                if ((uintptr_t)t431 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t431, t430, gm_srcegq43u5q468e, 144, 19);
                                                                void * t432 = (void *)(((uint8_t *)t429) + (uintptr_t)t431 * 40);
                                                                gm_l49 = t432;
                                                                void * t433 = gm_l49;
                                                                gm_t9qkh0rsooc8d t434 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t433));
                                                                gm_t9qkh0rsooc8d t435;
                                                                GM_ST(uint8_t, ((uint8_t *)&t435 + 0), ((uint8_t)7ULL));
                                                                gm_t9qkh0rsooc8d t436;
                                                                GM_ST(uint8_t, ((uint8_t *)&t436 + 0), ((uint8_t)71ULL));
                                                                gm_t0am46iohlpol t437;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t437 + 0), t435);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t437 + 1), t436);
                                                                uint8_t t438 = 0;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t437) + 0, ((uint8_t *)&t434))) t438 = 1;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t437) + 1, ((uint8_t *)&t434))) t438 = 1;
                                                                uint8_t t439 = (uint8_t)(t438);
                                                                if (t439) {
                                                                    goto gm_lb50;
                                                                }
                                                                void * t440 = gm_l0;
                                                                uint32_t t441 = gm_l48;
                                                                uint8_t t442 = gm_f_settles_80egp13(t440, t441);
                                                                if (t442) {
                                                                    void * t443 = gm_l0;
                                                                    void * t444 = (void *)(((uint8_t *)t443) + 64);
                                                                    uint32_t t445 = gm_l48;
                                                                    gm_b0_1 t446 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t444, t445);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                    void * t447 = gm_l0;
                                                                    void * t448 = (void *)(((uint8_t *)t447) + 104);
                                                                    uint32_t t449 = gm_l48;
                                                                    gm_b0_1 t450 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t448, t449, ((uint32_t)4294967295ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                    goto gm_lb50;
                                                                }
                                                                void * t451 = gm_l0;
                                                                uint32_t t452 = gm_l48;
                                                                gm_b0_1 t453 = gm_f_note_straight_iopmt00_s8bq5vr((void *)NULL, cx, NULL, t451, t452);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll420;
                                                                }
                                                                void * t454 = gm_l0;
                                                                void * t455 = (void *)(((uint8_t *)t454) + 24);
                                                                uint32_t t456 = gm_l48;
                                                                gm_b0_1 t457 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t455, t456);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll420;
                                                                }
                                                                uint32_t t458 = gm_l24;
                                                                uint8_t t459 = (!(t458 == ((uint32_t)4294967295ULL)));
                                                                if (t459) {
                                                                    void * t460 = gm_l0;
                                                                    void * t461 = (void *)(((uint8_t *)t460) + 296);
                                                                    uint32_t t462 = gm_l48;
                                                                    uint32_t t463 = gm_l24;
                                                                    gm_b0_1 t464 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t461, t462, t463);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                }
                                                                void * t465 = gm_l0;
                                                                uint64_t t466 = GM_LD(uint64_t, ((((uint8_t *)t465) + 424) + 8));
                                                                uint8_t t467 = (t466 > ((uint64_t)0ULL));
                                                                if (t467) {
                                                                    void * t468 = gm_l0;
                                                                    void * t469 = (void *)(((uint8_t *)t468) + 360);
                                                                    uint32_t t470 = gm_l48;
                                                                    gm_b0_1 t471 = gm_f_put_v6g5pup_s8bq5vr((void *)NULL, cx, NULL, t469, t470, ((uint8_t)1));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                }
                                                                goto gm_lb51;
                                                            }
gm_lb52:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 143, 9);
                                                        }
gm_lb51:;
                                                    }
gm_lb50:;
                                                    uint64_t t472 = gm_l47;
                                                    uint64_t t473 = (uint64_t)((uint64_t)t472 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l47 = t473;
                                                }
                                            }
                                            goto gm_ls474;
gm_ll420:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb48; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb50; }
                                            }
                                            goto gm_ll166;
gm_ls474:;
gm_lb48:;
                                        }
                                        {
                                            void * t475 = gm_l0;
                                            void * t476 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t x481 = t478;
                                            uint64_t r479 = (uint64_t)(x481 - ((uint64_t)1ULL)); bool o480 = r479 > x481;
                                            if (o480) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 156, 24);
                                            uint64_t t482 = r479;
                                            if ((uintptr_t)t482 >= (uintptr_t)(t477)) gm_trap_index((uintptr_t)t482, t477, gm_srcegq43u5q468e, 156, 21);
                                            uint32_t t483 = GM_LD(uint32_t, (((uint8_t *)t476) + (uintptr_t)t482 * 4));
                                            gm_f_view_ur5of0j((void *)&F.l50, t475, t483);
                                            {
                                                {
                                                    uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)72ULL));
                                                    if (!t485) {
                                                        goto gm_lb54;
                                                    }
                                                    uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    void * t487 = gm_l0;
                                                    uint32_t t488 = GM_LD(uint32_t, (((uint8_t *)t487) + 8));
                                                    uint8_t t489 = ((t486 == t488));
                                                    if (t489) {
                                                        uint32_t t490 = gm_l19;
                                                        void * t491 = gm_l0;
                                                        uint32_t t492 = GM_LD(uint32_t, (((uint8_t *)t491) + 12));
                                                        uint8_t t493 = (!(t490 == t492));
                                                        if (t493) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    } else {
                                                        gm_closure t494 = gm_l10;
                                                        uint32_t t495 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                        gm_closure t496 = t494;
                                                        gm_node *ccx497 = t496.cx;
                                                        void * t498 = t496.code;
                                                        uint8_t t499;
                                                        if (GM_PTR_TAGGED(t498)) {
                                                            t499 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t498))(t495);
                                                        } else {
                                                            t499 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t498)(t496.env, ccx497, NULL, t495);
                                                        }
                                                        if (gm_unw.kind) {
                                                            goto gm_ll166;
                                                        }
                                                        uint8_t t500 = (uint8_t)!t499;
                                                        if (t500) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    }
                                                    goto gm_lb53;
                                                }
gm_lb54:;
                                                {
                                                    {
                                                        {
                                                            uint8_t t501 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t502 = (uint8_t)(t501 == ((uint8_t)73ULL));
                                                            if (!t502) {
                                                                goto gm_lb57;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb57:;
                                                        {
                                                            uint8_t t503 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t504 = (uint8_t)(t503 == ((uint8_t)74ULL));
                                                            if (!t504) {
                                                                goto gm_lb58;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb58:;
                                                        {
                                                            uint8_t t505 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t506 = (uint8_t)(t505 == ((uint8_t)75ULL));
                                                            if (!t506) {
                                                                goto gm_lb59;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb59:;
                                                        goto gm_lb55;
                                                    }
gm_lb56:;
                                                    uint32_t t507 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    uint32_t t508 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                    uint8_t t509 = ((t507 == t508));
                                                    if (t509) {
                                                        gm_l67 = ((uint8_t)1);
                                                    } else {
                                                        uint32_t t510 = gm_l19;
                                                        void * t511 = gm_l0;
                                                        uint32_t t512 = GM_LD(uint32_t, (((uint8_t *)t511) + 12));
                                                        uint8_t t513 = ((t510 == t512));
                                                        gm_l67 = t513;
                                                    }
                                                    uint8_t t514 = gm_l67;
                                                    if (t514) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t516 = (uint8_t)(t515 == ((uint8_t)73ULL));
                                                            if (!t516) {
                                                                goto gm_lb61;
                                                            }
                                                            void * t517 = gm_l4;
                                                            uint32_t t518 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint8_t t519 = gm_f_is_bool_val_svuae7k(t517, t518, ((uint32_t)0ULL));
                                                            if (t519) {
                                                                uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                                gm_l68 = t520;
                                                            } else {
                                                                void * t521 = gm_l0;
                                                                gm_t9qkh0rsooc8d t522 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                gm_t9qkh0rsooc8d t523 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                uint32_t t524 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                                gm_t9qkh0rsooc8d t525;
                                                                GM_ST(uint8_t, ((uint8_t *)&t525 + 0), ((uint8_t)35ULL));
                                                                gm_t9qkh0rsooc8d t526;
                                                                GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)1ULL));
                                                                gm_tv02ib90236ti t527;
                                                                GM_ST(uint8_t, (uint8_t *)&t527 + 5, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t527 + 6, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t527 + 28, 0);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 0), t525);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 1), t522);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 2), t523);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 3), t526);
                                                                GM_ST(uint8_t, ((uint8_t *)&t527 + 4), ((uint8_t)1ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 8), t524);
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 12), ((uint32_t)4294967295ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 16), ((uint32_t)4294967295ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 20), ((uint32_t)0ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 24), ((uint32_t)0ULL));
                                                                GM_ST(int64_t, ((uint8_t *)&t527 + 32), ((int64_t)0LL));
                                                                uint32_t t528 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t521, &t527);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                gm_l68 = t528;
                                                            }
                                                            uint32_t t529 = gm_l68;
                                                            gm_l51 = t529;
                                                            goto gm_lb60;
                                                        }
gm_lb61:;
                                                        {
                                                            uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t531 = (uint8_t)(t530 == ((uint8_t)74ULL));
                                                            if (!t531) {
                                                                goto gm_lb62;
                                                            }
                                                            void * t532 = gm_l0;
                                                            gm_t9qkh0rsooc8d t533 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                            gm_t9qkh0rsooc8d t534 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                            gm_t9qkh0rsooc8d t535 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 3));
                                                            uint32_t t536 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint32_t t537 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 12));
                                                            int64_t t538 = GM_LD(int64_t, (((uint8_t *)&F.l50) + 32));
                                                            gm_t9qkh0rsooc8d t539;
                                                            GM_ST(uint8_t, ((uint8_t *)&t539 + 0), ((uint8_t)35ULL));
                                                            gm_tv02ib90236ti t540;
                                                            GM_ST(uint8_t, (uint8_t *)&t540 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t540 + 6, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t540 + 28, 0);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 0), t539);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 1), t533);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 2), t534);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 3), t535);
                                                            GM_ST(uint8_t, ((uint8_t *)&t540 + 4), ((uint8_t)1ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 8), t536);
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 12), t537);
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 16), ((uint32_t)4294967295ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 20), ((uint32_t)0ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 24), ((uint32_t)0ULL));
                                                            GM_ST(int64_t, ((uint8_t *)&t540 + 32), t538);
                                                            uint32_t t541 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t532, &t540);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            gm_l51 = t541;
                                                            goto gm_lb60;
                                                        }
gm_lb62:;
                                                        {
                                                            void * t542 = gm_l0;
                                                            gm_t9qkh0rsooc8d t543 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 1));
                                                            gm_t9qkh0rsooc8d t544 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                            gm_t9qkh0rsooc8d t545 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 3));
                                                            uint32_t t546 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint32_t t547 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 12));
                                                            gm_t9qkh0rsooc8d t548;
                                                            GM_ST(uint8_t, ((uint8_t *)&t548 + 0), ((uint8_t)36ULL));
                                                            gm_tv02ib90236ti t549;
                                                            GM_ST(uint8_t, (uint8_t *)&t549 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t549 + 6, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t549 + 28, 0);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 0), t548);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 1), t543);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 2), t544);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 3), t545);
                                                            GM_ST(uint8_t, ((uint8_t *)&t549 + 4), ((uint8_t)1ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 8), t546);
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 12), t547);
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 16), ((uint32_t)4294967295ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 20), ((uint32_t)0ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 24), ((uint32_t)0ULL));
                                                            GM_ST(int64_t, ((uint8_t *)&t549 + 32), ((int64_t)0LL));
                                                            uint32_t t550 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t542, &t549);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            gm_l51 = t550;
                                                            goto gm_lb60;
                                                        }
gm_lb63:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 165, 22);
                                                    }
gm_lb60:;
                                                    void * t551 = (void *)(((uint8_t *)&F.l5) + 104);
                                                    uint32_t t552 = gm_l19;
                                                    uint32_t t553 = gm_l51;
                                                    gm_b0_1 t554 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t551, t552, t553);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_closure t555 = gm_l10;
                                                    uint32_t t556 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    gm_closure t557 = t555;
                                                    gm_node *ccx558 = t557.cx;
                                                    void * t559 = t557.code;
                                                    uint8_t t560;
                                                    if (GM_PTR_TAGGED(t559)) {
                                                        t560 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t559))(t556);
                                                    } else {
                                                        t560 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t559)(t557.env, ccx558, NULL, t556);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l52 = t560;
                                                    gm_closure t561 = gm_l10;
                                                    uint32_t t562 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                    gm_closure t563 = t561;
                                                    gm_node *ccx564 = t563.cx;
                                                    void * t565 = t563.code;
                                                    uint8_t t566;
                                                    if (GM_PTR_TAGGED(t565)) {
                                                        t566 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t565))(t562);
                                                    } else {
                                                        t566 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t565)(t563.env, ccx564, NULL, t562);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l53 = t566;
                                                    uint8_t t567 = gm_l52;
                                                    uint8_t t568 = gm_l53;
                                                    uint8_t t569 = ((t567 == t568));
                                                    if (t569) {
                                                        uint8_t t570 = gm_l52;
                                                        uint8_t t571 = (uint8_t)!t570;
                                                        if (t571) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                        goto gm_lb18;
                                                    }
                                                    uint8_t t572 = gm_l52;
                                                    if (t572) {
                                                        void * t573 = gm_l0;
                                                        uint32_t t574 = gm_l51;
                                                        uint32_t t575 = gm_f_negated_l0fc37b_s8bq5vr((void *)NULL, cx, NULL, t573, t574);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll166;
                                                        }
                                                        gm_l69 = t575;
                                                    } else {
                                                        uint32_t t576 = gm_l51;
                                                        gm_l69 = t576;
                                                    }
                                                    uint32_t t577 = gm_l69;
                                                    gm_l51 = t577;
                                                    uint8_t t578 = gm_l52;
                                                    if (t578) {
                                                        uint32_t t579 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                        gm_l54 = t579;
                                                    } else {
                                                        uint32_t t580 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                        gm_l54 = t580;
                                                    }
                                                    {
                                                        {
                                                            uint32_t t581 = gm_l24;
                                                            uint8_t t582 = ((t581 == ((uint32_t)4294967295ULL)));
                                                            if (!t582) {
                                                                goto gm_lb65;
                                                            }
                                                            void * t583 = gm_l0;
                                                            uint32_t t584 = gm_l51;
                                                            uint8_t t585 = gm_f_is_bound_d4iemip_s8bq5vr((void *)NULL, cx, NULL, t583, t584);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            if (!t585) {
                                                                goto gm_lb65;
                                                            }
                                                            goto gm_lb18;
                                                        }
gm_lb65:;
                                                    }
gm_lb64:;
                                                    void * t586 = gm_l0;
                                                    uint32_t t587 = gm_l24;
                                                    uint32_t t588 = gm_l51;
                                                    uint32_t t589 = gm_f_both_hold_0f1ucu0_s8bq5vr((void *)NULL, cx, NULL, t586, t587, t588);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l51 = t589;
                                                    {
                                                        {
                                                            void * t590 = gm_l1;
                                                            gm_b16_8 t591 = GM_LD(gm_b16_8, (((uint8_t *)t590) + 8));
                                                            gm_b16_8 t592 = GM_LD(gm_b16_8, ((uint8_t *)&t591));
                                                            uint32_t t593 = gm_l54;
                                                            gm_tf5srh4mp4b3i t594 = gm_f_index_of_41b084m(t592, t593);
                                                            gm_l71 = t594;
                                                            {
                                                                {
                                                                    uint8_t t595 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
                                                                    if (t595) {
                                                                        goto gm_lb69;
                                                                    }
                                                                    gm_l70 = ((uint8_t)1);
                                                                    goto gm_lb68;
                                                                }
gm_lb69:;
                                                                {
                                                                    gm_l70 = ((uint8_t)0);
                                                                    goto gm_lb68;
                                                                }
gm_lb70:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 182, 27);
                                                            }
gm_lb68:;
                                                            uint8_t t596 = gm_l70;
                                                            if (!t596) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t597 = gm_l4;
                                                            uint32_t t598 = gm_l54;
                                                            void * t599 = gm_f_terminator_vfgmu2g(t597, t598);
                                                            gm_t9qkh0rsooc8d t600 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t599));
                                                            gm_t9qkh0rsooc8d t601;
                                                            GM_ST(uint8_t, ((uint8_t *)&t601 + 0), ((uint8_t)79ULL));
                                                            gm_t9qkh0rsooc8d t602;
                                                            GM_ST(uint8_t, ((uint8_t *)&t602 + 0), ((uint8_t)80ULL));
                                                            gm_t0am46iohlpol t603;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t603 + 0), t601);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t603 + 1), t602);
                                                            uint8_t t604 = 0;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t603) + 0, ((uint8_t *)&t600))) t604 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t603) + 1, ((uint8_t *)&t600))) t604 = 1;
                                                            uint8_t t605 = (uint8_t)(!t604);
                                                            if (!t605) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t606 = gm_l0;
                                                            void * t607 = (void *)(((uint8_t *)t606) + 424);
                                                            gm_l55 = t607;
                                                            goto gm_lb66;
                                                        }
gm_lb67:;
                                                        void * t608 = gm_l0;
                                                        void * t609 = (void *)(((uint8_t *)t608) + 464);
                                                        gm_l55 = t609;
                                                    }
gm_lb66:;
                                                    void * t610 = gm_l55;
                                                    uint32_t t611 = gm_l51;
                                                    gm_b0_1 t612 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t610, t611);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    goto gm_lb53;
                                                }
gm_lb55:;
                                                {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
gm_lb71:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 157, 9);
                                            }
gm_lb53:;
                                        }
                                        {
                                            goto gm_lb19;
                                        }
                                    }
gm_lb20:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 105, 5);
                                }
                            }
gm_lb19:;
                        }
                    }
gm_lb18:;
                }
                {
                    uint64_t t613 = gm_l18;
                    uint64_t t614 = (uint64_t)((uint64_t)t613 + (uint64_t)((uint64_t)1ULL));
                    gm_l18 = t614;
                }
            }
        }
        goto gm_ls615;
gm_ll166:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls615:;
gm_lb16:;
    }
    {
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_flatten_6jvbt03_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3) {
    struct gm_fr_flatten_6jvbt03 F;
    void * gm_l0; /* z */
    void * gm_l1; /* l */
    uint32_t gm_l3; /* first */
    void * gm_l4; /* f */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* b */
    gm_closure gm_l10; /* hot */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* b */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* v */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* b */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* p */
    uint32_t gm_l24; /* cond */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint32_t gm_l28; /* p */
    uint32_t gm_l29; /* w */
    uint32_t gm_l30; /* d */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* w */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* v */
    uint32_t gm_l38; /* x */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* k */
    uint32_t gm_l42; /* p */
    uint32_t gm_l43; /* a */
    uint32_t gm_l44; /* y */
    gm_b16_8 gm_l45; /* xs */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint32_t gm_l48; /* v */
    void * gm_l49; /* i */
    uint32_t gm_l51; /* c */
    uint8_t gm_l52; /* x */
    uint8_t gm_l53; /* y */
    uint32_t gm_l54; /* to */
    void * gm_l55; /* out */
    GM_STACK_CHECK(&F, 4032u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    gm_t9805qtonbsag gm_l60;
    gm_t9805qtonbsag gm_l61;
    uint32_t gm_l62;
    uint8_t gm_l63;
    gm_tn68el8d14vku gm_l64;
    gm_tf5srh4mp4b3i gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint32_t gm_l68;
    uint32_t gm_l69;
    uint8_t gm_l70;
    gm_tf5srh4mp4b3i gm_l71;
    {
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, ((uint8_t *)t73));
        gm_l4 = t74;
        gm_trqfvmjtt4sij t75;
        gm_f_list_go2qg0b_sso7d0d((void *)&t75, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t76;
        gm_f_hash_map_8lre197_sso7d0d((void *)&t76, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t77;
        gm_f_hash_map_8lre197_sso7d0d((void *)&t77, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9j1of8uoqp74 t78;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t78 + 0), t75);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t78 + 40), t76);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t78 + 104), t77);
        F.l5 = t78;
        gm_l6 = ((uint64_t)0ULL);
        void * t79 = gm_l1;
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)t79) + 8));
        gm_l7 = t80;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t82 = gm_l8;
                uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t84 = (t82 < t83);
                if (!t84) {
                    goto gm_lb1;
                }
                {
                    void * t85 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t87 = gm_l8;
                    {
                        {
                            uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)t85) + (uintptr_t)t87 * 4));
                            gm_l9 = t88;
                            void * t89 = gm_l4;
                            void * t90 = GM_LD(void *, (((uint8_t *)t89) + 88));
                            uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 88) + 8));
                            uint32_t t92 = gm_l9;
                            if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcegq43u5q468e, 96, 12);
                            uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t90) + (uintptr_t)t92 * 88) + 80));
                            if (t93) {
                                gm_l56 = ((uint8_t)1);
                            } else {
                                uint32_t t94 = gm_l9;
                                void * t95 = gm_l0;
                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t95) + 8));
                                uint8_t t97 = ((t94 == t96));
                                gm_l56 = t97;
                            }
                            uint8_t t98 = gm_l56;
                            if (t98) {
                                goto gm_lb3;
                            }
                            void * t99 = (void *)((uint8_t *)&F.l5);
                            uint32_t t100 = gm_l9;
                            gm_b0_1 t101 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t99, t100);
                            if (gm_unw.kind) {
                                goto gm_ll81;
                            }
                            uint64_t t102 = gm_l6;
                            void * t103 = gm_l4;
                            void * t104 = GM_LD(void *, (((uint8_t *)t103) + 88));
                            uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t103) + 88) + 8));
                            uint32_t t106 = gm_l9;
                            if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcegq43u5q468e, 98, 14);
                            uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)t104) + (uintptr_t)t106 * 88) + 8));
                            uint64_t r108; bool o109 = __builtin_add_overflow(t102, t107, &r108);
                            if (o109) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 98, 9);
                            uint64_t t110 = r108;
                            gm_l6 = t110;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 95, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t111 = gm_l8;
                uint64_t t112 = (uint64_t)((uint64_t)t111 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t112;
            }
        }
        goto gm_ls113;
gm_ll81:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls113:;
gm_lb1:;
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)0ULL)));
        if (t115) {
            gm_l58 = ((uint8_t)1);
        } else {
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
            uint8_t t117 = (t116 > ((uint64_t)16ULL));
            gm_l58 = t117;
        }
    }
    {
        uint8_t t118 = gm_l58;
        if (t118) {
            gm_l57 = ((uint8_t)1);
        } else {
            uint64_t t119 = gm_l6;
            uint64_t r120; bool o121 = __builtin_mul_overflow(((uint64_t)60ULL), ((uint64_t)3ULL), &r120);
            if (o121) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 100, 61);
            uint64_t t122 = r120;
            uint8_t t123 = (t119 > t122);
            gm_l57 = t123;
        }
        uint8_t t124 = gm_l57;
        if (t124) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_closure t126 = ((gm_closure){(void *)gm_f_fn_4igrkui, (void *)&F.h, cx});
        gm_f_sort_by_egbtonb(t125, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t127 = GM_LD(void *, ((uint8_t *)&F.l5));
        uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t128, gm_srcegq43u5q468e, 102, 8);
        uint32_t t129 = GM_LD(uint32_t, (((uint8_t *)t127) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t t130 = gm_l3;
        uint8_t t131 = (!(t129 == t130));
        if (t131) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_closure t132 = ((gm_closure){(void *)gm_f_hot_rkdr4ka, (void *)&F.h, cx});
        gm_l10 = t132;
        gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l11 = t133;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t135 = gm_l12;
                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t137 = (t135 < t136);
                if (!t137) {
                    goto gm_lb6;
                }
                {
                    void * t138 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t140 = gm_l12;
                    {
                        {
                            uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)t138) + (uintptr_t)t140 * 4));
                            gm_l13 = t141;
                            void * t142 = gm_l4;
                            void * t143 = GM_LD(void *, (((uint8_t *)t142) + 88));
                            uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t142) + 88) + 8));
                            uint32_t t145 = gm_l13;
                            if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_srcegq43u5q468e, 104, 34);
                            gm_b16_8 t146 = GM_LD(gm_b16_8, (((uint8_t *)t143) + (uintptr_t)t145 * 88));
                            gm_l14 = t146;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t148 = gm_l15;
                                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t150 = (t148 < t149);
                                    if (!t150) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t153 = gm_l15;
                                        {
                                            {
                                                uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)t151) + (uintptr_t)t153 * 4));
                                                gm_l16 = t154;
                                                void * t155 = gm_l0;
                                                void * t156 = (void *)(((uint8_t *)t155) + 168);
                                                uint32_t t157 = gm_l16;
                                                gm_b0_1 t158 = gm_f_put_v6g5pup_sso7d0d((void *)NULL, cx, NULL, t156, t157, ((uint8_t)1));
                                                if (gm_unw.kind) {
                                                    goto gm_ll147;
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 104, 25);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t159 = gm_l15;
                                    uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t160;
                                }
                            }
                            goto gm_ls161;
gm_ll147:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll134;
gm_ls161:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 104, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t162 = gm_l12;
                uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t163;
            }
        }
        goto gm_ls164;
gm_ll134:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls164:;
gm_lb6:;
    }
    {
        gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l17 = t165;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t167 = gm_l18;
                    uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t169 = (t167 < t168);
                    if (!t169) {
                        goto gm_lb16;
                    }
                    {
                        {
                            void * t170 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t172 = gm_l18;
                            {
                                {
                                    {
                                        {
                                            uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                            gm_l19 = t173;
                                            gm_trqfvmjtt4sij t174;
                                            gm_f_list_go2qg0b_sso7d0d((void *)&t174, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll166;
                                            }
                                            F.l20 = t174;
                                            void * t175 = gm_l4;
                                            void * t176 = GM_LD(void *, (((uint8_t *)t175) + 88));
                                            uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 88) + 8));
                                            uint32_t t178 = gm_l19;
                                            if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_srcegq43u5q468e, 108, 18);
                                            gm_b16_8 t179 = GM_LD(gm_b16_8, ((((uint8_t *)t176) + (uintptr_t)t178 * 88) + 40));
                                            gm_l21 = t179;
                                            gm_l22 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t181 = gm_l22;
                                                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                    uint8_t t183 = (t181 < t182);
                                                    if (!t183) {
                                                        goto gm_lb21;
                                                    }
                                                    {
                                                        void * t184 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                        uint64_t t186 = gm_l22;
                                                        {
                                                            {
                                                                uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)t184) + (uintptr_t)t186 * 4));
                                                                gm_l23 = t187;
                                                                uint32_t t188 = gm_l23;
                                                                void * t189 = gm_l0;
                                                                uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t189) + 8));
                                                                uint8_t t191 = ((t188 == t190));
                                                                if (t191) {
                                                                    gm_l59 = ((uint8_t)1);
                                                                } else {
                                                                    gm_closure t192 = gm_l10;
                                                                    uint32_t t193 = gm_l23;
                                                                    gm_closure t194 = t192;
                                                                    gm_node *ccx195 = t194.cx;
                                                                    void * t196 = t194.code;
                                                                    uint8_t t197;
                                                                    if (GM_PTR_TAGGED(t196)) {
                                                                        t197 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t196))(t193);
                                                                    } else {
                                                                        t197 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t196)(t194.env, ccx195, NULL, t193);
                                                                    }
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll180;
                                                                    }
                                                                    gm_l59 = t197;
                                                                }
                                                                uint8_t t198 = gm_l59;
                                                                if (t198) {
                                                                    void * t199 = (void *)((uint8_t *)&F.l20);
                                                                    uint32_t t200 = gm_l23;
                                                                    gm_b0_1 t201 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t199, t200);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll180;
                                                                    }
                                                                } else {
                                                                    void * t202 = gm_l4;
                                                                    void * t203 = GM_LD(void *, (((uint8_t *)t202) + 88));
                                                                    uint64_t t204 = GM_LD(uint64_t, ((((uint8_t *)t202) + 88) + 8));
                                                                    uint32_t t205 = gm_l23;
                                                                    if ((uintptr_t)t205 >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)t205, t204, gm_srcegq43u5q468e, 108, 92);
                                                                    uint8_t t206 = GM_LD(uint8_t, ((((uint8_t *)t203) + (uintptr_t)t205 * 88) + 80));
                                                                    uint8_t t207 = (uint8_t)!t206;
                                                                    if (t207) {
                                                                        F.ret = ((uint8_t)0);
                                                                        goto gm_fret;
                                                                    }
                                                                }
                                                                goto gm_lb24;
                                                            }
gm_lb25:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 108, 9);
                                                        }
gm_lb24:;
                                                    }
gm_lb23:;
                                                    uint64_t t208 = gm_l22;
                                                    uint64_t t209 = (uint64_t)((uint64_t)t208 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l22 = t209;
                                                }
                                            }
                                            goto gm_ls210;
gm_ll180:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            }
                                            goto gm_ll166;
gm_ls210:;
gm_lb21:;
                                            gm_l24 = ((uint32_t)4294967295ULL);
                                            uint32_t t211 = gm_l19;
                                            uint32_t t212 = gm_l3;
                                            uint8_t t213 = (!(t211 == t212));
                                            if (t213) {
                                                {
                                                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                    uint8_t t215 = ((t214 == ((uint64_t)0ULL)));
                                                    if (t215) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    gm_trqfvmjtt4sij t216;
                                                    gm_f_list_go2qg0b_sso7d0d((void *)&t216, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    F.l25 = t216;
                                                    gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                    gm_l26 = t217;
                                                    gm_l27 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t219 = gm_l27;
                                                            uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                            uint8_t t221 = (t219 < t220);
                                                            if (!t221) {
                                                                goto gm_lb26;
                                                            }
                                                            {
                                                                void * t222 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                                uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                                uint64_t t224 = gm_l27;
                                                                {
                                                                    {
                                                                        uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t222) + (uintptr_t)t224 * 4));
                                                                        gm_l28 = t225;
                                                                        void * t226 = (void *)((uint8_t *)&F.l5);
                                                                        void * t227 = gm_l0;
                                                                        uint32_t t228 = gm_l28;
                                                                        uint32_t t229 = gm_l19;
                                                                        gm_t9805qtonbsag t230 = gm_f_way_in7tp2t_sso7d0d((void *)NULL, cx, NULL, t226, t227, t228, t229);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll218;
                                                                        }
                                                                        gm_l60 = t230;
                                                                        uint8_t t231 = (uint8_t)((((uint8_t *)&gm_l60))[4] != 0);
                                                                        if (t231) {
                                                                            uint32_t t232 = GM_LD(uint32_t, ((uint8_t *)&gm_l60));
                                                                            gm_l29 = t232;
                                                                        } else {
                                                                            F.ret = ((uint8_t)0);
                                                                            goto gm_fret;
                                                                        }
                                                                        void * t233 = (void *)((uint8_t *)&F.l25);
                                                                        uint32_t t234 = gm_l29;
                                                                        gm_b0_1 t235 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t233, t234);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll218;
                                                                        }
                                                                        goto gm_lb29;
                                                                    }
gm_lb30:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 113, 13);
                                                                }
gm_lb29:;
                                                            }
gm_lb28:;
                                                            uint64_t t236 = gm_l27;
                                                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l27 = t237;
                                                        }
                                                    }
                                                    goto gm_ls238;
gm_ll218:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb26; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb28; }
                                                    }
                                                    goto gm_ll166;
gm_ls238:;
gm_lb26:;
                                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                    uint8_t t240 = ((t239 == ((uint64_t)1ULL)));
                                                    if (t240) {
                                                        void * t241 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t242)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t242, gm_srcegq43u5q468e, 117, 39);
                                                        uint32_t t243 = GM_LD(uint32_t, (((uint8_t *)t241) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                        gm_l24 = t243;
                                                    } else {
                                                        void * t244 = F.l2;
                                                        void * t245 = GM_LD(void *, (((uint8_t *)t244) + 56));
                                                        uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t244) + 56) + 8));
                                                        uint32_t t247 = gm_l19;
                                                        if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcegq43u5q468e, 119, 22);
                                                        uint32_t t248 = GM_LD(uint32_t, (((uint8_t *)t245) + (uintptr_t)t247 * 4));
                                                        gm_l30 = t248;
                                                        {
                                                            {
                                                                gm_closure t249 = gm_l10;
                                                                uint32_t t250 = gm_l30;
                                                                gm_closure t251 = t249;
                                                                gm_node *ccx252 = t251.cx;
                                                                void * t253 = t251.code;
                                                                uint8_t t254;
                                                                if (GM_PTR_TAGGED(t253)) {
                                                                    t254 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t253))(t250);
                                                                } else {
                                                                    t254 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t253)(t251.env, ccx252, NULL, t250);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                if (!t254) {
                                                                    goto gm_lb32;
                                                                }
                                                                void * t255 = (void *)((uint8_t *)&F.l5);
                                                                void * t256 = gm_l4;
                                                                uint32_t t257 = gm_l30;
                                                                uint32_t t258 = gm_l19;
                                                                void * t259 = gm_l0;
                                                                uint32_t t260 = GM_LD(uint32_t, (((uint8_t *)t259) + 12));
                                                                uint8_t t261 = gm_f_avoids_mpt25fc_sso7d0d((void *)NULL, cx, NULL, t255, t256, t257, t258, t260);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                uint8_t t262 = (uint8_t)!t261;
                                                                if (!t262) {
                                                                    goto gm_lb32;
                                                                }
                                                                void * t263 = (void *)(((uint8_t *)&F.l5) + 40);
                                                                uint32_t t264 = gm_l30;
                                                                gm_t9805qtonbsag t265 = gm_f_get_q3uemcr(t263, t264);
                                                                gm_l61 = t265;
                                                                uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l61))[4] != 0);
                                                                if (!t266) gm_trap("unwrap of null", gm_srcegq43u5q468e, 120, 71);
                                                                uint32_t t267 = GM_LD(uint32_t, ((uint8_t *)&gm_l61));
                                                                gm_l24 = t267;
                                                                goto gm_lb31;
                                                            }
gm_lb32:;
                                                            void * t268 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t269)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t269, gm_srcegq43u5q468e, 121, 28);
                                                            uint32_t t270 = GM_LD(uint32_t, (((uint8_t *)t268) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                            gm_l24 = t270;
                                                            void * t271 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                            uint64_t t273 = (uintptr_t)((uint64_t)1ULL);
                                                            uint64_t t274 = (uintptr_t)t272;
                                                            if (t273 > t274 || t274 > (uintptr_t)t272) gm_trap_slice(t273, t274, t272, gm_srcegq43u5q468e, 122, 30);
                                                            uint64_t t275 = ((uintptr_t)t272) - (uintptr_t)((uint64_t)1ULL);
                                                            gm_b16_8 t276;
                                                            GM_ST(void *, (uint8_t *)&t276, (void *)(((uint8_t *)t271 + (uintptr_t)((uint64_t)1ULL) * 4)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(t275));
                                                            gm_l31 = t276;
                                                            gm_l32 = ((uint64_t)0ULL);
                                                            {
                                                                for (;;) {
                                                                    uint64_t t278 = gm_l32;
                                                                    uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                    uint8_t t280 = (t278 < t279);
                                                                    if (!t280) {
                                                                        goto gm_lb33;
                                                                    }
                                                                    {
                                                                        void * t281 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                                        uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                        uint64_t t283 = gm_l32;
                                                                        {
                                                                            {
                                                                                uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)t281) + (uintptr_t)t283 * 4));
                                                                                gm_l33 = t284;
                                                                                uint32_t t285 = gm_l24;
                                                                                uint8_t t286 = ((t285 == ((uint32_t)4294967295ULL)));
                                                                                if (t286) {
                                                                                    gm_l63 = ((uint8_t)1);
                                                                                } else {
                                                                                    uint32_t t287 = gm_l33;
                                                                                    uint8_t t288 = ((t287 == ((uint32_t)4294967295ULL)));
                                                                                    gm_l63 = t288;
                                                                                }
                                                                                uint8_t t289 = gm_l63;
                                                                                if (t289) {
                                                                                    gm_l62 = ((uint32_t)4294967295ULL);
                                                                                } else {
                                                                                    void * t290 = gm_l0;
                                                                                    gm_t9qkh0rsooc8d t291 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                                    gm_t9qkh0rsooc8d t292 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                    gm_t9qkh0rsooc8d t293 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                    uint32_t t294 = gm_l24;
                                                                                    uint32_t t295 = gm_l33;
                                                                                    gm_t9qkh0rsooc8d t296;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)13ULL));
                                                                                    gm_tv02ib90236ti t297;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t297 + 5, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t297 + 6, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t297 + 28, 0);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 0), t296);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 1), t291);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 2), t292);
                                                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 3), t293);
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t297 + 4), ((uint8_t)1ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 8), t294);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 12), t295);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 16), ((uint32_t)4294967295ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 20), ((uint32_t)0ULL));
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t297 + 24), ((uint32_t)0ULL));
                                                                                    GM_ST(int64_t, ((uint8_t *)&t297 + 32), ((int64_t)0LL));
                                                                                    uint32_t t298 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t290, &t297);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll277;
                                                                                    }
                                                                                    gm_l62 = t298;
                                                                                }
                                                                                uint32_t t299 = gm_l62;
                                                                                gm_l24 = t299;
                                                                                goto gm_lb36;
                                                                            }
gm_lb37:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 122, 21);
                                                                        }
gm_lb36:;
                                                                    }
gm_lb35:;
                                                                    uint64_t t300 = gm_l32;
                                                                    uint64_t t301 = (uint64_t)((uint64_t)t300 + (uint64_t)((uint64_t)1ULL));
                                                                    gm_l32 = t301;
                                                                }
                                                            }
                                                            goto gm_ls302;
gm_ll277:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb35; }
                                                            }
                                                            goto gm_ll166;
gm_ls302:;
gm_lb33:;
                                                        }
gm_lb31:;
                                                    }
                                                }
                                                {
                                                    void * t303 = gm_l4;
                                                    void * t304 = GM_LD(void *, (((uint8_t *)t303) + 88));
                                                    uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)t303) + 88) + 8));
                                                    uint32_t t306 = gm_l19;
                                                    if ((uintptr_t)t306 >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)t306, t305, gm_srcegq43u5q468e, 125, 22);
                                                    gm_b16_8 t307 = GM_LD(gm_b16_8, (((uint8_t *)t304) + (uintptr_t)t306 * 88));
                                                    gm_l34 = t307;
                                                    gm_l35 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t309 = gm_l35;
                                                            uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                            uint8_t t311 = (t309 < t310);
                                                            if (!t311) {
                                                                goto gm_lb38;
                                                            }
                                                            {
                                                                void * t312 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                                uint64_t t314 = gm_l35;
                                                                {
                                                                    {
                                                                        uint32_t t315 = GM_LD(uint32_t, (((uint8_t *)t312) + (uintptr_t)t314 * 4));
                                                                        gm_l36 = t315;
                                                                        void * t316 = gm_l4;
                                                                        void * t317 = GM_LD(void *, (((uint8_t *)t316) + 8));
                                                                        uint64_t t318 = GM_LD(uint64_t, ((((uint8_t *)t316) + 8) + 8));
                                                                        uint32_t t319 = gm_l36;
                                                                        if ((uintptr_t)t319 >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)t319, t318, gm_srcegq43u5q468e, 126, 22);
                                                                        memmove(((uint8_t *)&F.l37), (((uint8_t *)t317) + (uintptr_t)t319 * 40), 40);
                                                                        gm_t9qkh0rsooc8d t320 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l37));
                                                                        uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&t320) + 0));
                                                                        uint8_t t322 = (uint8_t)(!(t321 == ((uint8_t)7ULL)));
                                                                        gm_t9qkh0rsooc8d t323;
                                                                        GM_ST(uint8_t, ((uint8_t *)&t323 + 0), ((uint8_t)7ULL));
                                                                        if (t322) {
                                                                            goto gm_lb38;
                                                                        }
                                                                        gm_l38 = ((uint32_t)4294967295ULL);
                                                                        gm_b16_8 t324 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                        gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&t324));
                                                                        gm_l39 = t325;
                                                                        gm_l40 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t327 = gm_l40;
                                                                                uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                                uint8_t t329 = (t327 < t328);
                                                                                if (!t329) {
                                                                                    goto gm_lb43;
                                                                                }
                                                                                {
                                                                                    uint64_t t330 = gm_l40;
                                                                                    void * t331 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                                                    uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                                    uint64_t t333 = gm_l40;
                                                                                    uint32_t t334 = GM_LD(uint32_t, (((uint8_t *)t331) + (uintptr_t)t333 * 4));
                                                                                    gm_tn68el8d14vku t335;
                                                                                    GM_ST(uint32_t, (uint8_t *)&t335 + 12, 0);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t335 + 0), t330);
                                                                                    GM_ST(uint32_t, ((uint8_t *)&t335 + 8), t334);
                                                                                    gm_l64 = t335;
                                                                                    {
                                                                                        {
                                                                                            uint64_t t336 = GM_LD(uint64_t, ((uint8_t *)&gm_l64));
                                                                                            gm_l41 = t336;
                                                                                            uint32_t t337 = GM_LD(uint32_t, (((uint8_t *)&gm_l64) + 8));
                                                                                            gm_l42 = t337;
                                                                                            void * t338 = gm_l4;
                                                                                            void * t339 = GM_LD(void *, (((uint8_t *)t338) + 48));
                                                                                            uint64_t t340 = GM_LD(uint64_t, ((((uint8_t *)t338) + 48) + 8));
                                                                                            uint32_t t341 = GM_LD(uint32_t, (((uint8_t *)&F.l37) + 20));
                                                                                            void * t342 = gm_l4;
                                                                                            void * t343 = GM_LD(void *, (((uint8_t *)t342) + 88));
                                                                                            uint64_t t344 = GM_LD(uint64_t, ((((uint8_t *)t342) + 88) + 8));
                                                                                            uint32_t t345 = gm_l19;
                                                                                            if ((uintptr_t)t345 >= (uintptr_t)(t344)) gm_trap_index((uintptr_t)t345, t344, gm_srcegq43u5q468e, 130, 39);
                                                                                            gm_b16_8 t346 = GM_LD(gm_b16_8, ((((uint8_t *)t343) + (uintptr_t)t345 * 88) + 40));
                                                                                            gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&t346));
                                                                                            uint32_t t348 = gm_l42;
                                                                                            gm_tf5srh4mp4b3i t349 = gm_f_index_of_41b084m(t347, t348);
                                                                                            gm_l65 = t349;
                                                                                            uint8_t t350 = (uint8_t)((((uint8_t *)&gm_l65))[8] != 0);
                                                                                            if (!t350) gm_trap("unwrap of null", gm_srcegq43u5q468e, 130, 39);
                                                                                            uint64_t t351 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                                                            if (!((uint64_t)(t351) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcegq43u5q468e, 130, 39);
                                                                                            uint32_t t352 = (uint32_t)t351;
                                                                                            uint32_t r353; bool o354 = __builtin_add_overflow(t341, t352, &r353);
                                                                                            if (o354) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 130, 33);
                                                                                            uint32_t t355 = r353;
                                                                                            if ((uintptr_t)t355 >= (uintptr_t)(t340)) gm_trap_index((uintptr_t)t355, t340, gm_srcegq43u5q468e, 130, 26);
                                                                                            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)t339) + (uintptr_t)t355 * 4));
                                                                                            gm_l43 = t356;
                                                                                            uint32_t t357 = gm_l43;
                                                                                            uint8_t t358 = ((t357 == ((uint32_t)4294967295ULL)));
                                                                                            if (t358) {
                                                                                                F.ret = ((uint8_t)0);
                                                                                                goto gm_fret;
                                                                                            }
                                                                                            void * t359 = gm_l0;
                                                                                            uint32_t t360 = gm_l43;
                                                                                            uint32_t t361 = gm_f_stands_osap5j2(t359, t360);
                                                                                            gm_l44 = t361;
                                                                                            uint32_t t362 = gm_l38;
                                                                                            uint8_t t363 = ((t362 == ((uint32_t)4294967295ULL)));
                                                                                            if (t363) {
                                                                                                gm_l66 = ((uint8_t)1);
                                                                                            } else {
                                                                                                uint32_t t364 = gm_l38;
                                                                                                uint32_t t365 = gm_l44;
                                                                                                uint8_t t366 = ((t364 == t365));
                                                                                                gm_l66 = t366;
                                                                                            }
                                                                                            uint8_t t367 = gm_l66;
                                                                                            if (t367) {
                                                                                                uint32_t t368 = gm_l44;
                                                                                                gm_l38 = t368;
                                                                                            } else {
                                                                                                void * t369 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                                uint64_t t371 = gm_l41;
                                                                                                if ((uintptr_t)t371 >= (uintptr_t)(t370)) gm_trap_index((uintptr_t)t371, t370, gm_srcegq43u5q468e, 134, 28);
                                                                                                uint32_t t372 = GM_LD(uint32_t, (((uint8_t *)t369) + (uintptr_t)t371 * 4));
                                                                                                uint8_t t373 = ((t372 == ((uint32_t)4294967295ULL)));
                                                                                                if (t373) {
                                                                                                    F.ret = ((uint8_t)0);
                                                                                                    goto gm_fret;
                                                                                                }
                                                                                                void * t374 = gm_l0;
                                                                                                gm_t9qkh0rsooc8d t375 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l37) + 1));
                                                                                                gm_t9qkh0rsooc8d t376 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                                gm_t9qkh0rsooc8d t377 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                                uint32_t t378 = gm_l44;
                                                                                                uint32_t t379 = gm_l38;
                                                                                                void * t380 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                                uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                                uint64_t t382 = gm_l41;
                                                                                                if ((uintptr_t)t382 >= (uintptr_t)(t381)) gm_trap_index((uintptr_t)t382, t381, gm_srcegq43u5q468e, 135, 77);
                                                                                                uint32_t t383 = GM_LD(uint32_t, (((uint8_t *)t380) + (uintptr_t)t382 * 4));
                                                                                                gm_t9qkh0rsooc8d t384;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)37ULL));
                                                                                                gm_tv02ib90236ti t385;
                                                                                                GM_ST(uint8_t, (uint8_t *)&t385 + 5, 0);
                                                                                                GM_ST(uint16_t, (uint8_t *)&t385 + 6, 0);
                                                                                                GM_ST(uint32_t, (uint8_t *)&t385 + 28, 0);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 0), t384);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 1), t375);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 2), t376);
                                                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t385 + 3), t377);
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t385 + 4), ((uint8_t)1ULL));
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 8), t378);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 12), t379);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 16), t383);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 20), ((uint32_t)0ULL));
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t385 + 24), ((uint32_t)0ULL));
                                                                                                GM_ST(int64_t, ((uint8_t *)&t385 + 32), ((int64_t)0LL));
                                                                                                uint32_t t386 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t374, &t385);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_ll326;
                                                                                                }
                                                                                                gm_l38 = t386;
                                                                                            }
                                                                                            goto gm_lb46;
                                                                                        }
gm_lb47:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 129, 17);
                                                                                    }
gm_lb46:;
                                                                                }
gm_lb45:;
                                                                                uint64_t t387 = gm_l40;
                                                                                uint64_t t388 = (uint64_t)((uint64_t)t387 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l40 = t388;
                                                                            }
                                                                        }
                                                                        goto gm_ls389;
gm_ll326:;
                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                        gm_unw.kind = GM_NONE; goto gm_lb43; }
                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                        gm_unw.kind = GM_NONE; goto gm_lb45; }
                                                                        }
                                                                        goto gm_ll308;
gm_ls389:;
gm_lb43:;
                                                                        void * t390 = gm_l0;
                                                                        void * t391 = (void *)(((uint8_t *)t390) + 232);
                                                                        uint32_t t392 = gm_l36;
                                                                        uint32_t t393 = gm_l38;
                                                                        gm_b0_1 t394 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t391, t392, t393);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll308;
                                                                        }
                                                                        goto gm_lb41;
                                                                    }
gm_lb42:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 125, 13);
                                                                }
gm_lb41:;
                                                            }
gm_lb40:;
                                                            uint64_t t395 = gm_l35;
                                                            uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l35 = t396;
                                                        }
                                                    }
                                                    goto gm_ls397;
gm_ll308:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb38; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb40; }
                                                    }
                                                    goto gm_ll166;
gm_ls397:;
gm_lb38:;
                                                }
                                            } else {
                                                uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                                uint8_t t399 = (!(t398 == ((uint64_t)1ULL)));
                                                if (t399) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                            }
                                        }
                                        {
                                            void * t400 = (void *)(((uint8_t *)&F.l5) + 40);
                                            uint32_t t401 = gm_l19;
                                            uint32_t t402 = gm_l24;
                                            gm_b0_1 t403 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t400, t401, t402);
                                            if (gm_unw.kind) {
                                                goto gm_ll166;
                                            }
                                            void * t404 = gm_l4;
                                            void * t405 = GM_LD(void *, (((uint8_t *)t404) + 88));
                                            uint64_t t406 = GM_LD(uint64_t, ((((uint8_t *)t404) + 88) + 8));
                                            uint32_t t407 = gm_l19;
                                            if ((uintptr_t)t407 >= (uintptr_t)(t406)) gm_trap_index((uintptr_t)t407, t406, gm_srcegq43u5q468e, 142, 15);
                                            gm_b16_8 t408 = GM_LD(gm_b16_8, (((uint8_t *)t405) + (uintptr_t)t407 * 88));
                                            gm_l45 = t408;
                                            void * t409 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t x414 = t411;
                                            uint64_t r412 = (uint64_t)(x414 - ((uint64_t)1ULL)); bool o413 = r412 > x414;
                                            if (o413) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 143, 23);
                                            uint64_t t415 = r412;
                                            uint64_t t416 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t417 = (uintptr_t)t415;
                                            if (t416 > t417 || t417 > (uintptr_t)t410) gm_trap_slice(t416, t417, t410, gm_srcegq43u5q468e, 143, 18);
                                            uint64_t t418 = ((uintptr_t)t415) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t419;
                                            GM_ST(void *, (uint8_t *)&t419, (void *)(((uint8_t *)t409 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t419 + 8, (uintptr_t)(t418));
                                            gm_l46 = t419;
                                            gm_l47 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t421 = gm_l47;
                                                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                    uint8_t t423 = (t421 < t422);
                                                    if (!t423) {
                                                        goto gm_lb48;
                                                    }
                                                    {
                                                        void * t424 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                                        uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                        uint64_t t426 = gm_l47;
                                                        {
                                                            {
                                                                uint32_t t427 = GM_LD(uint32_t, (((uint8_t *)t424) + (uintptr_t)t426 * 4));
                                                                gm_l48 = t427;
                                                                void * t428 = gm_l4;
                                                                void * t429 = GM_LD(void *, (((uint8_t *)t428) + 8));
                                                                uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)t428) + 8) + 8));
                                                                uint32_t t431 = gm_l48;
                                                                if ((uintptr_t)t431 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t431, t430, gm_srcegq43u5q468e, 144, 19);
                                                                void * t432 = (void *)(((uint8_t *)t429) + (uintptr_t)t431 * 40);
                                                                gm_l49 = t432;
                                                                void * t433 = gm_l49;
                                                                gm_t9qkh0rsooc8d t434 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t433));
                                                                gm_t9qkh0rsooc8d t435;
                                                                GM_ST(uint8_t, ((uint8_t *)&t435 + 0), ((uint8_t)7ULL));
                                                                gm_t9qkh0rsooc8d t436;
                                                                GM_ST(uint8_t, ((uint8_t *)&t436 + 0), ((uint8_t)71ULL));
                                                                gm_t0am46iohlpol t437;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t437 + 0), t435);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t437 + 1), t436);
                                                                uint8_t t438 = 0;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t437) + 0, ((uint8_t *)&t434))) t438 = 1;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t437) + 1, ((uint8_t *)&t434))) t438 = 1;
                                                                uint8_t t439 = (uint8_t)(t438);
                                                                if (t439) {
                                                                    goto gm_lb50;
                                                                }
                                                                void * t440 = gm_l0;
                                                                uint32_t t441 = gm_l48;
                                                                uint8_t t442 = gm_f_settles_80egp13(t440, t441);
                                                                if (t442) {
                                                                    void * t443 = gm_l0;
                                                                    void * t444 = (void *)(((uint8_t *)t443) + 64);
                                                                    uint32_t t445 = gm_l48;
                                                                    gm_b0_1 t446 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t444, t445);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                    void * t447 = gm_l0;
                                                                    void * t448 = (void *)(((uint8_t *)t447) + 104);
                                                                    uint32_t t449 = gm_l48;
                                                                    gm_b0_1 t450 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t448, t449, ((uint32_t)4294967295ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                    goto gm_lb50;
                                                                }
                                                                void * t451 = gm_l0;
                                                                uint32_t t452 = gm_l48;
                                                                gm_b0_1 t453 = gm_f_note_straight_iopmt00_sso7d0d((void *)NULL, cx, NULL, t451, t452);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll420;
                                                                }
                                                                void * t454 = gm_l0;
                                                                void * t455 = (void *)(((uint8_t *)t454) + 24);
                                                                uint32_t t456 = gm_l48;
                                                                gm_b0_1 t457 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t455, t456);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll420;
                                                                }
                                                                uint32_t t458 = gm_l24;
                                                                uint8_t t459 = (!(t458 == ((uint32_t)4294967295ULL)));
                                                                if (t459) {
                                                                    void * t460 = gm_l0;
                                                                    void * t461 = (void *)(((uint8_t *)t460) + 296);
                                                                    uint32_t t462 = gm_l48;
                                                                    uint32_t t463 = gm_l24;
                                                                    gm_b0_1 t464 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t461, t462, t463);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                }
                                                                void * t465 = gm_l0;
                                                                uint64_t t466 = GM_LD(uint64_t, ((((uint8_t *)t465) + 424) + 8));
                                                                uint8_t t467 = (t466 > ((uint64_t)0ULL));
                                                                if (t467) {
                                                                    void * t468 = gm_l0;
                                                                    void * t469 = (void *)(((uint8_t *)t468) + 360);
                                                                    uint32_t t470 = gm_l48;
                                                                    gm_b0_1 t471 = gm_f_put_v6g5pup_sso7d0d((void *)NULL, cx, NULL, t469, t470, ((uint8_t)1));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll420;
                                                                    }
                                                                }
                                                                goto gm_lb51;
                                                            }
gm_lb52:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 143, 9);
                                                        }
gm_lb51:;
                                                    }
gm_lb50:;
                                                    uint64_t t472 = gm_l47;
                                                    uint64_t t473 = (uint64_t)((uint64_t)t472 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l47 = t473;
                                                }
                                            }
                                            goto gm_ls474;
gm_ll420:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb48; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb50; }
                                            }
                                            goto gm_ll166;
gm_ls474:;
gm_lb48:;
                                        }
                                        {
                                            void * t475 = gm_l0;
                                            void * t476 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint64_t x481 = t478;
                                            uint64_t r479 = (uint64_t)(x481 - ((uint64_t)1ULL)); bool o480 = r479 > x481;
                                            if (o480) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 156, 24);
                                            uint64_t t482 = r479;
                                            if ((uintptr_t)t482 >= (uintptr_t)(t477)) gm_trap_index((uintptr_t)t482, t477, gm_srcegq43u5q468e, 156, 21);
                                            uint32_t t483 = GM_LD(uint32_t, (((uint8_t *)t476) + (uintptr_t)t482 * 4));
                                            gm_f_view_ur5of0j((void *)&F.l50, t475, t483);
                                            {
                                                {
                                                    uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)72ULL));
                                                    if (!t485) {
                                                        goto gm_lb54;
                                                    }
                                                    uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    void * t487 = gm_l0;
                                                    uint32_t t488 = GM_LD(uint32_t, (((uint8_t *)t487) + 8));
                                                    uint8_t t489 = ((t486 == t488));
                                                    if (t489) {
                                                        uint32_t t490 = gm_l19;
                                                        void * t491 = gm_l0;
                                                        uint32_t t492 = GM_LD(uint32_t, (((uint8_t *)t491) + 12));
                                                        uint8_t t493 = (!(t490 == t492));
                                                        if (t493) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    } else {
                                                        gm_closure t494 = gm_l10;
                                                        uint32_t t495 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                        gm_closure t496 = t494;
                                                        gm_node *ccx497 = t496.cx;
                                                        void * t498 = t496.code;
                                                        uint8_t t499;
                                                        if (GM_PTR_TAGGED(t498)) {
                                                            t499 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t498))(t495);
                                                        } else {
                                                            t499 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t498)(t496.env, ccx497, NULL, t495);
                                                        }
                                                        if (gm_unw.kind) {
                                                            goto gm_ll166;
                                                        }
                                                        uint8_t t500 = (uint8_t)!t499;
                                                        if (t500) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    }
                                                    goto gm_lb53;
                                                }
gm_lb54:;
                                                {
                                                    {
                                                        {
                                                            uint8_t t501 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t502 = (uint8_t)(t501 == ((uint8_t)73ULL));
                                                            if (!t502) {
                                                                goto gm_lb57;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb57:;
                                                        {
                                                            uint8_t t503 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t504 = (uint8_t)(t503 == ((uint8_t)74ULL));
                                                            if (!t504) {
                                                                goto gm_lb58;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb58:;
                                                        {
                                                            uint8_t t505 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t506 = (uint8_t)(t505 == ((uint8_t)75ULL));
                                                            if (!t506) {
                                                                goto gm_lb59;
                                                            }
                                                            goto gm_lb56;
                                                        }
gm_lb59:;
                                                        goto gm_lb55;
                                                    }
gm_lb56:;
                                                    uint32_t t507 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    uint32_t t508 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                    uint8_t t509 = ((t507 == t508));
                                                    if (t509) {
                                                        gm_l67 = ((uint8_t)1);
                                                    } else {
                                                        uint32_t t510 = gm_l19;
                                                        void * t511 = gm_l0;
                                                        uint32_t t512 = GM_LD(uint32_t, (((uint8_t *)t511) + 12));
                                                        uint8_t t513 = ((t510 == t512));
                                                        gm_l67 = t513;
                                                    }
                                                    uint8_t t514 = gm_l67;
                                                    if (t514) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t516 = (uint8_t)(t515 == ((uint8_t)73ULL));
                                                            if (!t516) {
                                                                goto gm_lb61;
                                                            }
                                                            void * t517 = gm_l4;
                                                            uint32_t t518 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint8_t t519 = gm_f_is_bool_val_svuae7k(t517, t518, ((uint32_t)0ULL));
                                                            if (t519) {
                                                                uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                                gm_l68 = t520;
                                                            } else {
                                                                void * t521 = gm_l0;
                                                                gm_t9qkh0rsooc8d t522 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                gm_t9qkh0rsooc8d t523 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                uint32_t t524 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                                gm_t9qkh0rsooc8d t525;
                                                                GM_ST(uint8_t, ((uint8_t *)&t525 + 0), ((uint8_t)35ULL));
                                                                gm_t9qkh0rsooc8d t526;
                                                                GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)1ULL));
                                                                gm_tv02ib90236ti t527;
                                                                GM_ST(uint8_t, (uint8_t *)&t527 + 5, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t527 + 6, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t527 + 28, 0);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 0), t525);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 1), t522);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 2), t523);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t527 + 3), t526);
                                                                GM_ST(uint8_t, ((uint8_t *)&t527 + 4), ((uint8_t)1ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 8), t524);
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 12), ((uint32_t)4294967295ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 16), ((uint32_t)4294967295ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 20), ((uint32_t)0ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&t527 + 24), ((uint32_t)0ULL));
                                                                GM_ST(int64_t, ((uint8_t *)&t527 + 32), ((int64_t)0LL));
                                                                uint32_t t528 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t521, &t527);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll166;
                                                                }
                                                                gm_l68 = t528;
                                                            }
                                                            uint32_t t529 = gm_l68;
                                                            gm_l51 = t529;
                                                            goto gm_lb60;
                                                        }
gm_lb61:;
                                                        {
                                                            uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&F.l50) + 0));
                                                            uint8_t t531 = (uint8_t)(t530 == ((uint8_t)74ULL));
                                                            if (!t531) {
                                                                goto gm_lb62;
                                                            }
                                                            void * t532 = gm_l0;
                                                            gm_t9qkh0rsooc8d t533 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                            gm_t9qkh0rsooc8d t534 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                            gm_t9qkh0rsooc8d t535 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 3));
                                                            uint32_t t536 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint32_t t537 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 12));
                                                            int64_t t538 = GM_LD(int64_t, (((uint8_t *)&F.l50) + 32));
                                                            gm_t9qkh0rsooc8d t539;
                                                            GM_ST(uint8_t, ((uint8_t *)&t539 + 0), ((uint8_t)35ULL));
                                                            gm_tv02ib90236ti t540;
                                                            GM_ST(uint8_t, (uint8_t *)&t540 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t540 + 6, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t540 + 28, 0);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 0), t539);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 1), t533);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 2), t534);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t540 + 3), t535);
                                                            GM_ST(uint8_t, ((uint8_t *)&t540 + 4), ((uint8_t)1ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 8), t536);
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 12), t537);
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 16), ((uint32_t)4294967295ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 20), ((uint32_t)0ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t540 + 24), ((uint32_t)0ULL));
                                                            GM_ST(int64_t, ((uint8_t *)&t540 + 32), t538);
                                                            uint32_t t541 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t532, &t540);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            gm_l51 = t541;
                                                            goto gm_lb60;
                                                        }
gm_lb62:;
                                                        {
                                                            void * t542 = gm_l0;
                                                            gm_t9qkh0rsooc8d t543 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 1));
                                                            gm_t9qkh0rsooc8d t544 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                            gm_t9qkh0rsooc8d t545 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l50) + 3));
                                                            uint32_t t546 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 8));
                                                            uint32_t t547 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 12));
                                                            gm_t9qkh0rsooc8d t548;
                                                            GM_ST(uint8_t, ((uint8_t *)&t548 + 0), ((uint8_t)36ULL));
                                                            gm_tv02ib90236ti t549;
                                                            GM_ST(uint8_t, (uint8_t *)&t549 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t549 + 6, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t549 + 28, 0);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 0), t548);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 1), t543);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 2), t544);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t549 + 3), t545);
                                                            GM_ST(uint8_t, ((uint8_t *)&t549 + 4), ((uint8_t)1ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 8), t546);
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 12), t547);
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 16), ((uint32_t)4294967295ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 20), ((uint32_t)0ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t549 + 24), ((uint32_t)0ULL));
                                                            GM_ST(int64_t, ((uint8_t *)&t549 + 32), ((int64_t)0LL));
                                                            uint32_t t550 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t542, &t549);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            gm_l51 = t550;
                                                            goto gm_lb60;
                                                        }
gm_lb63:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 165, 22);
                                                    }
gm_lb60:;
                                                    void * t551 = (void *)(((uint8_t *)&F.l5) + 104);
                                                    uint32_t t552 = gm_l19;
                                                    uint32_t t553 = gm_l51;
                                                    gm_b0_1 t554 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t551, t552, t553);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_closure t555 = gm_l10;
                                                    uint32_t t556 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                    gm_closure t557 = t555;
                                                    gm_node *ccx558 = t557.cx;
                                                    void * t559 = t557.code;
                                                    uint8_t t560;
                                                    if (GM_PTR_TAGGED(t559)) {
                                                        t560 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t559))(t556);
                                                    } else {
                                                        t560 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t559)(t557.env, ccx558, NULL, t556);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l52 = t560;
                                                    gm_closure t561 = gm_l10;
                                                    uint32_t t562 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                    gm_closure t563 = t561;
                                                    gm_node *ccx564 = t563.cx;
                                                    void * t565 = t563.code;
                                                    uint8_t t566;
                                                    if (GM_PTR_TAGGED(t565)) {
                                                        t566 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t565))(t562);
                                                    } else {
                                                        t566 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t565)(t563.env, ccx564, NULL, t562);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l53 = t566;
                                                    uint8_t t567 = gm_l52;
                                                    uint8_t t568 = gm_l53;
                                                    uint8_t t569 = ((t567 == t568));
                                                    if (t569) {
                                                        uint8_t t570 = gm_l52;
                                                        uint8_t t571 = (uint8_t)!t570;
                                                        if (t571) {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                        goto gm_lb18;
                                                    }
                                                    uint8_t t572 = gm_l52;
                                                    if (t572) {
                                                        void * t573 = gm_l0;
                                                        uint32_t t574 = gm_l51;
                                                        uint32_t t575 = gm_f_negated_l0fc37b_sso7d0d((void *)NULL, cx, NULL, t573, t574);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll166;
                                                        }
                                                        gm_l69 = t575;
                                                    } else {
                                                        uint32_t t576 = gm_l51;
                                                        gm_l69 = t576;
                                                    }
                                                    uint32_t t577 = gm_l69;
                                                    gm_l51 = t577;
                                                    uint8_t t578 = gm_l52;
                                                    if (t578) {
                                                        uint32_t t579 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 24));
                                                        gm_l54 = t579;
                                                    } else {
                                                        uint32_t t580 = GM_LD(uint32_t, (((uint8_t *)&F.l50) + 20));
                                                        gm_l54 = t580;
                                                    }
                                                    {
                                                        {
                                                            uint32_t t581 = gm_l24;
                                                            uint8_t t582 = ((t581 == ((uint32_t)4294967295ULL)));
                                                            if (!t582) {
                                                                goto gm_lb65;
                                                            }
                                                            void * t583 = gm_l0;
                                                            uint32_t t584 = gm_l51;
                                                            uint8_t t585 = gm_f_is_bound_d4iemip_sso7d0d((void *)NULL, cx, NULL, t583, t584);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll166;
                                                            }
                                                            if (!t585) {
                                                                goto gm_lb65;
                                                            }
                                                            goto gm_lb18;
                                                        }
gm_lb65:;
                                                    }
gm_lb64:;
                                                    void * t586 = gm_l0;
                                                    uint32_t t587 = gm_l24;
                                                    uint32_t t588 = gm_l51;
                                                    uint32_t t589 = gm_f_both_hold_0f1ucu0_sso7d0d((void *)NULL, cx, NULL, t586, t587, t588);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    gm_l51 = t589;
                                                    {
                                                        {
                                                            void * t590 = gm_l1;
                                                            gm_b16_8 t591 = GM_LD(gm_b16_8, (((uint8_t *)t590) + 8));
                                                            gm_b16_8 t592 = GM_LD(gm_b16_8, ((uint8_t *)&t591));
                                                            uint32_t t593 = gm_l54;
                                                            gm_tf5srh4mp4b3i t594 = gm_f_index_of_41b084m(t592, t593);
                                                            gm_l71 = t594;
                                                            {
                                                                {
                                                                    uint8_t t595 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
                                                                    if (t595) {
                                                                        goto gm_lb69;
                                                                    }
                                                                    gm_l70 = ((uint8_t)1);
                                                                    goto gm_lb68;
                                                                }
gm_lb69:;
                                                                {
                                                                    gm_l70 = ((uint8_t)0);
                                                                    goto gm_lb68;
                                                                }
gm_lb70:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 182, 27);
                                                            }
gm_lb68:;
                                                            uint8_t t596 = gm_l70;
                                                            if (!t596) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t597 = gm_l4;
                                                            uint32_t t598 = gm_l54;
                                                            void * t599 = gm_f_terminator_vfgmu2g(t597, t598);
                                                            gm_t9qkh0rsooc8d t600 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t599));
                                                            gm_t9qkh0rsooc8d t601;
                                                            GM_ST(uint8_t, ((uint8_t *)&t601 + 0), ((uint8_t)79ULL));
                                                            gm_t9qkh0rsooc8d t602;
                                                            GM_ST(uint8_t, ((uint8_t *)&t602 + 0), ((uint8_t)80ULL));
                                                            gm_t0am46iohlpol t603;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t603 + 0), t601);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t603 + 1), t602);
                                                            uint8_t t604 = 0;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t603) + 0, ((uint8_t *)&t600))) t604 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t603) + 1, ((uint8_t *)&t600))) t604 = 1;
                                                            uint8_t t605 = (uint8_t)(!t604);
                                                            if (!t605) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t606 = gm_l0;
                                                            void * t607 = (void *)(((uint8_t *)t606) + 424);
                                                            gm_l55 = t607;
                                                            goto gm_lb66;
                                                        }
gm_lb67:;
                                                        void * t608 = gm_l0;
                                                        void * t609 = (void *)(((uint8_t *)t608) + 464);
                                                        gm_l55 = t609;
                                                    }
gm_lb66:;
                                                    void * t610 = gm_l55;
                                                    uint32_t t611 = gm_l51;
                                                    gm_b0_1 t612 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t610, t611);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll166;
                                                    }
                                                    goto gm_lb53;
                                                }
gm_lb55:;
                                                {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
gm_lb71:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 157, 9);
                                            }
gm_lb53:;
                                        }
                                        {
                                            goto gm_lb19;
                                        }
                                    }
gm_lb20:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 105, 5);
                                }
                            }
gm_lb19:;
                        }
                    }
gm_lb18:;
                }
                {
                    uint64_t t613 = gm_l18;
                    uint64_t t614 = (uint64_t)((uint64_t)t613 + (uint64_t)((uint64_t)1ULL));
                    gm_l18 = t614;
                }
            }
        }
        goto gm_ls615;
gm_ll166:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls615:;
gm_lb16:;
    }
    {
        F.ret = ((uint8_t)1);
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_4igrkui(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_trfu4bu(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_trfu4bu F;
    uint32_t gm_l0; /* y */
    GM_STACK_CHECK(&F, 135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_tf5srh4mp4b3i gm_l2;
    uint8_t gm_l3;
    gm_tqs5p4n2tq19v gm_l4;
    {
        {
            uint32_t t10 = gm_l0;
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_avoids_mpt25fc *)((&F.h)->up))->l3));
            uint8_t t12 = (!(t10 == t11));
            if (!t12) {
                goto gm_lb2;
            }
            void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_avoids_mpt25fc *)((&F.h)->up))->l0));
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            uint32_t t16 = gm_l0;
            gm_tf5srh4mp4b3i t17 = gm_f_index_of_41b084m(t15, t16);
            gm_l2 = t17;
            {
                {
                    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
                    if (t18) {
                        goto gm_lb4;
                    }
                    gm_l1 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l1 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 239, 31);
            }
gm_lb3:;
            uint8_t t19 = gm_l1;
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = (void *)((uint8_t *)&((struct gm_fr_avoids_mpt25fc *)((&F.h)->up))->l5);
            uint32_t t21 = gm_l0;
            gm_tqs5p4n2tq19v t22 = gm_f_get_dk5gh28(t20, t21);
            gm_l4 = t22;
            {
                {
                    uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
                    if (t23) {
                        goto gm_lb7;
                    }
                    gm_l3 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l3 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 239, 74);
            }
gm_lb6:;
            uint8_t t24 = gm_l3;
            if (!t24) {
                goto gm_lb2;
            }
            void * t25 = (void *)((uint8_t *)&((struct gm_fr_avoids_mpt25fc *)((&F.h)->up))->l5);
            uint32_t t26 = gm_l0;
            gm_b0_1 t27 = gm_f_put_v6g5pup((void *)NULL, cx, NULL, t25, t26, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t28 = (void *)((uint8_t *)&((struct gm_fr_avoids_mpt25fc *)((&F.h)->up))->l6);
            uint32_t t29 = gm_l0;
            gm_b0_1 t30 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
extern __attribute__((aligned(4))) uint8_t gm_f_hot_rkdr4ka(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
extern __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) uint32_t gm_f_invent_icumm4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_bound_d4iemip(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_bound_d4iemip F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_ttuei6b20gect gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)(!(t5 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)35ULL));
    if (t6) {
        gm_l5 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3));
        uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&t8) + 0));
        uint8_t t10 = (uint8_t)(!(t9 == ((uint8_t)9ULL)));
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)9ULL));
        gm_l5 = t10;
    }
    uint8_t t12 = gm_l5;
    if (t12) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t13 = gm_l0;
        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        uint8_t t15 = gm_f_is_fixed_or_none_26uibme(t13, t14);
        uint8_t t16 = (uint8_t)!t15;
        gm_l4 = t16;
    }
    uint8_t t17 = gm_l4;
    if (t17) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t18 = gm_l0;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_f_affine_mbovgtp((void *)&gm_l6, t18, t19, ((uint32_t)0ULL));
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t20) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l6), 64);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    int64_t t21 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 48));
    uint8_t t22 = (!(t21 == ((int64_t)1LL)));
    if (t22) {
        gm_l8 = ((uint8_t)1);
    } else {
        int64_t t23 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 253, 35);
        int64_t t24 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
        uint8_t t25 = (t23 < t24);
        gm_l8 = t25;
    }
    uint8_t t26 = gm_l8;
    if (t26) {
        gm_l7 = ((uint8_t)1);
    } else {
        int64_t t27 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        uint8_t t28 = (t27 > ((int64_t)1073741824LL));
        gm_l7 = t28;
    }
    uint8_t t29 = gm_l7;
    if (t29) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t30 = gm_l0;
        void * t31 = (void *)(((uint8_t *)t30) + 968);
        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        int64_t t33 = GM_LD(int64_t, (((uint8_t *)&F.l2) + 32));
        gm_thukncdqfrg3l t34 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l3));
        gm_tfolnq7mlog4n t35;
        GM_ST(uint32_t, (uint8_t *)&t35 + 68, 0);
        GM_ST(uint8_t, (uint8_t *)&t35 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t35 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t35 + 84, 0);
        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t35 + 0), t34);
        GM_ST(uint32_t, ((uint8_t *)&t35 + 64), t32);
        GM_ST(int64_t, ((uint8_t *)&t35 + 72), t33);
        GM_ST(uint8_t, ((uint8_t *)&t35 + 80), ((uint8_t)0));
        gm_b0_1 t36 = gm_f_push_6fomkur((void *)NULL, cx, NULL, t31, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_bound_d4iemip_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_bound_d4iemip F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_ttuei6b20gect gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)(!(t5 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)35ULL));
    if (t6) {
        gm_l5 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3));
        uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&t8) + 0));
        uint8_t t10 = (uint8_t)(!(t9 == ((uint8_t)9ULL)));
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)9ULL));
        gm_l5 = t10;
    }
    uint8_t t12 = gm_l5;
    if (t12) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t13 = gm_l0;
        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        uint8_t t15 = gm_f_is_fixed_or_none_26uibme(t13, t14);
        uint8_t t16 = (uint8_t)!t15;
        gm_l4 = t16;
    }
    uint8_t t17 = gm_l4;
    if (t17) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t18 = gm_l0;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_f_affine_mbovgtp((void *)&gm_l6, t18, t19, ((uint32_t)0ULL));
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t20) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l6), 64);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    int64_t t21 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 48));
    uint8_t t22 = (!(t21 == ((int64_t)1LL)));
    if (t22) {
        gm_l8 = ((uint8_t)1);
    } else {
        int64_t t23 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 253, 35);
        int64_t t24 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
        uint8_t t25 = (t23 < t24);
        gm_l8 = t25;
    }
    uint8_t t26 = gm_l8;
    if (t26) {
        gm_l7 = ((uint8_t)1);
    } else {
        int64_t t27 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        uint8_t t28 = (t27 > ((int64_t)1073741824LL));
        gm_l7 = t28;
    }
    uint8_t t29 = gm_l7;
    if (t29) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t30 = gm_l0;
        void * t31 = (void *)(((uint8_t *)t30) + 968);
        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        int64_t t33 = GM_LD(int64_t, (((uint8_t *)&F.l2) + 32));
        gm_thukncdqfrg3l t34 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l3));
        gm_tfolnq7mlog4n t35;
        GM_ST(uint32_t, (uint8_t *)&t35 + 68, 0);
        GM_ST(uint8_t, (uint8_t *)&t35 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t35 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t35 + 84, 0);
        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t35 + 0), t34);
        GM_ST(uint32_t, ((uint8_t *)&t35 + 64), t32);
        GM_ST(int64_t, ((uint8_t *)&t35 + 72), t33);
        GM_ST(uint8_t, ((uint8_t *)&t35 + 80), ((uint8_t)0));
        gm_b0_1 t36 = gm_f_push_6fomkur_s8bq5vr((void *)NULL, cx, NULL, t31, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_bound_d4iemip_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_bound_d4iemip F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_ttuei6b20gect gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)(!(t5 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)35ULL));
    if (t6) {
        gm_l5 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3));
        uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&t8) + 0));
        uint8_t t10 = (uint8_t)(!(t9 == ((uint8_t)9ULL)));
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)9ULL));
        gm_l5 = t10;
    }
    uint8_t t12 = gm_l5;
    if (t12) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t13 = gm_l0;
        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        uint8_t t15 = gm_f_is_fixed_or_none_26uibme(t13, t14);
        uint8_t t16 = (uint8_t)!t15;
        gm_l4 = t16;
    }
    uint8_t t17 = gm_l4;
    if (t17) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t18 = gm_l0;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_f_affine_mbovgtp((void *)&gm_l6, t18, t19, ((uint32_t)0ULL));
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t20) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l6), 64);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    int64_t t21 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 48));
    uint8_t t22 = (!(t21 == ((int64_t)1LL)));
    if (t22) {
        gm_l8 = ((uint8_t)1);
    } else {
        int64_t t23 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 253, 35);
        int64_t t24 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
        uint8_t t25 = (t23 < t24);
        gm_l8 = t25;
    }
    uint8_t t26 = gm_l8;
    if (t26) {
        gm_l7 = ((uint8_t)1);
    } else {
        int64_t t27 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        uint8_t t28 = (t27 > ((int64_t)1073741824LL));
        gm_l7 = t28;
    }
    uint8_t t29 = gm_l7;
    if (t29) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t30 = gm_l0;
        void * t31 = (void *)(((uint8_t *)t30) + 968);
        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        int64_t t33 = GM_LD(int64_t, (((uint8_t *)&F.l2) + 32));
        gm_thukncdqfrg3l t34 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l3));
        gm_tfolnq7mlog4n t35;
        GM_ST(uint32_t, (uint8_t *)&t35 + 68, 0);
        GM_ST(uint8_t, (uint8_t *)&t35 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t35 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t35 + 84, 0);
        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t35 + 0), t34);
        GM_ST(uint32_t, ((uint8_t *)&t35 + 64), t32);
        GM_ST(int64_t, ((uint8_t *)&t35 + 72), t33);
        GM_ST(uint8_t, ((uint8_t *)&t35 + 80), ((uint8_t)0));
        gm_b0_1 t36 = gm_f_push_6fomkur_sso7d0d((void *)NULL, cx, NULL, t31, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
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
__attribute__((aligned(4))) uint8_t gm_f_is_pick_8rqqp1d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_is_pick_8rqqp1d F;
    void * gm_l0; /* z */
    void * gm_l1; /* s */
    uint32_t gm_l3; /* x */
    gm_tnbj29n9esf70 gm_l5; /* r */
    gm_tnbj29n9esf70 gm_l6; /* q */
    GM_STACK_CHECK(&F, 539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l1;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 4));
        gm_f_view_ur5of0j((void *)&F.l2, t2, t4);
    }
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
    uint8_t t7 = (uint8_t)(!(t6 == ((uint8_t)37ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)37ULL));
    if (t7) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        void * t10 = gm_l1;
        uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)t10));
        uint8_t t12 = ((t9 == t11));
        uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        void * t14 = gm_l1;
        uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)t14));
        uint8_t t16 = ((t13 == t15));
        uint8_t t17 = ((t12 == t16));
        gm_l7 = t17;
    }
    uint8_t t18 = gm_l7;
    if (t18) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
    void * t20 = gm_l1;
    uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)t20));
    uint8_t t22 = ((t19 == t21));
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        gm_l3 = t23;
    } else {
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_l3 = t24;
    }
    {
        void * t25 = gm_l0;
        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
        gm_f_view_ur5of0j((void *)&F.l4, t25, t26);
    }
    gm_t9qkh0rsooc8d t27 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
    uint8_t t29 = (uint8_t)(!(t28 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t30;
    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)35ULL));
    if (t29) {
        gm_l9 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
        gm_t9qkh0rsooc8d t32;
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0ULL));
        gm_t9qkh0rsooc8d t33;
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)1ULL));
        gm_t0am46iohlpol t34;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t32);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t33);
        uint8_t t35 = 0;
        if (gm_eqa1ut6jr0fc(((uint8_t *)&t34) + 0, ((uint8_t *)&t31))) t35 = 1;
        if (gm_eqa1ut6jr0fc(((uint8_t *)&t34) + 1, ((uint8_t *)&t31))) t35 = 1;
        uint8_t t36 = (uint8_t)(t35);
        gm_l9 = t36;
    }
    uint8_t t37 = gm_l9;
    if (t37) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
        void * t39 = gm_l1;
        uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)t39));
        uint8_t t41 = ((t38 == t40));
        if (t41) {
            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            uint32_t t43 = gm_l3;
            uint8_t t44 = ((t42 == t43));
            gm_l11 = t44;
        } else {
            gm_l11 = ((uint8_t)0);
        }
        uint8_t t45 = gm_l11;
        if (t45) {
            gm_l10 = ((uint8_t)1);
        } else {
            uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            void * t47 = gm_l1;
            uint32_t t48 = GM_LD(uint32_t, ((uint8_t *)t47));
            uint8_t t49 = ((t46 == t48));
            if (t49) {
                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                uint32_t t51 = gm_l3;
                uint8_t t52 = ((t50 == t51));
                gm_l12 = t52;
            } else {
                gm_l12 = ((uint8_t)0);
            }
            uint8_t t53 = gm_l12;
            gm_l10 = t53;
        }
        uint8_t t54 = gm_l10;
        uint8_t t55 = (uint8_t)!t54;
        gm_l8 = t55;
    }
    uint8_t t56 = gm_l8;
    if (t56) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t57 = gm_l0;
    void * t58 = gm_l1;
    uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)t58));
    uint64_t t60 = gm_f_reads_of_oo1uoas(t57, t59);
    uint8_t t61 = (!(t60 == ((uint64_t)2ULL)));
    if (t61) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t62 = gm_l0;
        uint32_t t63 = gm_l3;
        uint8_t t64 = gm_f_is_fixed_vce74sm(t62, t63);
        gm_l13 = t64;
    }
    uint8_t t65 = gm_l13;
    if (t65) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t66 = gm_l0;
    uint32_t t67 = gm_l3;
    gm_tnbj29n9esf70 t68 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t66, t67, ((uint32_t)0ULL)));
    gm_l5 = t68;
    void * t69 = gm_l0;
    void * t70 = gm_l0;
    void * t71 = gm_l1;
    uint32_t t72 = GM_LD(uint32_t, ((uint8_t *)t71));
    uint32_t t73 = gm_f_at_start_0otvdso(t70, t72);
    gm_tnbj29n9esf70 t74 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t69, t73, ((uint32_t)0ULL)));
    gm_l6 = t74;
    gm_tnbj29n9esf70 t75 = gm_l5;
    gm_tnbj29n9esf70 t76 = GM_LD(gm_tnbj29n9esf70, ((uint8_t *)gm_cc7le0gq85n));
    uint8_t t77 = (gm_eq6v4d8iuf5n(((uint8_t *)&t75), ((uint8_t *)&t76)));
    if (t77) {
        gm_l14 = ((uint8_t)1);
    } else {
        gm_tnbj29n9esf70 t78 = gm_l6;
        gm_tnbj29n9esf70 t79 = GM_LD(gm_tnbj29n9esf70, ((uint8_t *)gm_cc7le0gq85n));
        uint8_t t80 = (gm_eq6v4d8iuf5n(((uint8_t *)&t78), ((uint8_t *)&t79)));
        gm_l14 = t80;
    }
    uint8_t t81 = gm_l14;
    if (t81) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t82 = gm_l1;
    uint32_t t83 = gm_l3;
    GM_ST(uint32_t, (((uint8_t *)t82) + 12), t83);
    void * t84 = gm_l1;
    uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
    GM_ST(uint32_t, (((uint8_t *)t84) + 16), t85);
    void * t86 = gm_l1;
    gm_t9qkh0rsooc8d t87;
    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t86) + 8), t87);
    void * t88 = gm_l0;
    void * t89 = (void *)(((uint8_t *)t88) + 584);
    void * t90 = gm_l1;
    uint32_t t91 = GM_LD(uint32_t, ((uint8_t *)t90));
    int64_t t92 = GM_LD(int64_t, ((uint8_t *)&gm_l5));
    int64_t t93 = GM_LD(int64_t, ((uint8_t *)&gm_l6));
    int64_t t94 = (t92 < t93 ? t92 : t93);
    int64_t t95 = GM_LD(int64_t, (((uint8_t *)&gm_l5) + 8));
    int64_t t96 = GM_LD(int64_t, (((uint8_t *)&gm_l6) + 8));
    int64_t t97 = (t95 > t96 ? t95 : t96);
    gm_tnbj29n9esf70 t98;
    GM_ST(int64_t, ((uint8_t *)&t98 + 0), t94);
    GM_ST(int64_t, ((uint8_t *)&t98 + 8), t97);
    gm_b0_1 t99 = gm_f_put_t9h4ms4((void *)NULL, cx, NULL, t89, t91, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) uint8_t gm_f_is_pick_8rqqp1d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_is_pick_8rqqp1d F;
    void * gm_l0; /* z */
    void * gm_l1; /* s */
    uint32_t gm_l3; /* x */
    gm_tnbj29n9esf70 gm_l5; /* r */
    gm_tnbj29n9esf70 gm_l6; /* q */
    GM_STACK_CHECK(&F, 539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l1;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 4));
        gm_f_view_ur5of0j((void *)&F.l2, t2, t4);
    }
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
    uint8_t t7 = (uint8_t)(!(t6 == ((uint8_t)37ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)37ULL));
    if (t7) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        void * t10 = gm_l1;
        uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)t10));
        uint8_t t12 = ((t9 == t11));
        uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        void * t14 = gm_l1;
        uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)t14));
        uint8_t t16 = ((t13 == t15));
        uint8_t t17 = ((t12 == t16));
        gm_l7 = t17;
    }
    uint8_t t18 = gm_l7;
    if (t18) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
    void * t20 = gm_l1;
    uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)t20));
    uint8_t t22 = ((t19 == t21));
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        gm_l3 = t23;
    } else {
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_l3 = t24;
    }
    {
        void * t25 = gm_l0;
        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
        gm_f_view_ur5of0j((void *)&F.l4, t25, t26);
    }
    gm_t9qkh0rsooc8d t27 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
    uint8_t t29 = (uint8_t)(!(t28 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t30;
    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)35ULL));
    if (t29) {
        gm_l9 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
        gm_t9qkh0rsooc8d t32;
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0ULL));
        gm_t9qkh0rsooc8d t33;
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)1ULL));
        gm_t0am46iohlpol t34;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t32);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t33);
        uint8_t t35 = 0;
        if (gm_eqa1ut6jr0fc(((uint8_t *)&t34) + 0, ((uint8_t *)&t31))) t35 = 1;
        if (gm_eqa1ut6jr0fc(((uint8_t *)&t34) + 1, ((uint8_t *)&t31))) t35 = 1;
        uint8_t t36 = (uint8_t)(t35);
        gm_l9 = t36;
    }
    uint8_t t37 = gm_l9;
    if (t37) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
        void * t39 = gm_l1;
        uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)t39));
        uint8_t t41 = ((t38 == t40));
        if (t41) {
            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            uint32_t t43 = gm_l3;
            uint8_t t44 = ((t42 == t43));
            gm_l11 = t44;
        } else {
            gm_l11 = ((uint8_t)0);
        }
        uint8_t t45 = gm_l11;
        if (t45) {
            gm_l10 = ((uint8_t)1);
        } else {
            uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            void * t47 = gm_l1;
            uint32_t t48 = GM_LD(uint32_t, ((uint8_t *)t47));
            uint8_t t49 = ((t46 == t48));
            if (t49) {
                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                uint32_t t51 = gm_l3;
                uint8_t t52 = ((t50 == t51));
                gm_l12 = t52;
            } else {
                gm_l12 = ((uint8_t)0);
            }
            uint8_t t53 = gm_l12;
            gm_l10 = t53;
        }
        uint8_t t54 = gm_l10;
        uint8_t t55 = (uint8_t)!t54;
        gm_l8 = t55;
    }
    uint8_t t56 = gm_l8;
    if (t56) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t57 = gm_l0;
    void * t58 = gm_l1;
    uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)t58));
    uint64_t t60 = gm_f_reads_of_oo1uoas(t57, t59);
    uint8_t t61 = (!(t60 == ((uint64_t)2ULL)));
    if (t61) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t62 = gm_l0;
        uint32_t t63 = gm_l3;
        uint8_t t64 = gm_f_is_fixed_vce74sm(t62, t63);
        gm_l13 = t64;
    }
    uint8_t t65 = gm_l13;
    if (t65) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t66 = gm_l0;
    uint32_t t67 = gm_l3;
    gm_tnbj29n9esf70 t68 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t66, t67, ((uint32_t)0ULL)));
    gm_l5 = t68;
    void * t69 = gm_l0;
    void * t70 = gm_l0;
    void * t71 = gm_l1;
    uint32_t t72 = GM_LD(uint32_t, ((uint8_t *)t71));
    uint32_t t73 = gm_f_at_start_0otvdso(t70, t72);
    gm_tnbj29n9esf70 t74 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t69, t73, ((uint32_t)0ULL)));
    gm_l6 = t74;
    gm_tnbj29n9esf70 t75 = gm_l5;
    gm_tnbj29n9esf70 t76 = GM_LD(gm_tnbj29n9esf70, ((uint8_t *)gm_cc7le0gq85n));
    uint8_t t77 = (gm_eq6v4d8iuf5n(((uint8_t *)&t75), ((uint8_t *)&t76)));
    if (t77) {
        gm_l14 = ((uint8_t)1);
    } else {
        gm_tnbj29n9esf70 t78 = gm_l6;
        gm_tnbj29n9esf70 t79 = GM_LD(gm_tnbj29n9esf70, ((uint8_t *)gm_cc7le0gq85n));
        uint8_t t80 = (gm_eq6v4d8iuf5n(((uint8_t *)&t78), ((uint8_t *)&t79)));
        gm_l14 = t80;
    }
    uint8_t t81 = gm_l14;
    if (t81) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t82 = gm_l1;
    uint32_t t83 = gm_l3;
    GM_ST(uint32_t, (((uint8_t *)t82) + 12), t83);
    void * t84 = gm_l1;
    uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
    GM_ST(uint32_t, (((uint8_t *)t84) + 16), t85);
    void * t86 = gm_l1;
    gm_t9qkh0rsooc8d t87;
    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t86) + 8), t87);
    void * t88 = gm_l0;
    void * t89 = (void *)(((uint8_t *)t88) + 584);
    void * t90 = gm_l1;
    uint32_t t91 = GM_LD(uint32_t, ((uint8_t *)t90));
    int64_t t92 = GM_LD(int64_t, ((uint8_t *)&gm_l5));
    int64_t t93 = GM_LD(int64_t, ((uint8_t *)&gm_l6));
    int64_t t94 = (t92 < t93 ? t92 : t93);
    int64_t t95 = GM_LD(int64_t, (((uint8_t *)&gm_l5) + 8));
    int64_t t96 = GM_LD(int64_t, (((uint8_t *)&gm_l6) + 8));
    int64_t t97 = (t95 > t96 ? t95 : t96);
    gm_tnbj29n9esf70 t98;
    GM_ST(int64_t, ((uint8_t *)&t98 + 0), t94);
    GM_ST(int64_t, ((uint8_t *)&t98 + 8), t97);
    gm_b0_1 t99 = gm_f_put_t9h4ms4_s8bq5vr((void *)NULL, cx, NULL, t89, t91, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) uint8_t gm_f_is_pick_8rqqp1d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_is_pick_8rqqp1d F;
    void * gm_l0; /* z */
    void * gm_l1; /* s */
    uint32_t gm_l3; /* x */
    gm_tnbj29n9esf70 gm_l5; /* r */
    gm_tnbj29n9esf70 gm_l6; /* q */
    GM_STACK_CHECK(&F, 539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l1;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 4));
        gm_f_view_ur5of0j((void *)&F.l2, t2, t4);
    }
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
    uint8_t t7 = (uint8_t)(!(t6 == ((uint8_t)37ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)37ULL));
    if (t7) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        void * t10 = gm_l1;
        uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)t10));
        uint8_t t12 = ((t9 == t11));
        uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        void * t14 = gm_l1;
        uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)t14));
        uint8_t t16 = ((t13 == t15));
        uint8_t t17 = ((t12 == t16));
        gm_l7 = t17;
    }
    uint8_t t18 = gm_l7;
    if (t18) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
    void * t20 = gm_l1;
    uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)t20));
    uint8_t t22 = ((t19 == t21));
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        gm_l3 = t23;
    } else {
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_l3 = t24;
    }
    {
        void * t25 = gm_l0;
        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
        gm_f_view_ur5of0j((void *)&F.l4, t25, t26);
    }
    gm_t9qkh0rsooc8d t27 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
    uint8_t t29 = (uint8_t)(!(t28 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t30;
    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)35ULL));
    if (t29) {
        gm_l9 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
        gm_t9qkh0rsooc8d t32;
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0ULL));
        gm_t9qkh0rsooc8d t33;
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)1ULL));
        gm_t0am46iohlpol t34;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t32);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t33);
        uint8_t t35 = 0;
        if (gm_eqa1ut6jr0fc(((uint8_t *)&t34) + 0, ((uint8_t *)&t31))) t35 = 1;
        if (gm_eqa1ut6jr0fc(((uint8_t *)&t34) + 1, ((uint8_t *)&t31))) t35 = 1;
        uint8_t t36 = (uint8_t)(t35);
        gm_l9 = t36;
    }
    uint8_t t37 = gm_l9;
    if (t37) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
        void * t39 = gm_l1;
        uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)t39));
        uint8_t t41 = ((t38 == t40));
        if (t41) {
            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            uint32_t t43 = gm_l3;
            uint8_t t44 = ((t42 == t43));
            gm_l11 = t44;
        } else {
            gm_l11 = ((uint8_t)0);
        }
        uint8_t t45 = gm_l11;
        if (t45) {
            gm_l10 = ((uint8_t)1);
        } else {
            uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            void * t47 = gm_l1;
            uint32_t t48 = GM_LD(uint32_t, ((uint8_t *)t47));
            uint8_t t49 = ((t46 == t48));
            if (t49) {
                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                uint32_t t51 = gm_l3;
                uint8_t t52 = ((t50 == t51));
                gm_l12 = t52;
            } else {
                gm_l12 = ((uint8_t)0);
            }
            uint8_t t53 = gm_l12;
            gm_l10 = t53;
        }
        uint8_t t54 = gm_l10;
        uint8_t t55 = (uint8_t)!t54;
        gm_l8 = t55;
    }
    uint8_t t56 = gm_l8;
    if (t56) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t57 = gm_l0;
    void * t58 = gm_l1;
    uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)t58));
    uint64_t t60 = gm_f_reads_of_oo1uoas(t57, t59);
    uint8_t t61 = (!(t60 == ((uint64_t)2ULL)));
    if (t61) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t62 = gm_l0;
        uint32_t t63 = gm_l3;
        uint8_t t64 = gm_f_is_fixed_vce74sm(t62, t63);
        gm_l13 = t64;
    }
    uint8_t t65 = gm_l13;
    if (t65) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t66 = gm_l0;
    uint32_t t67 = gm_l3;
    gm_tnbj29n9esf70 t68 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t66, t67, ((uint32_t)0ULL)));
    gm_l5 = t68;
    void * t69 = gm_l0;
    void * t70 = gm_l0;
    void * t71 = gm_l1;
    uint32_t t72 = GM_LD(uint32_t, ((uint8_t *)t71));
    uint32_t t73 = gm_f_at_start_0otvdso(t70, t72);
    gm_tnbj29n9esf70 t74 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t69, t73, ((uint32_t)0ULL)));
    gm_l6 = t74;
    gm_tnbj29n9esf70 t75 = gm_l5;
    gm_tnbj29n9esf70 t76 = GM_LD(gm_tnbj29n9esf70, ((uint8_t *)gm_cc7le0gq85n));
    uint8_t t77 = (gm_eq6v4d8iuf5n(((uint8_t *)&t75), ((uint8_t *)&t76)));
    if (t77) {
        gm_l14 = ((uint8_t)1);
    } else {
        gm_tnbj29n9esf70 t78 = gm_l6;
        gm_tnbj29n9esf70 t79 = GM_LD(gm_tnbj29n9esf70, ((uint8_t *)gm_cc7le0gq85n));
        uint8_t t80 = (gm_eq6v4d8iuf5n(((uint8_t *)&t78), ((uint8_t *)&t79)));
        gm_l14 = t80;
    }
    uint8_t t81 = gm_l14;
    if (t81) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t82 = gm_l1;
    uint32_t t83 = gm_l3;
    GM_ST(uint32_t, (((uint8_t *)t82) + 12), t83);
    void * t84 = gm_l1;
    uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
    GM_ST(uint32_t, (((uint8_t *)t84) + 16), t85);
    void * t86 = gm_l1;
    gm_t9qkh0rsooc8d t87;
    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t86) + 8), t87);
    void * t88 = gm_l0;
    void * t89 = (void *)(((uint8_t *)t88) + 584);
    void * t90 = gm_l1;
    uint32_t t91 = GM_LD(uint32_t, ((uint8_t *)t90));
    int64_t t92 = GM_LD(int64_t, ((uint8_t *)&gm_l5));
    int64_t t93 = GM_LD(int64_t, ((uint8_t *)&gm_l6));
    int64_t t94 = (t92 < t93 ? t92 : t93);
    int64_t t95 = GM_LD(int64_t, (((uint8_t *)&gm_l5) + 8));
    int64_t t96 = GM_LD(int64_t, (((uint8_t *)&gm_l6) + 8));
    int64_t t97 = (t95 > t96 ? t95 : t96);
    gm_tnbj29n9esf70 t98;
    GM_ST(int64_t, ((uint8_t *)&t98 + 0), t94);
    GM_ST(int64_t, ((uint8_t *)&t98 + 8), t97);
    gm_b0_1 t99 = gm_f_put_t9h4ms4_sso7d0d((void *)NULL, cx, NULL, t89, t91, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
extern __attribute__((aligned(4))) uint8_t gm_f_is_tested_b4nbo6c(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_wide_h4viaqh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_is_wide_h4viaqh F;
    void * gm_l0; /* z */
    void * gm_l1; /* s */
    void * gm_l2; /* f */
    uint32_t gm_l3; /* v */
    uint64_t gm_l4; /* reads */
    gm_t9qkh0rsooc8d gm_l5; /* ty */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tnbj29n9esf70 gm_l9; /* r */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* need */
    GM_STACK_CHECK(&F, 1028u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint32_t gm_l15;
    uint32_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, ((uint8_t *)t21));
        gm_l2 = t22;
        void * t23 = gm_l1;
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t23) + 4));
        gm_l3 = t24;
        gm_l4 = ((uint64_t)1ULL);
        gm_t9qkh0rsooc8d t25;
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)7ULL));
        gm_l5 = t25;
        gm_l7 = ((uint64_t)0ULL);
        gm_l6 = ((uint64_t)6ULL);
        {
            for (;;) {
                {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = gm_l6;
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        void * t29 = gm_l0;
                                        uint32_t t30 = gm_l3;
                                        gm_f_view_ur5of0j((void *)&F.l8, t29, t30);
                                        {
                                            {
                                                uint32_t t31 = gm_l3;
                                                void * t32 = gm_l1;
                                                uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t32) + 4));
                                                uint8_t t34 = (!(t31 == t33));
                                                if (!t34) {
                                                    goto gm_lb7;
                                                }
                                                void * t35 = gm_l0;
                                                uint32_t t36 = gm_l3;
                                                uint64_t t37 = gm_f_reads_of_oo1uoas(t35, t36);
                                                uint8_t t38 = (!(t37 == ((uint64_t)1ULL)));
                                                if (!t38) {
                                                    goto gm_lb7;
                                                }
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
gm_lb7:;
                                        }
gm_lb6:;
                                        {
                                            {
                                                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)29ULL));
                                                if (!t40) {
                                                    goto gm_lb9;
                                                }
                                                gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                uint64_t t42 = gm_f_mt_size_9s6dhbq(t41);
                                                uint8_t t43 = (t42 < ((uint64_t)4ULL));
                                                if (t43) {
                                                    gm_l12 = ((uint8_t)1);
                                                } else {
                                                    gm_t9qkh0rsooc8d t44 = gm_l5;
                                                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&t44) + 0));
                                                    uint8_t t46 = (uint8_t)(!(t45 == ((uint8_t)7ULL)));
                                                    gm_t9qkh0rsooc8d t47;
                                                    GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
                                                    gm_l12 = t46;
                                                }
                                                uint8_t t48 = gm_l12;
                                                if (t48) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                gm_l5 = t49;
                                                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                gm_l3 = t50;
                                                goto gm_lb8;
                                            }
gm_lb9:;
                                            {
                                                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)37ULL));
                                                if (!t52) {
                                                    goto gm_lb10;
                                                }
                                                void * t53 = gm_l1;
                                                uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t53) + 16));
                                                uint8_t t55 = (!(t54 == ((uint32_t)4294967295ULL)));
                                                if (t55) {
                                                    gm_l14 = ((uint8_t)1);
                                                } else {
                                                    uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    void * t57 = gm_l1;
                                                    uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)t57));
                                                    uint8_t t59 = ((t56 == t58));
                                                    uint32_t t60 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                    void * t61 = gm_l1;
                                                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)t61));
                                                    uint8_t t63 = ((t60 == t62));
                                                    uint8_t t64 = ((t59 == t63));
                                                    gm_l14 = t64;
                                                }
                                                uint8_t t65 = gm_l14;
                                                if (t65) {
                                                    gm_l13 = ((uint8_t)1);
                                                } else {
                                                    void * t66 = gm_l2;
                                                    uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    uint8_t t68 = gm_f_is_bool_val_svuae7k(t66, t67, ((uint32_t)0ULL));
                                                    uint8_t t69 = (uint8_t)!t68;
                                                    gm_l13 = t69;
                                                }
                                                uint8_t t70 = gm_l13;
                                                if (t70) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                uint64_t t71 = gm_l4;
                                                uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                                                if (o73) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 357, 17);
                                                uint64_t t74 = r72;
                                                gm_l4 = t74;
                                                void * t75 = gm_l1;
                                                uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                void * t77 = gm_l1;
                                                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)t77));
                                                uint8_t t79 = ((t76 == t78));
                                                if (t79) {
                                                    void * t80 = gm_l0;
                                                    uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    uint32_t t82 = gm_f_negated_l0fc37b((void *)NULL, cx, NULL, t80, t81);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l15 = t82;
                                                } else {
                                                    uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    gm_l15 = t83;
                                                }
                                                uint32_t t84 = gm_l15;
                                                GM_ST(uint32_t, (((uint8_t *)t75) + 16), t84);
                                                uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                void * t86 = gm_l1;
                                                uint32_t t87 = GM_LD(uint32_t, ((uint8_t *)t86));
                                                uint8_t t88 = ((t85 == t87));
                                                if (t88) {
                                                    uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                    gm_l16 = t89;
                                                } else {
                                                    uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    gm_l16 = t90;
                                                }
                                                uint32_t t91 = gm_l16;
                                                gm_l3 = t91;
                                                goto gm_lb8;
                                            }
gm_lb10:;
                                            {
                                                {
                                                    {
                                                        uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                        uint8_t t93 = (uint8_t)(t92 == ((uint8_t)9ULL));
                                                        if (!t93) {
                                                            goto gm_lb13;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    {
                                                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                        uint8_t t95 = (uint8_t)(t94 == ((uint8_t)39ULL));
                                                        if (!t95) {
                                                            goto gm_lb14;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb14:;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                uint8_t t97 = ((t96 == ((uint32_t)4294967295ULL)));
                                                if (t97) {
                                                    void * t98 = gm_l1;
                                                    void * t99 = gm_l0;
                                                    gm_t9qkh0rsooc8d t100 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                    gm_t9qkh0rsooc8d t101 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                    gm_t9qkh0rsooc8d t102 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                    int64_t t103 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 32));
                                                    gm_t9qkh0rsooc8d t104;
                                                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                                                    gm_tv02ib90236ti t105;
                                                    GM_ST(uint8_t, (uint8_t *)&t105 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t105 + 6, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t105 + 28, 0);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 0), t104);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 1), t100);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 2), t101);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 3), t102);
                                                    GM_ST(uint8_t, ((uint8_t *)&t105 + 4), ((uint8_t)1ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 8), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 12), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 16), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 20), ((uint32_t)0ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 24), ((uint32_t)0ULL));
                                                    GM_ST(int64_t, ((uint8_t *)&t105 + 32), t103);
                                                    uint32_t t106 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t99, &t105);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    GM_ST(uint32_t, (((uint8_t *)t98) + 12), t106);
                                                } else {
                                                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    void * t108 = gm_l1;
                                                    uint32_t t109 = GM_LD(uint32_t, ((uint8_t *)t108));
                                                    uint8_t t110 = ((t107 == t109));
                                                    if (t110) {
                                                        void * t111 = gm_l1;
                                                        uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        GM_ST(uint32_t, (((uint8_t *)t111) + 12), t112);
                                                    } else {
                                                        uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        void * t114 = gm_l1;
                                                        uint32_t t115 = GM_LD(uint32_t, ((uint8_t *)t114));
                                                        uint8_t t116 = ((t113 == t115));
                                                        if (t116) {
                                                            void * t117 = gm_l1;
                                                            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                            GM_ST(uint32_t, (((uint8_t *)t117) + 12), t118);
                                                        } else {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    }
                                                }
                                                {
                                                    {
                                                        uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        uint8_t t120 = ((t119 == ((uint32_t)4294967295ULL)));
                                                        if (!t120) {
                                                            goto gm_lb16;
                                                        }
                                                        uint32_t t121 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                        void * t122 = gm_l1;
                                                        uint32_t t123 = GM_LD(uint32_t, ((uint8_t *)t122));
                                                        uint8_t t124 = (!(t121 == t123));
                                                        if (!t124) {
                                                            goto gm_lb16;
                                                        }
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
gm_lb16:;
                                                }
gm_lb15:;
                                                void * t125 = gm_l1;
                                                uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t125) + 12));
                                                void * t127 = gm_l1;
                                                uint32_t t128 = GM_LD(uint32_t, ((uint8_t *)t127));
                                                uint8_t t129 = ((t126 == t128));
                                                if (t129) {
                                                    gm_l17 = ((uint8_t)1);
                                                } else {
                                                    void * t130 = gm_l0;
                                                    void * t131 = gm_l1;
                                                    uint32_t t132 = GM_LD(uint32_t, ((uint8_t *)t131));
                                                    uint64_t t133 = gm_f_reads_of_oo1uoas(t130, t132);
                                                    uint64_t t134 = gm_l4;
                                                    uint8_t t135 = (!(t133 == t134));
                                                    gm_l17 = t135;
                                                }
                                                uint8_t t136 = gm_l17;
                                                if (t136) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                void * t137 = gm_l0;
                                                void * t138 = gm_l1;
                                                uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t138) + 12));
                                                gm_tnbj29n9esf70 t140 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t137, t139, ((uint32_t)0ULL)));
                                                gm_l9 = t140;
                                                void * t141 = gm_l1;
                                                int64_t t142 = GM_LD(int64_t, ((uint8_t *)&gm_l9));
                                                uint8_t t143 = (t142 < ((int64_t)0LL));
                                                GM_ST(uint8_t, (((uint8_t *)t141) + 22), t143);
                                                gm_tnbj29n9esf70 t144 = gm_l9;
                                                void * t145 = gm_l1;
                                                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t145) + 22));
                                                uint8_t t147 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t144), ((uint64_t)32ULL), t146);
                                                uint8_t t148 = (uint8_t)!t147;
                                                if (t148) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                gm_t9qkh0rsooc8d t149 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l8));
                                                uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&t149) + 0));
                                                uint8_t t151 = (uint8_t)((t150 == ((uint8_t)39ULL)));
                                                gm_t9qkh0rsooc8d t152;
                                                GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)39ULL));
                                                if (t151) {
                                                    void * t153 = gm_l1;
                                                    gm_t9qkh0rsooc8d t154 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t153) + 20), t154);
                                                    void * t155 = gm_l1;
                                                    gm_t9qkh0rsooc8d t156 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 3));
                                                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t155) + 21), t156);
                                                    gm_t9qkh0rsooc8d t157 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                    uint64_t t158 = gm_f_mt_size_9s6dhbq(t157);
                                                    uint8_t t159 = (t158 < ((uint64_t)4ULL));
                                                    if (t159) {
                                                        gm_l18 = ((uint8_t)1);
                                                    } else {
                                                        gm_tnbj29n9esf70 t160 = gm_l9;
                                                        gm_t9qkh0rsooc8d t161 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                        uint64_t t162 = gm_f_mt_size_9s6dhbq(t161);
                                                        uint64_t r163; bool o164 = __builtin_mul_overflow(t162, ((uint64_t)4ULL), &r163);
                                                        if (o164) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 372, 61);
                                                        uint64_t t165 = r163;
                                                        uint8_t t166 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t160), t165, ((uint8_t)1));
                                                        uint8_t t167 = (uint8_t)!t166;
                                                        gm_l18 = t167;
                                                    }
                                                    uint8_t t168 = gm_l18;
                                                    if (t168) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    void * t169 = gm_l0;
                                                    gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)t169) + 504));
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                                                    uint32_t t172 = gm_l3;
                                                    gm_tf5srh4mp4b3i t173 = gm_f_index_of_41b084m(t171, t172);
                                                    gm_l19 = t173;
                                                    uint8_t t174 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                                    if (t174) {
                                                        uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                                        gm_l10 = t175;
                                                    } else {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    void * t176 = gm_l0;
                                                    void * t177 = (void *)(((uint8_t *)t176) + 504);
                                                    uint64_t t178 = gm_l10;
                                                    uint32_t t179 = gm_f_remove_10muhi8(t177, t178);
                                                }
                                                gm_t9qkh0rsooc8d t180 = gm_l5;
                                                uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&t180) + 0));
                                                uint8_t t182 = (uint8_t)((t181 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t183;
                                                GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)7ULL));
                                                if (t182) {
                                                    void * t184 = gm_l0;
                                                    void * t185 = GM_LD(void *, (((uint8_t *)t184) + 1048));
                                                    uint64_t t186 = GM_LD(uint64_t, ((((uint8_t *)t184) + 1048) + 8));
                                                    void * t187 = gm_l1;
                                                    uint32_t t188 = GM_LD(uint32_t, ((uint8_t *)t187));
                                                    if ((uintptr_t)t188 >= (uintptr_t)(t186)) gm_trap_index((uintptr_t)t188, t186, gm_srcegq43u5q468e, 376, 46);
                                                    uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)t185) + (uintptr_t)t188 * 1));
                                                    uint64_t t190 = (uint64_t)t189;
                                                    uint64_t t191 = (t190 > ((uint64_t)33ULL) ? t190 : ((uint64_t)33ULL));
                                                    gm_l11 = t191;
                                                } else {
                                                    gm_t9qkh0rsooc8d t192 = gm_l5;
                                                    uint64_t t193 = gm_f_mt_size_9s6dhbq(t192);
                                                    uint64_t r194; bool o195 = __builtin_mul_overflow(t193, ((uint64_t)8ULL), &r194);
                                                    if (o195) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 376, 74);
                                                    uint64_t t196 = r194;
                                                    gm_l11 = t196;
                                                }
                                                {
                                                    {
                                                        gm_t9qkh0rsooc8d t197 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l8));
                                                        uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&t197) + 0));
                                                        uint8_t t199 = (uint8_t)((t198 == ((uint8_t)9ULL)));
                                                        if (!t199) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_tnbj29n9esf70 t200 = gm_l9;
                                                        void * t201 = gm_l1;
                                                        uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)t201) + 22));
                                                        gm_t9qkh0rsooc8d t203;
                                                        GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)9ULL));
                                                        uint8_t t204 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t200), ((uint64_t)32ULL), t202);
                                                        if (!t204) {
                                                            goto gm_lb18;
                                                        }
                                                        uint64_t t205 = gm_l11;
                                                        uint8_t t206 = (t205 <= ((uint64_t)32ULL));
                                                        if (!t206) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_tnbj29n9esf70 t207 = gm_l9;
                                                        void * t208 = gm_l1;
                                                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)t208) + 22));
                                                        uint8_t t210 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t207), ((uint64_t)16ULL), t209);
                                                        uint8_t t211 = (uint8_t)!t210;
                                                        if (!t211) {
                                                            goto gm_lb18;
                                                        }
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                void * t212 = gm_l1;
                                                gm_t9qkh0rsooc8d t213;
                                                GM_ST(uint8_t, ((uint8_t *)&t213 + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t212) + 8), t213);
                                                F.ret = ((uint8_t)1);
                                                goto gm_fret;
                                            }
gm_lb11:;
                                            {
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
gm_lb19:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 349, 9);
                                        }
gm_lb8:;
                                    }
                                    {
                                        goto gm_lb4;
                                    }
                                }
gm_lb5:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 346, 5);
                            }
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    uint64_t t214 = gm_l7;
                    uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t215;
                }
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)0);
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
__attribute__((aligned(4))) uint8_t gm_f_is_wide_h4viaqh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_is_wide_h4viaqh F;
    void * gm_l0; /* z */
    void * gm_l1; /* s */
    void * gm_l2; /* f */
    uint32_t gm_l3; /* v */
    uint64_t gm_l4; /* reads */
    gm_t9qkh0rsooc8d gm_l5; /* ty */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tnbj29n9esf70 gm_l9; /* r */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* need */
    GM_STACK_CHECK(&F, 1028u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint32_t gm_l15;
    uint32_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, ((uint8_t *)t21));
        gm_l2 = t22;
        void * t23 = gm_l1;
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t23) + 4));
        gm_l3 = t24;
        gm_l4 = ((uint64_t)1ULL);
        gm_t9qkh0rsooc8d t25;
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)7ULL));
        gm_l5 = t25;
        gm_l7 = ((uint64_t)0ULL);
        gm_l6 = ((uint64_t)6ULL);
        {
            for (;;) {
                {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = gm_l6;
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        void * t29 = gm_l0;
                                        uint32_t t30 = gm_l3;
                                        gm_f_view_ur5of0j((void *)&F.l8, t29, t30);
                                        {
                                            {
                                                uint32_t t31 = gm_l3;
                                                void * t32 = gm_l1;
                                                uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t32) + 4));
                                                uint8_t t34 = (!(t31 == t33));
                                                if (!t34) {
                                                    goto gm_lb7;
                                                }
                                                void * t35 = gm_l0;
                                                uint32_t t36 = gm_l3;
                                                uint64_t t37 = gm_f_reads_of_oo1uoas(t35, t36);
                                                uint8_t t38 = (!(t37 == ((uint64_t)1ULL)));
                                                if (!t38) {
                                                    goto gm_lb7;
                                                }
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
gm_lb7:;
                                        }
gm_lb6:;
                                        {
                                            {
                                                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)29ULL));
                                                if (!t40) {
                                                    goto gm_lb9;
                                                }
                                                gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                uint64_t t42 = gm_f_mt_size_9s6dhbq(t41);
                                                uint8_t t43 = (t42 < ((uint64_t)4ULL));
                                                if (t43) {
                                                    gm_l12 = ((uint8_t)1);
                                                } else {
                                                    gm_t9qkh0rsooc8d t44 = gm_l5;
                                                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&t44) + 0));
                                                    uint8_t t46 = (uint8_t)(!(t45 == ((uint8_t)7ULL)));
                                                    gm_t9qkh0rsooc8d t47;
                                                    GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
                                                    gm_l12 = t46;
                                                }
                                                uint8_t t48 = gm_l12;
                                                if (t48) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                gm_l5 = t49;
                                                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                gm_l3 = t50;
                                                goto gm_lb8;
                                            }
gm_lb9:;
                                            {
                                                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)37ULL));
                                                if (!t52) {
                                                    goto gm_lb10;
                                                }
                                                void * t53 = gm_l1;
                                                uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t53) + 16));
                                                uint8_t t55 = (!(t54 == ((uint32_t)4294967295ULL)));
                                                if (t55) {
                                                    gm_l14 = ((uint8_t)1);
                                                } else {
                                                    uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    void * t57 = gm_l1;
                                                    uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)t57));
                                                    uint8_t t59 = ((t56 == t58));
                                                    uint32_t t60 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                    void * t61 = gm_l1;
                                                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)t61));
                                                    uint8_t t63 = ((t60 == t62));
                                                    uint8_t t64 = ((t59 == t63));
                                                    gm_l14 = t64;
                                                }
                                                uint8_t t65 = gm_l14;
                                                if (t65) {
                                                    gm_l13 = ((uint8_t)1);
                                                } else {
                                                    void * t66 = gm_l2;
                                                    uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    uint8_t t68 = gm_f_is_bool_val_svuae7k(t66, t67, ((uint32_t)0ULL));
                                                    uint8_t t69 = (uint8_t)!t68;
                                                    gm_l13 = t69;
                                                }
                                                uint8_t t70 = gm_l13;
                                                if (t70) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                uint64_t t71 = gm_l4;
                                                uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                                                if (o73) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 357, 17);
                                                uint64_t t74 = r72;
                                                gm_l4 = t74;
                                                void * t75 = gm_l1;
                                                uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                void * t77 = gm_l1;
                                                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)t77));
                                                uint8_t t79 = ((t76 == t78));
                                                if (t79) {
                                                    void * t80 = gm_l0;
                                                    uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    uint32_t t82 = gm_f_negated_l0fc37b_s8bq5vr((void *)NULL, cx, NULL, t80, t81);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l15 = t82;
                                                } else {
                                                    uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    gm_l15 = t83;
                                                }
                                                uint32_t t84 = gm_l15;
                                                GM_ST(uint32_t, (((uint8_t *)t75) + 16), t84);
                                                uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                void * t86 = gm_l1;
                                                uint32_t t87 = GM_LD(uint32_t, ((uint8_t *)t86));
                                                uint8_t t88 = ((t85 == t87));
                                                if (t88) {
                                                    uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                    gm_l16 = t89;
                                                } else {
                                                    uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    gm_l16 = t90;
                                                }
                                                uint32_t t91 = gm_l16;
                                                gm_l3 = t91;
                                                goto gm_lb8;
                                            }
gm_lb10:;
                                            {
                                                {
                                                    {
                                                        uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                        uint8_t t93 = (uint8_t)(t92 == ((uint8_t)9ULL));
                                                        if (!t93) {
                                                            goto gm_lb13;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    {
                                                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                        uint8_t t95 = (uint8_t)(t94 == ((uint8_t)39ULL));
                                                        if (!t95) {
                                                            goto gm_lb14;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb14:;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                uint8_t t97 = ((t96 == ((uint32_t)4294967295ULL)));
                                                if (t97) {
                                                    void * t98 = gm_l1;
                                                    void * t99 = gm_l0;
                                                    gm_t9qkh0rsooc8d t100 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                    gm_t9qkh0rsooc8d t101 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                    gm_t9qkh0rsooc8d t102 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                    int64_t t103 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 32));
                                                    gm_t9qkh0rsooc8d t104;
                                                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                                                    gm_tv02ib90236ti t105;
                                                    GM_ST(uint8_t, (uint8_t *)&t105 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t105 + 6, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t105 + 28, 0);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 0), t104);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 1), t100);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 2), t101);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 3), t102);
                                                    GM_ST(uint8_t, ((uint8_t *)&t105 + 4), ((uint8_t)1ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 8), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 12), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 16), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 20), ((uint32_t)0ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 24), ((uint32_t)0ULL));
                                                    GM_ST(int64_t, ((uint8_t *)&t105 + 32), t103);
                                                    uint32_t t106 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t99, &t105);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    GM_ST(uint32_t, (((uint8_t *)t98) + 12), t106);
                                                } else {
                                                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    void * t108 = gm_l1;
                                                    uint32_t t109 = GM_LD(uint32_t, ((uint8_t *)t108));
                                                    uint8_t t110 = ((t107 == t109));
                                                    if (t110) {
                                                        void * t111 = gm_l1;
                                                        uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        GM_ST(uint32_t, (((uint8_t *)t111) + 12), t112);
                                                    } else {
                                                        uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        void * t114 = gm_l1;
                                                        uint32_t t115 = GM_LD(uint32_t, ((uint8_t *)t114));
                                                        uint8_t t116 = ((t113 == t115));
                                                        if (t116) {
                                                            void * t117 = gm_l1;
                                                            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                            GM_ST(uint32_t, (((uint8_t *)t117) + 12), t118);
                                                        } else {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    }
                                                }
                                                {
                                                    {
                                                        uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        uint8_t t120 = ((t119 == ((uint32_t)4294967295ULL)));
                                                        if (!t120) {
                                                            goto gm_lb16;
                                                        }
                                                        uint32_t t121 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                        void * t122 = gm_l1;
                                                        uint32_t t123 = GM_LD(uint32_t, ((uint8_t *)t122));
                                                        uint8_t t124 = (!(t121 == t123));
                                                        if (!t124) {
                                                            goto gm_lb16;
                                                        }
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
gm_lb16:;
                                                }
gm_lb15:;
                                                void * t125 = gm_l1;
                                                uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t125) + 12));
                                                void * t127 = gm_l1;
                                                uint32_t t128 = GM_LD(uint32_t, ((uint8_t *)t127));
                                                uint8_t t129 = ((t126 == t128));
                                                if (t129) {
                                                    gm_l17 = ((uint8_t)1);
                                                } else {
                                                    void * t130 = gm_l0;
                                                    void * t131 = gm_l1;
                                                    uint32_t t132 = GM_LD(uint32_t, ((uint8_t *)t131));
                                                    uint64_t t133 = gm_f_reads_of_oo1uoas(t130, t132);
                                                    uint64_t t134 = gm_l4;
                                                    uint8_t t135 = (!(t133 == t134));
                                                    gm_l17 = t135;
                                                }
                                                uint8_t t136 = gm_l17;
                                                if (t136) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                void * t137 = gm_l0;
                                                void * t138 = gm_l1;
                                                uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t138) + 12));
                                                gm_tnbj29n9esf70 t140 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t137, t139, ((uint32_t)0ULL)));
                                                gm_l9 = t140;
                                                void * t141 = gm_l1;
                                                int64_t t142 = GM_LD(int64_t, ((uint8_t *)&gm_l9));
                                                uint8_t t143 = (t142 < ((int64_t)0LL));
                                                GM_ST(uint8_t, (((uint8_t *)t141) + 22), t143);
                                                gm_tnbj29n9esf70 t144 = gm_l9;
                                                void * t145 = gm_l1;
                                                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t145) + 22));
                                                uint8_t t147 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t144), ((uint64_t)32ULL), t146);
                                                uint8_t t148 = (uint8_t)!t147;
                                                if (t148) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                gm_t9qkh0rsooc8d t149 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l8));
                                                uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&t149) + 0));
                                                uint8_t t151 = (uint8_t)((t150 == ((uint8_t)39ULL)));
                                                gm_t9qkh0rsooc8d t152;
                                                GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)39ULL));
                                                if (t151) {
                                                    void * t153 = gm_l1;
                                                    gm_t9qkh0rsooc8d t154 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t153) + 20), t154);
                                                    void * t155 = gm_l1;
                                                    gm_t9qkh0rsooc8d t156 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 3));
                                                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t155) + 21), t156);
                                                    gm_t9qkh0rsooc8d t157 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                    uint64_t t158 = gm_f_mt_size_9s6dhbq(t157);
                                                    uint8_t t159 = (t158 < ((uint64_t)4ULL));
                                                    if (t159) {
                                                        gm_l18 = ((uint8_t)1);
                                                    } else {
                                                        gm_tnbj29n9esf70 t160 = gm_l9;
                                                        gm_t9qkh0rsooc8d t161 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                        uint64_t t162 = gm_f_mt_size_9s6dhbq(t161);
                                                        uint64_t r163; bool o164 = __builtin_mul_overflow(t162, ((uint64_t)4ULL), &r163);
                                                        if (o164) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 372, 61);
                                                        uint64_t t165 = r163;
                                                        uint8_t t166 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t160), t165, ((uint8_t)1));
                                                        uint8_t t167 = (uint8_t)!t166;
                                                        gm_l18 = t167;
                                                    }
                                                    uint8_t t168 = gm_l18;
                                                    if (t168) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    void * t169 = gm_l0;
                                                    gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)t169) + 504));
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                                                    uint32_t t172 = gm_l3;
                                                    gm_tf5srh4mp4b3i t173 = gm_f_index_of_41b084m(t171, t172);
                                                    gm_l19 = t173;
                                                    uint8_t t174 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                                    if (t174) {
                                                        uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                                        gm_l10 = t175;
                                                    } else {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    void * t176 = gm_l0;
                                                    void * t177 = (void *)(((uint8_t *)t176) + 504);
                                                    uint64_t t178 = gm_l10;
                                                    uint32_t t179 = gm_f_remove_10muhi8(t177, t178);
                                                }
                                                gm_t9qkh0rsooc8d t180 = gm_l5;
                                                uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&t180) + 0));
                                                uint8_t t182 = (uint8_t)((t181 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t183;
                                                GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)7ULL));
                                                if (t182) {
                                                    void * t184 = gm_l0;
                                                    void * t185 = GM_LD(void *, (((uint8_t *)t184) + 1048));
                                                    uint64_t t186 = GM_LD(uint64_t, ((((uint8_t *)t184) + 1048) + 8));
                                                    void * t187 = gm_l1;
                                                    uint32_t t188 = GM_LD(uint32_t, ((uint8_t *)t187));
                                                    if ((uintptr_t)t188 >= (uintptr_t)(t186)) gm_trap_index((uintptr_t)t188, t186, gm_srcegq43u5q468e, 376, 46);
                                                    uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)t185) + (uintptr_t)t188 * 1));
                                                    uint64_t t190 = (uint64_t)t189;
                                                    uint64_t t191 = (t190 > ((uint64_t)33ULL) ? t190 : ((uint64_t)33ULL));
                                                    gm_l11 = t191;
                                                } else {
                                                    gm_t9qkh0rsooc8d t192 = gm_l5;
                                                    uint64_t t193 = gm_f_mt_size_9s6dhbq(t192);
                                                    uint64_t r194; bool o195 = __builtin_mul_overflow(t193, ((uint64_t)8ULL), &r194);
                                                    if (o195) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 376, 74);
                                                    uint64_t t196 = r194;
                                                    gm_l11 = t196;
                                                }
                                                {
                                                    {
                                                        gm_t9qkh0rsooc8d t197 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l8));
                                                        uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&t197) + 0));
                                                        uint8_t t199 = (uint8_t)((t198 == ((uint8_t)9ULL)));
                                                        if (!t199) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_tnbj29n9esf70 t200 = gm_l9;
                                                        void * t201 = gm_l1;
                                                        uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)t201) + 22));
                                                        gm_t9qkh0rsooc8d t203;
                                                        GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)9ULL));
                                                        uint8_t t204 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t200), ((uint64_t)32ULL), t202);
                                                        if (!t204) {
                                                            goto gm_lb18;
                                                        }
                                                        uint64_t t205 = gm_l11;
                                                        uint8_t t206 = (t205 <= ((uint64_t)32ULL));
                                                        if (!t206) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_tnbj29n9esf70 t207 = gm_l9;
                                                        void * t208 = gm_l1;
                                                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)t208) + 22));
                                                        uint8_t t210 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t207), ((uint64_t)16ULL), t209);
                                                        uint8_t t211 = (uint8_t)!t210;
                                                        if (!t211) {
                                                            goto gm_lb18;
                                                        }
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                void * t212 = gm_l1;
                                                gm_t9qkh0rsooc8d t213;
                                                GM_ST(uint8_t, ((uint8_t *)&t213 + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t212) + 8), t213);
                                                F.ret = ((uint8_t)1);
                                                goto gm_fret;
                                            }
gm_lb11:;
                                            {
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
gm_lb19:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 349, 9);
                                        }
gm_lb8:;
                                    }
                                    {
                                        goto gm_lb4;
                                    }
                                }
gm_lb5:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 346, 5);
                            }
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    uint64_t t214 = gm_l7;
                    uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t215;
                }
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)0);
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
__attribute__((aligned(4))) uint8_t gm_f_is_wide_h4viaqh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_is_wide_h4viaqh F;
    void * gm_l0; /* z */
    void * gm_l1; /* s */
    void * gm_l2; /* f */
    uint32_t gm_l3; /* v */
    uint64_t gm_l4; /* reads */
    gm_t9qkh0rsooc8d gm_l5; /* ty */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tnbj29n9esf70 gm_l9; /* r */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* need */
    GM_STACK_CHECK(&F, 1028u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint32_t gm_l15;
    uint32_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, ((uint8_t *)t21));
        gm_l2 = t22;
        void * t23 = gm_l1;
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t23) + 4));
        gm_l3 = t24;
        gm_l4 = ((uint64_t)1ULL);
        gm_t9qkh0rsooc8d t25;
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)7ULL));
        gm_l5 = t25;
        gm_l7 = ((uint64_t)0ULL);
        gm_l6 = ((uint64_t)6ULL);
        {
            for (;;) {
                {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = gm_l6;
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        void * t29 = gm_l0;
                                        uint32_t t30 = gm_l3;
                                        gm_f_view_ur5of0j((void *)&F.l8, t29, t30);
                                        {
                                            {
                                                uint32_t t31 = gm_l3;
                                                void * t32 = gm_l1;
                                                uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t32) + 4));
                                                uint8_t t34 = (!(t31 == t33));
                                                if (!t34) {
                                                    goto gm_lb7;
                                                }
                                                void * t35 = gm_l0;
                                                uint32_t t36 = gm_l3;
                                                uint64_t t37 = gm_f_reads_of_oo1uoas(t35, t36);
                                                uint8_t t38 = (!(t37 == ((uint64_t)1ULL)));
                                                if (!t38) {
                                                    goto gm_lb7;
                                                }
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
gm_lb7:;
                                        }
gm_lb6:;
                                        {
                                            {
                                                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)29ULL));
                                                if (!t40) {
                                                    goto gm_lb9;
                                                }
                                                gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                uint64_t t42 = gm_f_mt_size_9s6dhbq(t41);
                                                uint8_t t43 = (t42 < ((uint64_t)4ULL));
                                                if (t43) {
                                                    gm_l12 = ((uint8_t)1);
                                                } else {
                                                    gm_t9qkh0rsooc8d t44 = gm_l5;
                                                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&t44) + 0));
                                                    uint8_t t46 = (uint8_t)(!(t45 == ((uint8_t)7ULL)));
                                                    gm_t9qkh0rsooc8d t47;
                                                    GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
                                                    gm_l12 = t46;
                                                }
                                                uint8_t t48 = gm_l12;
                                                if (t48) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                gm_l5 = t49;
                                                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                gm_l3 = t50;
                                                goto gm_lb8;
                                            }
gm_lb9:;
                                            {
                                                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)37ULL));
                                                if (!t52) {
                                                    goto gm_lb10;
                                                }
                                                void * t53 = gm_l1;
                                                uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t53) + 16));
                                                uint8_t t55 = (!(t54 == ((uint32_t)4294967295ULL)));
                                                if (t55) {
                                                    gm_l14 = ((uint8_t)1);
                                                } else {
                                                    uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    void * t57 = gm_l1;
                                                    uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)t57));
                                                    uint8_t t59 = ((t56 == t58));
                                                    uint32_t t60 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                    void * t61 = gm_l1;
                                                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)t61));
                                                    uint8_t t63 = ((t60 == t62));
                                                    uint8_t t64 = ((t59 == t63));
                                                    gm_l14 = t64;
                                                }
                                                uint8_t t65 = gm_l14;
                                                if (t65) {
                                                    gm_l13 = ((uint8_t)1);
                                                } else {
                                                    void * t66 = gm_l2;
                                                    uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    uint8_t t68 = gm_f_is_bool_val_svuae7k(t66, t67, ((uint32_t)0ULL));
                                                    uint8_t t69 = (uint8_t)!t68;
                                                    gm_l13 = t69;
                                                }
                                                uint8_t t70 = gm_l13;
                                                if (t70) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                uint64_t t71 = gm_l4;
                                                uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                                                if (o73) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 357, 17);
                                                uint64_t t74 = r72;
                                                gm_l4 = t74;
                                                void * t75 = gm_l1;
                                                uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                void * t77 = gm_l1;
                                                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)t77));
                                                uint8_t t79 = ((t76 == t78));
                                                if (t79) {
                                                    void * t80 = gm_l0;
                                                    uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    uint32_t t82 = gm_f_negated_l0fc37b_sso7d0d((void *)NULL, cx, NULL, t80, t81);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l15 = t82;
                                                } else {
                                                    uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 16));
                                                    gm_l15 = t83;
                                                }
                                                uint32_t t84 = gm_l15;
                                                GM_ST(uint32_t, (((uint8_t *)t75) + 16), t84);
                                                uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                void * t86 = gm_l1;
                                                uint32_t t87 = GM_LD(uint32_t, ((uint8_t *)t86));
                                                uint8_t t88 = ((t85 == t87));
                                                if (t88) {
                                                    uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                    gm_l16 = t89;
                                                } else {
                                                    uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    gm_l16 = t90;
                                                }
                                                uint32_t t91 = gm_l16;
                                                gm_l3 = t91;
                                                goto gm_lb8;
                                            }
gm_lb10:;
                                            {
                                                {
                                                    {
                                                        uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                        uint8_t t93 = (uint8_t)(t92 == ((uint8_t)9ULL));
                                                        if (!t93) {
                                                            goto gm_lb13;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    {
                                                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                                        uint8_t t95 = (uint8_t)(t94 == ((uint8_t)39ULL));
                                                        if (!t95) {
                                                            goto gm_lb14;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb14:;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                uint8_t t97 = ((t96 == ((uint32_t)4294967295ULL)));
                                                if (t97) {
                                                    void * t98 = gm_l1;
                                                    void * t99 = gm_l0;
                                                    gm_t9qkh0rsooc8d t100 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                    gm_t9qkh0rsooc8d t101 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                    gm_t9qkh0rsooc8d t102 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                    int64_t t103 = GM_LD(int64_t, (((uint8_t *)&F.l8) + 32));
                                                    gm_t9qkh0rsooc8d t104;
                                                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                                                    gm_tv02ib90236ti t105;
                                                    GM_ST(uint8_t, (uint8_t *)&t105 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t105 + 6, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t105 + 28, 0);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 0), t104);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 1), t100);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 2), t101);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t105 + 3), t102);
                                                    GM_ST(uint8_t, ((uint8_t *)&t105 + 4), ((uint8_t)1ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 8), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 12), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 16), ((uint32_t)4294967295ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 20), ((uint32_t)0ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 24), ((uint32_t)0ULL));
                                                    GM_ST(int64_t, ((uint8_t *)&t105 + 32), t103);
                                                    uint32_t t106 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t99, &t105);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    GM_ST(uint32_t, (((uint8_t *)t98) + 12), t106);
                                                } else {
                                                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                    void * t108 = gm_l1;
                                                    uint32_t t109 = GM_LD(uint32_t, ((uint8_t *)t108));
                                                    uint8_t t110 = ((t107 == t109));
                                                    if (t110) {
                                                        void * t111 = gm_l1;
                                                        uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        GM_ST(uint32_t, (((uint8_t *)t111) + 12), t112);
                                                    } else {
                                                        uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        void * t114 = gm_l1;
                                                        uint32_t t115 = GM_LD(uint32_t, ((uint8_t *)t114));
                                                        uint8_t t116 = ((t113 == t115));
                                                        if (t116) {
                                                            void * t117 = gm_l1;
                                                            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                            GM_ST(uint32_t, (((uint8_t *)t117) + 12), t118);
                                                        } else {
                                                            F.ret = ((uint8_t)0);
                                                            goto gm_fret;
                                                        }
                                                    }
                                                }
                                                {
                                                    {
                                                        uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 12));
                                                        uint8_t t120 = ((t119 == ((uint32_t)4294967295ULL)));
                                                        if (!t120) {
                                                            goto gm_lb16;
                                                        }
                                                        uint32_t t121 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                                                        void * t122 = gm_l1;
                                                        uint32_t t123 = GM_LD(uint32_t, ((uint8_t *)t122));
                                                        uint8_t t124 = (!(t121 == t123));
                                                        if (!t124) {
                                                            goto gm_lb16;
                                                        }
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
gm_lb16:;
                                                }
gm_lb15:;
                                                void * t125 = gm_l1;
                                                uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t125) + 12));
                                                void * t127 = gm_l1;
                                                uint32_t t128 = GM_LD(uint32_t, ((uint8_t *)t127));
                                                uint8_t t129 = ((t126 == t128));
                                                if (t129) {
                                                    gm_l17 = ((uint8_t)1);
                                                } else {
                                                    void * t130 = gm_l0;
                                                    void * t131 = gm_l1;
                                                    uint32_t t132 = GM_LD(uint32_t, ((uint8_t *)t131));
                                                    uint64_t t133 = gm_f_reads_of_oo1uoas(t130, t132);
                                                    uint64_t t134 = gm_l4;
                                                    uint8_t t135 = (!(t133 == t134));
                                                    gm_l17 = t135;
                                                }
                                                uint8_t t136 = gm_l17;
                                                if (t136) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                void * t137 = gm_l0;
                                                void * t138 = gm_l1;
                                                uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t138) + 12));
                                                gm_tnbj29n9esf70 t140 = GM_CONV(gm_tnbj29n9esf70, gm_f_range_of_3ff22im(t137, t139, ((uint32_t)0ULL)));
                                                gm_l9 = t140;
                                                void * t141 = gm_l1;
                                                int64_t t142 = GM_LD(int64_t, ((uint8_t *)&gm_l9));
                                                uint8_t t143 = (t142 < ((int64_t)0LL));
                                                GM_ST(uint8_t, (((uint8_t *)t141) + 22), t143);
                                                gm_tnbj29n9esf70 t144 = gm_l9;
                                                void * t145 = gm_l1;
                                                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t145) + 22));
                                                uint8_t t147 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t144), ((uint64_t)32ULL), t146);
                                                uint8_t t148 = (uint8_t)!t147;
                                                if (t148) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                gm_t9qkh0rsooc8d t149 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l8));
                                                uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&t149) + 0));
                                                uint8_t t151 = (uint8_t)((t150 == ((uint8_t)39ULL)));
                                                gm_t9qkh0rsooc8d t152;
                                                GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)39ULL));
                                                if (t151) {
                                                    void * t153 = gm_l1;
                                                    gm_t9qkh0rsooc8d t154 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t153) + 20), t154);
                                                    void * t155 = gm_l1;
                                                    gm_t9qkh0rsooc8d t156 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 3));
                                                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t155) + 21), t156);
                                                    gm_t9qkh0rsooc8d t157 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                    uint64_t t158 = gm_f_mt_size_9s6dhbq(t157);
                                                    uint8_t t159 = (t158 < ((uint64_t)4ULL));
                                                    if (t159) {
                                                        gm_l18 = ((uint8_t)1);
                                                    } else {
                                                        gm_tnbj29n9esf70 t160 = gm_l9;
                                                        gm_t9qkh0rsooc8d t161 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l8) + 1));
                                                        uint64_t t162 = gm_f_mt_size_9s6dhbq(t161);
                                                        uint64_t r163; bool o164 = __builtin_mul_overflow(t162, ((uint64_t)4ULL), &r163);
                                                        if (o164) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 372, 61);
                                                        uint64_t t165 = r163;
                                                        uint8_t t166 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t160), t165, ((uint8_t)1));
                                                        uint8_t t167 = (uint8_t)!t166;
                                                        gm_l18 = t167;
                                                    }
                                                    uint8_t t168 = gm_l18;
                                                    if (t168) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    void * t169 = gm_l0;
                                                    gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)t169) + 504));
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                                                    uint32_t t172 = gm_l3;
                                                    gm_tf5srh4mp4b3i t173 = gm_f_index_of_41b084m(t171, t172);
                                                    gm_l19 = t173;
                                                    uint8_t t174 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                                    if (t174) {
                                                        uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                                        gm_l10 = t175;
                                                    } else {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    void * t176 = gm_l0;
                                                    void * t177 = (void *)(((uint8_t *)t176) + 504);
                                                    uint64_t t178 = gm_l10;
                                                    uint32_t t179 = gm_f_remove_10muhi8(t177, t178);
                                                }
                                                gm_t9qkh0rsooc8d t180 = gm_l5;
                                                uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&t180) + 0));
                                                uint8_t t182 = (uint8_t)((t181 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t183;
                                                GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)7ULL));
                                                if (t182) {
                                                    void * t184 = gm_l0;
                                                    void * t185 = GM_LD(void *, (((uint8_t *)t184) + 1048));
                                                    uint64_t t186 = GM_LD(uint64_t, ((((uint8_t *)t184) + 1048) + 8));
                                                    void * t187 = gm_l1;
                                                    uint32_t t188 = GM_LD(uint32_t, ((uint8_t *)t187));
                                                    if ((uintptr_t)t188 >= (uintptr_t)(t186)) gm_trap_index((uintptr_t)t188, t186, gm_srcegq43u5q468e, 376, 46);
                                                    uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)t185) + (uintptr_t)t188 * 1));
                                                    uint64_t t190 = (uint64_t)t189;
                                                    uint64_t t191 = (t190 > ((uint64_t)33ULL) ? t190 : ((uint64_t)33ULL));
                                                    gm_l11 = t191;
                                                } else {
                                                    gm_t9qkh0rsooc8d t192 = gm_l5;
                                                    uint64_t t193 = gm_f_mt_size_9s6dhbq(t192);
                                                    uint64_t r194; bool o195 = __builtin_mul_overflow(t193, ((uint64_t)8ULL), &r194);
                                                    if (o195) gm_trap("integer overflow in `*`", gm_srcegq43u5q468e, 376, 74);
                                                    uint64_t t196 = r194;
                                                    gm_l11 = t196;
                                                }
                                                {
                                                    {
                                                        gm_t9qkh0rsooc8d t197 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l8));
                                                        uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&t197) + 0));
                                                        uint8_t t199 = (uint8_t)((t198 == ((uint8_t)9ULL)));
                                                        if (!t199) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_tnbj29n9esf70 t200 = gm_l9;
                                                        void * t201 = gm_l1;
                                                        uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)t201) + 22));
                                                        gm_t9qkh0rsooc8d t203;
                                                        GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)9ULL));
                                                        uint8_t t204 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t200), ((uint64_t)32ULL), t202);
                                                        if (!t204) {
                                                            goto gm_lb18;
                                                        }
                                                        uint64_t t205 = gm_l11;
                                                        uint8_t t206 = (t205 <= ((uint64_t)32ULL));
                                                        if (!t206) {
                                                            goto gm_lb18;
                                                        }
                                                        gm_tnbj29n9esf70 t207 = gm_l9;
                                                        void * t208 = gm_l1;
                                                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)t208) + 22));
                                                        uint8_t t210 = gm_f_in_lanes_oab4iar(GM_CONV(gm_csssvru8fpqlpu, t207), ((uint64_t)16ULL), t209);
                                                        uint8_t t211 = (uint8_t)!t210;
                                                        if (!t211) {
                                                            goto gm_lb18;
                                                        }
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                void * t212 = gm_l1;
                                                gm_t9qkh0rsooc8d t213;
                                                GM_ST(uint8_t, ((uint8_t *)&t213 + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t212) + 8), t213);
                                                F.ret = ((uint8_t)1);
                                                goto gm_fret;
                                            }
gm_lb11:;
                                            {
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
gm_lb19:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 349, 9);
                                        }
gm_lb8:;
                                    }
                                    {
                                        goto gm_lb4;
                                    }
                                }
gm_lb5:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 346, 5);
                            }
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    uint64_t t214 = gm_l7;
                    uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t215;
                }
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)0);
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
inline __attribute__((aligned(4))) uint32_t gm_f_negated_l0fc37b(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_negated_l0fc37b F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)35ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3));
        gm_t9qkh0rsooc8d t9 = gm_f_negate_cc_31ktj0u(t8);
        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3), t9);
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t10, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t11;
        goto gm_fret;
    }
    {
        void * t12 = gm_l0;
        gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t16 = gm_l1;
        gm_t9qkh0rsooc8d t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)14ULL));
        gm_tv02ib90236ti t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 0), t17);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t13);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 2), t14);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 3), t15);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t16);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t18 + 32), ((int64_t)1LL));
        uint32_t t19 = gm_f_invent_icumm4c((void *)NULL, cx, NULL, t12, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t19;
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
inline __attribute__((aligned(4))) uint32_t gm_f_negated_l0fc37b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_negated_l0fc37b F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)35ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3));
        gm_t9qkh0rsooc8d t9 = gm_f_negate_cc_31ktj0u(t8);
        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3), t9);
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t10, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t11;
        goto gm_fret;
    }
    {
        void * t12 = gm_l0;
        gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t16 = gm_l1;
        gm_t9qkh0rsooc8d t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)14ULL));
        gm_tv02ib90236ti t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 0), t17);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t13);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 2), t14);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 3), t15);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t16);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t18 + 32), ((int64_t)1LL));
        uint32_t t19 = gm_f_invent_icumm4c_s8bq5vr((void *)NULL, cx, NULL, t12, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t19;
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
inline __attribute__((aligned(4))) uint32_t gm_f_negated_l0fc37b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_negated_l0fc37b F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)35ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)35ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3));
        gm_t9qkh0rsooc8d t9 = gm_f_negate_cc_31ktj0u(t8);
        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 3), t9);
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t10, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t11;
        goto gm_fret;
    }
    {
        void * t12 = gm_l0;
        gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t16 = gm_l1;
        gm_t9qkh0rsooc8d t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)14ULL));
        gm_tv02ib90236ti t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 0), t17);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t13);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 2), t14);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 3), t15);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t16);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t18 + 32), ((int64_t)1LL));
        uint32_t t19 = gm_f_invent_icumm4c_sso7d0d((void *)NULL, cx, NULL, t12, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t19;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_straight_iopmt00(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_note_straight_iopmt00 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 576u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_ttuei6b20gect gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t5) + 4));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)(!(t7 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    if (t8) {
        gm_l7 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
        uint8_t t12 = (uint8_t)(!(t11 == ((uint8_t)29ULL)));
        gm_t9qkh0rsooc8d t13;
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)29ULL));
        gm_l7 = t12;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        gm_l6 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 1));
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
        uint8_t t17 = (uint8_t)(!(t16 == ((uint8_t)5ULL)));
        gm_t9qkh0rsooc8d t18;
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)5ULL));
        gm_l6 = t17;
    }
    uint8_t t19 = gm_l6;
    if (t19) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint32_t t20 = gm_l1;
        void * t21 = gm_l0;
        void * t22 = gm_l0;
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t22) + 20));
        uint32_t t24 = gm_f_at_end_il7hk9v(t21, t23);
        uint8_t t25 = ((t20 == t24));
        gm_l5 = t25;
    }
    uint8_t t26 = gm_l5;
    if (t26) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t27 = gm_l0;
        uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_f_affine_mbovgtp((void *)&gm_l8, t27, t28, ((uint32_t)0ULL));
    }
    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l8))[64] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l8), 64);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    int64_t t30 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 48));
    uint8_t t31 = (!(t30 == ((int64_t)1LL)));
    if (t31) {
        gm_l10 = ((uint8_t)1);
    } else {
        int64_t t32 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 207, 35);
        int64_t t33 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
        uint8_t t34 = (t32 < t33);
        gm_l10 = t34;
    }
    uint8_t t35 = gm_l10;
    if (t35) {
        gm_l9 = ((uint8_t)1);
    } else {
        int64_t t36 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        uint8_t t37 = (t36 > ((int64_t)1073741824LL));
        gm_l9 = t37;
    }
    uint8_t t38 = gm_l9;
    if (t38) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t39 = gm_l0;
        void * t40 = (void *)(((uint8_t *)t39) + 968);
        gm_thukncdqfrg3l t41 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l3));
        gm_tfolnq7mlog4n t42;
        GM_ST(uint32_t, (uint8_t *)&t42 + 68, 0);
        GM_ST(uint8_t, (uint8_t *)&t42 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 84, 0);
        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t42 + 0), t41);
        GM_ST(uint32_t, ((uint8_t *)&t42 + 64), ((uint32_t)4294967295ULL));
        GM_ST(int64_t, ((uint8_t *)&t42 + 72), ((int64_t)0LL));
        GM_ST(uint8_t, ((uint8_t *)&t42 + 80), ((uint8_t)1));
        gm_b0_1 t43 = gm_f_push_6fomkur((void *)NULL, cx, NULL, t40, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t44 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
    uint8_t t45 = (t44 < ((int64_t)0LL));
    if (t45) {
        {
            memmove(((uint8_t *)&F.l4), ((uint8_t *)&F.l3), 64);
        }
        GM_ST(int64_t, (((uint8_t *)&F.l4) + 56), ((int64_t)0LL));
        {
            void * t46 = gm_l0;
            void * t47 = (void *)(((uint8_t *)t46) + 1008);
            int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
            if (t48 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 212, 40);
            int64_t t49 = (int64_t)((uint64_t)0 - (uint64_t)t48);
            gm_thukncdqfrg3l t50 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l4));
            gm_tl899ol21htlr t51;
            GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t51 + 0), t50);
            GM_ST(int64_t, ((uint8_t *)&t51 + 64), t49);
            gm_b0_1 t52 = gm_f_push_61b25nh((void *)NULL, cx, NULL, t47, &t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 648);
    uint32_t t55 = gm_l1;
    gm_b0_1 t56 = gm_f_put_v6g5pup((void *)NULL, cx, NULL, t54, t55, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_straight_iopmt00_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_note_straight_iopmt00 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 576u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_ttuei6b20gect gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t5) + 4));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)(!(t7 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    if (t8) {
        gm_l7 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
        uint8_t t12 = (uint8_t)(!(t11 == ((uint8_t)29ULL)));
        gm_t9qkh0rsooc8d t13;
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)29ULL));
        gm_l7 = t12;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        gm_l6 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 1));
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
        uint8_t t17 = (uint8_t)(!(t16 == ((uint8_t)5ULL)));
        gm_t9qkh0rsooc8d t18;
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)5ULL));
        gm_l6 = t17;
    }
    uint8_t t19 = gm_l6;
    if (t19) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint32_t t20 = gm_l1;
        void * t21 = gm_l0;
        void * t22 = gm_l0;
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t22) + 20));
        uint32_t t24 = gm_f_at_end_il7hk9v(t21, t23);
        uint8_t t25 = ((t20 == t24));
        gm_l5 = t25;
    }
    uint8_t t26 = gm_l5;
    if (t26) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t27 = gm_l0;
        uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_f_affine_mbovgtp((void *)&gm_l8, t27, t28, ((uint32_t)0ULL));
    }
    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l8))[64] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l8), 64);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    int64_t t30 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 48));
    uint8_t t31 = (!(t30 == ((int64_t)1LL)));
    if (t31) {
        gm_l10 = ((uint8_t)1);
    } else {
        int64_t t32 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 207, 35);
        int64_t t33 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
        uint8_t t34 = (t32 < t33);
        gm_l10 = t34;
    }
    uint8_t t35 = gm_l10;
    if (t35) {
        gm_l9 = ((uint8_t)1);
    } else {
        int64_t t36 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        uint8_t t37 = (t36 > ((int64_t)1073741824LL));
        gm_l9 = t37;
    }
    uint8_t t38 = gm_l9;
    if (t38) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t39 = gm_l0;
        void * t40 = (void *)(((uint8_t *)t39) + 968);
        gm_thukncdqfrg3l t41 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l3));
        gm_tfolnq7mlog4n t42;
        GM_ST(uint32_t, (uint8_t *)&t42 + 68, 0);
        GM_ST(uint8_t, (uint8_t *)&t42 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 84, 0);
        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t42 + 0), t41);
        GM_ST(uint32_t, ((uint8_t *)&t42 + 64), ((uint32_t)4294967295ULL));
        GM_ST(int64_t, ((uint8_t *)&t42 + 72), ((int64_t)0LL));
        GM_ST(uint8_t, ((uint8_t *)&t42 + 80), ((uint8_t)1));
        gm_b0_1 t43 = gm_f_push_6fomkur_s8bq5vr((void *)NULL, cx, NULL, t40, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t44 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
    uint8_t t45 = (t44 < ((int64_t)0LL));
    if (t45) {
        {
            memmove(((uint8_t *)&F.l4), ((uint8_t *)&F.l3), 64);
        }
        GM_ST(int64_t, (((uint8_t *)&F.l4) + 56), ((int64_t)0LL));
        {
            void * t46 = gm_l0;
            void * t47 = (void *)(((uint8_t *)t46) + 1008);
            int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
            if (t48 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 212, 40);
            int64_t t49 = (int64_t)((uint64_t)0 - (uint64_t)t48);
            gm_thukncdqfrg3l t50 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l4));
            gm_tl899ol21htlr t51;
            GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t51 + 0), t50);
            GM_ST(int64_t, ((uint8_t *)&t51 + 64), t49);
            gm_b0_1 t52 = gm_f_push_61b25nh_s8bq5vr((void *)NULL, cx, NULL, t47, &t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 648);
    uint32_t t55 = gm_l1;
    gm_b0_1 t56 = gm_f_put_v6g5pup_s8bq5vr((void *)NULL, cx, NULL, t54, t55, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_straight_iopmt00_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_note_straight_iopmt00 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 576u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_ttuei6b20gect gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_f_view_ur5of0j((void *)&F.l2, t2, t3);
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t5) + 4));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)(!(t7 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    if (t8) {
        gm_l7 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
        uint8_t t12 = (uint8_t)(!(t11 == ((uint8_t)29ULL)));
        gm_t9qkh0rsooc8d t13;
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)29ULL));
        gm_l7 = t12;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        gm_l6 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 1));
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
        uint8_t t17 = (uint8_t)(!(t16 == ((uint8_t)5ULL)));
        gm_t9qkh0rsooc8d t18;
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)5ULL));
        gm_l6 = t17;
    }
    uint8_t t19 = gm_l6;
    if (t19) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint32_t t20 = gm_l1;
        void * t21 = gm_l0;
        void * t22 = gm_l0;
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t22) + 20));
        uint32_t t24 = gm_f_at_end_il7hk9v(t21, t23);
        uint8_t t25 = ((t20 == t24));
        gm_l5 = t25;
    }
    uint8_t t26 = gm_l5;
    if (t26) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t27 = gm_l0;
        uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        gm_f_affine_mbovgtp((void *)&gm_l8, t27, t28, ((uint32_t)0ULL));
    }
    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l8))[64] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l8), 64);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    int64_t t30 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 48));
    uint8_t t31 = (!(t30 == ((int64_t)1LL)));
    if (t31) {
        gm_l10 = ((uint8_t)1);
    } else {
        int64_t t32 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        if (((int64_t)1073741824LL) == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 207, 35);
        int64_t t33 = (int64_t)((uint64_t)0 - (uint64_t)((int64_t)1073741824LL));
        uint8_t t34 = (t32 < t33);
        gm_l10 = t34;
    }
    uint8_t t35 = gm_l10;
    if (t35) {
        gm_l9 = ((uint8_t)1);
    } else {
        int64_t t36 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
        uint8_t t37 = (t36 > ((int64_t)1073741824LL));
        gm_l9 = t37;
    }
    uint8_t t38 = gm_l9;
    if (t38) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t39 = gm_l0;
        void * t40 = (void *)(((uint8_t *)t39) + 968);
        gm_thukncdqfrg3l t41 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l3));
        gm_tfolnq7mlog4n t42;
        GM_ST(uint32_t, (uint8_t *)&t42 + 68, 0);
        GM_ST(uint8_t, (uint8_t *)&t42 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 84, 0);
        GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t42 + 0), t41);
        GM_ST(uint32_t, ((uint8_t *)&t42 + 64), ((uint32_t)4294967295ULL));
        GM_ST(int64_t, ((uint8_t *)&t42 + 72), ((int64_t)0LL));
        GM_ST(uint8_t, ((uint8_t *)&t42 + 80), ((uint8_t)1));
        gm_b0_1 t43 = gm_f_push_6fomkur_sso7d0d((void *)NULL, cx, NULL, t40, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t44 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
    uint8_t t45 = (t44 < ((int64_t)0LL));
    if (t45) {
        {
            memmove(((uint8_t *)&F.l4), ((uint8_t *)&F.l3), 64);
        }
        GM_ST(int64_t, (((uint8_t *)&F.l4) + 56), ((int64_t)0LL));
        {
            void * t46 = gm_l0;
            void * t47 = (void *)(((uint8_t *)t46) + 1008);
            int64_t t48 = GM_LD(int64_t, (((uint8_t *)&F.l3) + 56));
            if (t48 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcegq43u5q468e, 212, 40);
            int64_t t49 = (int64_t)((uint64_t)0 - (uint64_t)t48);
            gm_thukncdqfrg3l t50 = GM_LD(gm_thukncdqfrg3l, ((uint8_t *)&F.l4));
            gm_tl899ol21htlr t51;
            GM_ST(gm_thukncdqfrg3l, ((uint8_t *)&t51 + 0), t50);
            GM_ST(int64_t, ((uint8_t *)&t51 + 64), t49);
            gm_b0_1 t52 = gm_f_push_61b25nh_sso7d0d((void *)NULL, cx, NULL, t47, &t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 648);
    uint32_t t55 = gm_l1;
    gm_b0_1 t56 = gm_f_put_v6g5pup_sso7d0d((void *)NULL, cx, NULL, t54, t55, ((uint8_t)1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_reads_ahead_8pr9tps(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_reads_ahead_8pr9tps F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 888) + 8));
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 888) + 8));
        uint8_t t12 = (t11 > ((uint64_t)4ULL));
        gm_l4 = t12;
    }
    uint8_t t13 = gm_l4;
    if (t13) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 888));
    gm_l1 = t15;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l2;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t21 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t19) + (uintptr_t)t21 * 88), 88);
                        int64_t t22 = GM_LD(int64_t, ((((uint8_t *)&F.l3) + 8) + 48));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 72));
                        if (!((uint64_t)(t23) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcegq43u5q468e, 304, 46);
                        int64_t t24 = (int64_t)t23;
                        uint8_t t25 = (!(t22 == t24));
                        if (t25) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 304, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l2;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t27;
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
__attribute__((aligned(4))) uint64_t gm_f_reads_of_oo1uoas(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_reads_of_oo1uoas F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* x */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* v */
    gm_tnvjvq9sj1ue3 gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* y */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_tv5o6dr8l0us0 gm_l13; /* s */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* c */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* c */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l20;
    gm_tqs5p4n2tq19v gm_l21;
    gm_l2 = ((uint64_t)0ULL);
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 24));
    gm_l3 = t33;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t34 = gm_l4;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t36 = (t34 < t35);
            if (!t36) {
                goto gm_lb1;
            }
            {
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t39 = gm_l4;
                {
                    {
                        uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)t37) + (uintptr_t)t39 * 4));
                        gm_l5 = t40;
                        {
                            {
                                void * t41 = gm_l0;
                                void * t42 = (void *)(((uint8_t *)t41) + 824);
                                uint32_t t43 = gm_l5;
                                gm_tqs5p4n2tq19v t44 = gm_f_get_dk5gh28(t42, t43);
                                gm_l21 = t44;
                                {
                                    {
                                        uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l21))[1] != 0);
                                        if (t45) {
                                            goto gm_lb9;
                                        }
                                        gm_l20 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l20 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 318, 12);
                                }
gm_lb8:;
                                uint8_t t46 = gm_l20;
                                if (!t46) {
                                    goto gm_lb7;
                                }
                                void * t47 = gm_l0;
                                void * t48 = GM_LD(void *, ((uint8_t *)t47));
                                void * t49 = GM_LD(void *, (((uint8_t *)t48) + 8));
                                uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
                                uint32_t t51 = gm_l5;
                                if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srcegq43u5q468e, 318, 38);
                                gm_t9qkh0rsooc8d t52 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t49) + (uintptr_t)t51 * 40));
                                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&t52) + 0));
                                uint8_t t54 = (uint8_t)(!(t53 == ((uint8_t)44ULL)));
                                if (!t54) {
                                    goto gm_lb7;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t55 = gm_l0;
                        uint32_t t56 = gm_l5;
                        gm_f_view_ur5of0j((void *)&F.l6, t55, t56);
                        uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
                        uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 12));
                        uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 16));
                        gm_tnvjvq9sj1ue3 t60;
                        GM_ST(uint32_t, ((uint8_t *)&t60 + 0), t57);
                        GM_ST(uint32_t, ((uint8_t *)&t60 + 4), t58);
                        GM_ST(uint32_t, ((uint8_t *)&t60 + 8), t59);
                        gm_l7 = t60;
                        void * t61 = (void *)((uint8_t *)&gm_l7);
                        uint64_t t62 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(((uint8_t *)t61 + (uintptr_t)((uint64_t)0ULL) * 4)));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(t62));
                        gm_l8 = t63;
                        gm_l9 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t64 = gm_l9;
                                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t66 = (t64 < t65);
                                if (!t66) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t67 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t69 = gm_l9;
                                    {
                                        {
                                            uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)t67) + (uintptr_t)t69 * 4));
                                            gm_l10 = t70;
                                            uint32_t t71 = gm_l10;
                                            uint32_t t72 = gm_l1;
                                            uint8_t t73 = ((t71 == t72));
                                            if (t73) {
                                                uint64_t t74 = gm_l2;
                                                uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                                                if (o76) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 320, 54);
                                                uint64_t t77 = r75;
                                                gm_l2 = t77;
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 320, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t78 = gm_l9;
                                uint64_t t79 = (uint64_t)((uint64_t)t78 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t79;
                            }
                        }
gm_lb11:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 317, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t80 = gm_l4;
            uint64_t t81 = (uint64_t)((uint64_t)t80 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t81;
        }
    }
gm_lb1:;
    void * t82 = gm_l0;
    gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)t82) + 544));
    gm_l11 = t83;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t84 = gm_l12;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t86 = (t84 < t85);
            if (!t86) {
                goto gm_lb16;
            }
            {
                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t89 = gm_l12;
                {
                    {
                        memmove(((uint8_t *)&gm_l13), (((uint8_t *)t87) + (uintptr_t)t89 * 24), 24);
                        uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 4));
                        uint32_t t91 = gm_l1;
                        uint8_t t92 = ((t90 == t91));
                        if (t92) {
                            uint64_t t93 = gm_l2;
                            uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                            if (o95) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 322, 40);
                            uint64_t t96 = r94;
                            gm_l2 = t96;
                        }
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 322, 5);
                }
gm_lb19:;
            }
gm_lb18:;
            uint64_t t97 = gm_l12;
            uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t98;
        }
    }
gm_lb16:;
    void * t99 = gm_l0;
    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t99) + 424));
    gm_l14 = t100;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t101 = gm_l15;
            uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t103 = (t101 < t102);
            if (!t103) {
                goto gm_lb21;
            }
            {
                void * t104 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint64_t t106 = gm_l15;
                {
                    {
                        uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t106 * 4));
                        gm_l16 = t107;
                        uint32_t t108 = gm_l16;
                        uint32_t t109 = gm_l1;
                        uint8_t t110 = ((t108 == t109));
                        if (t110) {
                            uint64_t t111 = gm_l2;
                            uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)1ULL), &r112);
                            if (o113) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 323, 37);
                            uint64_t t114 = r112;
                            gm_l2 = t114;
                        }
                        goto gm_lb24;
                    }
gm_lb25:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 323, 5);
                }
gm_lb24:;
            }
gm_lb23:;
            uint64_t t115 = gm_l15;
            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t116;
        }
    }
gm_lb21:;
    void * t117 = gm_l0;
    gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)t117) + 464));
    gm_l17 = t118;
    gm_l18 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t119 = gm_l18;
            uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint8_t t121 = (t119 < t120);
            if (!t121) {
                goto gm_lb26;
            }
            {
                void * t122 = GM_LD(void *, ((uint8_t *)&gm_l17));
                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint64_t t124 = gm_l18;
                {
                    {
                        uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)t122) + (uintptr_t)t124 * 4));
                        gm_l19 = t125;
                        uint32_t t126 = gm_l19;
                        uint32_t t127 = gm_l1;
                        uint8_t t128 = ((t126 == t127));
                        if (t128) {
                            uint64_t t129 = gm_l2;
                            uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)1ULL), &r130);
                            if (o131) gm_trap("integer overflow in `+`", gm_srcegq43u5q468e, 324, 36);
                            uint64_t t132 = r130;
                            gm_l2 = t132;
                        }
                        goto gm_lb29;
                    }
gm_lb30:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 324, 5);
                }
gm_lb29:;
            }
gm_lb28:;
            uint64_t t133 = gm_l18;
            uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t134;
        }
    }
gm_lb26:;
    uint64_t t135 = gm_l2;
    F.ret = t135;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_settles_80egp13(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_settles_80egp13 F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    gm_tnvjvq9sj1ue3 gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* x */
    GM_STACK_CHECK(&F, 283u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    void * t11 = gm_l0;
    uint32_t t12 = gm_l1;
    gm_tv02ib90236ti t13;
    gm_f_view_ur5of0j((void *)&t13, t11, t12);
    F.l2 = t13;
    {
        {
            gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
            uint8_t t15 = gm_f_is_pure_ik3hok8(t14);
            uint8_t t16 = (uint8_t)!t15;
            if (!t16) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t17 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)39ULL));
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)40ULL));
            gm_t9qkh0rsooc8d t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)41ULL));
            gm_tk22flr9mh3ql t21;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 0), t18);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 1), t19);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 2), t20);
            uint8_t t22 = 0;
            if (gm_eqskds3peaki(((uint8_t *)&t21) + 0, ((uint8_t *)&t17))) t22 = 1;
            if (gm_eqskds3peaki(((uint8_t *)&t21) + 1, ((uint8_t *)&t17))) t22 = 1;
            if (gm_eqskds3peaki(((uint8_t *)&t21) + 2, ((uint8_t *)&t17))) t22 = 1;
            uint8_t t23 = (uint8_t)(t22);
            if (t23) {
                void * t24 = gm_l0;
                void * t25 = (void *)((uint8_t *)&F.l2);
                uint8_t t26 = gm_f_is_word_egsndlo(t24, t25);
                gm_l7 = t26;
            } else {
                gm_l7 = ((uint8_t)0);
            }
            uint8_t t27 = gm_l7;
            uint8_t t28 = (uint8_t)!t27;
            if (!t28) {
                goto gm_lb2;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t29 = (void *)((uint8_t *)&F.l2);
    uint8_t t30 = gm_f_is_remat_hp629pm(t29);
    if (t30) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
    uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
    gm_tnvjvq9sj1ue3 t34;
    GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t31);
    GM_ST(uint32_t, ((uint8_t *)&t34 + 4), t32);
    GM_ST(uint32_t, ((uint8_t *)&t34 + 8), t33);
    gm_l3 = t34;
    void * t35 = (void *)((uint8_t *)&gm_l3);
    uint64_t t36 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t35 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    gm_l4 = t37;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l5;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb3;
            }
            {
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t43 = gm_l5;
                {
                    {
                        uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                        gm_l6 = t44;
                        {
                            {
                                uint32_t t45 = gm_l6;
                                uint8_t t46 = (!(t45 == ((uint32_t)4294967295ULL)));
                                if (!t46) {
                                    goto gm_lb9;
                                }
                                void * t47 = gm_l0;
                                uint32_t t48 = gm_l6;
                                uint8_t t49 = gm_f_is_fixed_vce74sm(t47, t48);
                                uint8_t t50 = (uint8_t)!t49;
                                if (!t50) {
                                    goto gm_lb9;
                                }
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 197, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t51 = gm_l5;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t52;
        }
    }
gm_lb3:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_sort_out_cnk4snr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_sort_out_cnk4snr F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* f */
    gm_tv5o6dr8l0us0 gm_l3; /* s */
    GM_STACK_CHECK(&F, 213u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_l2 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 544));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 544) + 8));
    uint64_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcegq43u5q468e, 331, 10);
    memmove(((uint8_t *)&gm_l3), (((uint8_t *)t5) + (uintptr_t)t7 * 24), 24);
    void * t8 = gm_l2;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 8) + 8));
    uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcegq43u5q468e, 332, 20);
    gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t9) + (uintptr_t)t11 * 40) + 1));
    uint8_t t13 = gm_f_is_float_mt_r8s24bo(t12);
    if (t13) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t14 = gm_l0;
    void * t15 = (void *)((uint8_t *)&gm_l3);
    uint8_t t16 = gm_f_is_wide_h4viaqh((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t16) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t17 = gm_l0;
        void * t18 = (void *)((uint8_t *)&gm_l3);
        uint8_t t19 = gm_f_is_pick_8rqqp1d((void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t19;
    }
    uint8_t t20 = gm_l4;
    if (t20) {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 544));
        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 544) + 8));
        uint64_t t24 = gm_l1;
        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcegq43u5q468e, 334, 9);
        memmove((((uint8_t *)t22) + (uintptr_t)t24 * 24), ((uint8_t *)&gm_l3), 24);
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t25 = gm_l0;
    uint64_t t26 = gm_l1;
    uint8_t t27 = gm_f_is_sum_sf9rn7t((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_sort_out_cnk4snr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_sort_out_cnk4snr F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* f */
    gm_tv5o6dr8l0us0 gm_l3; /* s */
    GM_STACK_CHECK(&F, 213u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_l2 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 544));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 544) + 8));
    uint64_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcegq43u5q468e, 331, 10);
    memmove(((uint8_t *)&gm_l3), (((uint8_t *)t5) + (uintptr_t)t7 * 24), 24);
    void * t8 = gm_l2;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 8) + 8));
    uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcegq43u5q468e, 332, 20);
    gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t9) + (uintptr_t)t11 * 40) + 1));
    uint8_t t13 = gm_f_is_float_mt_r8s24bo(t12);
    if (t13) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t14 = gm_l0;
    void * t15 = (void *)((uint8_t *)&gm_l3);
    uint8_t t16 = gm_f_is_wide_h4viaqh_s8bq5vr((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t16) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t17 = gm_l0;
        void * t18 = (void *)((uint8_t *)&gm_l3);
        uint8_t t19 = gm_f_is_pick_8rqqp1d_s8bq5vr((void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t19;
    }
    uint8_t t20 = gm_l4;
    if (t20) {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 544));
        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 544) + 8));
        uint64_t t24 = gm_l1;
        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcegq43u5q468e, 334, 9);
        memmove((((uint8_t *)t22) + (uintptr_t)t24 * 24), ((uint8_t *)&gm_l3), 24);
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t25 = gm_l0;
    uint64_t t26 = gm_l1;
    uint8_t t27 = gm_f_is_sum_sf9rn7t_s8bq5vr((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_sort_out_cnk4snr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_sort_out_cnk4snr F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* f */
    gm_tv5o6dr8l0us0 gm_l3; /* s */
    GM_STACK_CHECK(&F, 213u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_l2 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 544));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 544) + 8));
    uint64_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcegq43u5q468e, 331, 10);
    memmove(((uint8_t *)&gm_l3), (((uint8_t *)t5) + (uintptr_t)t7 * 24), 24);
    void * t8 = gm_l2;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 8) + 8));
    uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcegq43u5q468e, 332, 20);
    gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t9) + (uintptr_t)t11 * 40) + 1));
    uint8_t t13 = gm_f_is_float_mt_r8s24bo(t12);
    if (t13) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t14 = gm_l0;
    void * t15 = (void *)((uint8_t *)&gm_l3);
    uint8_t t16 = gm_f_is_wide_h4viaqh_sso7d0d((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t16) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t17 = gm_l0;
        void * t18 = (void *)((uint8_t *)&gm_l3);
        uint8_t t19 = gm_f_is_pick_8rqqp1d_sso7d0d((void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t19;
    }
    uint8_t t20 = gm_l4;
    if (t20) {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 544));
        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 544) + 8));
        uint64_t t24 = gm_l1;
        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcegq43u5q468e, 334, 9);
        memmove((((uint8_t *)t22) + (uintptr_t)t24 * 24), ((uint8_t *)&gm_l3), 24);
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t25 = gm_l0;
    uint64_t t26 = gm_l1;
    uint8_t t27 = gm_f_is_sum_sf9rn7t_sso7d0d((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_stands_osap5j2(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_view_ur5of0j(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_ur5of0j F;
    void * gm_l0; /* z */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t3) + 8) + 8));
        uint32_t t6 = gm_l1;
        if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srcegq43u5q468e, 54, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t4) + (uintptr_t)t6 * 40), 40);
    }
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 232);
    uint64_t t9 = gm_f_len_0uv0g9s(t8);
    uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
    if (t10) {
        gm_l3 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
        uint8_t t13 = (uint8_t)((t12 == ((uint8_t)7ULL)));
        gm_t9qkh0rsooc8d t14;
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)7ULL));
        gm_l3 = t13;
    }
    uint8_t t15 = gm_l3;
    if (t15) {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
        goto gm_fdone;
    }
    uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t17 = (!(t16 == ((uint32_t)4294967295ULL)));
    if (t17) {
        void * t18 = gm_l0;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
        uint32_t t20 = gm_f_stands_osap5j2(t18, t19);
        GM_ST(uint32_t, (((uint8_t *)&F.l2) + 8), t20);
    }
    uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
    uint8_t t22 = (!(t21 == ((uint32_t)4294967295ULL)));
    if (t22) {
        void * t23 = gm_l0;
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 12));
        uint32_t t25 = gm_f_stands_osap5j2(t23, t24);
        GM_ST(uint32_t, (((uint8_t *)&F.l2) + 12), t25);
    }
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
    uint8_t t27 = (!(t26 == ((uint32_t)4294967295ULL)));
    if (t27) {
        void * t28 = gm_l0;
        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
        uint32_t t30 = gm_f_stands_osap5j2(t28, t29);
        GM_ST(uint32_t, (((uint8_t *)&F.l2) + 16), t30);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tv02ib90236ti gm_f_view_ur5of0j_c(void * a0, uint32_t a1) { gm_tv02ib90236ti gm_r; gm_f_view_ur5of0j(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_in7tp2t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_way_in7tp2t F;
    void * gm_l0; /* r */
    void * gm_l1; /* z */
    uint32_t gm_l2; /* p */
    uint32_t gm_l3; /* b */
    uint32_t gm_l5; /* cond */
    uint32_t gm_l6; /* c */
    uint8_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    uint8_t gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_t9805qtonbsag gm_l14;
    uint32_t gm_l15;
    void * t8 = gm_l1;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint32_t t10 = gm_l2;
    void * t11 = gm_f_terminator_vfgmu2g(t9, t10);
    memmove(((uint8_t *)&F.l4), ((uint8_t *)t11), 40);
    void * t12 = gm_l0;
    void * t13 = (void *)(((uint8_t *)t12) + 40);
    uint32_t t14 = gm_l2;
    gm_t9805qtonbsag t15 = gm_f_get_q3uemcr(t13, t14);
    gm_l8 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t16) {
        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l5 = t17;
    } else {
        gm_t9805qtonbsag t18;
        memset(&t18, 0, sizeof t18);
        F.ret = t18;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)72ULL)));
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)72ULL));
    if (t21) {
        uint32_t t23 = gm_l5;
        gm_t9805qtonbsag t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t24), t23);
        ((uint8_t *)&t24)[4] = 1;
        F.ret = t24;
        goto gm_fret;
    }
    void * t25 = gm_l0;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)t25));
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
    uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
    gm_tf5srh4mp4b3i t29 = gm_f_index_of_41b084m(t27, t28);
    gm_l11 = t29;
    {
        {
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
            if (t30) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 223, 8);
    }
gm_lb1:;
    uint8_t t31 = gm_l10;
    if (t31) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t32 = gm_l0;
        gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)t32));
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
        uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
        gm_tf5srh4mp4b3i t36 = gm_f_index_of_41b084m(t34, t35);
        gm_l13 = t36;
        {
            {
                uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                if (t37) {
                    goto gm_lb5;
                }
                gm_l12 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l12 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 223, 48);
        }
gm_lb4:;
        uint8_t t38 = gm_l12;
        gm_l9 = t38;
    }
    uint8_t t39 = gm_l9;
    if (t39) {
        uint32_t t40 = gm_l5;
        gm_t9805qtonbsag t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t41), t40);
        ((uint8_t *)&t41)[4] = 1;
        F.ret = t41;
        goto gm_fret;
    }
    void * t42 = gm_l0;
    void * t43 = (void *)(((uint8_t *)t42) + 104);
    uint32_t t44 = gm_l2;
    gm_t9805qtonbsag t45 = gm_f_get_q3uemcr(t43, t44);
    gm_l14 = t45;
    uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
    if (t46) {
        uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
        gm_l6 = t47;
    } else {
        gm_t9805qtonbsag t48;
        memset(&t48, 0, sizeof t48);
        F.ret = t48;
        goto gm_fret;
    }
    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
    uint32_t t50 = gm_l3;
    uint8_t t51 = ((t49 == t50));
    gm_l7 = t51;
    void * t52 = gm_l1;
    uint32_t t53 = gm_l5;
    uint8_t t54 = gm_l7;
    if (t54) {
        uint32_t t55 = gm_l6;
        gm_l15 = t55;
    } else {
        void * t56 = gm_l1;
        uint32_t t57 = gm_l6;
        uint32_t t58 = gm_f_negated_l0fc37b((void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t58;
    }
    uint32_t t59 = gm_l15;
    uint32_t t60 = gm_f_both_hold_0f1ucu0((void *)NULL, cx, NULL, t52, t53, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t61;
    GM_ST(uint8_t, (uint8_t *)&t61 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t61 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t61), t60);
    ((uint8_t *)&t61)[4] = 1;
    F.ret = t61;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_in7tp2t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_way_in7tp2t F;
    void * gm_l0; /* r */
    void * gm_l1; /* z */
    uint32_t gm_l2; /* p */
    uint32_t gm_l3; /* b */
    uint32_t gm_l5; /* cond */
    uint32_t gm_l6; /* c */
    uint8_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    uint8_t gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_t9805qtonbsag gm_l14;
    uint32_t gm_l15;
    void * t8 = gm_l1;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint32_t t10 = gm_l2;
    void * t11 = gm_f_terminator_vfgmu2g(t9, t10);
    memmove(((uint8_t *)&F.l4), ((uint8_t *)t11), 40);
    void * t12 = gm_l0;
    void * t13 = (void *)(((uint8_t *)t12) + 40);
    uint32_t t14 = gm_l2;
    gm_t9805qtonbsag t15 = gm_f_get_q3uemcr(t13, t14);
    gm_l8 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t16) {
        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l5 = t17;
    } else {
        gm_t9805qtonbsag t18;
        memset(&t18, 0, sizeof t18);
        F.ret = t18;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)72ULL)));
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)72ULL));
    if (t21) {
        uint32_t t23 = gm_l5;
        gm_t9805qtonbsag t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t24), t23);
        ((uint8_t *)&t24)[4] = 1;
        F.ret = t24;
        goto gm_fret;
    }
    void * t25 = gm_l0;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)t25));
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
    uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
    gm_tf5srh4mp4b3i t29 = gm_f_index_of_41b084m(t27, t28);
    gm_l11 = t29;
    {
        {
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
            if (t30) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 223, 8);
    }
gm_lb1:;
    uint8_t t31 = gm_l10;
    if (t31) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t32 = gm_l0;
        gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)t32));
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
        uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
        gm_tf5srh4mp4b3i t36 = gm_f_index_of_41b084m(t34, t35);
        gm_l13 = t36;
        {
            {
                uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                if (t37) {
                    goto gm_lb5;
                }
                gm_l12 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l12 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 223, 48);
        }
gm_lb4:;
        uint8_t t38 = gm_l12;
        gm_l9 = t38;
    }
    uint8_t t39 = gm_l9;
    if (t39) {
        uint32_t t40 = gm_l5;
        gm_t9805qtonbsag t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t41), t40);
        ((uint8_t *)&t41)[4] = 1;
        F.ret = t41;
        goto gm_fret;
    }
    void * t42 = gm_l0;
    void * t43 = (void *)(((uint8_t *)t42) + 104);
    uint32_t t44 = gm_l2;
    gm_t9805qtonbsag t45 = gm_f_get_q3uemcr(t43, t44);
    gm_l14 = t45;
    uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
    if (t46) {
        uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
        gm_l6 = t47;
    } else {
        gm_t9805qtonbsag t48;
        memset(&t48, 0, sizeof t48);
        F.ret = t48;
        goto gm_fret;
    }
    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
    uint32_t t50 = gm_l3;
    uint8_t t51 = ((t49 == t50));
    gm_l7 = t51;
    void * t52 = gm_l1;
    uint32_t t53 = gm_l5;
    uint8_t t54 = gm_l7;
    if (t54) {
        uint32_t t55 = gm_l6;
        gm_l15 = t55;
    } else {
        void * t56 = gm_l1;
        uint32_t t57 = gm_l6;
        uint32_t t58 = gm_f_negated_l0fc37b_s8bq5vr((void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t58;
    }
    uint32_t t59 = gm_l15;
    uint32_t t60 = gm_f_both_hold_0f1ucu0_s8bq5vr((void *)NULL, cx, NULL, t52, t53, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t61;
    GM_ST(uint8_t, (uint8_t *)&t61 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t61 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t61), t60);
    ((uint8_t *)&t61)[4] = 1;
    F.ret = t61;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_in7tp2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_way_in7tp2t F;
    void * gm_l0; /* r */
    void * gm_l1; /* z */
    uint32_t gm_l2; /* p */
    uint32_t gm_l3; /* b */
    uint32_t gm_l5; /* cond */
    uint32_t gm_l6; /* c */
    uint8_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    uint8_t gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_t9805qtonbsag gm_l14;
    uint32_t gm_l15;
    void * t8 = gm_l1;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint32_t t10 = gm_l2;
    void * t11 = gm_f_terminator_vfgmu2g(t9, t10);
    memmove(((uint8_t *)&F.l4), ((uint8_t *)t11), 40);
    void * t12 = gm_l0;
    void * t13 = (void *)(((uint8_t *)t12) + 40);
    uint32_t t14 = gm_l2;
    gm_t9805qtonbsag t15 = gm_f_get_q3uemcr(t13, t14);
    gm_l8 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t16) {
        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l5 = t17;
    } else {
        gm_t9805qtonbsag t18;
        memset(&t18, 0, sizeof t18);
        F.ret = t18;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)72ULL)));
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)72ULL));
    if (t21) {
        uint32_t t23 = gm_l5;
        gm_t9805qtonbsag t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t24), t23);
        ((uint8_t *)&t24)[4] = 1;
        F.ret = t24;
        goto gm_fret;
    }
    void * t25 = gm_l0;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)t25));
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
    uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
    gm_tf5srh4mp4b3i t29 = gm_f_index_of_41b084m(t27, t28);
    gm_l11 = t29;
    {
        {
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
            if (t30) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 223, 8);
    }
gm_lb1:;
    uint8_t t31 = gm_l10;
    if (t31) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t32 = gm_l0;
        gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)t32));
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
        uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
        gm_tf5srh4mp4b3i t36 = gm_f_index_of_41b084m(t34, t35);
        gm_l13 = t36;
        {
            {
                uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                if (t37) {
                    goto gm_lb5;
                }
                gm_l12 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l12 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcegq43u5q468e, 223, 48);
        }
gm_lb4:;
        uint8_t t38 = gm_l12;
        gm_l9 = t38;
    }
    uint8_t t39 = gm_l9;
    if (t39) {
        uint32_t t40 = gm_l5;
        gm_t9805qtonbsag t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t41), t40);
        ((uint8_t *)&t41)[4] = 1;
        F.ret = t41;
        goto gm_fret;
    }
    void * t42 = gm_l0;
    void * t43 = (void *)(((uint8_t *)t42) + 104);
    uint32_t t44 = gm_l2;
    gm_t9805qtonbsag t45 = gm_f_get_q3uemcr(t43, t44);
    gm_l14 = t45;
    uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
    if (t46) {
        uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
        gm_l6 = t47;
    } else {
        gm_t9805qtonbsag t48;
        memset(&t48, 0, sizeof t48);
        F.ret = t48;
        goto gm_fret;
    }
    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
    uint32_t t50 = gm_l3;
    uint8_t t51 = ((t49 == t50));
    gm_l7 = t51;
    void * t52 = gm_l1;
    uint32_t t53 = gm_l5;
    uint8_t t54 = gm_l7;
    if (t54) {
        uint32_t t55 = gm_l6;
        gm_l15 = t55;
    } else {
        void * t56 = gm_l1;
        uint32_t t57 = gm_l6;
        uint32_t t58 = gm_f_negated_l0fc37b_sso7d0d((void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t58;
    }
    uint32_t t59 = gm_l15;
    uint32_t t60 = gm_f_both_hold_0f1ucu0_sso7d0d((void *)NULL, cx, NULL, t52, t53, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t61;
    GM_ST(uint8_t, (uint8_t *)&t61 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t61 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t61), t60);
    ((uint8_t *)&t61)[4] = 1;
    F.ret = t61;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
