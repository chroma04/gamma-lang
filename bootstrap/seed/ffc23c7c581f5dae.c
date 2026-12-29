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
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; uint64_t v1; uint64_t v2; } f1; } gm_tu0a56t4bfvqh;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t p3[6]; gm_b16_8 f3; void * f4; void * f5; gm_tl874t2atnlh3 f6; uint8_t pe[4]; } gm_t24301fas1b2a;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { void * f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t63o49kghhc9t;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_tl874t2atnlh3 f3; gm_tl874t2atnlh3 f4; gm_b16_8 f5; } gm_t80lhgi01aeei;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; gm_tn68el8d14vku v1; } f1; } gm_tsncjtib3j1l1;
_Static_assert(sizeof(gm_tu0a56t4bfvqh) == 16 && _Alignof(gm_tu0a56t4bfvqh) == 8 && offsetof(gm_tu0a56t4bfvqh, f0) == 0 && offsetof(gm_tu0a56t4bfvqh, f1) == 8, "layout of `Base`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t24301fas1b2a) == 72 && _Alignof(gm_t24301fas1b2a) == 8 && offsetof(gm_t24301fas1b2a, f0) == 0 && offsetof(gm_t24301fas1b2a, f1) == 16 && offsetof(gm_t24301fas1b2a, f2) == 17 && offsetof(gm_t24301fas1b2a, f3) == 24 && offsetof(gm_t24301fas1b2a, f4) == 40 && offsetof(gm_t24301fas1b2a, f5) == 48 && offsetof(gm_t24301fas1b2a, f6) == 56, "layout of `FieldDecl`");
_Static_assert(sizeof(gm_t63o49kghhc9t) == 24 && _Alignof(gm_t63o49kghhc9t) == 8 && offsetof(gm_t63o49kghhc9t, f0) == 0 && offsetof(gm_t63o49kghhc9t, f1) == 8, "layout of `Spread`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; } gm_t6ok5tvcjc200;
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t80lhgi01aeei) == 80 && _Alignof(gm_t80lhgi01aeei) == 8 && offsetof(gm_t80lhgi01aeei, f0) == 0 && offsetof(gm_t80lhgi01aeei, f1) == 16 && offsetof(gm_t80lhgi01aeei, f2) == 24 && offsetof(gm_t80lhgi01aeei, f3) == 40 && offsetof(gm_t80lhgi01aeei, f4) == 52 && offsetof(gm_t80lhgi01aeei, f5) == 64, "layout of `DocSymbol`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
typedef struct { gm_trqfvmjtt4sij f0; uint32_t f1; uint8_t pe[4]; } gm_tfqiukge1b9q0;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_th2lqbo77pvsc f3; } gm_tl5cuhjfnc4cr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
typedef struct { gm_t08olq97rscn3 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tnljbma3s3h16;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tsncjtib3j1l1) == 24 && _Alignof(gm_tsncjtib3j1l1) == 8 && offsetof(gm_tsncjtib3j1l1, f0) == 0 && offsetof(gm_tsncjtib3j1l1, f1) == 8, "layout of `DeclRef`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { gm_tfqiukge1b9q0 f0; uint8_t f1; uint8_t pe[7]; } gm_t3jh0etmvddmg;
_Static_assert(sizeof(gm_t6ok5tvcjc200) == 40 && _Alignof(gm_t6ok5tvcjc200) == 8 && offsetof(gm_t6ok5tvcjc200, f0) == 0 && offsetof(gm_t6ok5tvcjc200, f1) == 16, "layout of `Key`");
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_t6ok5tvcjc200 f1; } gm_t8scu1osgcra5;
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
_Static_assert(sizeof(gm_tfqiukge1b9q0) == 48 && _Alignof(gm_tfqiukge1b9q0) == 8 && offsetof(gm_tfqiukge1b9q0, f0) == 0 && offsetof(gm_tfqiukge1b9q0, f1) == 40, "layout of `Scope`");
_Static_assert(sizeof(gm_tl5cuhjfnc4cr) == 64 && _Alignof(gm_tl5cuhjfnc4cr) == 8 && offsetof(gm_tl5cuhjfnc4cr, f0) == 0 && offsetof(gm_tl5cuhjfnc4cr, f1) == 16 && offsetof(gm_tl5cuhjfnc4cr, f2) == 24 && offsetof(gm_tl5cuhjfnc4cr, f3) == 40, "layout of `Item`");
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
_Static_assert(sizeof(gm_tnljbma3s3h16) == 64 && _Alignof(gm_tnljbma3s3h16) == 8 && offsetof(gm_tnljbma3s3h16, f0) == 0 && offsetof(gm_tnljbma3s3h16, f1) == 32 && offsetof(gm_tnljbma3s3h16, f2) == 40 && offsetof(gm_tnljbma3s3h16, f3) == 48, "layout of `Variant`");
_Static_assert(sizeof(gm_t3jh0etmvddmg) == 56 && _Alignof(gm_t3jh0etmvddmg) == 8 && offsetof(gm_t3jh0etmvddmg, f0) == 0 && offsetof(gm_t3jh0etmvddmg, f1) == 48, "layout of `?Scope`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t8scu1osgcra5) == 56 && _Alignof(gm_t8scu1osgcra5) == 8 && offsetof(gm_t8scu1osgcra5, f0) == 0 && offsetof(gm_t8scu1osgcra5, f1) == 16, "layout of `Slot(Span, Hover)`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
typedef struct { gm_t6c63nqn0p47o f0; uint8_t f1; uint8_t pe[7]; } gm_teepl8pehm8q4;
_Static_assert(sizeof(gm_teepl8pehm8q4) == 120 && _Alignof(gm_teepl8pehm8q4) == 8 && offsetof(gm_teepl8pehm8q4, f0) == 0 && offsetof(gm_teepl8pehm8q4, f1) == 112, "layout of `?DeclValue`");
struct gm_fr_clauses_posk098 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_contains_cra391b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_def_once_pqgvduh {
    gm_frame h;
    gm_t6ok5tvcjc200 l2; /* h */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_6ld1tun {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jdnmbru {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lv6i4jh_3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_hv6eh31 {
    gm_frame h;
    gm_t6ok5tvcjc200 l2; /* default */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_find_1ff6h79 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_oucujlt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_teeh1mt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ovslcai {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_first_file_of_umgolc2 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_fn_b1hf3tu_68 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_literal_sodo3l0 {
    gm_frame h;
    gm_t79rbdv4rafe5 l5; /* b */
    gm_b0_1 ret;
};
struct gm_fr_format_407qqln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_f6rro2t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jf46ta8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_rh1hfav {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_handler_literal_bbdui98 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_item_4kot0vg {
    gm_frame h;
    gm_tv2uf4leil5hq l3; /* b */
    gm_t7bjbmukv26e7 l4; /* x */
    gm_tcfiotghd1s5k l23; /* t */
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
struct gm_fr_list_nrf6taq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uc1atd0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_params_ufsghpd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_g2usrvd_3 {
    gm_frame h;
    gm_tfqiukge1b9q0 l2; /* x */
    gm_t3jh0etmvddmg ret;
};
struct gm_fr_pop_scope_vgka5ae {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_le0hqcb {
    gm_frame h;
    gm_t80lhgi01aeei l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_pcqb56b_3 {
    gm_frame h;
    gm_tfqiukge1b9q0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_scope_u4jfguj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_rt5d34n {
    gm_frame h;
    gm_t6ok5tvcjc200 l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_regrow_cvgrcrj_3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_dd3v58g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sig_89f514c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sig_rest_gkcl8d2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_struct_members_0n9oe2e {
    gm_frame h;
    gm_t24301fas1b2a l6; /* f */
    gm_t7bjbmukv26e7 l13; /* x */
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_top_binding_pp9dk39 {
    gm_frame h;
    gm_tl5cuhjfnc4cr l11; /* itm */
    gm_trqfvmjtt4sij l12; /* children */
    gm_t6c63nqn0p47o l22; /* v */
    gm_tlivgedjs5ps3 l31; /* sg */
    gm_b0_1 ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_type_lit_lm0h7k6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_type_literal_nnom1cv {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b0_1 ret;
};
struct gm_fr_union_members_sg9s47f {
    gm_frame h;
    gm_tnljbma3s3h16 l6; /* v */
    gm_t7bjbmukv26e7 l13; /* x */
    gm_b0_1 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_ref_tgbe5vc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_ref_tgbe5vc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_jfodv9u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_jfodv9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tu0a56t4bfvqh gm_f_classify_pdaj2gb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tu0a56t4bfvqh gm_f_classify_pdaj2gb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_clauses_posk098(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_clauses_posk098_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_cra391b(void * a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_decl_done_mk70ol9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_decl_done_mk70ol9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_decl_item_a57s8if(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_decl_item_a57s8if_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_feg3ue0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_feg3ue0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_def_once_pqgvduh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_def_once_pqgvduh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6ld1tun(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jdnmbru(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lv6i4jh_3(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_ensure_hover_3epdjmk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ensure_hover_3epdjmk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hv6eh31(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hv6eh31_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_kih3eo8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_kih3eo8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_1ff6h79(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_oucujlt(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_first_file_of_umgolc2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_first_file_of_umgolc2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_68(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_literal_sodo3l0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_literal_sodo3l0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jf46ta8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jf46ta8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_rh1hfav(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_rh1hfav_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_handler_literal_bbdui98(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_handler_literal_bbdui98_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_item_4kot0vg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_item_4kot0vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_d5vn1ip(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hj5j24t(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_nrf6taq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nrf6taq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uc1atd0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uc1atd0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_operation_use_ue1or58(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_operation_use_ue1or58_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_params_ufsghpd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_params_ufsghpd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_parent_lk0iero(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parent_lk0iero_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_g2usrvd_3(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_vgka5ae(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_le0hqcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_le0hqcb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_u4jfguj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_u4jfguj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rt5d34n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rt5d34n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dd3v58g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dd3v58g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sig_89f514c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sig_89f514c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_rest_gkcl8d2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_rest_gkcl8d2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_fjcc76p(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_struct_members_0n9oe2e(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_struct_members_0n9oe2e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_top_binding_pp9dk39(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_top_binding_pp9dk39_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_type_lit_lm0h7k6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_type_lit_lm0h7k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_type_literal_nnom1cv(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_type_literal_nnom1cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_union_members_sg9s47f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_union_members_sg9s47f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
extern const uint8_t gm_s0eipmcrsllno[8];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s8gf7bnv27fi9[7];
extern const uint8_t gm_s9r64t1166q1f[5];
extern const uint8_t gm_sd9r0l17bbuoe[5];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src94heo671ss5e[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srfagufvviad7[6];
extern const gm_tmpl gm_tpl4476c5bksft1;
extern const gm_tmpl gm_tplgt8u7d5aku5b;
extern const gm_tmpl gm_tplvpehcchgo971;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b) {
    if (a[16] != b[16]) return false;
    return !a[16] || gm_eq0iqiubfm7e(a, b);
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) uint8_t gm_f_contains_cra391b(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_cra391b F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    GM_STACK_CHECK(&F, 73u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t7 = gm_f_find_1ff6h79(t5, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_def_once_pqgvduh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_def_once_pqgvduh F;
    void * gm_l0; /* w */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 16));
    void * t4 = (void *)(((uint8_t *)t3) + 40);
    gm_tl874t2atnlh3 t5 = gm_l1;
    uint8_t t6 = gm_f_contains_cra391b(t4, GM_CONV(gm_cseahvg8v7p0vs, t5));
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 16));
        void * t10 = (void *)(((uint8_t *)t9) + 40);
        gm_tl874t2atnlh3 t11 = gm_l1;
        gm_b0_1 t12 = gm_f_put_rt5d34n((void *)NULL, cx, NULL, t10, t11, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a2)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_def_once_pqgvduh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_def_once_pqgvduh F;
    void * gm_l0; /* w */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 16));
    void * t4 = (void *)(((uint8_t *)t3) + 40);
    gm_tl874t2atnlh3 t5 = gm_l1;
    uint8_t t6 = gm_f_contains_cra391b(t4, GM_CONV(gm_cseahvg8v7p0vs, t5));
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 16));
        void * t10 = (void *)(((uint8_t *)t9) + 40);
        gm_tl874t2atnlh3 t11 = gm_l1;
        gm_b0_1 t12 = gm_f_put_rt5d34n_sso7d0d((void *)NULL, cx, NULL, t10, t11, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a2)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6ld1tun(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6ld1tun F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jdnmbru(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jdnmbru F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lv6i4jh_3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lv6i4jh_3 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hv6eh31(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_entry_hv6eh31 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 613u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_oucujlt(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 56);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 16);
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
        gm_b0_1 t29 = gm_f_grow_rh1hfav((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tl874t2atnlh3 t63 = gm_l1;
        gm_t6ok5tvcjc200 t64 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a2));
        gm_t8scu1osgcra5 t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_t6ok5tvcjc200, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t8scu1osgcra5, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hv6eh31_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_entry_hv6eh31 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 613u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_oucujlt(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 56);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 16);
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
        gm_b0_1 t29 = gm_f_grow_rh1hfav_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tl874t2atnlh3 t63 = gm_l1;
        gm_t6ok5tvcjc200 t64 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a2));
        gm_t8scu1osgcra5 t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_t6ok5tvcjc200, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t8scu1osgcra5, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_1ff6h79(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_1ff6h79 F;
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
    uint64_t t11 = gm_f_key_hash_hj5j24t(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_oucujlt(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_oucujlt(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_oucujlt F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 56);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_68(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_68 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_407qqln F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd9r0l17bbuoe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvpehcchgo971), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_407qqln F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd9r0l17bbuoe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvpehcchgo971), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jf46ta8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jf46ta8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0eipmcrsllno));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplgt8u7d5aku5b), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jf46ta8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jf46ta8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0eipmcrsllno));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplgt8u7d5aku5b), t2);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_rh1hfav(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_rh1hfav F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_68));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_rh1hfav_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_rh1hfav F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_68));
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
inline __attribute__((aligned(4))) void gm_f_list_nrf6taq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nrf6taq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jdnmbru();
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
inline __attribute__((aligned(4))) void gm_f_list_nrf6taq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nrf6taq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jdnmbru();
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
inline __attribute__((aligned(4))) void gm_f_list_uc1atd0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uc1atd0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6ld1tun();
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
inline __attribute__((aligned(4))) void gm_f_list_uc1atd0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uc1atd0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6ld1tun();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_g2usrvd_3(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_g2usrvd_3 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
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
        memset(&(*(gm_t3jh0etmvddmg *)gm_out), 0, sizeof (*(gm_t3jh0etmvddmg *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 48), 48);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tfqiukge1b9q0 t27 = GM_LD(gm_tfqiukge1b9q0, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3jh0etmvddmg *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3jh0etmvddmg *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3jh0etmvddmg *)gm_out) + 52, 0);
        GM_ST(gm_tfqiukge1b9q0, ((uint8_t *)&(*(gm_t3jh0etmvddmg *)gm_out)), t27);
        ((uint8_t *)&(*(gm_t3jh0etmvddmg *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_pop_scope_vgka5ae(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_scope_vgka5ae F;
    void * gm_l0; /* w */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 32);
    gm_t3jh0etmvddmg t4;
    gm_f_pop_g2usrvd_3((void *)&t4, t3);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_le0hqcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_le0hqcb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6ld1tun();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dd3v58g((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_le0hqcb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_le0hqcb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6ld1tun();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dd3v58g_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pcqb56b_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lv6i4jh_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cvgrcrj_3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pcqb56b_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lv6i4jh_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cvgrcrj_3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_u4jfguj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_scope_u4jfguj F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* end */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 32);
        gm_trqfvmjtt4sij t4;
        gm_f_list_nrf6taq((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t5 = gm_l1;
        gm_tfqiukge1b9q0 t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t6 + 0), t4);
        GM_ST(uint32_t, ((uint8_t *)&t6 + 40), t5);
        gm_b0_1 t7 = gm_f_push_pcqb56b_3((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_u4jfguj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_scope_u4jfguj F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* end */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 32);
        gm_trqfvmjtt4sij t4;
        gm_f_list_nrf6taq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t5 = gm_l1;
        gm_tfqiukge1b9q0 t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t6 + 0), t4);
        GM_ST(uint32_t, ((uint8_t *)&t6 + 40), t5);
        gm_b0_1 t7 = gm_f_push_pcqb56b_3_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rt5d34n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_put_rt5d34n F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        gm_tl874t2atnlh3 t3 = gm_l1;
        gm_t6ok5tvcjc200 t4 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a2));
        gm_f_entry_hv6eh31((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)a2), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rt5d34n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_put_rt5d34n F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        gm_tl874t2atnlh3 t3 = gm_l1;
        gm_t6ok5tvcjc200 t4 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a2));
        gm_f_entry_hv6eh31_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)a2), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cvgrcrj_3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cvgrcrj_3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dd3v58g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dd3v58g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dd3v58g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dd3v58g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sig_89f514c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_sig_89f514c F;
    void * gm_l0; /* w */
    void * gm_l1; /* sg */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint32_t t4 = GM_LD(uint32_t, ((((uint8_t *)t3) + 56) + 8));
    gm_b0_1 t5 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_params_ufsghpd((void *)NULL, cx, NULL, t6, t9, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_b0_1 t13 = gm_f_sig_rest_gkcl8d2((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t14 = gm_l0;
    gm_f_pop_scope_vgka5ae(t14);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sig_89f514c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_sig_89f514c F;
    void * gm_l0; /* w */
    void * gm_l1; /* sg */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint32_t t4 = GM_LD(uint32_t, ((((uint8_t *)t3) + 56) + 8));
    gm_b0_1 t5 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_params_ufsghpd_sso7d0d((void *)NULL, cx, NULL, t6, t9, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_b0_1 t13 = gm_f_sig_rest_gkcl8d2_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t14 = gm_l0;
    gm_f_pop_scope_vgka5ae(t14);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_type_literal_nnom1cv(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_type_literal_nnom1cv F;
    void * gm_l0; /* w */
    void * gm_l1; /* e */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uc1atd0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = gm_l0;
    void * t4 = gm_l1;
    void * t5 = (void *)((uint8_t *)&F.l2);
    gm_b0_1 t6 = gm_f_type_lit_lm0h7k6((void *)NULL, cx, NULL, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_type_literal_nnom1cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_type_literal_nnom1cv F;
    void * gm_l0; /* w */
    void * gm_l1; /* e */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uc1atd0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = gm_l0;
    void * t4 = gm_l1;
    void * t5 = (void *)((uint8_t *)&F.l2);
    gm_b0_1 t6 = gm_f_type_lit_lm0h7k6_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_clauses_posk098(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2) {
    struct gm_fr_clauses_posk098 F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* cs */
    gm_tf5srh4mp4b3i gm_l2; /* effect_ */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* c */
    uint64_t gm_l7; /* d */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t08olq97rscn3 gm_l10; /* p */
    GM_STACK_CHECK(&F, 396u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t14;
    {
        for (;;) {
            uint64_t t15 = gm_l4;
            uint64_t t16 = gm_l3;
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t18 = gm_l4;
                        gm_l5 = t18;
                        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t21 = gm_l5;
                        void * t22 = (void *)(((uint8_t *)t19) + (uintptr_t)t21 * 72);
                        gm_l6 = t22;
                        {
                            {
                                uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
                                gm_l7 = t24;
                                void * t25 = gm_l0;
                                uint64_t t26 = gm_l7;
                                void * t27 = gm_l6;
                                gm_b0_1 t28 = gm_f_operation_use_ue1or58((void *)NULL, cx, NULL, t25, t26, &(*(gm_t08olq97rscn3 *)((uint8_t *)t27)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t29 = gm_l0;
                        void * t30 = gm_l6;
                        uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)t30) + 56) + 8));
                        gm_b0_1 t32 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t29, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t33 = gm_l6;
                        gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t33) + 32));
                        gm_l8 = t34;
                        gm_l9 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t35 = gm_l9;
                                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t37 = (t35 < t36);
                                if (!t37) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t40 = gm_l9;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t38) + (uintptr_t)t40 * 32), 32);
                                            }
                                            {
                                                void * t41 = gm_l0;
                                                uint32_t t42 = GM_LD(uint32_t, ((((uint8_t *)&gm_l10) + 16) + 8));
                                                gm_t9qkh0rsooc8d t43;
                                                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)9ULL));
                                                gm_b0_1 t44 = gm_f_declare_feg3ue0((void *)NULL, cx, NULL, t41, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l10)), t43, t42);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 77, 9);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t45 = gm_l9;
                                uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t46;
                            }
                        }
gm_lb8:;
                        void * t47 = gm_l0;
                        void * t48 = gm_l6;
                        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 48));
                        gm_b0_1 t50 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t47, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t51 = gm_l0;
                        gm_f_pop_scope_vgka5ae(t51);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 73, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l4;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t53;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_clauses_posk098_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2) {
    struct gm_fr_clauses_posk098 F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* cs */
    gm_tf5srh4mp4b3i gm_l2; /* effect_ */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* c */
    uint64_t gm_l7; /* d */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t08olq97rscn3 gm_l10; /* p */
    GM_STACK_CHECK(&F, 396u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t14;
    {
        for (;;) {
            uint64_t t15 = gm_l4;
            uint64_t t16 = gm_l3;
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t18 = gm_l4;
                        gm_l5 = t18;
                        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t21 = gm_l5;
                        void * t22 = (void *)(((uint8_t *)t19) + (uintptr_t)t21 * 72);
                        gm_l6 = t22;
                        {
                            {
                                uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
                                gm_l7 = t24;
                                void * t25 = gm_l0;
                                uint64_t t26 = gm_l7;
                                void * t27 = gm_l6;
                                gm_b0_1 t28 = gm_f_operation_use_ue1or58_sso7d0d((void *)NULL, cx, NULL, t25, t26, &(*(gm_t08olq97rscn3 *)((uint8_t *)t27)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t29 = gm_l0;
                        void * t30 = gm_l6;
                        uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)t30) + 56) + 8));
                        gm_b0_1 t32 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t29, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t33 = gm_l6;
                        gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t33) + 32));
                        gm_l8 = t34;
                        gm_l9 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t35 = gm_l9;
                                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t37 = (t35 < t36);
                                if (!t37) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t40 = gm_l9;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t38) + (uintptr_t)t40 * 32), 32);
                                            }
                                            {
                                                void * t41 = gm_l0;
                                                uint32_t t42 = GM_LD(uint32_t, ((((uint8_t *)&gm_l10) + 16) + 8));
                                                gm_t9qkh0rsooc8d t43;
                                                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)9ULL));
                                                gm_b0_1 t44 = gm_f_declare_feg3ue0_sso7d0d((void *)NULL, cx, NULL, t41, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l10)), t43, t42);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 77, 9);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t45 = gm_l9;
                                uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t46;
                            }
                        }
gm_lb8:;
                        void * t47 = gm_l0;
                        void * t48 = gm_l6;
                        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 48));
                        gm_b0_1 t50 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t47, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t51 = gm_l0;
                        gm_f_pop_scope_vgka5ae(t51);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 73, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l4;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t53;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_first_file_of_umgolc2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_first_file_of_umgolc2 F;
    void * gm_l0; /* w */
    uint64_t gm_l1; /* m */
    gm_b16_8 gm_l2; /* dir */
    void * gm_l3; /* sm */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 374u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 200));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 200) + 8));
    uint64_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_src94heo671ss5e, 333, 12);
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((((uint8_t *)t10) + (uintptr_t)t12 * 192) + 128));
    gm_l2 = t13;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    gm_l3 = t17;
    gm_l5 = ((uint64_t)0ULL);
    void * t18 = gm_l3;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 8));
    gm_l4 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = gm_l4;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l5;
                        gm_l6 = t23;
                        {
                            void * t24 = gm_l3;
                            void * t25 = GM_LD(void *, ((uint8_t *)t24));
                            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
                            uint64_t t27 = gm_l6;
                            if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src94heo671ss5e, 336, 24);
                            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 80));
                            gm_th2lqbo77pvsc t29;
                            gm_f_parent_lk0iero((void *)&t29, (void *)NULL, cx, NULL, t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t30 = gm_l2;
                            gm_th2lqbo77pvsc t31;
                            GM_ST(uint8_t, (uint8_t *)&t31 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t31), t30);
                            ((uint8_t *)&t31)[16] = 1;
                            uint8_t t32 = (gm_eq0ogca82g1f(((uint8_t *)&t29), ((uint8_t *)&t31)));
                            if (t32) {
                                uint64_t t33 = gm_l6;
                                if (!((uint64_t)(t33) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src94heo671ss5e, 336, 58);
                                uint32_t t34 = (uint32_t)t33;
                                gm_t9805qtonbsag t35;
                                GM_ST(uint8_t, (uint8_t *)&t35 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t35 + 6, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t35), t34);
                                ((uint8_t *)&t35)[4] = 1;
                                F.ret = t35;
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 335, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l5;
            uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t37;
        }
    }
gm_lb1:;
    gm_t9805qtonbsag t38;
    memset(&t38, 0, sizeof t38);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_first_file_of_umgolc2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_first_file_of_umgolc2 F;
    void * gm_l0; /* w */
    uint64_t gm_l1; /* m */
    gm_b16_8 gm_l2; /* dir */
    void * gm_l3; /* sm */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 374u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 200));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 200) + 8));
    uint64_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_src94heo671ss5e, 333, 12);
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((((uint8_t *)t10) + (uintptr_t)t12 * 192) + 128));
    gm_l2 = t13;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    gm_l3 = t17;
    gm_l5 = ((uint64_t)0ULL);
    void * t18 = gm_l3;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 8));
    gm_l4 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = gm_l4;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l5;
                        gm_l6 = t23;
                        {
                            void * t24 = gm_l3;
                            void * t25 = GM_LD(void *, ((uint8_t *)t24));
                            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
                            uint64_t t27 = gm_l6;
                            if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src94heo671ss5e, 336, 24);
                            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 80));
                            gm_th2lqbo77pvsc t29;
                            gm_f_parent_lk0iero_sso7d0d((void *)&t29, (void *)NULL, cx, NULL, t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t30 = gm_l2;
                            gm_th2lqbo77pvsc t31;
                            GM_ST(uint8_t, (uint8_t *)&t31 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t31), t30);
                            ((uint8_t *)&t31)[16] = 1;
                            uint8_t t32 = (gm_eq0ogca82g1f(((uint8_t *)&t29), ((uint8_t *)&t31)));
                            if (t32) {
                                uint64_t t33 = gm_l6;
                                if (!((uint64_t)(t33) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src94heo671ss5e, 336, 58);
                                uint32_t t34 = (uint32_t)t33;
                                gm_t9805qtonbsag t35;
                                GM_ST(uint8_t, (uint8_t *)&t35 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t35 + 6, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t35), t34);
                                ((uint8_t *)&t35)[4] = 1;
                                F.ret = t35;
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 335, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l5;
            uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t37;
        }
    }
gm_lb1:;
    gm_t9805qtonbsag t38;
    memset(&t38, 0, sizeof t38);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_literal_sodo3l0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_literal_sodo3l0 F;
    void * gm_l0; /* w */
    void * gm_l1; /* lit */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l6; /* e */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l0;
    void * t11 = gm_l1;
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t11) + 136) + 8));
    gm_b0_1 t13 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t10, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t14 = gm_l0;
    void * t15 = gm_l1;
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)t15));
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
    gm_b0_1 t18 = gm_f_params_ufsghpd((void *)NULL, cx, NULL, t14, t17, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = gm_l1;
    void * t21 = (void *)((uint8_t *)t20);
    gm_b0_1 t22 = gm_f_sig_rest_gkcl8d2((void *)NULL, cx, NULL, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t23 = gm_l1;
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 72) + 8));
    gm_l2 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l3;
            uint64_t t26 = gm_l2;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t28 = gm_l3;
                        gm_l4 = t28;
                        void * t29 = gm_l0;
                        void * t30 = gm_l1;
                        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 72));
                        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 72) + 8));
                        uint64_t t33 = gm_l4;
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_src94heo671ss5e, 15, 41);
                        void * t34 = GM_LD(void *, ((((uint8_t *)t31) + (uintptr_t)t33 * 56) + 32));
                        gm_b0_1 t35 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t29, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 15, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l3;
            uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t37;
        }
    }
gm_lb1:;
    void * t38 = gm_l1;
    {
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t38) + 88) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)0ULL));
            if (!t40) {
                goto gm_lb7;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t38) + 88) + 8), 40);
            void * t41 = gm_l0;
            void * t42 = (void *)((uint8_t *)&F.l5);
            gm_b0_1 t43 = gm_f_block_jfodv9u((void *)NULL, cx, NULL, t41, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t38) + 88) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)1ULL));
            if (!t45) {
                goto gm_lb8;
            }
            void * t46 = GM_LD(void *, ((((uint8_t *)t38) + 88) + 8));
            gm_l6 = t46;
            void * t47 = gm_l0;
            void * t48 = gm_l6;
            gm_b0_1 t49 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t47, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 16, 5);
    }
gm_lb6:;
    void * t50 = gm_l0;
    gm_f_pop_scope_vgka5ae(t50);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_literal_sodo3l0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_literal_sodo3l0 F;
    void * gm_l0; /* w */
    void * gm_l1; /* lit */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l6; /* e */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l0;
    void * t11 = gm_l1;
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t11) + 136) + 8));
    gm_b0_1 t13 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t10, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t14 = gm_l0;
    void * t15 = gm_l1;
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)t15));
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
    gm_b0_1 t18 = gm_f_params_ufsghpd_sso7d0d((void *)NULL, cx, NULL, t14, t17, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = gm_l1;
    void * t21 = (void *)((uint8_t *)t20);
    gm_b0_1 t22 = gm_f_sig_rest_gkcl8d2_sso7d0d((void *)NULL, cx, NULL, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t23 = gm_l1;
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 72) + 8));
    gm_l2 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l3;
            uint64_t t26 = gm_l2;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t28 = gm_l3;
                        gm_l4 = t28;
                        void * t29 = gm_l0;
                        void * t30 = gm_l1;
                        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 72));
                        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 72) + 8));
                        uint64_t t33 = gm_l4;
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_src94heo671ss5e, 15, 41);
                        void * t34 = GM_LD(void *, ((((uint8_t *)t31) + (uintptr_t)t33 * 56) + 32));
                        gm_b0_1 t35 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t29, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 15, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l3;
            uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t37;
        }
    }
gm_lb1:;
    void * t38 = gm_l1;
    {
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t38) + 88) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)0ULL));
            if (!t40) {
                goto gm_lb7;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t38) + 88) + 8), 40);
            void * t41 = gm_l0;
            void * t42 = (void *)((uint8_t *)&F.l5);
            gm_b0_1 t43 = gm_f_block_jfodv9u_sso7d0d((void *)NULL, cx, NULL, t41, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t38) + 88) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)1ULL));
            if (!t45) {
                goto gm_lb8;
            }
            void * t46 = GM_LD(void *, ((((uint8_t *)t38) + 88) + 8));
            gm_l6 = t46;
            void * t47 = gm_l0;
            void * t48 = gm_l6;
            gm_b0_1 t49 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t47, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 16, 5);
    }
gm_lb6:;
    void * t50 = gm_l0;
    gm_f_pop_scope_vgka5ae(t50);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_handler_literal_bbdui98(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_handler_literal_bbdui98 F;
    void * gm_l0; /* w */
    void * gm_l1; /* h */
    gm_tf5srh4mp4b3i gm_l2; /* effect_ */
    uint64_t gm_l3; /* d */
    GM_STACK_CHECK(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu0a56t4bfvqh gm_l4;
    void * t4 = gm_l0;
    void * t5 = gm_l1;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_b0_1 t7 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t4, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tf5srh4mp4b3i t8;
    memset(&t8, 0, sizeof t8);
    gm_l2 = t8;
    {
        {
            void * t9 = gm_l0;
            void * t10 = gm_l1;
            void * t11 = GM_LD(void *, ((uint8_t *)t10));
            gm_tu0a56t4bfvqh t12 = gm_f_classify_pdaj2gb((void *)NULL, cx, NULL, t9, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t12;
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)2ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l3 = t15;
            uint64_t t16 = gm_l3;
            gm_tf5srh4mp4b3i t17;
            GM_ST(uint8_t, (uint8_t *)&t17 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t17 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t17 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t17), t16);
            ((uint8_t *)&t17)[8] = 1;
            gm_l2 = t17;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t18 = gm_l0;
    void * t19 = gm_l1;
    gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t19) + 8));
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_tf5srh4mp4b3i t22 = gm_l2;
    gm_b0_1 t23 = gm_f_clauses_posk098((void *)NULL, cx, NULL, t18, t21, t22);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_handler_literal_bbdui98_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_handler_literal_bbdui98 F;
    void * gm_l0; /* w */
    void * gm_l1; /* h */
    gm_tf5srh4mp4b3i gm_l2; /* effect_ */
    uint64_t gm_l3; /* d */
    GM_STACK_CHECK(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu0a56t4bfvqh gm_l4;
    void * t4 = gm_l0;
    void * t5 = gm_l1;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_b0_1 t7 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t4, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tf5srh4mp4b3i t8;
    memset(&t8, 0, sizeof t8);
    gm_l2 = t8;
    {
        {
            void * t9 = gm_l0;
            void * t10 = gm_l1;
            void * t11 = GM_LD(void *, ((uint8_t *)t10));
            gm_tu0a56t4bfvqh t12 = gm_f_classify_pdaj2gb_sso7d0d((void *)NULL, cx, NULL, t9, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t12;
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)2ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l3 = t15;
            uint64_t t16 = gm_l3;
            gm_tf5srh4mp4b3i t17;
            GM_ST(uint8_t, (uint8_t *)&t17 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t17 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t17 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t17), t16);
            ((uint8_t *)&t17)[8] = 1;
            gm_l2 = t17;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t18 = gm_l0;
    void * t19 = gm_l1;
    gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t19) + 8));
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_tf5srh4mp4b3i t22 = gm_l2;
    gm_b0_1 t23 = gm_f_clauses_posk098_sso7d0d((void *)NULL, cx, NULL, t18, t21, t22);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_item_4kot0vg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_item_4kot0vg F;
    void * gm_l0; /* w */
    void * gm_l1; /* it */
    void * gm_l2; /* out */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_b16_8 gm_l8; /* e */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    void * gm_l12; /* h */
    gm_b16_8 gm_l13; /* ps */
    gm_b16_8 gm_l14; /* effects */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    gm_tf5srh4mp4b3i gm_l18; /* effect_ */
    uint64_t gm_l19; /* d */
    gm_b16_8 gm_l20; /* text */
    gm_b16_8 gm_l21; /* head */
    uint64_t gm_l22; /* i */
    gm_b16_8 gm_l24; /* word */
    void * gm_l25; /* e */
    GM_STACK_CHECK(&F, 1662u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tu0a56t4bfvqh gm_l26;
    gm_tf5srh4mp4b3i gm_l27;
    void * t33 = gm_l1;
    {
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
            if (!t35) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t33) + 64) + 8), 64);
            void * t36 = gm_l0;
            void * t37 = gm_l1;
            void * t38 = (void *)((uint8_t *)&F.l3);
            void * t39 = gm_l2;
            gm_b0_1 t40 = gm_f_top_binding_pp9dk39((void *)NULL, cx, NULL, t36, t37, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
            if (!t42) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t33) + 64) + 8), 64);
            void * t43 = gm_l0;
            void * t44 = GM_LD(void *, ((uint8_t *)&F.l4));
            gm_b0_1 t45 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = ((uint64_t)0ULL);
            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 8) + 8));
            gm_l5 = t46;
            {
                for (;;) {
                    uint64_t t47 = gm_l6;
                    uint64_t t48 = gm_l5;
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb4;
                    }
                    {
                        {
                            {
                                uint64_t t50 = gm_l6;
                                gm_l7 = t50;
                                void * t51 = gm_l0;
                                void * t52 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                                uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 8) + 8));
                                uint64_t t54 = gm_l7;
                                void * t55 = (void *)(((uint8_t *)t52) + (uintptr_t)t54 * 160);
                                void * t56 = gm_l2;
                                gm_b0_1 t57 = gm_f_item_4kot0vg((void *)NULL, cx, NULL, t51, t55, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 200, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t58 = gm_l6;
                    uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t59;
                }
            }
gm_lb4:;
            {
                {
                    uint8_t t60 = (uint8_t)(((((uint8_t *)&F.l4) + 24))[16] != 0);
                    if (!t60) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 24));
                    gm_l8 = t61;
                    gm_l10 = ((uint64_t)0ULL);
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l9 = t62;
                    {
                        for (;;) {
                            uint64_t t63 = gm_l10;
                            uint64_t t64 = gm_l9;
                            uint8_t t65 = (t63 < t64);
                            if (!t65) {
                                goto gm_lb11;
                            }
                            {
                                {
                                    {
                                        uint64_t t66 = gm_l10;
                                        gm_l11 = t66;
                                        void * t67 = gm_l0;
                                        void * t68 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t70 = gm_l11;
                                        void * t71 = (void *)(((uint8_t *)t68) + (uintptr_t)t70 * 160);
                                        void * t72 = gm_l2;
                                        gm_b0_1 t73 = gm_f_item_4kot0vg((void *)NULL, cx, NULL, t67, t71, t72);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 202, 17);
                                }
gm_lb14:;
                            }
gm_lb13:;
                            uint64_t t74 = gm_l10;
                            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
                            gm_l10 = t75;
                        }
                    }
gm_lb11:;
                    goto gm_lb9;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)2ULL));
            if (!t77) {
                goto gm_lb16;
            }
            void * t78 = GM_LD(void *, ((((uint8_t *)t33) + 64) + 8));
            gm_l12 = t78;
            void * t79 = gm_l0;
            void * t80 = gm_l12;
            uint32_t t81 = GM_LD(uint32_t, ((((uint8_t *)t80) + 80) + 8));
            gm_b0_1 t82 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t79, t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t83 = gm_l12;
                    uint8_t t84 = (uint8_t)((((uint8_t *)t83))[16] != 0);
                    if (!t84) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)t83));
                    gm_l13 = t85;
                    void * t86 = gm_l0;
                    gm_b16_8 t87 = gm_l13;
                    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                    gm_b0_1 t89 = gm_f_params_ufsghpd((void *)NULL, cx, NULL, t86, t88, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
            }
gm_lb17:;
            void * t90 = gm_l0;
            void * t91 = gm_l12;
            void * t92 = GM_LD(void *, (((uint8_t *)t91) + 24));
            gm_b0_1 t93 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t90, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t94 = gm_l0;
            void * t95 = gm_l12;
            void * t96 = GM_LD(void *, (((uint8_t *)t95) + 32));
            gm_b0_1 t97 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t94, t96);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t98 = gm_l12;
                    uint8_t t99 = (uint8_t)(((((uint8_t *)t98) + 40))[16] != 0);
                    if (!t99) {
                        goto gm_lb20;
                    }
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t98) + 40));
                    gm_l14 = t100;
                    gm_l16 = ((uint64_t)0ULL);
                    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l15 = t101;
                    {
                        for (;;) {
                            uint64_t t102 = gm_l16;
                            uint64_t t103 = gm_l15;
                            uint8_t t104 = (t102 < t103);
                            if (!t104) {
                                goto gm_lb21;
                            }
                            {
                                {
                                    {
                                        uint64_t t105 = gm_l16;
                                        gm_l17 = t105;
                                        void * t106 = gm_l0;
                                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t109 = gm_l17;
                                        void * t110 = (void *)(((uint8_t *)t107) + (uintptr_t)t109 * 96);
                                        gm_b0_1 t111 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t106, t110);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb24;
                                    }
gm_lb25:;
                                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 211, 17);
                                }
gm_lb24:;
                            }
gm_lb23:;
                            uint64_t t112 = gm_l16;
                            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t113;
                        }
                    }
gm_lb21:;
                    goto gm_lb19;
                }
gm_lb20:;
            }
gm_lb19:;
            gm_tf5srh4mp4b3i t114;
            memset(&t114, 0, sizeof t114);
            gm_l18 = t114;
            {
                {
                    void * t115 = gm_l0;
                    void * t116 = gm_l12;
                    void * t117 = GM_LD(void *, (((uint8_t *)t116) + 24));
                    gm_tu0a56t4bfvqh t118 = gm_f_classify_pdaj2gb((void *)NULL, cx, NULL, t115, t117);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t118;
                    uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                    uint8_t t120 = (uint8_t)(t119 == ((uint8_t)2ULL));
                    if (!t120) {
                        goto gm_lb27;
                    }
                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    gm_l19 = t121;
                    uint64_t t122 = gm_l19;
                    gm_tf5srh4mp4b3i t123;
                    GM_ST(uint8_t, (uint8_t *)&t123 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t123 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t123 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t123), t122);
                    ((uint8_t *)&t123)[8] = 1;
                    gm_l18 = t123;
                    goto gm_lb26;
                }
gm_lb27:;
            }
gm_lb26:;
            void * t124 = gm_l0;
            void * t125 = gm_l12;
            gm_b16_8 t126 = GM_LD(gm_b16_8, (((uint8_t *)t125) + 64));
            gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
            gm_tf5srh4mp4b3i t128 = gm_l18;
            gm_b0_1 t129 = gm_f_clauses_posk098((void *)NULL, cx, NULL, t124, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t130 = gm_l0;
            gm_f_pop_scope_vgka5ae(t130);
            void * t131 = gm_l0;
            void * t132 = GM_LD(void *, ((uint8_t *)t131));
            void * t133 = gm_l1;
            gm_tl874t2atnlh3 t134 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t133) + 4));
            gm_b16_8 t135 = gm_f_src_fjcc76p(t132, GM_CONV(gm_cseahvg8v7p0vs, t134));
            gm_l20 = t135;
            gm_b16_8 t136 = gm_l20;
            gm_l21 = t136;
            {
                {
                    gm_b16_8 t137 = gm_l20;
                    gm_tf5srh4mp4b3i t138 = gm_f_index_of_hdeg351(t137, ((uint8_t)123ULL));
                    gm_l27 = t138;
                    uint8_t t139 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                    if (!t139) {
                        goto gm_lb29;
                    }
                    uint64_t t140 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                    gm_l22 = t140;
                    void * t141 = GM_LD(void *, ((uint8_t *)&gm_l20));
                    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    uint64_t t143 = gm_l22;
                    uint64_t t144 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t145 = (uintptr_t)t143;
                    if (t144 > t145 || t145 > (uintptr_t)t142) gm_trap_slice(t144, t145, t142, gm_src94heo671ss5e, 219, 49);
                    uint64_t t146 = ((uintptr_t)t143) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(((uint8_t *)t141 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(t146));
                    gm_l21 = t147;
                    goto gm_lb28;
                }
gm_lb29:;
            }
gm_lb28:;
            void * t148 = gm_l2;
            gm_b16_8 t149 = gm_l21;
            gm_b16_8 t150 = gm_f_trim_fdrfe6i(t149);
            gm_b16_8 t151;
            GM_ST(void *, (uint8_t *)&t151, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(0));
            void * t152 = gm_l1;
            gm_tl874t2atnlh3 t153 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t152) + 4));
            void * t154 = gm_l12;
            void * t155 = GM_LD(void *, (((uint8_t *)t154) + 24));
            gm_tl874t2atnlh3 t156 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t155) + 80));
            gm_t9qkh0rsooc8d t157;
            GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)6ULL));
            gm_b16_8 t158 = gm_f_empty_slice_6ld1tun();
            gm_t80lhgi01aeei t159;
            GM_ST(uint8_t, (uint8_t *)&t159 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t159 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t159 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t150);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t159 + 16), t157);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 24), t151);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t159 + 40), t153);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t159 + 52), t156);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 64), t158);
            gm_b0_1 t160 = gm_f_push_le0hqcb((void *)NULL, cx, NULL, t148, &t159);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t162 = (uint8_t)(t161 == ((uint8_t)3ULL));
            if (!t162) {
                goto gm_lb30;
            }
            {
                memmove(((uint8_t *)&F.l23), ((((uint8_t *)t33) + 64) + 8), 88);
            }
            void * t163 = gm_l0;
            void * t164 = (void *)(((uint8_t *)&F.l23) + 40);
            gm_b0_1 t165 = gm_f_block_jfodv9u((void *)NULL, cx, NULL, t163, t164);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&F.l23) + 80));
            if (t166) {
                gm_b16_8 t167;
                GM_ST(void *, (uint8_t *)&t167, (void *)(gm_srfagufvviad7));
                GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(5));
                gm_l24 = t167;
            } else {
                gm_b16_8 t168;
                GM_ST(void *, (uint8_t *)&t168, (void *)(gm_s9r64t1166q1f));
                GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(4));
                gm_l24 = t168;
            }
            {
                void * t169 = gm_l2;
                gm_b16_8 t170 = gm_l24;
                gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                gm_t6j6smj7qoctu t172;
                GM_ST(gm_b16_8, ((uint8_t *)&t172 + 0), t170);
                GM_ST(gm_b16_8, ((uint8_t *)&t172 + 16), t171);
                gm_b16_8 t173 = gm_f_format_jf46ta8((void *)NULL, cx, NULL, &t172);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                gm_b16_8 t175;
                GM_ST(void *, (uint8_t *)&t175, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(0));
                void * t176 = gm_l1;
                gm_tl874t2atnlh3 t177 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t176) + 4));
                gm_tl874t2atnlh3 t178 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l23) + 24));
                gm_t9qkh0rsooc8d t179;
                GM_ST(uint8_t, ((uint8_t *)&t179 + 0), ((uint8_t)13ULL));
                gm_b16_8 t180 = gm_f_empty_slice_6ld1tun();
                gm_t80lhgi01aeei t181;
                GM_ST(uint8_t, (uint8_t *)&t181 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t181 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t181 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t174);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t181 + 16), t179);
                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 24), t175);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t181 + 40), t177);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t181 + 52), t178);
                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 64), t180);
                gm_b0_1 t182 = gm_f_push_le0hqcb((void *)NULL, cx, NULL, t169, &t181);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb30:;
        {
            uint8_t t183 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t184 = (uint8_t)(t183 == ((uint8_t)4ULL));
            if (!t184) {
                goto gm_lb31;
            }
            void * t185 = GM_LD(void *, ((((uint8_t *)t33) + 64) + 8));
            gm_l25 = t185;
            void * t186 = gm_l0;
            void * t187 = gm_l25;
            gm_b0_1 t188 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t186, t187);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb31:;
        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 196, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_item_4kot0vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_item_4kot0vg F;
    void * gm_l0; /* w */
    void * gm_l1; /* it */
    void * gm_l2; /* out */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_b16_8 gm_l8; /* e */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    void * gm_l12; /* h */
    gm_b16_8 gm_l13; /* ps */
    gm_b16_8 gm_l14; /* effects */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    gm_tf5srh4mp4b3i gm_l18; /* effect_ */
    uint64_t gm_l19; /* d */
    gm_b16_8 gm_l20; /* text */
    gm_b16_8 gm_l21; /* head */
    uint64_t gm_l22; /* i */
    gm_b16_8 gm_l24; /* word */
    void * gm_l25; /* e */
    GM_STACK_CHECK(&F, 1662u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tu0a56t4bfvqh gm_l26;
    gm_tf5srh4mp4b3i gm_l27;
    void * t33 = gm_l1;
    {
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
            if (!t35) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t33) + 64) + 8), 64);
            void * t36 = gm_l0;
            void * t37 = gm_l1;
            void * t38 = (void *)((uint8_t *)&F.l3);
            void * t39 = gm_l2;
            gm_b0_1 t40 = gm_f_top_binding_pp9dk39_sso7d0d((void *)NULL, cx, NULL, t36, t37, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
            if (!t42) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t33) + 64) + 8), 64);
            void * t43 = gm_l0;
            void * t44 = GM_LD(void *, ((uint8_t *)&F.l4));
            gm_b0_1 t45 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = ((uint64_t)0ULL);
            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 8) + 8));
            gm_l5 = t46;
            {
                for (;;) {
                    uint64_t t47 = gm_l6;
                    uint64_t t48 = gm_l5;
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb4;
                    }
                    {
                        {
                            {
                                uint64_t t50 = gm_l6;
                                gm_l7 = t50;
                                void * t51 = gm_l0;
                                void * t52 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                                uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 8) + 8));
                                uint64_t t54 = gm_l7;
                                void * t55 = (void *)(((uint8_t *)t52) + (uintptr_t)t54 * 160);
                                void * t56 = gm_l2;
                                gm_b0_1 t57 = gm_f_item_4kot0vg_sso7d0d((void *)NULL, cx, NULL, t51, t55, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 200, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t58 = gm_l6;
                    uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t59;
                }
            }
gm_lb4:;
            {
                {
                    uint8_t t60 = (uint8_t)(((((uint8_t *)&F.l4) + 24))[16] != 0);
                    if (!t60) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 24));
                    gm_l8 = t61;
                    gm_l10 = ((uint64_t)0ULL);
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l9 = t62;
                    {
                        for (;;) {
                            uint64_t t63 = gm_l10;
                            uint64_t t64 = gm_l9;
                            uint8_t t65 = (t63 < t64);
                            if (!t65) {
                                goto gm_lb11;
                            }
                            {
                                {
                                    {
                                        uint64_t t66 = gm_l10;
                                        gm_l11 = t66;
                                        void * t67 = gm_l0;
                                        void * t68 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t70 = gm_l11;
                                        void * t71 = (void *)(((uint8_t *)t68) + (uintptr_t)t70 * 160);
                                        void * t72 = gm_l2;
                                        gm_b0_1 t73 = gm_f_item_4kot0vg_sso7d0d((void *)NULL, cx, NULL, t67, t71, t72);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 202, 17);
                                }
gm_lb14:;
                            }
gm_lb13:;
                            uint64_t t74 = gm_l10;
                            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
                            gm_l10 = t75;
                        }
                    }
gm_lb11:;
                    goto gm_lb9;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)2ULL));
            if (!t77) {
                goto gm_lb16;
            }
            void * t78 = GM_LD(void *, ((((uint8_t *)t33) + 64) + 8));
            gm_l12 = t78;
            void * t79 = gm_l0;
            void * t80 = gm_l12;
            uint32_t t81 = GM_LD(uint32_t, ((((uint8_t *)t80) + 80) + 8));
            gm_b0_1 t82 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t79, t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t83 = gm_l12;
                    uint8_t t84 = (uint8_t)((((uint8_t *)t83))[16] != 0);
                    if (!t84) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)t83));
                    gm_l13 = t85;
                    void * t86 = gm_l0;
                    gm_b16_8 t87 = gm_l13;
                    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                    gm_b0_1 t89 = gm_f_params_ufsghpd_sso7d0d((void *)NULL, cx, NULL, t86, t88, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
            }
gm_lb17:;
            void * t90 = gm_l0;
            void * t91 = gm_l12;
            void * t92 = GM_LD(void *, (((uint8_t *)t91) + 24));
            gm_b0_1 t93 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t90, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t94 = gm_l0;
            void * t95 = gm_l12;
            void * t96 = GM_LD(void *, (((uint8_t *)t95) + 32));
            gm_b0_1 t97 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t94, t96);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t98 = gm_l12;
                    uint8_t t99 = (uint8_t)(((((uint8_t *)t98) + 40))[16] != 0);
                    if (!t99) {
                        goto gm_lb20;
                    }
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t98) + 40));
                    gm_l14 = t100;
                    gm_l16 = ((uint64_t)0ULL);
                    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l15 = t101;
                    {
                        for (;;) {
                            uint64_t t102 = gm_l16;
                            uint64_t t103 = gm_l15;
                            uint8_t t104 = (t102 < t103);
                            if (!t104) {
                                goto gm_lb21;
                            }
                            {
                                {
                                    {
                                        uint64_t t105 = gm_l16;
                                        gm_l17 = t105;
                                        void * t106 = gm_l0;
                                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t109 = gm_l17;
                                        void * t110 = (void *)(((uint8_t *)t107) + (uintptr_t)t109 * 96);
                                        gm_b0_1 t111 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t106, t110);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb24;
                                    }
gm_lb25:;
                                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 211, 17);
                                }
gm_lb24:;
                            }
gm_lb23:;
                            uint64_t t112 = gm_l16;
                            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t113;
                        }
                    }
gm_lb21:;
                    goto gm_lb19;
                }
gm_lb20:;
            }
gm_lb19:;
            gm_tf5srh4mp4b3i t114;
            memset(&t114, 0, sizeof t114);
            gm_l18 = t114;
            {
                {
                    void * t115 = gm_l0;
                    void * t116 = gm_l12;
                    void * t117 = GM_LD(void *, (((uint8_t *)t116) + 24));
                    gm_tu0a56t4bfvqh t118 = gm_f_classify_pdaj2gb_sso7d0d((void *)NULL, cx, NULL, t115, t117);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t118;
                    uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                    uint8_t t120 = (uint8_t)(t119 == ((uint8_t)2ULL));
                    if (!t120) {
                        goto gm_lb27;
                    }
                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    gm_l19 = t121;
                    uint64_t t122 = gm_l19;
                    gm_tf5srh4mp4b3i t123;
                    GM_ST(uint8_t, (uint8_t *)&t123 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t123 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t123 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t123), t122);
                    ((uint8_t *)&t123)[8] = 1;
                    gm_l18 = t123;
                    goto gm_lb26;
                }
gm_lb27:;
            }
gm_lb26:;
            void * t124 = gm_l0;
            void * t125 = gm_l12;
            gm_b16_8 t126 = GM_LD(gm_b16_8, (((uint8_t *)t125) + 64));
            gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
            gm_tf5srh4mp4b3i t128 = gm_l18;
            gm_b0_1 t129 = gm_f_clauses_posk098_sso7d0d((void *)NULL, cx, NULL, t124, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t130 = gm_l0;
            gm_f_pop_scope_vgka5ae(t130);
            void * t131 = gm_l0;
            void * t132 = GM_LD(void *, ((uint8_t *)t131));
            void * t133 = gm_l1;
            gm_tl874t2atnlh3 t134 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t133) + 4));
            gm_b16_8 t135 = gm_f_src_fjcc76p(t132, GM_CONV(gm_cseahvg8v7p0vs, t134));
            gm_l20 = t135;
            gm_b16_8 t136 = gm_l20;
            gm_l21 = t136;
            {
                {
                    gm_b16_8 t137 = gm_l20;
                    gm_tf5srh4mp4b3i t138 = gm_f_index_of_hdeg351(t137, ((uint8_t)123ULL));
                    gm_l27 = t138;
                    uint8_t t139 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                    if (!t139) {
                        goto gm_lb29;
                    }
                    uint64_t t140 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                    gm_l22 = t140;
                    void * t141 = GM_LD(void *, ((uint8_t *)&gm_l20));
                    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    uint64_t t143 = gm_l22;
                    uint64_t t144 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t145 = (uintptr_t)t143;
                    if (t144 > t145 || t145 > (uintptr_t)t142) gm_trap_slice(t144, t145, t142, gm_src94heo671ss5e, 219, 49);
                    uint64_t t146 = ((uintptr_t)t143) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(((uint8_t *)t141 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(t146));
                    gm_l21 = t147;
                    goto gm_lb28;
                }
gm_lb29:;
            }
gm_lb28:;
            void * t148 = gm_l2;
            gm_b16_8 t149 = gm_l21;
            gm_b16_8 t150 = gm_f_trim_fdrfe6i(t149);
            gm_b16_8 t151;
            GM_ST(void *, (uint8_t *)&t151, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(0));
            void * t152 = gm_l1;
            gm_tl874t2atnlh3 t153 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t152) + 4));
            void * t154 = gm_l12;
            void * t155 = GM_LD(void *, (((uint8_t *)t154) + 24));
            gm_tl874t2atnlh3 t156 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t155) + 80));
            gm_t9qkh0rsooc8d t157;
            GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)6ULL));
            gm_b16_8 t158 = gm_f_empty_slice_6ld1tun();
            gm_t80lhgi01aeei t159;
            GM_ST(uint8_t, (uint8_t *)&t159 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t159 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t159 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t150);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t159 + 16), t157);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 24), t151);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t159 + 40), t153);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t159 + 52), t156);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 64), t158);
            gm_b0_1 t160 = gm_f_push_le0hqcb_sso7d0d((void *)NULL, cx, NULL, t148, &t159);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t162 = (uint8_t)(t161 == ((uint8_t)3ULL));
            if (!t162) {
                goto gm_lb30;
            }
            {
                memmove(((uint8_t *)&F.l23), ((((uint8_t *)t33) + 64) + 8), 88);
            }
            void * t163 = gm_l0;
            void * t164 = (void *)(((uint8_t *)&F.l23) + 40);
            gm_b0_1 t165 = gm_f_block_jfodv9u_sso7d0d((void *)NULL, cx, NULL, t163, t164);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&F.l23) + 80));
            if (t166) {
                gm_b16_8 t167;
                GM_ST(void *, (uint8_t *)&t167, (void *)(gm_srfagufvviad7));
                GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(5));
                gm_l24 = t167;
            } else {
                gm_b16_8 t168;
                GM_ST(void *, (uint8_t *)&t168, (void *)(gm_s9r64t1166q1f));
                GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(4));
                gm_l24 = t168;
            }
            {
                void * t169 = gm_l2;
                gm_b16_8 t170 = gm_l24;
                gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                gm_t6j6smj7qoctu t172;
                GM_ST(gm_b16_8, ((uint8_t *)&t172 + 0), t170);
                GM_ST(gm_b16_8, ((uint8_t *)&t172 + 16), t171);
                gm_b16_8 t173 = gm_f_format_jf46ta8_sso7d0d((void *)NULL, cx, NULL, &t172);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                gm_b16_8 t175;
                GM_ST(void *, (uint8_t *)&t175, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(0));
                void * t176 = gm_l1;
                gm_tl874t2atnlh3 t177 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t176) + 4));
                gm_tl874t2atnlh3 t178 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l23) + 24));
                gm_t9qkh0rsooc8d t179;
                GM_ST(uint8_t, ((uint8_t *)&t179 + 0), ((uint8_t)13ULL));
                gm_b16_8 t180 = gm_f_empty_slice_6ld1tun();
                gm_t80lhgi01aeei t181;
                GM_ST(uint8_t, (uint8_t *)&t181 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t181 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t181 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t174);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t181 + 16), t179);
                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 24), t175);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t181 + 40), t177);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t181 + 52), t178);
                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 64), t180);
                gm_b0_1 t182 = gm_f_push_le0hqcb_sso7d0d((void *)NULL, cx, NULL, t169, &t181);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb30:;
        {
            uint8_t t183 = GM_LD(uint8_t, ((((uint8_t *)t33) + 64) + 0));
            uint8_t t184 = (uint8_t)(t183 == ((uint8_t)4ULL));
            if (!t184) {
                goto gm_lb31;
            }
            void * t185 = GM_LD(void *, ((((uint8_t *)t33) + 64) + 8));
            gm_l25 = t185;
            void * t186 = gm_l0;
            void * t187 = gm_l25;
            gm_b0_1 t188 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t186, t187);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb31:;
        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 196, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_params_ufsghpd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_params_ufsghpd F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* ps */
    uint8_t gm_l2; /* declare */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* p */
    void * gm_l7; /* t */
    void * gm_l8; /* d */
    gm_b16_8 gm_l9; /* ty */
    void * gm_l10; /* t */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t08olq97rscn3 gm_l13; /* n */
    uint8_t gm_l14; /* is_type */
    void * gm_l15; /* t */
    gm_t08olq97rscn3 gm_l16; /* id */
    gm_t9qkh0rsooc8d gm_l17; /* kind */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_t08olq97rscn3 gm_l20; /* n */
    GM_STACK_CHECK(&F, 915u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9qkh0rsooc8d gm_l21;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t27;
    {
        for (;;) {
            uint64_t t28 = gm_l4;
            uint64_t t29 = gm_l3;
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t31 = gm_l4;
                        gm_l5 = t31;
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t34 = gm_l5;
                        void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 56);
                        gm_l6 = t35;
                        {
                            {
                                void * t36 = gm_l6;
                                uint8_t t37 = (uint8_t)(GM_LD(void *, (((uint8_t *)t36) + 24)) != 0);
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                void * t38 = GM_LD(void *, (((uint8_t *)t36) + 24));
                                gm_l7 = t38;
                                void * t39 = gm_l0;
                                void * t40 = gm_l7;
                                gm_b0_1 t41 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            {
                                void * t42 = gm_l6;
                                uint8_t t43 = (uint8_t)(GM_LD(void *, (((uint8_t *)t42) + 32)) != 0);
                                if (!t43) {
                                    goto gm_lb9;
                                }
                                void * t44 = GM_LD(void *, (((uint8_t *)t42) + 32));
                                gm_l8 = t44;
                                void * t45 = gm_l0;
                                void * t46 = gm_l8;
                                gm_b0_1 t47 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint8_t t48 = gm_l2;
                        uint8_t t49 = (uint8_t)!t48;
                        if (t49) {
                            gm_b16_8 t50;
                            GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(0));
                            gm_l9 = t50;
                            {
                                {
                                    void * t51 = gm_l6;
                                    uint8_t t52 = (uint8_t)(GM_LD(void *, (((uint8_t *)t51) + 24)) != 0);
                                    if (!t52) {
                                        goto gm_lb11;
                                    }
                                    void * t53 = GM_LD(void *, (((uint8_t *)t51) + 24));
                                    gm_l10 = t53;
                                    void * t54 = gm_l0;
                                    void * t55 = GM_LD(void *, ((uint8_t *)t54));
                                    void * t56 = gm_l10;
                                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 80));
                                    gm_b16_8 t58 = gm_f_src_fjcc76p(t55, GM_CONV(gm_cseahvg8v7p0vs, t57));
                                    gm_l9 = t58;
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            void * t59 = gm_l6;
                            gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)t59));
                            gm_l11 = t60;
                            gm_l12 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t61 = gm_l12;
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint8_t t63 = (t61 < t62);
                                    if (!t63) {
                                        goto gm_lb12;
                                    }
                                    {
                                        void * t64 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                        uint64_t t66 = gm_l12;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l13), (((uint8_t *)t64) + (uintptr_t)t66 * 32), 32);
                                                }
                                                {
                                                    void * t67 = gm_l0;
                                                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                                                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                    gm_b16_8 t70 = gm_l9;
                                                    gm_t6j6smj7qoctu t71;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t69);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t71 + 16), t70);
                                                    gm_b16_8 t72 = gm_f_format_f6rro2t((void *)NULL, cx, NULL, &t71);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                                    gm_th2lqbo77pvsc t74;
                                                    memset(&t74, 0, sizeof t74);
                                                    gm_t6ok5tvcjc200 t75;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t73);
                                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t75 + 16), t74);
                                                    gm_b0_1 t76 = gm_f_def_once_pqgvduh((void *)NULL, cx, NULL, t67, t68, &t75);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb15;
                                            }
gm_lb16:;
                                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 48, 13);
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t77 = gm_l12;
                                    uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                                    gm_l12 = t78;
                                }
                            }
gm_lb12:;
                            goto gm_lb3;
                        }
                        gm_l14 = ((uint8_t)0);
                        {
                            {
                                void * t79 = gm_l6;
                                uint8_t t80 = (uint8_t)(GM_LD(void *, (((uint8_t *)t79) + 24)) != 0);
                                if (!t80) {
                                    goto gm_lb18;
                                }
                                void * t81 = GM_LD(void *, (((uint8_t *)t79) + 24));
                                gm_l15 = t81;
                                {
                                    {
                                        void * t82 = gm_l15;
                                        uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)t82) + 8) + 0));
                                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)6ULL));
                                        if (!t84) {
                                            goto gm_lb20;
                                        }
                                        memmove(((uint8_t *)&gm_l16), ((((uint8_t *)t82) + 8) + 8), 32);
                                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                        gm_b16_8 t86;
                                        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_s2737i1iq57nf));
                                        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(4));
                                        uint8_t t87 = (gm_eq0iqiubfm7e(((uint8_t *)&t85), ((uint8_t *)&t86)));
                                        gm_l14 = t87;
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                }
gm_lb19:;
                                goto gm_lb17;
                            }
gm_lb18:;
                        }
gm_lb17:;
                        uint8_t t88 = gm_l14;
                        if (t88) {
                            gm_t9qkh0rsooc8d t89;
                            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)15ULL));
                            gm_l17 = t89;
                        } else {
                            void * t90 = gm_l6;
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t90) + 16));
                            if (t91) {
                                gm_t9qkh0rsooc8d t92;
                                GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)7ULL));
                                gm_l21 = t92;
                            } else {
                                gm_t9qkh0rsooc8d t93;
                                GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
                                gm_l21 = t93;
                            }
                            gm_t9qkh0rsooc8d t94 = gm_l21;
                            gm_l17 = t94;
                        }
                        void * t95 = gm_l6;
                        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)t95));
                        gm_l18 = t96;
                        gm_l19 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t97 = gm_l19;
                                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint8_t t99 = (t97 < t98);
                                if (!t99) {
                                    goto gm_lb21;
                                }
                                {
                                    void * t100 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint64_t t102 = gm_l19;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l20), (((uint8_t *)t100) + (uintptr_t)t102 * 32), 32);
                                            }
                                            {
                                                void * t103 = gm_l0;
                                                gm_t9qkh0rsooc8d t104 = gm_l17;
                                                uint32_t t105 = GM_LD(uint32_t, ((((uint8_t *)&gm_l20) + 16) + 8));
                                                gm_b0_1 t106 = gm_f_declare_feg3ue0((void *)NULL, cx, NULL, t103, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l20)), t104, t105);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 58, 9);
                                    }
gm_lb24:;
                                }
gm_lb23:;
                                uint64_t t107 = gm_l19;
                                uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t108;
                            }
                        }
gm_lb21:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 40, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t109 = gm_l4;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t110;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_params_ufsghpd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_params_ufsghpd F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* ps */
    uint8_t gm_l2; /* declare */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* p */
    void * gm_l7; /* t */
    void * gm_l8; /* d */
    gm_b16_8 gm_l9; /* ty */
    void * gm_l10; /* t */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t08olq97rscn3 gm_l13; /* n */
    uint8_t gm_l14; /* is_type */
    void * gm_l15; /* t */
    gm_t08olq97rscn3 gm_l16; /* id */
    gm_t9qkh0rsooc8d gm_l17; /* kind */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_t08olq97rscn3 gm_l20; /* n */
    GM_STACK_CHECK(&F, 915u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9qkh0rsooc8d gm_l21;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t27;
    {
        for (;;) {
            uint64_t t28 = gm_l4;
            uint64_t t29 = gm_l3;
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t31 = gm_l4;
                        gm_l5 = t31;
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t34 = gm_l5;
                        void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 56);
                        gm_l6 = t35;
                        {
                            {
                                void * t36 = gm_l6;
                                uint8_t t37 = (uint8_t)(GM_LD(void *, (((uint8_t *)t36) + 24)) != 0);
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                void * t38 = GM_LD(void *, (((uint8_t *)t36) + 24));
                                gm_l7 = t38;
                                void * t39 = gm_l0;
                                void * t40 = gm_l7;
                                gm_b0_1 t41 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            {
                                void * t42 = gm_l6;
                                uint8_t t43 = (uint8_t)(GM_LD(void *, (((uint8_t *)t42) + 32)) != 0);
                                if (!t43) {
                                    goto gm_lb9;
                                }
                                void * t44 = GM_LD(void *, (((uint8_t *)t42) + 32));
                                gm_l8 = t44;
                                void * t45 = gm_l0;
                                void * t46 = gm_l8;
                                gm_b0_1 t47 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint8_t t48 = gm_l2;
                        uint8_t t49 = (uint8_t)!t48;
                        if (t49) {
                            gm_b16_8 t50;
                            GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(0));
                            gm_l9 = t50;
                            {
                                {
                                    void * t51 = gm_l6;
                                    uint8_t t52 = (uint8_t)(GM_LD(void *, (((uint8_t *)t51) + 24)) != 0);
                                    if (!t52) {
                                        goto gm_lb11;
                                    }
                                    void * t53 = GM_LD(void *, (((uint8_t *)t51) + 24));
                                    gm_l10 = t53;
                                    void * t54 = gm_l0;
                                    void * t55 = GM_LD(void *, ((uint8_t *)t54));
                                    void * t56 = gm_l10;
                                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 80));
                                    gm_b16_8 t58 = gm_f_src_fjcc76p(t55, GM_CONV(gm_cseahvg8v7p0vs, t57));
                                    gm_l9 = t58;
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            void * t59 = gm_l6;
                            gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)t59));
                            gm_l11 = t60;
                            gm_l12 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t61 = gm_l12;
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint8_t t63 = (t61 < t62);
                                    if (!t63) {
                                        goto gm_lb12;
                                    }
                                    {
                                        void * t64 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                        uint64_t t66 = gm_l12;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l13), (((uint8_t *)t64) + (uintptr_t)t66 * 32), 32);
                                                }
                                                {
                                                    void * t67 = gm_l0;
                                                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                                                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                    gm_b16_8 t70 = gm_l9;
                                                    gm_t6j6smj7qoctu t71;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t69);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t71 + 16), t70);
                                                    gm_b16_8 t72 = gm_f_format_f6rro2t_sso7d0d((void *)NULL, cx, NULL, &t71);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                                    gm_th2lqbo77pvsc t74;
                                                    memset(&t74, 0, sizeof t74);
                                                    gm_t6ok5tvcjc200 t75;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t73);
                                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t75 + 16), t74);
                                                    gm_b0_1 t76 = gm_f_def_once_pqgvduh_sso7d0d((void *)NULL, cx, NULL, t67, t68, &t75);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb15;
                                            }
gm_lb16:;
                                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 48, 13);
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t77 = gm_l12;
                                    uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                                    gm_l12 = t78;
                                }
                            }
gm_lb12:;
                            goto gm_lb3;
                        }
                        gm_l14 = ((uint8_t)0);
                        {
                            {
                                void * t79 = gm_l6;
                                uint8_t t80 = (uint8_t)(GM_LD(void *, (((uint8_t *)t79) + 24)) != 0);
                                if (!t80) {
                                    goto gm_lb18;
                                }
                                void * t81 = GM_LD(void *, (((uint8_t *)t79) + 24));
                                gm_l15 = t81;
                                {
                                    {
                                        void * t82 = gm_l15;
                                        uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)t82) + 8) + 0));
                                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)6ULL));
                                        if (!t84) {
                                            goto gm_lb20;
                                        }
                                        memmove(((uint8_t *)&gm_l16), ((((uint8_t *)t82) + 8) + 8), 32);
                                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                        gm_b16_8 t86;
                                        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_s2737i1iq57nf));
                                        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(4));
                                        uint8_t t87 = (gm_eq0iqiubfm7e(((uint8_t *)&t85), ((uint8_t *)&t86)));
                                        gm_l14 = t87;
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                }
gm_lb19:;
                                goto gm_lb17;
                            }
gm_lb18:;
                        }
gm_lb17:;
                        uint8_t t88 = gm_l14;
                        if (t88) {
                            gm_t9qkh0rsooc8d t89;
                            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)15ULL));
                            gm_l17 = t89;
                        } else {
                            void * t90 = gm_l6;
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t90) + 16));
                            if (t91) {
                                gm_t9qkh0rsooc8d t92;
                                GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)7ULL));
                                gm_l21 = t92;
                            } else {
                                gm_t9qkh0rsooc8d t93;
                                GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
                                gm_l21 = t93;
                            }
                            gm_t9qkh0rsooc8d t94 = gm_l21;
                            gm_l17 = t94;
                        }
                        void * t95 = gm_l6;
                        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)t95));
                        gm_l18 = t96;
                        gm_l19 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t97 = gm_l19;
                                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint8_t t99 = (t97 < t98);
                                if (!t99) {
                                    goto gm_lb21;
                                }
                                {
                                    void * t100 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint64_t t102 = gm_l19;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l20), (((uint8_t *)t100) + (uintptr_t)t102 * 32), 32);
                                            }
                                            {
                                                void * t103 = gm_l0;
                                                gm_t9qkh0rsooc8d t104 = gm_l17;
                                                uint32_t t105 = GM_LD(uint32_t, ((((uint8_t *)&gm_l20) + 16) + 8));
                                                gm_b0_1 t106 = gm_f_declare_feg3ue0_sso7d0d((void *)NULL, cx, NULL, t103, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l20)), t104, t105);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 58, 9);
                                    }
gm_lb24:;
                                }
gm_lb23:;
                                uint64_t t107 = gm_l19;
                                uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t108;
                            }
                        }
gm_lb21:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 40, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t109 = gm_l4;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t110;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sig_89f514c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sig_89f514c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sig_rest_gkcl8d2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_sig_rest_gkcl8d2 F;
    void * gm_l0; /* w */
    void * gm_l1; /* sg */
    void * gm_l2; /* r */
    gm_b16_8 gm_l3; /* effects */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 211u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t11 = gm_l1;
            uint8_t t12 = (uint8_t)(GM_LD(void *, (((uint8_t *)t11) + 24)) != 0);
            if (!t12) {
                goto gm_lb2;
            }
            void * t13 = GM_LD(void *, (((uint8_t *)t11) + 24));
            gm_l2 = t13;
            void * t14 = gm_l0;
            void * t15 = gm_l2;
            gm_b0_1 t16 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t17 = gm_l1;
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 32))[16] != 0);
            if (!t18) {
                goto gm_lb4;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 32));
            gm_l3 = t19;
            gm_l5 = ((uint64_t)0ULL);
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            gm_l4 = t20;
            {
                for (;;) {
                    uint64_t t21 = gm_l5;
                    uint64_t t22 = gm_l4;
                    uint8_t t23 = (t21 < t22);
                    if (!t23) {
                        goto gm_lb5;
                    }
                    {
                        {
                            {
                                uint64_t t24 = gm_l5;
                                gm_l6 = t24;
                                void * t25 = gm_l0;
                                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t28 = gm_l6;
                                void * t29 = (void *)(((uint8_t *)t26) + (uintptr_t)t28 * 96);
                                gm_b0_1 t30 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t25, t29);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 34, 9);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t31 = gm_l5;
                    uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t32;
                }
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sig_rest_gkcl8d2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_sig_rest_gkcl8d2 F;
    void * gm_l0; /* w */
    void * gm_l1; /* sg */
    void * gm_l2; /* r */
    gm_b16_8 gm_l3; /* effects */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 211u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t11 = gm_l1;
            uint8_t t12 = (uint8_t)(GM_LD(void *, (((uint8_t *)t11) + 24)) != 0);
            if (!t12) {
                goto gm_lb2;
            }
            void * t13 = GM_LD(void *, (((uint8_t *)t11) + 24));
            gm_l2 = t13;
            void * t14 = gm_l0;
            void * t15 = gm_l2;
            gm_b0_1 t16 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t17 = gm_l1;
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 32))[16] != 0);
            if (!t18) {
                goto gm_lb4;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 32));
            gm_l3 = t19;
            gm_l5 = ((uint64_t)0ULL);
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            gm_l4 = t20;
            {
                for (;;) {
                    uint64_t t21 = gm_l5;
                    uint64_t t22 = gm_l4;
                    uint8_t t23 = (t21 < t22);
                    if (!t23) {
                        goto gm_lb5;
                    }
                    {
                        {
                            {
                                uint64_t t24 = gm_l5;
                                gm_l6 = t24;
                                void * t25 = gm_l0;
                                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t28 = gm_l6;
                                void * t29 = (void *)(((uint8_t *)t26) + (uintptr_t)t28 * 96);
                                gm_b0_1 t30 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t25, t29);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 34, 9);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t31 = gm_l5;
                    uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t32;
                }
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_struct_members_0n9oe2e(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_struct_members_0n9oe2e F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* members */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l7; /* d */
    gm_b16_8 gm_l8; /* text */
    gm_b16_8 gm_l9; /* ty */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l12; /* n */
    gm_b16_8 gm_l14; /* e */
    GM_STACK_CHECK(&F, 861u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            uint64_t t21 = gm_l3;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l4;
                        gm_l5 = t23;
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t26 = gm_l5;
                        {
                            {
                                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 0));
                                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 8), 72);
                                void * t29 = gm_l0;
                                void * t30 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                gm_b0_1 t31 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t32 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 48)) != 0);
                                        if (!t32) {
                                            goto gm_lb9;
                                        }
                                        void * t33 = GM_LD(void *, (((uint8_t *)&F.l6) + 48));
                                        gm_l7 = t33;
                                        void * t34 = gm_l0;
                                        void * t35 = gm_l7;
                                        gm_b0_1 t36 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t34, t35);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                void * t37 = gm_l0;
                                void * t38 = GM_LD(void *, ((uint8_t *)t37));
                                gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 56));
                                gm_b16_8 t40 = gm_f_src_fjcc76p(t38, GM_CONV(gm_cseahvg8v7p0vs, t39));
                                gm_b16_8 t41 = gm_f_trim_fdrfe6i(t40);
                                gm_l8 = t41;
                                void * t42 = gm_l0;
                                void * t43 = GM_LD(void *, ((uint8_t *)t42));
                                void * t44 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                                gm_b16_8 t46 = gm_f_src_fjcc76p(t43, GM_CONV(gm_cseahvg8v7p0vs, t45));
                                gm_l9 = t46;
                                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 24));
                                gm_l10 = t47;
                                gm_l11 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t48 = gm_l11;
                                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint8_t t50 = (t48 < t49);
                                        if (!t50) {
                                            goto gm_lb10;
                                        }
                                        {
                                            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t53 = gm_l11;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)t51) + (uintptr_t)t53 * 32), 32);
                                                    }
                                                    {
                                                        void * t54 = gm_l0;
                                                        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 16));
                                                        gm_b16_8 t56 = gm_l8;
                                                        gm_th2lqbo77pvsc t57;
                                                        memset(&t57, 0, sizeof t57);
                                                        gm_t6ok5tvcjc200 t58;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t56);
                                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t58 + 16), t57);
                                                        gm_b0_1 t59 = gm_f_def_once_pqgvduh((void *)NULL, cx, NULL, t54, t55, &t58);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    {
                                                        void * t60 = gm_l2;
                                                        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                                        gm_b16_8 t62 = gm_l9;
                                                        gm_tl874t2atnlh3 t63 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 56));
                                                        gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 16));
                                                        gm_t9qkh0rsooc8d t65;
                                                        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)10ULL));
                                                        gm_b16_8 t66 = gm_f_empty_slice_6ld1tun();
                                                        gm_t80lhgi01aeei t67;
                                                        GM_ST(uint8_t, (uint8_t *)&t67 + 17, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t67 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t67 + 20, 0);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t61);
                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t67 + 16), t65);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 24), t62);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t67 + 40), t63);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t67 + 52), t64);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 64), t66);
                                                        gm_b0_1 t68 = gm_f_push_le0hqcb((void *)NULL, cx, NULL, t60, &t67);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb13;
                                                }
gm_lb14:;
                                                gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 143, 17);
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        uint64_t t69 = gm_l11;
                                        uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                        gm_l11 = t70;
                                    }
                                }
gm_lb10:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 0));
                                uint8_t t72 = (uint8_t)(t71 == ((uint8_t)1ULL));
                                if (!t72) {
                                    goto gm_lb15;
                                }
                                memmove(((uint8_t *)&F.l13), ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 8), 64);
                                void * t73 = gm_l0;
                                void * t74 = GM_LD(void *, ((uint8_t *)&F.l13));
                                gm_b0_1 t75 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t73, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t76 = gm_l0;
                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 8));
                                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                                void * t79 = gm_l2;
                                gm_b0_1 t80 = gm_f_struct_members_0n9oe2e((void *)NULL, cx, NULL, t76, t78, t79);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l13) + 24))[16] != 0);
                                        if (!t81) {
                                            goto gm_lb17;
                                        }
                                        gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 24));
                                        gm_l14 = t82;
                                        void * t83 = gm_l0;
                                        gm_b16_8 t84 = gm_l14;
                                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                                        void * t86 = gm_l2;
                                        gm_b0_1 t87 = gm_f_struct_members_0n9oe2e((void *)NULL, cx, NULL, t83, t85, t86);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 137, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 136, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l4;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t89;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_struct_members_0n9oe2e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_struct_members_0n9oe2e F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* members */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l7; /* d */
    gm_b16_8 gm_l8; /* text */
    gm_b16_8 gm_l9; /* ty */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l12; /* n */
    gm_b16_8 gm_l14; /* e */
    GM_STACK_CHECK(&F, 861u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            uint64_t t21 = gm_l3;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l4;
                        gm_l5 = t23;
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t26 = gm_l5;
                        {
                            {
                                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 0));
                                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 8), 72);
                                void * t29 = gm_l0;
                                void * t30 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                gm_b0_1 t31 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t32 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 48)) != 0);
                                        if (!t32) {
                                            goto gm_lb9;
                                        }
                                        void * t33 = GM_LD(void *, (((uint8_t *)&F.l6) + 48));
                                        gm_l7 = t33;
                                        void * t34 = gm_l0;
                                        void * t35 = gm_l7;
                                        gm_b0_1 t36 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t34, t35);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                void * t37 = gm_l0;
                                void * t38 = GM_LD(void *, ((uint8_t *)t37));
                                gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 56));
                                gm_b16_8 t40 = gm_f_src_fjcc76p(t38, GM_CONV(gm_cseahvg8v7p0vs, t39));
                                gm_b16_8 t41 = gm_f_trim_fdrfe6i(t40);
                                gm_l8 = t41;
                                void * t42 = gm_l0;
                                void * t43 = GM_LD(void *, ((uint8_t *)t42));
                                void * t44 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                                gm_b16_8 t46 = gm_f_src_fjcc76p(t43, GM_CONV(gm_cseahvg8v7p0vs, t45));
                                gm_l9 = t46;
                                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 24));
                                gm_l10 = t47;
                                gm_l11 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t48 = gm_l11;
                                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint8_t t50 = (t48 < t49);
                                        if (!t50) {
                                            goto gm_lb10;
                                        }
                                        {
                                            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t53 = gm_l11;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)t51) + (uintptr_t)t53 * 32), 32);
                                                    }
                                                    {
                                                        void * t54 = gm_l0;
                                                        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 16));
                                                        gm_b16_8 t56 = gm_l8;
                                                        gm_th2lqbo77pvsc t57;
                                                        memset(&t57, 0, sizeof t57);
                                                        gm_t6ok5tvcjc200 t58;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t56);
                                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t58 + 16), t57);
                                                        gm_b0_1 t59 = gm_f_def_once_pqgvduh_sso7d0d((void *)NULL, cx, NULL, t54, t55, &t58);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    {
                                                        void * t60 = gm_l2;
                                                        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                                        gm_b16_8 t62 = gm_l9;
                                                        gm_tl874t2atnlh3 t63 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 56));
                                                        gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 16));
                                                        gm_t9qkh0rsooc8d t65;
                                                        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)10ULL));
                                                        gm_b16_8 t66 = gm_f_empty_slice_6ld1tun();
                                                        gm_t80lhgi01aeei t67;
                                                        GM_ST(uint8_t, (uint8_t *)&t67 + 17, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t67 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t67 + 20, 0);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t61);
                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t67 + 16), t65);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 24), t62);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t67 + 40), t63);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t67 + 52), t64);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 64), t66);
                                                        gm_b0_1 t68 = gm_f_push_le0hqcb_sso7d0d((void *)NULL, cx, NULL, t60, &t67);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb13;
                                                }
gm_lb14:;
                                                gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 143, 17);
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        uint64_t t69 = gm_l11;
                                        uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                        gm_l11 = t70;
                                    }
                                }
gm_lb10:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 0));
                                uint8_t t72 = (uint8_t)(t71 == ((uint8_t)1ULL));
                                if (!t72) {
                                    goto gm_lb15;
                                }
                                memmove(((uint8_t *)&F.l13), ((((uint8_t *)t24) + (uintptr_t)t26 * 80) + 8), 64);
                                void * t73 = gm_l0;
                                void * t74 = GM_LD(void *, ((uint8_t *)&F.l13));
                                gm_b0_1 t75 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t73, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t76 = gm_l0;
                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 8));
                                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                                void * t79 = gm_l2;
                                gm_b0_1 t80 = gm_f_struct_members_0n9oe2e_sso7d0d((void *)NULL, cx, NULL, t76, t78, t79);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l13) + 24))[16] != 0);
                                        if (!t81) {
                                            goto gm_lb17;
                                        }
                                        gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 24));
                                        gm_l14 = t82;
                                        void * t83 = gm_l0;
                                        gm_b16_8 t84 = gm_l14;
                                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                                        void * t86 = gm_l2;
                                        gm_b0_1 t87 = gm_f_struct_members_0n9oe2e_sso7d0d((void *)NULL, cx, NULL, t83, t85, t86);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 137, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 136, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l4;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t89;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_top_binding_pp9dk39(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3) {
    struct gm_fr_top_binding_pp9dk39 F;
    void * gm_l0; /* w */
    void * gm_l1; /* it */
    void * gm_l2; /* b */
    void * gm_l3; /* out */
    void * gm_l4; /* t */
    gm_t08olq97rscn3 gm_l5; /* name */
    gm_tf5srh4mp4b3i gm_l6; /* decl */
    uint64_t gm_l7; /* d */
    gm_t9qkh0rsooc8d gm_l8; /* kind */
    gm_b16_8 gm_l9; /* detail */
    uint64_t gm_l10; /* d */
    void * gm_l13; /* init */
    void * gm_l14; /* inner */
    void * gm_l15; /* lit */
    uint64_t gm_l16; /* d */
    void * gm_l17; /* lit */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    uint64_t gm_l21; /* d */
    uint64_t gm_l23; /* m */
    uint32_t gm_l24; /* first */
    void * gm_l25; /* f */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* i */
    void * gm_l29; /* m */
    gm_t08olq97rscn3 gm_l30; /* n */
    GM_STACK_CHECK(&F, 1834u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    gm_t9qkh0rsooc8d gm_l35;
    gm_teepl8pehm8q4 gm_l36;
    gm_t9805qtonbsag gm_l37;
    {
        {
            {
                void * t55 = gm_l2;
                uint8_t t56 = (uint8_t)(GM_LD(void *, (((uint8_t *)t55) + 24)) != 0);
                if (!t56) {
                    goto gm_lb2;
                }
                void * t57 = GM_LD(void *, (((uint8_t *)t55) + 24));
                gm_l4 = t57;
                void * t58 = gm_l0;
                void * t59 = gm_l4;
                gm_b0_1 t60 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t58, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t61 = gm_l2;
        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t61) + 8) + 8));
        uint8_t t63 = (!(t62 == ((uint64_t)1ULL)));
        if (t63) {
            void * t64 = gm_l0;
            void * t65 = gm_l2;
            void * t66 = GM_LD(void *, (((uint8_t *)t65) + 40));
            gm_b0_1 t67 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t64, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t68 = gm_l2;
        void * t69 = GM_LD(void *, (((uint8_t *)t68) + 8));
        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t70, gm_src94heo671ss5e, 251, 13);
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t69) + (uintptr_t)((uint64_t)0ULL) * 32), 32);
        gm_tf5srh4mp4b3i t71;
        memset(&t71, 0, sizeof t71);
        gm_l6 = t71;
        {
            {
                void * t72 = gm_l0;
                void * t73 = GM_LD(void *, ((uint8_t *)t72));
                void * t74 = GM_LD(void *, ((uint8_t *)t73));
                void * t75 = gm_l0;
                uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_tf5srh4mp4b3i t78 = gm_f_lookup_59juqoo(t74, t76, t77);
                gm_l32 = t78;
                uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
                if (!t79) {
                    goto gm_lb4;
                }
                uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                gm_l7 = t80;
                void * t81 = gm_l0;
                void * t82 = GM_LD(void *, ((uint8_t *)t81));
                void * t83 = GM_LD(void *, ((uint8_t *)t82));
                void * t84 = GM_LD(void *, (((uint8_t *)t83) + 240));
                uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 240) + 8));
                uint64_t t86 = gm_l7;
                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_src94heo671ss5e, 254, 12);
                gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t84) + (uintptr_t)t86 * 216) + 16));
                gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 16));
                uint8_t t89 = (gm_eqff85ac10o3(((uint8_t *)&t87), ((uint8_t *)&t88)));
                if (t89) {
                    uint64_t t90 = gm_l7;
                    gm_tf5srh4mp4b3i t91;
                    GM_ST(uint8_t, (uint8_t *)&t91 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t91 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t91 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t91), t90);
                    ((uint8_t *)&t91)[8] = 1;
                    gm_l6 = t91;
                }
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        gm_t9qkh0rsooc8d t92;
        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)7ULL));
        gm_l8 = t92;
        gm_b16_8 t93;
        GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(0));
        gm_l9 = t93;
    }
    {
        {
            {
                uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (!t94) {
                    goto gm_lb6;
                }
                uint64_t t95 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                gm_l10 = t95;
                {
                    void * t96 = gm_l0;
                    uint64_t t97 = gm_l10;
                    gm_tsncjtib3j1l1 t98;
                    GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t98 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t98 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t98 + 16, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)0ULL));
                    GM_ST(uint64_t, ((uint8_t *)&t98 + 8), t97);
                    gm_b0_1 t99 = gm_f_ensure_hover_3epdjmk((void *)NULL, cx, NULL, t96, &t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t100 = gm_l0;
                    void * t101 = GM_LD(void *, ((uint8_t *)t100));
                    uint64_t t102 = gm_l10;
                    gm_f_decl_item_a57s8if((void *)&F.l11, (void *)NULL, cx, NULL, t101, t102);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                gm_t9qkh0rsooc8d t103 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 16));
                gm_l8 = t103;
                gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 24));
                gm_l9 = t104;
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
        gm_trqfvmjtt4sij t105;
        gm_f_list_uc1atd0((void *)&t105, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t105;
        void * t106 = gm_l2;
        void * t107 = GM_LD(void *, (((uint8_t *)t106) + 40));
        gm_l13 = t107;
        {
            for (;;) {
                void * t108 = gm_l13;
                uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t108) + 8) + 0));
                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)34ULL));
                if (!t110) {
                    goto gm_lb7;
                }
                void * t111 = GM_LD(void *, (((((uint8_t *)t108) + 8) + 8) + 16));
                gm_l14 = t111;
                {
                    void * t112 = gm_l14;
                    gm_l13 = t112;
                }
gm_lb9:;
            }
        }
gm_lb7:;
        void * t113 = gm_l13;
        {
            {
                uint8_t t114 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                uint8_t t115 = (uint8_t)(t114 == ((uint8_t)35ULL));
                if (!t115) {
                    goto gm_lb11;
                }
                void * t116 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                gm_l15 = t116;
                {
                    {
                        uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (t117) {
                            goto gm_lb13;
                        }
                        gm_l33 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l33 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 269, 16);
                }
gm_lb12:;
                uint8_t t118 = gm_l33;
                if (t118) {
                    gm_t9qkh0rsooc8d t119;
                    GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)1ULL));
                    gm_l8 = t119;
                }
                void * t120 = gm_l0;
                void * t121 = gm_l15;
                gm_b0_1 t122 = gm_f_fn_literal_sodo3l0((void *)NULL, cx, NULL, t120, t121);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb10;
            }
gm_lb11:;
            {
                {
                    {
                        uint8_t t123 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                        uint8_t t124 = (uint8_t)(t123 == ((uint8_t)31ULL));
                        if (!t124) {
                            goto gm_lb17;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    {
                        uint8_t t125 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                        uint8_t t126 = (uint8_t)(t125 == ((uint8_t)32ULL));
                        if (!t126) {
                            goto gm_lb18;
                        }
                        goto gm_lb16;
                    }
gm_lb18:;
                    {
                        uint8_t t127 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                        uint8_t t128 = (uint8_t)(t127 == ((uint8_t)33ULL));
                        if (!t128) {
                            goto gm_lb19;
                        }
                        goto gm_lb16;
                    }
gm_lb19:;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    {
                        uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (t129) {
                            goto gm_lb21;
                        }
                        gm_l34 = ((uint8_t)1);
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        gm_l34 = ((uint8_t)0);
                        goto gm_lb20;
                    }
gm_lb22:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 273, 16);
                }
gm_lb20:;
                uint8_t t130 = gm_l34;
                if (t130) {
                    void * t131 = gm_l13;
                    {
                        {
                            uint8_t t132 = GM_LD(uint8_t, ((((uint8_t *)t131) + 8) + 0));
                            uint8_t t133 = (uint8_t)(t132 == ((uint8_t)31ULL));
                            if (!t133) {
                                goto gm_lb24;
                            }
                            gm_t9qkh0rsooc8d t134;
                            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)3ULL));
                            gm_l35 = t134;
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t131) + 8) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)32ULL));
                            if (!t136) {
                                goto gm_lb25;
                            }
                            gm_t9qkh0rsooc8d t137;
                            GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)4ULL));
                            gm_l35 = t137;
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            gm_t9qkh0rsooc8d t138;
                            GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)5ULL));
                            gm_l35 = t138;
                            goto gm_lb23;
                        }
gm_lb26:;
                        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 274, 24);
                    }
gm_lb23:;
                    gm_t9qkh0rsooc8d t139 = gm_l35;
                    gm_l8 = t139;
                }
                void * t140 = gm_l0;
                void * t141 = gm_l13;
                void * t142 = (void *)((uint8_t *)&F.l12);
                gm_b0_1 t143 = gm_f_type_lit_lm0h7k6((void *)NULL, cx, NULL, t140, t141, t142);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t144;
                GM_ST(void *, (uint8_t *)&t144, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(0));
                gm_l9 = t144;
                {
                    {
                        uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (!t145) {
                            goto gm_lb28;
                        }
                        uint64_t t146 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l16 = t146;
                        {
                            {
                                void * t147 = gm_l13;
                                uint8_t t148 = GM_LD(uint8_t, ((((uint8_t *)t147) + 8) + 0));
                                uint8_t t149 = (uint8_t)(t148 == ((uint8_t)33ULL));
                                if (!t149) {
                                    goto gm_lb30;
                                }
                                void * t150 = GM_LD(void *, ((((uint8_t *)t147) + 8) + 8));
                                gm_l17 = t150;
                                gm_l19 = ((uint64_t)0ULL);
                                void * t151 = gm_l17;
                                uint64_t t152 = GM_LD(uint64_t, ((((uint8_t *)t151) + 24) + 8));
                                gm_l18 = t152;
                                {
                                    for (;;) {
                                        uint64_t t153 = gm_l19;
                                        uint64_t t154 = gm_l18;
                                        uint8_t t155 = (t153 < t154);
                                        if (!t155) {
                                            goto gm_lb31;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t156 = gm_l19;
                                                    gm_l20 = t156;
                                                    void * t157 = gm_l0;
                                                    uint64_t t158 = gm_l16;
                                                    uint64_t t159 = gm_l20;
                                                    if (!((uint64_t)(t159) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src94heo671ss5e, 285, 76);
                                                    uint32_t t160 = (uint32_t)t159;
                                                    gm_tn68el8d14vku t161;
                                                    GM_ST(uint32_t, (uint8_t *)&t161 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t161 + 0), t158);
                                                    GM_ST(uint32_t, ((uint8_t *)&t161 + 8), t160);
                                                    gm_tsncjtib3j1l1 t162;
                                                    GM_ST(uint8_t, (uint8_t *)&t162 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t162 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t162 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)1ULL));
                                                    GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t162 + 8), t161);
                                                    gm_b0_1 t163 = gm_f_ensure_hover_3epdjmk((void *)NULL, cx, NULL, t157, &t162);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb34;
                                                }
gm_lb35:;
                                                gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 285, 21);
                                            }
gm_lb34:;
                                        }
gm_lb33:;
                                        uint64_t t164 = gm_l19;
                                        uint64_t t165 = (uint64_t)((uint64_t)t164 + (uint64_t)((uint64_t)1ULL));
                                        gm_l19 = t165;
                                    }
                                }
gm_lb31:;
                                goto gm_lb29;
                            }
gm_lb30:;
                        }
gm_lb29:;
                        goto gm_lb27;
                    }
gm_lb28:;
                }
gm_lb27:;
                goto gm_lb10;
            }
gm_lb15:;
            {
                uint8_t t166 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                uint8_t t167 = (uint8_t)(t166 == ((uint8_t)37ULL));
                if (!t167) {
                    goto gm_lb36;
                }
                void * t168 = gm_l0;
                void * t169 = gm_l2;
                void * t170 = GM_LD(void *, (((uint8_t *)t169) + 40));
                gm_b0_1 t171 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t168, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t172 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (!t172) {
                            goto gm_lb38;
                        }
                        uint64_t t173 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l21 = t173;
                        {
                            {
                                {
                                    void * t174 = gm_l0;
                                    void * t175 = GM_LD(void *, ((uint8_t *)t174));
                                    uint64_t t176 = gm_l21;
                                    gm_f_decl_done_mk70ol9((void *)&gm_l36, (void *)NULL, cx, NULL, t175, t176);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l36))[112] != 0);
                                if (!t177) {
                                    goto gm_lb40;
                                }
                                {
                                    memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l36), 112);
                                }
                                {
                                    {
                                        uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 0));
                                        uint8_t t179 = (uint8_t)(t178 == ((uint8_t)10ULL));
                                        if (!t179) {
                                            goto gm_lb42;
                                        }
                                        uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                        gm_l23 = t180;
                                        gm_t9qkh0rsooc8d t181;
                                        GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)0ULL));
                                        gm_l8 = t181;
                                        {
                                            {
                                                void * t182 = gm_l0;
                                                uint64_t t183 = gm_l23;
                                                gm_t9805qtonbsag t184 = gm_f_first_file_of_umgolc2((void *)NULL, cx, NULL, t182, t183);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l37 = t184;
                                                uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l37))[4] != 0);
                                                if (!t185) {
                                                    goto gm_lb44;
                                                }
                                                uint32_t t186 = GM_LD(uint32_t, ((uint8_t *)&gm_l37));
                                                gm_l24 = t186;
                                                void * t187 = gm_l0;
                                                void * t188 = gm_l13;
                                                gm_tl874t2atnlh3 t189 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t188) + 80));
                                                uint32_t t190 = gm_l24;
                                                gm_tl874t2atnlh3 t191;
                                                GM_ST(uint32_t, ((uint8_t *)&t191 + 0), t190);
                                                GM_ST(uint32_t, ((uint8_t *)&t191 + 4), ((uint32_t)0ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t191 + 8), ((uint32_t)0ULL));
                                                gm_b0_1 t192 = gm_f_add_ref_tgbe5vc((void *)NULL, cx, NULL, t187, t189, t191);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb43;
                                            }
gm_lb44:;
                                        }
gm_lb43:;
                                        goto gm_lb41;
                                    }
gm_lb42:;
                                }
gm_lb41:;
                                goto gm_lb39;
                            }
gm_lb40:;
                        }
gm_lb39:;
                        goto gm_lb37;
                    }
gm_lb38:;
                }
gm_lb37:;
                goto gm_lb10;
            }
gm_lb36:;
            {
                uint8_t t193 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                uint8_t t194 = (uint8_t)(t193 == ((uint8_t)38ULL));
                if (!t194) {
                    goto gm_lb45;
                }
                void * t195 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                gm_l25 = t195;
                gm_t9qkh0rsooc8d t196;
                GM_ST(uint8_t, ((uint8_t *)&t196 + 0), ((uint8_t)0ULL));
                gm_l8 = t196;
                void * t197 = gm_l0;
                void * t198 = gm_l2;
                void * t199 = GM_LD(void *, (((uint8_t *)t198) + 40));
                gm_b0_1 t200 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t197, t199);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l27 = ((uint64_t)0ULL);
                void * t201 = gm_l25;
                uint64_t t202 = GM_LD(uint64_t, ((((uint8_t *)t201) + 24) + 8));
                gm_l26 = t202;
                {
                    for (;;) {
                        uint64_t t203 = gm_l27;
                        uint64_t t204 = gm_l26;
                        uint8_t t205 = (t203 < t204);
                        if (!t205) {
                            goto gm_lb46;
                        }
                        {
                            {
                                {
                                    uint64_t t206 = gm_l27;
                                    gm_l28 = t206;
                                    void * t207 = gm_l25;
                                    void * t208 = GM_LD(void *, (((uint8_t *)t207) + 24));
                                    uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 24) + 8));
                                    uint64_t t210 = gm_l28;
                                    if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_src94heo671ss5e, 306, 23);
                                    void * t211 = (void *)(((uint8_t *)t208) + (uintptr_t)t210 * 144);
                                    gm_l29 = t211;
                                    {
                                        {
                                            {
                                                void * t212 = gm_l29;
                                                uint8_t t213 = GM_LD(uint8_t, ((((uint8_t *)t212) + 16) + 0));
                                                uint8_t t214 = (uint8_t)(t213 == ((uint8_t)0ULL));
                                                if (!t214) {
                                                    goto gm_lb52;
                                                }
                                                memmove(((uint8_t *)&gm_l30), ((((uint8_t *)t212) + 16) + 8), 32);
                                                memmove(((uint8_t *)&F.l31), (((((uint8_t *)t212) + 16) + 8) + 32), 72);
                                            }
                                            {
                                                void * t215 = (void *)((uint8_t *)&F.l12);
                                                gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l30));
                                                void * t217 = gm_l0;
                                                void * t218 = GM_LD(void *, ((uint8_t *)t217));
                                                gm_tl874t2atnlh3 t219 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l31) + 56));
                                                gm_t9qkh0rsooc8d t220;
                                                GM_ST(uint8_t, ((uint8_t *)&t220 + 0), ((uint8_t)1ULL));
                                                gm_b16_8 t221 = gm_f_src_fjcc76p(t218, GM_CONV(gm_cseahvg8v7p0vs, t219));
                                                void * t222 = gm_l29;
                                                gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t222) + 128));
                                                gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l30) + 16));
                                                gm_b16_8 t225 = gm_f_empty_slice_6ld1tun();
                                                gm_t80lhgi01aeei t226;
                                                GM_ST(uint8_t, (uint8_t *)&t226 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t226 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t226 + 20, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t226 + 0), t216);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t226 + 16), t220);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t226 + 24), t221);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t226 + 40), t223);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t226 + 52), t224);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t226 + 64), t225);
                                                gm_b0_1 t227 = gm_f_push_le0hqcb((void *)NULL, cx, NULL, t215, &t226);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb51;
                                        }
gm_lb52:;
                                    }
gm_lb51:;
                                    goto gm_lb49;
                                }
gm_lb50:;
                                gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 305, 13);
                            }
gm_lb49:;
                        }
gm_lb48:;
                        uint64_t t228 = gm_l27;
                        uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                        gm_l27 = t229;
                    }
                }
gm_lb46:;
                goto gm_lb10;
            }
gm_lb45:;
            {
                void * t230 = gm_l0;
                void * t231 = gm_l2;
                void * t232 = GM_LD(void *, (((uint8_t *)t231) + 40));
                gm_b0_1 t233 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t230, t232);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb10;
            }
gm_lb53:;
            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 267, 5);
        }
gm_lb10:;
    }
    {
        void * t234 = gm_l3;
        gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_t9qkh0rsooc8d t236 = gm_l8;
        gm_b16_8 t237 = gm_l9;
        void * t238 = gm_l1;
        gm_tl874t2atnlh3 t239 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t238) + 4));
        gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 16));
        gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_t80lhgi01aeei t242;
        GM_ST(uint8_t, (uint8_t *)&t242 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t242 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t242 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 0), t235);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t242 + 16), t236);
        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 24), t237);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t242 + 40), t239);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t242 + 52), t240);
        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 64), t241);
        gm_b0_1 t243 = gm_f_push_le0hqcb((void *)NULL, cx, NULL, t234, &t242);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_top_binding_pp9dk39_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3) {
    struct gm_fr_top_binding_pp9dk39 F;
    void * gm_l0; /* w */
    void * gm_l1; /* it */
    void * gm_l2; /* b */
    void * gm_l3; /* out */
    void * gm_l4; /* t */
    gm_t08olq97rscn3 gm_l5; /* name */
    gm_tf5srh4mp4b3i gm_l6; /* decl */
    uint64_t gm_l7; /* d */
    gm_t9qkh0rsooc8d gm_l8; /* kind */
    gm_b16_8 gm_l9; /* detail */
    uint64_t gm_l10; /* d */
    void * gm_l13; /* init */
    void * gm_l14; /* inner */
    void * gm_l15; /* lit */
    uint64_t gm_l16; /* d */
    void * gm_l17; /* lit */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    uint64_t gm_l21; /* d */
    uint64_t gm_l23; /* m */
    uint32_t gm_l24; /* first */
    void * gm_l25; /* f */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* i */
    void * gm_l29; /* m */
    gm_t08olq97rscn3 gm_l30; /* n */
    GM_STACK_CHECK(&F, 1834u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    gm_t9qkh0rsooc8d gm_l35;
    gm_teepl8pehm8q4 gm_l36;
    gm_t9805qtonbsag gm_l37;
    {
        {
            {
                void * t55 = gm_l2;
                uint8_t t56 = (uint8_t)(GM_LD(void *, (((uint8_t *)t55) + 24)) != 0);
                if (!t56) {
                    goto gm_lb2;
                }
                void * t57 = GM_LD(void *, (((uint8_t *)t55) + 24));
                gm_l4 = t57;
                void * t58 = gm_l0;
                void * t59 = gm_l4;
                gm_b0_1 t60 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t58, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t61 = gm_l2;
        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t61) + 8) + 8));
        uint8_t t63 = (!(t62 == ((uint64_t)1ULL)));
        if (t63) {
            void * t64 = gm_l0;
            void * t65 = gm_l2;
            void * t66 = GM_LD(void *, (((uint8_t *)t65) + 40));
            gm_b0_1 t67 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t64, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t68 = gm_l2;
        void * t69 = GM_LD(void *, (((uint8_t *)t68) + 8));
        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t70, gm_src94heo671ss5e, 251, 13);
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t69) + (uintptr_t)((uint64_t)0ULL) * 32), 32);
        gm_tf5srh4mp4b3i t71;
        memset(&t71, 0, sizeof t71);
        gm_l6 = t71;
        {
            {
                void * t72 = gm_l0;
                void * t73 = GM_LD(void *, ((uint8_t *)t72));
                void * t74 = GM_LD(void *, ((uint8_t *)t73));
                void * t75 = gm_l0;
                uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_tf5srh4mp4b3i t78 = gm_f_lookup_59juqoo(t74, t76, t77);
                gm_l32 = t78;
                uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
                if (!t79) {
                    goto gm_lb4;
                }
                uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                gm_l7 = t80;
                void * t81 = gm_l0;
                void * t82 = GM_LD(void *, ((uint8_t *)t81));
                void * t83 = GM_LD(void *, ((uint8_t *)t82));
                void * t84 = GM_LD(void *, (((uint8_t *)t83) + 240));
                uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 240) + 8));
                uint64_t t86 = gm_l7;
                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_src94heo671ss5e, 254, 12);
                gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t84) + (uintptr_t)t86 * 216) + 16));
                gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 16));
                uint8_t t89 = (gm_eqff85ac10o3(((uint8_t *)&t87), ((uint8_t *)&t88)));
                if (t89) {
                    uint64_t t90 = gm_l7;
                    gm_tf5srh4mp4b3i t91;
                    GM_ST(uint8_t, (uint8_t *)&t91 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t91 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t91 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t91), t90);
                    ((uint8_t *)&t91)[8] = 1;
                    gm_l6 = t91;
                }
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        gm_t9qkh0rsooc8d t92;
        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)7ULL));
        gm_l8 = t92;
        gm_b16_8 t93;
        GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(0));
        gm_l9 = t93;
    }
    {
        {
            {
                uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (!t94) {
                    goto gm_lb6;
                }
                uint64_t t95 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                gm_l10 = t95;
                {
                    void * t96 = gm_l0;
                    uint64_t t97 = gm_l10;
                    gm_tsncjtib3j1l1 t98;
                    GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t98 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t98 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t98 + 16, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)0ULL));
                    GM_ST(uint64_t, ((uint8_t *)&t98 + 8), t97);
                    gm_b0_1 t99 = gm_f_ensure_hover_3epdjmk_sso7d0d((void *)NULL, cx, NULL, t96, &t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t100 = gm_l0;
                    void * t101 = GM_LD(void *, ((uint8_t *)t100));
                    uint64_t t102 = gm_l10;
                    gm_f_decl_item_a57s8if_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, t101, t102);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                gm_t9qkh0rsooc8d t103 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 16));
                gm_l8 = t103;
                gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 24));
                gm_l9 = t104;
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
        gm_trqfvmjtt4sij t105;
        gm_f_list_uc1atd0_sso7d0d((void *)&t105, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t105;
        void * t106 = gm_l2;
        void * t107 = GM_LD(void *, (((uint8_t *)t106) + 40));
        gm_l13 = t107;
        {
            for (;;) {
                void * t108 = gm_l13;
                uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t108) + 8) + 0));
                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)34ULL));
                if (!t110) {
                    goto gm_lb7;
                }
                void * t111 = GM_LD(void *, (((((uint8_t *)t108) + 8) + 8) + 16));
                gm_l14 = t111;
                {
                    void * t112 = gm_l14;
                    gm_l13 = t112;
                }
gm_lb9:;
            }
        }
gm_lb7:;
        void * t113 = gm_l13;
        {
            {
                uint8_t t114 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                uint8_t t115 = (uint8_t)(t114 == ((uint8_t)35ULL));
                if (!t115) {
                    goto gm_lb11;
                }
                void * t116 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                gm_l15 = t116;
                {
                    {
                        uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (t117) {
                            goto gm_lb13;
                        }
                        gm_l33 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l33 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 269, 16);
                }
gm_lb12:;
                uint8_t t118 = gm_l33;
                if (t118) {
                    gm_t9qkh0rsooc8d t119;
                    GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)1ULL));
                    gm_l8 = t119;
                }
                void * t120 = gm_l0;
                void * t121 = gm_l15;
                gm_b0_1 t122 = gm_f_fn_literal_sodo3l0_sso7d0d((void *)NULL, cx, NULL, t120, t121);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb10;
            }
gm_lb11:;
            {
                {
                    {
                        uint8_t t123 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                        uint8_t t124 = (uint8_t)(t123 == ((uint8_t)31ULL));
                        if (!t124) {
                            goto gm_lb17;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    {
                        uint8_t t125 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                        uint8_t t126 = (uint8_t)(t125 == ((uint8_t)32ULL));
                        if (!t126) {
                            goto gm_lb18;
                        }
                        goto gm_lb16;
                    }
gm_lb18:;
                    {
                        uint8_t t127 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                        uint8_t t128 = (uint8_t)(t127 == ((uint8_t)33ULL));
                        if (!t128) {
                            goto gm_lb19;
                        }
                        goto gm_lb16;
                    }
gm_lb19:;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    {
                        uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (t129) {
                            goto gm_lb21;
                        }
                        gm_l34 = ((uint8_t)1);
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        gm_l34 = ((uint8_t)0);
                        goto gm_lb20;
                    }
gm_lb22:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 273, 16);
                }
gm_lb20:;
                uint8_t t130 = gm_l34;
                if (t130) {
                    void * t131 = gm_l13;
                    {
                        {
                            uint8_t t132 = GM_LD(uint8_t, ((((uint8_t *)t131) + 8) + 0));
                            uint8_t t133 = (uint8_t)(t132 == ((uint8_t)31ULL));
                            if (!t133) {
                                goto gm_lb24;
                            }
                            gm_t9qkh0rsooc8d t134;
                            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)3ULL));
                            gm_l35 = t134;
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t131) + 8) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)32ULL));
                            if (!t136) {
                                goto gm_lb25;
                            }
                            gm_t9qkh0rsooc8d t137;
                            GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)4ULL));
                            gm_l35 = t137;
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            gm_t9qkh0rsooc8d t138;
                            GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)5ULL));
                            gm_l35 = t138;
                            goto gm_lb23;
                        }
gm_lb26:;
                        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 274, 24);
                    }
gm_lb23:;
                    gm_t9qkh0rsooc8d t139 = gm_l35;
                    gm_l8 = t139;
                }
                void * t140 = gm_l0;
                void * t141 = gm_l13;
                void * t142 = (void *)((uint8_t *)&F.l12);
                gm_b0_1 t143 = gm_f_type_lit_lm0h7k6_sso7d0d((void *)NULL, cx, NULL, t140, t141, t142);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t144;
                GM_ST(void *, (uint8_t *)&t144, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(0));
                gm_l9 = t144;
                {
                    {
                        uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (!t145) {
                            goto gm_lb28;
                        }
                        uint64_t t146 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l16 = t146;
                        {
                            {
                                void * t147 = gm_l13;
                                uint8_t t148 = GM_LD(uint8_t, ((((uint8_t *)t147) + 8) + 0));
                                uint8_t t149 = (uint8_t)(t148 == ((uint8_t)33ULL));
                                if (!t149) {
                                    goto gm_lb30;
                                }
                                void * t150 = GM_LD(void *, ((((uint8_t *)t147) + 8) + 8));
                                gm_l17 = t150;
                                gm_l19 = ((uint64_t)0ULL);
                                void * t151 = gm_l17;
                                uint64_t t152 = GM_LD(uint64_t, ((((uint8_t *)t151) + 24) + 8));
                                gm_l18 = t152;
                                {
                                    for (;;) {
                                        uint64_t t153 = gm_l19;
                                        uint64_t t154 = gm_l18;
                                        uint8_t t155 = (t153 < t154);
                                        if (!t155) {
                                            goto gm_lb31;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t156 = gm_l19;
                                                    gm_l20 = t156;
                                                    void * t157 = gm_l0;
                                                    uint64_t t158 = gm_l16;
                                                    uint64_t t159 = gm_l20;
                                                    if (!((uint64_t)(t159) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src94heo671ss5e, 285, 76);
                                                    uint32_t t160 = (uint32_t)t159;
                                                    gm_tn68el8d14vku t161;
                                                    GM_ST(uint32_t, (uint8_t *)&t161 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t161 + 0), t158);
                                                    GM_ST(uint32_t, ((uint8_t *)&t161 + 8), t160);
                                                    gm_tsncjtib3j1l1 t162;
                                                    GM_ST(uint8_t, (uint8_t *)&t162 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t162 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t162 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)1ULL));
                                                    GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t162 + 8), t161);
                                                    gm_b0_1 t163 = gm_f_ensure_hover_3epdjmk_sso7d0d((void *)NULL, cx, NULL, t157, &t162);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb34;
                                                }
gm_lb35:;
                                                gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 285, 21);
                                            }
gm_lb34:;
                                        }
gm_lb33:;
                                        uint64_t t164 = gm_l19;
                                        uint64_t t165 = (uint64_t)((uint64_t)t164 + (uint64_t)((uint64_t)1ULL));
                                        gm_l19 = t165;
                                    }
                                }
gm_lb31:;
                                goto gm_lb29;
                            }
gm_lb30:;
                        }
gm_lb29:;
                        goto gm_lb27;
                    }
gm_lb28:;
                }
gm_lb27:;
                goto gm_lb10;
            }
gm_lb15:;
            {
                uint8_t t166 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                uint8_t t167 = (uint8_t)(t166 == ((uint8_t)37ULL));
                if (!t167) {
                    goto gm_lb36;
                }
                void * t168 = gm_l0;
                void * t169 = gm_l2;
                void * t170 = GM_LD(void *, (((uint8_t *)t169) + 40));
                gm_b0_1 t171 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t168, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t172 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (!t172) {
                            goto gm_lb38;
                        }
                        uint64_t t173 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l21 = t173;
                        {
                            {
                                {
                                    void * t174 = gm_l0;
                                    void * t175 = GM_LD(void *, ((uint8_t *)t174));
                                    uint64_t t176 = gm_l21;
                                    gm_f_decl_done_mk70ol9_sso7d0d((void *)&gm_l36, (void *)NULL, cx, NULL, t175, t176);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l36))[112] != 0);
                                if (!t177) {
                                    goto gm_lb40;
                                }
                                {
                                    memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l36), 112);
                                }
                                {
                                    {
                                        uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 0));
                                        uint8_t t179 = (uint8_t)(t178 == ((uint8_t)10ULL));
                                        if (!t179) {
                                            goto gm_lb42;
                                        }
                                        uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                        gm_l23 = t180;
                                        gm_t9qkh0rsooc8d t181;
                                        GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)0ULL));
                                        gm_l8 = t181;
                                        {
                                            {
                                                void * t182 = gm_l0;
                                                uint64_t t183 = gm_l23;
                                                gm_t9805qtonbsag t184 = gm_f_first_file_of_umgolc2_sso7d0d((void *)NULL, cx, NULL, t182, t183);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l37 = t184;
                                                uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l37))[4] != 0);
                                                if (!t185) {
                                                    goto gm_lb44;
                                                }
                                                uint32_t t186 = GM_LD(uint32_t, ((uint8_t *)&gm_l37));
                                                gm_l24 = t186;
                                                void * t187 = gm_l0;
                                                void * t188 = gm_l13;
                                                gm_tl874t2atnlh3 t189 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t188) + 80));
                                                uint32_t t190 = gm_l24;
                                                gm_tl874t2atnlh3 t191;
                                                GM_ST(uint32_t, ((uint8_t *)&t191 + 0), t190);
                                                GM_ST(uint32_t, ((uint8_t *)&t191 + 4), ((uint32_t)0ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t191 + 8), ((uint32_t)0ULL));
                                                gm_b0_1 t192 = gm_f_add_ref_tgbe5vc_sso7d0d((void *)NULL, cx, NULL, t187, t189, t191);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb43;
                                            }
gm_lb44:;
                                        }
gm_lb43:;
                                        goto gm_lb41;
                                    }
gm_lb42:;
                                }
gm_lb41:;
                                goto gm_lb39;
                            }
gm_lb40:;
                        }
gm_lb39:;
                        goto gm_lb37;
                    }
gm_lb38:;
                }
gm_lb37:;
                goto gm_lb10;
            }
gm_lb36:;
            {
                uint8_t t193 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                uint8_t t194 = (uint8_t)(t193 == ((uint8_t)38ULL));
                if (!t194) {
                    goto gm_lb45;
                }
                void * t195 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                gm_l25 = t195;
                gm_t9qkh0rsooc8d t196;
                GM_ST(uint8_t, ((uint8_t *)&t196 + 0), ((uint8_t)0ULL));
                gm_l8 = t196;
                void * t197 = gm_l0;
                void * t198 = gm_l2;
                void * t199 = GM_LD(void *, (((uint8_t *)t198) + 40));
                gm_b0_1 t200 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t197, t199);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l27 = ((uint64_t)0ULL);
                void * t201 = gm_l25;
                uint64_t t202 = GM_LD(uint64_t, ((((uint8_t *)t201) + 24) + 8));
                gm_l26 = t202;
                {
                    for (;;) {
                        uint64_t t203 = gm_l27;
                        uint64_t t204 = gm_l26;
                        uint8_t t205 = (t203 < t204);
                        if (!t205) {
                            goto gm_lb46;
                        }
                        {
                            {
                                {
                                    uint64_t t206 = gm_l27;
                                    gm_l28 = t206;
                                    void * t207 = gm_l25;
                                    void * t208 = GM_LD(void *, (((uint8_t *)t207) + 24));
                                    uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 24) + 8));
                                    uint64_t t210 = gm_l28;
                                    if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_src94heo671ss5e, 306, 23);
                                    void * t211 = (void *)(((uint8_t *)t208) + (uintptr_t)t210 * 144);
                                    gm_l29 = t211;
                                    {
                                        {
                                            {
                                                void * t212 = gm_l29;
                                                uint8_t t213 = GM_LD(uint8_t, ((((uint8_t *)t212) + 16) + 0));
                                                uint8_t t214 = (uint8_t)(t213 == ((uint8_t)0ULL));
                                                if (!t214) {
                                                    goto gm_lb52;
                                                }
                                                memmove(((uint8_t *)&gm_l30), ((((uint8_t *)t212) + 16) + 8), 32);
                                                memmove(((uint8_t *)&F.l31), (((((uint8_t *)t212) + 16) + 8) + 32), 72);
                                            }
                                            {
                                                void * t215 = (void *)((uint8_t *)&F.l12);
                                                gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l30));
                                                void * t217 = gm_l0;
                                                void * t218 = GM_LD(void *, ((uint8_t *)t217));
                                                gm_tl874t2atnlh3 t219 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l31) + 56));
                                                gm_t9qkh0rsooc8d t220;
                                                GM_ST(uint8_t, ((uint8_t *)&t220 + 0), ((uint8_t)1ULL));
                                                gm_b16_8 t221 = gm_f_src_fjcc76p(t218, GM_CONV(gm_cseahvg8v7p0vs, t219));
                                                void * t222 = gm_l29;
                                                gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t222) + 128));
                                                gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l30) + 16));
                                                gm_b16_8 t225 = gm_f_empty_slice_6ld1tun();
                                                gm_t80lhgi01aeei t226;
                                                GM_ST(uint8_t, (uint8_t *)&t226 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t226 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t226 + 20, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t226 + 0), t216);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t226 + 16), t220);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t226 + 24), t221);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t226 + 40), t223);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t226 + 52), t224);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t226 + 64), t225);
                                                gm_b0_1 t227 = gm_f_push_le0hqcb_sso7d0d((void *)NULL, cx, NULL, t215, &t226);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb51;
                                        }
gm_lb52:;
                                    }
gm_lb51:;
                                    goto gm_lb49;
                                }
gm_lb50:;
                                gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 305, 13);
                            }
gm_lb49:;
                        }
gm_lb48:;
                        uint64_t t228 = gm_l27;
                        uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                        gm_l27 = t229;
                    }
                }
gm_lb46:;
                goto gm_lb10;
            }
gm_lb45:;
            {
                void * t230 = gm_l0;
                void * t231 = gm_l2;
                void * t232 = GM_LD(void *, (((uint8_t *)t231) + 40));
                gm_b0_1 t233 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t230, t232);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb10;
            }
gm_lb53:;
            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 267, 5);
        }
gm_lb10:;
    }
    {
        void * t234 = gm_l3;
        gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_t9qkh0rsooc8d t236 = gm_l8;
        gm_b16_8 t237 = gm_l9;
        void * t238 = gm_l1;
        gm_tl874t2atnlh3 t239 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t238) + 4));
        gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 16));
        gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_t80lhgi01aeei t242;
        GM_ST(uint8_t, (uint8_t *)&t242 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t242 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t242 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 0), t235);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t242 + 16), t236);
        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 24), t237);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t242 + 40), t239);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t242 + 52), t240);
        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 64), t241);
        gm_b0_1 t243 = gm_f_push_le0hqcb_sso7d0d((void *)NULL, cx, NULL, t234, &t242);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_type_lit_lm0h7k6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_type_lit_lm0h7k6 F;
    void * gm_l0; /* w */
    void * gm_l1; /* e */
    void * gm_l2; /* out */
    void * gm_l3; /* lit */
    gm_b16_8 gm_l4; /* ps */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    void * gm_l8; /* lit */
    gm_b16_8 gm_l9; /* ps */
    void * gm_l10; /* t */
    void * gm_l11; /* lit */
    gm_b16_8 gm_l12; /* ps */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* i */
    void * gm_l16; /* op */
    void * gm_l17; /* r */
    void * gm_l18; /* d */
    gm_b16_8 gm_l19; /* detail */
    void * gm_l20; /* inner */
    GM_STACK_CHECK(&F, 1309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t30 = gm_l1;
    {
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)31ULL));
            if (!t32) {
                goto gm_lb2;
            }
            void * t33 = GM_LD(void *, ((((uint8_t *)t30) + 8) + 8));
            gm_l3 = t33;
            void * t34 = gm_l0;
            void * t35 = gm_l3;
            uint32_t t36 = GM_LD(uint32_t, ((((uint8_t *)t35) + 56) + 8));
            gm_b0_1 t37 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t34, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t38 = gm_l3;
                    uint8_t t39 = (uint8_t)((((uint8_t *)t38))[16] != 0);
                    if (!t39) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)t38));
                    gm_l4 = t40;
                    void * t41 = gm_l0;
                    gm_b16_8 t42 = gm_l4;
                    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                    gm_b0_1 t44 = gm_f_params_ufsghpd((void *)NULL, cx, NULL, t41, t43, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            gm_l6 = ((uint64_t)0ULL);
            void * t45 = gm_l3;
            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 24) + 8));
            gm_l5 = t46;
            {
                for (;;) {
                    uint64_t t47 = gm_l6;
                    uint64_t t48 = gm_l5;
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb5;
                    }
                    {
                        {
                            {
                                uint64_t t50 = gm_l6;
                                gm_l7 = t50;
                                void * t51 = gm_l0;
                                void * t52 = gm_l3;
                                void * t53 = GM_LD(void *, (((uint8_t *)t52) + 24));
                                uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 24) + 8));
                                uint64_t t55 = gm_l7;
                                if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_src94heo671ss5e, 97, 49);
                                void * t56 = GM_LD(void *, ((((uint8_t *)t53) + (uintptr_t)t55 * 56) + 32));
                                gm_b0_1 t57 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t51, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 97, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t58 = gm_l6;
                    uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t59;
                }
            }
gm_lb5:;
            void * t60 = gm_l0;
            void * t61 = gm_l3;
            gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)t61) + 40));
            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
            void * t64 = gm_l2;
            gm_b0_1 t65 = gm_f_struct_members_0n9oe2e((void *)NULL, cx, NULL, t60, t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t66 = gm_l0;
            gm_f_pop_scope_vgka5ae(t66);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)32ULL));
            if (!t68) {
                goto gm_lb10;
            }
            void * t69 = GM_LD(void *, ((((uint8_t *)t30) + 8) + 8));
            gm_l8 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l8;
            uint32_t t72 = GM_LD(uint32_t, ((((uint8_t *)t71) + 64) + 8));
            gm_b0_1 t73 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t70, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t74 = gm_l8;
                    uint8_t t75 = (uint8_t)(((((uint8_t *)t74) + 8))[16] != 0);
                    if (!t75) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)t74) + 8));
                    gm_l9 = t76;
                    void * t77 = gm_l0;
                    gm_b16_8 t78 = gm_l9;
                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                    gm_b0_1 t80 = gm_f_params_ufsghpd((void *)NULL, cx, NULL, t77, t79, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
            }
gm_lb11:;
            {
                {
                    void * t81 = gm_l8;
                    uint8_t t82 = (uint8_t)(GM_LD(void *, ((uint8_t *)t81)) != 0);
                    if (!t82) {
                        goto gm_lb14;
                    }
                    void * t83 = GM_LD(void *, ((uint8_t *)t81));
                    gm_l10 = t83;
                    void * t84 = gm_l0;
                    void * t85 = gm_l10;
                    gm_b0_1 t86 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb13;
                }
gm_lb14:;
            }
gm_lb13:;
            void * t87 = gm_l0;
            void * t88 = gm_l8;
            gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t88) + 48));
            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
            void * t91 = gm_l2;
            gm_b0_1 t92 = gm_f_union_members_sg9s47f((void *)NULL, cx, NULL, t87, t90, t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t93 = gm_l0;
            gm_f_pop_scope_vgka5ae(t93);
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)33ULL));
            if (!t95) {
                goto gm_lb15;
            }
            void * t96 = GM_LD(void *, ((((uint8_t *)t30) + 8) + 8));
            gm_l11 = t96;
            void * t97 = gm_l0;
            void * t98 = gm_l11;
            uint32_t t99 = GM_LD(uint32_t, ((((uint8_t *)t98) + 40) + 8));
            gm_b0_1 t100 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t97, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t101 = gm_l11;
                    uint8_t t102 = (uint8_t)((((uint8_t *)t101))[16] != 0);
                    if (!t102) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)t101));
                    gm_l12 = t103;
                    void * t104 = gm_l0;
                    gm_b16_8 t105 = gm_l12;
                    gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&t105));
                    gm_b0_1 t107 = gm_f_params_ufsghpd((void *)NULL, cx, NULL, t104, t106, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb16;
                }
gm_lb17:;
            }
gm_lb16:;
            gm_l14 = ((uint64_t)0ULL);
            void * t108 = gm_l11;
            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t108) + 24) + 8));
            gm_l13 = t109;
            {
                for (;;) {
                    uint64_t t110 = gm_l14;
                    uint64_t t111 = gm_l13;
                    uint8_t t112 = (t110 < t111);
                    if (!t112) {
                        goto gm_lb18;
                    }
                    {
                        {
                            {
                                uint64_t t113 = gm_l14;
                                gm_l15 = t113;
                                void * t114 = gm_l11;
                                void * t115 = GM_LD(void *, (((uint8_t *)t114) + 24));
                                uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)t114) + 24) + 8));
                                uint64_t t117 = gm_l15;
                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_src94heo671ss5e, 112, 24);
                                void * t118 = (void *)(((uint8_t *)t115) + (uintptr_t)t117 * 88);
                                gm_l16 = t118;
                                void * t119 = gm_l0;
                                void * t120 = gm_l16;
                                uint32_t t121 = GM_LD(uint32_t, ((((uint8_t *)t120) + 72) + 8));
                                gm_b0_1 t122 = gm_f_push_scope_u4jfguj((void *)NULL, cx, NULL, t119, t121);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t123 = gm_l0;
                                void * t124 = gm_l16;
                                gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)t124) + 40));
                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                gm_b0_1 t127 = gm_f_params_ufsghpd((void *)NULL, cx, NULL, t123, t126, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        void * t128 = gm_l16;
                                        uint8_t t129 = (uint8_t)(GM_LD(void *, (((uint8_t *)t128) + 56)) != 0);
                                        if (!t129) {
                                            goto gm_lb24;
                                        }
                                        void * t130 = GM_LD(void *, (((uint8_t *)t128) + 56));
                                        gm_l17 = t130;
                                        void * t131 = gm_l0;
                                        void * t132 = gm_l17;
                                        gm_b0_1 t133 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t131, t132);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                }
gm_lb23:;
                                {
                                    {
                                        void * t134 = gm_l16;
                                        uint8_t t135 = (uint8_t)(GM_LD(void *, (((uint8_t *)t134) + 64)) != 0);
                                        if (!t135) {
                                            goto gm_lb26;
                                        }
                                        void * t136 = GM_LD(void *, (((uint8_t *)t134) + 64));
                                        gm_l18 = t136;
                                        void * t137 = gm_l0;
                                        void * t138 = gm_l18;
                                        gm_b0_1 t139 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t137, t138);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                }
gm_lb25:;
                                void * t140 = gm_l0;
                                gm_f_pop_scope_vgka5ae(t140);
                                void * t141 = gm_l0;
                                void * t142 = GM_LD(void *, ((uint8_t *)t141));
                                void * t143 = gm_l16;
                                gm_tl874t2atnlh3 t144 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t143) + 72));
                                gm_b16_8 t145 = gm_f_src_fjcc76p(t142, GM_CONV(gm_cseahvg8v7p0vs, t144));
                                gm_b16_8 t146 = gm_f_trim_fdrfe6i(t145);
                                gm_l19 = t146;
                                void * t147 = gm_l2;
                                void * t148 = gm_l16;
                                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)t148));
                                gm_b16_8 t150 = gm_l19;
                                void * t151 = gm_l16;
                                gm_tl874t2atnlh3 t152 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t151) + 72));
                                void * t153 = gm_l16;
                                gm_tl874t2atnlh3 t154 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t153) + 16));
                                gm_t9qkh0rsooc8d t155;
                                GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)12ULL));
                                gm_b16_8 t156 = gm_f_empty_slice_6ld1tun();
                                gm_t80lhgi01aeei t157;
                                GM_ST(uint8_t, (uint8_t *)&t157 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t157 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t157 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t149);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t157 + 16), t155);
                                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 24), t150);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t157 + 40), t152);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t157 + 52), t154);
                                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 64), t156);
                                gm_b0_1 t158 = gm_f_push_le0hqcb((void *)NULL, cx, NULL, t147, &t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 111, 13);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t159 = gm_l14;
                    uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                    gm_l14 = t160;
                }
            }
gm_lb18:;
            void * t161 = gm_l0;
            gm_f_pop_scope_vgka5ae(t161);
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t162 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t163 = (uint8_t)(t162 == ((uint8_t)34ULL));
            if (!t163) {
                goto gm_lb27;
            }
            void * t164 = GM_LD(void *, (((((uint8_t *)t30) + 8) + 8) + 16));
            gm_l20 = t164;
            void * t165 = gm_l0;
            void * t166 = gm_l20;
            void * t167 = gm_l2;
            gm_b0_1 t168 = gm_f_type_lit_lm0h7k6((void *)NULL, cx, NULL, t165, t166, t167);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb27:;
        {
            void * t169 = gm_l0;
            void * t170 = gm_l1;
            gm_b0_1 t171 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t169, t170);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb28:;
        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 93, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_type_lit_lm0h7k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_type_lit_lm0h7k6 F;
    void * gm_l0; /* w */
    void * gm_l1; /* e */
    void * gm_l2; /* out */
    void * gm_l3; /* lit */
    gm_b16_8 gm_l4; /* ps */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    void * gm_l8; /* lit */
    gm_b16_8 gm_l9; /* ps */
    void * gm_l10; /* t */
    void * gm_l11; /* lit */
    gm_b16_8 gm_l12; /* ps */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* i */
    void * gm_l16; /* op */
    void * gm_l17; /* r */
    void * gm_l18; /* d */
    gm_b16_8 gm_l19; /* detail */
    void * gm_l20; /* inner */
    GM_STACK_CHECK(&F, 1309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t30 = gm_l1;
    {
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)31ULL));
            if (!t32) {
                goto gm_lb2;
            }
            void * t33 = GM_LD(void *, ((((uint8_t *)t30) + 8) + 8));
            gm_l3 = t33;
            void * t34 = gm_l0;
            void * t35 = gm_l3;
            uint32_t t36 = GM_LD(uint32_t, ((((uint8_t *)t35) + 56) + 8));
            gm_b0_1 t37 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t34, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t38 = gm_l3;
                    uint8_t t39 = (uint8_t)((((uint8_t *)t38))[16] != 0);
                    if (!t39) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)t38));
                    gm_l4 = t40;
                    void * t41 = gm_l0;
                    gm_b16_8 t42 = gm_l4;
                    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                    gm_b0_1 t44 = gm_f_params_ufsghpd_sso7d0d((void *)NULL, cx, NULL, t41, t43, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            gm_l6 = ((uint64_t)0ULL);
            void * t45 = gm_l3;
            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 24) + 8));
            gm_l5 = t46;
            {
                for (;;) {
                    uint64_t t47 = gm_l6;
                    uint64_t t48 = gm_l5;
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb5;
                    }
                    {
                        {
                            {
                                uint64_t t50 = gm_l6;
                                gm_l7 = t50;
                                void * t51 = gm_l0;
                                void * t52 = gm_l3;
                                void * t53 = GM_LD(void *, (((uint8_t *)t52) + 24));
                                uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 24) + 8));
                                uint64_t t55 = gm_l7;
                                if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_src94heo671ss5e, 97, 49);
                                void * t56 = GM_LD(void *, ((((uint8_t *)t53) + (uintptr_t)t55 * 56) + 32));
                                gm_b0_1 t57 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t51, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 97, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t58 = gm_l6;
                    uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t59;
                }
            }
gm_lb5:;
            void * t60 = gm_l0;
            void * t61 = gm_l3;
            gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)t61) + 40));
            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
            void * t64 = gm_l2;
            gm_b0_1 t65 = gm_f_struct_members_0n9oe2e_sso7d0d((void *)NULL, cx, NULL, t60, t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t66 = gm_l0;
            gm_f_pop_scope_vgka5ae(t66);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)32ULL));
            if (!t68) {
                goto gm_lb10;
            }
            void * t69 = GM_LD(void *, ((((uint8_t *)t30) + 8) + 8));
            gm_l8 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l8;
            uint32_t t72 = GM_LD(uint32_t, ((((uint8_t *)t71) + 64) + 8));
            gm_b0_1 t73 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t70, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t74 = gm_l8;
                    uint8_t t75 = (uint8_t)(((((uint8_t *)t74) + 8))[16] != 0);
                    if (!t75) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)t74) + 8));
                    gm_l9 = t76;
                    void * t77 = gm_l0;
                    gm_b16_8 t78 = gm_l9;
                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                    gm_b0_1 t80 = gm_f_params_ufsghpd_sso7d0d((void *)NULL, cx, NULL, t77, t79, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
            }
gm_lb11:;
            {
                {
                    void * t81 = gm_l8;
                    uint8_t t82 = (uint8_t)(GM_LD(void *, ((uint8_t *)t81)) != 0);
                    if (!t82) {
                        goto gm_lb14;
                    }
                    void * t83 = GM_LD(void *, ((uint8_t *)t81));
                    gm_l10 = t83;
                    void * t84 = gm_l0;
                    void * t85 = gm_l10;
                    gm_b0_1 t86 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb13;
                }
gm_lb14:;
            }
gm_lb13:;
            void * t87 = gm_l0;
            void * t88 = gm_l8;
            gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t88) + 48));
            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
            void * t91 = gm_l2;
            gm_b0_1 t92 = gm_f_union_members_sg9s47f_sso7d0d((void *)NULL, cx, NULL, t87, t90, t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t93 = gm_l0;
            gm_f_pop_scope_vgka5ae(t93);
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)33ULL));
            if (!t95) {
                goto gm_lb15;
            }
            void * t96 = GM_LD(void *, ((((uint8_t *)t30) + 8) + 8));
            gm_l11 = t96;
            void * t97 = gm_l0;
            void * t98 = gm_l11;
            uint32_t t99 = GM_LD(uint32_t, ((((uint8_t *)t98) + 40) + 8));
            gm_b0_1 t100 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t97, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t101 = gm_l11;
                    uint8_t t102 = (uint8_t)((((uint8_t *)t101))[16] != 0);
                    if (!t102) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)t101));
                    gm_l12 = t103;
                    void * t104 = gm_l0;
                    gm_b16_8 t105 = gm_l12;
                    gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&t105));
                    gm_b0_1 t107 = gm_f_params_ufsghpd_sso7d0d((void *)NULL, cx, NULL, t104, t106, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb16;
                }
gm_lb17:;
            }
gm_lb16:;
            gm_l14 = ((uint64_t)0ULL);
            void * t108 = gm_l11;
            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t108) + 24) + 8));
            gm_l13 = t109;
            {
                for (;;) {
                    uint64_t t110 = gm_l14;
                    uint64_t t111 = gm_l13;
                    uint8_t t112 = (t110 < t111);
                    if (!t112) {
                        goto gm_lb18;
                    }
                    {
                        {
                            {
                                uint64_t t113 = gm_l14;
                                gm_l15 = t113;
                                void * t114 = gm_l11;
                                void * t115 = GM_LD(void *, (((uint8_t *)t114) + 24));
                                uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)t114) + 24) + 8));
                                uint64_t t117 = gm_l15;
                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_src94heo671ss5e, 112, 24);
                                void * t118 = (void *)(((uint8_t *)t115) + (uintptr_t)t117 * 88);
                                gm_l16 = t118;
                                void * t119 = gm_l0;
                                void * t120 = gm_l16;
                                uint32_t t121 = GM_LD(uint32_t, ((((uint8_t *)t120) + 72) + 8));
                                gm_b0_1 t122 = gm_f_push_scope_u4jfguj_sso7d0d((void *)NULL, cx, NULL, t119, t121);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t123 = gm_l0;
                                void * t124 = gm_l16;
                                gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)t124) + 40));
                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                gm_b0_1 t127 = gm_f_params_ufsghpd_sso7d0d((void *)NULL, cx, NULL, t123, t126, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        void * t128 = gm_l16;
                                        uint8_t t129 = (uint8_t)(GM_LD(void *, (((uint8_t *)t128) + 56)) != 0);
                                        if (!t129) {
                                            goto gm_lb24;
                                        }
                                        void * t130 = GM_LD(void *, (((uint8_t *)t128) + 56));
                                        gm_l17 = t130;
                                        void * t131 = gm_l0;
                                        void * t132 = gm_l17;
                                        gm_b0_1 t133 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t131, t132);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                }
gm_lb23:;
                                {
                                    {
                                        void * t134 = gm_l16;
                                        uint8_t t135 = (uint8_t)(GM_LD(void *, (((uint8_t *)t134) + 64)) != 0);
                                        if (!t135) {
                                            goto gm_lb26;
                                        }
                                        void * t136 = GM_LD(void *, (((uint8_t *)t134) + 64));
                                        gm_l18 = t136;
                                        void * t137 = gm_l0;
                                        void * t138 = gm_l18;
                                        gm_b0_1 t139 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t137, t138);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                }
gm_lb25:;
                                void * t140 = gm_l0;
                                gm_f_pop_scope_vgka5ae(t140);
                                void * t141 = gm_l0;
                                void * t142 = GM_LD(void *, ((uint8_t *)t141));
                                void * t143 = gm_l16;
                                gm_tl874t2atnlh3 t144 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t143) + 72));
                                gm_b16_8 t145 = gm_f_src_fjcc76p(t142, GM_CONV(gm_cseahvg8v7p0vs, t144));
                                gm_b16_8 t146 = gm_f_trim_fdrfe6i(t145);
                                gm_l19 = t146;
                                void * t147 = gm_l2;
                                void * t148 = gm_l16;
                                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)t148));
                                gm_b16_8 t150 = gm_l19;
                                void * t151 = gm_l16;
                                gm_tl874t2atnlh3 t152 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t151) + 72));
                                void * t153 = gm_l16;
                                gm_tl874t2atnlh3 t154 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t153) + 16));
                                gm_t9qkh0rsooc8d t155;
                                GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)12ULL));
                                gm_b16_8 t156 = gm_f_empty_slice_6ld1tun();
                                gm_t80lhgi01aeei t157;
                                GM_ST(uint8_t, (uint8_t *)&t157 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t157 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t157 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t149);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t157 + 16), t155);
                                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 24), t150);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t157 + 40), t152);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t157 + 52), t154);
                                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 64), t156);
                                gm_b0_1 t158 = gm_f_push_le0hqcb_sso7d0d((void *)NULL, cx, NULL, t147, &t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 111, 13);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t159 = gm_l14;
                    uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                    gm_l14 = t160;
                }
            }
gm_lb18:;
            void * t161 = gm_l0;
            gm_f_pop_scope_vgka5ae(t161);
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t162 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
            uint8_t t163 = (uint8_t)(t162 == ((uint8_t)34ULL));
            if (!t163) {
                goto gm_lb27;
            }
            void * t164 = GM_LD(void *, (((((uint8_t *)t30) + 8) + 8) + 16));
            gm_l20 = t164;
            void * t165 = gm_l0;
            void * t166 = gm_l20;
            void * t167 = gm_l2;
            gm_b0_1 t168 = gm_f_type_lit_lm0h7k6_sso7d0d((void *)NULL, cx, NULL, t165, t166, t167);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb27:;
        {
            void * t169 = gm_l0;
            void * t170 = gm_l1;
            gm_b0_1 t171 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t169, t170);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb28:;
        gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 93, 5);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_type_literal_nnom1cv(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_type_literal_nnom1cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_union_members_sg9s47f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_union_members_sg9s47f F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* members */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l7; /* p */
    void * gm_l8; /* x */
    gm_b16_8 gm_l9; /* text */
    gm_b16_8 gm_l10; /* detail */
    void * gm_l11; /* p */
    gm_t63o49kghhc9t gm_l12; /* sp */
    gm_b16_8 gm_l14; /* e */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            uint64_t t21 = gm_l3;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l4;
                        gm_l5 = t23;
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t26 = gm_l5;
                        {
                            {
                                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 0));
                                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                {
                                    memmove(((uint8_t *)&F.l6), ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 8), 64);
                                }
                                {
                                    {
                                        uint8_t t29 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 32)) != 0);
                                        if (!t29) {
                                            goto gm_lb9;
                                        }
                                        void * t30 = GM_LD(void *, (((uint8_t *)&F.l6) + 32));
                                        gm_l7 = t30;
                                        void * t31 = gm_l0;
                                        void * t32 = gm_l7;
                                        gm_b0_1 t33 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t31, t32);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                {
                                    {
                                        uint8_t t34 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 40)) != 0);
                                        if (!t34) {
                                            goto gm_lb11;
                                        }
                                        void * t35 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                        gm_l8 = t35;
                                        void * t36 = gm_l0;
                                        void * t37 = gm_l8;
                                        gm_b0_1 t38 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t36, t37);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                void * t39 = gm_l0;
                                void * t40 = GM_LD(void *, ((uint8_t *)t39));
                                gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 48));
                                gm_b16_8 t42 = gm_f_src_fjcc76p(t40, GM_CONV(gm_cseahvg8v7p0vs, t41));
                                gm_b16_8 t43 = gm_f_trim_fdrfe6i(t42);
                                gm_l9 = t43;
                                {
                                    void * t44 = gm_l0;
                                    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 16));
                                    gm_b16_8 t46 = gm_l9;
                                    gm_th2lqbo77pvsc t47;
                                    memset(&t47, 0, sizeof t47);
                                    gm_t6ok5tvcjc200 t48;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t46);
                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t48 + 16), t47);
                                    gm_b0_1 t49 = gm_f_def_once_pqgvduh((void *)NULL, cx, NULL, t44, t45, &t48);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_b16_8 t50;
                                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(0));
                                gm_l10 = t50;
                                {
                                    {
                                        uint8_t t51 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 32)) != 0);
                                        if (!t51) {
                                            goto gm_lb13;
                                        }
                                        void * t52 = GM_LD(void *, (((uint8_t *)&F.l6) + 32));
                                        gm_l11 = t52;
                                        void * t53 = gm_l0;
                                        void * t54 = GM_LD(void *, ((uint8_t *)t53));
                                        void * t55 = gm_l11;
                                        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
                                        gm_b16_8 t57 = gm_f_src_fjcc76p(t54, GM_CONV(gm_cseahvg8v7p0vs, t56));
                                        gm_tnpifv20irnph t58;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t57);
                                        gm_b16_8 t59 = gm_f_format_407qqln((void *)NULL, cx, NULL, t58);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
                                        gm_l10 = t60;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                }
gm_lb12:;
                                {
                                    void * t61 = gm_l2;
                                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                    gm_b16_8 t63 = gm_l10;
                                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 48));
                                    gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 16));
                                    gm_t9qkh0rsooc8d t66;
                                    GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)11ULL));
                                    gm_b16_8 t67 = gm_f_empty_slice_6ld1tun();
                                    gm_t80lhgi01aeei t68;
                                    GM_ST(uint8_t, (uint8_t *)&t68 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t68 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t68 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t62);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t68 + 16), t66);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t68 + 24), t63);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t68 + 40), t64);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t68 + 52), t65);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t68 + 64), t67);
                                    gm_b0_1 t69 = gm_f_push_le0hqcb((void *)NULL, cx, NULL, t61, &t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 0));
                                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)2ULL));
                                if (!t71) {
                                    goto gm_lb14;
                                }
                                memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 8), 24);
                                void * t72 = gm_l0;
                                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                gm_b0_1 t74 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb14:;
                            {
                                uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 0));
                                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)1ULL));
                                if (!t76) {
                                    goto gm_lb15;
                                }
                                memmove(((uint8_t *)&F.l13), ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 8), 64);
                                void * t77 = gm_l0;
                                void * t78 = GM_LD(void *, ((uint8_t *)&F.l13));
                                gm_b0_1 t79 = gm_f_expr_kih3eo8((void *)NULL, cx, NULL, t77, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t80 = gm_l0;
                                gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 8));
                                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                                void * t83 = gm_l2;
                                gm_b0_1 t84 = gm_f_union_members_sg9s47f((void *)NULL, cx, NULL, t80, t82, t83);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t85 = (uint8_t)(((((uint8_t *)&F.l13) + 24))[16] != 0);
                                        if (!t85) {
                                            goto gm_lb17;
                                        }
                                        gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 24));
                                        gm_l14 = t86;
                                        void * t87 = gm_l0;
                                        gm_b16_8 t88 = gm_l14;
                                        gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                                        void * t90 = gm_l2;
                                        gm_b0_1 t91 = gm_f_union_members_sg9s47f((void *)NULL, cx, NULL, t87, t89, t90);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 166, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 165, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t92 = gm_l4;
            uint64_t t93 = (uint64_t)((uint64_t)t92 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t93;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_union_members_sg9s47f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_union_members_sg9s47f F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* members */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    void * gm_l7; /* p */
    void * gm_l8; /* x */
    gm_b16_8 gm_l9; /* text */
    gm_b16_8 gm_l10; /* detail */
    void * gm_l11; /* p */
    gm_t63o49kghhc9t gm_l12; /* sp */
    gm_b16_8 gm_l14; /* e */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            uint64_t t21 = gm_l3;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l4;
                        gm_l5 = t23;
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t26 = gm_l5;
                        {
                            {
                                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 0));
                                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                {
                                    memmove(((uint8_t *)&F.l6), ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 8), 64);
                                }
                                {
                                    {
                                        uint8_t t29 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 32)) != 0);
                                        if (!t29) {
                                            goto gm_lb9;
                                        }
                                        void * t30 = GM_LD(void *, (((uint8_t *)&F.l6) + 32));
                                        gm_l7 = t30;
                                        void * t31 = gm_l0;
                                        void * t32 = gm_l7;
                                        gm_b0_1 t33 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                {
                                    {
                                        uint8_t t34 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 40)) != 0);
                                        if (!t34) {
                                            goto gm_lb11;
                                        }
                                        void * t35 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                        gm_l8 = t35;
                                        void * t36 = gm_l0;
                                        void * t37 = gm_l8;
                                        gm_b0_1 t38 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                void * t39 = gm_l0;
                                void * t40 = GM_LD(void *, ((uint8_t *)t39));
                                gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 48));
                                gm_b16_8 t42 = gm_f_src_fjcc76p(t40, GM_CONV(gm_cseahvg8v7p0vs, t41));
                                gm_b16_8 t43 = gm_f_trim_fdrfe6i(t42);
                                gm_l9 = t43;
                                {
                                    void * t44 = gm_l0;
                                    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 16));
                                    gm_b16_8 t46 = gm_l9;
                                    gm_th2lqbo77pvsc t47;
                                    memset(&t47, 0, sizeof t47);
                                    gm_t6ok5tvcjc200 t48;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t46);
                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t48 + 16), t47);
                                    gm_b0_1 t49 = gm_f_def_once_pqgvduh_sso7d0d((void *)NULL, cx, NULL, t44, t45, &t48);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_b16_8 t50;
                                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(0));
                                gm_l10 = t50;
                                {
                                    {
                                        uint8_t t51 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 32)) != 0);
                                        if (!t51) {
                                            goto gm_lb13;
                                        }
                                        void * t52 = GM_LD(void *, (((uint8_t *)&F.l6) + 32));
                                        gm_l11 = t52;
                                        void * t53 = gm_l0;
                                        void * t54 = GM_LD(void *, ((uint8_t *)t53));
                                        void * t55 = gm_l11;
                                        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
                                        gm_b16_8 t57 = gm_f_src_fjcc76p(t54, GM_CONV(gm_cseahvg8v7p0vs, t56));
                                        gm_tnpifv20irnph t58;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t57);
                                        gm_b16_8 t59 = gm_f_format_407qqln_sso7d0d((void *)NULL, cx, NULL, t58);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
                                        gm_l10 = t60;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                }
gm_lb12:;
                                {
                                    void * t61 = gm_l2;
                                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                    gm_b16_8 t63 = gm_l10;
                                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 48));
                                    gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 16));
                                    gm_t9qkh0rsooc8d t66;
                                    GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)11ULL));
                                    gm_b16_8 t67 = gm_f_empty_slice_6ld1tun();
                                    gm_t80lhgi01aeei t68;
                                    GM_ST(uint8_t, (uint8_t *)&t68 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t68 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t68 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t62);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t68 + 16), t66);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t68 + 24), t63);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t68 + 40), t64);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t68 + 52), t65);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t68 + 64), t67);
                                    gm_b0_1 t69 = gm_f_push_le0hqcb_sso7d0d((void *)NULL, cx, NULL, t61, &t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 0));
                                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)2ULL));
                                if (!t71) {
                                    goto gm_lb14;
                                }
                                memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 8), 24);
                                void * t72 = gm_l0;
                                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                gm_b0_1 t74 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb14:;
                            {
                                uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 0));
                                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)1ULL));
                                if (!t76) {
                                    goto gm_lb15;
                                }
                                memmove(((uint8_t *)&F.l13), ((((uint8_t *)t24) + (uintptr_t)t26 * 72) + 8), 64);
                                void * t77 = gm_l0;
                                void * t78 = GM_LD(void *, ((uint8_t *)&F.l13));
                                gm_b0_1 t79 = gm_f_expr_kih3eo8_sso7d0d((void *)NULL, cx, NULL, t77, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t80 = gm_l0;
                                gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 8));
                                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                                void * t83 = gm_l2;
                                gm_b0_1 t84 = gm_f_union_members_sg9s47f_sso7d0d((void *)NULL, cx, NULL, t80, t82, t83);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t85 = (uint8_t)(((((uint8_t *)&F.l13) + 24))[16] != 0);
                                        if (!t85) {
                                            goto gm_lb17;
                                        }
                                        gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 24));
                                        gm_l14 = t86;
                                        void * t87 = gm_l0;
                                        gm_b16_8 t88 = gm_l14;
                                        gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                                        void * t90 = gm_l2;
                                        gm_b0_1 t91 = gm_f_union_members_sg9s47f_sso7d0d((void *)NULL, cx, NULL, t87, t89, t90);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 166, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src94heo671ss5e, 165, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t92 = gm_l4;
            uint64_t t93 = (uint64_t)((uint64_t)t92 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t93;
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
