#define GM_RT_SEPARATE 1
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

/* The runtime of programs compiled by the Gamma C back end.
 *
 * This file is the single-translation-unit amalgamation of the runtime modules below.
 * The compiler expands `#include "rt_..."` relative to the runtime directory when emitting
 * C, and C compilers compiling `gm_rt.c` directly resolve them via the include path. */

/* The runtime of programs compiled by the Gamma C back end: implementations of the
 * declarations in gm_rt.h. The compiler puts gm_rt.h before this file (and the generated
 * code after it, unless GM_RT_SEPARATE is defined), so this file includes nothing itself.
 *
 * Observable behavior (trap output, value display, heap diagnostics) mirrors the reference
 * interpreter byte for byte.
 */

/* Definitions of the variables declared in gm_rt.h (gm_checks is the generated code's). */
GM_API GM_TLS_VAR(gm_bt *, gm_bt_top);
#if defined(GM_FREESTANDING) || defined(GM_WASI)
/* One thread of execution: nothing to lock. */
GM_API void gm_rt_acquire(void) {}
GM_API void gm_rt_release(void) {}
#elif defined(_WIN32)
static SRWLOCK gm_rt_lock = SRWLOCK_INIT;
GM_API void gm_rt_acquire(void) { AcquireSRWLockExclusive(&gm_rt_lock); }
GM_API void gm_rt_release(void) { ReleaseSRWLockExclusive(&gm_rt_lock); }
#else
static pthread_mutex_t gm_rt_lock = PTHREAD_MUTEX_INITIALIZER;
GM_API void gm_rt_acquire(void) { pthread_mutex_lock(&gm_rt_lock); }
GM_API void gm_rt_release(void) { pthread_mutex_unlock(&gm_rt_lock); }
#endif
GM_API int gm_debug = 1;
GM_API void *(*volatile gm_poison)(void *, int, size_t) = memset;
GM_API GM_TLS_VAR(gm_unwind, gm_unw);
GM_API GM_TLS_VAR(gm_fiber *, gm_cur_fiber);
GM_API GM_TLS_VAR(uintptr_t, gm_stack_limit);
GM_API GM_TLS uintptr_t gm_thread_stack_limit;
GM_API uintptr_t gm_stack_position(void) {
#ifdef __wasm__
    /* WebAssembly keeps addressed locals on the stack in linear memory, which is the one
       that runs out. */
    volatile char here = 0;
    return (uintptr_t)&here;
#else
    return (uintptr_t)__builtin_frame_address(0);
#endif
}
GM_API uint32_t gm_frame_scale(void) {
#ifdef GM_ASAN
    return 4;
#else
    return 1;
#endif
}

/* ---- traps ---------------------------------------------------------------- */

/* Set while a stack overflow is reported: the report then ends the process without the
 * C library's exit processing, which needs stack the overflowed thread may not have. */
static GM_TLS int gm_overflowing;

/* ---- freestanding support (GM_FREESTANDING) ------------------------------------------------
 *
 * Without a C library the runtime formats numbers itself (gm_snprintf, which understands only
 * the conversions the runtime and the generated code use) and takes the memory of its
 * temporary buffers from a small static arena: formatting needs scratch space, and a
 * freestanding program owns no allocator. The arena is emptied whenever no buffer is live. */
#ifdef GM_FREESTANDING

#ifndef GM_SCRATCH_SIZE
#define GM_SCRATCH_SIZE 16384
#endif
static uint8_t gm_scratch[GM_SCRATCH_SIZE] __attribute__((aligned(16)));
static size_t gm_scratch_top, gm_scratch_live;

/* A buffer of `cap` bytes holding the `oldcap` bytes at `old` (NULL: none). */
static uint8_t *gm_scratch_grow(uint8_t *old, size_t oldcap, size_t cap) {
    size_t base;
    if (old != NULL && old + oldcap == gm_scratch + gm_scratch_top) {
        base = (size_t)(old - gm_scratch); /* the newest buffer grows in place */
    } else {
        base = (gm_scratch_top + 15) & ~(size_t)15;
    }
    if (base > GM_SCRATCH_SIZE || cap > GM_SCRATCH_SIZE - base) {
        gm_trap("out of memory (formatting buffer)", NULL, 0, 0);
    }
    if (old == NULL) gm_scratch_live++;
    gm_scratch_top = base + cap;
    if (old != NULL && gm_scratch + base != old) memcpy(gm_scratch + base, old, oldcap);
    return gm_scratch + base;
}

static void gm_scratch_release(uint8_t *p, size_t cap) {
    if (p == NULL) return;
    if (p + cap == gm_scratch + gm_scratch_top) gm_scratch_top = (size_t)(p - gm_scratch);
    if (--gm_scratch_live == 0) gm_scratch_top = 0;
}

typedef struct { char *dst; size_t cap, len; } gm_sink;

static void gm_sink_put(gm_sink *s, char c) {
    if (s->len + 1 < s->cap) s->dst[s->len] = c;
    s->len++;
}

static void gm_sink_unsigned(gm_sink *s, unsigned long long v, unsigned base, int min_digits) {
    char tmp[24];
    int n = 0;
    while (v != 0 || n < min_digits) {
        unsigned d = (unsigned)(v % base);
        tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v /= base;
    }
    while (n > 0) gm_sink_put(s, tmp[--n]);
}

/* The decimal digits of the finite number a >= 0, exactly: *pt is the decimal point's place, so
 * that a is 0.D * 10^pt for the returned digit string D (no leading zeros; empty for 0). The
 * number is m * 2^e2: m * 2^e2 when e2 >= 0, else m * 5^-e2 / 10^-e2. */
#define GM_BIG_LIMBS 90
#define GM_DIGITS_MAX (GM_BIG_LIMBS * 9)
static size_t gm_exact_digits(double a, char *digits, int *pt) {
    uint64_t bits;
    memcpy(&bits, &a, 8);
    int ex = (int)((bits >> 52) & 0x7ff);
    uint64_t m = bits & (((uint64_t)1 << 52) - 1);
    int e2;
    if (ex == 0) {
        e2 = -1074;
    } else {
        m |= (uint64_t)1 << 52;
        e2 = ex - 1075;
    }
    if (m == 0) {
        *pt = 0;
        return 0;
    }
    uint32_t limb[GM_BIG_LIMBS]; /* base 10^9, least significant first */
    size_t n = 0;
    for (uint64_t v = m; v != 0; v /= 1000000000u) limb[n++] = (uint32_t)(v % 1000000000u);
    unsigned factor = e2 >= 0 ? 2 : 5;
    int times = e2 >= 0 ? e2 : -e2;
    for (int i = 0; i < times; i++) {
        uint64_t carry = 0;
        for (size_t k = 0; k < n; k++) {
            uint64_t v = (uint64_t)limb[k] * factor + carry;
            limb[k] = (uint32_t)(v % 1000000000u);
            carry = v / 1000000000u;
        }
        if (carry != 0) limb[n++] = (uint32_t)carry;
    }
    size_t len = 0;
    for (size_t k = n; k > 0; k--) {
        uint32_t v = limb[k - 1];
        char tmp[9];
        for (int j = 8; j >= 0; j--) {
            tmp[j] = (char)('0' + v % 10);
            v /= 10;
        }
        for (int j = 0; j < 9; j++) {
            if (len == 0 && tmp[j] == '0') continue;
            digits[len++] = tmp[j];
        }
    }
    *pt = (int)len - (e2 >= 0 ? 0 : -e2);
    return len;
}

/* Rounds the digit string d[0..len) to its first `keep` digits (half to even, on the exact
 * value); *nd is the number of digits left. Returns whether the rounding carried out of the
 * first digit (the digits are then all zeros, and the result is 1 followed by them). */
static bool gm_round_digits(char *d, size_t len, long keep, size_t *nd) {
    if ((size_t)keep >= len) {
        *nd = len;
        return false;
    }
    *nd = (size_t)keep;
    bool up = false;
    if (d[keep] > '5') {
        up = true;
    } else if (d[keep] == '5') {
        bool rest = false;
        for (size_t i = (size_t)keep + 1; i < len; i++) rest |= d[i] != '0';
        up = rest || (keep > 0 && ((d[keep - 1] - '0') & 1));
    }
    if (!up) return false;
    long i = keep - 1;
    while (i >= 0 && d[i] == '9') d[i--] = '0';
    if (i >= 0) {
        d[i]++;
        return false;
    }
    return true;
}

/* printf's %.*f and %.*e (kind 'f' or 'e') of a >= 0. */
static void gm_sink_float(gm_sink *s, char kind, int prec, double a) {
    static char d[GM_DIGITS_MAX + 4];
    int pt;
    size_t nd, len = gm_exact_digits(a, d, &pt);
    if (prec < 0) prec = 6;
    if (kind == 'f') {
        long keep = (long)pt + prec;
        if (keep < 0) {
            nd = 0;
            pt = 0;
        } else if (gm_round_digits(d, len, keep, &nd)) {
            d[nd] = '0';
            d[0] = '1';
            nd++;
            pt++;
        }
        if (pt <= 0) gm_sink_put(s, '0');
        for (long i = 0; i < pt; i++) gm_sink_put(s, (size_t)i < nd ? d[i] : '0');
        if (prec > 0) {
            gm_sink_put(s, '.');
            for (long i = 0; i < prec; i++) {
                long q = (long)pt + i;
                gm_sink_put(s, q >= 0 && (size_t)q < nd ? d[q] : '0');
            }
        }
        return;
    }
    long keep = (long)prec + 1;
    int x = len == 0 ? 0 : pt - 1;
    nd = len;
    if (len != 0 && gm_round_digits(d, len, keep, &nd)) {
        d[nd] = '0';
        d[0] = '1';
        nd++;
        x++;
    }
    if (len == 0) nd = 0;
    gm_sink_put(s, nd > 0 ? d[0] : '0');
    if (prec > 0) {
        gm_sink_put(s, '.');
        for (long i = 1; i < keep; i++) gm_sink_put(s, (size_t)i < nd ? d[i] : '0');
    }
    gm_sink_put(s, 'e');
    gm_sink_put(s, x < 0 ? '-' : '+');
    gm_sink_unsigned(s, (unsigned long long)(x < 0 ? -x : x), 10, 2);
}

static int gm_snprintf(char *dst, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    gm_sink s = {dst, cap, 0};
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            gm_sink_put(&s, *fmt);
            continue;
        }
        fmt++;
        int prec = -1, ll = 0;
        if (fmt[0] == '.' && fmt[1] == '*') {
            prec = va_arg(ap, int);
            fmt += 2;
        }
        while (*fmt == 'l') {
            ll++;
            fmt++;
        }
        switch (*fmt) {
        case 's': {
            const char *p = va_arg(ap, const char *);
            while (*p) gm_sink_put(&s, *p++);
            break;
        }
        case 'u':
        case 'x': {
            unsigned long long v = ll ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned);
            gm_sink_unsigned(&s, v, *fmt == 'u' ? 10 : 16, 1);
            break;
        }
        case 'd': {
            long long v = ll ? va_arg(ap, long long) : va_arg(ap, int);
            if (v < 0) gm_sink_put(&s, '-');
            gm_sink_unsigned(&s, v < 0 ? 0ull - (unsigned long long)v : (unsigned long long)v, 10, 1);
            break;
        }
        case 'e':
        case 'f': gm_sink_float(&s, *fmt, prec, va_arg(ap, double)); break;
        case '%': gm_sink_put(&s, '%'); break;
        default: break;
        }
    }
    va_end(ap);
    if (cap > 0) dst[s.len < cap ? s.len : cap - 1] = 0;
    return (int)s.len;
}

static int gm_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}
#define strcmp gm_strcmp
#endif /* GM_FREESTANDING */

#ifdef GM_FREESTANDING
/* A trap calls the program's `#trap_hook` (spec 3.7.1) with the reason and location, or
 * executes the target's trap instruction when there is none. */
#ifdef GM_TRAP_HOOK
static _Noreturn void gm_trap_hook_call(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col);
#endif
GM_API _Noreturn void gm_trap_bytes(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col) {
#ifdef GM_TRAP_HOOK
    /* A trap inside the hook cannot call it again. */
    static int in_hook;
    if (!in_hook) {
        in_hook = 1;
        gm_trap_hook_call(msg, len, file, line, col);
    }
#else
    (void)msg; (void)len; (void)file; (void)line; (void)col;
#endif
    __builtin_trap();
}
#else
/* Prints the callers in the backtrace chain; past GM_BT_MAX of them, only the first and
 * last GM_BT_MAX / 2, with a line that does not count the calls in between (the depth that
 * a stack overflow reaches differs between back ends). */
#define GM_BT_MAX 20
static void gm_backtrace(void) {
    size_t n = 0;
    if (gm_bt_top == NULL) return;
    for (gm_bt *b = gm_bt_top->prev; b != NULL; b = b->prev)
        if (b->fn != NULL && b->file != NULL) n++;
    size_t i = 0;
    for (gm_bt *b = gm_bt_top->prev; b != NULL; b = b->prev) {
        if (b->fn == NULL || b->file == NULL) continue;
        if (n <= GM_BT_MAX || i < GM_BT_MAX / 2 || i >= n - GM_BT_MAX / 2)
            fprintf(stderr, "  called from %s:%u:%u in %s\n", b->file, (unsigned)b->line, (unsigned)b->col, b->fn);
        else if (i == GM_BT_MAX / 2)
            fputs("  ... more calls\n", stderr);
        i++;
    }
}

GM_API _Noreturn void gm_trap_bytes(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_flush();
    fputs("trap: ", stderr);
    if (len > 0) fwrite(msg, 1, len, stderr);
    fputc('\n', stderr);
    if (file != NULL) {
        fprintf(stderr, "  at %s:%u:%u", file, (unsigned)line, (unsigned)col);
        if (gm_bt_top != NULL && gm_bt_top->fn != NULL) fprintf(stderr, " in %s", gm_bt_top->fn);
        fputc('\n', stderr);
    }
    gm_backtrace();
    fflush(stderr);
    /* The status of a process terminated by `abort` (SIGABRT). */
#ifdef _WIN32
    if (gm_overflowing) TerminateProcess(GetCurrentProcess(), 134);
#endif
#ifdef GM_WASI
    /* WASI has no such status (runtimes refuse those above 125): end as `abort` does there,
     * with WebAssembly's trap, which runtimes report (Wasmtime exits with 134). */
    __builtin_trap();
#endif
#ifdef GM_ASAN
    /* What a trap leaves behind is not a leak, and the sanitizer's leak check at exit would
     * not see the frames of a thread that traps on a fiber's stack: end without it. */
    fflush(NULL);
    _exit(134);
#endif
    exit(134);
}
#endif /* GM_FREESTANDING */

GM_API _Noreturn void gm_trap(const char *msg, const char *file, uint32_t line, uint32_t col) {
    gm_trap_bytes((const uint8_t *)msg, strlen(msg), file, line, col);
}

GM_API _Noreturn void gm_trap_misaligned(uintptr_t addr, unsigned align, const char *file, uint32_t line, uint32_t col) {
    char m[128];
    snprintf(m, sizeof m, "misaligned pointer cast: address 0x%llx is not aligned to %u bytes",
             (unsigned long long)addr, align);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_index(uint64_t i, uint64_t len, const char *file, uint32_t line, uint32_t col) {
    char m[96];
    snprintf(m, sizeof m, "index %llu out of bounds for length %llu", (unsigned long long)i, (unsigned long long)len);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_slice(uint64_t lo, uint64_t hi, uint64_t len, const char *file, uint32_t line, uint32_t col) {
    char m[128];
    snprintf(m, sizeof m, "slice bounds %llu..%llu invalid for length %llu", (unsigned long long)lo,
             (unsigned long long)hi, (unsigned long long)len);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_shift(uint64_t n, const char *ty, const char *file, uint32_t line, uint32_t col) {
    char m[128];
    snprintf(m, sizeof m, "shift amount %llu too large for %s", (unsigned long long)n, ty);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_lanes(const char *what, uint32_t lanes, uint64_t len, const char *file, uint32_t line,
                                    uint32_t col) {
    char m[96];
    snprintf(m, sizeof m, "vector %s of %u lanes with a slice of %llu elements", what, (unsigned)lanes,
             (unsigned long long)len);
    gm_trap(m, file, line, col);
}

/* ---- growable byte buffer --------------------------------------------------- */

GM_API void gm_buf_push(gm_buf *b, const void *data, size_t len) {
    if (len == 0) return;
    if (len > SIZE_MAX - b->len) gm_trap("out of memory", NULL, 0, 0);
    size_t need = b->len + len;
    if (need > b->cap) {
        size_t cap = b->cap < 64 ? 64 : b->cap;
        while (cap < need) {
            if (cap > SIZE_MAX / 2) {
                cap = need;
                break;
            }
            cap *= 2;
        }
#ifdef GM_FREESTANDING
        uint8_t *p = gm_scratch_grow(b->data, b->cap, cap);
#else
        uint8_t *p = (uint8_t *)realloc(b->data, cap);
        if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
#endif
        b->data = p;
        b->cap = cap;
    }
    memcpy(b->data + b->len, data, len);
    b->len = need;
}

GM_API void gm_buf_free(gm_buf *b) {
#ifdef GM_FREESTANDING
    gm_scratch_release(b->data, b->cap);
#else
    free(b->data);
#endif
    b->data = NULL;
    b->len = b->cap = 0;
}

static void gm_fmt_int(gm_buf *out, const gm_type *t, const uint8_t *p);

/* The storage size of an integer of at most 128 bits. */
static size_t gm_isize(uint32_t bits) { return bits <= 8 ? 1 : bits <= 16 ? 2 : bits <= 32 ? 4 : bits <= 64 ? 8 : 16; }

GM_API _Noreturn void gm_trap_pow(const uint8_t *base, uint32_t bits, bool sgn, uint32_t n, const char *file,
                                  uint32_t line, uint32_t col) {
    gm_buf m = {0};
    gm_buf_push(&m, "integer overflow in `pow` (", 27);
    gm_type t = {0};
    t.kind = GM_K_INT, t.bits = (uint16_t)bits, t.is_signed = sgn, t.size = (uint32_t)gm_isize(bits);
    gm_fmt_int(&m, &t, base);
    char s[16];
    int k = snprintf(s, sizeof s, "^%u)", (unsigned)n);
    gm_buf_push(&m, s, (size_t)k);
    gm_trap_bytes(m.data, m.len, file, line, col);
}

/* ---- 128-bit multiplication with overflow ---------------------------------------- */

/* a * b in two's complement, and in *overflow whether the exact product lies outside the
 * range of __int128. It uses only unsigned 128-bit multiplication and division, which the
 * C compiler's support library has (libgcc's __multi3 and __udivti3). */
static __int128 gm_muloti4(__int128 a, __int128 b, int *overflow) {
    unsigned __int128 ua = a < 0 ? -(unsigned __int128)a : (unsigned __int128)a;
    unsigned __int128 ub = b < 0 ? -(unsigned __int128)b : (unsigned __int128)b;
    unsigned __int128 max = ((unsigned __int128)1 << 127) - 1;
    /* A negative product may reach -2^127, one more than the largest positive one. */
    unsigned __int128 limit = (a < 0) != (b < 0) ? max + 1 : max;
    *overflow = ua != 0 && ub > limit / ua;
    return (__int128)((unsigned __int128)a * (unsigned __int128)b);
}

/* Clang turns __builtin_mul_overflow on __int128 into a call of __muloti4 on most targets
 * other than x86-64, a function of its own support library (compiler-rt) that libgcc, which
 * Linux systems link, does not have. This definition stands in for it; being weak, it gives
 * way to compiler-rt's where that is linked. */
#if defined(__clang__) && defined(__SIZEOF_INT128__) && !defined(__x86_64__) && !defined(__APPLE__) && !defined(_WIN32)
__attribute__((weak, used)) __int128 __muloti4(__int128 a, __int128 b, int *overflow) {
    return gm_muloti4(a, b, overflow);
}
#endif

/* ---- 128-bit support routines of 32-bit targets ------------------------------------------
 *
 * On a 32-bit target clang has `__int128` only with -fforce-enable-int128 (which the driver
 * passes), and the support libraries of such targets (libgcc, compiler-rt) lack the routines
 * that clang calls for 128-bit division and for conversions between 128-bit integers and
 * floating point. These are written with 64-bit arithmetic only, so that they never call
 * themselves, and are defined (weak, so that a library's own definitions win) where they are
 * missing. The host's tests call them directly. */

typedef unsigned __int128 gm_u128;

static int gm_clz128(gm_u128 v) {
    uint64_t hi = (uint64_t)(v >> 64), lo = (uint64_t)v;
    return hi ? __builtin_clzll(hi) : lo ? 64 + __builtin_clzll(lo) : 128;
}

/* n / d, and n % d in *rem; d is not zero. */
__attribute__((unused)) static gm_u128 gm_udivmod128(gm_u128 n, gm_u128 d, gm_u128 *rem) {
    if ((n >> 64) == 0 && (d >> 64) == 0) {
        uint64_t a = (uint64_t)n, b = (uint64_t)d;
        *rem = a % b;
        return a / b;
    }
    if (d > n) {
        *rem = n;
        return 0;
    }
    /* Shift and subtract, from the divisor aligned with the dividend's top bit. */
    int shift = gm_clz128(d) - gm_clz128(n);
    d <<= shift;
    gm_u128 q = 0;
    for (int i = 0; i <= shift; i++) {
        q <<= 1;
        if (n >= d) {
            n -= d;
            q |= 1;
        }
        d >>= 1;
    }
    *rem = n;
    return q;
}

__attribute__((unused)) static __int128 gm_divmod128(__int128 a, __int128 b, __int128 *rem) {
    gm_u128 ua = a < 0 ? -(gm_u128)a : (gm_u128)a;
    gm_u128 ub = b < 0 ? -(gm_u128)b : (gm_u128)b;
    gm_u128 r, q = gm_udivmod128(ua, ub, &r);
    *rem = (__int128)(a < 0 ? -r : r);
    return (__int128)((a < 0) != (b < 0) ? -q : q);
}

/* 2^k as a double, for 0 <= k <= 64. */
static double gm_pow2(int k) { return k == 64 ? 0x1p64 : (double)((uint64_t)1 << k); }

/* v rounded to a double (to nearest, ties to even). The top 64 bits of v are converted with
 * the bits below them folded into the lowest one: that bit lies far below a double's (or a
 * float's) precision, so it only breaks ties, and scaling by a power of two is exact. */
__attribute__((unused)) static double gm_u128_to_f64(gm_u128 v) {
    if ((v >> 64) == 0) return (double)(uint64_t)v;
    int shift = 64 - gm_clz128(v);
    uint64_t top = (uint64_t)(v >> shift) | (uint64_t)((v & (((gm_u128)1 << shift) - 1)) != 0);
    return (double)top * gm_pow2(shift);
}
__attribute__((unused)) static float gm_u128_to_f32(gm_u128 v) {
    if ((v >> 64) == 0) return (float)(uint64_t)v;
    int shift = 64 - gm_clz128(v);
    uint64_t top = (uint64_t)(v >> shift) | (uint64_t)((v & (((gm_u128)1 << shift) - 1)) != 0);
    return (float)top * (float)gm_pow2(shift);
}
__attribute__((unused)) static double gm_i128_to_f64(__int128 v) {
    double r = gm_u128_to_f64(v < 0 ? -(gm_u128)v : (gm_u128)v);
    return v < 0 ? -r : r;
}
__attribute__((unused)) static float gm_i128_to_f32(__int128 v) {
    float r = gm_u128_to_f32(v < 0 ? -(gm_u128)v : (gm_u128)v);
    return v < 0 ? -r : r;
}

/* x truncated toward zero; out of range values saturate and NaN gives 0. */
__attribute__((unused)) static gm_u128 gm_f64_to_u128(double x) {
    if (!(x >= 1.0)) return 0;
    if (x >= 0x1p128) return ~(gm_u128)0;
    if (x < 0x1p64) return (uint64_t)x;
    /* x is a whole number here; both halves are exact. */
    uint64_t hi = (uint64_t)(x * 0x1p-64);
    uint64_t lo = (uint64_t)(x - (double)hi * 0x1p64);
    return ((gm_u128)hi << 64) | lo;
}
__attribute__((unused)) static __int128 gm_f64_to_i128(double x) {
    gm_u128 max = ~(gm_u128)0 >> 1;
    if (x != x) return 0;
    if (x >= 0x1p127) return (__int128)max;
    if (x <= -0x1p127) return -(__int128)max - 1;
    return x < 0 ? (__int128)-gm_f64_to_u128(-x) : (__int128)gm_f64_to_u128(x);
}

#if defined(__clang__) && defined(__SIZEOF_INT128__) && __SIZEOF_POINTER__ == 4 && !defined(__wasm__)
#define GM_RT_LIBCALL __attribute__((weak, visibility("hidden")))
GM_RT_LIBCALL gm_u128 __udivti3(gm_u128 a, gm_u128 b) {
    gm_u128 r;
    return gm_udivmod128(a, b, &r);
}
GM_RT_LIBCALL gm_u128 __umodti3(gm_u128 a, gm_u128 b) {
    gm_u128 r;
    (void)gm_udivmod128(a, b, &r);
    return r;
}
GM_RT_LIBCALL __int128 __divti3(__int128 a, __int128 b) {
    __int128 r;
    return gm_divmod128(a, b, &r);
}
GM_RT_LIBCALL __int128 __modti3(__int128 a, __int128 b) {
    __int128 r;
    (void)gm_divmod128(a, b, &r);
    return r;
}
GM_RT_LIBCALL double __floatuntidf(gm_u128 v) { return gm_u128_to_f64(v); }
GM_RT_LIBCALL float __floatuntisf(gm_u128 v) { return gm_u128_to_f32(v); }
GM_RT_LIBCALL double __floattidf(__int128 v) { return gm_i128_to_f64(v); }
GM_RT_LIBCALL float __floattisf(__int128 v) { return gm_i128_to_f32(v); }
GM_RT_LIBCALL gm_u128 __fixunsdfti(double x) { return gm_f64_to_u128(x); }
GM_RT_LIBCALL gm_u128 __fixunssfti(float x) { return gm_f64_to_u128(x); }
GM_RT_LIBCALL __int128 __fixdfti(double x) { return gm_f64_to_i128(x); }
GM_RT_LIBCALL __int128 __fixsfti(float x) { return gm_f64_to_i128(x); }
#undef GM_RT_LIBCALL
#endif

/* ---- atomics that the machine lacks ------------------------------------------------------
 *
 * A Cortex-M and a 32-bit RISC-V have no instructions for 64-bit atomics (a Cortex-M0, and a
 * RISC-V without the A extension, none but loads and stores at all), so the compiler calls
 * `__atomic_load_8` and its relatives, which bare-metal toolchains do not have. These do the
 * operation with interrupts off and, where the machine can take one, under a lock that keeps
 * other cores out. That needs a privileged mode (machine mode on RISC-V). Weak: firmware whose
 * code runs otherwise defines its own. */
#if defined(GM_FREESTANDING) && defined(__clang__) && \
    ((defined(__arm__) && defined(__ARM_ARCH_PROFILE) && __ARM_ARCH_PROFILE == 'M') || (defined(__riscv) && __riscv_xlen == 32))
#define GM_RT_ATOMIC __attribute__((weak, visibility("hidden"), section(".text.gm_atomic")))
#ifdef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
static uint32_t gm_atomic_lock;
#endif
static inline __attribute__((always_inline)) uint32_t gm_atomic_enter(void) {
    uint32_t was;
#ifdef __arm__
    __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(was) : : "memory");
#else
    __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(was) : : "memory");
#endif
#ifdef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
    while (__atomic_exchange_n(&gm_atomic_lock, 1u, __ATOMIC_SEQ_CST) != 0) {}
#endif
    return was;
}
static inline __attribute__((always_inline)) void gm_atomic_leave(uint32_t was) {
#ifdef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
    __atomic_store_n(&gm_atomic_lock, 0u, __ATOMIC_SEQ_CST);
#endif
#ifdef __arm__
    __asm__ volatile("msr primask, %0" : : "r"(was) : "memory");
#else
    __asm__ volatile("csrs mstatus, %0" : : "r"(was & 8u) : "memory");
#endif
}
#define GM_ATOMIC_RMW(name, N, T, e) \
    GM_RT_ATOMIC T __atomic_##name##_##N(volatile void *p, T v, int order) { \
        (void)order; \
        uint32_t was = gm_atomic_enter(); \
        T old = *(volatile T *)p; \
        *(volatile T *)p = (T)(e); \
        gm_atomic_leave(was); \
        return old; \
    }
#define GM_ATOMICS(N, T) \
    GM_RT_ATOMIC T __atomic_load_##N(const volatile void *p, int order) { \
        (void)order; \
        uint32_t was = gm_atomic_enter(); \
        T v = *(const volatile T *)p; \
        gm_atomic_leave(was); \
        return v; \
    } \
    GM_RT_ATOMIC void __atomic_store_##N(volatile void *p, T v, int order) { \
        (void)order; \
        uint32_t was = gm_atomic_enter(); \
        *(volatile T *)p = v; \
        gm_atomic_leave(was); \
    } \
    GM_RT_ATOMIC bool __atomic_compare_exchange_##N(volatile void *p, void *expected, T v, int success, int failure) { \
        (void)success; (void)failure; \
        T want = *(T *)expected; \
        uint32_t was = gm_atomic_enter(); \
        T old = *(volatile T *)p; \
        if (old == want) *(volatile T *)p = v; \
        gm_atomic_leave(was); \
        if (old == want) return true; \
        *(T *)expected = old; \
        return false; \
    } \
    GM_ATOMIC_RMW(exchange, N, T, v) \
    GM_ATOMIC_RMW(fetch_add, N, T, old + v) \
    GM_ATOMIC_RMW(fetch_sub, N, T, old - v) \
    GM_ATOMIC_RMW(fetch_and, N, T, old & v) \
    GM_ATOMIC_RMW(fetch_or, N, T, old | v) \
    GM_ATOMIC_RMW(fetch_xor, N, T, old ^ v)
GM_ATOMICS(8, uint64_t)
#ifndef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
GM_ATOMICS(1, uint8_t)
GM_ATOMICS(2, uint16_t)
GM_ATOMICS(4, uint32_t)
#endif
#undef GM_ATOMICS
#undef GM_ATOMIC_RMW
#undef GM_RT_ATOMIC
#endif
/* ---- the C library's own heap (Safe builds, §18.7) ---------------------------------------
 *
 * In a Safe build the program sees every block that C allocates (rt_safe_heap.c). What is
 * underneath, and what the runtime allocates for itself, comes from here: `GM_LIBC(malloc)`,
 * `calloc`, `realloc`, `memalign`, `free` and `usable`.
 *
 * - glibc has other names for its functions, for programs that replace the usual ones.
 * - musl has none that a program can use, so there is a small allocator here.
 * - On macOS it is the zone that was the default when the program started.
 * - On Windows it is the C library that the program is linked with, looked up by name.
 *
 * On other systems, and with AddressSanitizer, whose allocator must stay in place, the names
 * mean the usual functions and C's blocks are not seen. */

#ifdef GM_SAFE

#if !defined(GM_FREESTANDING) && !defined(GM_ASAN) && UINTPTR_MAX > UINT32_MAX && \
    (defined(__linux__) || defined(__APPLE__) || defined(_WIN32))
#define GM_SAFE_C_HEAP 1
#define GM_LIBC(f) gm_cl_##f
#else
#define GM_LIBC(f) f
#endif

#if !defined(GM_SAFE_C_HEAP)

#elif defined(__GLIBC__)
#include <malloc.h>
void *__libc_malloc(size_t);
void *__libc_calloc(size_t, size_t);
void *__libc_realloc(void *, size_t);
void *__libc_memalign(size_t, size_t);
void __libc_free(void *);
#define gm_cl_malloc __libc_malloc
#define gm_cl_calloc __libc_calloc
#define gm_cl_realloc __libc_realloc
#define gm_cl_memalign __libc_memalign
#define gm_cl_free __libc_free
#define gm_cl_usable malloc_usable_size

#elif defined(__APPLE__)
#include <mach/mach.h>
#include <malloc/malloc.h>
static malloc_zone_t *gm_cl_first;
static inline malloc_zone_t *gm_cl_zone(void) {
    malloc_zone_t *z = __atomic_load_n(&gm_cl_first, __ATOMIC_ACQUIRE);
    return z != NULL ? z : malloc_default_zone();
}
static inline void *gm_cl_malloc(size_t n) { return malloc_zone_malloc(gm_cl_zone(), n); }
static inline void *gm_cl_calloc(size_t k, size_t n) { return malloc_zone_calloc(gm_cl_zone(), k, n); }
static inline void *gm_cl_realloc(void *p, size_t n) { return malloc_zone_realloc(gm_cl_zone(), p, n); }
static inline void *gm_cl_memalign(size_t al, size_t n) { return malloc_zone_memalign(gm_cl_zone(), al < sizeof(void *) ? sizeof(void *) : al, n); }
static inline void gm_cl_free(void *p) { if (p != NULL) malloc_zone_free(gm_cl_zone(), p); }
static inline size_t gm_cl_usable(void *p) { return gm_cl_zone()->size(gm_cl_zone(), p); }

#elif defined(_WIN32)
typedef struct {
    void *(__cdecl *malloc)(size_t);
    void *(__cdecl *calloc)(size_t, size_t);
    void *(__cdecl *realloc)(void *, size_t);
    void (__cdecl *free)(void *);
    size_t (__cdecl *msize)(void *);
    intptr_t (__cdecl *heap)(void);
} gm_cl_table;
static gm_cl_table gm_cl_fns;
/* What this thread is asking the heap about an address that may be no block of it (gm_ch_look),
 * for gm_veh: whether there is one, where the heap handles a fault itself, or its size, where a
 * fault makes the question start again at `back`, as failed. */
enum { GM_HEAP_ASKS_NOTHING, GM_HEAP_ASKS_VALID, GM_HEAP_ASKS_SIZE, GM_HEAP_FAILED };
static GM_TLS volatile int gm_heap_probe;
static GM_TLS CONTEXT *gm_heap_back;
static int gm_cl_ready;

/* The program's `malloc` may be called before anything else of it runs, and from several
 * threads, which then find the same. */
static __attribute__((noinline, cold)) void gm_cl_load(void) {
#ifdef _UCRT
    HMODULE m = GetModuleHandleW(L"ucrtbase.dll");
#else
    HMODULE m = GetModuleHandleW(L"msvcrt.dll");
#endif
    if (m == NULL) abort();
#define GM_CL_FIND(field, name) __atomic_store_n((void **)&gm_cl_fns.field, (void *)GetProcAddress(m, name), __ATOMIC_RELAXED)
    GM_CL_FIND(malloc, "malloc");
    GM_CL_FIND(calloc, "calloc");
    GM_CL_FIND(realloc, "realloc");
    GM_CL_FIND(free, "free");
    GM_CL_FIND(msize, "_msize");
    GM_CL_FIND(heap, "_get_heap_handle");
#undef GM_CL_FIND
    if (gm_cl_fns.malloc == NULL || gm_cl_fns.calloc == NULL || gm_cl_fns.realloc == NULL || gm_cl_fns.free == NULL || gm_cl_fns.msize == NULL) abort();
    __atomic_store_n(&gm_cl_ready, 1, __ATOMIC_RELEASE);
}
static inline gm_cl_table *gm_cl(void) {
    if (__builtin_expect(__atomic_load_n(&gm_cl_ready, __ATOMIC_ACQUIRE) == 0, 0)) gm_cl_load();
    return &gm_cl_fns;
}
static inline void *gm_cl_malloc(size_t n) { return gm_cl()->malloc(n); }
static inline void *gm_cl_calloc(size_t k, size_t n) { return gm_cl()->calloc(k, n); }
static inline void *gm_cl_realloc(void *p, size_t n) { return gm_cl()->realloc(p, n); }
static inline void gm_cl_free(void *p) { gm_cl()->free(p); }
static inline size_t gm_cl_usable(void *p) { return gm_cl()->msize(p); }

#else
/* A plain allocator. Memory is in chunks aligned to GM_CL_CHUNK that begin with a header, by
 * which a block's address leads to its size. A chunk is of blocks of one size, which go from
 * and to a list, or is a single large block, which goes back to the system. */
#include <sys/mman.h>
#define GM_CL_CHUNK ((size_t)1 << 20)
#define GM_CL_HEADER ((size_t)4096)
#define GM_CL_SMALL ((size_t)1 << 16)   /* the largest size with a list */
#define GM_CL_CLASSES 64
typedef struct {
    size_t block;                       /* the size of each block, or of the one */
    void *map;                          /* a large block's memory; NULL for others */
    size_t map_len;
} gm_cl_header;
typedef struct gm_cl_free_block { struct gm_cl_free_block *next; } gm_cl_free_block;

static pthread_mutex_t gm_cl_lock = PTHREAD_MUTEX_INITIALIZER;
static gm_cl_free_block *gm_cl_lists[GM_CL_CLASSES];
static uint8_t *gm_cl_next[GM_CL_CLASSES], *gm_cl_end[GM_CL_CLASSES];   /* the newest chunk's unused part */

static void gm_cl_fork_lock(void) { pthread_mutex_lock(&gm_cl_lock); }
static void gm_cl_fork_unlock(void) { pthread_mutex_unlock(&gm_cl_lock); }
static __attribute__((constructor)) void gm_cl_at_fork(void) { pthread_atfork(gm_cl_fork_lock, gm_cl_fork_unlock, gm_cl_fork_unlock); }

/* Sizes are multiples of 16 up to 256, and then four between each power of two and the next. */
static inline size_t gm_cl_class(size_t n, size_t *block) {
    size_t u = n <= 16 ? 1 : (n + 15) / 16;
    if (u <= 16) {
        *block = u * 16;
        return u - 1;
    }
    size_t shift = (size_t)(61 - __builtin_clzll((unsigned long long)(u - 1)));   /* u - 1 has shift + 3 bits */
    size_t q = ((u - 1) >> shift) + 1;                                            /* 5 to 8 */
    *block = (q << shift) * 16;
    return 16 + (shift - 2) * 4 + (q - 5);
}

/* The header of the chunk that `p` is a block of. A block at the start of a chunk's place has
 * so large an alignment that its header is right before it instead. */
static inline gm_cl_header *gm_cl_header_of(const void *p) {
    uintptr_t a = (uintptr_t)p;
    return (gm_cl_header *)(a % GM_CL_CHUNK == 0 ? a - GM_CL_HEADER : a & ~(uintptr_t)(GM_CL_CHUNK - 1));
}

static void *gm_cl_map(size_t n) {
    void *m = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return m == MAP_FAILED ? NULL : m;
}

static void *gm_cl_large(size_t align, size_t n) {
    size_t lead = align < GM_CL_HEADER ? GM_CL_HEADER : align;
    if (n > PTRDIFF_MAX || align > PTRDIFF_MAX / 4 || n > PTRDIFF_MAX - 2 * lead - 2 * GM_CL_CHUNK) { errno = ENOMEM; return NULL; }
    size_t room = lead + (align > GM_CL_CHUNK ? align : GM_CL_CHUNK), page = GM_CL_HEADER, all = (n + room + page - 1) & ~(page - 1);
    uint8_t *m = (uint8_t *)gm_cl_map(all);
    if (m == NULL) { errno = ENOMEM; return NULL; }
    uintptr_t base = ((uintptr_t)m + GM_CL_CHUNK - 1) & ~(uintptr_t)(GM_CL_CHUNK - 1);
    uintptr_t p = align < GM_CL_CHUNK ? base + lead : ((uintptr_t)m + GM_CL_HEADER + align - 1) & ~(uintptr_t)(align - 1);
    /* What is before the header and after the block goes back. (Pages may be larger here.) */
    gm_cl_header *h = gm_cl_header_of((void *)p);
    uintptr_t lo = (uintptr_t)h, hi = (p + n + page - 1) & ~(uintptr_t)(page - 1), sys = (uintptr_t)sysconf(_SC_PAGESIZE);
    lo &= ~(sys - 1);
    hi = (hi + sys - 1) & ~(sys - 1);
    if (hi > (uintptr_t)m + all) hi = (uintptr_t)m + all;
    if (lo > (uintptr_t)m) munmap(m, lo - (uintptr_t)m);
    if (hi < (uintptr_t)m + all && hi % sys == 0) munmap((void *)hi, (uintptr_t)m + all - hi);
    *h = (gm_cl_header){hi - p, (void *)lo, hi - lo};
    return (void *)p;
}

static void *gm_cl_malloc(size_t n) {
    if (n > GM_CL_SMALL) return gm_cl_large(16, n);
    size_t block, c = gm_cl_class(n, &block);
    pthread_mutex_lock(&gm_cl_lock);
    gm_cl_free_block *b = gm_cl_lists[c];
    if (b != NULL) {
        gm_cl_lists[c] = b->next;
    } else {
        if ((size_t)(gm_cl_end[c] - gm_cl_next[c]) < block) {
            uint8_t *m = (uint8_t *)gm_cl_map(2 * GM_CL_CHUNK);
            if (m == NULL) {
                pthread_mutex_unlock(&gm_cl_lock);
                errno = ENOMEM;
                return NULL;
            }
            uint8_t *base = (uint8_t *)(((uintptr_t)m + GM_CL_CHUNK - 1) & ~(uintptr_t)(GM_CL_CHUNK - 1));
            if (base > m) munmap(m, (size_t)(base - m));
            if (base + GM_CL_CHUNK < m + 2 * GM_CL_CHUNK) munmap(base + GM_CL_CHUNK, (size_t)(m + GM_CL_CHUNK - base));
            *(gm_cl_header *)base = (gm_cl_header){block, NULL, 0};
            gm_cl_next[c] = base + 64;
            gm_cl_end[c] = base + GM_CL_CHUNK;
        }
        b = (gm_cl_free_block *)gm_cl_next[c];
        gm_cl_next[c] += block;
    }
    pthread_mutex_unlock(&gm_cl_lock);
    return b;
}

static size_t gm_cl_usable(void *p) { return gm_cl_header_of(p)->block; }

static void gm_cl_free(void *p) {
    if (p == NULL) return;
    gm_cl_header *h = gm_cl_header_of(p);
    if (h->map != NULL) {
        int saved = errno;
        munmap(h->map, h->map_len);
        errno = saved;
        return;
    }
    size_t block, c = gm_cl_class(h->block, &block);
    pthread_mutex_lock(&gm_cl_lock);
    ((gm_cl_free_block *)p)->next = gm_cl_lists[c];
    gm_cl_lists[c] = (gm_cl_free_block *)p;
    pthread_mutex_unlock(&gm_cl_lock);
}

static void *gm_cl_calloc(size_t k, size_t size) {
    size_t n;
    if (__builtin_mul_overflow(k, size, &n)) { errno = ENOMEM; return NULL; }
    void *p = gm_cl_malloc(n);
    if (p != NULL && n <= GM_CL_SMALL) memset(p, 0, n);
    return p;
}

static void *gm_cl_realloc(void *p, size_t n) {
    if (p == NULL) return gm_cl_malloc(n);
    size_t all = gm_cl_usable(p);
    if (n <= all && n >= all / 2) return p;
    void *q = gm_cl_malloc(n);
    if (q == NULL) return NULL;
    memcpy(q, p, all < n ? all : n);
    gm_cl_free(p);
    return q;
}

static void *gm_cl_memalign(size_t align, size_t n) {
    if (align == 0 || (align & (align - 1)) != 0) { errno = EINVAL; return NULL; }
    return align <= 16 ? gm_cl_malloc(n) : gm_cl_large(align, n);
}
#endif

#endif
/* ---- native Safe mode (GIMSO InvisiCaps runtime, §18.7) --------------------------------
 *
 * Every Gamma pointer in flight is a `gm_sptr` = { uintptr_t ptr; uint64_t cap; }.
 * - `ptr` is the untrusted integer address (arithmetic never causes UB and preserves `cap`).
 * - `cap` is an unforgeable 64-bit capability handle: 0 for null/forged, or
 *   (gen << GM_CAP_IDX_BITS) | idx, naming a slot in a two-level chunked table.
 *   Slot generations are 36 bits (~68.7 billion reuses per slot) and a slot reaching the
 *   maximum generation is permanently retired, so a handle can never be reused.
 * - Pointers at rest stay `sizeof(uintptr_t)` bytes in memory; their capability handles
 *   live in a lazily-allocated per-object `aux` shadow array, unreachable by any user
 *   capability. Non-pointer writes clear overlapping `aux` slots so bytes reinterpreted as
 *   a pointer grant access to nothing.
 *
 * Reclaiming memory. An access is a check of the capability and then a use of the memory,
 * and another thread may free the memory in between. So freed memory (with its shadow and
 * its slot) is reused only after every thread has been, since it was freed, at a point where
 * it is in the middle of no access: the head of a function, or of a loop that does more than
 * compute (GM_SAFE_POLL), or a system or foreign call, which counts as such a point for as long as it lasts. The memory
 * that such a call is using is counted (`uses`) and kept until it returns. This is
 * quiescent-state-based reclamation: `gm_safe_epoch` counts the batches of freed memory, and
 * a batch is free when every thread has seen its number. A local lives in a frame that cannot
 * be kept, so its thread waits for the others instead, but only for a local that another
 * thread has used (GM_CAP_SHARED).
 *
 * Memory of C. C keeps no capabilities, so a pointer that comes from C is given one from its
 * address (gm_safe_from_c): that of the object it points into, if the program has shown that
 * object to C before (gm_safe_expose), and otherwise the one capability of all of C's memory,
 * which knows no bounds. A pointer stored in C's memory is found again the same way.
 */

#ifdef GM_SAFE

#ifdef GM_FREESTANDING
GM_API gm_cap gm_safe_table[GM_SAFE_CAPS];
#else
GM_API gm_cap *gm_safe_chunks[GM_CAP_MAX_CHUNKS];
static uint32_t gm_safe_nchunks;
#endif
/* The next index never used (guarded by gm_rt_lock); 0 is never one, 1 is C's memory. */
static uint32_t gm_safe_next_idx;

/* Per-thread / per-fiber stack capability chain, FFI arg chain, and TLS capability chain. */
GM_API GM_TLS_VAR(gm_safe_frame_cap *, gm_safe_stack_top);
GM_API GM_TLS gm_safe_ffi_frame *gm_safe_ffi_top;
#ifndef GM_FREESTANDING
static GM_TLS uint64_t *gm_safe_tls_caps;
static GM_TLS size_t gm_safe_tls_caps_len, gm_safe_tls_caps_cap;
#endif

/* Striped spinlocks for atomic pointer operations (portable across all targets). */
static uint32_t gm_safe_atomic_locks[64];

static inline void gm_safe_ptr_lock(uintptr_t addr) {
    uint32_t *lk = &gm_safe_atomic_locks[(addr >> 3) & 63u];
    while (__atomic_exchange_n(lk, 1u, __ATOMIC_ACQUIRE) != 0) {}
}

static inline void gm_safe_ptr_unlock(uintptr_t addr) {
    uint32_t *lk = &gm_safe_atomic_locks[(addr >> 3) & 63u];
    GM_SAFE_STORE(lk, 0u, __ATOMIC_RELEASE);
}

static inline gm_cap *gm_safe_slot(uint32_t idx) { return GM_CAP_AT(idx); }

/* The capability that handle `h` names if it is live, or NULL. */
static gm_cap *gm_safe_live(uint64_t h) {
    if (h == 0) return NULL;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    return ((gf ^ h) & GM_CAP_GEN_MASK) == 0 && (gf & GM_CAP_FREED) == 0 ? c : NULL;
}

/* ---- trap reporting ------------------------------------------------------------------- */

GM_API _Noreturn void gm_safe_trap_null(uintptr_t addr, const char *file, uint32_t line, uint32_t col) {
    char msg[160];
    if (addr == 0) {
        snprintf(msg, sizeof msg, "safe memory error: dereference of null pointer");
    } else {
        snprintf(msg, sizeof msg, "safe memory error: pointer 0x%llx has no capability (forged or integer-to-pointer)",
                 (unsigned long long)addr);
    }
    gm_trap(msg, file, line, col);
}

GM_API _Noreturn void gm_safe_trap_uaf(gm_sptr p, size_t len, bool write, const char *file, uint32_t line, uint32_t col) {
    char msg[192];
    snprintf(msg, sizeof msg, "safe memory error: %s of %llu byte%s at 0x%llx through dangling pointer (use after free or dead local)",
             write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s", (unsigned long long)p.ptr);
    gm_trap(msg, file, line, col);
}

GM_API _Noreturn void gm_safe_trap_oob(gm_sptr p, const gm_cap *c, size_t len, bool write, const char *file, uint32_t line, uint32_t col) {
    uint32_t flags = (uint32_t)(GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_IDX_MASK);
    char msg[256];
    if (flags & GM_CAP_FREED) {
        const char *what = (flags & GM_CAP_STACK) ? "dead local or fiber stack"
                         : (flags & GM_CAP_TLS) ? "exited thread's thread-local variable"
                         : "freed allocation";
        snprintf(msg, sizeof msg, "safe memory error: %s of %llu byte%s at 0x%llx in %s",
                 write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s",
                 (unsigned long long)p.ptr, what);
    } else if (flags & GM_CAP_LENT) {
        snprintf(msg, sizeof msg, "safe memory error: %s of %llu byte%s at 0x%llx in memory that a fiber is using as its stack",
                 write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s", (unsigned long long)p.ptr);
    } else if (flags & GM_CAP_FUNC) {
        snprintf(msg, sizeof msg, "safe memory error: cannot %s function pointer 0x%llx as data",
                 write ? "write" : "read", (unsigned long long)p.ptr);
    } else if (write && (flags & GM_CAP_READONLY)) {
        snprintf(msg, sizeof msg, "safe memory error: write of %llu byte%s to read-only memory at 0x%llx",
                 (unsigned long long)len, len == 1 ? "" : "s", (unsigned long long)p.ptr);
    } else if (len == SIZE_MAX) { /* gm_safe_bytes */
        snprintf(msg, sizeof msg, "safe memory error: out-of-bounds %s of a slice larger than any memory at 0x%llx (allocation is [0x%llx, 0x%llx))",
                 write ? "write" : "read", (unsigned long long)p.ptr, (unsigned long long)c->lo,
                 (unsigned long long)(c->lo + c->orig_size));
    } else {
        snprintf(msg, sizeof msg, "safe memory error: out-of-bounds %s of %llu byte%s at 0x%llx (allocation is [0x%llx, 0x%llx))",
                 write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s",
                 (unsigned long long)p.ptr, (unsigned long long)c->lo,
                 (unsigned long long)(c->lo + c->orig_size));
    }
    gm_trap(msg, file, line, col);
}

GM_API _Noreturn void gm_safe_trap_fn(gm_sptr p, const char *why, const char *file, uint32_t line, uint32_t col) {
    char msg[192];
    snprintf(msg, sizeof msg, "safe memory error: invalid indirect function call to 0x%llx (%s)",
             (unsigned long long)p.ptr, why);
    gm_trap(msg, file, line, col);
}

/* ---- the shadow arrays ---------------------------------------------------------------- */

/* The words of the shadow of an object of `size` bytes: one for a last, partial word too,
 * which holds no pointer but which a write there clears. */
static inline size_t gm_safe_aux_words(size_t size) {
    return size / sizeof(uintptr_t) + (size % sizeof(uintptr_t) != 0);
}

#ifdef GM_FREESTANDING
/* Without a heap the shadows come from a static pool: blocks of a header word (the block's
 * words, header included, times two, plus one if in use) and the shadow, first fit. */
#ifndef GM_SAFE_SHADOW_WORDS
#define GM_SAFE_SHADOW_WORDS 4096
#endif
static uint64_t gm_safe_pool[GM_SAFE_SHADOW_WORDS];

static uint64_t *gm_safe_aux_new(size_t words) {
    if (gm_safe_pool[0] == 0) gm_safe_pool[0] = (uint64_t)GM_SAFE_SHADOW_WORDS * 2;
    size_t i = 0;
    while (i < GM_SAFE_SHADOW_WORDS) {
        size_t n = (size_t)(gm_safe_pool[i] / 2);
        if (gm_safe_pool[i] % 2 != 0) {
            i += n;
            continue;
        }
        /* Join the free blocks that follow. */
        while (i + n < GM_SAFE_SHADOW_WORDS && gm_safe_pool[i + n] % 2 == 0) n += (size_t)(gm_safe_pool[i + n] / 2);
        if (n > words) {
            if (n > words + 1) gm_safe_pool[i + words + 1] = (uint64_t)(n - words - 1) * 2;
            gm_safe_pool[i] = (uint64_t)(words + 1) * 2 + 1;
            memset(&gm_safe_pool[i + 1], 0, words * sizeof(uint64_t));
            return &gm_safe_pool[i + 1];
        }
        gm_safe_pool[i] = (uint64_t)n * 2;
        i += n;
    }
    gm_trap("out of memory for the shadows of pointers (GM_SAFE_SHADOW_WORDS)", NULL, 0, 0);
}
static void gm_safe_aux_free(uint64_t *aux) { if (aux != NULL) aux[-1] &= ~(uint64_t)1; }
#else
static uint64_t *gm_safe_aux_new(size_t words) {
    /* Small blocks come faster from malloc than from calloc, which skips glibc's
     * per-thread cache. */
    uint64_t *a = words <= 64 ? (uint64_t *)GM_LIBC(malloc)(words * sizeof(uint64_t)) : (uint64_t *)GM_LIBC(calloc)(words, sizeof(uint64_t));
    if (a == NULL) gm_trap("out of memory allocating capability shadow", NULL, 0, 0);
    if (words <= 64) memset(a, 0, words * sizeof(uint64_t));
    return a;
}
static void gm_safe_aux_free(uint64_t *aux) { GM_LIBC(free)(aux); }
#endif

#ifndef GM_FREESTANDING
/* A small block that may hold pointers comes with room for its shadow, zeroed, right after
 * it: one call of malloc instead of two for each node of a tree or list. */
#define GM_SAFE_ROOM_MAX 64
static inline size_t gm_safe_room_offset(size_t size) { return (size + 7) & ~(size_t)7; }
static inline uint64_t *gm_safe_room(const gm_cap *c) { return (uint64_t *)(c->lo + gm_safe_room_offset(c->orig_size)); }
#endif

GM_API uint64_t *gm_safe_alloc_aux(gm_cap *c) {
    if ((c->gen_flags & GM_CAP_FOREIGN) != 0) return NULL;
    size_t words = gm_safe_aux_words(c->orig_size);
    uint64_t *exp = NULL;
#ifndef GM_FREESTANDING
    if ((c->gen_flags & GM_CAP_ROOM) != 0) {
        uint64_t *room = gm_safe_room(c);
        return __atomic_compare_exchange_n(&c->aux, &exp, room, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) ? room : exp;
    }
#endif
#ifndef GM_FREESTANDING
    if ((c->gen_flags & GM_CAP_PART) != 0) {
        /* The shadow of a piece is a piece of the shadow. */
        gm_cap *whole = gm_safe_slot((uint32_t)(c->extra >> 32));
        uint64_t *all = GM_SAFE_LOAD(&whole->aux, __ATOMIC_ACQUIRE);
        if (all == NULL) all = gm_safe_alloc_aux(whole);
        uint64_t *part = all + (c->lo - whole->lo) / sizeof(uintptr_t);
        GM_SAFE_STORE(&c->aux, part, __ATOMIC_RELEASE);
        return part;
    }
#endif
    uint64_t *na = gm_safe_aux_new(words != 0 ? words : 1);
    if (__atomic_compare_exchange_n(&c->aux, &exp, na, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return na;
    gm_safe_aux_free(na);
    return exp;
}

/* ---- the capability table ------------------------------------------------------------- */

/* The free records are in lists (gm_safe_idxs) through `extra`, by index. */
static inline void gm_safe_push_idx(gm_safe_idxs *l, uint32_t idx) {
    gm_safe_slot(idx)->extra = l->first;
    l->first = idx;
    l->n++;
}

static inline uint32_t gm_safe_pop_idx(gm_safe_idxs *l) {
    uint32_t idx = l->first;
    l->first = (uint32_t)gm_safe_slot(idx)->extra;
    l->n--;
    return idx;
}

/* Under gm_rt_lock: an index never used, or 0 if the table is full or memory runs out. */
static uint32_t gm_safe_fresh_idx_locked(void) {
#ifdef GM_FREESTANDING
    bool first = gm_safe_next_idx == 0;
    if (first) gm_safe_next_idx = GM_SAFE_FOREIGN_IDX + 1;
    if (gm_safe_next_idx >= GM_SAFE_CAPS) return 0;
#else
    bool first = gm_safe_next_idx == 0;
    uint32_t chunk = gm_safe_next_idx >> GM_CAP_CHUNK_BITS;
    if (chunk >= GM_CAP_MAX_CHUNKS) return 0;
    if (chunk >= gm_safe_nchunks) {
        gm_cap *ch = (gm_cap *)GM_LIBC(calloc)(GM_CAP_CHUNK_SIZE, sizeof(gm_cap));
        if (ch == NULL) return 0;
        GM_SAFE_STORE(&gm_safe_chunks[chunk], ch, __ATOMIC_RELEASE);
        gm_safe_nchunks = chunk + 1;
    }
    if (first) gm_safe_next_idx = GM_SAFE_FOREIGN_IDX + 1;
#endif
    if (first) {
        gm_cap *f = gm_safe_slot(GM_SAFE_FOREIGN_IDX);
        f->lo = 4096;
        f->orig_size = f->r_size = f->w_size = UINTPTR_MAX - 4096;
        f->gen_flags = (1ULL << GM_CAP_IDX_BITS) | GM_CAP_LIVE | GM_CAP_FOREIGN;
    }
    return gm_safe_next_idx++;
}

static _Noreturn void gm_safe_table_full(void) {
#ifdef GM_FREESTANDING
    gm_trap("out of capabilities (GM_SAFE_LOCALS)", NULL, 0, 0);
#else
    gm_trap("safe memory error: capability table exhausted", NULL, 0, 0);
#endif
}

#ifdef GM_SAFE_THREADS
/* Each thread keeps two lists for itself, so that most capabilities take no lock. The others
 * are here (under gm_rt_lock), a list of lists: the first record of each has the first index
 * of the next list in `lo` and its own length in `orig_size`. */
static uint32_t gm_safe_free_lists;
#define GM_SAFE_IDX_LIST 512            /* the length of a full list */
#define GM_SAFE_IDX_FRESH 64            /* how many unused indices a thread takes at a time */

/* Under gm_rt_lock. */
static void gm_safe_give_idxs(gm_safe_idxs *l) {
    if (l->n == 0) return;
    gm_cap *c = gm_safe_slot(l->first);
    c->lo = gm_safe_free_lists;
    c->orig_size = l->n;
    gm_safe_free_lists = l->first;
    *l = (gm_safe_idxs){0, 0};
}

static __attribute__((noinline)) void gm_safe_more_idxs(gm_safe_thread *me) {
    if (me->spare.n != 0) {
        me->free = me->spare;
        me->spare = (gm_safe_idxs){0, 0};
        return;
    }
    gm_rt_acquire();
    if (gm_safe_free_lists != 0) {
        gm_cap *c = gm_safe_slot(gm_safe_free_lists);
        me->free = (gm_safe_idxs){gm_safe_free_lists, (uint32_t)c->orig_size};
        gm_safe_free_lists = (uint32_t)c->lo;
    } else {
        for (int i = 0; i < GM_SAFE_IDX_FRESH; i++) {
            uint32_t idx = gm_safe_fresh_idx_locked();
            if (idx == 0) break;
            gm_safe_push_idx(&me->free, idx);
        }
    }
    gm_rt_release();
    if (me->free.n == 0) gm_safe_table_full();
}

static inline uint32_t gm_safe_alloc_idx(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (__builtin_expect(me->free.n == 0, 0)) gm_safe_more_idxs(me);
    return gm_safe_pop_idx(&me->free);
}

static inline void gm_safe_free_idx(uint32_t idx) {
    gm_safe_thread *me = &gm_safe_me;
    /* At the last generation the record is retired: its handles never come back. */
    if (gm_safe_slot(idx)->gen_flags >> GM_CAP_IDX_BITS >= GM_CAP_MAX_GEN) return;
    if (__builtin_expect(me->free.n == GM_SAFE_IDX_LIST, 0)) {
        if (me->spare.n != 0) {
            gm_rt_acquire();
            gm_safe_give_idxs(&me->spare);
            gm_rt_release();
        }
        me->spare = me->free;
        me->free = (gm_safe_idxs){0, 0};
    }
    gm_safe_push_idx(&me->free, idx);
}
#else
static gm_safe_idxs gm_safe_free;
static uint32_t gm_safe_alloc_idx(void) {
    if (gm_safe_free.n != 0) return gm_safe_pop_idx(&gm_safe_free);
    uint32_t idx = gm_safe_fresh_idx_locked();
    if (idx == 0) gm_safe_table_full();
    return idx;
}
static void gm_safe_free_idx(uint32_t idx) {
    if (gm_safe_slot(idx)->gen_flags >> GM_CAP_IDX_BITS >= GM_CAP_MAX_GEN) return;
    gm_safe_push_idx(&gm_safe_free, idx);
}
#endif

GM_API uint64_t gm_safe_cap_new(uintptr_t lo, size_t size, uint32_t flags, uint64_t extra) {
    uint32_t idx = gm_safe_alloc_idx();
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gen = (c->gen_flags >> GM_CAP_IDX_BITS) + 1ULL;
    c->lo = lo;
    c->orig_size = size;
    c->r_size = (flags & GM_CAP_FUNC) ? 0 : size;
    c->w_size = (flags & (GM_CAP_FUNC | GM_CAP_READONLY)) ? 0 : size;
    c->aux = NULL;
    c->extra = extra;
    c->entry = 0;
    c->uses = c->parts = 0;
    uint64_t gf = (gen << GM_CAP_IDX_BITS) | ((uint64_t)(flags | GM_CAP_LIVE) & GM_CAP_IDX_MASK);
    GM_SAFE_STORE(&c->gen_flags, gf, __ATOMIC_RELEASE);
    /* A thread that finds the handle in memory, even in a race, finds the record as it is
     * here: it can only get to the record through the handle. */
    __atomic_thread_fence(__ATOMIC_RELEASE);
    return (gen << GM_CAP_IDX_BITS) | (uint64_t)idx;
}

/* ---- the objects C has been shown ----------------------------------------------------- */

/* A treap of the exposed objects by address (guarded by gm_rt_lock). Objects do not overlap,
 * but two capabilities may name the same one (a function counts as one byte). */
typedef struct { uintptr_t lo; size_t size; uint64_t h; uint32_t left, right, prio; } gm_safe_xnode;
#ifdef GM_FREESTANDING
static gm_safe_xnode gm_safe_xs[65];
static uint32_t gm_safe_xs_cap = 65;
#else
static gm_safe_xnode *gm_safe_xs;
static uint32_t gm_safe_xs_cap;
#endif
static uint32_t gm_safe_xs_len = 1, gm_safe_xs_free, gm_safe_xs_root;

/* Splits the tree `t` into the nodes below `lo` and the others. */
static void gm_safe_xsplit(uint32_t t, uintptr_t lo, uint32_t *a, uint32_t *b) {
    while (t != 0) {
        gm_safe_xnode *n = &gm_safe_xs[t];
        if (n->lo < lo) {
            *a = t;
            a = &n->right;
            t = n->right;
        } else {
            *b = t;
            b = &n->left;
            t = n->left;
        }
    }
    *a = *b = 0;
}

static uint32_t *gm_safe_xfind(uintptr_t lo) {
    uint32_t *at = &gm_safe_xs_root;
    while (*at != 0 && gm_safe_xs[*at].lo != lo) at = lo < gm_safe_xs[*at].lo ? &gm_safe_xs[*at].left : &gm_safe_xs[*at].right;
    return at;
}

/* Under gm_rt_lock: the object `h` has the `size` bytes at `lo`; false without room for it,
 * and then it is taken for memory of C if C returns it. */
static bool gm_safe_expose_locked(uintptr_t lo, size_t size, uint64_t h) {
    uint32_t *at = gm_safe_xfind(lo);
    uint32_t i = *at;
    if (i == 0) {
        if (gm_safe_xs_free != 0) {
            i = gm_safe_xs_free;
            gm_safe_xs_free = gm_safe_xs[i].left;
        } else {
#ifndef GM_FREESTANDING
            if (gm_safe_xs_len >= gm_safe_xs_cap) {
                uint32_t ncap = gm_safe_xs_cap != 0 ? gm_safe_xs_cap * 2 : 64;
                gm_safe_xnode *nx = (gm_safe_xnode *)GM_LIBC(realloc)(gm_safe_xs, ncap * sizeof *nx);
                if (nx != NULL) {
                    gm_safe_xs = nx;
                    gm_safe_xs_cap = ncap;
                }
            }
#endif
            if (gm_safe_xs_len >= gm_safe_xs_cap) {
                return false;
            }
            i = gm_safe_xs_len++;
        }
        static uint32_t seed = 2463534242u;
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        gm_safe_xnode *n = &gm_safe_xs[i];
        n->lo = lo;
        n->prio = seed;
        at = &gm_safe_xs_root;
        while (*at != 0 && gm_safe_xs[*at].prio >= seed) at = lo < gm_safe_xs[*at].lo ? &gm_safe_xs[*at].left : &gm_safe_xs[*at].right;
        uint32_t below = *at;
        *at = i;
        gm_safe_xsplit(below, lo, &n->left, &n->right);
    }
    gm_safe_xs[i].size = size;
    gm_safe_xs[i].h = h;
    return true;
}

/* Remembers the live object `h` as one whose address C has, to give a pointer that comes back
 * from C its capability. */
GM_API void gm_safe_expose(uint64_t h) {
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || (GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & (GM_CAP_EXPOSED | GM_CAP_FOREIGN)) != 0) return;
    gm_rt_acquire();
    bool ok = gm_safe_expose_locked(c->lo, (c->gen_flags & GM_CAP_FUNC) != 0 ? 1 : c->orig_size, h);
    gm_rt_release();
    if (ok) GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_EXPOSED, __ATOMIC_ACQ_REL);
}

/* The object `h`, at `lo`, is no more. */
static void gm_safe_unexpose(uint64_t h, uintptr_t lo) {
    gm_rt_acquire();
    uint32_t *at = gm_safe_xfind(lo);
    uint32_t i = *at;
    if (i != 0 && gm_safe_xs[i].h == h) {
        uint32_t a = gm_safe_xs[i].left, b = gm_safe_xs[i].right;
        while (a != 0 && b != 0) {
            if (gm_safe_xs[a].prio >= gm_safe_xs[b].prio) {
                *at = a;
                at = &gm_safe_xs[a].right;
                a = *at;
            } else {
                *at = b;
                at = &gm_safe_xs[b].left;
                b = *at;
            }
        }
        *at = a != 0 ? a : b;
        gm_safe_xs[i].left = gm_safe_xs_free;
        gm_safe_xs_free = i;
    }
    gm_rt_release();
}

/* The exposed object that address `a` is in or (if in none) just past the end of; 0 if none. */
static uint64_t gm_safe_exposed_at(uintptr_t a) {
    gm_rt_acquire();
    uint32_t t = gm_safe_xs_root, best = 0;
    while (t != 0) {
        if (gm_safe_xs[t].lo <= a) {
            best = t;
            t = gm_safe_xs[t].right;
        } else {
            t = gm_safe_xs[t].left;
        }
    }
    uint64_t h = best != 0 && a - gm_safe_xs[best].lo <= gm_safe_xs[best].size ? gm_safe_xs[best].h : 0;
    gm_rt_release();
    return gm_safe_live(h) != NULL ? h : 0;
}

/* ---- reclaiming memory ---------------------------------------------------------------- */

/* Frees what a freed capability no longer needs. */
static void gm_safe_release(uint32_t idx, void *payload, uint64_t *aux) {
#ifndef GM_FREESTANDING
    GM_LIBC(free)(payload);
#else
    (void)payload;
#endif
    gm_safe_aux_free(aux);
    gm_safe_free_idx(idx);
}

#ifdef GM_SAFE_THREADS

GM_API GM_TLS_VAR(gm_safe_thread, gm_safe_me);
GM_API int gm_safe_waiting;
static uint64_t gm_safe_epoch = 1;
static gm_safe_thread *gm_safe_threads;     /* guarded by gm_rt_lock */
static int gm_safe_threaded;                /* a second thread has run Gamma code */

typedef struct { uint32_t idx; void *payload; uint64_t *aux; } gm_safe_retired;
#define GM_SAFE_BATCH 512
struct gm_safe_batch { gm_safe_batch *next; uint64_t epoch; size_t n, bytes; gm_safe_retired items[GM_SAFE_BATCH]; };

/* Freed memory without a thread to wait for it: what a system or foreign call still used
 * when its batch was free (epoch 0), and what threads left when they ended (both guarded by
 * gm_rt_lock). */
static gm_safe_batch *gm_safe_orphans;

/* Freed memory that a thread keeps waiting before it waits for the other threads itself. */
#define GM_SAFE_MAX_WAITING_BYTES ((size_t)64 << 20)
#define GM_SAFE_MAX_WAITING_BATCHES 1024

/* The thread uses memory again (it did not, or not since the epoch it has seen). Whoever reads
 * the epoch it stores knows of all that it did before, such as what a call has pinned. */
static inline void gm_safe_online(gm_safe_thread *me) {
    GM_SAFE_STORE(&me->epoch, GM_SAFE_LOAD(&gm_safe_epoch, __ATOMIC_RELAXED), __ATOMIC_RELEASE);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

static inline void gm_safe_offline(gm_safe_thread *me) { GM_SAFE_STORE(&me->epoch, 0, __ATOMIC_RELEASE); }

GM_API void gm_safe_quiesce(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (me->epoch == 0 || me->epoch == GM_SAFE_LOAD(&gm_safe_epoch, __ATOMIC_RELAXED)) return;
    gm_safe_online(me);
}

/* The oldest epoch that a thread has seen last, `self` aside. */
static uint64_t gm_safe_oldest(const gm_safe_thread *self) {
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    gm_rt_acquire();
    uint64_t now = GM_SAFE_LOAD(&gm_safe_epoch, __ATOMIC_RELAXED), min = now;
    for (gm_safe_thread *t = gm_safe_threads; t != NULL; t = t->next) {
        if (t == self) continue;
        uint64_t e = GM_SAFE_LOAD(&t->epoch, __ATOMIC_ACQUIRE);
        if (e != 0 && e < min) min = e;
    }
    /* All have caught up: they need not look any more, until the next batch. */
    GM_SAFE_STORE(&gm_safe_waiting, min != now, __ATOMIC_RELAXED);
    gm_rt_release();
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return min;
}

/* Waits until every other thread has been at a point where it uses no memory. */
static void gm_safe_synchronize(void) {
    if (!GM_SAFE_LOAD(&gm_safe_threaded, __ATOMIC_SEQ_CST)) return;
    gm_safe_thread *me = &gm_safe_me;
    uint64_t mine = me->epoch;
    /* Two threads may wait for each other: this one uses no memory meanwhile. */
    gm_safe_offline(me);
    uint64_t target = __atomic_add_fetch(&gm_safe_epoch, 1, __ATOMIC_SEQ_CST);
    for (unsigned spins = 0; gm_safe_oldest(me) < target; spins++) {
        if (spins >= 16) gm_thread_yield();
    }
    if (mine != 0) gm_safe_online(me);
}

/* Frees the contents of a batch that no thread can be using; what a system or foreign call
 * is using goes to the orphans. */
static void gm_safe_batch_free(gm_safe_batch *b) {
    size_t kept = 0;
    for (size_t i = 0; i < b->n; i++) {
        gm_safe_retired r = b->items[i];
        if (GM_SAFE_LOAD(&gm_safe_slot(r.idx)->uses, __ATOMIC_ACQUIRE) != 0) b->items[kept++] = r;
        else gm_safe_release(r.idx, r.payload, r.aux);
    }
    if (kept == 0) {
        GM_LIBC(free)(b);
        return;
    }
    b->n = kept;
    b->epoch = 0;
    gm_rt_acquire();
    b->next = gm_safe_orphans;
    gm_safe_orphans = b;
    gm_rt_release();
}

static void gm_safe_adopt_orphans(uint64_t oldest) {
    if (GM_SAFE_LOAD(&gm_safe_orphans, __ATOMIC_ACQUIRE) == NULL) return;
    gm_rt_acquire();
    gm_safe_batch *all = gm_safe_orphans, *later = NULL, *ready = NULL;
    while (all != NULL) {
        gm_safe_batch *b = all;
        all = b->next;
        gm_safe_batch **to = b->epoch <= oldest ? &ready : &later;
        b->next = *to;
        *to = b;
    }
    gm_safe_orphans = later;
    gm_rt_release();
    while (ready != NULL) {
        gm_safe_batch *b = ready;
        ready = b->next;
        gm_safe_batch_free(b);
    }
}

/* Frees this thread's batches that no thread can be using. */
static void gm_safe_reclaim(gm_safe_thread *me) {
    /* This thread is freeing, so it is in the middle of no access itself. */
    uint64_t oldest = gm_safe_oldest(me);
    while (me->batches != NULL && me->batches->epoch <= oldest) {
        gm_safe_batch *b = me->batches;
        me->batches = b->next;
        if (b->next == NULL) me->batches_end = NULL;
        me->nbatches--;
        me->batch_bytes -= b->bytes;
        gm_safe_batch_free(b);
    }
    gm_safe_adopt_orphans(oldest);
}

/* What this thread has freed since the last batch waits for the others from now on. */
static void gm_safe_seal(gm_safe_thread *me) {
    gm_safe_batch *b = me->open;
    if (b == NULL) return;
    me->open = NULL;
    b->next = NULL;
    b->epoch = __atomic_add_fetch(&gm_safe_epoch, 1, __ATOMIC_SEQ_CST);
    GM_SAFE_STORE(&gm_safe_waiting, 1, __ATOMIC_RELAXED);
    if (me->batches_end != NULL) me->batches_end->next = b;
    else me->batches = b;
    me->batches_end = b;
    me->nbatches++;
    me->batch_bytes += b->bytes;
    gm_safe_reclaim(me);
    if (me->batch_bytes > GM_SAFE_MAX_WAITING_BYTES || me->nbatches > GM_SAFE_MAX_WAITING_BATCHES) {
        gm_safe_synchronize();
        gm_safe_reclaim(me);
    }
}

/* As gm_safe_retire, in a thread of C that runs no Gamma code and has freed memory which some
 * has seen: the threads that do see to it. */
static __attribute__((noinline)) void gm_safe_orphan(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
    gm_safe_batch *b = (gm_safe_batch *)GM_LIBC(malloc)(offsetof(gm_safe_batch, items) + sizeof(gm_safe_retired));
    if (b == NULL) return;
    b->items[0] = (gm_safe_retired){idx, payload, aux};
    b->n = 1;
    b->bytes = bytes;
    uint64_t epoch = b->epoch = __atomic_add_fetch(&gm_safe_epoch, 1, __ATOMIC_SEQ_CST);
    GM_SAFE_STORE(&gm_safe_waiting, 1, __ATOMIC_RELAXED);
    gm_rt_acquire();
    b->next = gm_safe_orphans;
    gm_safe_orphans = b;
    gm_rt_release();
    if (epoch % 64 == 0) gm_safe_adopt_orphans(gm_safe_oldest(NULL));
}

/* The freed capability `idx` and its memory, to be reused once nothing uses them. */
static void gm_safe_retire(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
    gm_safe_thread *me = &gm_safe_me;
    if (!GM_SAFE_LOAD(&gm_safe_threaded, __ATOMIC_SEQ_CST) && GM_SAFE_LOAD(&gm_safe_slot(idx)->uses, __ATOMIC_ACQUIRE) == 0) {
        gm_safe_release(idx, payload, aux);
        return;
    }
    if (!me->registered) {
        gm_safe_orphan(idx, payload, aux, bytes);
        return;
    }
    gm_safe_batch *b = me->open;
    if (b == NULL) {
        b = (gm_safe_batch *)GM_LIBC(malloc)(sizeof *b);
        if (b == NULL) {
            gm_safe_synchronize();
            /* (Memory in use by a call is lost, for want of memory to remember it.) */
            if (GM_SAFE_LOAD(&gm_safe_slot(idx)->uses, __ATOMIC_ACQUIRE) == 0) gm_safe_release(idx, payload, aux);
            return;
        }
        b->n = b->bytes = 0;
        me->open = b;
    }
    b->items[b->n++] = (gm_safe_retired){idx, payload, aux};
    b->bytes += bytes;
    if (b->n == GM_SAFE_BATCH || b->bytes > ((size_t)1 << 20)) gm_safe_seal(me);
}

static void gm_safe_register(gm_safe_thread *me) {
    gm_rt_acquire();
    me->registered = true;
    me->prev = NULL;
    me->next = gm_safe_threads;
    if (me->next != NULL) {
        me->next->prev = me;
        GM_SAFE_STORE(&gm_safe_threaded, 1, __ATOMIC_SEQ_CST);
    }
    gm_safe_threads = me;
    gm_rt_release();
}

/* The thread runs no more Gamma code: others see to what it freed. */
static void gm_safe_unregister(gm_safe_thread *me) {
    gm_safe_seal(me);
    gm_safe_offline(me);
    gm_rt_acquire();
    if (me->batches_end != NULL) {
        me->batches_end->next = gm_safe_orphans;
        gm_safe_orphans = me->batches;
    }
    me->batches = me->batches_end = NULL;
    me->nbatches = me->batch_bytes = 0;
    gm_safe_give_idxs(&me->free);
    gm_safe_give_idxs(&me->spare);
    if (me->prev != NULL) me->prev->next = me->next;
    else gm_safe_threads = me->next;
    if (me->next != NULL) me->next->prev = me->prev;
    me->registered = false;
    gm_rt_release();
}

GM_API int gm_safe_enter(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (!me->registered) {
        gm_safe_register(me);
        gm_safe_online(me);
        return 2;
    }
    if (me->epoch != 0) return 0;
    gm_safe_online(me);
    return 1;
}

/* A thread that C started ends: its thread-local variables go, which its callbacks have
 * given capabilities. */
static void gm_safe_tls_end(void);
static void gm_safe_c_thread_end(void *arg) {
    (void)arg;
    gm_safe_tls_end();
    gm_rt_acquire();
    gm_safe_give_idxs(&gm_safe_me.free);
    gm_safe_give_idxs(&gm_safe_me.spare);
    gm_rt_release();
}

#ifdef _WIN32
static DWORD gm_safe_c_thread_key = FLS_OUT_OF_INDEXES;
static INIT_ONCE gm_safe_c_thread_once = INIT_ONCE_STATIC_INIT;
static void WINAPI gm_safe_c_thread_fls(PVOID arg) { gm_safe_c_thread_end(arg); }
static BOOL CALLBACK gm_safe_c_thread_init(PINIT_ONCE o, PVOID p, PVOID *c) {
    (void)o; (void)p; (void)c;
    gm_safe_c_thread_key = FlsAlloc(gm_safe_c_thread_fls);
    return TRUE;
}
static void gm_safe_c_thread_note(void) {
    InitOnceExecuteOnce(&gm_safe_c_thread_once, gm_safe_c_thread_init, NULL, NULL);
    if (gm_safe_c_thread_key != FLS_OUT_OF_INDEXES) FlsSetValue(gm_safe_c_thread_key, &gm_safe_me);
}
#else
static pthread_key_t gm_safe_c_thread_key;
static bool gm_safe_c_thread_keyed;
static void gm_safe_c_thread_init(void) {
    gm_safe_c_thread_keyed = pthread_key_create(&gm_safe_c_thread_key, gm_safe_c_thread_end) == 0;
}
static void gm_safe_c_thread_note(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, gm_safe_c_thread_init);
    if (gm_safe_c_thread_keyed) pthread_setspecific(gm_safe_c_thread_key, &gm_safe_me);
}
#endif

GM_API void gm_safe_leave(int state) {
    if (state == 2) {
        gm_safe_unregister(&gm_safe_me);
        if (gm_safe_tls_caps_len != 0) gm_safe_c_thread_note();
    }
    else if (state == 1) gm_safe_offline(&gm_safe_me);
}

/* The one thread of a forked copy of the process: the others are not there (it holds
 * gm_rt_lock). */
static void gm_safe_after_fork(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (me->registered) {
        me->next = me->prev = NULL;
        gm_safe_threads = me;
    } else {
        gm_safe_threads = NULL;
    }
    memset(gm_safe_atomic_locks, 0, sizeof gm_safe_atomic_locks);
}

/* Another thread uses this thread's local `c` (through `p`): from here on, the local's
 * thread waits for it before the frame goes. The flag and the revocation are changes of one
 * word, so either this sees that the local is dead or its thread sees the flag. */
GM_API void gm_safe_share(gm_cap *c, gm_sptr p, size_t len, bool write, const char *file, uint32_t line, uint32_t col) {
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if ((gf & GM_CAP_SHARED) == 0) gf = GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_SHARED, __ATOMIC_SEQ_CST);
    if (((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, write, file, line, col);
    if ((gf & GM_CAP_FREED) != 0) gm_safe_trap_oob(p, c, len, write, file, line, col);
}

/* The capability `h` if its uses are counted. Freed memory counts while it is not reused,
 * which it is not while it is in use: another thread may free it at any moment. */
static gm_cap *gm_safe_countable(uint64_t h) {
    if (h == 0) return NULL;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    return ((gf ^ h) & GM_CAP_GEN_MASK) == 0 && (gf & (GM_CAP_STATIC | GM_CAP_FUNC)) == 0 && h != GM_SAFE_FOREIGN_CAP ? c : NULL;
}

/* What `c` is a piece of, or NULL. */
static gm_cap *gm_safe_whole(gm_cap *c) {
    return (GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_PART) != 0 ? gm_safe_slot((uint32_t)(c->extra >> 32)) : NULL;
}

/* Keeps the memory of `h` while a call uses it. */
static void gm_safe_pin(uint64_t h) {
    for (gm_cap *c = gm_safe_countable(h); c != NULL; c = gm_safe_whole(c)) __atomic_fetch_add(&c->uses, 1, __ATOMIC_SEQ_CST);
}

static void gm_safe_unpin(uint64_t h) {
    for (gm_cap *c = gm_safe_countable(h), *up; c != NULL; c = up) {
        up = gm_safe_whole(c);
        __atomic_fetch_sub(&c->uses, 1, __ATOMIC_SEQ_CST);
    }
}

GM_API void gm_safe_sys_begin(const gm_sptr *args, size_t nargs) {
    for (size_t i = 0; i < nargs; i++) gm_safe_pin(args[i].cap);
    gm_safe_offline(&gm_safe_me);
}

GM_API void gm_safe_sys_end(const gm_sptr *args, size_t nargs) {
    if (gm_safe_me.registered) gm_safe_online(&gm_safe_me);
    for (size_t i = 0; i < nargs; i++) gm_safe_unpin(args[i].cap);
}

#else

static void gm_safe_retire(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
    (void)bytes;
    gm_safe_release(idx, payload, aux);
}
GM_API int gm_safe_enter(void) { return 0; }
GM_API void gm_safe_leave(int state) { (void)state; }
GM_API void gm_safe_sys_begin(const gm_sptr *args, size_t nargs) { (void)args; (void)nargs; }
GM_API void gm_safe_sys_end(const gm_sptr *args, size_t nargs) { (void)args; (void)nargs; }

#endif

/* Writes `len` bytes at `p` to the standard output or error. */
GM_API void gm_safe_write(void (*write)(const uint8_t *, size_t), gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    (void)gm_safe_check_r(p, len, file, line, col);
    gm_safe_sys_begin(&p, 1);
    write((const uint8_t *)p.ptr, len);
    gm_safe_sys_end(&p, 1);
}

/* ---- stack & TLS capability scopes ---------------------------------------------------- */

/* The storage of the local (or thread-local) `h` is about to be reused: nothing may access
 * it any more, and no other thread is in the middle of doing so when this returns. */
static void gm_safe_kill(gm_cap *c, uint64_t h) {
    if ((GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_FREED) != 0) return;
    uint64_t gf = GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_FREED, __ATOMIC_SEQ_CST);
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
#ifdef GM_SAFE_THREADS
    if (__builtin_expect((gf & GM_CAP_SHARED) != 0, 0)) {
        gm_safe_synchronize();
        while (GM_SAFE_LOAD(&c->uses, __ATOMIC_ACQUIRE) != 0) gm_thread_yield();
    }
#endif
#ifdef GM_FREESTANDING
    if ((gf & GM_CAP_LENT) != 0) gm_trap("safe memory error: a local's scope ended while a fiber was using it as its stack", NULL, 0, 0);
#endif
    if ((gf & GM_CAP_EXPOSED) != 0) gm_safe_unexpose(h, c->lo);
    uint64_t *aux = c->aux;
    if (aux != NULL) {
        c->aux = NULL;
        gm_safe_aux_free(aux);
    }
}

/* Revokes a stack or TLS capability. */
GM_API void gm_safe_cap_revoke(uint64_t h) {
    if (h == 0) return;
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    if (((GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE) ^ h) & GM_CAP_GEN_MASK) != 0) return;
    gm_safe_kill(c, h);
    gm_safe_free_idx(idx);
}

/* What tells the threads' locals apart. */
static inline uint64_t gm_safe_owner(void) {
#ifdef GM_SAFE_THREADS
    return (uint64_t)(uintptr_t)&gm_safe_me;
#else
    return 0;
#endif
}

GM_API uint64_t gm_safe_stack_push(gm_safe_frame_cap *node, void *addr, size_t size) {
    uint64_t h = gm_safe_cap_new((uintptr_t)addr, size, GM_CAP_STACK, gm_safe_owner());
    node->cap = h;
    node->prev = gm_safe_stack_top;
    gm_safe_stack_top = node;
    return h;
}

GM_API void gm_safe_stack_pop(gm_safe_frame_cap *mark) {
    gm_safe_frame_cap *cur = gm_safe_stack_top;
    while (cur != mark && cur != NULL) {
        gm_safe_frame_cap *prev = cur->prev;
        gm_safe_cap_revoke(cur->cap);
        cur = prev;
    }
    gm_safe_stack_top = mark;
}

/* The scope of the local of `node` ends: pointers to it are dead. */
GM_API void gm_safe_local_end(gm_safe_frame_cap *node) {
    gm_safe_kill(gm_safe_slot((uint32_t)(node->cap & GM_CAP_IDX_MASK)), node->cap);
}

/* The scope of the local of `node` begins again (in a loop): it is a new object. Returns its
 * capability. */
GM_API uint64_t gm_safe_local_begin(gm_safe_frame_cap *node) {
    uint64_t old = node->cap;
    uint32_t idx = (uint32_t)(old & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    gm_safe_kill(c, old);
    uint64_t gen = (old >> GM_CAP_IDX_BITS) + 1;
    if (__builtin_expect(gen > GM_CAP_MAX_GEN, 0)) {
        node->cap = gm_safe_cap_new(c->lo, c->orig_size, GM_CAP_STACK, gm_safe_owner());
    } else {
        c->r_size = c->w_size = c->orig_size;
        GM_SAFE_STORE(&c->gen_flags, (gen << GM_CAP_IDX_BITS) | GM_CAP_LIVE | GM_CAP_STACK, __ATOMIC_RELEASE);
        node->cap = (gen << GM_CAP_IDX_BITS) | idx;
    }
    return node->cap;
}

GM_API uint64_t gm_safe_reg_tls(void *addr, size_t size) {
    uint64_t h = gm_safe_cap_new((uintptr_t)addr, size, GM_CAP_TLS, gm_safe_owner());
#ifndef GM_FREESTANDING
    if (gm_safe_tls_caps_len == gm_safe_tls_caps_cap) {
        size_t ncap = gm_safe_tls_caps_cap ? gm_safe_tls_caps_cap * 2 : 16;
        uint64_t *nb = (uint64_t *)GM_LIBC(realloc)(gm_safe_tls_caps, ncap * sizeof(uint64_t));
        if (nb == NULL) gm_trap("out of memory", NULL, 0, 0);
        gm_safe_tls_caps = nb;
        gm_safe_tls_caps_cap = ncap;
    }
    gm_safe_tls_caps[gm_safe_tls_caps_len++] = h;
#endif
    return h;
}

#ifndef GM_FREESTANDING
/* The calling thread starts and ends: it runs Gamma code in between. */
static void gm_safe_thread_begin(void) {
    (void)gm_safe_enter();
}

static void gm_safe_tls_end(void) {
    for (size_t i = 0; i < gm_safe_tls_caps_len; i++) gm_safe_cap_revoke(gm_safe_tls_caps[i]);
    GM_LIBC(free)(gm_safe_tls_caps);
    gm_safe_tls_caps = NULL;
    gm_safe_tls_caps_len = gm_safe_tls_caps_cap = 0;
}

static void gm_safe_thread_end(void) {
    gm_safe_tls_end();
#ifdef GM_SAFE_THREADS
    gm_safe_unregister(&gm_safe_me);
#endif
}
#endif

/* A read-only view of `size` bytes at `p` that stay as they are (an environment variable's
 * value): the same capability each time, so that asking again and again costs no memory. */
GM_API gm_sptr gm_safe_static_view(const void *p, size_t size) {
    uint64_t h = gm_safe_exposed_at((uintptr_t)p);
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || c->lo != (uintptr_t)p || c->orig_size != size) {
        h = gm_safe_cap_new((uintptr_t)p, size, GM_CAP_STATIC | GM_CAP_READONLY, 0);
        gm_safe_expose(h);
    }
    return (gm_sptr){(uintptr_t)p, h};
}

/* ---- InvisiCap aux array helpers ------------------------------------------------------ */

GM_API void gm_safe_clear_aux(uint64_t *aux, size_t off, size_t len) {
    if (len == 0) return;
    size_t pb = sizeof(uintptr_t);
    size_t w0 = off / pb;
    size_t w1 = (off + len - 1) / pb;
    for (size_t w = w0; w <= w1; w++) {
        GM_SAFE_STORE(&aux[w], 0ULL, __ATOMIC_RELAXED);
    }
}

/* ---- static / constant initialization ------------------------------------------------- */

GM_API void gm_safe_init_statics(const gm_safe_static_desc *descs, size_t n) {
    /* The capability of C's memory is there from the start. */
    gm_safe_free_idx(gm_safe_alloc_idx());
    for (size_t i = 0; i < n; i++) {
        uint64_t h = gm_safe_cap_new((uintptr_t)descs[i].addr, descs[i].size,
                                     descs[i].flags | GM_CAP_STATIC, descs[i].fn_sig);
        *descs[i].handle = h;
        if (descs[i].entry != NULL) {
            gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
            c->entry = (uintptr_t)descs[i].entry;
        }
    }
}

GM_API void gm_safe_init_aux_table(const gm_safe_aux_desc *descs, size_t n) {
    for (size_t i = 0; i < n; i++) {
        uint64_t oh = *descs[i].owner_handle;
        uint64_t th = *descs[i].target_handle;
        if (oh == 0 || th == 0) continue;
        gm_cap *c = gm_safe_slot((uint32_t)(oh & GM_CAP_IDX_MASK));
        if ((descs[i].offset & (sizeof(uintptr_t) - 1)) != 0) continue;
        uint64_t *aux = gm_safe_ensure_aux(c);
        aux[descs[i].offset / sizeof(uintptr_t)] = th;
    }
}

/* The whole accesses, for what a view does not hold. */
GM_API GM_SAFE_COLD void gm_safe_slow_r(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) { (void)gm_safe_check_r(p, len, file, line, col); }
GM_API GM_SAFE_COLD void gm_safe_slow_store(gm_sptr p, const void *src, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_safe_store_bytes(p, src, len, file, line, col);
}
GM_API GM_SAFE_COLD gm_sptr gm_safe_slow_load_ptr(gm_sptr p, const char *file, uint32_t line, uint32_t col) { return gm_safe_load_ptr(p, file, line, col); }
GM_API GM_SAFE_COLD void gm_safe_slow_store_ptr(gm_sptr p, gm_sptr v, const char *file, uint32_t line, uint32_t col) { gm_safe_store_ptr(p, v, file, line, col); }

/* ---- checked memory transfer & strings ------------------------------------------------ */

/* The capabilities of the `n` words at `p`, read from memory of C, to dst[0..n]. */
static void gm_safe_foreign_caps(uintptr_t p, uint64_t *dst, size_t n) {
    for (size_t k = 0; k < n; k++) dst[k] = gm_safe_from_c(GM_LD(void *, p + k * sizeof(uintptr_t)), NULL, 0).cap;
}

GM_API void gm_safe_load_sb(gm_sptr src, uint8_t *dst_b, uint64_t *dst_c, size_t size, size_t nwords,
                            const char *file, uint32_t line, uint32_t col) {
    if (size == 0) return;
    gm_cap *c = gm_safe_check_r(src, size, file, line, col);
    size_t off = (size_t)(src.ptr - c->lo);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, size);
    memcpy(dst_b, (const void *)src.ptr, size);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (gm_safe_is_c(c)) {
        size_t n = size / sizeof(uintptr_t) < nwords ? size / sizeof(uintptr_t) : nwords;
        gm_safe_foreign_caps((uintptr_t)dst_b, dst_c, n);
        for (size_t k = n; k < nwords; k++) dst_c[k] = 0;
        return;
    }
    if (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            dst_c[k] = GM_SAFE_LOAD(&aux[w0 + k], __ATOMIC_RELAXED);
        }
        for (size_t k = full; k < nwords; k++) dst_c[k] = 0;
    } else {
        memset(dst_c, 0, nwords * sizeof(uint64_t));
    }
}

GM_API void gm_safe_store_sb(gm_sptr dst, const uint8_t *src_b, const uint64_t *src_c, size_t size, size_t nwords,
                             const char *file, uint32_t line, uint32_t col) {
    if (size == 0) return;
    gm_cap *c = gm_safe_check_w(dst, size, file, line, col);
    memcpy((void *)dst.ptr, src_b, size);
    size_t off = (size_t)(dst.ptr - c->lo);
    bool aligned = (off & (sizeof(uintptr_t) - 1)) == 0;
    bool any_cap = false;
    if (aligned) {
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            if (src_c[k] != 0) { any_cap = true; break; }
        }
    }
    uint64_t *aux = any_cap ? gm_safe_ensure_aux(c) : GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (aux == NULL) {
        for (size_t k = 0; any_cap && k < size / sizeof(uintptr_t) && k < nwords; k++) gm_safe_expose(src_c[k]);
        return;
    }
    if (aligned) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            GM_SAFE_STORE(&aux[w0 + k], src_c[k], __ATOMIC_RELAXED);
        }
        if (size % sizeof(uintptr_t) != 0) {
            GM_SAFE_STORE(&aux[w0 + full], 0ULL, __ATOMIC_RELAXED);
        }
    } else {
        gm_safe_clear_aux(aux, off, size);
    }
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, size);
}

/* Moves the shadow of `len` bytes from `soff` in `sc` to `doff` in `dc`. */
static void gm_safe_move_caps(gm_cap *dc, size_t doff, gm_cap *sc, size_t soff, size_t len) {
    uint64_t *saux = GM_SAFE_LOAD(&sc->aux, __ATOMIC_ACQUIRE);
    uint64_t *daux = GM_SAFE_LOAD(&dc->aux, __ATOMIC_ACQUIRE);
    if (saux == NULL && daux == NULL) return;
    size_t pb = sizeof(uintptr_t);
    if ((doff & (pb - 1)) != 0 || (soff & (pb - 1)) != 0 || saux == NULL) {
        if (daux != NULL) gm_safe_clear_aux(daux, doff, len);
        return;
    }
    size_t nw = len / pb;
    size_t dw0 = doff / pb;
    size_t sw0 = soff / pb;
    /* Copy capabilities only if any source word in range actually holds one (or dest already has aux). */
    bool any = daux != NULL;
    for (size_t k = 0; !any && k < nw; k++) any = GM_SAFE_LOAD(&saux[sw0 + k], __ATOMIC_RELAXED) != 0;
    if (!any) return;
    if (daux == NULL) daux = gm_safe_ensure_aux(dc);
    if (daux == NULL) {
        for (size_t k = 0; k < nw; k++) gm_safe_expose(GM_SAFE_LOAD(&saux[sw0 + k], __ATOMIC_RELAXED));
        return;
    }
    if (dc == sc && dw0 > sw0) {
        for (size_t k = nw; k > 0; k--) {
            uint64_t v = GM_SAFE_LOAD(&saux[sw0 + k - 1], __ATOMIC_RELAXED);
            GM_SAFE_STORE(&daux[dw0 + k - 1], v, __ATOMIC_RELAXED);
        }
    } else {
        for (size_t k = 0; k < nw; k++) {
            uint64_t v = GM_SAFE_LOAD(&saux[sw0 + k], __ATOMIC_RELAXED);
            GM_SAFE_STORE(&daux[dw0 + k], v, __ATOMIC_RELAXED);
        }
    }
    if ((len & (pb - 1)) != 0) GM_SAFE_STORE(&daux[dw0 + nw], 0ULL, __ATOMIC_RELAXED);
}

/* `pointers`: the elements moved may hold pointers. */
GM_API void gm_safe_memmove(gm_sptr dst, gm_sptr src, size_t len, bool pointers, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *dc = gm_safe_check_w(dst, len, file, line, col);
    gm_cap *sc = gm_safe_check_r(src, len, file, line, col);
    size_t doff = (size_t)(dst.ptr - dc->lo);
    size_t soff = (size_t)(src.ptr - sc->lo);
    if (GM_SAFE_IN_C(sc)) gm_safe_ffi_sync(sc, soff, len);
    memmove((void *)dst.ptr, (const void *)src.ptr, len);
    if (pointers && gm_safe_is_c(sc) && !gm_safe_is_c(dc) && (doff & (sizeof(uintptr_t) - 1)) == 0) {
        gm_safe_foreign_caps(dst.ptr, gm_safe_ensure_aux(dc) + doff / sizeof(uintptr_t), len / sizeof(uintptr_t));
    } else {
        gm_safe_move_caps(dc, doff, sc, soff, len);
    }
    if (GM_SAFE_IN_C(dc)) gm_safe_ffi_stored(dc, doff, len);
}

GM_API uintptr_t gm_safe_cstr_len(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_r(p, 1, file, line, col);
    size_t avail = c->r_size - (size_t)(p.ptr - c->lo);
    const uint8_t *s = (const uint8_t *)p.ptr;
    for (size_t i = 0; i < avail; i++) {
        if (s[i] == 0) return (uintptr_t)i;
    }
    gm_safe_trap_oob(p, c, avail + 1, false, file, line, col);
}

/* ---- checked atomic pointer operations ------------------------------------------------ */

static inline uint64_t gm_safe_atomic_aux_load(uint64_t *aux, size_t off) {
    if (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0) {
        return GM_SAFE_LOAD(&aux[off / sizeof(uintptr_t)], __ATOMIC_SEQ_CST);
    }
    return 0;
}

static inline void gm_safe_atomic_aux_store(uint64_t *aux, size_t off, uint64_t cap) {
    if (aux == NULL) return;
    if ((off & (sizeof(uintptr_t) - 1)) == 0) {
        GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], cap, __ATOMIC_SEQ_CST);
    } else {
        gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
    }
}

static gm_cap *gm_safe_atomic_begin_w(gm_sptr p, gm_sptr v, size_t *off_out, uint64_t **aux_out,
                                      const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    *off_out = off;
    *aux_out = (v.cap != 0 && (off & (sizeof(uintptr_t) - 1)) == 0)
             ? gm_safe_ensure_aux(c) : GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (gm_safe_is_c(c)) gm_safe_expose(v.cap);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
    gm_safe_ptr_lock(p.ptr);
    return c;
}

GM_API gm_sptr gm_safe_atomic_load_ptr(gm_sptr p, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    gm_cap *c = gm_safe_check_r(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
    gm_safe_ptr_lock(p.ptr);
    uintptr_t v = GM_SAFE_LOAD((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t cap = gm_safe_atomic_aux_load(GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE), off);
    gm_safe_ptr_unlock(p.ptr);
    return gm_safe_is_c(c) ? gm_safe_from_c((void *)v, NULL, 0) : (gm_sptr){v, cap};
}

GM_API void gm_safe_atomic_store_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    size_t off;
    uint64_t *aux;
    gm_cap *c = gm_safe_atomic_begin_w(p, v, &off, &aux, file, line, col);
    GM_SAFE_STORE((uintptr_t *)p.ptr, v.ptr, __ATOMIC_SEQ_CST);
    gm_safe_atomic_aux_store(aux, off, v.cap);
    gm_safe_ptr_unlock(p.ptr);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, sizeof(uintptr_t));
}

GM_API gm_sptr gm_safe_atomic_swap_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    size_t off;
    uint64_t *aux;
    gm_cap *c = gm_safe_atomic_begin_w(p, v, &off, &aux, file, line, col);
    uintptr_t old_v = GM_SAFE_LOAD((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t old_c = gm_safe_atomic_aux_load(aux, off);
    GM_SAFE_STORE((uintptr_t *)p.ptr, v.ptr, __ATOMIC_SEQ_CST);
    gm_safe_atomic_aux_store(aux, off, v.cap);
    gm_safe_ptr_unlock(p.ptr);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, sizeof(uintptr_t));
    return gm_safe_is_c(c) ? gm_safe_from_c((void *)old_v, NULL, 0) : (gm_sptr){old_v, old_c};
}

GM_API bool gm_safe_atomic_cas_ptr(gm_sptr p, gm_sptr *exp, gm_sptr des, int ok_ord, int fail_ord,
                                   const char *file, uint32_t line, uint32_t col) {
    (void)ok_ord;
    (void)fail_ord;
    size_t off;
    uint64_t *aux;
    gm_cap *c = gm_safe_atomic_begin_w(p, des, &off, &aux, file, line, col);
    uintptr_t cur_v = GM_SAFE_LOAD((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t cur_c = gm_safe_atomic_aux_load(aux, off);
    bool eq = (cur_v == exp->ptr);
    if (eq) {
        GM_SAFE_STORE((uintptr_t *)p.ptr, des.ptr, __ATOMIC_SEQ_CST);
        gm_safe_atomic_aux_store(aux, off, des.cap);
    } else {
        *exp = (gm_sptr){cur_v, cur_c};
    }
    gm_safe_ptr_unlock(p.ptr);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, sizeof(uintptr_t));
    if (!eq && gm_safe_is_c(c)) *exp = gm_safe_from_c((void *)cur_v, NULL, 0);
    return eq;
}

/* The capability of the block that C has allocated and `a` is in (rt_safe_heap.c), or 0. */
static uint64_t gm_safe_c_block(uintptr_t a);
/* Whether the block of C that `c` is the capability of is still that block, for a pointer to
 * `a` in it; ends the capability if the block is gone. */
static bool gm_safe_c_current(gm_cap *c, uintptr_t a);

/* ---- foreign C boundary marshalling --------------------------------------------------- */

GM_API void *gm_safe_to_c(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    if (GM_SAFE_NO_ADDR(p.ptr) || gm_safe_is_foreign(p)) return (void *)p.ptr;
    if (p.cap == 0) gm_safe_trap_null(p.ptr, file, line, col);
    gm_cap *c = gm_safe_live(p.cap);
    if (c == NULL) gm_safe_trap_uaf(p, 0, false, file, line, col);
    gm_safe_expose(p.cap);
    return (void *)((c->gen_flags & GM_CAP_FUNC) != 0 ? c->lo : p.ptr);
}

GM_API void *gm_safe_to_c_fn(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    if (GM_SAFE_NO_ADDR(p.ptr) || gm_safe_is_foreign(p)) return (void *)p.ptr;
    (void)gm_safe_check_fn(p, 0, file, line, col);
    gm_safe_expose(p.cap);
    return (void *)gm_safe_slot((uint32_t)(p.cap & GM_CAP_IDX_MASK))->lo;
}

/* 2 if address `a` is in the live object `h`, 1 if it is just past its end, else 0. */
static int gm_safe_cap_contains(uint64_t h, uintptr_t a) {
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || (c->gen_flags & GM_CAP_FUNC) != 0 || h == GM_SAFE_FOREIGN_CAP || a < c->lo) return 0;
    size_t d = (size_t)(a - c->lo);
    return d < c->r_size ? 2 : d == c->r_size ? 1 : 0;
}

/* The object among `args` that `a` is in; *end is set to one that it is just past. */
static uint64_t gm_safe_match(uintptr_t a, const gm_sptr *args, size_t nargs, uint64_t *end) {
    for (size_t i = 0; i < nargs; i++) {
        int fit = gm_safe_cap_contains(args[i].cap, a);
        if (fit == 2) return args[i].cap;
        if (fit == 1 && *end == 0) *end = args[i].cap;
    }
    return 0;
}

/* The pointer `raw` from C, with the capability of the object it points to: one of the
 * arguments of the call it comes from or of a call in progress, another that C has seen, or
 * else memory of C. An address in an object is preferred to one past the end of another. */
GM_API gm_sptr gm_safe_from_c(void *raw, const gm_sptr *args, size_t nargs) {
    uintptr_t a = (uintptr_t)raw;
    if (GM_SAFE_NO_ADDR(a)) return (gm_sptr){a, 0};
    uint64_t end = 0;
    uint64_t h = gm_safe_match(a, args, nargs, &end);
    for (gm_safe_ffi_frame *f = gm_safe_ffi_top; h == 0 && f != NULL; f = f->prev) h = gm_safe_match(a, f->args, f->nargs, &end);
    if (h == 0) {
        h = gm_safe_exposed_at(a);
        gm_cap *c = gm_safe_live(h);
        if (c != NULL && (c->gen_flags & GM_CAP_FUNC) != 0) {
            if (a == c->lo) return (gm_sptr){a, h};
            h = 0;
        }
        if (c != NULL && h != 0 && !gm_safe_c_current(c, a)) h = 0;
        if (gm_safe_cap_contains(h, a) != 2) {
            uint64_t b = gm_safe_c_block(a);
            if (b != 0) h = b;
            else if (end != 0) h = end;
        }
    }
    return (gm_sptr){a, h != 0 ? h : GM_SAFE_FOREIGN_CAP};
}

/* Sorts the n pointers `raw` with their capabilities (heapsort: C's comparison callbacks may
 * be what is running). */
static void gm_safe_ffi_sort(uintptr_t *raw, uint64_t *caps, size_t n) {
    size_t start = n / 2, end = n;
    while (end > 1) {
        if (start > 0) {
            start--;
        } else {
            end--;
            uintptr_t r = raw[0];
            uint64_t c = caps[0];
            raw[0] = raw[end];
            caps[0] = caps[end];
            raw[end] = r;
            caps[end] = c;
        }
        size_t i = start;
        uintptr_t r = raw[i];
        uint64_t c = caps[i];
        for (;;) {
            size_t k = 2 * i + 1;
            if (k >= end) break;
            if (k + 1 < end && raw[k + 1] > raw[k]) k++;
            if (raw[k] <= r) break;
            raw[i] = raw[k];
            caps[i] = caps[k];
            i = k;
        }
        raw[i] = r;
        caps[i] = c;
    }
}

/* Memory for a foreign call's records: from the frame while there is room. */
static void *gm_safe_ffi_words(gm_safe_ffi_frame *f, size_t words) {
    if (words <= GM_SAFE_FFI_INLINE_WORDS - f->words_used) {
        void *p = &f->words_inline[f->words_used];
        f->words_used += words;
        return p;
    }
#ifdef GM_FREESTANDING
    return gm_safe_aux_new(words);
#else
    void *p = words <= SIZE_MAX / sizeof(uint64_t) ? GM_LIBC(malloc)(words * sizeof(uint64_t)) : NULL;
    if (p == NULL) gm_trap("out of memory for a foreign call", NULL, 0, 0);
    return p;
#endif
}

static void gm_safe_ffi_words_free(gm_safe_ffi_frame *f, void *p) {
    if (p == NULL || ((uintptr_t)p >= (uintptr_t)f->words_inline && (uintptr_t)p < (uintptr_t)(f->words_inline + GM_SAFE_FFI_INLINE_WORDS))) return;
    gm_safe_aux_free((uint64_t *)p);
}

/* Records words [first, first + n) of `o` as they are now. */
static void gm_safe_ffi_record(gm_safe_ffi_obj *o, size_t first, size_t n) {
    size_t a = first > o->first ? first : o->first;
    size_t b = first + n < o->first + o->count ? first + n : o->first + o->count;
    uint64_t *aux = GM_SAFE_LOAD(&o->cap->aux, __ATOMIC_ACQUIRE);
    for (size_t w = a; w < b; w++) {
        memcpy(&o->raw[w - o->first], (const uint8_t *)o->cap->lo + w * sizeof(uintptr_t), sizeof(uintptr_t));
        o->caps[w - o->first] = aux != NULL ? GM_SAFE_LOAD(&aux[w], __ATOMIC_RELAXED) : 0;
    }
}

/* A pointer that an object of the calls in progress held at address `raw`. */
static uint64_t gm_safe_ffi_find(gm_safe_ffi_frame *f, uintptr_t raw) {
    uint64_t end = 0;
    for (; f != NULL; f = f->prev) {
        for (size_t i = 0; i < f->nobjs; i++) {
            gm_safe_ffi_obj *o = &f->objs[i];
            size_t lo = 0, hi = o->nsorted;
            while (lo < hi) {
                size_t mid = lo + (hi - lo) / 2;
                if (o->sorted_raw[mid] < raw) lo = mid + 1;
                else hi = mid;
            }
            for (; lo < o->nsorted && o->sorted_raw[lo] == raw; lo++) {
                int fit = gm_safe_cap_contains(o->sorted_caps[lo], raw);
                if (fit == 2 || (fit == 0 && gm_safe_live(o->sorted_caps[lo]) != NULL)) return o->sorted_caps[lo];
                if (fit == 1 && end == 0) end = o->sorted_caps[lo];
            }
        }
    }
    return end;
}

/* C may have moved the pointers of `o`: gives the words [first, first + n) the capabilities
 * of what they point to now. */
static void gm_safe_ffi_sync_obj(gm_safe_ffi_frame *f, gm_safe_ffi_obj *o, size_t first, size_t n) {
    size_t a = first > o->first ? first : o->first;
    size_t b = first + n < o->first + o->count ? first + n : o->first + o->count;
    uint64_t *aux = GM_SAFE_LOAD(&o->cap->aux, __ATOMIC_ACQUIRE);
    for (size_t w = a; w < b; w++) {
        uintptr_t raw;
        memcpy(&raw, (const uint8_t *)o->cap->lo + w * sizeof(uintptr_t), sizeof raw);
        if (raw == o->raw[w - o->first]) continue;
        uint64_t cur = aux != NULL ? GM_SAFE_LOAD(&aux[w], __ATOMIC_RELAXED) : 0;
        uint64_t h = 0;
        if (!GM_SAFE_NO_ADDR(raw)) {
            h = gm_safe_ffi_find(f, raw);
            if (gm_safe_cap_contains(h, raw) != 2 && gm_safe_cap_contains(cur, raw) == 2) h = cur;
            if (h == 0) h = gm_safe_from_c((void *)raw, NULL, 0).cap;
        }
        if (h != cur) {
            if (aux == NULL) aux = gm_safe_ensure_aux(o->cap);
            GM_SAFE_STORE(&aux[w], h, __ATOMIC_RELAXED);
        }
        o->raw[w - o->first] = raw;
        o->caps[w - o->first] = h;
    }
}

/* Gamma code that C called reads (sync) or has written (stored) `len` bytes at `off` of `c`. */
GM_API void gm_safe_ffi_sync(gm_cap *c, size_t off, size_t len) {
    size_t first = off / sizeof(uintptr_t), n = (off + len - 1) / sizeof(uintptr_t) - first + 1;
    for (gm_safe_ffi_frame *f = gm_safe_ffi_top; f != NULL; f = f->prev) {
        for (size_t i = 0; i < f->nobjs; i++) {
            if (f->objs[i].cap == c) gm_safe_ffi_sync_obj(f, &f->objs[i], first, n);
        }
    }
}

GM_API void gm_safe_ffi_stored(gm_cap *c, size_t off, size_t len) {
    size_t first = off / sizeof(uintptr_t), n = (off + len - 1) / sizeof(uintptr_t) - first + 1;
    for (gm_safe_ffi_frame *f = gm_safe_ffi_top; f != NULL; f = f->prev) {
        for (size_t i = 0; i < f->nobjs; i++) {
            if (f->objs[i].cap == c) gm_safe_ffi_record(&f->objs[i], first, n);
        }
    }
}

/* How much of an array of a type that holds pointers C is taken to put pointers in, or to
 * follow them in, if the program has not put any there. */
#define GM_SAFE_FFI_SOME 4096

/* Starts a foreign call with the pointers `args`, whose memory it may change as `effect`
 * says (GM_FFI_*). The pointers it may move are recorded, so that their capabilities can
 * follow them (gm_safe_ffi_sync): when the call ends, or before Gamma code that C calls
 * meanwhile reads them. */
GM_API void gm_safe_ffi_begin(gm_safe_ffi_frame *f, const gm_sptr *args, const size_t *effect, size_t nargs) {
    f->args = args;
    f->nargs = nargs;
    f->objs = f->objs_inline;
    f->nobjs = 0;
    f->words_used = 0;
    for (size_t i = 0; i < nargs; i++) {
        size_t e = effect[i], range = e | 3;
        gm_cap *c = e != GM_FFI_NONE ? gm_safe_live(args[i].cap) : NULL;
        if (c == NULL || (c->gen_flags & (GM_CAP_FUNC | GM_CAP_FOREIGN)) != 0) continue;
        size_t from = args[i].ptr - c->lo;
        if (from >= c->orig_size) continue;
        size_t left = c->orig_size - from;
        bool pointers = (e & GM_FFI_PTRS) != 0;
        uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
        size_t some = range / 4 < left ? range / 4 : left;
        if (some > GM_SAFE_FFI_SOME) some = GM_SAFE_FFI_SOME;
        if (pointers && aux != NULL) {
            /* C can follow them, and hand them back. */
            for (size_t w = gm_safe_aux_words(from); w < (from + some) / sizeof(uintptr_t); w++) gm_safe_expose(GM_SAFE_LOAD(&aux[w], __ATOMIC_RELAXED));
        }
        if ((e & GM_FFI_CONST) != 0 || (c->gen_flags & GM_CAP_READONLY) != 0) continue;
        /* Memory that has held no pointer, and is not of a type that does. */
        if (aux == NULL && !pointers) continue;
        size_t len = range != SIZE_MAX ? (range / 4 < left ? range / 4 : left) : aux != NULL ? left : some;
        size_t first = gm_safe_aux_words(from), end = (from + len) / sizeof(uintptr_t);
        if (end <= first) continue;
        if (f->objs == f->objs_inline && f->nobjs == GM_SAFE_FFI_INLINE_OBJS) {
            f->objs = (gm_safe_ffi_obj *)gm_safe_ffi_words(f, nargs * (sizeof(gm_safe_ffi_obj) / sizeof(uint64_t) + 1));
            memcpy(f->objs, f->objs_inline, sizeof f->objs_inline);
        }
        gm_safe_ffi_obj *o = &f->objs[f->nobjs];
        *o = (gm_safe_ffi_obj){.cap = c, .first = first, .count = end - first};
        o->nested = GM_SAFE_IN_C(c);
        if (o->nested) gm_safe_ffi_sync(c, first * sizeof(uintptr_t), o->count * sizeof(uintptr_t));
        else GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_IN_C, __ATOMIC_ACQ_REL);
        o->caps = (uint64_t *)gm_safe_ffi_words(f, o->count);
        o->raw = (uintptr_t *)gm_safe_ffi_words(f, (o->count * sizeof(uintptr_t) + sizeof(uint64_t) - 1) / sizeof(uint64_t));
        gm_safe_ffi_record(o, first, o->count);
        size_t held = 0;
        for (size_t k = 0; k < o->count; k++) held += o->caps[k] != 0;
        if (held != 0) {
            o->sorted_caps = (uint64_t *)gm_safe_ffi_words(f, held);
            o->sorted_raw = (uintptr_t *)gm_safe_ffi_words(f, (held * sizeof(uintptr_t) + sizeof(uint64_t) - 1) / sizeof(uint64_t));
            for (size_t k = 0; k < o->count; k++) {
                if (o->caps[k] == 0) continue;
                o->sorted_raw[o->nsorted] = o->raw[k];
                o->sorted_caps[o->nsorted++] = o->caps[k];
            }
            bool in_order = true;
            for (size_t k = 1; k < held; k++) in_order = in_order && o->sorted_raw[k - 1] <= o->sorted_raw[k];
            if (!in_order) gm_safe_ffi_sort(o->sorted_raw, o->sorted_caps, held);
        }
        f->nobjs++;
    }
    f->prev = gm_safe_ffi_top;
    gm_safe_ffi_top = f;
    gm_safe_sys_begin(args, nargs);
}

GM_API void gm_safe_ffi_end(gm_safe_ffi_frame *f) {
#ifdef GM_SAFE_THREADS
    if (gm_safe_me.registered) gm_safe_online(&gm_safe_me);
#endif
    for (size_t i = 0; i < f->nobjs; i++) {
        gm_safe_ffi_obj *o = &f->objs[i];
        /* (A callback may have freed it.) */
        if ((GM_SAFE_LOAD(&o->cap->gen_flags, __ATOMIC_ACQUIRE) & GM_CAP_FREED) == 0) gm_safe_ffi_sync_obj(f, o, o->first, o->count);
    }
    gm_safe_ffi_top = f->prev;
    for (size_t i = 0; i < f->nobjs; i++) {
        gm_safe_ffi_obj *o = &f->objs[i];
        bool freed = (GM_SAFE_LOAD(&o->cap->gen_flags, __ATOMIC_ACQUIRE) & GM_CAP_FREED) != 0;
        if (o->nested) {
            if (!freed) gm_safe_ffi_stored(o->cap, o->first * sizeof(uintptr_t), o->count * sizeof(uintptr_t));
        } else {
            GM_SAFE_AND(&o->cap->gen_flags, ~(uint64_t)GM_CAP_IN_C, __ATOMIC_ACQ_REL);
        }
        gm_safe_ffi_words_free(f, o->caps);
        gm_safe_ffi_words_free(f, o->raw);
        gm_safe_ffi_words_free(f, o->sorted_caps);
        gm_safe_ffi_words_free(f, o->sorted_raw);
    }
    if (f->objs != f->objs_inline) gm_safe_ffi_words_free(f, f->objs);
#ifdef GM_SAFE_THREADS
    for (size_t i = 0; i < f->nargs; i++) gm_safe_unpin(f->args[i].cap);
#endif
}

GM_API void gm_safe_refresh_out_ptr(gm_sptr out_p, const gm_sptr *args, size_t nargs) {
    uint64_t h = out_p.cap;
    if (h == 0) return;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0) return;
    uintptr_t off = out_p.ptr - c->lo;
    if (off > c->w_size || sizeof(uintptr_t) > c->w_size - off || (off & (sizeof(uintptr_t) - 1)) != 0) return;
    uintptr_t raw = 0;
    memcpy(&raw, (const void *)out_p.ptr, sizeof raw);
    if (raw == 0) {
        uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
        if (aux != NULL) GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], 0ULL, __ATOMIC_RELAXED);
        return;
    }
    gm_sptr sp = gm_safe_from_c((void *)raw, args, nargs);
    if (gm_safe_is_c(c)) return;
    if (sp.cap != 0) {
        uint64_t *aux = gm_safe_ensure_aux(c);
        GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], sp.cap, __ATOMIC_RELAXED);
    }
}

/* Validates a slice of strings (e.g., argv/env passed to gm_proc_launch) and checks every
 * element's capability before the OS sees the pointers. */
GM_API void gm_safe_check_str_slice(gm_sptr s, size_t count, const char *file, uint32_t line, uint32_t col) {
    if (count == 0) return;
    size_t stride = 2 * sizeof(uintptr_t);
    gm_cap *c = gm_safe_check_r(s, gm_safe_bytes(count, stride), file, line, col);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    size_t off = (size_t)(s.ptr - c->lo);
    bool aligned = (off & (sizeof(uintptr_t) - 1)) == 0;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *elem = (const uint8_t *)s.ptr + i * stride;
        uintptr_t sp = GM_LD(uintptr_t, elem);
        uintptr_t sl = GM_LD(uintptr_t, elem + sizeof(uintptr_t));
        if (sl == 0) continue;
        uint64_t sc = (aux != NULL && aligned)
                    ? GM_SAFE_LOAD(&aux[(off + i * stride) / sizeof(uintptr_t)], __ATOMIC_RELAXED) : 0;
        gm_safe_check_r((gm_sptr){sp, sc}, sl, file, line, col);
    }
}

/* ---- safe heap (replaces plain gm_heap_* in Safe mode) -------------------------------- */

#ifndef GM_FREESTANDING
GM_API gm_sptr gm_safe_heap_alloc(size_t size, size_t align) {
    if (align == 0) align = 1;
    if (size > SIZE_MAX - align - sizeof(void *) || (uint64_t)size >= ((uint64_t)1 << 47)) {
        return (gm_sptr){0, 0};
    }
    if (align <= _Alignof(max_align_t)) {
        /* malloc's own alignment will do. */
        bool room = size >= sizeof(uintptr_t) && size <= GM_SAFE_ROOM_MAX && align >= sizeof(uintptr_t);
        size_t at = gm_safe_room_offset(size), words = room ? gm_safe_aux_words(size) : 0;
        uint8_t *block = (uint8_t *)GM_LIBC(malloc)(room ? at + words * sizeof(uint64_t) : size > 0 ? size : 1);
        if (block == NULL) return (gm_sptr){0, 0};
        if (room) memset(block + at, 0, words * sizeof(uint64_t));
        return (gm_sptr){(uintptr_t)block, gm_safe_cap_new((uintptr_t)block, size, GM_CAP_HEAP | (room ? GM_CAP_ROOM : 0), (uint64_t)(uintptr_t)block)};
    }
    uint8_t *raw = (uint8_t *)GM_LIBC(malloc)((size > 0 ? size : 1) + align + sizeof(void *));
    if (raw == NULL) return (gm_sptr){0, 0};
    uintptr_t a = ((uintptr_t)raw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint64_t h = gm_safe_cap_new(a, size, GM_CAP_HEAP, (uint64_t)(uintptr_t)raw);
    return (gm_sptr){a, h};
}

/* ---- pieces of a block ----
 * An allocator that cuts one block into many objects gives each a capability of its own, with
 * its own bounds and lifetime. The pieces of a block are in a list, and end with it at the
 * latest. A piece's memory may be handed out again as soon as the piece ends, without waiting
 * for other threads: it stays part of the block, so an access that is late by a race cannot
 * leave the memory of the allocator. */
#define GM_SAFE_NO_PARTS 0xffffffffu    /* the block has ended: it gets no more pieces */
#define GM_SAFE_PART_NEXT(c) ((uint32_t)(c)->extra)

static void gm_safe_end_parts(gm_cap *whole, uint32_t then);

/* Ends the piece `idx` (and its pieces); false if it had ended. */
static bool gm_safe_end_part(gm_cap *c, uint32_t idx) {
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    while ((gf & GM_CAP_FREED) == 0 && !GM_SAFE_CAS(&c->gen_flags, &gf, (gf & ~(uint64_t)GM_CAP_LIVE) | (uint64_t)GM_CAP_FREED)) {}
    if ((gf & GM_CAP_FREED) != 0) return false;
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
    if ((gf & GM_CAP_EXPOSED) != 0) gm_safe_unexpose((gf & GM_CAP_GEN_MASK) | idx, c->lo);
    gm_safe_end_parts(c, GM_SAFE_NO_PARTS);
    return true;
}

/* Ends the pieces of `whole`, whose list is `then` from here on. */
static void gm_safe_end_parts(gm_cap *whole, uint32_t then) {
    uint32_t i = __atomic_exchange_n(&whole->parts, then, __ATOMIC_ACQ_REL);
    while (i != 0 && i != GM_SAFE_NO_PARTS) {
        gm_cap *c = gm_safe_slot(i);
        uint32_t next = GM_SAFE_PART_NEXT(c);
        (void)gm_safe_end_part(c, i);
        gm_safe_retire(i, NULL, NULL, 0);
        i = next;
    }
}

/* The `size` bytes at `p`, inside a heap block, as an object of their own. (In a block of
 * another kind, such as a buffer that is a local, they stay part of the block.) */
GM_API gm_sptr gm_safe_heap_part(gm_sptr p, size_t size, const char *file, uint32_t line, uint32_t col) {
    uint32_t in = (uint32_t)(p.cap & GM_CAP_IDX_MASK);
    gm_cap *whole = gm_safe_slot(in);
    uint64_t gf = GM_SAFE_LOAD(&whole->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_HEAP | GM_CAP_PART)) == 0) return p;
    size_t off = (size_t)(p.ptr - whole->lo), all = whole->w_size;
    if (off > all || size > all - off || off % sizeof(uintptr_t) != 0) return p;
    uint64_t h = gm_safe_cap_new(p.ptr, size, GM_CAP_PART, 0);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK), first = GM_SAFE_LOAD(&whole->parts, __ATOMIC_RELAXED);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t *aux = GM_SAFE_LOAD(&whole->aux, __ATOMIC_ACQUIRE);
    if (aux != NULL) c->aux = aux + off / sizeof(uintptr_t);
    do {
        if (first == GM_SAFE_NO_PARTS) gm_trap("safe memory error: allocation from a freed block", file, line, col);
        c->extra = ((uint64_t)in << 32) | first;
    } while (!__atomic_compare_exchange_n(&whole->parts, &first, idx, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED));
    return (gm_sptr){p.ptr, h};
}

/* Ends the piece at `p`, if it is one. */
GM_API void gm_safe_heap_part_end(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    uint32_t idx = (uint32_t)(p.cap & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    bool ended = ((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FREED) != 0;
    if (!ended && (gf & GM_CAP_PART) == 0) return;
    if (ended || !gm_safe_end_part(c, idx)) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: double free of heap block 0x%llx", (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    /* The newest piece leaves the list at once; the others when the list ends. */
    uint32_t next = GM_SAFE_PART_NEXT(c), at = idx;
    if (__atomic_compare_exchange_n(&gm_safe_slot((uint32_t)(c->extra >> 32))->parts, &at, next, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
        gm_safe_retire(idx, NULL, NULL, 0);
    }
}

/* Ends all pieces of the block at `whole`. */
GM_API void gm_safe_heap_parts_end(gm_sptr whole, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(whole, 1, file, line, col);
    if ((c->gen_flags & (GM_CAP_HEAP | GM_CAP_PART)) != 0) gm_safe_end_parts(c, 0);
}

GM_API void gm_safe_heap_free(gm_sptr p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    (void)size;
    (void)align;
    if (p.ptr == 0 && p.cap == 0) return;
    if (p.cap == 0) {
        gm_trap("safe memory error: invalid free of pointer without capability", file, line, col);
    }
    uint32_t idx = (uint32_t)(p.cap & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FREED) != 0) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: double free of heap block 0x%llx",
                 (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    if ((gf & GM_CAP_HEAP) == 0) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: invalid free of non-heap pointer 0x%llx",
                 (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    if (p.ptr != c->lo) {
        char msg[192];
        snprintf(msg, sizeof msg, "safe memory error: invalid free of interior pointer 0x%llx (block starts at 0x%llx)",
                 (unsigned long long)p.ptr, (unsigned long long)c->lo);
        gm_trap(msg, file, line, col);
    }
    /* (Another thread may be freeing it too, or exposing it to C.) */
    while ((gf & GM_CAP_FREED) == 0 && !GM_SAFE_CAS(&c->gen_flags, &gf, (gf & ~(uint64_t)GM_CAP_LIVE) | (uint64_t)GM_CAP_FREED)) {}
    if ((gf & GM_CAP_FREED) != 0) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: double free of heap block 0x%llx",
                 (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
    if (GM_SAFE_LOAD(&c->parts, __ATOMIC_RELAXED) != 0) gm_safe_end_parts(c, GM_SAFE_NO_PARTS);
    else GM_SAFE_STORE(&c->parts, GM_SAFE_NO_PARTS, __ATOMIC_RELAXED);
    void *raw = (void *)(uintptr_t)c->extra;
    c->extra = 0;
    uint64_t *aux = __atomic_exchange_n(&c->aux, NULL, __ATOMIC_ACQ_REL);
    if ((gf & GM_CAP_ROOM) != 0) aux = NULL;
    if ((gf & GM_CAP_EXPOSED) != 0) gm_safe_unexpose(p.cap, c->lo);
    gm_safe_retire(idx, raw, aux, c->orig_size + (aux != NULL ? gm_safe_aux_words(c->orig_size) * sizeof(uint64_t) : 0));
}

GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align) {
    /* Never remap in place in Safe mode: growing allocates a fresh capability and frees
     * the old one, so stale pointers into the old buffer trap. */
    (void)p; (void)old_sz; (void)new_sz; (void)align;
    return (gm_sptr){0, 0};
}
#else
GM_API gm_sptr gm_safe_heap_alloc(size_t size, size_t align) {
    (void)size; (void)align;
    return (gm_sptr){0, 0};
}
GM_API void gm_safe_heap_free(gm_sptr p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    (void)p; (void)size; (void)align; (void)file; (void)line; (void)col;
}
GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align) {
    (void)p; (void)old_sz; (void)new_sz; (void)align;
    return (gm_sptr){0, 0};
}
GM_API gm_sptr gm_safe_heap_part(gm_sptr p, size_t size, const char *file, uint32_t line, uint32_t col) {
    (void)size; (void)file; (void)line; (void)col;
    return p;
}
GM_API void gm_safe_heap_part_end(gm_sptr p, const char *file, uint32_t line, uint32_t col) { (void)p; (void)file; (void)line; (void)col; }
GM_API void gm_safe_heap_parts_end(gm_sptr whole, const char *file, uint32_t line, uint32_t col) { (void)whole; (void)file; (void)line; (void)col; }
#endif /* GM_FREESTANDING */

#endif /* GM_SAFE */
/* ---- the memory that C allocates (Safe builds, §18.7) -----------------------------------
 *
 * The program sees the blocks that C allocates and frees. It passes the requests on to the C
 * library's heap (rt_c_heap.c) and remembers where the blocks are, so that a pointer into one
 * that comes to Gamma code (gm_safe_from_c) gets a capability of its own, which has the block's
 * bounds and ends when C frees it. Memory of C that is no such block (its variables, what it
 * maps itself), and every one on other systems, has the capability of all of C's memory.
 *
 * How the requests come here (at the end of this file) depends on the system. With an ELF libc
 * the program's definition of `malloc` and its relatives comes before libc's, for shared
 * libraries too. On macOS a zone of the program becomes the default one, from which every
 * library allocates. On Windows the program's definition counts for the C code linked into it;
 * a DLL uses its own C library directly, and may free a block unseen.
 *
 * Where the blocks are is in a map with two bits for each 16 bytes of the address space: a
 * block that is in use starts there, one that Gamma code has seen does, or the last one has
 * ended. (Blocks are apart far enough for an end of their own: gm_ch_request asks the heap for
 * as much.) So a look at the map tells whether an address is in a block
 * without a look at the block, which another thread may be freeing. The size asked for is in
 * the block's last word, which C may write over (it may use what malloc_usable_size reports),
 * so it is kept mixed with the address: then the usable size counts. The runtime's own
 * memory, and Gamma's heap, come from the C library's heap directly and are not in the map. */

#ifdef GM_SAFE
#ifdef GM_SAFE_C_HEAP

#ifndef _WIN32
#include <sys/mman.h>
#endif

/* The map: a table for each 4 GiB of addresses in which a block has been, in 64-bit words for
 * 512 bytes each. `some` has a bit for each word that has ever had a mark in it, and `any`
 * one for each word of `some`, which find the start of a large block. */
#define GM_CH_REGION_BITS 32
#define GM_CH_REGIONS ((size_t)1 << (47 - GM_CH_REGION_BITS))
#define GM_CH_WORDS ((size_t)1 << (GM_CH_REGION_BITS - 9))
typedef struct {
    uint64_t blocks[GM_CH_WORDS];
    uint64_t some[GM_CH_WORDS / 64];
    uint64_t any[GM_CH_WORDS / 64 / 64];
} gm_ch_region;
static gm_ch_region *gm_ch_regions[GM_CH_REGIONS];

#define GM_CH_START 1ULL
#define GM_CH_END 2ULL
#define GM_CH_SEEN 3ULL                 /* a start */
#define GM_CH_SHIFT(a) ((int)((a) >> 4 & 31) * 2)

static gm_ch_region *gm_ch_region_at(uintptr_t a) {
    size_t i = a >> GM_CH_REGION_BITS;
    return i < GM_CH_REGIONS ? __atomic_load_n(&gm_ch_regions[i], __ATOMIC_ACQUIRE) : NULL;
}

static __attribute__((noinline, cold)) gm_ch_region *gm_ch_region_new(uintptr_t a) {
    size_t i = a >> GM_CH_REGION_BITS;
    if (i >= GM_CH_REGIONS) return NULL;
    int saved = errno;
#ifdef _WIN32
    void *m = VirtualAlloc(NULL, sizeof(gm_ch_region), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void *m = mmap(NULL, sizeof(gm_ch_region), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (m == MAP_FAILED) m = NULL;
#endif
    errno = saved;
    if (m == NULL) return NULL;
    gm_ch_region *none = NULL;
    if (__atomic_compare_exchange_n(&gm_ch_regions[i], &none, (gm_ch_region *)m, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return (gm_ch_region *)m;
#ifdef _WIN32
    VirtualFree(m, 0, MEM_RELEASE);
#else
    munmap(m, sizeof(gm_ch_region));
#endif
    return none;
}

static inline uint64_t *gm_ch_word(gm_ch_region *r, uintptr_t a) { return &r->blocks[(a & (((uintptr_t)1 << GM_CH_REGION_BITS) - 1)) >> 9]; }
static inline size_t *gm_ch_size_at(uintptr_t a) { return (size_t *)(a + GM_LIBC(usable)((void *)a) - sizeof(size_t)); }
static inline size_t gm_ch_mix(uintptr_t a, size_t n) { return n ^ (size_t)(a * 0x9e3779b97f4a7c15ULL); }

/* The size C asked for of the block at `a`. */
static size_t gm_ch_size(uintptr_t a) {
    size_t all = GM_LIBC(usable)((void *)a), n = gm_ch_mix(a, *gm_ch_size_at(a));
    return n <= all - sizeof(size_t) && all - n <= all / 4 + 65536 ? n : all;
}

static inline uint64_t gm_ch_mark(uintptr_t a) {
    gm_ch_region *r = gm_ch_region_at(a);
    return r != NULL ? __atomic_load_n(gm_ch_word(r, a), __ATOMIC_ACQUIRE) >> GM_CH_SHIFT(a) & 3 : 0;
}

/* Sets the bits `marks` of the word of `a`. */
static inline bool gm_ch_set(uintptr_t a, uint64_t marks) {
    gm_ch_region *r = gm_ch_region_at(a);
    if (__builtin_expect(r == NULL, 0) && (r = gm_ch_region_new(a)) == NULL) return false;
    uint64_t *w = gm_ch_word(r, a);
    if (__atomic_fetch_or(w, marks, __ATOMIC_ACQ_REL) == 0) {
        size_t i = (size_t)(w - r->blocks);
        uint64_t bit = 1ULL << (i % 64);
        if ((__atomic_load_n(&r->some[i / 64], __ATOMIC_RELAXED) & bit) == 0) {
            __atomic_fetch_or(&r->some[i / 64], bit, __ATOMIC_RELAXED);
            __atomic_fetch_or(&r->any[i / 64 / 64], 1ULL << (i / 64 % 64), __ATOMIC_RELEASE);
        }
    }
    return true;
}

static inline uint64_t gm_ch_clear(uintptr_t a) {
    gm_ch_region *r = gm_ch_region_at(a);
    int s = GM_CH_SHIFT(a);
    return r != NULL ? __atomic_fetch_and(gm_ch_word(r, a), ~(3ULL << s), __ATOMIC_ACQ_REL) >> s & 3 : 0;
}

/* Where the end of a block of `n` bytes at `a` is marked. */
static inline uintptr_t gm_ch_end(uintptr_t a, size_t n) { return a + (n == 0 ? 16 : (n + 15) & ~(size_t)15); }

#ifdef _WIN32
/* Forgets the block that started at `a`, whose memory may be gone. The mark of its end may be
 * gone too, to a new block there. If it is not, it does no harm: an end without a start before
 * it only says that what follows is in no block, and a new block there clears it. */
static void gm_ch_forget(uintptr_t a) { (void)gm_ch_clear(a); }

__attribute__((returns_twice)) void NTAPI RtlCaptureContext(PCONTEXT);

/* Whether a block of the C library's heap starts at `a` now, and the size C asked for: a DLL
 * may have freed the one that did. What was the heap's header of it can still be there, inside
 * another block or a free one, and be good enough for HeapValidate, but not for HeapSize, which
 * then reads anywhere. */
static __attribute__((noinline)) bool gm_ch_look(uintptr_t a, size_t *size) {
    HANDLE heap = gm_cl()->heap != NULL ? (HANDLE)gm_cl()->heap() : GetProcessHeap();
    gm_heap_probe = GM_HEAP_ASKS_VALID;
    bool ok = HeapValidate(heap, 0, (const void *)a) != 0;
    gm_heap_probe = GM_HEAP_ASKS_NOTHING;
    if (!ok) return false;
    CONTEXT back;
    gm_heap_back = &back;
    RtlCaptureContext(&back);
    /* (Here for the second time after a fault.) */
    if (gm_heap_probe == GM_HEAP_FAILED) {
        gm_heap_probe = GM_HEAP_ASKS_NOTHING;
        return false;
    }
    gm_heap_probe = GM_HEAP_ASKS_SIZE;
    size_t n = GM_LIBC(usable)((void *)a);
    ok = n != (size_t)-1;
    if (ok) *size = n < 2 * sizeof(size_t) ? n : gm_ch_size(a);
    gm_heap_probe = GM_HEAP_ASKS_NOTHING;
    return ok;
}

/* Whether a DLL seems to have a block at `a`, which is in the one at `lo` as far as the map
 * tells. It is not certain, for a block may have what was a header in it. */
static bool gm_ch_hidden(uintptr_t a, uintptr_t lo) {
    size_t size;
    return a != lo && a % 16 == 0 && gm_ch_look(a, &size);
}

static uintptr_t gm_ch_find(uintptr_t a);

/* Forgets the blocks that started or ended from `a` to `end`, where a new one is, and one that
 * started before `a` and did not end there. (The new one's end is in the memory it has, so a
 * start there is an old block's too.) */
static void gm_ch_wipe(uintptr_t a, uintptr_t end) {
    uintptr_t before = gm_ch_find(a - 1);
    if (before != 0) gm_ch_forget(before);
    for (uintptr_t at = a; at <= end;) {
        gm_ch_region *r = gm_ch_region_at(at);
        if (r == NULL) return;
        if (__atomic_load_n(gm_ch_word(r, at), __ATOMIC_ACQUIRE) >> GM_CH_SHIFT(at) == 0) {
            at = (at | 511) + 1;
            continue;
        }
        (void)gm_ch_clear(at);
        at += 16;
    }
}
#endif

/* What the heap is asked for when C asks for `n` bytes: room for the word with the size, and
 * for the end to be before the next block's start. (glibc keeps a word before each block.) */
static inline size_t gm_ch_request(size_t n) {
#ifdef __GLIBC__
    return n + sizeof(size_t);
#else
    return gm_ch_end(0, n) + 16;
#endif
}

/* The block of `n` bytes at `p`, which has gm_ch_request(n), is C's. */
static inline void *gm_ch_add(void *p, size_t n) {
    uintptr_t a = (uintptr_t)p, end = gm_ch_end(a, n);
    if (p == NULL) return NULL;
#ifdef _WIN32
    gm_ch_wipe(a, end);
#endif
    *gm_ch_size_at(a) = gm_ch_mix(a, n);
    if (a >> 9 == end >> 9) (void)gm_ch_set(a, GM_CH_START << GM_CH_SHIFT(a) | GM_CH_END << GM_CH_SHIFT(end));
    else if (gm_ch_set(end, GM_CH_END << GM_CH_SHIFT(end)) && !gm_ch_set(a, GM_CH_START << GM_CH_SHIFT(a))) (void)gm_ch_clear(end);
    return p;
}

/* The block at `a` is C's no more; whether it was, and whether Gamma code has seen it. */
static inline uint64_t gm_ch_remove(uintptr_t a) {
    if ((gm_ch_mark(a) & GM_CH_START) == 0) return 0;
    uintptr_t end = gm_ch_end(a, gm_ch_size(a)), last = a + GM_LIBC(usable)((void *)a);
    /* The size may be lost. On Windows there may be no end either: a DLL has freed the block
     * that started here and allocated this one. An end past this block is another one's. */
    if (gm_ch_mark(end) != GM_CH_END) for (end = a + 16; end <= last && gm_ch_mark(end) != GM_CH_END; end += 16) {}
    uint64_t was = gm_ch_clear(a);
    if (end <= last) (void)gm_ch_clear(end);
    return was;
}

/* The start of the block that `a` is in, up to 15 bytes past its end; 0 if there is none. */
static uintptr_t gm_ch_find(uintptr_t a) {
    uint64_t mask = ~0ULL >> (62 - GM_CH_SHIFT(a));
    for (uintptr_t at = a;;) {
        gm_ch_region *r = gm_ch_region_at(at);
        if (r == NULL) return 0;
        uintptr_t base = at >> GM_CH_REGION_BITS << GM_CH_REGION_BITS;
        size_t i = (size_t)(gm_ch_word(r, at) - r->blocks);
        for (;;) {
            uint64_t w = __atomic_load_n(&r->blocks[i], __ATOMIC_ACQUIRE) & mask;
            if (w != 0) {
                int g = (63 - __builtin_clzll(w)) / 2;
                return (w >> g * 2 & GM_CH_START) != 0 ? base + (i << 9) + ((uintptr_t)g << 4) : 0;
            }
            mask = ~0ULL;
            /* The last word before this one that has ever had a mark. */
            size_t j = i / 64;
            uint64_t s = __atomic_load_n(&r->some[j], __ATOMIC_ACQUIRE) & ((1ULL << (i % 64)) - 1);
            if (s == 0) {
                size_t k = j / 64;
                uint64_t t = __atomic_load_n(&r->any[k], __ATOMIC_ACQUIRE) & ((1ULL << (j % 64)) - 1);
                while (t == 0 && k > 0) t = __atomic_load_n(&r->any[--k], __ATOMIC_ACQUIRE);
                if (t == 0) break;
                j = k * 64 + (size_t)(63 - __builtin_clzll(t));
                s = __atomic_load_n(&r->some[j], __ATOMIC_ACQUIRE);
                if (s == 0) return 0;
            }
            i = j * 64 + (size_t)(63 - __builtin_clzll(s));
        }
        /* The block may start in the region before. */
        if (base == 0) return 0;
        at = base - 1;
    }
}

/* The capability of the block of C that `a` is in, or just past the end of; 0 if it is in
 * none that is known. */
static uint64_t gm_safe_c_block(uintptr_t a) {
    uintptr_t lo = gm_ch_find(a % 16 == 0 && gm_ch_mark(a) == GM_CH_END ? a - 1 : a);
    if (lo == 0) return 0;
    size_t size;
#ifdef _WIN32
    if (!gm_ch_look(lo, &size)) {
        gm_ch_forget(lo);
        return 0;
    }
    if (gm_ch_hidden(a, lo)) return 0;
#else
    size = gm_ch_size(lo);
#endif
    if (a - lo > size) return 0;
    uint64_t h = gm_safe_cap_new(lo, size, GM_CAP_FOREIGN | GM_CAP_EXPOSED, lo);
    uint64_t *w = gm_ch_word(gm_ch_region_at(lo), lo), old = __atomic_load_n(w, __ATOMIC_ACQUIRE);
    int s = GM_CH_SHIFT(lo);
    /* C frees a block that is seen under the lock (gm_ch_free_seen). */
    gm_rt_acquire();
    while ((old >> s & 3) == GM_CH_START && !__atomic_compare_exchange_n(w, &old, old | GM_CH_SEEN << s, 1, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {}
    bool mine = (old >> s & 3) == GM_CH_START && gm_safe_expose_locked(lo, size, h);
    gm_rt_release();
    if (mine) return h;
    /* Another thread was first, or the block is gone. */
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    c->r_size = c->w_size = 0;
    GM_SAFE_STORE(&c->gen_flags, (h & GM_CAP_GEN_MASK) | GM_CAP_FREED, __ATOMIC_RELEASE);
    gm_safe_free_idx((uint32_t)(h & GM_CAP_IDX_MASK));
    return (old >> s & 3) == GM_CH_SEEN ? gm_safe_exposed_at(a) : 0;
}

/* C frees the block at `p`, which Gamma code has seen: pointers to it are dead, and the heap
 * gets the memory once no thread can be using it (or never, if it `has` it already). */
static __attribute__((noinline)) void gm_ch_free_seen(void *p, bool has) {
    uintptr_t lo = (uintptr_t)p;
    gm_rt_acquire();
    uint32_t i = *gm_safe_xfind(lo);
    uint64_t h = i != 0 ? gm_safe_xs[i].h : 0;
    gm_rt_release();
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || (GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_FOREIGN) == 0) {
        if (!has) GM_LIBC(free)(p);
        return;
    }
    uint64_t gf = GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_FREED, __ATOMIC_SEQ_CST);
    if ((gf & GM_CAP_FREED) != 0) return;
    size_t size = c->orig_size;
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
    gm_safe_unexpose(h, lo);
    int saved = errno;
    gm_safe_retire((uint32_t)(h & GM_CAP_IDX_MASK), has ? NULL : p, NULL, size);
    errno = saved;
}

static bool gm_safe_c_current(gm_cap *c, uintptr_t a) {
#ifdef _WIN32
    if ((c->gen_flags & GM_CAP_FOREIGN) == 0 || c == gm_safe_slot(GM_SAFE_FOREIGN_IDX)) return true;
    uintptr_t lo = c->lo;
    size_t size;
    if (gm_ch_mark(lo) == GM_CH_SEEN && gm_ch_look(lo, &size) && size == c->orig_size) return !gm_ch_hidden(a, lo);
    /* A block that no one has seen yet is a new one in the place of the old, whose marks went
     * when it came (gm_ch_wipe). */
    if (gm_ch_mark(lo) == GM_CH_SEEN) gm_ch_forget(lo);
    gm_ch_free_seen((void *)lo, true);
    return false;
#else
    (void)c; (void)a;
    return true;
#endif
}

/* The block at `p`, which Gamma code has seen, stays in place with `n` bytes. */
static bool gm_ch_resize_seen(void *p, size_t n) {
    uintptr_t lo = (uintptr_t)p;
    size_t all = GM_LIBC(usable)(p);
    if (gm_ch_request(n) > all || n < all / 2) return false;
    gm_rt_acquire();
    uint32_t i = *gm_safe_xfind(lo);
    gm_cap *c = i != 0 ? gm_safe_live(gm_safe_xs[i].h) : NULL;
    if (c != NULL && c->lo == lo && (c->gen_flags & GM_CAP_FOREIGN) != 0) {
        (void)gm_ch_set(gm_ch_end(lo, n), GM_CH_END << GM_CH_SHIFT(gm_ch_end(lo, n)));
        uintptr_t end = gm_ch_end(lo, gm_ch_size(lo));
        if (end != gm_ch_end(lo, n) && gm_ch_mark(end) == GM_CH_END) (void)gm_ch_clear(end);
        gm_safe_xs[i].size = n;
        c->orig_size = n;
        GM_SAFE_STORE(&c->r_size, n, __ATOMIC_RELEASE);
        GM_SAFE_STORE(&c->w_size, n, __ATOMIC_RELEASE);
        *gm_ch_size_at(lo) = gm_ch_mix(lo, n);
    }
    gm_rt_release();
    return true;
}

#define GM_CH_MAX ((size_t)PTRDIFF_MAX - 64)

static void *gm_ch_malloc(size_t n) {
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(GM_LIBC(malloc)(gm_ch_request(n)), n);
}

static void *gm_ch_calloc(size_t k, size_t size) {
    size_t n;
    if (__builtin_mul_overflow(k, size, &n) || n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(GM_LIBC(calloc)(1, gm_ch_request(n)), n);
}

static __attribute__((used)) void gm_ch_free(void *p) {
    if (p == NULL) return;
    if (__builtin_expect(gm_ch_remove((uintptr_t)p) == GM_CH_SEEN, 0)) gm_ch_free_seen(p, false);
    else GM_LIBC(free)(p);
}

static void *gm_ch_realloc(void *p, size_t n) {
    if (p == NULL) return gm_ch_malloc(n);
    if (n == 0) { gm_ch_free(p); return NULL; }
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    uintptr_t a = (uintptr_t)p;
    uint64_t mark = gm_ch_mark(a);
    if ((mark & GM_CH_START) == 0) return GM_LIBC(realloc)(p, n);
    if (mark == GM_CH_SEEN) {
        if (gm_ch_resize_seen(p, n)) return p;
        size_t old = gm_ch_size(a);
        void *q = gm_ch_malloc(n);
        if (q == NULL) return NULL;
        memcpy(q, p, old < n ? old : n);
        gm_ch_free(p);
        return q;
    }
    size_t old = gm_ch_size(a);
    (void)gm_ch_remove(a);
    void *q = GM_LIBC(realloc)(p, gm_ch_request(n));
    if (q == NULL) {
        (void)gm_ch_add(p, old);
        return NULL;
    }
    return gm_ch_add(q, n);
}

#ifndef _WIN32
static void *gm_ch_memalign(size_t align, size_t n) {
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(GM_LIBC(memalign)(align, gm_ch_request(n)), n);
}
#endif

#if defined(__APPLE__)
/* A zone in front of the one that was the default. The blocks from before it was there, which
 * are few, belong to the old one, and so does what the runtime allocates. */
static size_t gm_zone_size(malloc_zone_t *z, const void *p) {
    (void)z;
    if ((uintptr_t)p % 16 != 0 || (gm_ch_mark((uintptr_t)p) & GM_CH_START) == 0) return 0;
    return GM_LIBC(usable)((void *)(uintptr_t)p) - sizeof(size_t);
}
static void *gm_zone_malloc(malloc_zone_t *z, size_t n) { (void)z; return gm_ch_malloc(n); }
static void *gm_zone_calloc(malloc_zone_t *z, size_t k, size_t n) { (void)z; return gm_ch_calloc(k, n); }
static void *gm_zone_valloc(malloc_zone_t *z, size_t n) { (void)z; return gm_ch_memalign((size_t)getpagesize(), n); }
static void gm_zone_free(malloc_zone_t *z, void *p) { (void)z; gm_ch_free(p); }
static void gm_zone_free_sized(malloc_zone_t *z, void *p, size_t n) { (void)z; (void)n; gm_ch_free(p); }
static void *gm_zone_realloc(malloc_zone_t *z, void *p, size_t n) { (void)z; return gm_ch_realloc(p, n); }
static void *gm_zone_memalign(malloc_zone_t *z, size_t al, size_t n) { (void)z; return gm_ch_memalign(al, n); }
static void gm_zone_destroy(malloc_zone_t *z) { (void)z; }
static size_t gm_zone_relief(malloc_zone_t *z, size_t goal) { (void)z; (void)goal; return 0; }
static unsigned gm_zone_batch_malloc(malloc_zone_t *z, size_t n, void **out, unsigned k) {
    unsigned i = 0;
    while (i < k && (out[i] = gm_zone_malloc(z, n)) != NULL) i++;
    return i;
}
static void gm_zone_batch_free(malloc_zone_t *z, void **ps, unsigned k) {
    for (unsigned i = 0; i < k; i++) {
        gm_zone_free(z, ps[i]);
        ps[i] = NULL;
    }
}
static size_t gm_zone_good_size(malloc_zone_t *z, size_t n) { (void)z; return n; }
static kern_return_t gm_zone_enumerate(task_t t, void *c, unsigned m, vm_address_t z, memory_reader_t r, vm_range_recorder_t f) {
    (void)t; (void)c; (void)m; (void)z; (void)r; (void)f;
    return KERN_SUCCESS;
}
static boolean_t gm_zone_check(malloc_zone_t *z) { (void)z; return 1; }
static void gm_zone_print(malloc_zone_t *z, boolean_t v) { (void)z; (void)v; }
static void gm_zone_log(malloc_zone_t *z, void *p) { (void)z; (void)p; }
/* (Around a fork: the old zone has the only lock.) */
static void gm_zone_lock(malloc_zone_t *z) { (void)z; }
static void gm_zone_statistics(malloc_zone_t *z, malloc_statistics_t *s) { (void)z; memset(s, 0, sizeof *s); }
static boolean_t gm_zone_locked(malloc_zone_t *z) { (void)z; return 0; }

static malloc_introspection_t gm_zone_introspect = {
    .enumerator = gm_zone_enumerate, .good_size = gm_zone_good_size, .check = gm_zone_check, .print = gm_zone_print,
    .log = gm_zone_log, .force_lock = gm_zone_lock, .force_unlock = gm_zone_lock, .statistics = gm_zone_statistics,
    .zone_locked = gm_zone_locked, .reinit_lock = gm_zone_lock,
};
static malloc_zone_t gm_zone = {
    .size = gm_zone_size, .malloc = gm_zone_malloc, .calloc = gm_zone_calloc, .valloc = gm_zone_valloc, .free = gm_zone_free,
    .realloc = gm_zone_realloc, .destroy = gm_zone_destroy, .zone_name = "GammaSafeZone", .batch_malloc = gm_zone_batch_malloc,
    .batch_free = gm_zone_batch_free, .introspect = &gm_zone_introspect, .version = 9, .memalign = gm_zone_memalign,
    .free_definite_size = gm_zone_free_sized, .pressure_relief = gm_zone_relief,
};

static malloc_zone_t *gm_zone_default(void) {
    vm_address_t *zones = NULL;
    unsigned n = 0;
    if (malloc_get_all_zones(mach_task_self(), NULL, &zones, &n) != KERN_SUCCESS || n == 0) return NULL;
    return (malloc_zone_t *)zones[0];
}

/* The first of the registered zones is the default one. Taking a zone away puts the last one
 * in its place, so the new zone gets there by taking the old one away and adding it again. */
static __attribute__((constructor)) void gm_zone_install(void) {
    malloc_zone_t *old = gm_zone_default();
    /* (Another allocator's zone may already be there: then C's blocks are not seen.) */
    if (old == NULL || old->zone_name == NULL || strcmp(old->zone_name, "DefaultMallocZone") != 0) return;
    __atomic_store_n(&gm_cl_first, old, __ATOMIC_RELEASE);
    malloc_zone_t *purgeable = malloc_default_purgeable_zone();
    malloc_zone_register(&gm_zone);
    for (int i = 0; i < 64 && gm_zone_default() != &gm_zone; i++) {
        malloc_zone_t *first = gm_zone_default();
        malloc_zone_unregister(first);
        malloc_zone_register(first);
        if (purgeable != NULL && purgeable != first) {
            malloc_zone_unregister(purgeable);
            malloc_zone_register(purgeable);
        }
    }
}

#else
#ifdef _WIN32
#define GM_CH_API __attribute__((used, noinline)) __cdecl
#else
#define GM_CH_API __attribute__((weak, used, visibility("default"), noinline))
#endif
#ifdef _WIN32
void GM_CH_API free(void *p) { gm_ch_free(p); }
#else
void free(void *p) __attribute__((weak, used, visibility("default"), alias("gm_ch_free")));
#endif
#ifdef _WIN32
void *GM_CH_API malloc(size_t n) { return gm_ch_malloc(n); }
void *GM_CH_API calloc(size_t k, size_t size) { return gm_ch_calloc(k, size); }
void *GM_CH_API realloc(void *p, size_t n) { return gm_ch_realloc(p, n); }
#else
/* The definitions are weak: where the program is linked statically with glibc, or with another
 * allocator, some or all of theirs count instead. A block that `free` would not see the end of
 * must not be in the map, which then stays empty: C's memory is as on other systems. */
static inline bool gm_ch_ours(void) {
    void (*volatile f)(void *) = free;
    return f == gm_ch_free;
}
void *GM_CH_API malloc(size_t n) { return gm_ch_ours() ? gm_ch_malloc(n) : GM_LIBC(malloc)(n); }
void *GM_CH_API calloc(size_t k, size_t size) { return gm_ch_ours() ? gm_ch_calloc(k, size) : GM_LIBC(calloc)(k, size); }
void *GM_CH_API realloc(void *p, size_t n) { return gm_ch_ours() ? gm_ch_realloc(p, n) : GM_LIBC(realloc)(p, n); }
static void *gm_ch_aligned(size_t align, size_t n) { return gm_ch_ours() ? gm_ch_memalign(align, n) : GM_LIBC(memalign)(align, n); }
void *GM_CH_API memalign(size_t align, size_t n) { return gm_ch_aligned(align, n); }
void *GM_CH_API aligned_alloc(size_t align, size_t n) { return gm_ch_aligned(align, n); }
int GM_CH_API posix_memalign(void **out, size_t align, size_t n) {
    if (align % sizeof(void *) != 0 || align == 0 || (align & (align - 1)) != 0) return EINVAL;
    int saved = errno;
    void *p = gm_ch_aligned(align, n);
    errno = saved;
    if (p == NULL) return ENOMEM;
    *out = p;
    return 0;
}
#ifndef __GLIBC__
size_t GM_CH_API malloc_usable_size(void *p) { return p == NULL ? 0 : GM_LIBC(usable)(p); }
#endif
#endif
#endif

#else
static uint64_t gm_safe_c_block(uintptr_t a) { (void)a; return 0; }
static bool gm_safe_c_current(gm_cap *c, uintptr_t a) { (void)c; (void)a; return true; }
#endif
#endif
/* Gamma runtime: Schubfach power-of-ten table (generated by tools/gen_float_table.py). */

/* Shortest-digits float printing: the Schubfach algorithm (R. Giulietti, "The Schubfach way
 * to render doubles"). For a value c * 2^q it finds, among the decimals in the interval of
 * reals that round to the value, those with the fewest digits, and then the one nearest the
 * value (an exact tie goes to the even last digit). The table holds g(k) =
 * floor(10^-k * 2^r) + 1 with 2^125 <= g < 2^126, as { g >> 63, g & (2^63 - 1) }, for
 * k = -324..292; tools/gen_float_table.py generates it. */
#define GM_G10_KMIN (-324)
static const uint64_t gm_g10[][2] = {
    {0x4f0cedc95a718dd4ULL, 0x5b01e8b09aa0d1b5ULL},
    {0x7e7b160ef71c1621ULL, 0x119ca780f767b5eeULL},
    {0x652f44d8c5b011b4ULL, 0x0e16ec672c52f7f2ULL},
    {0x50f29d7a37c00e29ULL, 0x581256b8f0425ff5ULL},
    {0x40c21794f96671baULL, 0x79a84560c0351991ULL},
    {0x679cf287f570b5f7ULL, 0x75da089acd21c281ULL},
    {0x52e3f5399126f7f9ULL, 0x44ae6d48a41b0201ULL},
    {0x424ff76140ebf994ULL, 0x36f1f106e9af34cdULL},
    {0x6a198bcece465c20ULL, 0x57e981a4a918547bULL},
    {0x54e13ca571d1e34dULL, 0x2cbace1d541376c9ULL},
    {0x43e763b78e4182a4ULL, 0x23c8a4e44342c56eULL},
    {0x6ca56c58e39c043aULL, 0x060dd4a06b9e08b0ULL},
    {0x56eabd13e9499cfbULL, 0x1e7176e6bc7e6d59ULL},
    {0x458897432107b0c8ULL, 0x7ec12bebc9febde1ULL},
    {0x6f40f20501a5e7a7ULL, 0x7e01dfdfa9979635ULL},
    {0x5900c19d9aeb1fb9ULL, 0x4b34b319547944f7ULL},
    {0x4733ce17af227fc7ULL, 0x55c3c27aa9fa9d93ULL},
    {0x71ec7cf2b1d0cc72ULL, 0x560603f7765dc8eaULL},
    {0x5b2397288e40a38eULL, 0x7804cff92b7e3a55ULL},
    {0x48e945ba0b66e93fULL, 0x13370cc755fe9511ULL},
    {0x74a86f90123e41feULL, 0x51f1ae0bbcca881bULL},
    {0x5d538c7341cb67feULL, 0x74c1580963d539afULL},
    {0x4aa93d29016f8665ULL, 0x43cde0078310faf3ULL},
    {0x77752ea8024c0a3cULL, 0x0616333f381b2b1eULL},
    {0x5f90f22001d66e96ULL, 0x3811c298f9af55b1ULL},
    {0x4c73f4e667debedeULL, 0x600e35472e25de28ULL},
    {0x7a532170a6313164ULL, 0x3349eed849d6303fULL},
    {0x61dc1ac084f42783ULL, 0x42a18be03b11c033ULL},
    {0x4e49af006a5cec69ULL, 0x1bb46fe695a7ccf5ULL},
    {0x7d42b19a43c7e0a8ULL, 0x2c53e63dbc3fae55ULL},
    {0x64355ae1cfd31a20ULL, 0x237651cafcffbeaaULL},
    {0x502aaf1b0ca8e1b3ULL, 0x35f8416f30cc9888ULL},
    {0x402225af3d53e7c2ULL, 0x5e603458f3d6e06dULL},
    {0x669d0918621fd937ULL, 0x4a3386f4b957cd7bULL},
    {0x52173a79e8197a92ULL, 0x6e8f9f2a2ddfd796ULL},
    {0x41ac2ec7ece12edbULL, 0x720c7f54f17fdfabULL},
    {0x69137e0cae3517c6ULL, 0x1ce0cbbb1bffcc45ULL},
    {0x540f980a24f74638ULL, 0x171a3c95afffd69eULL},
    {0x433facd4ea5f6b60ULL, 0x127b63aaf3331218ULL},
    {0x6b991487dd657899ULL, 0x6a5f05de51eb5026ULL},
    {0x5614106cb11dfa14ULL, 0x5518d17ea7ef7352ULL},
    {0x44dcd9f08db194ddULL, 0x2a7a41321ff2c2a8ULL},
    {0x6e2e2980e2b5bafbULL, 0x5d906850331e043fULL},
    {0x5824ee00b55e2f2fULL, 0x647386a68f4b3699ULL},
    {0x4683f19a2ab1bf59ULL, 0x36c2d21ed908f87bULL},
    {0x70d31c29dde93228ULL, 0x579e1cfe280e5a5dULL},
    {0x5a427cee4b20f4edULL, 0x2c7e7d98200b7b7eULL},
    {0x483530bea280c3f1ULL, 0x09fecae019a2c932ULL},
    {0x73884dfdd0ce064eULL, 0x43314499c29e0eb6ULL},
    {0x5c6d0b3173d8050bULL, 0x4f5a9d47cee4d891ULL},
    {0x49f0d5c129799da2ULL, 0x72aee4397250ad41ULL},
    {0x764e22cea8c295d1ULL, 0x377e39f583b44868ULL},
    {0x5ea4e8a553cede41ULL, 0x12cb61913629d387ULL},
    {0x4bb72084430be500ULL, 0x756f8140f8217605ULL},
    {0x792500d39e796e67ULL, 0x6f18cece59cf233cULL},
    {0x60ea670fb1fabeb9ULL, 0x3f470bd847d8e8fdULL},
    {0x4d885272f4c89894ULL, 0x329f3cad064720caULL},
    {0x7c0d50b7ee0dc0edULL, 0x37652de1a3a50143ULL},
    {0x633dda2cbe716724ULL, 0x2c50f1814fb73436ULL},
    {0x4f64ae8a31f45283ULL, 0x3d0d8e010c92902bULL},
    {0x7f077da9e986ea6bULL, 0x7b48e334e0ea8045ULL},
    {0x659f97bb2138bb89ULL, 0x49071c2a4d88669dULL},
    {0x514c796280fa2fa1ULL, 0x20d27ceea46d1ee4ULL},
    {0x4109fab533fb594dULL, 0x670eca58838a7f1dULL},
    {0x680ff788532bc216ULL, 0x0b4add5a6c10cb62ULL},
    {0x533ff939dc2301abULL, 0x22a24aaebcda3c4eULL},
    {0x4299942e49b59aefULL, 0x354ea22563e1c9d8ULL},
    {0x6a8f537d42bc2b18ULL, 0x554a9d089fcfa95aULL},
    {0x553f75fdcefcef46ULL, 0x776ee406e63fbaaeULL},
    {0x4432c4cb0bfd8c38ULL, 0x5f8be99f1e996225ULL},
    {0x6d1e07ab466279f4ULL, 0x327975cb64289d08ULL},
    {0x574b3955d1e86190ULL, 0x28612b091ced4a6dULL},
    {0x45d5c777db204e0dULL, 0x06b4226db0bdd524ULL},
    {0x6fbc72595e9a167bULL, 0x24536a491ac95506ULL},
    {0x59638eade54811fcULL, 0x1d0f883a7bd44405ULL},
    {0x4782d88b1dd34196ULL, 0x4a72d361fca9d004ULL},
    {0x726af411c952028aULL, 0x43eaebcffaa94cd3ULL},
    {0x5b88c3416ddb353bULL, 0x4fef230cc88770a9ULL},
    {0x493a35cdf17c2a96ULL, 0x0cbf4f3d6d3926eeULL},
    {0x7529efafe8c6aa89ULL, 0x61321862485b717cULL},
    {0x5dbb262653d22207ULL, 0x675b46b506af8dfdULL},
    {0x4afc1e850fdb4e6cULL, 0x52af6bc405593e64ULL},
    {0x77f9ca6e7fc54a47ULL, 0x377f12d33bc1fd6dULL},
    {0x5ffb085866376e9fULL, 0x45ff42429634cabdULL},
    {0x4cc8d379eb5f8bb2ULL, 0x6b329b68782a3bcbULL},
    {0x7adaebf64565ac51ULL, 0x2b842bda59dd2c77ULL},
    {0x6248bcc5045156a7ULL, 0x3c69bcaeae4a89f9ULL},
    {0x4ea0970403744552ULL, 0x6387ca25583ba194ULL},
    {0x7dcdbe6cd253a21eULL, 0x05a6103bc05f68edULL},
    {0x64a498570ea94e7eULL, 0x37b80cfc99e5ed8aULL},
    {0x5083ad1272210b98ULL, 0x2c933d96e184be08ULL},
    {0x40695741f4e73c79ULL, 0x7075cadf1ad09807ULL},
    {0x670ef2032171fa5cULL, 0x4d8944982ae759a4ULL},
    {0x52725b35b45b2eb0ULL, 0x3e076a135585e150ULL},
    {0x41f515c49048f226ULL, 0x64d2bb42aad1810dULL},
    {0x698822d41a0e503eULL, 0x07b7920444826815ULL},
    {0x546ce8a9ae71d9cbULL, 0x1fc60e69d0685344ULL},
    {0x438a53baf1f4ae3cULL, 0x196b3ebb0d20429dULL},
    {0x6c1085f7e9877d2dULL, 0x0f11fdf815006a94ULL},
    {0x56739e5fee05fdbdULL, 0x58db319344005543ULL},
    {0x45294b7ff19e6497ULL, 0x60af5adc3666aa9cULL},
    {0x6ea878ccb5ca3a8cULL, 0x344bc4938a3dddc7ULL},
    {0x5886c70a2b082ed6ULL, 0x5d096a0fa1cb17d2ULL},
    {0x46d238d4ef39bf12ULL, 0x173abb3fb4a27975ULL},
    {0x71505aee4b8f981dULL, 0x0b912b992103f588ULL},
    {0x5aa6af25093face4ULL, 0x0940efadb4032ad3ULL},
    {0x488558ea6dcc8a50ULL, 0x07672624900288a9ULL},
    {0x74088e43e2e0dd4cULL, 0x723ea36db337410eULL},
    {0x5cd3a5031be71770ULL, 0x5b654f8af5c5cda5ULL},
    {0x4a42ea68e31f45f3ULL, 0x62b772d5916b0aebULL},
    {0x76d1770e38320986ULL, 0x0458b7bc1bde77ddULL},
    {0x5f0df8d82cf4d46bULL, 0x1d13c630164b9318ULL},
    {0x4c0b2d79bd90a9efULL, 0x30dc9e8cdea2dc13ULL},
    {0x79ab7bf5fc1aa97fULL, 0x0160fdae31049351ULL},
    {0x6155fcc4c9aeedffULL, 0x1ab3fe24f403a90eULL},
    {0x4dde63d0a158be65ULL, 0x6229981d9002eda5ULL},
    {0x7c97061a9bc130a2ULL, 0x69dc2695b337e2a1ULL},
    {0x63ac04e2163426e8ULL, 0x54b01ede28f9821bULL},
    {0x4fbcd0b4de901f20ULL, 0x43c018b1ba6134e2ULL},
    {0x7f9481216419cb67ULL, 0x1f99c11c5d68549dULL},
    {0x6610674de9ae3c52ULL, 0x4c7b00e37ded107eULL},
    {0x51a6b90b21583042ULL, 0x09fc00b5fe574065ULL},
    {0x41522da2811359ceULL, 0x3b3000919845cd1dULL},
    {0x68837c3734ebc2e3ULL, 0x784ccdb5c06fae95ULL},
    {0x539c635f5d8968b6ULL, 0x2d0a3e2b00595877ULL},
    {0x42e382b2b13aba2bULL, 0x3da1cb5599e11393ULL},
    {0x6b059deab52ac378ULL, 0x629c7888f634ec1eULL},
    {0x559e17eef755692dULL, 0x3549fa072b5d89b1ULL},
    {0x447e798bf91120f1ULL, 0x1107fb38ef7e07c1ULL},
    {0x6d9728dff4e834b5ULL, 0x01a65ec17f300c68ULL},
    {0x57ac20b32a535d5dULL, 0x4e1eb23465c009edULL},
    {0x46234d5c21dc4ab1ULL, 0x24e55b5d1e333b24ULL},
    {0x70387bc69c93aab5ULL, 0x216ef894fd1ec506ULL},
    {0x59c6c96bb076222aULL, 0x4df2607730e56a6cULL},
    {0x47d23abc8d2b4e88ULL, 0x3e5b805f5a5121f0ULL},
    {0x72e9f79415121740ULL, 0x63c59a322a1b697fULL},
    {0x5bee5fa9aa74df67ULL, 0x03047b5b54e2baccULL},
    {0x498b7fbaeec3e5ecULL, 0x0269fc4910b5623dULL},
    {0x75abff917e063cacULL, 0x6a432d41b45569fbULL},
    {0x5e2332dacb38308aULL, 0x21cf5767c37787fcULL},
    {0x4b4f5be23c2cf3a1ULL, 0x67d912b9692c6ccaULL},
    {0x787ef969f9e185cfULL, 0x595b5128a8471476ULL},
    {0x60659454c7e79e3fULL, 0x6115da86ed05a9f8ULL},
    {0x4d1e1043d31fb1ccULL, 0x4dab1538bd9e2193ULL},
    {0x7b634d3951cc4fadULL, 0x62ab552795c9cf52ULL},
    {0x62b5d7610e3d0c8bULL, 0x0222aa86116e3f75ULL},
    {0x4ef7df80d830d6d5ULL, 0x4e822204dabe992aULL},
    {0x7e59659af38157bcULL, 0x17369cd49130f510ULL},
    {0x65145148c2cddfc9ULL, 0x5f5ee3dd40f3f740ULL},
    {0x50dd0dd3cf0b196eULL, 0x1918b64a9a5cc5cdULL},
    {0x40b0d7dca5a27abeULL, 0x4746f83baeb09e3eULL},
    {0x678159610903f797ULL, 0x253e59f91780fd2fULL},
    {0x52cde11a6d9cc612ULL, 0x50feae60df9a6426ULL},
    {0x423e4daebe1704dbULL, 0x5a65584d7faeb685ULL},
    {0x69fd4917968b3af9ULL, 0x10a226e265e4573bULL},
    {0x54caa0dfaba29594ULL, 0x0d4e8581eb1d1295ULL},
    {0x43d54d7fbc821143ULL, 0x243ed134bc174211ULL},
    {0x6c887bff94034ed2ULL, 0x06cae85460253682ULL},
    {0x56d396661002a574ULL, 0x6bd586a9e6842b9bULL},
    {0x457611eb40021df7ULL, 0x09779eee52035616ULL},
    {0x6f234fdeccd02ff1ULL, 0x5bf297e3b66bbcefULL},
    {0x58e90cb23d73598eULL, 0x165bacb62b8963f3ULL},
    {0x4720d6f4fdf5e13eULL, 0x451623c4efa11cc2ULL},
    {0x71ce24bb2fefcecaULL, 0x3b569fa17f682e03ULL},
    {0x5b0b5095bff30bd5ULL, 0x15dee61acc535803ULL},
    {0x48d5da11665c0977ULL, 0x2b18b8157042accfULL},
    {0x74895ce8a3c6758bULL, 0x5e8df355806aae18ULL},
    {0x5d3ab0ba1c9ec46fULL, 0x653e5c4466bbbe7aULL},
    {0x4a955a2e7d4bd059ULL, 0x3765169d1efc9861ULL},
    {0x77555d172edfb3c2ULL, 0x256e8a94fe60f3cfULL},
    {0x5f777dac257fc301ULL, 0x6abed543feb3f63fULL},
    {0x4c5f97bceacc9c01ULL, 0x3bcbddcffef65e99ULL},
    {0x7a328c6177adc668ULL, 0x5fac961997f0975bULL},
    {0x61c209e792f16b86ULL, 0x7fbd44e1465a12afULL},
    {0x4e34d4b9425abc6bULL, 0x7fca9d810514dbbfULL},
    {0x7d21545b9d5dfa46ULL, 0x32ddc8ce6e87c5ffULL},
    {0x641aa9e2e44b2e9eULL, 0x5be4a0a525396b32ULL},
    {0x501554b5836f587eULL, 0x7cb6e6ea842def5cULL},
    {0x4011109135f2ad32ULL, 0x30925255368b25e3ULL},
    {0x6681b41b89844850ULL, 0x4db6ea21f0dea304ULL},
    {0x52015ce2d469d373ULL, 0x57c5881b2718826aULL},
    {0x419ab0b576bb0f8fULL, 0x5fd139af527a01efULL},
    {0x68f781225791b27fULL, 0x4c81f5e550c3364aULL},
    {0x53f9341b79415b99ULL, 0x239b2b1dda35c508ULL},
    {0x432dc3492dcde2e1ULL, 0x02e288e4ae916a6dULL},
    {0x6b7c6ba849496b01ULL, 0x516a74a1174f10aeULL},
    {0x55fd22ed076def34ULL, 0x4121f6e745d8da25ULL},
    {0x44ca82573924bf5dULL, 0x1a8192529e4714ebULL},
    {0x6e10d08b8ea1322eULL, 0x5d9c1d50fd3e87ddULL},
    {0x580d73a2d880f4f2ULL, 0x17b01773fdcb9fe4ULL},
    {0x4671294f139a5d8eULL, 0x4626792997d61984ULL},
    {0x70b50ee4ec2a2f4aULL, 0x3d0a5b75bfbcf59fULL},
    {0x5a2a7250bcee8c3bULL, 0x4a6eaf916630c47fULL},
    {0x4821f50d63f209c9ULL, 0x21f2260deb5a36ccULL},
    {0x736988156cb6760eULL, 0x69837016455d247aULL},
    {0x5c546cddf091f80bULL, 0x6e02c011d1175062ULL},
    {0x49dd23e4c074c66fULL, 0x719bccdb0dac404eULL},
    {0x762e9fd467213d7fULL, 0x68f947c4e2ad33b0ULL},
    {0x5e8bb3105280fdffULL, 0x6d94396a4ef0f627ULL},
    {0x4ba2f5a6a8673199ULL, 0x3e102deea58d91b9ULL},
    {0x7904bc3dda3eb5c2ULL, 0x3019e3176f48e927ULL},
    {0x60d09697e1cbc49bULL, 0x4014b5ac590720ecULL},
    {0x4d73abacb4a303afULL, 0x4cdd5e237a6c1a57ULL},
    {0x7bec45e12104d2b2ULL, 0x47c8969f2a46908aULL},
    {0x63236b1a80d0a88eULL, 0x6ca0787f5505406fULL},
    {0x4f4f88e200a6ed3fULL, 0x0a19f9ff773766bfULL},
    {0x7ee5a7d0010b1531ULL, 0x5cf65ccbf1f23dfeULL},
    {0x6584864000d5aa8eULL, 0x172b7d6ff4c1cb32ULL},
    {0x5136d1cccd77bba4ULL, 0x78ef978cc3ce3c28ULL},
    {0x40f8a7d70ac62fb7ULL, 0x13f2dfa3cfd83020ULL},
    {0x67f43fbe77a37f8bULL, 0x398499061959e699ULL},
    {0x5329cc985fb5ffa2ULL, 0x6136e0d1ade18548ULL},
    {0x4287d6e04c91994fULL, 0x00f8b3daf181376dULL},
    {0x6a72f166e0e8f54bULL, 0x1b27862b1c01f247ULL},
    {0x5528c11f1a53f76fULL, 0x2f52d1bc1667f506ULL},
    {0x44209a7f48432c59ULL, 0x0c424163451ff738ULL},
    {0x6d00f7320d3846f4ULL, 0x7a039bd208332526ULL},
    {0x5733f8f4d76038c3ULL, 0x7b361641a028ea85ULL},
    {0x45c32d90ac4cfa36ULL, 0x2f5e78348020bb9eULL},
    {0x6f9eaf4de07b29f0ULL, 0x4bca59ed99cdf8fcULL},
    {0x594bbf71806287f3ULL, 0x563b7b247b0b2d96ULL},
    {0x476fcc5acd1b9ff6ULL, 0x11c92f50626f57acULL},
    {0x724c7a2ae1c5ccbdULL, 0x02db7ee703e55912ULL},
    {0x5b7061bbe7d17097ULL, 0x1be2cbec031de0dcULL},
    {0x4926b496530df3acULL, 0x164f09899c17e716ULL},
    {0x750aba8a1e7cb913ULL, 0x3d4b4275c68ca4f0ULL},
    {0x5da22ed4e530940fULL, 0x4aa29b916ba3b726ULL},
    {0x4ae825771dc07672ULL, 0x6ee87c74561c9285ULL},
    {0x77d9d58b62cd8a51ULL, 0x3173fa53bcfa8408ULL},
    {0x5fe177a2b5713b74ULL, 0x278ffb7630c869a0ULL},
    {0x4cb45fb55df42f90ULL, 0x1fa662c4f3d387b3ULL},
    {0x7aba32bbc986b280ULL, 0x32a3d13b1fb8d91fULL},
    {0x622e8efca1388ecdULL, 0x0ee9742f4c93e0e6ULL},
    {0x4e8ba596e760723dULL, 0x58bac3590a0fe71eULL},
    {0x7dac3c24a5671d2fULL, 0x412ad228101971c9ULL},
    {0x6489c9b6eab8e426ULL, 0x00ef0e8673478e3bULL},
    {0x506e3af8bbc71cebULL, 0x1a58d86b8f6c71c9ULL},
    {0x40582f2d6305b0bcULL, 0x1513e0560c56c16eULL},
    {0x66f37eaf04d5e793ULL, 0x3b530089ad579be2ULL},
    {0x525c6558d0ab1fa9ULL, 0x15dc006e2446164fULL},
    {0x41e384470d55b2edULL, 0x5e4999f1b69e783fULL},
    {0x696c06d81555eb15ULL, 0x7d428fe92430c065ULL},
    {0x54566be0111188deULL, 0x31020cba835a3384ULL},
    {0x4378564cda746d7eULL, 0x5a680a2ecf7b5c69ULL},
    {0x6bf3bd47c3ed7bfdULL, 0x770cdd17b25efa42ULL},
    {0x565c976c9cbdfccbULL, 0x1270b0dfc1e59502ULL},
    {0x4516df8a16fe63d5ULL, 0x5b8d5a4c9b1e10ceULL},
    {0x6e8aff4357fd6c89ULL, 0x127bc3adc4fce7b0ULL},
    {0x586f329c466456d4ULL, 0x0ec96957d0ca52f3ULL},
    {0x46bf5bb038504576ULL, 0x3f07877973d50f29ULL},
    {0x71322c4d26e6d58aULL, 0x31a5a58f1fbb4b75ULL},
    {0x5a8e89d75252446eULL, 0x5aeaead8e62f6f91ULL},
    {0x487207df750e9d25ULL, 0x2f22557a51bf8c74ULL},
    {0x73e9a63254e42ea2ULL, 0x1836ef2a1c65ad86ULL},
    {0x5cbaeb5b771cf21bULL, 0x2cf8bf54e3848ad2ULL},
    {0x4a2f22af927d8e7cULL, 0x23fa32aa4f9d3bdbULL},
    {0x76b1d118ea627d93ULL, 0x5329eaaa18fb92f8ULL},
    {0x5ef4a74721e86476ULL, 0x0f54bbbb472fa8c6ULL},
    {0x4bf6ec38e7ed1d2bULL, 0x25dd62fc38f2ed6cULL},
    {0x798b138e3fe1c845ULL, 0x22fbd1938e517bdfULL},
    {0x613c0fa4ffe7d36aULL, 0x4f2fdadc71dac97fULL},
    {0x4dc9a61d998642bbULL, 0x58f3157d27e23accULL},
    {0x7c75d695c2706ac5ULL, 0x74b82261d969f7adULL},
    {0x63917877cec0556bULL, 0x10934eb4adee5fbeULL},
    {0x4fa793930bcd1122ULL, 0x4075d8908b251965ULL},
    {0x7f7285b812e1b504ULL, 0x00bc8db411d4f56eULL},
    {0x65f537c675815d9cULL, 0x66fd3e29a7dd9125ULL},
    {0x5190f96b91344ae3ULL, 0x6bfdcb54864ada84ULL},
    {0x4140c78940f6a24fULL, 0x6ffe3c439ea2486aULL},
    {0x6867a5a867f103b2ULL, 0x7ffd2d38fdd073dcULL},
    {0x53861e2053273628ULL, 0x6664242d97d9f64aULL},
    {0x42d1b1b375b8f820ULL, 0x51e9b68adfe191d5ULL},
    {0x6ae91c5255f4c034ULL, 0x1ca924116635b621ULL},
    {0x558749db77f70029ULL, 0x63ba83411e915e81ULL},
    {0x446c3b15f9926687ULL, 0x6962029a7edab201ULL},
    {0x6d79f82328ea3da6ULL, 0x0f03375d97c45001ULL},
    {0x5794c6828721caebULL, 0x259c2c4adfd04001ULL},
    {0x46109eced2816f22ULL, 0x5149bd08b30d0001ULL},
    {0x701a97b150cf1837ULL, 0x3542c80deb480001ULL},
    {0x59aedfc10d7279c5ULL, 0x7768a00b22a00001ULL},
    {0x47bf19673df52e37ULL, 0x79208008e8800001ULL},
    {0x72cb5bd86321e38cULL, 0x5b67334174000001ULL},
    {0x5bd5e313828182d6ULL, 0x7c528f6790000001ULL},
    {0x4977e8dc68679bdfULL, 0x16a872b940000001ULL},
    {0x758ca7c70d7292feULL, 0x5773eac200000001ULL},
    {0x5e0a1fd271287598ULL, 0x45f6556800000001ULL},
    {0x4b3b4ca85a86c47aULL, 0x04c5112000000001ULL},
    {0x785ee10d5da46d90ULL, 0x07a1b50000000001ULL},
    {0x604be73de4838ad9ULL, 0x52e7c40000000001ULL},
    {0x4d0985cb1d3608aeULL, 0x0f1fd00000000001ULL},
    {0x7b426fab61f00de3ULL, 0x31cc800000000001ULL},
    {0x629b8c891b267182ULL, 0x5b0a000000000001ULL},
    {0x4ee2d6d415b85aceULL, 0x7c08000000000001ULL},
    {0x7e37be2022c0914bULL, 0x1340000000000001ULL},
    {0x64f964e68233a76fULL, 0x2900000000000001ULL},
    {0x50c783eb9b5c85f2ULL, 0x5400000000000001ULL},
    {0x409f9cbc7c4a04c2ULL, 0x1000000000000001ULL},
    {0x6765c793fa10079dULL, 0x0000000000000001ULL},
    {0x52b7d2dcc80cd2e4ULL, 0x0000000000000001ULL},
    {0x422ca8b0a00a4250ULL, 0x0000000000000001ULL},
    {0x69e10de76676d080ULL, 0x0000000000000001ULL},
    {0x54b40b1f852bda00ULL, 0x0000000000000001ULL},
    {0x43c33c1937564800ULL, 0x0000000000000001ULL},
    {0x6c6b935b8bbd4000ULL, 0x0000000000000001ULL},
    {0x56bc75e2d6310000ULL, 0x0000000000000001ULL},
    {0x4563918244f40000ULL, 0x0000000000000001ULL},
    {0x6f05b59d3b200000ULL, 0x0000000000000001ULL},
    {0x58d15e1762800000ULL, 0x0000000000000001ULL},
    {0x470de4df82000000ULL, 0x0000000000000001ULL},
    {0x71afd498d0000000ULL, 0x0000000000000001ULL},
    {0x5af3107a40000000ULL, 0x0000000000000001ULL},
    {0x48c2739500000000ULL, 0x0000000000000001ULL},
    {0x746a528800000000ULL, 0x0000000000000001ULL},
    {0x5d21dba000000000ULL, 0x0000000000000001ULL},
    {0x4a817c8000000000ULL, 0x0000000000000001ULL},
    {0x7735940000000000ULL, 0x0000000000000001ULL},
    {0x5f5e100000000000ULL, 0x0000000000000001ULL},
    {0x4c4b400000000000ULL, 0x0000000000000001ULL},
    {0x7a12000000000000ULL, 0x0000000000000001ULL},
    {0x61a8000000000000ULL, 0x0000000000000001ULL},
    {0x4e20000000000000ULL, 0x0000000000000001ULL},
    {0x7d00000000000000ULL, 0x0000000000000001ULL},
    {0x6400000000000000ULL, 0x0000000000000001ULL},
    {0x5000000000000000ULL, 0x0000000000000001ULL},
    {0x4000000000000000ULL, 0x0000000000000001ULL},
    {0x6666666666666666ULL, 0x3333333333333334ULL},
    {0x51eb851eb851eb85ULL, 0x0f5c28f5c28f5c29ULL},
    {0x4189374bc6a7ef9dULL, 0x5916872b020c49bbULL},
    {0x68db8bac710cb295ULL, 0x74f0d844d013a92bULL},
    {0x53e2d6238da3c211ULL, 0x43f3e0370cdc8755ULL},
    {0x431bde82d7b634daULL, 0x698fe69270b06c44ULL},
    {0x6b5fca6af2bd215eULL, 0x0f4ca41d811a46d4ULL},
    {0x55e63b88c230e77eULL, 0x3f70834acdae9f10ULL},
    {0x44b82fa09b5a52cbULL, 0x4c5a02a23e254c0dULL},
    {0x6df37f675ef6eadfULL, 0x2d5cd10396a21347ULL},
    {0x57f5ff85e592557fULL, 0x3de3da69454e75d3ULL},
    {0x465e6604b7a84465ULL, 0x7e4fe1edd10b9175ULL},
    {0x709709a125da0709ULL, 0x4a19697c81ac1befULL},
    {0x5a126e1a84ae6c07ULL, 0x54e1213067bce326ULL},
    {0x480ebe7b9d58566cULL, 0x43e74dc052fd8285ULL},
    {0x734aca5f6226f0adULL, 0x530baf9a1e626a6dULL},
    {0x5c3bd5191b525a24ULL, 0x426fbfae7eb521f1ULL},
    {0x49c97747490eae83ULL, 0x4ebfcc8b9890e7f4ULL},
    {0x760f253edb4ab0d2ULL, 0x4acc7a78f41b0cbaULL},
    {0x5e72843249088d75ULL, 0x223d2ec729af3d62ULL},
    {0x4b8ed0283a6d3df7ULL, 0x34fdbf05baf29781ULL},
    {0x78e480405d7b9658ULL, 0x54c931a2c4b758cfULL},
    {0x60b6cd004ac94513ULL, 0x5d6dc14f03c5e0a5ULL},
    {0x4d5f0a66a23a9da9ULL, 0x31249aa59c9e4d51ULL},
    {0x7bcb43d769f762a8ULL, 0x4ea0f76f60fd4882ULL},
    {0x63090312bb2c4eedULL, 0x254d92bf80caa068ULL},
    {0x4f3a68dbc8f03f24ULL, 0x1dd7a89933d54d20ULL},
    {0x7ec3daf941806506ULL, 0x62f2a75b86221500ULL},
    {0x65697bfa9acd1d9fULL, 0x025bb91604e810cdULL},
    {0x51212ffbaf0a7e18ULL, 0x684960de6a5340a4ULL},
    {0x40e7599625a1fe7aULL, 0x203ab3e521dc33b6ULL},
    {0x67d88f56a29cca5dULL, 0x19f7863b696052bdULL},
    {0x5313a5dee87d6eb0ULL, 0x7b2c6b62bab37564ULL},
    {0x42761e4bed31255aULL, 0x2f56bc4efbc2c450ULL},
    {0x6a5696dfe1e83bc3ULL, 0x655793b192d13a1aULL},
    {0x5512124cb4b9c969ULL, 0x377942f475742e7bULL},
    {0x440e750a2a2e3abaULL, 0x5f9435905df68b96ULL},
    {0x6ce3ee76a9e3912aULL, 0x65b9ef4d63241289ULL},
    {0x571cbec554b60dbbULL, 0x6afb25d782834207ULL},
    {0x45b0989ddd5e7163ULL, 0x08c8eb12cecf6806ULL},
    {0x6f80f42fc8971bd1ULL, 0x5adb11b7b14bd9a3ULL},
    {0x5933f68ca078e30eULL, 0x157c0e2c8dd647b5ULL},
    {0x475cc53d4d2d8271ULL, 0x5dfcd823a4ab6c91ULL},
    {0x722e086215159d82ULL, 0x632e269f6ddf141bULL},
    {0x5b5806b4ddaae468ULL, 0x4f581ee5f17f4349ULL},
    {0x49133890b1558386ULL, 0x72ace584c1329c3bULL},
    {0x74eb8db44eef38d7ULL, 0x6aae3c079b842d2aULL},
    {0x5d893e29d8bf60acULL, 0x5558300616035755ULL},
    {0x4ad431bb13cc4d56ULL, 0x7779c004de6912abULL},
    {0x77b9e92b52e07bbeULL, 0x258f99a163db5111ULL},
    {0x5fc7edbc424d2fcbULL, 0x37a614811caf740dULL},
    {0x4c9ff163683dbfd5ULL, 0x7951aa00e3bf900bULL},
    {0x7a998238a6c932efULL, 0x754f7667d2cc19abULL},
    {0x6214682d523a8f26ULL, 0x2aa5f8530f09ae22ULL},
    {0x4e76b9bddb620c1eULL, 0x55519375a5a1581bULL},
    {0x7d8ac2c95f034697ULL, 0x3bb5b8bc3c3559c5ULL},
    {0x646f023ab2690545ULL, 0x7c9160969691149eULL},
    {0x5058ce955b87376bULL, 0x16dab3ababa743b2ULL},
    {0x40470baaaf9f5f88ULL, 0x78aef622efb902f5ULL},
    {0x66d812aab29898dbULL, 0x0de4bd04b2c19e54ULL},
    {0x524675555bad4715ULL, 0x57ea30d08f014b76ULL},
    {0x41d1f7777c8a9f44ULL, 0x4654f3da0c01092cULL},
    {0x694ff258c7443207ULL, 0x23bb1fc346680eacULL},
    {0x543ff513d29cf4d2ULL, 0x4fc8e635d1ecd88aULL},
    {0x43665da9754a5d75ULL, 0x263a51c4a7f0ad3bULL},
    {0x6bd6fc425543c8bbULL, 0x56c3b607731aaec4ULL},
    {0x5645969b77696d62ULL, 0x789c919f8f488bd0ULL},
    {0x4504787c5f878ab5ULL, 0x46e3a7b2d906d640ULL},
    {0x6e6d8d93cc0c1122ULL, 0x3e390c515b3e239aULL},
    {0x5857a4763cd6741bULL, 0x4b60d6a77c31b615ULL},
    {0x46ac8391ca4529afULL, 0x55e7121f968e2b44ULL},
    {0x711405b6106ea919ULL, 0x0971b698f0e3786dULL},
    {0x5a766af80d255414ULL, 0x078e2bad8d82c6bdULL},
    {0x485ebbf9a41ddcdcULL, 0x6c71bc8ad79bd231ULL},
    {0x73cac65c39c96161ULL, 0x2d82c7448c2c8382ULL},
    {0x5ca23849c7d44de7ULL, 0x3e023903a356cf9bULL},
    {0x4a1b603b06437185ULL, 0x7e682d9c82abd949ULL},
    {0x76923391a39f1c09ULL, 0x4a4048fa6aac8edbULL},
    {0x5edb5c7482e5b007ULL, 0x55003a61eef07249ULL},
    {0x4be2b05d35848cd2ULL, 0x773361e7f259f507ULL},
    {0x796ab3c855a0e151ULL, 0x3eb89ca6508fee71ULL},
    {0x6122296d114d810dULL, 0x7efa16eb73a6585bULL},
    {0x4db4edf0daa4673eULL, 0x3261abef8fb846afULL},
    {0x7c54afe7c43a3ecaULL, 0x1d691318e5f3a44bULL},
    {0x6376f31fd02e98a1ULL, 0x64540f471e5c836fULL},
    {0x4f925c1973587a1bULL, 0x0376729f4b7d35f3ULL},
    {0x7f50935bebc0c35eULL, 0x38bd84321261efebULL},
    {0x65da0f7cbc9a35e5ULL, 0x13cad0280eb4bfefULL},
    {0x517b3f96fd482b1dULL, 0x5ca240200bc3ccbfULL},
    {0x412f66126439bc17ULL, 0x63b50019a3030a33ULL},
    {0x684bd683d38f9359ULL, 0x1f88002904d1a9eaULL},
    {0x536fdecfdc72dc47ULL, 0x32d3335403daee55ULL},
    {0x42bfe57316c249d2ULL, 0x5bdc291003158b77ULL},
    {0x6acca251be03a951ULL, 0x12f9db4cd1bc1258ULL},
    {0x557081dafe695440ULL, 0x7594af70a7c9a847ULL},
    {0x445a017bfebaa9cdULL, 0x4476f2c0863aed06ULL},
    {0x6d5ccf2ccac442e2ULL, 0x3a57eacda3917b3cULL},
    {0x577d728a3bd03581ULL, 0x7b7988a482dac8fdULL},
    {0x45fdf53b630cf79bULL, 0x15fad3b6cf156d97ULL},
    {0x6ffcbb923814bf5eULL, 0x565e1f8ae4ef15beULL},
    {0x5996fc74f9aa32b2ULL, 0x11e4e608b725aaffULL},
    {0x47abfd2a6154f55bULL, 0x27ea51a0928488ccULL},
    {0x72acc843ceee555eULL, 0x7310829a84074146ULL},
    {0x5bbd6d030bf1dde5ULL, 0x42739baed005cdd2ULL},
    {0x49645735a327e4b7ULL, 0x4ec2e2f24004a4a8ULL},
    {0x756d5855d1d96df2ULL, 0x4ad16b1d333aa10cULL},
    {0x5df11377db1457f5ULL, 0x2241227dc2954da3ULL},
    {0x4b2742c648dd132aULL, 0x4e9a81fe35443e1cULL},
    {0x783ed13d4161b844ULL, 0x175d9cc9eed39694ULL},
    {0x603240fdcde7c69cULL, 0x7917b0a18bdc7876ULL},
    {0x4cf500cb0b1fd217ULL, 0x1412f3b46fe39392ULL},
    {0x7b219ade7832e9beULL, 0x535185ed7fd285b6ULL},
    {0x628148b1f9c25498ULL, 0x42a79e57997537c5ULL},
    {0x4ecdd3c1949b76e0ULL, 0x3552e512e12a9304ULL},
    {0x7e161f9c20f8be33ULL, 0x6eeb081e3510eb39ULL},
    {0x64de7fb01a609829ULL, 0x3f226ce4f740bc2eULL},
    {0x50b1ffc0151a1354ULL, 0x3281f0b72c33c9beULL},
    {0x408e66334414dc43ULL, 0x42018d5f568fd498ULL},
    {0x674a3d1ed354939fULL, 0x1ccf48988a7fba8dULL},
    {0x52a1ca7f0f76dc7fULL, 0x30a5d3ad3b99620bULL},
    {0x421b0865a5f8b065ULL, 0x73b7dc8a96144e6fULL},
    {0x69c4da3c3cc11a3cULL, 0x52bfc7442353b0b1ULL},
    {0x549d7b6363cdae96ULL, 0x756639034f7626f4ULL},
    {0x43b12f82b63e2545ULL, 0x4451c735d92b525dULL},
    {0x6c4eb26abd303ba2ULL, 0x3a1c71efc1deea2eULL},
    {0x56a55b889759c94eULL, 0x61b05b2634b254f2ULL},
    {0x45511606df7b0772ULL, 0x1af37c1e908eaa5bULL},
    {0x6ee8233e325e7250ULL, 0x2b1f2cfdb41776f8ULL},
    {0x58b9b5cb5b7ec1d9ULL, 0x6f4c23fe29ac5f2dULL},
    {0x46faf7d5e2cbce47ULL, 0x72a34ffe87bd18f1ULL},
    {0x71918c896adfb073ULL, 0x04387ffda5fb5b1bULL},
    {0x5adad6d4557fc05cULL, 0x0360666484c915afULL},
    {0x48af1243779966b0ULL, 0x02b3851d3707448cULL},
    {0x744b506bf28f0ab3ULL, 0x1dec082ebe720746ULL},
    {0x5d090d2328726ef5ULL, 0x64bcd358985b3905ULL},
    {0x4a6da41c205b8bf7ULL, 0x6a30a913ad15c738ULL},
    {0x7715d36033c5acbfULL, 0x5d1aa81f7b560b8cULL},
    {0x5f44a919c3048a32ULL, 0x7daeece5fc44d609ULL},
    {0x4c36edae359d3b5bULL, 0x7e258a51969d7808ULL},
    {0x79f17c49ef61f893ULL, 0x16a276e8f0fbf33fULL},
    {0x618dfd07f2b4c6dcULL, 0x121b9253f3fcc299ULL},
    {0x4e0b30d328909f16ULL, 0x41afa84329970214ULL},
    {0x7cdeb4850db431bdULL, 0x4f7f739ea8f19cedULL},
    {0x63e55d373e29c164ULL, 0x3f99294bba5ae3f1ULL},
    {0x4feab0f8fe87cde9ULL, 0x7fadbaa2fb7be98dULL},
    {0x7fdde7f4ca72e30fULL, 0x7f7c5dd1925fdc15ULL},
    {0x664b1ff7085be8d9ULL, 0x4c637e4141e649abULL},
    {0x51d5b32c06afed7aULL, 0x704f983434b83aefULL},
    {0x4177c2899ef32462ULL, 0x26a6135cf6f9c8bfULL},
    {0x68bf9da8fe51d3d0ULL, 0x3dd685618b294132ULL},
    {0x53cc7e20cb74a973ULL, 0x4b12044e08edcdc2ULL},
    {0x4309fe80a2c3bac2ULL, 0x6f419d0b3a57d7ceULL},
    {0x6b4330cdd1392ad1ULL, 0x320294dec3bfbfb0ULL},
    {0x55cf5a3e40fa88a7ULL, 0x419baa4bcfcc995aULL},
    {0x44a5e1cb672ed3b9ULL, 0x1ae2eea30ca3ade1ULL},
    {0x6dd636123eb152c1ULL, 0x77d17dd1add2afcfULL},
    {0x57de91a832277567ULL, 0x797464a7be42263fULL},
    {0x464ba7b9c1b92ab9ULL, 0x4790508631ce84ffULL},
    {0x70790c5c6928445cULL, 0x0c1a1a704fb0d4ccULL},
    {0x59fa7049edb9d049ULL, 0x567b4859d95a43d6ULL},
    {0x47fb8d07f161736eULL, 0x11fc39e17aae9cabULL},
    {0x732c14d98235857dULL, 0x032d2968c44a9445ULL},
    {0x5c2343e134f79dfdULL, 0x4f575453d03ba9d1ULL},
    {0x49b5cfe75d92e4caULL, 0x72ac4376402fbb0eULL},
    {0x75efb30bc8eb07abULL, 0x0446d256cd192b49ULL},
    {0x5e595c096d88d2efULL, 0x1d0575123dadbc3aULL},
    {0x4b7ab0078ad3dbf2ULL, 0x4a6ac40e97be302fULL},
    {0x78c44cd8de1fc650ULL, 0x771139b0f2c9e6b1ULL},
    {0x609d0a4718196b73ULL, 0x78da948d8f07ebc1ULL},
    {0x4d4a6e9f467abc5cULL, 0x60aedd3e0c065634ULL},
    {0x7baa4a9870c46094ULL, 0x344afb9679a3bd20ULL},
    {0x62eea2138d69e6ddULL, 0x103bfc78614fca80ULL},
    {0x4f254e760abb1f17ULL, 0x26966393810ca200ULL},
    {0x7ea21723445e9825ULL, 0x2423d2859b476999ULL},
    {0x654e78e9037ee01dULL, 0x69b642047c392148ULL},
    {0x510b93ed9c658017ULL, 0x6e2b680396941aa0ULL},
    {0x40d60ff149eaccdfULL, 0x71bc53361210154dULL},
    {0x67bce64edcaae166ULL, 0x1c6085235019bbaeULL},
    {0x52fd850be3bbe784ULL, 0x7d1a041c40149625ULL},
    {0x42646a6fe9631f9dULL, 0x4a7b367d0010781dULL},
    {0x6a3a43e642383295ULL, 0x5d91f0c8001a59c8ULL},
    {0x54fb698501c68edeULL, 0x17a7f3d3334847d4ULL},
    {0x43fc546a67d20be4ULL, 0x79532975c2a03976ULL},
    {0x6cc6ed770c83463bULL, 0x0eeb75893766c256ULL},
    {0x57058ac5a39c382fULL, 0x25892ad42c523512ULL},
    {0x459e089e1c7cf9bfULL, 0x37a0ef102374f742ULL},
    {0x6f6340fcfa618f98ULL, 0x59017e8038bb2536ULL},
    {0x591c33fd951ad946ULL, 0x7a67986693c8ea91ULL},
    {0x4749c33144157a9fULL, 0x151fad1edca0bba8ULL},
    {0x720f9eb539bbf765ULL, 0x0832ae97c76792a5ULL},
    {0x5b3fb22a94965f84ULL, 0x068ef21305ec7551ULL},
    {0x48ffc1bbaa11e603ULL, 0x1ed8c1a8d189f774ULL},
    {0x74cc692c434fd66bULL, 0x4af4690e1c0ff253ULL},
    {0x5d705423690cab89ULL, 0x225d20d816732843ULL},
    {0x4ac0434f873d5607ULL, 0x35174d79ab8f5369ULL},
    {0x779a054c0b955672ULL, 0x21bee25c45b21f0eULL},
    {0x5fae6aa33c77785bULL, 0x3498b5169e2818d8ULL},
    {0x4c8b888296c5f9e2ULL, 0x5d46f7454b534713ULL},
    {0x7a78da6a8ad65c9dULL, 0x7ba4bed545520b52ULL},
    {0x61fa48553bdeb07eULL, 0x2fb6ff110441a2a8ULL},
    {0x4e61d37763188d31ULL, 0x72f8cc0d9d014eedULL},
    {0x7d6952589e8daeb6ULL, 0x1e5ae015c80217e1ULL},
    {0x645441e07ed7bef8ULL, 0x1848b344a001acb4ULL},
    {0x504367e6cbdfcbf9ULL, 0x603a2903b3348a2aULL},
    {0x4035ecb8a3196ffbULL, 0x002e873628f6d4eeULL},
    {0x66bcadf43828b32bULL, 0x19e40b89db2487e3ULL},
    {0x52308b29c686f5bcULL, 0x14b66fa17c1d3983ULL},
    {0x41c06f549ed25e30ULL, 0x1091f2e7967dc79cULL},
    {0x6933e554315096b3ULL, 0x341cb7d8f0c93f5fULL},
    {0x542984435aa6def5ULL, 0x767d5fe0c0a0ff80ULL},
    {0x435469cf7bb8b25eULL, 0x2b977fe70080cc66ULL},
    {0x6bba42e592c11d63ULL, 0x5f58cca4cd9ae0a3ULL},
    {0x562e9beadbcdb11cULL, 0x4c470a1d7148b3b6ULL},
    {0x44f216557ca48db0ULL, 0x3d05a1b1276d5c92ULL},
    {0x6e5023bbfaa0e2b3ULL, 0x7b3c35e83f1560e9ULL},
    {0x58401c96621a4ef6ULL, 0x2f635e5365aab3edULL},
    {0x4699b0784e7b725eULL, 0x591c4b75eaeef658ULL},
    {0x70f5e726e3f8b6fdULL, 0x74fa125644b18a26ULL},
    {0x5a5e5285832d5f31ULL, 0x43fb41de9d5ad4ebULL},
    {0x484b75379c244c27ULL, 0x4ffc34b2177bdd89ULL},
    {0x73abeebf603a1372ULL, 0x4cc6bab68bf96274ULL},
    {0x5c898bcc4cfb42c2ULL, 0x0a38955ed6611b90ULL},
    {0x4a07a309d72f689bULL, 0x21c6dde5784dafa7ULL},
    {0x76729e762518a75eULL, 0x693e2fd58d49190bULL},
    {0x5ec2185e8413b918ULL, 0x5431bfde0aa0e0d5ULL},
    {0x4bce79e536762dadULL, 0x29c1664b3bb3e711ULL},
    {0x794a5ca1f0bd15e2ULL, 0x0f9bd6dec5eca4e8ULL},
    {0x61084a1b26fdab1bULL, 0x2616457f04bd50baULL},
    {0x4da03b48ebfe227cULL, 0x1e783798d09773c8ULL},
    {0x7c33920e46636a60ULL, 0x30c058f480f252d9ULL},
    {0x635c74d8384f884dULL, 0x0d66ad9067284247ULL},
    {0x4f7d2a469372d370ULL, 0x711ef14052869b6cULL},
    {0x7f2eaa0a85848581ULL, 0x34fe4ecd50d75f14ULL},
    {0x65beee6ed136d134ULL, 0x2a650bd773df7f43ULL},
    {0x51658b8bda9240f6ULL, 0x551da312c319329cULL},
    {0x411e093caedb672bULL, 0x5db14f4235adc217ULL},
    {0x68300ec77e2bd845ULL, 0x7c4ee536bc49368aULL},
    {0x5359a56c64efe037ULL, 0x7d0bea92303a9208ULL},
    {0x42ae1df050bfe693ULL, 0x173cbba8269541a0ULL},
    {0x6ab02fe6e79970ebULL, 0x3ec792a6a422029aULL},
    {0x5559bfebec7ac0bcULL, 0x3239421ee9b4cee1ULL},
    {0x4447ccbcbd2f0096ULL, 0x5b6101b25490a581ULL},
    {0x6d3fadfac84b3424ULL, 0x2bce691d541aa268ULL},
    {0x576624c8a03c29b6ULL, 0x563eba7ddce21b87ULL},
    {0x45eb50a08030215eULL, 0x78322ecb171b4939ULL},
    {0x6fdee76733803564ULL, 0x59e9e47824f87527ULL},
    {0x597f1f85c2ccf783ULL, 0x6187e9f9b72d2a86ULL},
    {0x4798e6049bd72c69ULL, 0x346cbb2e2c242205ULL},
    {0x728e3cd42c8b7a42ULL, 0x20adf849e039d007ULL},
    {0x5ba4fd768a092e9bULL, 0x33be603b19c7d99fULL},
    {0x4950cac53b3a8bafULL, 0x42feb3627b0647b3ULL},
    {0x754e113b91f745e5ULL, 0x5197856a5e7072b8ULL},
    {0x5dd80dc941929e51ULL, 0x27ac6abb7ec05bc6ULL},
    {0x4b133e3a9adbb1daULL, 0x52f05562cbcd1638ULL},
    {0x781ec9f75e2c4fc4ULL, 0x1e4d556adfae89f3ULL},
    {0x6018a192b1bd0c9cULL, 0x7ea444557fbed4c3ULL},
    {0x4ce0814227ca707dULL, 0x4bb69d1132ff109cULL},
    {0x7b00ced03faa4d95ULL, 0x5f8a94e851981a93ULL},
    {0x62670bd9cc883e11ULL, 0x32d543ed0e134875ULL},
    {0x4eb8d647d6d364daULL, 0x5bddcff0d80f6d2bULL},
    {0x7df48a0c8aebd491ULL, 0x12fc7fe7c018aeabULL},
    {0x64c3a1a3a25643a7ULL, 0x28c9ffec99ad5889ULL},
    {0x509c814fb511cfb9ULL, 0x0707fff07af113a1ULL},
    {0x407d343fc40e3fc7ULL, 0x1f39998d2f2742e7ULL},
    {0x672eb9ffa016cc71ULL, 0x7ec28f484b7204a4ULL},
    {0x528bc7ffb345705bULL, 0x189ba5d36f8e6a1dULL},
    {0x42096ccc8f6ac048ULL, 0x7a161e42bfa521b1ULL},
    {0x69a8ae1418aacd41ULL, 0x435696d132a1cf81ULL},
    {0x5486f1a9ad557101ULL, 0x1c454574288172ceULL},
    {0x439f27baf1112734ULL, 0x169dd129ba0128a5ULL},
    {0x6c31d92b1b4ea520ULL, 0x242fb50f9001daa1ULL},
    {0x568e4755af721db3ULL, 0x368c90d940017bb4ULL},
    {0x453e9f77bf8e7e29ULL, 0x120a0d7a999ac95dULL},
    {0x6eca98bf98e3fd0eULL, 0x50101590f5c47561ULL},
    {0x58a213cc7a4ffda5ULL, 0x26734473f7d05de8ULL},
    {0x46e80fd6c83ffe1dULL, 0x6b8f69f65fd9e4b9ULL},
    {0x71734c8ad9fffcfcULL, 0x45b24323cc8fd45cULL},
    {0x5ac2a3a247fffd96ULL, 0x6af502830a0ca9e3ULL},
    {0x489bb61b6ccccadfULL, 0x08c402026e7087e9ULL},
    {0x742c569247ae1164ULL, 0x746cd003e3e73fdbULL},
    {0x5cf04541d2f1a783ULL, 0x76bd73364fec3315ULL},
    {0x4a59d101758e1f9cULL, 0x5efdf5c50cbcf5abULL},
    {0x76f61b3588e365c7ULL, 0x4b2fefa1adfb22abULL},
    {0x5f2b48f7a0b5eb06ULL, 0x08f3261af195b555ULL},
    {0x4c22a0c61a2b226bULL, 0x20c284e25ade2aabULL},
    {0x79d1013cf6ab6a45ULL, 0x1ad0d49d5e304444ULL},
    {0x617400fd9222bb6aULL, 0x48a7107de4f369d0ULL},
    {0x4df6673141b562bbULL, 0x53b8d9fe50c2bb0dULL},
    {0x7cbd71e869223792ULL, 0x52c15cca1ad12b48ULL},
    {0x63cac186ba81c60eULL, 0x75677d6e7bda8906ULL},
    {0x4fd5679efb9b04d8ULL, 0x5dec645863153a6cULL},
    {0x7fbbd8fe5f5e6e27ULL, 0x497a3a2704eec3dfULL},
};
/* Gamma runtime: value display, float formatting, and format specs (spec §21.6.1). */

/* ---- value display (spec §21.6.1) ---------------------------------------------- */

static void gm_fmt_str(gm_buf *out, const char *s) { gm_buf_push(out, s, strlen(s)); }
static void gm_fmt_ch(gm_buf *out, char c) { gm_buf_push(out, &c, 1); }

/* The decimal digits of 0 to 99, two for each. */
static const char gm_digits[] =
    "0001020304050607080910111213141516171819202122232425262728293031323334353637383940414243444546474849"
    "5051525354555657585960616263646566676869707172737475767778798081828384858687888990919293949596979899";

/* The decimal digits of v, before `end` (at most 20 bytes); returns where they start. Two at a
 * time: half the divisions. */
static char *gm_u64_dec(char *end, uint64_t v) {
    while (v >= 100) {
        uint64_t q = v / 100;
        end -= 2;
        memcpy(end, &gm_digits[2 * (v - q * 100)], 2);
        v = q;
    }
    if (v >= 10) {
        end -= 2;
        memcpy(end, &gm_digits[2 * v], 2);
    } else *--end = (char)('0' + (int)v);
    return end;
}

/* The decimal digits of v, before `end` (at most 39 bytes); returns where they start. */
static char *gm_u128_dec(char *end, unsigned __int128 v) {
    /* 19 digits at a time, with the few divisions of 128 bits that takes. */
    const uint64_t e19 = 10000000000000000000ull;
    while (v > UINT64_MAX) {
        unsigned __int128 q = v / e19;
        char *low = gm_u64_dec(end, (uint64_t)(v - q * e19));
        end -= 19;
        while (low > end) *--low = '0';
        v = q;
    }
    return gm_u64_dec(end, (uint64_t)v);
}

/* The decimal form of the integer of type t at p, before `end` (at most 40 bytes); returns
 * where it starts. */
static char *gm_int_dec(char *end, const gm_type *t, const uint8_t *p) {
    unsigned bits = t->bits;
    if (t->size <= 8 && bits <= 64) {
        /* The common widths, without 128-bit division. */
        uint64_t raw = 0;
        if (t->size == 8) memcpy(&raw, p, 8);
        else if (t->size == 4) {
            uint32_t w;
            memcpy(&w, p, 4);
            raw = w;
        } else {
            for (size_t i = t->size; i > 0; i--) raw = (raw << 8) | *gm_ibp(p, t->size, i - 1);
        }
        uint64_t mask = bits >= 64 ? ~(uint64_t)0 : (((uint64_t)1 << bits) - 1);
        raw &= mask;
        if (t->is_signed && bits > 0 && ((raw >> (bits - 1)) & 1) != 0) {
            end = gm_u64_dec(end, (~raw + 1) & mask); /* |value| as an unsigned number */
            *--end = '-';
            return end;
        }
        return gm_u64_dec(end, raw);
    }
    unsigned __int128 raw = gm_load_u128(p, t->size);
    unsigned __int128 mask = bits >= 128 ? ~(unsigned __int128)0 : (((unsigned __int128)1 << bits) - 1);
    raw &= mask;
    if (t->is_signed && bits > 0 && ((raw >> (bits - 1)) & 1) != 0) {
        end = gm_u128_dec(end, (~raw + 1) & mask);
        *--end = '-';
        return end;
    }
    return gm_u128_dec(end, raw);
}

static void gm_fmt_int(gm_buf *out, const gm_type *t, const uint8_t *p) {
    char buf[40], *end = buf + sizeof buf;
    char *at = gm_int_dec(end, t, p);
    gm_buf_push(out, at, (size_t)(end - at));
}

/* binary16 -> double, exactly. */
static double gm_f16_to_f64(uint16_t h) {
    uint64_t sign = (uint64_t)(h >> 15) << 63;
    unsigned exp = (h >> 10) & 0x1f;
    uint64_t man = h & 0x3ff;
    uint64_t bits;
    double d;
    if (exp == 0) {
        d = (double)man / 16777216.0; /* man * 2^-24 */
        memcpy(&bits, &d, 8);
        bits |= sign;
    } else if (exp == 0x1f) {
        bits = sign | (0x7ffull << 52) | (man << 42);
    } else {
        bits = sign | ((uint64_t)(exp - 15 + 1023) << 52) | (man << 42);
    }
    memcpy(&d, &bits, 8);
    return d;
}


#define GM_MASK63 0x7fffffffffffffffULL

static uint64_t gm_mulhi(uint64_t a, uint64_t b) {
    return (uint64_t)(((unsigned __int128)a * b) >> 64);
}

/* g * cp, scaled down by 2^125 and rounded to odd, so that comparisons with the scaled
 * interval ends stay exact. */
static uint64_t gm_rop(const uint64_t *g, uint64_t cp) {
    uint64_t x1 = gm_mulhi(g[1], cp);
    uint64_t y0 = g[0] * cp;
    uint64_t y1 = gm_mulhi(g[0], cp);
    uint64_t z = (y0 >> 1) + x1;
    uint64_t vbp = y1 + (z >> 63);
    return vbp | (((z & GM_MASK63) + GM_MASK63) >> 63);
}

/* The shortest decimal digits (no trailing zeros, at least one) that read back as the
 * same value at the given width, and the decimal exponent of the first digit. Among the
 * shortest digit strings that read back, the one nearest the exact value of x wins, and an
 * exact tie goes to the even last digit. x is positive and finite, and exactly representable
 * at that width. */
static void gm_shortest(double x, unsigned bits, char *digits, int *exp10) {
    /* x = c * 2^q; cmin is the smallest normal significand and qmin the exponent of the
     * subnormals. */
    uint64_t c, cmin;
    int q, qmin;
    if (bits == 16) {
        uint16_t h = gm_f64_to_f16(x);
        unsigned be = (h >> 10) & 0x1fu;
        c = (h & 0x3ffu) | (be != 0 ? 0x400u : 0u);
        q = be != 0 ? (int)be - 25 : -24;
        qmin = -24;
        cmin = 1u << 10;
    } else if (bits == 32) {
        float f = (float)x;
        uint32_t u;
        memcpy(&u, &f, 4);
        unsigned be = (u >> 23) & 0xffu;
        c = (u & 0x7fffffu) | (be != 0 ? 0x800000u : 0u);
        q = be != 0 ? (int)be - 150 : -149;
        qmin = -149;
        cmin = 1u << 23;
    } else {
        uint64_t u;
        memcpy(&u, &x, 8);
        unsigned be = (unsigned)((u >> 52) & 0x7ffu);
        c = (u & 0xfffffffffffffULL) | (be != 0 ? 1ULL << 52 : 0);
        q = be != 0 ? (int)be - 1075 : -1074;
        qmin = -1074;
        cmin = 1ULL << 52;
    }
    unsigned out = (unsigned)(c & 1); /* the interval ends belong to it iff c is even */
    uint64_t cb = c << 2, cbr = cb + 2, cbl;
    int k;
    if (c != cmin || q == qmin) {
        cbl = cb - 2;
        k = (int)(((int64_t)q * 661971961083LL) >> 41); /* floor(log10(2^q)) */
    } else {
        /* The interval below is half as wide: floor(log10(3/4 * 2^q)). */
        cbl = cb - 1;
        k = (int)(((int64_t)q * 661971961083LL - 274743187321LL) >> 41);
    }
    int h = q + (int)(((int64_t)(-k) * 913124641741LL) >> 38) + 2; /* floor(-k * log2(10)) */
    const uint64_t *g = gm_g10[k - GM_G10_KMIN];
    uint64_t vb = gm_rop(g, cb << h), vbl = gm_rop(g, cbl << h), vbr = gm_rop(g, cbr << h);
    uint64_t s = vb >> 2, t = s + 1, r;
    /* A candidate with one digit fewer is a multiple of ten around s; the interval is
     * narrower than ten units, so at most one of them lies in it. */
    uint64_t sp10 = s / 10 * 10, tp10 = sp10 + 10;
    int upin = vbl + out <= sp10 << 2, wpin = (tp10 << 2) + out <= vbr;
    if (upin != wpin) {
        r = upin ? sp10 : tp10;
    } else {
        int uin = vbl + out <= s << 2, win = (t << 2) + out <= vbr;
        if (uin != win) {
            r = uin ? s : t;
        } else {
            int64_t cmp = (int64_t)(vb - ((s + t) << 1));
            r = cmp < 0 || (cmp == 0 && (s & 1) == 0) ? s : t;
        }
    }
    /* The digits of r * 10^k, without trailing zeros. */
    while (r % 10 == 0) {
        r /= 10;
        k++;
    }
    char rev[24];
    int n = 0;
    for (; r > 0; r /= 10) rev[n++] = (char)('0' + r % 10);
    for (int i = 0; i < n; i++) digits[i] = rev[n - 1 - i];
    digits[n] = '\0';
    *exp10 = k + n - 1;
}

/* The display form of a float (§21.6.1): "nan", "inf", "-inf", "0", "-0", else the shortest
 * round-trip digits in positional notation for decimal exponents -6..=20 and scientific
 * (`d.ddde<exp>`) otherwise. */
static void gm_fmt_float(gm_buf *out, const gm_type *t, const uint8_t *p) {
    double x;
    if (t->bits == 16) {
        uint16_t h;
        memcpy(&h, p, 2);
        x = gm_f16_to_f64(h);
    } else if (t->bits == 32) {
        float f;
        memcpy(&f, p, 4);
        x = (double)f;
    } else {
        memcpy(&x, p, 8);
    }
    if (__builtin_isnan(x)) return gm_fmt_str(out, "nan");
    if (__builtin_isinf(x)) return gm_fmt_str(out, x > 0 ? "inf" : "-inf");
    if (x == 0) return gm_fmt_str(out, __builtin_signbit(x) ? "-0" : "0");
    if (x < 0) {
        gm_fmt_ch(out, '-');
        x = -x;
    }
    char digits[24];
    int exp;
    gm_shortest(x, t->bits, digits, &exp);
    int nd = (int)strlen(digits);
    if (exp >= -6 && exp <= 20) {
        if (exp >= 0) {
            int int_len = exp + 1;
            if (nd <= int_len) {
                gm_buf_push(out, digits, (size_t)nd);
                for (int i = nd; i < int_len; i++) gm_fmt_ch(out, '0');
            } else {
                gm_buf_push(out, digits, (size_t)int_len);
                gm_fmt_ch(out, '.');
                gm_buf_push(out, digits + int_len, (size_t)(nd - int_len));
            }
        } else {
            gm_fmt_str(out, "0.");
            for (int i = 0; i < -exp - 1; i++) gm_fmt_ch(out, '0');
            gm_buf_push(out, digits, (size_t)nd);
        }
    } else {
        gm_fmt_ch(out, digits[0]);
        if (nd > 1) {
            gm_fmt_ch(out, '.');
            gm_buf_push(out, digits + 1, (size_t)(nd - 1));
        }
        char e[16];
        int n = snprintf(e, sizeof e, "e%d", exp);
        gm_buf_push(out, e, (size_t)n);
    }
}

/* Whether the n bytes at p are one complete, well-formed UTF-8 sequence. */
static bool gm_utf8_seq_ok(const uint8_t *p, size_t n) {
    uint8_t lo = 0x80, hi = 0xbf;
    if (n == 2 && p[0] >= 0xc2 && p[0] <= 0xdf) {
        /* any continuation byte */
    } else if (n == 3 && p[0] >= 0xe0 && p[0] <= 0xef) {
        if (p[0] == 0xe0) lo = 0xa0;
        if (p[0] == 0xed) hi = 0x9f;
    } else if (n == 4 && p[0] >= 0xf0 && p[0] <= 0xf4) {
        if (p[0] == 0xf0) lo = 0x90;
        if (p[0] == 0xf4) hi = 0x8f;
    } else {
        return false;
    }
    if (p[1] < lo || p[1] > hi) return false;
    for (size_t i = 2; i < n; i++) {
        if (p[i] < 0x80 || p[i] > 0xbf) return false;
    }
    return true;
}

static void gm_fmt_hex_escape(gm_buf *out, uint8_t b) {
    static const char hex[] = "0123456789abcdef";
    char e[4] = {'\\', 'x', hex[b >> 4], hex[b & 15]};
    gm_buf_push(out, e, 4);
}

/* Appends the bytes quoted with escapes; valid UTF-8 sequences are kept as they are. */
static void gm_quote_bytes(gm_buf *out, const uint8_t *s, size_t n) {
    gm_fmt_ch(out, '"');
    size_t i = 0;
    while (i < n) {
        uint8_t b = s[i];
        switch (b) {
        case '"': gm_fmt_str(out, "\\\""); break;
        case '\\': gm_fmt_str(out, "\\\\"); break;
        case '\n': gm_fmt_str(out, "\\n"); break;
        case '\r': gm_fmt_str(out, "\\r"); break;
        case '\t': gm_fmt_str(out, "\\t"); break;
        case 0: gm_fmt_str(out, "\\0"); break;
        default:
            if (b >= 0x20 && b <= 0x7e) {
                gm_fmt_ch(out, (char)b);
            } else if (b >= 0x80) {
                size_t len = b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : b >= 0xc2 ? 2 : 0;
                if (b > 0xf4) len = 0;
                if (len > 0 && i + len <= n && gm_utf8_seq_ok(s + i, len)) {
                    gm_buf_push(out, s + i, len);
                    i += len;
                    continue;
                }
                gm_fmt_hex_escape(out, b);
            } else {
                gm_fmt_hex_escape(out, b);
            }
        }
        i++;
    }
    gm_fmt_ch(out, '"');
}

/* Reads an unsigned integer of n (at most 8) bytes. */
static uint64_t gm_load_uint(const uint8_t *p, uint32_t n) { return (uint64_t)gm_load_u128(p, n > 8 ? 8 : n); }

static uint64_t gm_load_ptr(const uint8_t *p) {
    uintptr_t v;
    memcpy(&v, p, sizeof v);
    return (uint64_t)v;
}

#ifdef GM_SAFE
#define GM_FARG gm_sview
#define GM_FVAL gm_sview
#define GM_FVIEW(arg) (arg)
#define GM_FPTR(sv) ((sv).p)
#define GM_FAT(sv, off) gm_sview_at((sv), (off))
#define GM_FTMP(buf) ((gm_sview){(buf), NULL, 0})
static inline gm_sview gm_sview_slice(gm_sview sv, uint64_t n, size_t elem_size) {
    uintptr_t addr = (uintptr_t)gm_load_ptr(sv.p);
    uint64_t cap = (sv.c != NULL && sv.c_len > 0) ? sv.c[0] : 0;
    if (n == 0) return (gm_sview){(const uint8_t *)addr, NULL, 0};
    return gm_safe_mem_view((gm_sptr){addr, cap}, gm_safe_bytes(n, elem_size), NULL, 0, 0);
}
#else
#define GM_FARG const void *
#define GM_FVAL const uint8_t *
#define GM_FVIEW(arg) ((const uint8_t *)(arg))
#define GM_FPTR(sv) (sv)
#define GM_FAT(sv, off) ((sv) + (off))
#define GM_FTMP(buf) (buf)
static inline const uint8_t *gm_sview_slice(const uint8_t *v, uint64_t n, size_t elem_size) {
    (void)n;
    (void)elem_size;
    const uint8_t *data;
    memcpy(&data, v, sizeof data);
    return data;
}
#endif

static void gm_fmt_seq(gm_buf *out, const gm_type *elem, GM_FVAL data, uint64_t n) {
    gm_fmt_ch(out, '[');
    for (uint64_t i = 0; i < n; i++) {
        if (i > 0) gm_fmt_str(out, ", ");
        gm_format(out, elem, GM_FAT(data, (size_t)(i * elem->size)), false);
    }
    gm_fmt_ch(out, ']');
}

/* The elements of a tuple-like list of fields, separated by ", " (named ones as `name: v`). */
static void gm_fmt_fields(gm_buf *out, const gm_type *t, GM_FVAL v) {
    for (uint32_t i = 0; i < t->nfields; i++) {
        const gm_field *f = &t->fields[i];
        if (i > 0) gm_fmt_str(out, ", ");
        if (t->named && f->name != NULL) {
            gm_fmt_str(out, f->name);
            gm_fmt_str(out, ": ");
        }
        gm_format(out, f->type, GM_FAT(v, f->offset), false);
    }
}

GM_API void gm_format(gm_buf *out, const gm_type *t, GM_FARG arg, bool top) {
    GM_FVAL sv = GM_FVIEW(arg);
    const uint8_t *v = GM_FPTR(sv);
    switch (t->kind) {
    case GM_K_INT: gm_fmt_int(out, t, v); break;
    case GM_K_FLOAT: gm_fmt_float(out, t, v); break;
    case GM_K_BOOL: gm_fmt_str(out, v[0] != 0 ? "true" : "false"); break;
    case GM_K_PTR: {
        char buf[32];
        int n = snprintf(buf, sizeof buf, "0x%llx", (unsigned long long)gm_load_ptr(v));
        gm_buf_push(out, buf, (size_t)n);
        break;
    }
    case GM_K_SLICE: {
        uint64_t n = gm_load_ptr(v + sizeof(void *));
        const gm_type *e = t->elem;
        GM_FVAL data = gm_sview_slice(sv, n, e->size);
        if (e->kind == GM_K_INT && e->bits == 8 && !e->is_signed) {
            if (top) {
                gm_buf_push(out, GM_FPTR(data), (size_t)n);
            } else {
                gm_quote_bytes(out, GM_FPTR(data), (size_t)n);
            }
        } else {
            gm_fmt_seq(out, e, data, n);
        }
        break;
    }
    case GM_K_ARRAY: gm_fmt_seq(out, t->elem, sv, t->len); break;
    case GM_K_TUPLE:
        gm_fmt_ch(out, '(');
        gm_fmt_fields(out, t, sv);
        if (t->nfields == 1 && !t->named) gm_fmt_ch(out, ',');
        gm_fmt_ch(out, ')');
        break;
    case GM_K_OPTIONAL: {
        bool present = t->flag_offset == GM_NICHE ? gm_load_ptr(v) != 0 : v[t->flag_offset] != 0;
        if (present) {
            gm_format(out, t->elem, sv, false);
        } else {
            gm_fmt_str(out, "null");
        }
        break;
    }
    case GM_K_RESULT:
        if (v[t->tag_offset] != 0) {
            gm_fmt_ch(out, '!');
            gm_format(out, t->err, GM_FAT(sv, t->payload_offset), false);
        } else {
            gm_format(out, t->elem, GM_FAT(sv, t->payload_offset), false);
        }
        break;
    case GM_K_STRUCT: {
        gm_fmt_str(out, t->name);
        gm_fmt_ch(out, '(');
        bool first = true;
        for (uint32_t i = 0; i < t->nfields; i++) {
            const gm_field *f = &t->fields[i];
            if (f->name != NULL && strcmp(f->name, "_") == 0) continue;
            if (!first) gm_fmt_str(out, ", ");
            first = false;
            gm_fmt_str(out, f->name != NULL ? f->name : "");
            gm_fmt_str(out, ": ");
            gm_format(out, f->type, GM_FAT(sv, f->offset), false);
        }
        gm_fmt_ch(out, ')');
        break;
    }
    case GM_K_UNION: {
        uint64_t raw = gm_load_uint(v + t->tag_offset, t->tag_size);
        int64_t tag = (int64_t)raw;
        if (t->tag_signed && t->tag_size > 0 && t->tag_size < 8) {
            unsigned shift = 64 - 8u * t->tag_size;
            tag = (int64_t)(raw << shift) >> shift;
        }
        const gm_variant *var = NULL;
        for (uint32_t i = 0; i < t->nvariants; i++) {
            if (t->variants[i].tag == tag) {
                var = &t->variants[i];
                break;
            }
        }
        if (var == NULL) {
            gm_fmt_str(out, ".?");
            break;
        }
        gm_fmt_ch(out, '.');
        gm_fmt_str(out, var->name);
        if (var->payload != NULL) {
            const gm_type *pt = var->payload;
            GM_FVAL pv = GM_FAT(sv, t->payload_offset);
            gm_fmt_ch(out, '(');
            if (pt->kind == GM_K_TUPLE) {
                gm_fmt_fields(out, pt, pv);
            } else {
                gm_format(out, pt, pv, false);
            }
            gm_fmt_ch(out, ')');
        }
        break;
    }
    case GM_K_OPAQUE: gm_fmt_str(out, t->name); break;
    case GM_K_BITS: {
        unsigned __int128 whole = gm_load_u128(v, t->size);
        gm_fmt_str(out, t->name);
        gm_fmt_ch(out, '(');
        bool first = true;
        for (uint32_t i = 0; i < t->nfields; i++) {
            const gm_field *f = &t->fields[i];
            if (f->name != NULL && strcmp(f->name, "_") == 0) continue;
            if (!first) gm_fmt_str(out, ", ");
            first = false;
            gm_fmt_str(out, f->name != NULL ? f->name : "");
            gm_fmt_str(out, ": ");
            const gm_type *ft = f->type;
            unsigned w = ft->kind == GM_K_BOOL ? 1u : ft->bits;
            unsigned __int128 raw = whole >> f->offset;
            if (w < 128) raw &= (((unsigned __int128)1) << w) - 1;
            /* Sign-extend signed integers and signed tags from the field's width. */
            bool sign = (ft->kind == GM_K_INT && ft->is_signed) || (ft->kind == GM_K_UNION && ft->tag_signed);
            if (sign && w > 0 && w < 128 && ((raw >> (w - 1)) & 1)) raw |= ~(unsigned __int128)0 << w;
            uint8_t tmp[16] = {0};
            if (ft->kind == GM_K_UNION) {
                /* An enum's value is its tag at the tag offset. */
                gm_store_u128(tmp + ft->tag_offset, ft->tag_size, raw);
            } else {
                gm_store_u128(tmp, ft->size, raw);
            }
            gm_format(out, ft, GM_FTMP(tmp), false);
        }
        gm_fmt_ch(out, ')');
        break;
    }
    }
}

#ifdef GM_SAFE
GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, gm_sview arg, const void **data, uint64_t *cap) {
    *cap = 0;
#else
GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, const void *arg, const void **data) {
#endif
    GM_FVAL sv = GM_FVIEW(arg);
    const uint8_t *v = GM_FPTR(sv);
    switch (t->kind) {
    case GM_K_INT:
        *data = gm_int_dec((char *)scratch + GM_VIEW_SCRATCH, t, v);
        return (size_t)(scratch + GM_VIEW_SCRATCH - (const uint8_t *)*data);
    case GM_K_BOOL:
        *data = v[0] != 0 ? "true" : "false";
        return v[0] != 0 ? 4 : 5;
    case GM_K_SLICE:
        if (t->elem->kind == GM_K_INT && t->elem->bits == 8 && !t->elem->is_signed) {
            size_t len = (size_t)gm_load_ptr(v + sizeof(void *));
            GM_FVAL dv = gm_sview_slice(sv, len, 1);
            *data = GM_FPTR(dv);
#ifdef GM_SAFE
            if (len != 0) *cap = sv.c[0];
#endif
            return len;
        }
        break;
    default: break;
    }
    gm_format(b, t, sv, true);
    *data = b->data;
    return b->len;
}

GM_API _Noreturn void gm_trap_unwrap(const gm_type *t, GM_FARG v, const char *file, uint32_t line, uint32_t col) {
    gm_buf b = {0};
    gm_buf_push(&b, "unwrap of error value ", 22);
    gm_format(&b, t, v, false);
    gm_trap_bytes(b.data, b.len, file, line, col);
}

#undef GM_FARG
#undef GM_FVAL
#undef GM_FVIEW
#undef GM_FPTR
#undef GM_FAT
#undef GM_FTMP

/* ---- format specs (spec §21.6.1) ----------------------------------------------- */

/* Writes head and body padded to the spec's width, counted in Unicode scalar values. */
static void gm_spec_pad(gm_buf *out, const char *head, size_t hn, const uint8_t *body, size_t bn,
                        const gm_spec *s, bool number) {
    size_t len = 0;
    for (size_t i = 0; i < hn; i++) len += ((uint8_t)head[i] & 0xc0) != 0x80;
    for (size_t i = 0; i < bn; i++) len += (body[i] & 0xc0) != 0x80;
    size_t gap = s->width > len ? s->width - len : 0, before, after;
    if (s->zero) {
        gm_buf_push(out, head, hn);
        for (size_t i = 0; i < gap; i++) gm_fmt_ch(out, '0');
        gm_buf_push(out, body, bn);
        return;
    }
    switch (s->align) {
    case 1: before = 0, after = gap; break;
    case 2: before = gap, after = 0; break;
    case 3: before = gap / 2, after = gap - gap / 2; break;
    default: before = number ? gap : 0, after = number ? 0 : gap; break;
    }
    for (size_t i = 0; i < before; i++) gm_fmt_ch(out, (char)s->fill);
    gm_buf_push(out, head, hn);
    gm_buf_push(out, body, bn);
    for (size_t i = 0; i < after; i++) gm_fmt_ch(out, (char)s->fill);
}

/* The magnitude of an integer in base 2^shift (2, 8 or 16) into body; returns whether it is
 * negative. */
static bool gm_spec_radix(gm_buf *body, const gm_type *t, const uint8_t *p, unsigned shift, bool upper) {
    size_t n = t->size;
    uint8_t mbuf[16], *m = mbuf; /* integers have at most 128 bits */
    /* Work on the little-endian bytes of the value. */
    for (size_t i = 0; i < n; i++) m[i] = *gm_ibp(p, n, i);
    unsigned bits = t->bits;
    /* Clear the bits above the width. */
    for (size_t i = 0; i < n; i++) {
        size_t lo = i * 8;
        if (lo >= bits) m[i] = 0;
        else if (lo + 8 > bits) m[i] &= (uint8_t)((1u << (bits - lo)) - 1);
    }
    bool neg = t->is_signed && bits > 0 && ((m[(bits - 1) / 8] >> ((bits - 1) % 8)) & 1);
    if (neg) {
        unsigned carry = 1;
        for (size_t i = 0; i < n; i++) {
            unsigned v = (uint8_t)~m[i] + carry;
            m[i] = (uint8_t)v;
            carry = v >> 8;
        }
        for (size_t i = 0; i < n; i++) {
            size_t lo = i * 8;
            if (lo >= bits) m[i] = 0;
            else if (lo + 8 > bits) m[i] &= (uint8_t)((1u << (bits - lo)) - 1);
        }
    }
    const char *dig = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    size_t ndig = (bits + shift - 1) / shift;
    bool started = false;
    for (size_t d = ndig; d > 0; d--) {
        size_t bit = (d - 1) * shift;
        unsigned v = 0;
        for (unsigned k = 0; k < shift; k++) {
            size_t b = bit + k;
            if (b < (size_t)n * 8) v |= (unsigned)((m[b / 8] >> (b % 8)) & 1) << k;
        }
        if (v != 0) started = true;
        if (started) gm_fmt_ch(body, dig[v]);
    }
    if (!started) gm_fmt_ch(body, '0');
    return neg;
}

/* Rewrites printf's exponent ("e+05", "e-07") at the end of body, after its offset `from`,
 * in the display style ("e5", "e-7"). */
static void gm_spec_exp(gm_buf *body, size_t from) {
    size_t e = from;
    while (body->data[e] != 'e') e++;
    int x = 0;
    for (size_t i = e + 2; i < body->len; i++) x = x * 10 + (body->data[i] - '0');
    if (body->data[e + 1] == '-') x = -x;
    body->len = e;
    char tmp[16];
    int k = snprintf(tmp, sizeof tmp, "e%d", x);
    gm_buf_push(body, tmp, (size_t)k);
}

/* Appends n bytes of unspecified content to b; returns the first. */
static char *gm_buf_extend(gm_buf *b, size_t n) {
    size_t at = b->len;
    gm_buf_push(b, NULL, 0);
    for (size_t i = 0; i < n; i++) gm_fmt_ch(b, 0);
    return (char *)b->data + at;
}

#ifdef GM_SAFE
GM_API void gm_format_spec(gm_buf *out, const gm_type *t, gm_sview sv, const gm_spec *s) {
    const uint8_t *v = sv.p;
#else
GM_API void gm_format_spec(gm_buf *out, const gm_type *t, const void *vp, const gm_spec *s) {
    const uint8_t *v = (const uint8_t *)vp;
#endif
    /* An integer kind (d x X o b) on an array or slice of integers applies to each element. */
    bool int_kind = (s->kind >= 1 && s->kind <= 4) || s->kind == 7;
    if (int_kind && (t->kind == GM_K_ARRAY || t->kind == GM_K_SLICE) && t->elem->kind == GM_K_INT) {
        const uint8_t *data = v;
        uint64_t n = t->len;
        if (t->kind == GM_K_SLICE) {
            n = gm_load_ptr(v + sizeof(void *));
#ifdef GM_SAFE
            data = gm_sview_slice(sv, n, t->elem->size).p;
#else
            memcpy(&data, v, sizeof data);
#endif
        }
        gm_fmt_ch(out, '[');
        for (uint64_t i = 0; i < n; i++) {
            if (i > 0) gm_fmt_str(out, ", ");
#ifdef GM_SAFE
            gm_format_spec(out, t->elem, (gm_sview){data + i * t->elem->size, NULL, 0}, s);
#else
            gm_format_spec(out, t->elem, data + i * t->elem->size, s);
#endif
        }
        gm_fmt_ch(out, ']');
        return;
    }
    gm_buf body = {0};
    bool neg = false, finite = true, nan = false, number = true;
    if (t->kind == GM_K_INT) {
        if (s->kind >= 1 && s->kind <= 4) {
            unsigned shift = s->kind <= 2 ? 4 : s->kind == 3 ? 3 : 1;
            neg = gm_spec_radix(&body, t, v, shift, s->kind == 2);
        } else {
            gm_fmt_int(&body, t, v);
            if (body.len > 0 && body.data[0] == '-') {
                neg = true;
                memmove(body.data, body.data + 1, --body.len);
            }
        }
    } else if (t->kind == GM_K_FLOAT) {
        double x;
        if (t->bits == 16) {
            uint16_t h;
            memcpy(&h, v, 2);
            x = gm_f16_to_f64(h);
        } else if (t->bits == 32) {
            float f;
            memcpy(&f, v, 4);
            x = (double)f;
        } else {
            memcpy(&x, v, 8);
        }
        nan = __builtin_isnan(x);
        finite = !nan && !__builtin_isinf(x);
        neg = !nan && __builtin_signbit(x);
        double a = __builtin_fabs(x);
        if (nan) {
            gm_fmt_str(&body, "nan");
        } else if (!finite) {
            gm_fmt_str(&body, "inf");
        } else if (s->kind == 5 && s->precision >= 0) {
            int k = snprintf(NULL, 0, "%.*e", s->precision, a);
            size_t from = body.len;
            snprintf(gm_buf_extend(&body, (size_t)k + 1), (size_t)k + 1, "%.*e", s->precision, a);
            body.len--;
            gm_spec_exp(&body, from);
        } else if (s->kind == 5) {
            if (a == 0) {
                gm_fmt_str(&body, "0e0");
            } else {
                char digits[24], tmp[16];
                int e;
                gm_shortest(a, t->bits, digits, &e);
                gm_fmt_ch(&body, digits[0]);
                if (digits[1] != '\0') {
                    gm_fmt_ch(&body, '.');
                    gm_fmt_str(&body, digits + 1);
                }
                int k = snprintf(tmp, sizeof tmp, "e%d", e);
                gm_buf_push(&body, tmp, (size_t)k);
            }
        } else if (s->precision >= 0) {
            int k = snprintf(NULL, 0, "%.*f", s->precision, a);
            snprintf(gm_buf_extend(&body, (size_t)k + 1), (size_t)k + 1, "%.*f", s->precision, a);
            body.len--;
        } else {
            uint8_t pos[8];
            if (t->bits == 16) {
                uint16_t h = gm_f64_to_f16(a);
                memcpy(pos, &h, 2);
            } else if (t->bits == 32) {
                float f = (float)a;
                memcpy(pos, &f, 4);
            } else {
                memcpy(pos, &a, 8);
            }
            gm_fmt_float(&body, t, pos);
        }
    } else {
        number = false;
#ifdef GM_SAFE
        gm_format(&body, t, sv, s->kind != 6);
#else
        gm_format(&body, t, v, s->kind != 6);
#endif
        gm_spec_pad(out, "", 0, body.data, body.len, s, false);
        gm_buf_free(&body);
        return;
    }
    char head[4];
    size_t hn = 0;
    if (neg) head[hn++] = '-';
    else if (s->plus && !nan) head[hn++] = '+';
    if (s->alt) {
        head[hn++] = '0';
        head[hn++] = s->kind <= 2 ? 'x' : s->kind == 3 ? 'o' : 'b';
    }
    if (s->zero && !finite) {
        gm_spec s2 = *s;
        s2.zero = 0;
        s2.align = 2;
        gm_spec_pad(out, head, hn, body.data, body.len, &s2, number);
    } else {
        gm_spec_pad(out, head, hn, body.data, body.len, s, number);
    }
    gm_buf_free(&body);
}

/* ---- ambient effects ---------------------------------------------------------- */

#ifdef GM_FREESTANDING
/* No ambient handlers exist on a freestanding target (spec 3.7.1), so the generated code's
 * branches for them never run; these keep it compilable. */
GM_API void gm_write_out(const uint8_t *p, size_t len) { (void)p; (void)len; __builtin_trap(); }
GM_API void gm_write_err(const uint8_t *p, size_t len) { (void)p; (void)len; __builtin_trap(); }
GM_API void gm_flush(void) {}
#ifdef GM_SAFE
GM_API gm_sptr gm_args(size_t *count) { *count = 0; return GM_SPTR_NULL; }
GM_API bool gm_env_var(const uint8_t *name, size_t len, gm_sptr *value, size_t *value_len) {
    (void)name; (void)len; (void)value; (void)value_len;
    return false;
}
#else
GM_API const void *gm_args(size_t *count) { *count = 0; return NULL; }
GM_API bool gm_env_var(const uint8_t *name, size_t len, const uint8_t **value, size_t *value_len) {
    (void)name; (void)len; (void)value; (void)value_len;
    return false;
}
#endif
#else

/* The first failure to write the standard output or error (an errno value; a closed pipe is
 * not one: its reader has gone away), which makes the process end with status 1. */
static int gm_out_errno, gm_err_errno;

static void gm_note_failure(int *slot, int e) {
    if (e != EPIPE && *slot == 0) *slot = e != 0 ? e : EIO;
}

GM_API void gm_write_out(const uint8_t *p, size_t len) {
    if (len > 0 && fwrite(p, 1, len, stdout) != len) gm_note_failure(&gm_out_errno, errno);
}

GM_API void gm_write_err(const uint8_t *p, size_t len) {
    if (len > 0 && fwrite(p, 1, len, stderr) != len) gm_note_failure(&gm_err_errno, errno);
    if (fflush(stderr) != 0) gm_note_failure(&gm_err_errno, errno);
}

GM_API void gm_flush(void) {
    if (fflush(stdout) != 0) gm_note_failure(&gm_out_errno, errno);
}

/* The exit status of a program whose entry returned `status`: 1 if writing the standard output
 * or error failed, after flushing what is buffered, and saying so. */
static int gm_finish_main(int status) {
    gm_flush();
    if (gm_out_errno != 0) {
        fprintf(stderr, "gamma: cannot write the standard output: %s\n", strerror(gm_out_errno));
        if (status == 0) status = 1;
    }
    if (gm_err_errno != 0 && status == 0) status = 1;
    fflush(stderr);
    return status;
}

/* ---- statement coverage (`gamma test --coverage`) ------------------------------- */

GM_API uint32_t *gm_cover_counts;
static uint32_t gm_cover_n;
static const char *gm_cover_path;

/* Writes the counters to `gm_cover_path`, as decimal numbers one per line: the test runner
 * adds up those of every test it runs. */
static void gm_cover_dump(void) {
    FILE *f = fopen(gm_cover_path, "w");
    if (f == NULL) return;
    for (uint32_t i = 0; i < gm_cover_n; i++)
        fprintf(f, "%u\n", (unsigned)__atomic_load_n(&gm_cover_counts[i], __ATOMIC_RELAXED));
    fclose(f);
}

GM_API void gm_cover_init(uint32_t n, const char *path) {
    if (path == NULL) return;
    gm_cover_path = path;
    gm_cover_counts = (uint32_t *)calloc(n > 0 ? n : 1, sizeof(uint32_t));
    if (gm_cover_counts == NULL) return;
    gm_cover_n = n;
    /* Also when a trap ends the program, which exits through `exit`. */
    atexit(gm_cover_dump);
}

typedef struct { const uint8_t *ptr; uintptr_t len; } gm_rt_str;

#ifdef _WIN32
static char *gm_utf8_arg(const wchar_t *w, size_t *len) {
    int wn = (int)wcslen(w);
    int n = wn ? WideCharToMultiByte(CP_UTF8, 0, w, wn, NULL, 0, NULL, NULL) : 0;
    char *s = (char *)malloc((size_t)n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, w, wn, s, n, NULL, NULL);
    s[n] = 0;
    *len = (size_t)n;
    return s;
}
#endif
static gm_rt_str *gm_rt_args;
static size_t gm_rt_argc;
#ifdef GM_SAFE
static uint64_t gm_rt_args_cap;
#endif

GM_API long gm_test_index(int argc, char **argv) {
    if (argc < 2) {
        fputs("usage: test-binary INDEX\n", stderr);
        return -1;
    }
    return strtol(argv[1], NULL, 10);
}

GM_API void gm_set_args(int argc, char **argv) {
    if (gm_rt_args != NULL || argc <= 0) return;
#ifdef _WIN32
    /* The arguments as UTF-8, from the command line (argv is in the ANSI code page). */
    int wc = 0;
    wchar_t **wv = CommandLineToArgvW(GetCommandLineW(), &wc);
    if (wv != NULL && wc > 0) {
        if (wc > argc) wc = argc;
        gm_rt_args = (gm_rt_str *)malloc((size_t)wc * sizeof(gm_rt_str));
        if (gm_rt_args == NULL) gm_trap("out of memory", NULL, 0, 0);
        for (int i = 0; i < wc; i++) {
            size_t len;
            gm_rt_args[i].ptr = (const uint8_t *)gm_utf8_arg(wv[i], &len);
            gm_rt_args[i].len = len;
        }
        gm_rt_argc = (size_t)wc;
        LocalFree(wv);
        return;
    }
#endif
    gm_rt_args = (gm_rt_str *)malloc((size_t)argc * sizeof(gm_rt_str));
    if (gm_rt_args == NULL) gm_trap("out of memory", NULL, 0, 0);
    for (int i = 0; i < argc; i++) {
        gm_rt_args[i].ptr = (const uint8_t *)argv[i];
        gm_rt_args[i].len = strlen(argv[i]);
    }
    gm_rt_argc = (size_t)argc;
}

#ifdef GM_SAFE
GM_API gm_sptr gm_args(size_t *count) {
    *count = gm_rt_argc;
    if (gm_rt_argc == 0 || gm_rt_args == NULL) return GM_SPTR_NULL;
    uint64_t h = __atomic_load_n(&gm_rt_args_cap, __ATOMIC_ACQUIRE);
    while (h == 0 || h == 1) {
        if (h == 0) {
            uint64_t expected = 0;
            if (__atomic_compare_exchange_n(&gm_rt_args_cap, &expected, 1ULL, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                uint64_t nh = gm_safe_cap_new((uintptr_t)gm_rt_args, gm_rt_argc * sizeof(gm_rt_str),
                                              GM_CAP_STATIC | GM_CAP_READONLY, 0);
                gm_cap *c = GM_CAP_AT((uint32_t)(nh & GM_CAP_IDX_MASK));
                uint64_t *aux = gm_safe_ensure_aux(c);
                for (size_t i = 0; i < gm_rt_argc; i++) {
                    uint64_t sh = gm_safe_cap_new((uintptr_t)gm_rt_args[i].ptr, gm_rt_args[i].len + 1,
                                                  GM_CAP_STATIC | GM_CAP_READONLY, 0);
                    aux[i * 2] = sh;
                }
                __atomic_store_n(&gm_rt_args_cap, nh, __ATOMIC_RELEASE);
                h = nh;
                break;
            }
        }
        h = __atomic_load_n(&gm_rt_args_cap, __ATOMIC_ACQUIRE);
    }
    return (gm_sptr){(uintptr_t)gm_rt_args, h};
}

GM_API bool gm_env_var(const uint8_t *name, size_t len, gm_sptr *value, size_t *value_len) {
    const uint8_t *raw = NULL;
    size_t vl = 0;
#ifdef _WIN32
    if (len > 0x7fffffff || (len > 0 && memchr(name, 0, len) != NULL)) return false;
    int wn = len ? MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, NULL, 0) : 0;
    wchar_t *wk = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (wk == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (wn) MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, wk, wn);
    wk[wn] = 0;
    DWORD need = GetEnvironmentVariableW(wk, NULL, 0);
    if (need == 0) { free(wk); return false; }
    wchar_t *wv = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (wv == NULL) gm_trap("out of memory", NULL, 0, 0);
    DWORD got = GetEnvironmentVariableW(wk, wv, need);
    free(wk);
    if (got >= need) { free(wv); return false; }
    raw = (const uint8_t *)gm_utf8_arg(wv, &vl);
    free(wv);
#else
    char *key = (char *)malloc(len + 1);
    if (key == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (len > 0) memcpy(key, name, len);
    key[len] = '\0';
    const char *v = getenv(key);
    free(key);
    if (v == NULL) return false;
    raw = (const uint8_t *)v;
    vl = strlen(v);
#endif
    *value = gm_safe_static_view(raw, vl + 1);
    *value_len = vl;
    return true;
}
#else
GM_API const void *gm_args(size_t *count) {
    *count = gm_rt_argc;
    return gm_rt_args;
}

GM_API bool gm_env_var(const uint8_t *name, size_t len, const uint8_t **value, size_t *value_len) {
#ifdef _WIN32
    if (len > 0x7fffffff || (len > 0 && memchr(name, 0, len) != NULL)) return false;
    int wn = len ? MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, NULL, 0) : 0;
    wchar_t *wk = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (wk == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (wn) MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, wk, wn);
    wk[wn] = 0;
    DWORD need = GetEnvironmentVariableW(wk, NULL, 0);
    if (need == 0) {
        free(wk);
        return false;
    }
    wchar_t *wv = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (wv == NULL) gm_trap("out of memory", NULL, 0, 0);
    DWORD got = GetEnvironmentVariableW(wk, wv, need);
    free(wk);
    if (got >= need) {
        free(wv);
        return false;
    }
    size_t vl;
    *value = (const uint8_t *)gm_utf8_arg(wv, &vl);   /* lives for the rest of the process */
    *value_len = vl;
    free(wv);
    return true;
#else
    char *key = (char *)malloc(len + 1);
    if (key == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (len > 0) memcpy(key, name, len);
    key[len] = '\0';
    const char *v = getenv(key);
    free(key);
    if (v == NULL) return false;
    *value = (const uint8_t *)v;
    *value_len = strlen(v);
    return true;
#endif
}
#endif

/* Ends the process with `code` after flushing buffered output (`Env.exit` on a thread, once its
 * body has unwound). */
GM_API void gm_env_exit(uint8_t code) {
    gm_flush();
    fflush(stderr);
    exit(code);
}

/* ---- system services ---------------------------------------------------------------- */

GM_API int64_t gm_io_error(int err) {
    switch (err) {
    case ENOENT: return -1;
    case EACCES: case EPERM: return -2;
    case EEXIST: return -3;
    case EAGAIN: return -4;
    case EINTR: return -5;
    case EPIPE: return -6;
    case ECONNRESET: return -7;
    case EINVAL: return -8;
    case ENOSPC: return -10;
    case ECONNREFUSED: return -11;
    case ETIMEDOUT: return -12;
    case ENOSYS: case ENOTSUP: return -13;
    default: return -1000 - (int64_t)err;
    }
}

/* Tables of the live objects that the system services hand out (directories, child
 * processes, threads). A handle is the slot index plus one in the low 32 bits and the
 * slot's generation in the next 31, so it is positive, and a handle that has been closed
 * never names a newer object that took over its slot. The caller holds the runtime lock,
 * except in gm_table_add. */
typedef struct {
    void **item;
    uint32_t *gen;   /* per slot; advanced when the slot is vacated */
    size_t n;
} gm_table;

/* Puts p in the lowest free slot and returns its handle; 0 if memory is exhausted. */
static inline int64_t gm_table_add(gm_table *t, void *p) {
    gm_rt_acquire();
    size_t i = 0;
    while (i < t->n && t->item[i] != NULL) i++;
    if (i == t->n) {
        size_t m = t->n * 2 + 4;
        void **it = (void **)realloc(t->item, sizeof(void *) * m);
        if (it != NULL) t->item = it;
        uint32_t *g = (uint32_t *)realloc(t->gen, sizeof(uint32_t) * m);
        if (g != NULL) t->gen = g;
        if (it == NULL || g == NULL) {
            gm_rt_release();
            return 0;
        }
        memset(t->item + t->n, 0, sizeof(void *) * (m - t->n));
        memset(t->gen + t->n, 0, sizeof(uint32_t) * (m - t->n));
        t->n = m;
    }
    t->item[i] = p;
    int64_t h = (int64_t)(i + 1) + ((int64_t)t->gen[i] << 32);
    gm_rt_release();
    return h;
}

/* The object that handle h names, or NULL if h is not the handle of a live object. */
static inline void *gm_table_get(const gm_table *t, int64_t h) {
    uint64_t i = (uint64_t)h & 0xffffffffu;
    if (h < 1 || i < 1 || i > t->n || t->gen[i - 1] != (uint32_t)((uint64_t)h >> 32)) return NULL;
    return t->item[i - 1];
}

/* Removes the object that handle h names and returns it (NULL if there is none); the
 * handle is invalid from now on. */
static inline void *gm_table_take(gm_table *t, int64_t h) {
    void *p = gm_table_get(t, h);
    if (p != NULL) {
        size_t i = (size_t)((uint64_t)h & 0xffffffffu) - 1;
        t->item[i] = NULL;
        t->gen[i] = (t->gen[i] + 1) & 0x7fffffffu;
    }
    return p;
}


/* A NUL-terminated copy of a path (freed by the caller), or NULL if it contains a NUL. */
static char *gm_path(const void *p, size_t n) {
    if (n > 0 && memchr(p, 0, n) != NULL) return NULL;
    char *s = (char *)malloc(n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    memcpy(s, p, n);
    s[n] = 0;
    return s;
}

#define GM_RET_ERR(cond) ((cond) ? gm_io_error(errno) : 0)

#endif /* GM_FREESTANDING */
/* Gamma runtime: POSIX and WASI system services (In, Clock, Rand, Fs, Net). */

#if !defined(GM_FREESTANDING) && !defined(_WIN32)
GM_API int64_t gm_sys_read(void *p, size_t n) {
    gm_flush();
    for (;;) {
        ssize_t r = read(0, p, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API uint64_t gm_clock_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

GM_API int64_t gm_clock_wall(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (int64_t)t.tv_sec * 1000000000 + (int64_t)t.tv_nsec;
}

GM_API void gm_clock_sleep(uint64_t ns) {
    gm_flush();
    struct timespec t = {(time_t)(ns / 1000000000u), (long)(ns % 1000000000u)}, rest;
    while (nanosleep(&t, &rest) != 0 && errno == EINTR) t = rest;
}

#ifdef GM_WASI
GM_API void gm_rand_fill(void *vp, size_t n) {
    uint8_t *p = (uint8_t *)vp;
    while (n > 0) {
        size_t k = n < 256 ? n : 256;   /* getentropy's limit per call */
        if (getentropy(p, k) != 0) gm_trap("cannot read random bytes", NULL, 0, 0);
        p += k;
        n -= k;
    }
}
#else
GM_API void gm_rand_fill(void *vp, size_t n) {
    static int fd = -1;
    uint8_t *p = (uint8_t *)vp;
    gm_rt_acquire();
    if (fd < 0) fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    gm_rt_release();
    while (n > 0) {
        ssize_t r = fd < 0 ? -1 : read(fd, p, n);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            gm_trap("cannot read random bytes", NULL, 0, 0);
        }
        p += r;
        n -= (size_t)r;
    }
}
#endif


GM_API int64_t gm_fs_open(const void *path, size_t len, uint32_t flags) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int rw = (flags & GM_FS_READ) && (flags & (GM_FS_WRITE | GM_FS_APPEND)) ? O_RDWR
             : (flags & (GM_FS_WRITE | GM_FS_APPEND)) ? O_WRONLY : O_RDONLY;
    int f = rw | O_CLOEXEC;
    if (flags & GM_FS_APPEND) f |= O_APPEND;
    if (flags & GM_FS_CREATE) f |= O_CREAT;
    if (flags & GM_FS_EXCLUSIVE) f |= O_CREAT | O_EXCL;
    if (flags & GM_FS_TRUNCATE) f |= O_TRUNC;
    int fd = open(s, f, 0666);
    int err = errno;
    free(s);
    return fd < 0 ? gm_io_error(err) : (int64_t)fd;
}

GM_API int64_t gm_fs_close(int64_t f) { return GM_RET_ERR(close((int)f) != 0); }

GM_API int64_t gm_fs_read(int64_t f, void *p, size_t n) {
    gm_flush();
    for (;;) {
        ssize_t r = read((int)f, p, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_write(int64_t f, const void *p, size_t n) {
    for (;;) {
        ssize_t r = write((int)f, p, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_seek(int64_t f, int64_t offset, uint32_t whence) {
    if (whence > 2 || (whence == 0 && offset < 0)) return gm_io_error(EINVAL);
    off_t r = lseek((int)f, (off_t)offset, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
    return r < 0 ? gm_io_error(errno) : (int64_t)r;
}

static int64_t gm_mode_kind(mode_t mode) {
    return S_ISREG(mode) ? 0 : S_ISDIR(mode) ? 1 : S_ISLNK(mode) ? 2 : 3;
}

static int64_t gm_stat_path(const void *path, size_t len, void *out, size_t n, bool follow) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    struct stat st;
    int r = follow ? stat(s, &st) : lstat(s, &st);
    int err = errno;
    free(s);
    if (r != 0) return gm_io_error(err);
#if defined(__APPLE__)
    int64_t mtime = (int64_t)st.st_mtimespec.tv_sec * 1000000000 + st.st_mtimespec.tv_nsec;
#else
    int64_t mtime = (int64_t)st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec;
#endif
    int64_t v[4] = {(int64_t)st.st_size, gm_mode_kind(st.st_mode), mtime, (int64_t)(st.st_mode & 07777)};
    memcpy(out, v, sizeof(int64_t) * (n < 4 ? n : 4));
    return 0;
}

GM_API int64_t gm_fs_stat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, true);
}

GM_API int64_t gm_fs_lstat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, false);
}

/* Calls f on the NUL-terminated copy of a path. */
static int64_t gm_path_call(const void *path, size_t len, int (*f)(const char *)) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int r = f(s);
    int err = errno;
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}

static int gm_mkdir(const char *s) { return mkdir(s, 0777); }

GM_API int64_t gm_fs_remove(const void *path, size_t len) { return gm_path_call(path, len, unlink); }
GM_API int64_t gm_fs_make_dir(const void *path, size_t len) { return gm_path_call(path, len, gm_mkdir); }
GM_API int64_t gm_fs_remove_dir(const void *path, size_t len) { return gm_path_call(path, len, rmdir); }

GM_API int64_t gm_fs_rename(const void *from, size_t from_len, const void *to, size_t to_len) {
    char *a = gm_path(from, from_len), *b = gm_path(to, to_len);
    int r = a && b ? rename(a, b) : -1;
    int err = a && b ? errno : EINVAL;
    free(a);
    free(b);
    return r != 0 ? gm_io_error(err) : 0;
}

/* An open directory; refs counts the table's reference and the calls in progress. */
typedef struct {
    DIR *d;
    int refs;   /* guarded by gm_rt_lock */
} gm_pdir;
static gm_table gm_dirs;

GM_API int64_t gm_fs_open_dir(const void *path, size_t len) {
    /* No directory has the empty name (WASI's opendir would open the current one). */
    if (len == 0) return gm_io_error(ENOENT);
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    DIR *d = opendir(s);
    int err = errno;
    free(s);
    if (d == NULL) return gm_io_error(err);
    gm_pdir *e = (gm_pdir *)malloc(sizeof *e);
    if (e == NULL) gm_trap("out of memory", NULL, 0, 0);
    e->d = d;
    e->refs = 1;
    int64_t h = gm_table_add(&gm_dirs, e);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* The directory of handle d, with a reference that gm_dir_put drops; NULL if d is not open. */
static gm_pdir *gm_dir(int64_t d) {
    gm_rt_acquire();
    gm_pdir *e = (gm_pdir *)gm_table_get(&gm_dirs, d);
    if (e != NULL) e->refs++;
    gm_rt_release();
    return e;
}

/* Drops a reference; the last one closes the directory (and returns closedir's result). */
static int gm_dir_put(gm_pdir *e) {
    gm_rt_acquire();
    int last = --e->refs == 0;
    gm_rt_release();
    if (!last) return 0;
    int r = closedir(e->d), en = errno;
    free(e);
    errno = en;
    return r;
}

static int64_t gm_next_entry(DIR *dir, void *p, size_t n);

GM_API int64_t gm_fs_next_entry(int64_t d, void *p, size_t n) {
    gm_pdir *e = gm_dir(d);
    if (e == NULL) return gm_io_error(EBADF);
    int64_t r = gm_next_entry(e->d, p, n);
    gm_dir_put(e);
    return r;
}

static int64_t gm_next_entry(DIR *dir, void *p, size_t n) {
    for (;;) {
        errno = 0;
        struct dirent *e = readdir(dir);
        if (e == NULL) return errno ? gm_io_error(errno) : 0;
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        size_t len = strlen(e->d_name);
        if (len > n) return gm_io_error(EINVAL);
        int64_t kind;
        switch (e->d_type) {
        case DT_REG: kind = 0; break;
        case DT_DIR: kind = 1; break;
        case DT_LNK: kind = 2; break;
        case DT_UNKNOWN: {
            struct stat st;
            if (fstatat(dirfd(dir), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) return gm_io_error(errno);
            kind = gm_mode_kind(st.st_mode);
            break;
        }
        default: kind = 3;
        }
        memcpy(p, e->d_name, len);
        return (int64_t)len + (kind << 32);
    }
}

GM_API int64_t gm_fs_close_dir(int64_t d) {
    gm_rt_acquire();
    gm_pdir *e = (gm_pdir *)gm_table_take(&gm_dirs, d);
    gm_rt_release();
    if (e == NULL) return gm_io_error(EBADF);
    return GM_RET_ERR(gm_dir_put(e) != 0);
}

GM_API int64_t gm_fs_truncate(int64_t f, uint64_t size) {
    if (size > (uint64_t)INT64_MAX) return gm_io_error(EINVAL);
    return GM_RET_ERR(ftruncate((int)f, (off_t)size) != 0);
}

GM_API int64_t gm_fs_sync(int64_t f) { return GM_RET_ERR(fsync((int)f) != 0); }

GM_API int64_t gm_fs_cwd(void *p, size_t n) {
    size_t cap = 4096;
    for (;;) {
        char *tmp = (char *)malloc(cap);
        if (tmp == NULL) return gm_io_error(ENOMEM);
        if (getcwd(tmp, cap) != NULL) {
            size_t len = strlen(tmp);
            int64_t r = (int64_t)len;
            if (len > n) r = gm_io_error(EINVAL);
            else if (len > 0) memcpy(p, tmp, len);
            free(tmp);
            return r;
        }
        int e = errno;
        free(tmp);
        if (e != ERANGE) return gm_io_error(e);
        cap *= 2;
    }
}

#ifdef GM_WASI
GM_API int64_t gm_fs_canonical(const void *path, size_t len, void *p, size_t n) {
    (void)path; (void)len; (void)p; (void)n;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_read_link(const void *path, size_t len, void *p, size_t n) {
    (void)path; (void)len; (void)p; (void)n;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_symlink(const void *target, size_t tlen, const void *path, size_t len) {
    (void)target; (void)tlen; (void)path; (void)len;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_set_mode(const void *path, size_t len, uint32_t mode) {
    (void)path; (void)len; (void)mode;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_set_modified(const void *path, size_t len, int64_t ns) {
    (void)path; (void)len; (void)ns;
    return gm_io_error(ENOTSUP);
}
#else
GM_API int64_t gm_fs_canonical(const void *path, size_t len, void *p, size_t n) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    char *r = len == 0 ? NULL : realpath(s, NULL);
    int err = len == 0 ? ENOENT : errno;
    free(s);
    if (r == NULL) return gm_io_error(err);
    size_t rl = strlen(r);
    int64_t res = (int64_t)rl;
    if (rl > n) res = gm_io_error(EINVAL);
    else if (rl > 0) memcpy(p, r, rl);
    free(r);
    return res;
}

GM_API int64_t gm_fs_read_link(const void *path, size_t len, void *p, size_t n) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    char *tmp = (char *)malloc(n + 1);
    if (tmp == NULL) gm_trap("out of memory", NULL, 0, 0);
    ssize_t r = readlink(s, tmp, n + 1);
    int err = errno;
    free(s);
    int64_t res;
    if (r < 0) res = gm_io_error(err);
    else if ((size_t)r > n) res = gm_io_error(EINVAL);
    else {
        if (r > 0) memcpy(p, tmp, (size_t)r);
        res = (int64_t)r;
    }
    free(tmp);
    return res;
}

GM_API int64_t gm_fs_symlink(const void *target, size_t tlen, const void *path, size_t len) {
    char *t = gm_path(target, tlen), *s = gm_path(path, len);
    int r = t && s ? symlink(t, s) : -1;
    int err = t && s ? errno : EINVAL;
    free(t);
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}

GM_API int64_t gm_fs_set_mode(const void *path, size_t len, uint32_t mode) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int r = chmod(s, (mode_t)(mode & 07777));
    int err = errno;
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}

GM_API int64_t gm_fs_set_modified(const void *path, size_t len, int64_t ns) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int64_t sec = ns / 1000000000, nsec = ns % 1000000000;
    if (nsec < 0) {
        nsec += 1000000000;
        sec -= 1;
    }
    struct timespec t[2];
    t[0].tv_sec = 0;
    t[0].tv_nsec = UTIME_OMIT;   /* the access time stays */
    t[1].tv_sec = (time_t)sec;
    t[1].tv_nsec = (long)nsec;
    int r = utimensat(AT_FDCWD, s, t, 0);
    int err = errno;
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}
#endif

#ifdef GM_WASI
/* WASI offers no sockets to open: every operation of the Net effect fails with
 * IoError.Unsupported. */
GM_API int64_t gm_net_connect(const void *host, size_t len, uint16_t port) {
    (void)host; (void)len; (void)port;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_net_listen(const void *host, size_t len, uint16_t port) {
    (void)host; (void)len; (void)port;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_net_local_port(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_accept(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_send(int64_t h, const void *p, size_t n) { (void)h; (void)p; (void)n; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_recv(int64_t h, void *p, size_t n) { (void)h; (void)p; (void)n; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_close(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_shutdown(int64_t h, uint32_t how) { (void)h; (void)how; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_set_timeouts(int64_t h, uint64_t recv_ns, uint64_t send_ns) {
    (void)h; (void)recv_ns; (void)send_ns;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_net_peer(int64_t h, void *p, size_t n) { (void)h; (void)p; (void)n; return gm_io_error(ENOTSUP); }
#else
/* Resolves host:port for a stream socket (passive: for listening). */
static struct addrinfo *gm_resolve(const void *host, size_t len, uint16_t port, bool passive, int64_t *err) {
    char *h = gm_path(host, len);
    if (h == NULL) {
        *err = gm_io_error(EINVAL);
        return NULL;
    }
    char service[8];
    snprintf(service, sizeof service, "%u", (unsigned)port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = passive ? AI_PASSIVE : 0;
    struct addrinfo *res = NULL;
    int r = getaddrinfo(len ? h : NULL, service, &hints, &res);
    free(h);
    if (r != 0) {
        *err = -1000;
        return NULL;
    }
    return res;
}

/* Sockets are close-on-exec, like files and pipes: a started process inherits none. */
#if defined(__linux__)
#define GM_SOCK_CLOEXEC SOCK_CLOEXEC
#else
#define GM_SOCK_CLOEXEC 0
#endif

static int gm_socket(const struct addrinfo *a) {
    int fd = socket(a->ai_family, a->ai_socktype | GM_SOCK_CLOEXEC, a->ai_protocol);
    if (fd < 0) return fd;
#if !defined(__linux__)
    fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
#if defined(SO_NOSIGPIPE)
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    return fd;
}

GM_API int64_t gm_net_connect(const void *host, size_t len, uint16_t port) {
    gm_flush();
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, false, &err);
    if (res == NULL) return err;
    int fd = -1, e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_socket(a);
        if (fd < 0) { e = errno; continue; }
        int r = connect(fd, a->ai_addr, a->ai_addrlen);
        if (r != 0 && errno == EINTR) {
            /* The connection goes on in the background: wait for it to finish, and ask how. */
            struct pollfd pf = {.fd = fd, .events = POLLOUT};
            int w;
            do w = poll(&pf, 1, -1); while (w < 0 && errno == EINTR);
            int soerr = 0;
            socklen_t sl = sizeof soerr;
            if (w < 0) {
                soerr = errno;
            } else if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl) != 0) {
                soerr = errno;
            }
            errno = soerr;
            r = soerr == 0 ? 0 : -1;
        }
        if (r == 0) break;
        e = errno;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd < 0 ? gm_io_error(e) : (int64_t)fd;
}

GM_API int64_t gm_net_listen(const void *host, size_t len, uint16_t port) {
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, true, &err);
    if (res == NULL) return err;
    int fd = -1, e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_socket(a);
        if (fd < 0) { e = errno; continue; }
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        if (bind(fd, a->ai_addr, a->ai_addrlen) == 0 && listen(fd, 128) == 0) break;
        e = errno;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd < 0 ? gm_io_error(e) : (int64_t)fd;
}

GM_API int64_t gm_net_local_port(int64_t h) {
    struct sockaddr_storage a;
    socklen_t n = sizeof a;
    if (getsockname((int)h, (struct sockaddr *)&a, &n) != 0) return gm_io_error(errno);
    if (a.ss_family == AF_INET) return ntohs(((struct sockaddr_in *)&a)->sin_port);
    if (a.ss_family == AF_INET6) return ntohs(((struct sockaddr_in6 *)&a)->sin6_port);
    return gm_io_error(EINVAL);
}

GM_API int64_t gm_net_accept(int64_t h) {
    gm_flush();
    for (;;) {
#if defined(__linux__)
        int fd = accept4((int)h, NULL, NULL, SOCK_CLOEXEC);
#else
        int fd = accept((int)h, NULL, NULL);
#endif
        if (fd >= 0) {
#if !defined(__linux__)
            fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
#if defined(SO_NOSIGPIPE)
            int one = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
            return fd;
        }
        if (errno != EINTR) return gm_io_error(errno);
    }
}

/* A timed-out blocking call fails with EAGAIN; sockets are never non-blocking. */
static int64_t gm_net_error(int err) {
    return err == EAGAIN || err == EWOULDBLOCK ? gm_io_error(ETIMEDOUT) : gm_io_error(err);
}

GM_API int64_t gm_net_send(int64_t h, const void *p, size_t n) {
#if defined(MSG_NOSIGNAL)
    int flags = MSG_NOSIGNAL;
#else
    int flags = 0;
#endif
    for (;;) {
        ssize_t r = send((int)h, p, n, flags);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_net_error(errno);
    }
}

GM_API int64_t gm_net_recv(int64_t h, void *p, size_t n) {
    gm_flush();
    for (;;) {
        ssize_t r = recv((int)h, p, n, 0);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_net_error(errno);
    }
}

GM_API int64_t gm_net_close(int64_t h) { return GM_RET_ERR(close((int)h) != 0); }

GM_API int64_t gm_net_shutdown(int64_t h, uint32_t how) {
    return GM_RET_ERR(shutdown((int)h, how == 0 ? SHUT_RD : how == 1 ? SHUT_WR : SHUT_RDWR) != 0);
}

static int gm_set_timeout(int fd, int opt, uint64_t ns) {
    struct timeval tv;
    tv.tv_sec = (time_t)(ns / 1000000000u);
    tv.tv_usec = (suseconds_t)((ns % 1000000000u) / 1000u);
    if (ns > 0 && tv.tv_sec == 0 && tv.tv_usec == 0) tv.tv_usec = 1;   /* zero would mean no timeout */
    return setsockopt(fd, SOL_SOCKET, opt, &tv, sizeof tv);
}

GM_API int64_t gm_net_set_timeouts(int64_t h, uint64_t recv_ns, uint64_t send_ns) {
    if (gm_set_timeout((int)h, SO_RCVTIMEO, recv_ns) != 0) return gm_io_error(errno);
    return GM_RET_ERR(gm_set_timeout((int)h, SO_SNDTIMEO, send_ns) != 0);
}

GM_API int64_t gm_net_peer(int64_t h, void *p, size_t n) {
    struct sockaddr_storage a;
    socklen_t al = sizeof a;
    if (getpeername((int)h, (struct sockaddr *)&a, &al) != 0) return gm_io_error(errno);
    char text[INET6_ADDRSTRLEN + 16];
    int len;
    if (a.ss_family == AF_INET) {
        struct sockaddr_in *s = (struct sockaddr_in *)&a;
        char host[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &s->sin_addr, host, sizeof host);
        len = snprintf(text, sizeof text, "%s:%u", host, (unsigned)ntohs(s->sin_port));
    } else if (a.ss_family == AF_INET6) {
        struct sockaddr_in6 *s = (struct sockaddr_in6 *)&a;
        char host[INET6_ADDRSTRLEN];
        inet_ntop(AF_INET6, &s->sin6_addr, host, sizeof host);
        len = snprintf(text, sizeof text, "[%s]:%u", host, (unsigned)ntohs(s->sin6_port));
    } else {
        return gm_io_error(EINVAL);
    }
    if (len < 0 || (size_t)len > n) return gm_io_error(EINVAL);
    memcpy(p, text, (size_t)len);
    return len;
}
#endif /* GM_WASI */
#endif /* !GM_FREESTANDING && !_WIN32 */
/* Gamma runtime: POSIX and WASI child processes (Proc). */

#if !defined(GM_FREESTANDING) && !defined(_WIN32)
#ifdef GM_WASI
/* WASI offers no processes to start: every operation of the Proc effect fails with
 * IoError.Unsupported. */
GM_API int64_t gm_proc_launch(const void *argv, size_t argc, const void *env, size_t envc, const void *dir,
                              size_t dir_len, const void *program, size_t program_len, uint32_t flags) {
    (void)argv; (void)argc; (void)env; (void)envc; (void)dir; (void)dir_len; (void)program; (void)program_len;
    (void)flags;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_proc_write_in(int64_t h, const void *data, size_t n) {
    (void)h; (void)data; (void)n;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_proc_close_in(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_read_out(int64_t h, void *buf, size_t n) { (void)h; (void)buf; (void)n; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_wait(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_try_wait(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_kill(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_fork(void) { return gm_io_error(ENOTSUP); }
GM_API void gm_proc_fork_exit(int32_t status) { exit(status); }
#else
/* ---- child processes (the Proc effect) -------------------------------------------------
 *
 * A handle names the child in a table (see gm_table). Our ends of the pipes are
 * close-on-exec, so no child inherits another's. */

typedef struct {
    pid_t pid;
    int group;                   /* the child leads a process group of its own, which kill ends */
    int in_fd, out_fd, err_fd;   /* our ends of the pipes; -1 when there is none or it is closed */
    int reaped;                  /* the process has been waited for (guarded by gm_rt_lock) */
    int waiting;                 /* a wait is in progress (guarded by gm_rt_lock) */
    int refs;                    /* the table's reference and the calls in progress (guarded by gm_rt_lock) */
} gm_proc;

static gm_table gm_procs;

/* Held from creating a child's pipes until our copies of its ends are closed, so that
 * gm_proc_fork's child inherits no other child's pipe ends. */
static pthread_mutex_t gm_spawn_lock = PTHREAD_MUTEX_INITIALIZER;

/* A pipe whose both ends are close-on-exec. */
static int gm_pipe_cloexec(int fds[2]) {
#if defined(__linux__)
    return pipe2(fds, O_CLOEXEC);
#else
    if (pipe(fds) != 0) return -1;
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    return 0;
#endif
}

/* Moves *fd to a descriptor above 2 (so that the child's dup2 calls cannot clobber it). */
static int gm_fd_above_std(int *fd) {
    if (*fd > 2) return 0;
    int n = fcntl(*fd, F_DUPFD_CLOEXEC, 3);
    if (n < 0) return -1;
    close(*fd);
    *fd = n;
    return 0;
}

/* A NUL-terminated copy of n bytes, or NULL if they contain a NUL. */
static char *gm_cstr(const void *p, size_t n) {
    if (n > 0 && memchr(p, 0, n) != NULL) return NULL;
    char *s = (char *)malloc(n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (n > 0) memcpy(s, p, n);
    s[n] = 0;
    return s;
}

/* The file that the program named in `name` stands for, as execvp finds it: a name with a
 * slash is used as it is; any other is searched for in the directories of PATH (an empty
 * entry is the current directory) and must be an executable file. Returns a new string, or
 * NULL with *err set. */
static char *gm_find_program(const char *name, int *err) {
    if (strchr(name, '/') != NULL) return strdup(name);
    if (name[0] == 0) {
        *err = ENOENT;
        return NULL;
    }
    const char *path = getenv("PATH");
    if (path == NULL) path = "/usr/bin:/bin";
    size_t nl = strlen(name);
    int denied = 0;
    for (const char *p = path;;) {
        const char *end = strchr(p, ':');
        size_t dl = end ? (size_t)(end - p) : strlen(p);
        char *file = (char *)malloc(dl + nl + 3);
        if (file == NULL) gm_trap("out of memory", NULL, 0, 0);
        if (dl == 0) {
            memcpy(file, ".", 1);
            dl = 1;
        } else {
            memcpy(file, p, dl);
        }
        file[dl] = '/';
        memcpy(file + dl + 1, name, nl + 1);
        struct stat st;
        if (stat(file, &st) == 0 && S_ISREG(st.st_mode)) {
            if (access(file, X_OK) == 0) return file;
            denied = 1;
        }
        free(file);
        if (end == NULL) break;
        p = end + 1;
    }
    *err = denied ? EACCES : ENOENT;
    return NULL;
}

static void gm_free_cstrs(char **v, size_t n) {
    if (v == NULL) return;
    for (size_t i = 0; i < n; i++) free(v[i]);
    free(v);
}

/* Copies n strings into a NULL-terminated array; NULL if one contains a NUL. */
static char **gm_cstr_array(const gm_rt_str *v, size_t n) {
    char **out = (char **)calloc(n + 1, sizeof(char *));
    if (out == NULL) gm_trap("out of memory", NULL, 0, 0);
    for (size_t i = 0; i < n; i++) {
        out[i] = gm_cstr(v[i].ptr, v[i].len);
        if (out[i] == NULL) {
            gm_free_cstrs(out, i);
            return NULL;
        }
    }
    return out;
}

extern char **environ;

/* Frees a NULL-terminated array of strings. */
static void gm_free_cstr_list(char **v) {
    if (v == NULL) return;
    for (size_t i = 0; v[i] != NULL; i++) free(v[i]);
    free(v);
}

/* The environment of a child: ours, or an empty one if `clear`, with the n entries applied in
 * order: "NAME=value" sets NAME, a bare "NAME" removes it. NULL if an entry is empty, has an
 * empty name or contains a NUL. */
static char **gm_child_env(const gm_rt_str *v, size_t n, int clear) {
    size_t base = 0;
    if (!clear)
        while (environ[base] != NULL) base++;
    char **out = (char **)calloc(base + n + 1, sizeof(char *));
    if (out == NULL) gm_trap("out of memory", NULL, 0, 0);
    size_t k = 0;
    for (size_t i = 0; i < base; i++) {
        out[k] = strdup(environ[i]);
        if (out[k] == NULL) gm_trap("out of memory", NULL, 0, 0);
        k++;
    }
    for (size_t i = 0; i < n; i++) {
        char *e = v[i].len == 0 ? NULL : gm_cstr(v[i].ptr, v[i].len);
        char *eq = e == NULL ? NULL : strchr(e, '=');
        size_t name = e == NULL ? 0 : eq != NULL ? (size_t)(eq - e) : strlen(e);
        if (name == 0) {
            free(e);
            gm_free_cstr_list(out);
            return NULL;
        }
        size_t j = 0;
        for (size_t m = 0; m < k; m++) {
            if (strncmp(out[m], e, name) == 0 && out[m][name] == '=') free(out[m]);
            else out[j++] = out[m];
        }
        k = j;
        if (eq != NULL) out[k++] = e;
        else free(e);
        out[k] = NULL;
    }
    out[k] = NULL;
    return out;
}

#ifdef GM_POSIX_SPAWN
/* Starts `prog` as the fork path of gm_proc_launch does: the streams of child_fd (where >= 0)
 * as its standard streams, SIGPIPE at its default action, no signal blocked, the directory
 * cwd unless empty, and its own process group if asked. Returns 0 or the errno of the
 * failure, a failed exec or chdir included. */
static int gm_posix_spawn(pid_t *pid, const char *prog, char **av, char **ev, const int *child_fd, const char *cwd,
                          uint32_t flags) {
    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    int err = posix_spawn_file_actions_init(&fa);
    if (err != 0) return err;
    err = posix_spawnattr_init(&at);
    if (err != 0) {
        posix_spawn_file_actions_destroy(&fa);
        return err;
    }
    for (int i = 0; i < 3 && err == 0; i++)
        if (child_fd[i] >= 0) err = posix_spawn_file_actions_adddup2(&fa, child_fd[i], i);
    if (err == 0 && cwd[0] != 0) err = posix_spawn_file_actions_addchdir_np(&fa, cwd);
    sigset_t none, pipe;
    sigemptyset(&none);
    sigemptyset(&pipe);
    sigaddset(&pipe, SIGPIPE);
    short how = POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
    if (flags & GM_PROC_GROUP) how |= POSIX_SPAWN_SETPGROUP;
    if (err == 0) err = posix_spawnattr_setflags(&at, how);
    if (err == 0) err = posix_spawnattr_setsigmask(&at, &none);
    if (err == 0) err = posix_spawnattr_setsigdefault(&at, &pipe);
    if (err == 0 && (flags & GM_PROC_GROUP)) err = posix_spawnattr_setpgroup(&at, 0);
    if (err == 0) err = posix_spawn(pid, prog, &fa, &at, av, ev);
    /* posix_spawn returns once the child has execed, its group made, where the clone it
     * makes (CLONE_VFORK) suspends the parent until then; qemu-user does not, so the
     * parent makes the group too. Whichever call comes second fails harmlessly: the group
     * is already there, or the child has execed with it. */
    if (err == 0 && (flags & GM_PROC_GROUP)) (void)setpgid(*pid, *pid);
    posix_spawnattr_destroy(&at);
    posix_spawn_file_actions_destroy(&fa);
    return err;
}
#endif

GM_API int64_t gm_proc_launch(const void *argv, size_t argc, const void *env, size_t envc, const void *dir,
                              size_t dir_len, const void *program, size_t program_len, uint32_t flags) {
    if (argc == 0) return gm_io_error(EINVAL);
    char **av = gm_cstr_array((const gm_rt_str *)argv, argc);
    int own_env = (flags & GM_PROC_CLEAR_ENV) || envc > 0;
    char **ev = own_env ? gm_child_env((const gm_rt_str *)env, envc, flags & GM_PROC_CLEAR_ENV) : NULL;
    char *cwd = gm_cstr(dir, dir_len);
    int err = 0;
    char *prog = NULL;
    if (av == NULL || (own_env && ev == NULL) || cwd == NULL) {
        err = EINVAL;
    } else {
        char *name = (flags & GM_PROC_PROGRAM) ? gm_cstr(program, program_len) : NULL;
        if ((flags & GM_PROC_PROGRAM) && name == NULL) err = EINVAL;
        else prog = gm_find_program(name != NULL ? name : av[0], &err);
        free(name);
    }
    if (prog == NULL) {
        gm_free_cstrs(av, argc);
        gm_free_cstr_list(ev);
        free(cwd);
        return gm_io_error(err);
    }
    /* What we have printed comes before anything the child prints. */
    gm_flush();
    fflush(stderr);

    /* Per stream: the child's end, and ours. */
    int child_fd[3] = {-1, -1, -1}, mine[3] = {-1, -1, -1};
    int null_fd = -1;
    pthread_mutex_lock(&gm_spawn_lock);
    for (int i = 0; i < 3 && err == 0; i++) {
        int mode = (int)((flags >> (2 * i)) & 3);
        if (mode == 1) {
            if (null_fd < 0) {
                null_fd = open("/dev/null", O_RDWR | O_CLOEXEC);
                if (null_fd < 0 || gm_fd_above_std(&null_fd) != 0) err = errno;
            }
            child_fd[i] = null_fd;
        } else if (mode == 2) {
            int p[2];
            if (gm_pipe_cloexec(p) != 0) {
                err = errno;
                break;
            }
            int c = i == 0 ? p[0] : p[1], m = i == 0 ? p[1] : p[0];
            if (gm_fd_above_std(&c) != 0 || gm_fd_above_std(&m) != 0) {
                err = errno;
                close(c);
                close(m);
                break;
            }
            child_fd[i] = c;
            mine[i] = m;
#if defined(F_SETNOSIGPIPE)
            if (i == 0) fcntl(m, F_SETNOSIGPIPE, 1);
#endif
        }
    }
    pid_t pid = -1;
#ifdef GM_POSIX_SPAWN
    if (err == 0) err = gm_posix_spawn(&pid, prog, av, own_env ? ev : environ, child_fd, cwd, flags);
#else
    int errp[2] = {-1, -1};
    if (err == 0 && gm_pipe_cloexec(errp) != 0) err = errno;
    if (err == 0) {
        sigset_t all, old;
        sigfillset(&all);
        pthread_sigmask(SIG_SETMASK, &all, &old);
        pid = fork();
        if (pid == 0) {
            /* The child: only async-signal-safe calls. */
            if ((flags & GM_PROC_GROUP) && setpgid(0, 0) != 0) goto child_fail;
            for (int i = 0; i < 3; i++)
                if (child_fd[i] >= 0 && dup2(child_fd[i], i) < 0) goto child_fail;
            signal(SIGPIPE, SIG_DFL);
            sigset_t none;
            sigemptyset(&none);
            pthread_sigmask(SIG_SETMASK, &none, NULL);
            if (cwd[0] != 0 && chdir(cwd) != 0) goto child_fail;
            execve(prog, av, own_env ? ev : environ);
        child_fail:;
            int e = errno;
            ssize_t w = write(errp[1], &e, sizeof e);
            (void)w;
            _exit(127);
        }
        pthread_sigmask(SIG_SETMASK, &old, NULL);
        /* The child makes its group before it execs, and we wait below for the exec, so the
         * group exists when spawn returns. Calling setpgid here as well would race with the
         * child's call, which some systems then fail with EPERM. */
        if (pid < 0) err = errno;
    }
    if (errp[1] >= 0) close(errp[1]);
    if (err == 0) {
        /* A failed exec (or chdir) reports its errno through the pipe, which closes on exec. */
        int e = 0;
        ssize_t r;
        do r = read(errp[0], &e, sizeof e); while (r < 0 && errno == EINTR);
        if (r == (ssize_t)sizeof e) {
            err = e;
            int st;
            while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
        }
    }
    if (errp[0] >= 0) close(errp[0]);
#endif
    for (int i = 0; i < 3; i++)
        if (child_fd[i] >= 0 && child_fd[i] != null_fd) close(child_fd[i]);
    if (null_fd >= 0) close(null_fd);
    pthread_mutex_unlock(&gm_spawn_lock);
    gm_free_cstrs(av, argc);
    gm_free_cstr_list(ev);
    free(cwd);
    free(prog);
    if (err != 0) {
        for (int i = 0; i < 3; i++)
            if (mine[i] >= 0) close(mine[i]);
        return gm_io_error(err);
    }
    gm_proc *p = (gm_proc *)calloc(1, sizeof(gm_proc));
    if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
    p->pid = pid;
    p->group = (flags & GM_PROC_GROUP) != 0;
    p->in_fd = mine[0];
    p->out_fd = mine[1];
    p->err_fd = mine[2];
    p->refs = 1;
    int64_t h = gm_table_add(&gm_procs, p);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* Forks this process (Linux with glibc, which resets the stdio locks in the copy), to run
 * work in a copy of it whose state is already built. The child's
 * standard input is the null device and its output streams are pipes to us; it leads a
 * process group of its own. Returns 0 in the child, a handle as gm_proc_launch does in the
 * parent, or an IoError. Holding the runtime's lock and the standard streams across the fork
 * leaves the child no lock held by a thread it does not have and none of our buffered
 * output; holding gm_spawn_lock keeps it from inheriting the pipe ends of a child that
 * another thread is starting. The child ends with gm_proc_fork_exit. */
#if defined(__linux__) && defined(__GLIBC__)
GM_API int64_t gm_proc_fork(void) {
    gm_flush();
    fflush(stderr);
    pthread_mutex_lock(&gm_spawn_lock);
    int out[2] = {-1, -1}, err[2] = {-1, -1};
    int e = 0;
    int null_fd = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null_fd < 0 || gm_fd_above_std(&null_fd) != 0) e = errno;
    if (e == 0 && (gm_pipe_cloexec(out) != 0 || gm_fd_above_std(&out[0]) != 0 || gm_fd_above_std(&out[1]) != 0)) e = errno;
    if (e == 0 && (gm_pipe_cloexec(err) != 0 || gm_fd_above_std(&err[0]) != 0 || gm_fd_above_std(&err[1]) != 0)) e = errno;
    pid_t pid = -1;
    if (e == 0) {
        sigset_t all, old;
        sigfillset(&all);
        pthread_sigmask(SIG_SETMASK, &all, &old);
        flockfile(stdout);
        flockfile(stderr);
        gm_rt_acquire();
        pid = fork();
        if (pid < 0) e = errno;
#ifdef GM_SAFE_THREADS
        if (pid == 0) gm_safe_after_fork();
#endif
        gm_rt_release();
        funlockfile(stderr);
        funlockfile(stdout);
        if (pid == 0) {
            setpgid(0, 0);
            if (dup2(null_fd, 0) < 0 || dup2(out[1], 1) < 0 || dup2(err[1], 2) < 0) _exit(127);
            close(null_fd);
            close(out[0]);
            close(out[1]);
            close(err[0]);
            close(err[1]);
            pthread_mutex_unlock(&gm_spawn_lock);
            pthread_sigmask(SIG_SETMASK, &old, NULL);
            return 0;
        }
        /* Both sides make the group, so that it exists whichever runs first; with no exec in
         * between, the parent's call cannot come too late. */
        if (pid > 0) setpgid(pid, pid);
        pthread_sigmask(SIG_SETMASK, &old, NULL);
    }
    if (null_fd >= 0) close(null_fd);
    if (out[1] >= 0) close(out[1]);
    if (err[1] >= 0) close(err[1]);
    pthread_mutex_unlock(&gm_spawn_lock);
    if (e != 0) {
        if (out[0] >= 0) close(out[0]);
        if (err[0] >= 0) close(err[0]);
        return gm_io_error(e);
    }
    gm_proc *p = (gm_proc *)calloc(1, sizeof(gm_proc));
    if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
    p->pid = pid;
    p->group = 1;
    p->in_fd = -1;
    p->out_fd = out[0];
    p->err_fd = err[0];
    p->refs = 1;
    int64_t h = gm_table_add(&gm_procs, p);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* Ends the child of gm_proc_fork with `status` once what it buffered is written, without
 * running the exit handlers of the process it is a copy of. */
GM_API void gm_proc_fork_exit(int32_t status) { _exit(gm_finish_main(status)); }
#else
/* Elsewhere a forked copy of a threaded process may find the standard streams and our locks
 * held by a thread it does not have (macOS: a mutex records its owner's thread id, which the
 * copy's thread does not share), so callers start a process instead. */
GM_API int64_t gm_proc_fork(void) { return gm_io_error(ENOTSUP); }
GM_API void gm_proc_fork_exit(int32_t status) { _exit(gm_finish_main(status)); }
#endif

/* The child of handle h, with a reference that gm_proc_put drops; NULL if h is not live. */
static gm_proc *gm_proc_get(int64_t h) {
    gm_rt_acquire();
    gm_proc *p = (gm_proc *)gm_table_get(&gm_procs, h);
    if (p != NULL) p->refs++;
    gm_rt_release();
    return p;
}

static void gm_proc_put(gm_proc *p) {
    gm_rt_acquire();
    int last = --p->refs == 0;
    gm_rt_release();
    if (last) free(p);
}

static int64_t gm_proc_write(gm_proc *p, const void *data, size_t n);
static int64_t gm_proc_read(gm_proc *p, void *buf, size_t n);

GM_API int64_t gm_proc_write_in(int64_t h, const void *data, size_t n) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    int64_t r = gm_proc_write(p, data, n);
    gm_proc_put(p);
    return r;
}

static int64_t gm_proc_write(gm_proc *p, const void *data, size_t n) {
    if (p->in_fd < 0) return gm_io_error(EINVAL);
    if (n > ((size_t)1 << 30)) n = (size_t)1 << 30;
#if defined(F_SETNOSIGPIPE)
    for (;;) {
        ssize_t r = write(p->in_fd, data, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
#else
    /* Block SIGPIPE for this thread while writing; a signal that the write raised is
     * taken off again, so a closed pipe is only an error. If the reader goes away once part
     * of the data is in the pipe, the write raises the signal and returns that part. */
    sigset_t block, old, pending;
    sigemptyset(&block);
    sigaddset(&block, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &block, &old);
    sigpending(&pending);
    int was_pending = sigismember(&pending, SIGPIPE);
    ssize_t r;
    do r = write(p->in_fd, data, n); while (r < 0 && errno == EINTR);
    int e = errno;
    if (!was_pending && (r < 0 ? e == EPIPE : (size_t)r < n)) {
        struct timespec zero = {0, 0};
        while (sigtimedwait(&block, NULL, &zero) < 0 && errno == EINTR) {}
    }
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    return r >= 0 ? (int64_t)r : gm_io_error(e);
#endif
}

GM_API int64_t gm_proc_close_in(int64_t h) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    if (p->in_fd >= 0) {
        close(p->in_fd);
        p->in_fd = -1;
    }
    gm_proc_put(p);
    return 0;
}

GM_API int64_t gm_proc_read_out(int64_t h, void *buf, size_t n) {
    gm_flush();
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    int64_t r = gm_proc_read(p, buf, n);
    gm_proc_put(p);
    return r;
}

static int64_t gm_proc_read(gm_proc *p, void *buf, size_t n) {
    if (n > 0xffffffffu) n = 0xffffffffu;
    if (n > ((size_t)1 << 30)) n = (size_t)1 << 30;
    for (;;) {
        struct pollfd f[2];
        int stream[2], nf = 0;
        if (p->out_fd >= 0) {
            f[nf] = (struct pollfd){.fd = p->out_fd, .events = POLLIN};
            stream[nf++] = 0;
        }
        if (p->err_fd >= 0) {
            f[nf] = (struct pollfd){.fd = p->err_fd, .events = POLLIN};
            stream[nf++] = 1;
        }
        if (nf == 0) return 0;
        if (n == 0) return gm_io_error(EINVAL);
        if (poll(f, (nfds_t)nf, -1) < 0) {
            if (errno == EINTR) continue;
            return gm_io_error(errno);
        }
        for (int k = 0; k < nf; k++) {
            if (f[k].revents == 0) continue;
            int *fd = stream[k] == 0 ? &p->out_fd : &p->err_fd;
            ssize_t r = read(*fd, buf, n);
            if (r < 0 && errno == EINTR) break;
            if (r < 0) return gm_io_error(errno);
            if (r == 0) {
                close(*fd);
                *fd = -1;
                break;
            }
            return (int64_t)r + ((int64_t)stream[k] << 32);
        }
    }
}

/* gm_proc_wait; with nohang, 2^33 if the child still runs (it is then not released). */
static int64_t gm_proc_wait_for(int64_t h, int nohang) {
    gm_flush();
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    gm_rt_acquire();
    int busy = p->waiting;
    p->waiting = 1;
    gm_rt_release();
    if (busy) {
        gm_proc_put(p);
        return gm_io_error(EBADF);
    }
    if (nohang) {
        siginfo_t ps;
        ps.si_pid = 0;
        while (waitid(P_PID, (id_t)p->pid, &ps, WEXITED | WNOHANG | WNOWAIT) != 0) {
            if (errno != EINTR) {
                int e = errno;
                gm_rt_acquire();
                p->waiting = 0;
                gm_rt_release();
                gm_proc_put(p);
                return gm_io_error(e);
            }
        }
        if (ps.si_pid == 0) {
            gm_rt_acquire();
            p->waiting = 0;
            gm_rt_release();
            gm_proc_put(p);
            return (int64_t)1 << 33;
        }
    }
    if (p->in_fd >= 0) close(p->in_fd);
    if (p->out_fd >= 0) close(p->out_fd);
    if (p->err_fd >= 0) close(p->err_fd);
    p->in_fd = p->out_fd = p->err_fd = -1;
    /* Wait without reaping, so that no kill can reach a recycled process id. */
    siginfo_t si;
    while (waitid(P_PID, (id_t)p->pid, &si, WEXITED | WNOWAIT) != 0) {
        if (errno != EINTR) {
            int e = errno;
            gm_rt_acquire();
            p->waiting = 0;
            gm_rt_release();
            gm_proc_put(p);
            return gm_io_error(e);
        }
    }
    int st = 0;
    gm_rt_acquire();
    while (waitpid(p->pid, &st, 0) < 0 && errno == EINTR) {}
    p->reaped = 1;
    gm_table_take(&gm_procs, h);
    p->refs -= 1;   /* the table's reference; ours is dropped below */
    gm_rt_release();
    gm_proc_put(p);
    if (WIFSIGNALED(st)) return (int64_t)WTERMSIG(st) + ((int64_t)1 << 32);
    return (int64_t)WEXITSTATUS(st);
}

GM_API int64_t gm_proc_wait(int64_t h) { return gm_proc_wait_for(h, 0); }
GM_API int64_t gm_proc_try_wait(int64_t h) { return gm_proc_wait_for(h, 1); }

GM_API int64_t gm_proc_kill(int64_t h) {
    gm_rt_acquire();
    gm_proc *p = (gm_proc *)gm_table_get(&gm_procs, h);
    int64_t r = p == NULL || p->reaped ? gm_io_error(EBADF) : (kill(p->group ? -p->pid : p->pid, SIGKILL) != 0 ? gm_io_error(errno) : 0);
    gm_rt_release();
    return r;
}
#endif /* GM_WASI */
#endif /* !GM_FREESTANDING && !_WIN32 */
/* Gamma runtime: Windows system services (In, Clock, Rand, Fs, Net). */

#if !defined(GM_FREESTANDING) && defined(_WIN32)
/* Windows: the system services on the Win32 API and Winsock 2. Paths and names cross the
 * boundary as UTF-8 and are converted to UTF-16 for the wide-character calls. Files are
 * C runtime descriptors (so a handle is an int, as elsewhere) opened in binary mode;
 * sockets are SOCKET values. */

/* The error code (see gm_io_error) of the Win32 error `e`. The kinds the interpreter
 * distinguishes map to the same codes as there; any other error is Other(e). */
static int64_t gm_win_err(DWORD e) {
    switch (e) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_DRIVE:
    case ERROR_BAD_NETPATH: case ERROR_BAD_NET_NAME:
        return gm_io_error(ENOENT);
    case ERROR_ACCESS_DENIED: return gm_io_error(EACCES);
    case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: return gm_io_error(EEXIST);
    case ERROR_INVALID_PARAMETER: return gm_io_error(EINVAL);
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: return gm_io_error(ENOSPC);
    case ERROR_BROKEN_PIPE: return gm_io_error(EPIPE);
    case ERROR_SEM_TIMEOUT: case WAIT_TIMEOUT: return gm_io_error(ETIMEDOUT);
    default: return -1000 - (int64_t)e;
    }
}

/* The error code of the Winsock error `e`. */
static int64_t gm_wsa_err(int e) {
    switch (e) {
    case WSAEINTR: return gm_io_error(EINTR);
    case WSAEWOULDBLOCK: return gm_io_error(EAGAIN);
    case WSAEACCES: return gm_io_error(EACCES);
    case WSAEINVAL: return gm_io_error(EINVAL);
    case WSAECONNRESET: case WSAECONNABORTED: return gm_io_error(ECONNRESET);
    case WSAECONNREFUSED: return gm_io_error(ECONNREFUSED);
    case WSAETIMEDOUT: return gm_io_error(ETIMEDOUT);
    case WSAESHUTDOWN: return gm_io_error(EPIPE);
    default: return -1000 - (int64_t)e;
    }
}

/* A NUL-terminated UTF-16 copy of the UTF-8 text at p (freed by the caller), or NULL if it
 * contains a NUL or is not valid UTF-8. */
static wchar_t *gm_wide(const void *p, size_t n) {
    if ((n > 0 && memchr(p, 0, n) != NULL) || n > 0x7fffffff) return NULL;
    int wn = n ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)p, (int)n, NULL, 0) : 0;
    if (n && wn == 0) return NULL;
    wchar_t *w = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (w == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (wn) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)p, (int)n, w, wn);
    w[wn] = 0;
    return w;
}

/* The UTF-8 form of the UTF-16 text w (wn units) in a new NUL-terminated buffer; *len is its length. */
static char *gm_utf8(const wchar_t *w, int wn, size_t *len) {
    int n = wn ? WideCharToMultiByte(CP_UTF8, 0, w, wn, NULL, 0, NULL, NULL) : 0;
    char *s = (char *)malloc((size_t)n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, w, wn, s, n, NULL, NULL);
    s[n] = 0;
    if (len) *len = (size_t)n;
    return s;
}

#define GM_CHUNK ((size_t)1 << 30)

GM_API int64_t gm_sys_read(void *p, size_t n) {
    gm_flush();
    for (;;) {
        int r = _read(0, p, (unsigned)(n < GM_CHUNK ? n : GM_CHUNK));
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API uint64_t gm_clock_now(void) {
    static LARGE_INTEGER freq;
    LARGE_INTEGER c;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&c);
    uint64_t f = (uint64_t)freq.QuadPart, v = (uint64_t)c.QuadPart;
    return (v / f) * 1000000000u + (v % f) * 1000000000u / f;
}

GM_API int64_t gm_clock_wall(void) {
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    uint64_t t = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;   /* 100 ns since 1601 */
    return ((int64_t)t - 116444736000000000LL) * 100;
}

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x2
#endif

GM_API void gm_clock_sleep(uint64_t ns) {
    gm_flush();
    HANDLE t = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (t != NULL) {
        LARGE_INTEGER due;
        due.QuadPart = -(int64_t)((ns + 99) / 100);
        if (due.QuadPart < 0 && SetWaitableTimer(t, &due, 0, NULL, NULL, FALSE)) {
            WaitForSingleObject(t, INFINITE);
            CloseHandle(t);
            return;
        }
        CloseHandle(t);
    }
    uint64_t ms = (ns + 999999) / 1000000;
    while (ms > 0) {
        DWORD step = ms > 0x7fffffffu ? 0x7fffffffu : (DWORD)ms;
        Sleep(step);
        ms -= step;
    }
}

GM_API void gm_rand_fill(void *vp, size_t n) {
    uint8_t *p = (uint8_t *)vp;
    while (n > 0) {
        ULONG k = n > 0x10000000u ? 0x10000000u : (ULONG)n;
        if (BCryptGenRandom(NULL, p, k, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
            gm_trap("cannot read random bytes", NULL, 0, 0);
        p += k;
        n -= k;
    }
}

/* Opens a file as a C runtime descriptor. All sharing is allowed, including deletion of an
 * open file, as for the interpreter. */
GM_API int64_t gm_fs_open(const void *path, size_t len, uint32_t flags) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    bool rd = (flags & GM_FS_READ) || !(flags & (GM_FS_WRITE | GM_FS_APPEND));
    bool wr = (flags & GM_FS_WRITE) != 0, ap = (flags & GM_FS_APPEND) != 0;
    DWORD access = (rd ? GENERIC_READ : 0) | (wr ? GENERIC_WRITE : 0) | (ap && !wr ? FILE_APPEND_DATA : 0);
    DWORD disp = OPEN_EXISTING;
    if (flags & GM_FS_EXCLUSIVE) disp = CREATE_NEW;
    else if ((flags & GM_FS_CREATE) && (flags & GM_FS_TRUNCATE)) disp = CREATE_ALWAYS;
    else if (flags & GM_FS_CREATE) disp = OPEN_ALWAYS;
    else if (flags & GM_FS_TRUNCATE) disp = TRUNCATE_EXISTING;
    HANDLE h = CreateFileW(w, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, disp,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    int fd = _open_osfhandle((intptr_t)h, _O_BINARY | (ap ? _O_APPEND : 0) | (rd && !wr && !ap ? _O_RDONLY : 0));
    if (fd < 0) {
        CloseHandle(h);
        return gm_io_error(EMFILE);
    }
    return (int64_t)fd;
}

GM_API int64_t gm_fs_close(int64_t f) { return GM_RET_ERR(_close((int)f) != 0); }

GM_API int64_t gm_fs_read(int64_t f, void *p, size_t n) {
    gm_flush();
    for (;;) {
        int r = _read((int)f, p, (unsigned)(n < GM_CHUNK ? n : GM_CHUNK));
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_write(int64_t f, const void *p, size_t n) {
    for (;;) {
        int r = _write((int)f, p, (unsigned)(n < GM_CHUNK ? n : GM_CHUNK));
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_seek(int64_t f, int64_t offset, uint32_t whence) {
    if (whence > 2 || (whence == 0 && offset < 0)) return gm_io_error(EINVAL);
    __int64 r = _lseeki64((int)f, (__int64)offset, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
    return r < 0 ? gm_io_error(errno) : (int64_t)r;
}

static int64_t gm_attr_kind(DWORD attrs, DWORD tag) {
    if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) && (tag == IO_REPARSE_TAG_SYMLINK || tag == IO_REPARSE_TAG_MOUNT_POINT))
        return 2;
    return (attrs & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
}

static int64_t gm_stat_path(const void *path, size_t len, void *out, size_t n, bool follow) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | (follow ? 0 : FILE_FLAG_OPEN_REPARSE_POINT), NULL);
    DWORD err = GetLastError();
    if (h == INVALID_HANDLE_VALUE) {
        free(w);
        return gm_win_err(err);
    }
    BY_HANDLE_FILE_INFORMATION bi;
    BOOL ok = GetFileInformationByHandle(h, &bi);
    err = GetLastError();
    CloseHandle(h);
    if (!ok) {
        free(w);
        return gm_win_err(err);
    }
    DWORD tag = 0;
    if (!follow && (bi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW fd;
        HANDLE fh = FindFirstFileW(w, &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            tag = fd.dwReserved0;
            FindClose(fh);
        }
    }
    free(w);
    uint64_t t = ((uint64_t)bi.ftLastWriteTime.dwHighDateTime << 32) | bi.ftLastWriteTime.dwLowDateTime;
    int64_t mtime = ((int64_t)t - 116444736000000000LL) * 100;
    int64_t size = (int64_t)(((uint64_t)bi.nFileSizeHigh << 32) | bi.nFileSizeLow);
    int64_t v[4] = {size, gm_attr_kind(bi.dwFileAttributes, tag), mtime,
                    (bi.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 0444 : 0666};
    memcpy(out, v, sizeof(int64_t) * (n < 4 ? n : 4));
    return 0;
}

GM_API int64_t gm_fs_stat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, true);
}

GM_API int64_t gm_fs_lstat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, false);
}

GM_API int64_t gm_fs_remove(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    BOOL ok = DeleteFileW(w);
    DWORD err = GetLastError();
    if (!ok && err == ERROR_ACCESS_DENIED) {
        /* A read-only file can be removed on POSIX systems. */
        DWORD a = GetFileAttributesW(w);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY) && !(a & FILE_ATTRIBUTE_DIRECTORY)) {
            SetFileAttributesW(w, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
            ok = DeleteFileW(w);
            if (!ok) SetFileAttributesW(w, a);
            err = GetLastError();
        }
    }
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_make_dir(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    BOOL ok = CreateDirectoryW(w, NULL);
    DWORD err = GetLastError();
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_remove_dir(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    BOOL ok = RemoveDirectoryW(w);
    DWORD err = GetLastError();
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_rename(const void *from, size_t from_len, const void *to, size_t to_len) {
    wchar_t *a = gm_wide(from, from_len), *b = gm_wide(to, to_len);
    BOOL ok = FALSE;
    DWORD err = ERROR_INVALID_PARAMETER;
    if (a && b) {
        ok = MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING);
        err = GetLastError();
    }
    free(a);
    free(b);
    return ok ? 0 : gm_win_err(err);
}

/* refs counts the table's reference and the calls in progress (guarded by gm_rt_lock). */
typedef struct { HANDLE h; WIN32_FIND_DATAW fd; bool pending; int refs; } gm_wdir;
static gm_table gm_dirs;

GM_API int64_t gm_fs_open_dir(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    size_t wl = wcslen(w);
    /* The path is turned into a search pattern below, so one that is empty or holds pattern
     * characters would list something other than the directory it names; none can exist. */
    if (wl == 0 || wcspbrk(w, L"*?<>\"|") != NULL) {
        free(w);
        return gm_io_error(ENOENT);
    }
    wchar_t *pat = (wchar_t *)malloc((wl + 3) * sizeof(wchar_t));
    if (pat == NULL) gm_trap("out of memory", NULL, 0, 0);
    memcpy(pat, w, wl * sizeof(wchar_t));
    if (wl > 0 && w[wl - 1] != L'\\' && w[wl - 1] != L'/') pat[wl++] = L'\\';
    pat[wl++] = L'*';
    pat[wl] = 0;
    free(w);
    gm_wdir *d = (gm_wdir *)malloc(sizeof *d);
    if (d == NULL) gm_trap("out of memory", NULL, 0, 0);
    d->h = FindFirstFileW(pat, &d->fd);
    DWORD err = GetLastError();
    free(pat);
    if (d->h == INVALID_HANDLE_VALUE) {
        free(d);
        return gm_win_err(err);
    }
    d->pending = true;
    d->refs = 1;
    int64_t h = gm_table_add(&gm_dirs, d);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* The directory of handle di, with a reference that gm_dir_put drops; NULL if di is not open. */
static gm_wdir *gm_dir(int64_t di) {
    gm_rt_acquire();
    gm_wdir *d = (gm_wdir *)gm_table_get(&gm_dirs, di);
    if (d != NULL) d->refs++;
    gm_rt_release();
    return d;
}

/* Drops a reference; the last one closes the directory. */
static void gm_dir_put(gm_wdir *d) {
    gm_rt_acquire();
    int last = --d->refs == 0;
    gm_rt_release();
    if (!last) return;
    FindClose(d->h);
    free(d);
}

static int64_t gm_next_entry(gm_wdir *d, void *p, size_t n);

GM_API int64_t gm_fs_next_entry(int64_t di, void *p, size_t n) {
    gm_wdir *d = gm_dir(di);
    if (d == NULL) return gm_io_error(EBADF);
    int64_t r = gm_next_entry(d, p, n);
    gm_dir_put(d);
    return r;
}

static int64_t gm_next_entry(gm_wdir *d, void *p, size_t n) {
    for (;;) {
        if (!d->pending) {
            if (!FindNextFileW(d->h, &d->fd)) {
                DWORD err = GetLastError();
                return err == ERROR_NO_MORE_FILES ? 0 : gm_win_err(err);
            }
        }
        d->pending = false;
        const wchar_t *name = d->fd.cFileName;
        if (wcscmp(name, L".") == 0 || wcscmp(name, L"..") == 0) continue;
        size_t len;
        char *u = gm_utf8(name, (int)wcslen(name), &len);
        if (len > n) {
            free(u);
            return gm_io_error(EINVAL);
        }
        memcpy(p, u, len);
        free(u);
        return (int64_t)len + (gm_attr_kind(d->fd.dwFileAttributes, d->fd.dwReserved0) << 32);
    }
}

GM_API int64_t gm_fs_close_dir(int64_t di) {
    gm_rt_acquire();
    gm_wdir *d = (gm_wdir *)gm_table_take(&gm_dirs, di);
    gm_rt_release();
    if (d == NULL) return gm_io_error(EBADF);
    gm_dir_put(d);
    return 0;
}

GM_API int64_t gm_fs_truncate(int64_t f, uint64_t size) {
    if (size > (uint64_t)INT64_MAX) return gm_io_error(EINVAL);
    errno_t e = _chsize_s((int)f, (__int64)size);
    return e != 0 ? gm_io_error(e) : 0;
}

GM_API int64_t gm_fs_sync(int64_t f) { return GM_RET_ERR(_commit((int)f) != 0); }

GM_API int64_t gm_fs_cwd(void *p, size_t n) {
    wchar_t tmp[32768];
    DWORD wl = GetCurrentDirectoryW(32768, tmp);
    if (wl == 0 || wl >= 32768) return gm_win_err(GetLastError());
    size_t len;
    char *u = gm_utf8(tmp, (int)wl, &len);
    if (len > n) {
        free(u);
        return gm_io_error(EINVAL);
    }
    memcpy(p, u, len);
    free(u);
    return (int64_t)len;
}

/* The path of an open handle, as UTF-8 without the `\\?\` prefix that GetFinalPathNameByHandleW
 * adds (`\\?\UNC\server\share` becomes `\\server\share`). */
GM_API int64_t gm_fs_canonical(const void *path, size_t len, void *p, size_t n) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    wchar_t tmp[32768];
    DWORD wl = GetFinalPathNameByHandleW(h, tmp, 32768, VOLUME_NAME_DOS);
    err = GetLastError();
    CloseHandle(h);
    if (wl == 0 || wl >= 32768) return gm_win_err(err);
    wchar_t *start = tmp;
    if (wl >= 8 && wcsncmp(tmp, L"\\\\?\\UNC\\", 8) == 0) {
        start = tmp + 6;
        start[0] = L'\\';
        wl -= 6;
    } else if (wl >= 4 && wcsncmp(tmp, L"\\\\?\\", 4) == 0) {
        start = tmp + 4;
        wl -= 4;
    }
    size_t ulen;
    char *u = gm_utf8(start, (int)wl, &ulen);
    if (ulen > n) {
        free(u);
        return gm_io_error(EINVAL);
    }
    memcpy(p, u, ulen);
    free(u);
    return (int64_t)ulen;
}

#ifndef FSCTL_GET_REPARSE_POINT
#define FSCTL_GET_REPARSE_POINT 0x000900A8
#endif
#ifndef ERROR_NOT_A_REPARSE_POINT
#define ERROR_NOT_A_REPARSE_POINT 4390L
#endif

/* The reparse data of a symbolic link or junction (the layout of REPARSE_DATA_BUFFER, which
 * the MinGW headers do not all declare). */
typedef struct {
    ULONG tag;
    USHORT data_len, reserved;
    USHORT subst_off, subst_len, print_off, print_len;
    union {
        struct { ULONG flags; WCHAR names[1]; } symlink;
        struct { WCHAR names[1]; } junction;
    } u;
} gm_reparse;

/* The target of a symbolic link or junction: its print name, or else its substitute name
 * without the `\??\` prefix. EINVAL if the path is not a link. */
GM_API int64_t gm_fs_read_link(const void *path, size_t len, void *p, size_t n) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    union { gm_reparse r; uint8_t raw[16 * 1024]; } buf;
    DWORD got = 0;
    BOOL ok = DeviceIoControl(h, FSCTL_GET_REPARSE_POINT, NULL, 0, buf.raw, sizeof buf.raw, &got, NULL);
    err = GetLastError();
    CloseHandle(h);
    if (!ok) return err == ERROR_NOT_A_REPARSE_POINT ? gm_io_error(EINVAL) : gm_win_err(err);
    const WCHAR *names;
    if (buf.r.tag == IO_REPARSE_TAG_SYMLINK) names = buf.r.u.symlink.names;
    else if (buf.r.tag == IO_REPARSE_TAG_MOUNT_POINT) names = buf.r.u.junction.names;
    else return gm_io_error(EINVAL);
    const WCHAR *t = names + buf.r.print_off / sizeof(WCHAR);
    size_t tl = buf.r.print_len / sizeof(WCHAR);
    if (tl == 0) {
        t = names + buf.r.subst_off / sizeof(WCHAR);
        tl = buf.r.subst_len / sizeof(WCHAR);
        if (tl >= 4 && wcsncmp(t, L"\\??\\", 4) == 0) {
            t += 4;
            tl -= 4;
        }
    }
    size_t ulen = 0;
    char *u = gm_utf8(t, (int)tl, &ulen);
    if (ulen > n) {
        free(u);
        return gm_io_error(EINVAL);
    }
    memcpy(p, u, ulen);
    free(u);
    return (int64_t)ulen;
}

#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif

/* A link to a directory is made as one when the target (relative to the link's directory)
 * is a directory. Separators in the target become backslashes, which Windows requires. */
GM_API int64_t gm_fs_symlink(const void *target, size_t tlen, const void *path, size_t len) {
    wchar_t *t = gm_wide(target, tlen), *w = gm_wide(path, len);
    if (t == NULL || w == NULL) {
        free(t);
        free(w);
        return gm_io_error(EINVAL);
    }
    for (wchar_t *c = t; *c != 0; c++)
        if (*c == L'/') *c = L'\\';
    DWORD flags = SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE;
    bool absolute = wcslen(t) >= 2 && (t[1] == L':' || t[0] == L'\\');
    wchar_t *full = t;
    if (!absolute) {
        size_t wl = wcslen(w), cut = wl;
        while (cut > 0 && w[cut - 1] != L'\\' && w[cut - 1] != L'/') cut--;
        full = (wchar_t *)malloc((cut + wcslen(t) + 1) * sizeof(wchar_t));
        if (full == NULL) gm_trap("out of memory", NULL, 0, 0);
        memcpy(full, w, cut * sizeof(wchar_t));
        wcscpy(full + cut, t);
    }
    DWORD a = GetFileAttributesW(full);
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) flags |= SYMBOLIC_LINK_FLAG_DIRECTORY;
    if (full != t) free(full);
    BOOL ok = CreateSymbolicLinkW(w, t, flags);
    DWORD err = GetLastError();
    free(t);
    free(w);
    return ok ? 0 : gm_win_err(err);
}

/* Windows keeps no permission bits: only the owner-write bit counts, as the read-only attribute. */
GM_API int64_t gm_fs_set_mode(const void *path, size_t len, uint32_t mode) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    DWORD a = GetFileAttributesW(w);
    BOOL ok = FALSE;
    DWORD err = GetLastError();
    if (a != INVALID_FILE_ATTRIBUTES) {
        DWORD b = (mode & 0200) ? (a & ~(DWORD)FILE_ATTRIBUTE_READONLY) : (a | FILE_ATTRIBUTE_READONLY);
        if (b == 0) b = FILE_ATTRIBUTE_NORMAL;
        ok = b == a || SetFileAttributesW(w, b);
        err = GetLastError();
    }
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_set_modified(const void *path, size_t len, int64_t ns) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    int64_t t = ns / 100 + 116444736000000000LL;   /* 100 ns since 1601 */
    if (ns % 100 < 0) t -= 1;
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)((uint64_t)t & 0xffffffffu);
    ft.dwHighDateTime = (DWORD)((uint64_t)t >> 32);
    BOOL ok = SetFileTime(h, NULL, NULL, &ft);
    err = GetLastError();
    CloseHandle(h);
    return ok ? 0 : gm_win_err(err);
}

/* Winsock must be started once per process before any socket call. */
static void gm_net_init(void) {
    static volatile LONG state;   /* 0 not started, 1 started */
    if (state) return;
    gm_rt_acquire();
    if (!state) {
        WSADATA d;
        WSAStartup(MAKEWORD(2, 2), &d);
        state = 1;
    }
    gm_rt_release();
}

/* Resolves host:port for a stream socket (passive: for listening). */
static struct addrinfo *gm_resolve(const void *host, size_t len, uint16_t port, bool passive, int64_t *err) {
    gm_net_init();
    char *h = gm_path(host, len);
    if (h == NULL) {
        *err = gm_io_error(EINVAL);
        return NULL;
    }
    char service[8];
    snprintf(service, sizeof service, "%u", (unsigned)port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = passive ? AI_PASSIVE : 0;
    struct addrinfo *res = NULL;
    int r = getaddrinfo(len ? h : NULL, service, &hints, &res);
    free(h);
    if (r != 0) {
        *err = -1000;
        return NULL;
    }
    return res;
}

/* A socket that a started process does not inherit. */
#ifndef WSA_FLAG_NO_HANDLE_INHERIT
#define WSA_FLAG_NO_HANDLE_INHERIT 0x80
#endif
static SOCKET gm_wsocket(const struct addrinfo *a) {
    return WSASocketW(a->ai_family, a->ai_socktype, a->ai_protocol, NULL, 0,
                      WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
}

GM_API int64_t gm_net_connect(const void *host, size_t len, uint16_t port) {
    gm_flush();
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, false, &err);
    if (res == NULL) return err;
    SOCKET fd = INVALID_SOCKET;
    int e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_wsocket(a);
        if (fd == INVALID_SOCKET) { e = WSAGetLastError(); continue; }
        if (connect(fd, a->ai_addr, (int)a->ai_addrlen) == 0) break;
        e = WSAGetLastError();
        closesocket(fd);
        fd = INVALID_SOCKET;
    }
    freeaddrinfo(res);
    return fd == INVALID_SOCKET ? gm_wsa_err(e) : (int64_t)fd;
}

GM_API int64_t gm_net_listen(const void *host, size_t len, uint16_t port) {
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, true, &err);
    if (res == NULL) return err;
    SOCKET fd = INVALID_SOCKET;
    int e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_wsocket(a);
        if (fd == INVALID_SOCKET) { e = WSAGetLastError(); continue; }
        /* No SO_REUSEADDR: on Windows it would let another socket take over a used port. */
        if (bind(fd, a->ai_addr, (int)a->ai_addrlen) == 0 && listen(fd, 128) == 0) break;
        e = WSAGetLastError();
        closesocket(fd);
        fd = INVALID_SOCKET;
    }
    freeaddrinfo(res);
    return fd == INVALID_SOCKET ? gm_wsa_err(e) : (int64_t)fd;
}

GM_API int64_t gm_net_local_port(int64_t h) {
    struct sockaddr_storage a;
    int n = sizeof a;
    if (getsockname((SOCKET)h, (struct sockaddr *)&a, &n) != 0) return gm_wsa_err(WSAGetLastError());
    if (a.ss_family == AF_INET) return ntohs(((struct sockaddr_in *)&a)->sin_port);
    if (a.ss_family == AF_INET6) return ntohs(((struct sockaddr_in6 *)&a)->sin6_port);
    return gm_io_error(EINVAL);
}

GM_API int64_t gm_net_accept(int64_t h) {
    gm_flush();
    for (;;) {
        SOCKET fd = accept((SOCKET)h, NULL, NULL);
        if (fd != INVALID_SOCKET) {
            SetHandleInformation((HANDLE)fd, HANDLE_FLAG_INHERIT, 0);
            return (int64_t)fd;
        }
        int e = WSAGetLastError();
        if (e != WSAEINTR) return gm_wsa_err(e);
    }
}

/* A timed-out blocking call fails with WSAETIMEDOUT; sockets are never non-blocking. */
static int64_t gm_net_error(int e) {
    return e == WSAEWOULDBLOCK ? gm_io_error(ETIMEDOUT) : gm_wsa_err(e);
}

GM_API int64_t gm_net_send(int64_t h, const void *p, size_t n) {
    for (;;) {
        int r = send((SOCKET)h, (const char *)p, (int)(n < GM_CHUNK ? n : GM_CHUNK), 0);
        if (r >= 0) return (int64_t)r;
        int e = WSAGetLastError();
        if (e != WSAEINTR) return gm_net_error(e);
    }
}

GM_API int64_t gm_net_recv(int64_t h, void *p, size_t n) {
    gm_flush();
    for (;;) {
        int r = recv((SOCKET)h, (char *)p, (int)(n < GM_CHUNK ? n : GM_CHUNK), 0);
        if (r >= 0) return (int64_t)r;
        int e = WSAGetLastError();
        if (e == WSAECONNRESET) return gm_io_error(ECONNRESET);
        if (e != WSAEINTR) return gm_net_error(e);
    }
}

GM_API int64_t gm_net_close(int64_t h) { return closesocket((SOCKET)h) != 0 ? gm_wsa_err(WSAGetLastError()) : 0; }

GM_API int64_t gm_net_shutdown(int64_t h, uint32_t how) {
    /* SD_RECEIVE, SD_SEND and SD_BOTH are 0, 1 and 2. */
    return shutdown((SOCKET)h, how == 0 ? SD_RECEIVE : how == 1 ? SD_SEND : SD_BOTH) != 0
               ? gm_wsa_err(WSAGetLastError()) : 0;
}

static int gm_set_timeout(SOCKET fd, int opt, uint64_t ns) {
    DWORD ms = (DWORD)(ns / 1000000u);
    if (ns > 0 && ms == 0) ms = 1;   /* zero would mean no timeout */
    return setsockopt(fd, SOL_SOCKET, opt, (const char *)&ms, sizeof ms);
}

GM_API int64_t gm_net_set_timeouts(int64_t h, uint64_t recv_ns, uint64_t send_ns) {
    if (gm_set_timeout((SOCKET)h, SO_RCVTIMEO, recv_ns) != 0) return gm_wsa_err(WSAGetLastError());
    return gm_set_timeout((SOCKET)h, SO_SNDTIMEO, send_ns) != 0 ? gm_wsa_err(WSAGetLastError()) : 0;
}

GM_API int64_t gm_net_peer(int64_t h, void *p, size_t n) {
    struct sockaddr_storage a;
    int al = sizeof a;
    if (getpeername((SOCKET)h, (struct sockaddr *)&a, &al) != 0) return gm_wsa_err(WSAGetLastError());
    char text[INET6_ADDRSTRLEN + 16];
    int len;
    if (a.ss_family == AF_INET) {
        struct sockaddr_in *s = (struct sockaddr_in *)&a;
        char host[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &s->sin_addr, host, sizeof host);
        len = snprintf(text, sizeof text, "%s:%u", host, (unsigned)ntohs(s->sin_port));
    } else if (a.ss_family == AF_INET6) {
        struct sockaddr_in6 *s = (struct sockaddr_in6 *)&a;
        char host[INET6_ADDRSTRLEN];
        inet_ntop(AF_INET6, &s->sin6_addr, host, sizeof host);
        len = snprintf(text, sizeof text, "[%s]:%u", host, (unsigned)ntohs(s->sin6_port));
    } else {
        return gm_io_error(EINVAL);
    }
    if (len < 0 || (size_t)len > n) return gm_io_error(EINVAL);
    memcpy(p, text, (size_t)len);
    return len;
}

#endif /* !GM_FREESTANDING && _WIN32 */
/* Gamma runtime: Windows child processes (Proc) and command-line quoting. */

#ifndef GM_FREESTANDING
/* The command line that starts a Windows process from `argc` arguments, as UTF-8 in a new
 * NUL-terminated buffer of *len bytes: the arguments joined by spaces, each quoted by the
 * rules of the Microsoft C runtime (which splits it again): an argument that is empty or has a
 * space, tab, newline, vertical tab or quote is enclosed in quotes; a quote is preceded by a
 * backslash, and the backslashes before a quote (or before the closing quote) are doubled.
 * Defined on every system so that it can be tested everywhere. */
static char *gm_win_cmdline(const gm_rt_str *argv, size_t argc, size_t *len) {
    size_t cap = 1;
    for (size_t i = 0; i < argc; i++) cap += 2 * argv[i].len + 3;
    char *out = (char *)malloc(cap);
    if (out == NULL) gm_trap("out of memory", NULL, 0, 0);
    size_t n = 0;
    for (size_t i = 0; i < argc; i++) {
        const uint8_t *a = argv[i].ptr;
        size_t al = argv[i].len;
        if (i > 0) out[n++] = ' ';
        int quote = al == 0;
        for (size_t k = 0; k < al; k++)
            if (a[k] == ' ' || a[k] == '\t' || a[k] == '\n' || a[k] == '\v' || a[k] == '"') quote = 1;
        if (!quote) {
            if (al > 0) memcpy(out + n, a, al);
            n += al;
            continue;
        }
        out[n++] = '"';
        for (size_t k = 0; k < al;) {
            size_t bs = 0;
            while (k < al && a[k] == '\\') bs++, k++;
            if (k == al) {
                for (size_t j = 0; j < 2 * bs; j++) out[n++] = '\\';
            } else if (a[k] == '"') {
                for (size_t j = 0; j < 2 * bs + 1; j++) out[n++] = '\\';
                out[n++] = '"';
                k++;
            } else {
                for (size_t j = 0; j < bs; j++) out[n++] = '\\';
                out[n++] = (char)a[k++];
            }
        }
        out[n++] = '"';
    }
    out[n] = 0;
    *len = n;
    return out;
}

#ifdef _WIN32
/* ---- child processes (the Proc effect) -------------------------------------------------
 *
 * A handle names the child in a table (see gm_table). The pipes are anonymous pipes;
 * only the child's ends are inheritable, and starting a child is serialized, so no child
 * gets another's. */

typedef struct {
    HANDLE process;
    HANDLE job;                  /* the job object of a group, which kill ends; NULL if none */
    HANDLE in_h, out_h, err_h;   /* our ends of the pipes; NULL when there is none or it is closed */
    int reaped;                  /* guarded by gm_rt_lock */
    int waiting;                 /* a wait is in progress (guarded by gm_rt_lock) */
    int refs;                    /* the table's reference and the calls in progress (guarded by gm_rt_lock) */
} gm_proc;

static gm_table gm_procs;

static int gm_env_cmp(const void *a, const void *b) {
    return _wcsicmp(*(const wchar_t *const *)a, *(const wchar_t *const *)b);
}

static int gm_file_exists(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* The file `base` + one of the executable extensions in PATHEXT (those CreateProcess can
 * run), or `base` itself if it has an extension and exists. A new string, or NULL. */
static wchar_t *gm_with_extension(const wchar_t *base) {
    size_t bl = wcslen(base);
    const wchar_t *dot = wcsrchr(base, L'.'), *sep = NULL;
    for (const wchar_t *q = base; (q = wcspbrk(q, L"\\/")) != NULL; sep = q++) {}
    if (dot != NULL && (sep == NULL || dot > sep) && gm_file_exists(base)) return _wcsdup(base);
    wchar_t exts[1024];
    DWORD n = GetEnvironmentVariableW(L"PATHEXT", exts, 1024);
    if (n == 0 || n >= 1024) wcscpy(exts, L".COM;.EXE;.BAT;.CMD");
    wchar_t *file = (wchar_t *)malloc((bl + 1024 + 1) * sizeof(wchar_t));
    if (file == NULL) gm_trap("out of memory", NULL, 0, 0);
    for (wchar_t *e = exts; *e != 0;) {
        wchar_t *end = wcschr(e, L';');
        size_t el = end ? (size_t)(end - e) : wcslen(e);
        if ((el == 4 && (_wcsnicmp(e, L".com", 4) == 0 || _wcsnicmp(e, L".exe", 4) == 0 || _wcsnicmp(e, L".bat", 4) == 0 ||
                         _wcsnicmp(e, L".cmd", 4) == 0))) {
            memcpy(file, base, bl * sizeof(wchar_t));
            memcpy(file + bl, e, el * sizeof(wchar_t));
            file[bl + el] = 0;
            if (gm_file_exists(file)) return file;
        }
        if (end == NULL) break;
        e = end + 1;
    }
    free(file);
    return NULL;
}

/* The file that the program named in `name` stands for, found the way gm_find_program does
 * on other systems: a name with a directory part is used as it is; any other is searched for
 * in the directories of PATH, and never in the current directory or the directory of this
 * program (which CreateProcess would search first). Returns a new string, or NULL. */
static wchar_t *gm_find_program(const wchar_t *name) {
    if (name[0] == 0) return NULL;
    if (wcspbrk(name, L":\\/") != NULL) return gm_with_extension(name);
    DWORD pn = GetEnvironmentVariableW(L"PATH", NULL, 0);
    if (pn == 0) return NULL;
    wchar_t *path = (wchar_t *)malloc(((size_t)pn + 1) * sizeof(wchar_t));
    if (path == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (GetEnvironmentVariableW(L"PATH", path, pn + 1) == 0) {
        free(path);
        return NULL;
    }
    size_t nl = wcslen(name);
    wchar_t *found = NULL;
    for (wchar_t *d = path; found == NULL && *d != 0;) {
        wchar_t *end = wcschr(d, L';');
        size_t dl = end ? (size_t)(end - d) : wcslen(d);
        wchar_t *next = end ? end + 1 : d + dl;
        if (dl >= 2 && d[0] == L'"' && d[dl - 1] == L'"') d++, dl -= 2;
        if (dl > 0) {
            wchar_t *base = (wchar_t *)malloc((dl + nl + 2) * sizeof(wchar_t));
            if (base == NULL) gm_trap("out of memory", NULL, 0, 0);
            memcpy(base, d, dl * sizeof(wchar_t));
            size_t k = dl;
            if (d[dl - 1] != L'\\' && d[dl - 1] != L'/') base[k++] = L'\\';
            memcpy(base + k, name, (nl + 1) * sizeof(wchar_t));
            found = gm_with_extension(base);
            free(base);
        }
        d = next;
    }
    free(path);
    return found;
}

/* True if `prog` is a batch file, which Windows runs through cmd.exe. */
static int gm_is_batch(const wchar_t *prog) {
    size_t n = wcslen(prog);
    return n >= 4 && (_wcsicmp(prog + n - 4, L".bat") == 0 || _wcsicmp(prog + n - 4, L".cmd") == 0);
}

/* True if the argument holds a character that cmd.exe treats specially whatever the quoting
 * of the command line, so that it cannot be passed to a batch file safely. */
static int gm_cmd_unsafe(const gm_rt_str *a) {
    for (size_t i = 0; i < a->len; i++)
        if (strchr("\"%!^&|<>\r\n", a->ptr[i]) != NULL) return 1;
    return 0;
}

/* A child's end of a pipe is inheritable; ours is not. */
static int gm_make_pipe(HANDLE *child_end, HANDLE *our_end, int child_reads) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE r, w;
    if (!CreatePipe(&r, &w, &sa, 0)) return -1;
    *child_end = child_reads ? r : w;
    *our_end = child_reads ? w : r;
    SetHandleInformation(*our_end, HANDLE_FLAG_INHERIT, 0);
    return 0;
}

GM_API int64_t gm_proc_launch(const void *argv, size_t argc, const void *env, size_t envc, const void *dir,
                              size_t dir_len, const void *program, size_t program_len, uint32_t flags) {
    if (argc == 0) return gm_io_error(EINVAL);
    const gm_rt_str *av = (const gm_rt_str *)argv, *ev = (const gm_rt_str *)env;
    size_t clen;
    char *cmd8 = gm_win_cmdline(av, argc, &clen);
    wchar_t *cmd = cmd8 ? gm_wide(cmd8, clen) : NULL;
    free(cmd8);
    wchar_t *cwd = dir_len ? gm_wide(dir, dir_len) : NULL;
    wchar_t **entries = NULL;
    wchar_t *block = NULL;
    int bad = cmd == NULL || (dir_len && cwd == NULL);
    size_t nentries = 0;
    if (((flags & GM_PROC_CLEAR_ENV) || envc > 0) && !bad) {
        /* Ours (unless cleared), then each change: "NAME=value" sets, "NAME" removes. Names
         * compare without case; a name may start with '=' (the drive entries). */
        size_t base = 0;
        wchar_t *mine_env = (flags & GM_PROC_CLEAR_ENV) ? NULL : GetEnvironmentStringsW();
        for (wchar_t *e = mine_env; e != NULL && *e != 0; e += wcslen(e) + 1) base++;
        entries = (wchar_t **)calloc(base + envc + 1, sizeof(wchar_t *));
        if (entries == NULL) gm_trap("out of memory", NULL, 0, 0);
        for (wchar_t *e = mine_env; e != NULL && *e != 0; e += wcslen(e) + 1) {
            entries[nentries] = _wcsdup(e);
            if (entries[nentries] == NULL) gm_trap("out of memory", NULL, 0, 0);
            nentries++;
        }
        if (mine_env != NULL) FreeEnvironmentStringsW(mine_env);
        for (size_t i = 0; i < envc && !bad; i++) {
            wchar_t *e = ev[i].len == 0 ? NULL : gm_wide(ev[i].ptr, ev[i].len);
            wchar_t *eq = e == NULL ? NULL : wcschr(e, L'=');
            size_t name = e == NULL ? 0 : eq != NULL ? (size_t)(eq - e) : wcslen(e);
            if (name == 0) {
                free(e);
                bad = 1;
                break;
            }
            size_t j = 0;
            for (size_t m = 0; m < nentries; m++) {
                wchar_t *q = wcschr(entries[m][0] ? entries[m] + 1 : entries[m], L'=');
                size_t len = q != NULL ? (size_t)(q - entries[m]) : wcslen(entries[m]);
                if (len == name && _wcsnicmp(entries[m], e, name) == 0) free(entries[m]);
                else entries[j++] = entries[m];
            }
            nentries = j;
            if (eq != NULL) entries[nentries++] = e;
            else free(e);
        }
        if (!bad) {
            size_t total = 1;
            for (size_t i = 0; i < nentries; i++) total += wcslen(entries[i]) + 1;
            qsort(entries, nentries, sizeof(wchar_t *), gm_env_cmp);
            block = (wchar_t *)calloc(total + 1, sizeof(wchar_t));
            if (block == NULL) gm_trap("out of memory", NULL, 0, 0);
            wchar_t *q = block;
            for (size_t i = 0; i < nentries; i++) {
                size_t l = wcslen(entries[i]) + 1;
                memcpy(q, entries[i], l * sizeof(wchar_t));
                q += l;
            }
        }
    }
    int64_t result = 0;
    wchar_t *prog = NULL;
    if (!bad) {
        const gm_rt_str *pn = (flags & GM_PROC_PROGRAM) ? NULL : &av[0];
        wchar_t *name = pn ? gm_wide(pn->ptr, pn->len) : gm_wide(program, program_len);
        prog = name ? gm_find_program(name) : NULL;
        free(name);
        if (prog == NULL) {
            result = gm_io_error(ENOENT);
        } else if (gm_is_batch(prog)) {
            for (size_t i = 0; i < argc && result == 0; i++)
                if (gm_cmd_unsafe(&av[i])) result = gm_io_error(EINVAL);
        }
    }
    HANDLE child_h[3] = {NULL, NULL, NULL}, mine[3] = {NULL, NULL, NULL};
    HANDLE null_h = INVALID_HANDLE_VALUE;
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof pi);
    HANDLE job = NULL;
    if (bad) {
        result = gm_io_error(EINVAL);
    } else if (result == 0) {
        gm_flush();
        fflush(stderr);
        gm_rt_acquire();   /* only one child's pipes are inheritable at a time */
        for (int i = 0; i < 3 && result == 0; i++) {
            int mode = (int)((flags >> (2 * i)) & 3);
            if (mode == 0) {
                child_h[i] = GetStdHandle(i == 0 ? STD_INPUT_HANDLE : i == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
                if (child_h[i] != NULL && child_h[i] != INVALID_HANDLE_VALUE)
                    SetHandleInformation(child_h[i], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
            } else if (mode == 1) {
                if (null_h == INVALID_HANDLE_VALUE) {
                    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
                    null_h = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                         &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
                    if (null_h == INVALID_HANDLE_VALUE) result = gm_win_err(GetLastError());
                }
                child_h[i] = null_h;
            } else if (gm_make_pipe(&child_h[i], &mine[i], i == 0) != 0) {
                result = gm_win_err(GetLastError());
            }
        }
        if (result == 0) {
            STARTUPINFOW si;
            memset(&si, 0, sizeof si);
            si.cb = sizeof si;
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = child_h[0];
            si.hStdOutput = child_h[1];
            si.hStdError = child_h[2];
            /* A group is a job object; the child starts suspended until it belongs to it. */
            DWORD how = CREATE_UNICODE_ENVIRONMENT | ((flags & GM_PROC_GROUP) ? CREATE_SUSPENDED : 0);
            if (!CreateProcessW(prog, cmd, NULL, NULL, TRUE, how, block, cwd, &si, &pi)) {
                result = gm_win_err(GetLastError());
            } else if (flags & GM_PROC_GROUP) {
                job = CreateJobObjectW(NULL, NULL);
                if (job == NULL || !AssignProcessToJobObject(job, pi.hProcess)) {
                    result = gm_win_err(GetLastError());
                    TerminateProcess(pi.hProcess, 1);
                    WaitForSingleObject(pi.hProcess, INFINITE);
                    CloseHandle(pi.hProcess);
                    CloseHandle(pi.hThread);
                    if (job != NULL) CloseHandle(job);
                    job = NULL;
                } else {
                    ResumeThread(pi.hThread);
                }
            }
        }
        for (int i = 0; i < 3; i++)
            if (mine[i] != NULL && child_h[i] != NULL && child_h[i] != null_h) CloseHandle(child_h[i]);
        if (null_h != INVALID_HANDLE_VALUE) CloseHandle(null_h);
        gm_rt_release();
    }
    if (entries != NULL) {
        for (size_t i = 0; i < nentries; i++) free(entries[i]);
        free(entries);
    }
    free(block);
    free(cmd);
    free(cwd);
    free(prog);
    if (result != 0) {
        for (int i = 0; i < 3; i++)
            if (mine[i] != NULL) CloseHandle(mine[i]);
        return result;
    }
    CloseHandle(pi.hThread);
    gm_proc *p = (gm_proc *)calloc(1, sizeof(gm_proc));
    if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
    p->process = pi.hProcess;
    p->job = job;
    p->in_h = mine[0];
    p->out_h = mine[1];
    p->err_h = mine[2];
    p->refs = 1;
    int64_t h = gm_table_add(&gm_procs, p);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* The child of handle h, with a reference that gm_proc_put drops; NULL if h is not live. */
static gm_proc *gm_proc_get(int64_t h) {
    gm_rt_acquire();
    gm_proc *p = (gm_proc *)gm_table_get(&gm_procs, h);
    if (p != NULL) p->refs++;
    gm_rt_release();
    return p;
}

static void gm_proc_put(gm_proc *p) {
    gm_rt_acquire();
    int last = --p->refs == 0;
    gm_rt_release();
    if (!last) return;
    CloseHandle(p->process);
    if (p->job != NULL) CloseHandle(p->job);
    free(p);
}

/* The error code of a failed pipe operation: a pipe whose other end is closed. */
static int64_t gm_pipe_err(DWORD e) {
    if (e == ERROR_NO_DATA || e == ERROR_BROKEN_PIPE) return gm_io_error(EPIPE);
    return gm_win_err(e);
}

GM_API int64_t gm_proc_write_in(int64_t h, const void *data, size_t n) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    int64_t r;
    DWORD wrote = 0;
    if (p->in_h == NULL) r = gm_io_error(EINVAL);
    else if (!WriteFile(p->in_h, data, (DWORD)(n < GM_CHUNK ? n : GM_CHUNK), &wrote, NULL)) r = gm_pipe_err(GetLastError());
    else r = (int64_t)wrote;
    gm_proc_put(p);
    return r;
}

GM_API int64_t gm_proc_close_in(int64_t h) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    if (p->in_h != NULL) {
        CloseHandle(p->in_h);
        p->in_h = NULL;
    }
    gm_proc_put(p);
    return 0;
}

/* True if the pipe has data, or its writer has gone (a read then reports the end). */
static int gm_pipe_ready(HANDLE h) {
    DWORD avail = 0;
    return !PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL) || avail > 0;
}

static int64_t gm_proc_read(gm_proc *p, void *buf, size_t n);

GM_API int64_t gm_proc_read_out(int64_t h, void *buf, size_t n) {
    gm_flush();
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    int64_t r = gm_proc_read(p, buf, n);
    gm_proc_put(p);
    return r;
}

static int64_t gm_proc_read(gm_proc *p, void *buf, size_t n) {
    if (n > 0xffffffffu) n = 0xffffffffu;
    if (n > GM_CHUNK) n = GM_CHUNK;
    for (;;) {
        if (p->out_h == NULL && p->err_h == NULL) return 0;
        if (n == 0) return gm_io_error(EINVAL);
        HANDLE *hs[2] = {&p->out_h, &p->err_h};
        int took = 0;
        for (int k = 0; k < 2; k++) {
            if (*hs[k] == NULL || !gm_pipe_ready(*hs[k])) continue;
            DWORD got = 0;
            if (!ReadFile(*hs[k], buf, (DWORD)n, &got, NULL)) {
                DWORD e = GetLastError();
                if (e != ERROR_BROKEN_PIPE) return gm_pipe_err(e);
                got = 0;
            }
            if (got == 0) {
                CloseHandle(*hs[k]);
                *hs[k] = NULL;
                took = 1;
                break;
            }
            return (int64_t)got + ((int64_t)k << 32);
        }
        if (!took) Sleep(1);
    }
}

/* gm_proc_wait; with nohang, 2^33 if the child still runs (it is then not released). */
static int64_t gm_proc_wait_for(int64_t h, int nohang) {
    gm_flush();
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    gm_rt_acquire();
    int busy = p->waiting;
    p->waiting = 1;
    gm_rt_release();
    if (busy) {
        gm_proc_put(p);
        return gm_io_error(EBADF);
    }
    if (nohang && WaitForSingleObject(p->process, 0) == WAIT_TIMEOUT) {
        gm_rt_acquire();
        p->waiting = 0;
        gm_rt_release();
        gm_proc_put(p);
        return (int64_t)1 << 33;
    }
    if (p->in_h != NULL) CloseHandle(p->in_h);
    if (p->out_h != NULL) CloseHandle(p->out_h);
    if (p->err_h != NULL) CloseHandle(p->err_h);
    p->in_h = p->out_h = p->err_h = NULL;
    if (WaitForSingleObject(p->process, INFINITE) != WAIT_OBJECT_0) {
        int64_t e = gm_win_err(GetLastError());
        gm_rt_acquire();
        p->waiting = 0;
        gm_rt_release();
        gm_proc_put(p);
        return e;
    }
    DWORD code = 0;
    GetExitCodeProcess(p->process, &code);
    gm_rt_acquire();
    p->reaped = 1;
    gm_table_take(&gm_procs, h);
    p->refs -= 1;   /* the table's reference; ours is dropped below */
    gm_rt_release();
    gm_proc_put(p);
    return (int64_t)code;
}

GM_API int64_t gm_proc_wait(int64_t h) { return gm_proc_wait_for(h, 0); }
GM_API int64_t gm_proc_try_wait(int64_t h) { return gm_proc_wait_for(h, 1); }

GM_API int64_t gm_proc_kill(int64_t h) {
    gm_rt_acquire();
    gm_proc *p = (gm_proc *)gm_table_get(&gm_procs, h);
    int64_t r = 0;
    if (p == NULL || p->reaped) {
        r = gm_io_error(EBADF);
    } else if (p->job != NULL ? !TerminateJobObject(p->job, 1) : !TerminateProcess(p->process, 1)) {
        /* Access is denied once the process has ended; killing it then is not an error. */
        DWORD e = GetLastError();
        if (WaitForSingleObject(p->process, 0) != WAIT_OBJECT_0) r = gm_win_err(e);
    }
    gm_rt_release();
    return r;
}

/* Windows has no fork: callers start a process instead. */
GM_API int64_t gm_proc_fork(void) { return gm_io_error(ENOTSUP); }
GM_API void gm_proc_fork_exit(int32_t status) { exit(status); }
#endif /* _WIN32 */
#endif /* GM_FREESTANDING */
/* ---- heap ------------------------------------------------------------------------ */

#ifdef GM_FREESTANDING
/* The program supplies its own allocators; the system heap does not exist. The Debug-build
 * records of which allocator owns a block are not kept. */
GM_API void *gm_heap_alloc(size_t size, size_t align) { (void)size; (void)align; return NULL; }
GM_API void gm_heap_free(void *p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    (void)p; (void)size; (void)align; (void)file; (void)line; (void)col;
}
GM_API void *gm_heap_remap(void *p, size_t old, size_t new, size_t align) {
    (void)p; (void)old; (void)new; (void)align;
    return NULL;
}
GM_API void gm_alloc_tag(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col) {
    (void)p; (void)owner; (void)vt; (void)file; (void)flen; (void)line; (void)col;
}
GM_API void gm_alloc_check(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col,
                           const char *tfile, uint32_t tline, uint32_t tcol) {
    (void)p; (void)owner; (void)vt; (void)file; (void)flen; (void)line; (void)col;
    (void)tfile; (void)tline; (void)tcol;
}
#else

/* A block has a header only where it needs one: whoever frees a block gives its size and
 * alignment, which say how it was allocated.
 *
 *   - Debug builds (gm_debug), and blocks aligned to more than malloc guarantees: malloc's
 *     block, over-allocated and aligned by hand, with malloc's address just before the block.
 *   - Small blocks: cut from spans, below. Not with AddressSanitizer, which is to see each
 *     block.
 *   - The others: malloc's own. */
#define GM_MALLOC_ALIGN _Alignof(max_align_t)

/* ---- small blocks ------------------------------------------------------------------------
 *
 * Blocks of at most GM_SMALL_MAX bytes come in classes 16 bytes apart. They are cut from spans
 * of GM_SPAN bytes, aligned to their size, so that a block's address gives its span. A span
 * holds blocks of one class and belongs to one heap, and a heap to one thread, which allocates
 * from its own spans and frees into them without a lock or an atomic operation. When all the
 * blocks of a span are back, it serves any class, and past a reserve it returns to the system.
 *
 * A block freed by another thread goes into the mailbox of its heap, a list that any thread
 * may push to and that the owner empties when a class has no block left.
 *
 * As a thread ends, its heap waits for the next thread that needs one. Until then a block of it
 * is freed under gm_rt_lock (which is held over a fork), so that the spans of a thread's results
 * return to the system though the thread is gone. */
#define GM_SMALL_MAX 256
#define GM_SMALL_CLASSES (GM_SMALL_MAX / 16)
#define GM_SPAN ((size_t)64 << 10)

/* A free block. `mark` is GM_SMALL_FREE of its address, which a block in use holds only by
 * chance: the sign of a double free. */
typedef struct gm_small { struct gm_small *next; uintptr_t mark; } gm_small;
#define GM_SMALL_FREE(b) ((uintptr_t)(b) ^ (uintptr_t)0x9e3779b97f4a7c15ull)

typedef struct gm_small_heap gm_small_heap;
typedef struct gm_span {
    gm_small_heap *heap;            /* the same for as long as a block is out */
    gm_small *free;
    uint32_t out;                   /* the blocks in use, or in the mailbox */
    uint32_t cut, total;            /* the blocks ever cut, and those there is room for */
    uint32_t cls;
    struct gm_span *next, *prev;    /* the heap's spans of the class that have a block to give */
} gm_span;
#define GM_SPAN_HEAD ((sizeof(gm_span) + 15) & ~(size_t)15)
#define GM_SPAN_OF(b) ((gm_span *)((uintptr_t)(b) & ~(uintptr_t)(GM_SPAN - 1)))

struct gm_small_heap {
    gm_span *spans[GM_SMALL_CLASSES];
    gm_span *empty;                 /* the reserve, linked by `next` */
    size_t nempty, used;
    gm_small_heap *next;            /* the heaps without a thread (guarded by gm_rt_lock) */
    char apart[64];                 /* what other threads write, away from the owner's fields */
    gm_small *mail;                 /* atomic */
    int idle;                       /* atomic; changes under gm_rt_lock: without a thread */
};

_Static_assert(sizeof(gm_small) <= 16, "a free block fits in the smallest class");
_Static_assert(GM_SMALL_MAX % 16 == 0 && GM_SPAN_HEAD + GM_SMALL_MAX * 64 <= GM_SPAN, "a span has room for its blocks");

static GM_TLS gm_small_heap *gm_small_mine;
static gm_small_heap *gm_small_idle;    /* guarded by gm_rt_lock */

static inline size_t gm_small_class(size_t size) { return size == 0 ? 0 : (size - 1) >> 4; }

/* Memory for a span; NULL if there is none. */
static void *gm_span_map(void) {
#ifdef _WIN32
    return VirtualAlloc(NULL, GM_SPAN, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    /* A little less than a span, for the C library's header of the next one: spans then lie
       side by side, without a gap that the alignment would leave. */
    void *p;
    return posix_memalign(&p, GM_SPAN, GM_SPAN - 64) == 0 ? p : NULL;
#endif
}
static void gm_span_unmap(void *p) {
#ifdef _WIN32
    VirtualFree(p, 0, MEM_RELEASE);
#else
    free(p);
#endif
}

static void gm_span_link(gm_small_heap *h, gm_span *s) {
    gm_span **head = &h->spans[s->cls];
    s->prev = NULL;
    s->next = *head;
    if (*head != NULL) (*head)->prev = s;
    *head = s;
}
static void gm_span_unlink(gm_small_heap *h, gm_span *s) {
    if (s->prev != NULL) s->prev->next = s->next;
    else h->spans[s->cls] = s->next;
    if (s->next != NULL) s->next->prev = s->prev;
}

static bool gm_small_is_idle(gm_small_heap *h) { return __atomic_load_n(&h->idle, __ATOMIC_ACQUIRE) != 0; }

/* No block of the linked span s is out: into the reserve, which is for a program that frees
 * much and allocates it again, or back to the system. */
static void gm_span_retire(gm_small_heap *h, gm_span *s) {
    gm_span_unlink(h, s);
    h->used--;
    if (h->nempty < 8 + h->used / 2 && !gm_small_is_idle(h)) {
        s->next = h->empty;
        h->empty = s;
        h->nempty++;
    } else gm_span_unmap(s);
}

/* Block b of span s is back, where that needs more than putting it on the span's list: the span
 * had no block to give, or has none out any more. */
static __attribute__((noinline)) void gm_span_turn(gm_small_heap *h, gm_span *s) {
    if (s->out + 1 == s->total) gm_span_link(h, s);
    /* The last span of its class stays, for a program that allocates and frees in turn. */
    if (s->out == 0 && (s->next != NULL || s->prev != NULL || gm_small_is_idle(h))) gm_span_retire(h, s);
}

static inline void gm_small_put(gm_small_heap *h, gm_span *s, gm_small *b) {
    b->next = s->free;
    b->mark = GM_SMALL_FREE(b);
    s->free = b;
    uint32_t out = --s->out;
    if (out == 0 || out + 1 == s->total) gm_span_turn(h, s);
}

/* Puts back the blocks that other threads freed. */
static void gm_small_open_mail(gm_small_heap *h) {
    if (__atomic_load_n(&h->mail, __ATOMIC_RELAXED) == NULL) return;
    gm_small *b = __atomic_exchange_n(&h->mail, NULL, __ATOMIC_ACQUIRE);
    while (b != NULL) {
        gm_small *next = b->next;
        gm_small_put(h, GM_SPAN_OF(b), b);
        b = next;
    }
}

/* As a thread ends (from a destructor, as a thread that C started may use the heap too), its
 * heap gives back what it can and waits for another thread. */
static void gm_small_end(void *arg) {
    (void)arg;
    gm_small_heap *h = gm_small_mine;
    if (h == NULL) return;
    gm_small_mine = NULL;
    gm_rt_acquire();
    __atomic_store_n(&h->idle, 1, __ATOMIC_RELEASE);
    gm_small_open_mail(h);
    for (size_t c = 0; c < GM_SMALL_CLASSES; c++) {
        for (gm_span *s = h->spans[c], *next; s != NULL; s = next) {
            next = s->next;
            if (s->out == 0) gm_span_retire(h, s);
        }
    }
    while (h->empty != NULL) {
        gm_span *s = h->empty;
        h->empty = s->next;
        gm_span_unmap(s);
    }
    h->nempty = 0;
    h->next = gm_small_idle;
    gm_small_idle = h;
    gm_rt_release();
}
#if defined(GM_WASI)
static void gm_small_note(gm_small_heap *h) { (void)h; }
#elif defined(_WIN32)
static DWORD gm_small_key = FLS_OUT_OF_INDEXES;
static INIT_ONCE gm_small_once = INIT_ONCE_STATIC_INIT;
static void WINAPI gm_small_fls(PVOID arg) { gm_small_end(arg); }
static BOOL CALLBACK gm_small_init(PINIT_ONCE o, PVOID p, PVOID *c) {
    (void)o; (void)p; (void)c;
    gm_small_key = FlsAlloc(gm_small_fls);
    return TRUE;
}
static void gm_small_note(gm_small_heap *h) {
    InitOnceExecuteOnce(&gm_small_once, gm_small_init, NULL, NULL);
    if (gm_small_key != FLS_OUT_OF_INDEXES) FlsSetValue(gm_small_key, h);
}
#else
static pthread_key_t gm_small_key;
static bool gm_small_keyed;
static void gm_small_init(void) { gm_small_keyed = pthread_key_create(&gm_small_key, gm_small_end) == 0; }
static void gm_small_note(gm_small_heap *h) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, gm_small_init);
    if (gm_small_keyed) pthread_setspecific(gm_small_key, h);
}
#endif

/* Gives the thread a heap: one whose thread has ended, or a new one. */
static gm_small_heap *gm_small_begin(void) {
    gm_rt_acquire();
    gm_small_heap *h = gm_small_idle;
    if (h != NULL) {
        gm_small_idle = h->next;
        __atomic_store_n(&h->idle, 0, __ATOMIC_RELEASE);
    }
    gm_rt_release();
    if (h == NULL) {
        h = (gm_small_heap *)calloc(1, sizeof *h);
        if (h == NULL) return NULL;
    }
    gm_small_mine = h;
    gm_small_note(h);
    return h;
}

/* A block of class c where the class's first span has none, or the thread has no heap. */
static __attribute__((noinline)) void *gm_small_refill(size_t c) {
    gm_small_heap *h = gm_small_mine;
    if (h == NULL && (h = gm_small_begin()) == NULL) return NULL;
    size_t size = (c + 1) * 16;
    gm_span *s = h->spans[c];
    if (s == NULL) {
        gm_small_open_mail(h);
        s = h->spans[c];
    }
    if (s == NULL) {
        s = h->empty;
        if (s != NULL) {
            h->empty = s->next;
            h->nempty--;
        } else {
            s = (gm_span *)gm_span_map();
            if (s == NULL) return NULL;
        }
        h->used++;
        *s = (gm_span){.heap = h, .cls = (uint32_t)c, .total = (uint32_t)((GM_SPAN - 64 - GM_SPAN_HEAD) / size)};
        gm_span_link(h, s);
    }
    if (s->free == NULL) {
        /* A page's worth of blocks at a time, in the order of their addresses. */
        uint32_t n = (uint32_t)(4096 / size);
        if (n > s->total - s->cut) n = s->total - s->cut;
        gm_small **end = &s->free;
        for (uint32_t i = 0; i < n; i++) {
            gm_small *b = (gm_small *)((char *)s + GM_SPAN_HEAD + s->cut++ * size);
            b->mark = GM_SMALL_FREE(b);
            *end = b;
            end = &b->next;
        }
        *end = NULL;
    }
    gm_small *b = s->free;
    s->free = b->next;
    b->mark = 0;
    if (++s->out == s->total) gm_span_unlink(h, s);
    return b;
}

/* Frees block b of a heap that is not the thread's. (If the heap's thread ends just before the
 * block goes into its mailbox, the block waits there for the next that is freed so, or for the
 * heap's next thread.) */
static __attribute__((noinline)) void gm_small_send(gm_small_heap *h, gm_small *b) {
    if (gm_small_is_idle(h)) {
        gm_rt_acquire();
        bool idle = gm_small_is_idle(h);
        if (idle) {
            gm_small_open_mail(h);
            gm_small_put(h, GM_SPAN_OF(b), b);
        }
        gm_rt_release();
        if (idle) return;
    }
    b->next = __atomic_load_n(&h->mail, __ATOMIC_RELAXED);
    while (!__atomic_compare_exchange_n(&h->mail, &b->next, b, true, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
}

/* Block b carries the mark of a free block: traps if it is one. */
static __attribute__((noinline, cold)) void gm_small_freed(gm_small *b, const char *file, uint32_t line, uint32_t col) {
    gm_small *x = GM_SPAN_OF(b)->free;
    while (x != NULL && x != b) x = x->next;
    if (x == NULL) return;
    char msg[64];
    snprintf(msg, sizeof msg, "double free of heap block 0x%llx", (unsigned long long)(uintptr_t)b);
    gm_trap(msg, file, line, col);
}

#ifdef GM_ASAN
static bool gm_small_fits(size_t size, size_t align) { (void)size; (void)align; return false; }
#else
static inline bool gm_small_fits(size_t size, size_t align) { return size <= GM_SMALL_MAX && align <= 16; }
#endif

static inline void *gm_small_alloc(size_t size) {
    size_t c = gm_small_class(size);
    gm_small_heap *h = gm_small_mine;
    if (h == NULL) return gm_small_refill(c);
    gm_span *s = h->spans[c];
    if (s == NULL || s->free == NULL) return gm_small_refill(c);
    gm_small *b = s->free;
    s->free = b->next;
    b->mark = 0;
    if (++s->out == s->total) gm_span_unlink(h, s);
    return b;
}

static inline void gm_small_release(void *p, const char *file, uint32_t line, uint32_t col) {
    gm_small *b = (gm_small *)p;
    gm_span *s = GM_SPAN_OF(b);
    gm_small_heap *h = s->heap;
    if (h != gm_small_mine) {
        gm_small_send(h, b);
        return;
    }
    if (b->mark == GM_SMALL_FREE(b)) gm_small_freed(b, file, line, col);
    gm_small_put(h, s, b);
}

/* ---- the blocks of Debug builds ---------------------------------------------------------- */

/* In debug builds every block ever handed out is remembered: a hash table keyed by address
 * (open addressing; entries are never removed, a freed block is only marked) tells a double
 * free from a free of an address that was never a block. */
enum { GM_HB_EMPTY = 0, GM_HB_LIVE = 1, GM_HB_FREED = 2 };
typedef struct { uintptr_t addr; size_t size; uint8_t state; } gm_hblock;
static gm_hblock *gm_hb_tab;
static size_t gm_hb_cap, gm_hb_used;

static size_t gm_hb_index(uintptr_t addr, size_t cap) {
    uint64_t h = ((uint64_t)addr >> 3) * 0x9e3779b97f4a7c15ull;
    return (size_t)(h >> 29) & (cap - 1);
}

/* The slot for addr: its entry if it has one, else the empty slot where it belongs. */
static gm_hblock *gm_hb_slot(uintptr_t addr) {
    size_t i = gm_hb_index(addr, gm_hb_cap);
    while (gm_hb_tab[i].state != GM_HB_EMPTY && gm_hb_tab[i].addr != addr) i = (i + 1) & (gm_hb_cap - 1);
    return &gm_hb_tab[i];
}

static gm_hblock *gm_hb_find(uintptr_t addr) {
    if (gm_hb_cap == 0) return NULL;
    gm_hblock *s = gm_hb_slot(addr);
    return s->state == GM_HB_EMPTY ? NULL : s;
}

static void gm_hb_record(uintptr_t addr, size_t size) {
    if ((gm_hb_used + 1) * 2 > gm_hb_cap) {
        gm_hblock *old = gm_hb_tab;
        size_t old_cap = gm_hb_cap;
        size_t cap = old_cap == 0 ? 256 : old_cap * 2;
        gm_hblock *tab = (gm_hblock *)calloc(cap, sizeof(gm_hblock));
        if (tab == NULL) gm_trap("out of memory", NULL, 0, 0);
        gm_hb_tab = tab;
        gm_hb_cap = cap;
        for (size_t i = 0; i < old_cap; i++) {
            if (old[i].state != GM_HB_EMPTY) *gm_hb_slot(old[i].addr) = old[i];
        }
        free(old);
    }
    gm_hblock *s = gm_hb_slot(addr);
    if (s->state == GM_HB_EMPTY) gm_hb_used++;
    s->addr = addr;
    s->size = size;
    s->state = GM_HB_LIVE;
}

GM_API void *gm_heap_alloc(size_t size, size_t align) {
    if (gm_debug == 0) {
        if (gm_small_fits(size, align)) return gm_small_alloc(size);
        if (align <= GM_MALLOC_ALIGN) return malloc(size == 0 ? 1 : size);
    }
    if (align == 0) align = 1;
    if (size > SIZE_MAX - align - sizeof(void *)) return NULL;
    uint8_t *raw = (uint8_t *)malloc(size + align + sizeof(void *));
    if (raw == NULL) return NULL;
    uintptr_t a = ((uintptr_t)raw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint8_t *p = raw + (a - (uintptr_t)raw);
    memcpy(p - sizeof(void *), &raw, sizeof raw);
    if (gm_debug != 0) {
        memset(p, 0xAA, size);
        gm_rt_acquire();
        gm_hb_record(a, size);
        gm_rt_release();
    }
    return p;
}

static void gm_heap_release(void *p) {
    uint8_t *raw;
    memcpy(&raw, (uint8_t *)p - sizeof(void *), sizeof raw);
    free(raw);
}

/* ---- allocation tags (Debug builds, §18.3) ---------------------------------------------- */

typedef struct { void *p, *owner, *vt; char *site; } gm_atag;
static gm_atag *gm_atags;      /* open addressing; p == NULL is empty, p == 1 a deleted entry */
static size_t gm_atag_cap, gm_atag_used;

static size_t gm_atag_slot(void *p) {
    uintptr_t h = (uintptr_t)p * (uintptr_t)0x9E3779B97F4A7C15ull;
    return (size_t)(h >> 7) & (gm_atag_cap - 1);
}

static char *gm_site_str(const uint8_t *file, size_t flen, uint32_t line, uint32_t col) {
    char *s = (char *)malloc(flen + 32);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    memcpy(s, file, flen);
    snprintf(s + flen, 32, ":%u:%u", (unsigned)line, (unsigned)col);
    return s;
}

static void gm_atag_grow(void) {
    gm_atag *old = gm_atags;
    size_t old_cap = gm_atag_cap;
    gm_atag_cap = old_cap ? old_cap * 2 : 256;
    gm_atags = (gm_atag *)calloc(gm_atag_cap, sizeof(gm_atag));
    if (gm_atags == NULL) gm_trap("out of memory", NULL, 0, 0);
    gm_atag_used = 0;
    for (size_t i = 0; i < old_cap; i++) {
        if ((uintptr_t)old[i].p > 1) {
            size_t j = gm_atag_slot(old[i].p);
            while (gm_atags[j].p != NULL) j = (j + 1) & (gm_atag_cap - 1);
            gm_atags[j] = old[i];
            gm_atag_used++;
        }
    }
    free(old);
}

/* The slot holding p, or NULL. */
static gm_atag *gm_atag_find(void *p) {
    if (gm_atag_cap == 0) return NULL;
    for (size_t j = gm_atag_slot(p);; j = (j + 1) & (gm_atag_cap - 1)) {
        if (gm_atags[j].p == NULL) return NULL;
        if (gm_atags[j].p == p) return &gm_atags[j];
    }
}

GM_API void gm_alloc_tag(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col) {
    char *site = gm_site_str(file, flen, line, col);
    gm_rt_acquire();
    gm_atag *t = gm_atag_find(p);
    if (t == NULL) {
        if (2 * (gm_atag_used + 1) > gm_atag_cap) gm_atag_grow();
        size_t j = gm_atag_slot(p);
        while ((uintptr_t)gm_atags[j].p > 1) j = (j + 1) & (gm_atag_cap - 1);
        t = &gm_atags[j];
        if (t->p == NULL) gm_atag_used++;
    } else {
        free(t->site);
    }
    *t = (gm_atag){p, owner, vt, site};
    gm_rt_release();
}

GM_API void gm_alloc_check(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col,
                           const char *tfile, uint32_t tline, uint32_t tcol) {
    gm_rt_acquire();
    gm_atag *t = gm_atag_find(p);
    if (t == NULL) {
        gm_rt_release();
        return;
    }
    if (t->owner != owner || t->vt != vt) {
        char *at = gm_site_str(file, flen, line, col);
        char msg[1024];
        snprintf(msg, sizeof msg, "memory allocated at %s is freed at %s through a different allocator", t->site, at);
        gm_rt_release();
        gm_trap(msg, tfile, tline, tcol);
    }
    free(t->site);
    *t = (gm_atag){(void *)1, NULL, NULL, NULL};
    gm_rt_release();
}

GM_API void gm_heap_free(void *p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    if (gm_debug == 0) {
        if (p == NULL) return;
        if (gm_small_fits(size, align)) gm_small_release(p, file, line, col);
        else if (align <= GM_MALLOC_ALIGN) free(p);
        else gm_heap_release(p);
        return;
    }
    char msg[160];
    gm_rt_acquire();
    gm_hblock *b = gm_hb_find((uintptr_t)p);
    if (b != NULL && b->state == GM_HB_FREED) {
        snprintf(msg, sizeof msg, "double free of heap block 0x%llx", (unsigned long long)(uintptr_t)p);
        gm_rt_release();
        gm_trap(msg, file, line, col);
    }
    if (b != NULL && b->size != size) {
        snprintf(msg, sizeof msg, "invalid free of 0x%llx: the heap block there has %llu bytes, not %llu",
                 (unsigned long long)(uintptr_t)p, (unsigned long long)b->size, (unsigned long long)size);
        gm_rt_release();
        gm_trap(msg, file, line, col);
    }
    if (b == NULL) {
        snprintf(msg, sizeof msg, "invalid free of 0x%llx: not the start of a live heap block of %llu bytes",
                 (unsigned long long)(uintptr_t)p, (unsigned long long)size);
        gm_rt_release();
        gm_trap(msg, file, line, col);
    }
    b->state = GM_HB_FREED;
    gm_rt_release();
    memset(p, 0xDD, size);
    gm_heap_release(p);
}

/* Moves the block p of `old` bytes to one of `new` bytes with the same contents, through
 * realloc, which can grow a block in place or remap a large block's pages instead of
 * copying them. NULL if it cannot, with p as it was: for a small block, unless the new size
 * is of the same class, and always in Debug builds, which keep track of every block. */
GM_API void *gm_heap_remap(void *p, size_t old, size_t new, size_t align) {
    if (align == 0) align = 1;
    if (gm_debug != 0 || new > SIZE_MAX - align - sizeof(void *)) return NULL;
    if (gm_small_fits(old, align) || gm_small_fits(new, align)) {
        bool same = gm_small_fits(old, align) && gm_small_fits(new, align) && gm_small_class(old) == gm_small_class(new);
        return same ? p : NULL;
    }
    if (align <= GM_MALLOC_ALIGN) return realloc(p, new == 0 ? 1 : new);
    uint8_t *raw;
    memcpy(&raw, (uint8_t *)p - sizeof(void *), sizeof raw);
    size_t off = (size_t)((uint8_t *)p - raw);
    uint8_t *nraw = (uint8_t *)realloc(raw, new + align + sizeof(void *));
    if (nraw == NULL) return NULL;
    uintptr_t a = ((uintptr_t)nraw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint8_t *np = nraw + (a - (uintptr_t)nraw);
    /* The new block may be aligned differently from the old one. */
    if ((size_t)(np - nraw) != off) memmove(np, nraw + off, old < new ? old : new);
    memcpy(np - sizeof(void *), &nraw, sizeof nraw);
    return np;
}

#endif /* GM_FREESTANDING */

/* ---- checksums with the processor's instructions ------------------------------------------
 *
 * gm_crc32_blocks and gm_sha256_blocks do what lib/std/hash does in Gamma, where the processor
 * the program runs on has instructions for it, which a program built for any processor of its
 * architecture finds out as it runs. Where it has none they say so, and the Gamma code does
 * the work; it is also what compile-time evaluation runs. */

#if !defined(GM_FREESTANDING) && defined(__x86_64__) && defined(__GNUC__)
#include <cpuid.h>
#define GM_HASH_X86 1
#elif !defined(GM_FREESTANDING) && defined(__aarch64__) && defined(__GNUC__) && !defined(__AARCH64EB__)
#define GM_HASH_A64 1
#ifdef __linux__
#include <sys/auxv.h>
#endif
#endif

enum { GM_CPU_KNOWN = 1, GM_CPU_CRC = 2, GM_CPU_SHA256 = 4 };

/* What the processor has, asked once (by each thread that comes first: the answer is the same). */
static int gm_cpu_has(int what) {
    static int known;
    int has = __atomic_load_n(&known, __ATOMIC_RELAXED);
    if (has == 0) {
        has = GM_CPU_KNOWN;
#if defined(GM_HASH_X86)
        unsigned a, b, c, d;
        if (__get_cpuid(1, &a, &b, &c, &d)) {
            /* SSSE3 and SSE4.1 for the shuffles around the instructions. */
            bool sse = (c >> 9 & 1) != 0 && (c >> 19 & 1) != 0;
            if (sse && (c >> 1 & 1) != 0) has |= GM_CPU_CRC;    /* PCLMULQDQ */
            if (sse && __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b >> 29 & 1) != 0) has |= GM_CPU_SHA256;
        }
#elif defined(GM_HASH_A64)
#if defined(__linux__)
        unsigned long hw = getauxval(AT_HWCAP);
        if ((hw >> 7 & 1) != 0) has |= GM_CPU_CRC;
        if ((hw >> 6 & 1) != 0) has |= GM_CPU_SHA256;
#elif defined(__APPLE__)
        has |= GM_CPU_CRC | GM_CPU_SHA256;
#elif defined(_WIN32)
        if (IsProcessorFeaturePresent(31)) has |= GM_CPU_CRC;       /* PF_ARM_V8_CRC32_INSTRUCTIONS_AVAILABLE */
        if (IsProcessorFeaturePresent(30)) has |= GM_CPU_SHA256;    /* PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE */
#endif
#endif
        __atomic_store_n(&known, has, __ATOMIC_RELAXED);
    }
    return has & what;
}

#ifdef GM_HASH_X86
typedef long long gm_v2di __attribute__((vector_size(16)));
typedef int gm_v4si __attribute__((vector_size(16)));
typedef unsigned gm_v4su __attribute__((vector_size(16)));
typedef char gm_v16qi __attribute__((vector_size(16)));

#define GM_CRC_FN static __attribute__((target("pclmul,sse4.1")))
#define GM_SHA_FN static __attribute__((target("sha,sse4.1,ssse3")))

/* x times 2^k for the k of the folding constants, plus the next 16 bytes. */
#define GM_CRC_FOLD(x, k, next) \
    ((gm_v2di)__builtin_ia32_pclmulqdq128(x, k, 0x00) ^ (gm_v2di)__builtin_ia32_pclmulqdq128(x, k, 0x11) ^ (next))

/* Folding by carry-less multiplication: Gopal et al., "Fast CRC Computation for Generic
 * Polynomials Using PCLMULQDQ Instruction" (Intel, 2009), with the constants for this
 * polynomial, bits reflected. */
GM_CRC_FN uint32_t gm_crc32_fold(uint32_t crc, const uint8_t *p, size_t n) {
    const gm_v2di k12 = {0x0154442bd4, 0x01c6e41596}, k34 = {0x01751997d0, 0x00ccaa009e};
    const gm_v2di k5 = {0x0163cd6124, 0}, poly = {0x01db710641, 0x01f7011641}, low = {0xffffffff, 0xffffffff};
    gm_v2di x[4], d[4];
    memcpy(x, p, 64);
    x[0] ^= (gm_v2di){(long long)crc, 0};
    for (p += 64, n -= 64; n >= 64; p += 64, n -= 64) {
        memcpy(d, p, 64);
        for (int i = 0; i < 4; i++) x[i] = GM_CRC_FOLD(x[i], k12, d[i]);
    }
    gm_v2di a = GM_CRC_FOLD(x[0], k34, x[1]);
    a = GM_CRC_FOLD(a, k34, x[2]);
    a = GM_CRC_FOLD(a, k34, x[3]);
    for (; n >= 16; p += 16, n -= 16) {
        memcpy(d, p, 16);
        a = GM_CRC_FOLD(a, k34, d[0]);
    }
    /* 128 bits to 64, then Barrett reduction to 32. */
    a = (gm_v2di)__builtin_ia32_pclmulqdq128(a, k34, 0x10) ^ (gm_v2di){a[1], 0};
    gm_v2di hi = {(long long)((uint64_t)a[0] >> 32 | (uint64_t)a[1] << 32), (long long)((uint64_t)a[1] >> 32)};
    a = (gm_v2di)__builtin_ia32_pclmulqdq128(a & low, k5, 0x00) ^ hi;
    gm_v2di t = (gm_v2di)__builtin_ia32_pclmulqdq128(a & low, poly, 0x10);
    a ^= (gm_v2di)__builtin_ia32_pclmulqdq128(t & low, poly, 0x00);
    return (uint32_t)((uint64_t)a[0] >> 32);
}
#endif

#ifdef GM_HASH_A64
static uint32_t gm_crc32_fold(uint32_t crc, const uint8_t *p, size_t n) {
    for (; n >= 8; p += 8, n -= 8) {
        uint64_t w;
        memcpy(&w, p, 8);
        __asm__(".arch_extension crc\n\tcrc32x %w0, %w0, %x1" : "+r"(crc) : "r"(w));
    }
    return crc;
}
#endif

/* The CRC-32 state (std/hash/crc32) after the n bytes at p, a multiple of 16 and at least 64,
 * or -1 if the processor has no instructions for it. */
GM_API int64_t gm_crc32_blocks(uint32_t crc, const uint8_t *p, size_t n) {
#if defined(GM_HASH_X86) || defined(GM_HASH_A64)
    if (n >= 64 && gm_cpu_has(GM_CPU_CRC)) return (int64_t)gm_crc32_fold(crc, p, n);
#endif
    (void)crc; (void)p; (void)n;
    return -1;
}

#if defined(GM_HASH_X86) || defined(GM_HASH_A64)
static const uint32_t gm_sha256_k[64] __attribute__((aligned(16))) = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
#endif

#ifdef GM_HASH_X86
GM_SHA_FN void gm_sha256_rounds(uint32_t *h, const uint8_t *p, size_t n) {
    const gm_v16qi swap = {3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12};
    /* The instructions take the state as (f, e, b, a) and (h, g, d, c), lowest lane first. */
    gm_v4su abef = {h[5], h[4], h[1], h[0]}, cdgh = {h[7], h[6], h[3], h[2]};
    for (; n >= 64; p += 64, n -= 64) {
        gm_v4su abef0 = abef, cdgh0 = cdgh, w[4];
        memcpy(w, p, 64);
        /* Unrolled, `w` stays in registers. */
#pragma GCC unroll 16
        for (int i = 0; i < 16; i++) {
            gm_v4su *x = &w[i & 3];
            if (i < 4) {
                *x = (gm_v4su)__builtin_ia32_pshufb128((gm_v16qi)*x, swap);
            } else {
                gm_v4su y = w[(i + 2) & 3], z = w[(i + 3) & 3];
                gm_v4su m = (gm_v4su)__builtin_ia32_sha256msg1((gm_v4si)*x, (gm_v4si)w[(i + 1) & 3]);
                m += (gm_v4su){y[1], y[2], y[3], z[0]};
                *x = (gm_v4su)__builtin_ia32_sha256msg2((gm_v4si)m, (gm_v4si)z);
            }
            gm_v4su k;
            memcpy(&k, &gm_sha256_k[4 * i], 16);
            k += *x;
            cdgh = (gm_v4su)__builtin_ia32_sha256rnds2((gm_v4si)cdgh, (gm_v4si)abef, (gm_v4si)k);
            k = (gm_v4su){k[2], k[3], k[2], k[3]};
            abef = (gm_v4su)__builtin_ia32_sha256rnds2((gm_v4si)abef, (gm_v4si)cdgh, (gm_v4si)k);
        }
        abef += abef0;
        cdgh += cdgh0;
    }
    h[0] = abef[3]; h[1] = abef[2]; h[4] = abef[1]; h[5] = abef[0];
    h[2] = cdgh[3]; h[3] = cdgh[2]; h[6] = cdgh[1]; h[7] = cdgh[0];
}
#endif

#ifdef GM_HASH_A64
typedef unsigned gm_v4su __attribute__((vector_size(16)));

static void gm_sha256_rounds(uint32_t *h, const uint8_t *p, size_t n) {
    gm_v4su abcd, efgh;
    memcpy(&abcd, h, 16);
    memcpy(&efgh, h + 4, 16);
    for (; n >= 64; p += 64, n -= 64) {
        gm_v4su abcd0 = abcd, efgh0 = efgh, w[4];
        memcpy(w, p, 64);
        /* Unrolled, `w` stays in registers. */
#pragma GCC unroll 16
        for (int i = 0; i < 16; i++) {
            gm_v4su *x = &w[i & 3];
            if (i < 4) {
                __asm__("rev32 %0.16b, %0.16b" : "+w"(*x));
            } else {
                __asm__(".arch_extension sha2\n\tsha256su0 %0.4s, %1.4s\n\tsha256su1 %0.4s, %2.4s, %3.4s"
                        : "+&w"(*x) : "w"(w[(i + 1) & 3]), "w"(w[(i + 2) & 3]), "w"(w[(i + 3) & 3]));
            }
            gm_v4su k, was = abcd;
            memcpy(&k, &gm_sha256_k[4 * i], 16);
            k += *x;
            __asm__(".arch_extension sha2\n\tsha256h %q0, %q1, %2.4s\n\tsha256h2 %q1, %q3, %2.4s"
                    : "+&w"(abcd), "+&w"(efgh) : "w"(k), "w"(was));
        }
        abcd += abcd0;
        efgh += efgh0;
    }
    memcpy(h, &abcd, 16);
    memcpy(h + 4, &efgh, 16);
}
#endif

/* Mixes the n bytes at p, a multiple of 64, into the SHA-256 state (std/hash/sha256) in the 32
 * bytes at `state`, and returns 0; or returns -1 if the processor has no instructions for it. */
GM_API int64_t gm_sha256_blocks(uint8_t *state, size_t len, const uint8_t *p, size_t n) {
#if defined(GM_HASH_X86) || defined(GM_HASH_A64)
    if (len == 32 && gm_cpu_has(GM_CPU_SHA256)) {
        uint32_t h[8];
        memcpy(h, state, 32);
        gm_sha256_rounds(h, p, n);
        memcpy(state, h, 32);
        return 0;
    }
#endif
    (void)state; (void)len; (void)p; (void)n;
    return -1;
}
#ifndef GM_FREESTANDING
static void gm_fiber_pool_free(void);
#ifdef GM_WASI
/* ---- threads ---------------------------------------------------------------------------- */

/* WASI has one thread, whose stack the linker sets up, as large as GM_MAIN_STACK_SIZE
 * elsewhere. A program that switches fibers runs its entry under the fiber driver
 * (gm_wasi_drive), which the context switch needs at the bottom of the stack. */
static int gm_wasi_drive(int (*f)(gm_node *), gm_node *cx);

GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx) {
    int status = f(cx);
    gm_fiber_pool_free();
    return gm_finish_main(status);
}
GM_API int gm_run_main_fibers(int (*f)(gm_node *), gm_node *cx) {
    int status = gm_wasi_drive(f, cx);
    gm_fiber_pool_free();
    return gm_finish_main(status);
}
GM_API void gm_run_export(int (*f)(gm_node *)) { (void)f(NULL); }

#ifdef GM_SAFE
GM_API int64_t gm_thread_spawn(gm_sptr f, gm_sptr arg) {
    (void)f; (void)arg;
    return gm_io_error(ENOTSUP);
}
#else
GM_API int64_t gm_thread_spawn(void *f, void *arg) {
    (void)f; (void)arg;
    return gm_io_error(ENOTSUP);
}
#endif
/* No thread can have been spawned, so there is none to join or detach. */
GM_API int64_t gm_thread_join(int64_t h) { (void)h; return gm_io_error(EINVAL); }
GM_API int64_t gm_thread_detach(int64_t h) { (void)h; return gm_io_error(EINVAL); }
GM_API void gm_thread_yield(void) {}

/* No other thread can change the word: a wait with a timeout sleeps it out, and one without
 * returns at once (a spurious wake-up, which callers allow for). */
GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    if (timeout_ns > 0 && __atomic_load_n(addr, __ATOMIC_ACQUIRE) == expected) gm_clock_sleep((uint64_t)timeout_ns);
    return 0;
}
GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    (void)addr; (void)n;
    return 0;
}
GM_API uint32_t gm_cpu_count(void) { return 1; }
#elif !defined(_WIN32)
/* ---- threads ---------------------------------------------------------------------------- */

/* `detached` and `finished` are guarded by gm_rt_lock: whichever of the thread's end and
 * the call to detach it comes second frees the record. */
#ifdef GM_SAFE
typedef struct { pthread_t t; void (*f)(gm_sptr); gm_sptr arg; int detached, finished; } gm_thread;
#else
typedef struct { pthread_t t; void (*f)(void *); void *arg; int detached, finished; } gm_thread;
#endif

/* The stack size of the threads the runtime starts. */
#define GM_THREAD_STACK_SIZE ((size_t)8 << 20)

static void *gm_thread_main(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_thread *t = (gm_thread *)p;
    t->f(t->arg);
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    gm_rt_acquire();
    if (t->detached) {
        gm_rt_release();
        free(t);
    } else {
        t->finished = 1;
        gm_rt_release();
    }
    return NULL;
}

/* The stack of the thread that runs the program's entry function: larger than a
 * typical process default, so deep recursion behaves alike on every host. */
#define GM_MAIN_STACK_SIZE ((size_t)64 << 20)

typedef struct { int (*f)(gm_node *); gm_node *cx; int status; } gm_main_call;

static void *gm_main_thread(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_main_call *c = (gm_main_call *)p;
    c->status = c->f(c->cx);
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    return NULL;
}

/* Runs entry `f` under context `cx` on a thread of its own and returns its status;
 * on the calling thread if no such thread can be started. */
GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx) {
    gm_main_call c = {f, cx, 0};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, GM_MAIN_STACK_SIZE);
    pthread_t t;
    int r = pthread_create(&t, &attr, gm_main_thread, &c);
    pthread_attr_destroy(&attr);
    if (r != 0) {
        gm_main_thread(&c);
        return gm_finish_main(c.status);
    }
    pthread_join(t, NULL);
    return gm_finish_main(c.status);
}

/* A thread's handle names it in this table (see gm_table). */
static gm_table gm_threads;

#ifdef GM_SAFE
GM_API int64_t gm_thread_spawn(gm_sptr f, gm_sptr arg) {
    void *entry = gm_safe_check_fn(f, 0, NULL, 0, 0);
    __atomic_store_n(&gm_safe_threaded, 1, __ATOMIC_SEQ_CST);
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(gm_sptr))entry;
    t->arg = arg;
#else
GM_API int64_t gm_thread_spawn(void *f, void *arg) {
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(void *))f;
    t->arg = arg;
#endif
    t->detached = t->finished = 0;
    int64_t h = gm_table_add(&gm_threads, t);
    if (h == 0) {
        free(t);
        return gm_io_error(ENOMEM);
    }
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, GM_THREAD_STACK_SIZE);
    int r = pthread_create(&t->t, &attr, gm_thread_main, t);
    pthread_attr_destroy(&attr);
    if (r != 0) {
        gm_rt_acquire();
        gm_table_take(&gm_threads, h);
        gm_rt_release();
        free(t);
        return gm_io_error(r);
    }
    return h;
}

/* Takes the thread of handle h out of the table; NULL if h is not the handle of a live thread. */
static gm_thread *gm_thread_take(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    gm_rt_release();
    return t;
}

GM_API int64_t gm_thread_join(int64_t h) {
    gm_flush();
    gm_thread *t = gm_thread_take(h);
    if (t == NULL) return gm_io_error(EBADF);
    int r = pthread_join(t->t, NULL);
    free(t);
    return r == 0 ? 0 : gm_io_error(r);
}

GM_API int64_t gm_thread_detach(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    if (t == NULL) {
        gm_rt_release();
        return gm_io_error(EBADF);
    }
    int done = t->finished;
    pthread_t tid = t->t;
    t->detached = 1;
    gm_rt_release();
    int r = pthread_detach(tid);
    if (done) free(t);
    return r == 0 ? 0 : gm_io_error(r);
}

GM_API void gm_thread_yield(void) { sched_yield(); }

#if defined(__linux__) && (defined(SYS_futex) || defined(SYS_futex_time64))
static long gm_futex(uint32_t *addr, int op, uint32_t val, int64_t timeout_ns) {
#if __SIZEOF_POINTER__ == 4 && defined(SYS_futex_time64)
    /* A 32-bit system has a call that takes 64-bit times (Linux 5.1) and, except on newer
     * machines such as RISC-V, an older one that takes 32-bit ones. */
    struct { int64_t sec, nsec; } t64 = {timeout_ns / 1000000000, timeout_ns % 1000000000};
    long r = syscall(SYS_futex_time64, addr, op, val, timeout_ns >= 0 ? &t64 : NULL, NULL, 0);
#ifdef SYS_futex
    if (r != 0 && errno == ENOSYS) {
        int64_t sec = timeout_ns / 1000000000;
        struct { int32_t sec, nsec; } t32 = {sec > INT32_MAX ? INT32_MAX : (int32_t)sec, (int32_t)(timeout_ns % 1000000000)};
        r = syscall(SYS_futex, addr, op, val, timeout_ns >= 0 ? &t32 : NULL, NULL, 0);
    }
#endif
    return r;
#else
    struct timespec t = {(time_t)(timeout_ns / 1000000000), (long)(timeout_ns % 1000000000)};
    return syscall(SYS_futex, addr, op, val, timeout_ns >= 0 ? &t : NULL, NULL, 0);
#endif
}

GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    gm_flush();
    /* FUTEX_WAIT_PRIVATE */
    long r = gm_futex(addr, 128, expected, timeout_ns);
    if (r != 0 && errno != EAGAIN && errno != ETIMEDOUT && errno != EINTR) return gm_io_error(errno);
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    /* FUTEX_WAKE_PRIVATE */
    (void)gm_futex(addr, 129, n > 0x7fffffffu ? 0x7fffffffu : n, -1);
    return 0;
}
#elif defined(__APPLE__)
extern int __ulock_wait(uint32_t op, void *addr, uint64_t value, uint32_t timeout_us);
extern int __ulock_wake(uint32_t op, void *addr, uint64_t wake_value);

GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    gm_flush();
    uint64_t us = timeout_ns < 0 ? 0 : (uint64_t)timeout_ns / 1000 + 1;
    if (us > 0xffffffffu) us = 0xffffffffu;
    /* UL_COMPARE_AND_WAIT; a timeout of 0 means forever */
    __ulock_wait(1, addr, expected, (uint32_t)us);
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    /* UL_COMPARE_AND_WAIT | ULF_WAKE_ALL: one wake-up per call is not offered */
    (void)n;
    __ulock_wake(1 | 0x100, addr, 0);
    return 0;
}
#else
/* No futex: poll the word, sleeping a little between looks. */
GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    gm_flush();
    int64_t waited = 0;
    while (__atomic_load_n(addr, __ATOMIC_ACQUIRE) == expected) {
        if (timeout_ns >= 0 && waited >= timeout_ns) break;
        struct timespec t = {0, 50000};
        nanosleep(&t, NULL);
        waited += 50000;
        if (waited >= 1000000) break; /* wake up spuriously now and then */
    }
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    (void)addr;
    (void)n;
    return 0;
}
#endif

GM_API uint32_t gm_cpu_count(void) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n < 1 ? 1 : (uint32_t)n;
}
#else
/* Windows: threads from _beginthreadex, the futex from WaitOnAddress. */

/* `detached` and `finished` are guarded by gm_rt_lock, as on other systems. */
#ifdef GM_SAFE
typedef struct { HANDLE t; void (*f)(gm_sptr); gm_sptr arg; int detached, finished; } gm_thread;
#else
typedef struct { HANDLE t; void (*f)(void *); void *arg; int detached, finished; } gm_thread;
#endif

/* The stack size of the threads the runtime starts (address space only: the pages are
 * committed as the stack grows). */
#define GM_THREAD_STACK_SIZE ((size_t)8 << 20)

static unsigned __stdcall gm_thread_main(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_thread *t = (gm_thread *)p;
#if defined(GM_NATIVE_CODE) && defined(GM_SAFE)
    /* A function of the native back end, which takes the pointer as two arguments. (Elsewhere C
     * passes such a struct in the same way.) */
    ((void (*)(uintptr_t, uint64_t))t->f)(t->arg.ptr, t->arg.cap);
#else
    t->f(t->arg);
#endif
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    gm_rt_acquire();
    if (t->detached) {
        gm_rt_release();
        free(t);
    } else {
        t->finished = 1;
        gm_rt_release();
    }
    return 0;
}

/* The stack of the thread that runs the program's entry function: larger than a
 * typical process default, so deep recursion behaves alike on every host. */
#define GM_MAIN_STACK_SIZE ((size_t)64 << 20)

typedef struct { int (*f)(gm_node *); gm_node *cx; int status; } gm_main_call;

static unsigned __stdcall gm_main_thread(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_main_call *c = (gm_main_call *)p;
    c->status = c->f(c->cx);
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    return 0;
}

/* Runs entry `f` under context `cx` on a thread of its own and returns its status;
 * on the calling thread if no such thread can be started. */
GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx) {
    /* Standard streams carry bytes: no newline translation, no end-of-file character. */
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
    _setmode(2, _O_BINARY);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    DWORD mode;
    if (GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode)) SetConsoleOutputCP(CP_UTF8);
    gm_main_call c = {f, cx, 0};
    uintptr_t h = _beginthreadex(NULL, (unsigned)GM_MAIN_STACK_SIZE, gm_main_thread, &c,
                                 STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (h == 0) {
        gm_main_thread(&c);
        return gm_finish_main(c.status);
    }
    WaitForSingleObject((HANDLE)h, INFINITE);
    CloseHandle((HANDLE)h);
    return gm_finish_main(c.status);
}

/* A thread's handle names it in this table (see gm_table). */
static gm_table gm_threads;

#ifdef GM_SAFE
GM_API int64_t gm_thread_spawn(gm_sptr f, gm_sptr arg) {
    void *entry = gm_safe_check_fn(f, 0, NULL, 0, 0);
    __atomic_store_n(&gm_safe_threaded, 1, __ATOMIC_SEQ_CST);
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(gm_sptr))entry;
    t->arg = arg;
#else
GM_API int64_t gm_thread_spawn(void *f, void *arg) {
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(void *))f;
    t->arg = arg;
#endif
    t->detached = t->finished = 0;
    int64_t h = gm_table_add(&gm_threads, t);
    if (h == 0) {
        free(t);
        return gm_io_error(ENOMEM);
    }
    uintptr_t th = _beginthreadex(NULL, (unsigned)GM_THREAD_STACK_SIZE, gm_thread_main, t,
                                  STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (th == 0) {
        int e = errno;
        gm_rt_acquire();
        gm_table_take(&gm_threads, h);
        gm_rt_release();
        free(t);
        return gm_io_error(e);
    }
    t->t = (HANDLE)th;
    return h;
}

/* Takes the thread of handle h out of the table; NULL if h is not the handle of a live thread. */
static gm_thread *gm_thread_take(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    gm_rt_release();
    return t;
}

GM_API int64_t gm_thread_join(int64_t h) {
    gm_flush();
    gm_thread *t = gm_thread_take(h);
    if (t == NULL) return gm_io_error(EBADF);
    WaitForSingleObject(t->t, INFINITE);
    CloseHandle(t->t);
    free(t);
    return 0;
}

GM_API int64_t gm_thread_detach(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    if (t == NULL) {
        gm_rt_release();
        return gm_io_error(EBADF);
    }
    int done = t->finished;
    t->detached = 1;
    HANDLE th = t->t;
    gm_rt_release();
    /* Closing the handle does not stop the thread; it only gives up the right to join it. */
    CloseHandle(th);
    if (done) free(t);
    return 0;
}

GM_API void gm_thread_yield(void) { SwitchToThread(); }

GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    DWORD ms = INFINITE;
    if (timeout_ns >= 0) {
        int64_t m = timeout_ns / 1000000 + (timeout_ns % 1000000 != 0);
        ms = m >= (int64_t)INFINITE ? INFINITE - 1 : (DWORD)m;
    }
    WaitOnAddress((volatile VOID *)addr, &expected, sizeof expected, ms);
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    if (n == 1) WakeByAddressSingle((PVOID)addr);
    else if (n > 64) WakeByAddressAll((PVOID)addr);
    else for (uint32_t i = 0; i < n; i++) WakeByAddressSingle((PVOID)addr);
    return 0;
}

GM_API uint32_t gm_cpu_count(void) {
    DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    return n < 1 ? 1 : (uint32_t)n;
}
#endif

GM_API void gm_sys_write(int32_t fd, const void *p, size_t n) {
    if (fd == 2) gm_write_err((const uint8_t *)p, n);
    else gm_write_out((const uint8_t *)p, n);
}

/* Whether standard stream `fd` (0, 1 or 2) is a terminal, and its size: columns << 32 | rows,
 * 0 for a terminal whose size is unknown, -1 for anything else (a file, a pipe, nothing). */
#if defined(GM_WASI)
GM_API int64_t gm_term_size(int32_t fd) { return isatty(fd) ? 0 : -1; }
#elif !defined(_WIN32)
GM_API int64_t gm_term_size(int32_t fd) {
    if (!isatty(fd)) return -1;
    struct winsize w;
    if (ioctl(fd, TIOCGWINSZ, &w) != 0 || w.ws_col == 0 || w.ws_row == 0) return 0;
    return (int64_t)w.ws_col << 32 | (int64_t)w.ws_row;
}
#else
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
/* A console output stream also gets virtual-terminal processing, so that the escape sequences
 * of colors and cursor movement work rather than print. */
GM_API int64_t gm_term_size(int32_t fd) {
    HANDLE h = GetStdHandle(fd == 0 ? STD_INPUT_HANDLE : fd == 2 ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD mode;
    if (h == NULL || h == INVALID_HANDLE_VALUE || !GetConsoleMode(h, &mode)) return -1;
    if (fd != 0 && !(mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING)) SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(fd == 0 ? GetStdHandle(STD_OUTPUT_HANDLE) : h, &info)) return 0;
    int64_t cols = info.srWindow.Right - info.srWindow.Left + 1, rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    return cols < 1 || rows < 1 ? 0 : cols << 32 | rows;
}
#endif

#ifndef GM_WASI
GM_API int gm_run_main_fibers(int (*f)(gm_node *), gm_node *cx) { return gm_run_main(f, cx); }
#endif

#endif /* GM_FREESTANDING */

/* ---- handler contexts and non-local exits ---------------------------------------------- */

GM_API gm_node *gm_find_outer(gm_node *cx, uint32_t eff) {
    for (; cx; cx = cx->next) {
        if (cx->eff == eff) return cx;
    }
    return NULL;
}

/* Whether `target` is the function lexically containing the code of frame `fr`. */
static bool gm_lexically_same(gm_frame *fr, gm_frame *target) {
    for (;;) {
        if (fr == target) return true;
        if (!fr->clause_lit || !fr->up) return false;
        fr = fr->up;
    }
}

GM_API bool gm_errdefer_runs(gm_frame *fr) {
    switch (gm_unw.kind) {
    case GM_RETURN: return gm_lexically_same(fr, gm_unw.frame) ? gm_unw.is_err : true;
    case GM_BREAK: case GM_CONTINUE: return !gm_lexically_same(fr, gm_unw.frame);
    case GM_EXIT: case GM_CANCEL: return true;
    default: return false;
    }
}

/* ---- context switching ------------------------------------------------------------------
 *
 * gm_rt_switch(&save, to, arg) saves the callee-saved registers on the current stack, stores
 * the stack pointer in `save`, loads `to` as the stack pointer, restores the registers saved
 * there and returns into that context. A new fiber's stack is prepared so that the switch
 * "returns" into gm_rt_fiber_tramp, which calls gm_fiber_entry(fiber).
 * gm_ctx_init(top, len, fiber) prepares that context on the `len` bytes of stack that end
 * at `top`.
 */

static void gm_fiber_entry(gm_fiber *fb);

#if defined(GM_WASI)
/* WebAssembly cannot switch stacks: its call stack is out of the program's reach. The
 * compiler therefore runs Binaryen's Asyncify transformation over a WASI module that
 * switches (one that calls the asyncify.* imports below), which makes every function that
 * may be on the stack during a switch able to save its state and return ("unwind"), and
 * to be called again and resume from that state ("rewind").
 *
 * A context is the C (shadow) stack of the program or of a fiber, which stays where it is
 * in linear memory, plus the state Asyncify saves for its frames. gm_wasi_drive, at the
 * bottom of the real call stack, runs one context at a time. gm_rt_switch saves the
 * shadow stack pointer and starts an unwind, which returns through every frame of the
 * running context to gm_wasi_drive. That then rewinds the context switched to by calling
 * the function at its base again (the program's entry, or gm_fiber_entry), which returns
 * into the gm_rt_switch call that suspended it; a new fiber's context is simply started.
 *
 * The saved state of a context goes onto its own stack, below the frames: the memory
 * between the bottom of the stack and the stack pointer is unused while it is suspended.
 * Functions that start or stop an unwind or a rewind are not transformed, so gm_rt_switch
 * and gm_wasi_drive must not be inlined into other code, nor other code into them. */
__attribute__((import_module("asyncify"), import_name("start_unwind"))) void gm_asyncify_start_unwind(void *data);
__attribute__((import_module("asyncify"), import_name("stop_unwind"))) void gm_asyncify_stop_unwind(void);
__attribute__((import_module("asyncify"), import_name("start_rewind"))) void gm_asyncify_start_rewind(void *data);
__attribute__((import_module("asyncify"), import_name("stop_rewind"))) void gm_asyncify_stop_rewind(void);
/* The bounds of the module's own stack, from the linker. */
extern char __stack_low, __stack_high;

typedef struct {
    uintptr_t cur, end;   /* Asyncify's data: where its saved state goes; must come first */
    uintptr_t sp;         /* the shadow stack pointer while it is suspended or before it starts */
    uintptr_t low;        /* the bottom of its stack */
    gm_fiber *fb;         /* the fiber it runs (NULL: the program's entry) */
    int suspended;        /* unwound; it is continued by rewinding */
} gm_wasi_ctx;

static gm_wasi_ctx gm_wasi_main_ctx;
static gm_wasi_ctx *gm_wasi_running, *gm_wasi_next;
static void *gm_wasi_arg;
static int gm_wasi_rewinding;

__attribute__((noinline)) static uintptr_t gm_wasi_get_sp(void) {
    uintptr_t sp;
    __asm__ volatile("global.get __stack_pointer\n\tlocal.set %0" : "=r"(sp));
    return sp;
}

__attribute__((noinline)) static void gm_wasi_set_sp(uintptr_t sp) {
    __asm__ volatile("local.get %0\n\tglobal.set __stack_pointer" : : "r"(sp));
}

/* Called through pointers, so that the C compiler cannot inline them into gm_wasi_drive. */
static void (*volatile gm_wasi_fiber_entry)(gm_fiber *) = gm_fiber_entry;
static int (*volatile gm_wasi_entry)(gm_node *);

__attribute__((noinline)) static void *gm_rt_switch(void **save, void *to, void *arg) {
    if (gm_wasi_rewinding) {
        /* The rewind of the context that called this has arrived back here. */
        gm_wasi_rewinding = 0;
        gm_asyncify_stop_rewind();
        return gm_wasi_arg;
    }
    gm_wasi_ctx *me = gm_wasi_running;
    *save = me;
    me->sp = gm_wasi_get_sp();
    me->cur = (me->low + 15) & ~(uintptr_t)15;
    /* Room for Asyncify's state; it checks the end only when the unwind is over, so the
     * driver checks it with the real end itself (see gm_wasi_drive). */
    me->end = UINTPTR_MAX & ~(uintptr_t)15;
    me->suspended = 1;
    gm_wasi_next = (gm_wasi_ctx *)to;
    gm_wasi_arg = arg;
    gm_asyncify_start_unwind(me);
    return NULL;
}

__attribute__((noinline)) static int gm_wasi_drive(int (*f)(gm_node *), gm_node *cx) {
    uintptr_t base = gm_wasi_get_sp();
    gm_wasi_entry = f;
    gm_wasi_main_ctx.low = (uintptr_t)&__stack_low;
    gm_wasi_main_ctx.sp = base;
    gm_wasi_ctx *c = &gm_wasi_main_ctx;
    for (;;) {
        gm_wasi_running = c;
        gm_wasi_set_sp(c->sp);
        if (c->suspended) {
            c->suspended = 0;
            gm_wasi_rewinding = 1;
            gm_asyncify_start_rewind(c);
        }
        int status = 0;
        if (c->fb == NULL) status = gm_wasi_entry(cx);
        else gm_wasi_fiber_entry(c->fb);
        gm_wasi_set_sp(base);
        if (gm_wasi_next == NULL) {   /* the entry returned */
            gm_wasi_running = NULL;
            return status;
        }
        /* The saved state must have stayed below the frames it describes. */
        if (c->cur > c->sp) {
            gm_asyncify_stop_unwind();
            gm_stack_overflow();
        }
        gm_asyncify_stop_unwind();
        c = gm_wasi_next;
        gm_wasi_next = NULL;
    }
}

/* An export called while the program runs (from foreign code) is under the driver already. */
GM_API void gm_run_export_fibers(int (*f)(gm_node *)) {
    if (gm_wasi_running != NULL) (void)f(NULL);
    else (void)gm_wasi_drive(f, NULL);
}

/* A fiber's context sits at the top of its stack, and its frames start below it. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    gm_wasi_ctx *c = (gm_wasi_ctx *)((top - sizeof(gm_wasi_ctx)) & ~(uintptr_t)15);
    memset(c, 0, sizeof *c);
    c->low = top - len;
    c->sp = (uintptr_t)c;
    c->fb = fb;
    return c;
}
#elif defined(__x86_64__) && defined(_WIN32)
/* The Win64 convention: arguments in rcx, rdx, r8; callee-saved are rbx, rbp, rdi, rsi,
 * r12-r15 and xmm6-xmm15. A context also holds the stack bounds in the thread information
 * block (StackBase, StackLimit, DeallocationStack at gs:0x08, 0x10, 0x1478), which the
 * system consults when it dispatches an exception: they describe the running stack. The
 * saved context is 192 bytes (xmm6-15 at 0, the three bounds at 160) below the eight
 * saved registers and the return address. */
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    pushq %rbp\n"
    "    pushq %rbx\n"
    "    pushq %rdi\n"
    "    pushq %rsi\n"
    "    pushq %r12\n"
    "    pushq %r13\n"
    "    pushq %r14\n"
    "    pushq %r15\n"
    "    subq $192, %rsp\n"
    "    movups %xmm6, 0(%rsp)\n"
    "    movups %xmm7, 16(%rsp)\n"
    "    movups %xmm8, 32(%rsp)\n"
    "    movups %xmm9, 48(%rsp)\n"
    "    movups %xmm10, 64(%rsp)\n"
    "    movups %xmm11, 80(%rsp)\n"
    "    movups %xmm12, 96(%rsp)\n"
    "    movups %xmm13, 112(%rsp)\n"
    "    movups %xmm14, 128(%rsp)\n"
    "    movups %xmm15, 144(%rsp)\n"
    "    movq %gs:0x08, %r10\n"
    "    movq %r10, 160(%rsp)\n"
    "    movq %gs:0x10, %r10\n"
    "    movq %r10, 168(%rsp)\n"
    "    movq %gs:0x1478, %r10\n"
    "    movq %r10, 176(%rsp)\n"
    "    movq %rsp, (%rcx)\n"
    "    movq %rdx, %rsp\n"
    "    movq 160(%rsp), %r10\n"
    "    movq %r10, %gs:0x08\n"
    "    movq 168(%rsp), %r10\n"
    "    movq %r10, %gs:0x10\n"
    "    movq 176(%rsp), %r10\n"
    "    movq %r10, %gs:0x1478\n"
    "    movups 0(%rsp), %xmm6\n"
    "    movups 16(%rsp), %xmm7\n"
    "    movups 32(%rsp), %xmm8\n"
    "    movups 48(%rsp), %xmm9\n"
    "    movups 64(%rsp), %xmm10\n"
    "    movups 80(%rsp), %xmm11\n"
    "    movups 96(%rsp), %xmm12\n"
    "    movups 112(%rsp), %xmm13\n"
    "    movups 128(%rsp), %xmm14\n"
    "    movups 144(%rsp), %xmm15\n"
    "    addq $192, %rsp\n"
    "    popq %r15\n"
    "    popq %r14\n"
    "    popq %r13\n"
    "    popq %r12\n"
    "    popq %rsi\n"
    "    popq %rdi\n"
    "    popq %rbx\n"
    "    popq %rbp\n"
    "    movq %r8, %rax\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    movq %r12, %rcx\n"
    "    subq $32, %rsp\n"
    "    callq *%r13\n"
    "    ud2\n");

/* The initial context of a fiber whose stack ends at `top` (16-byte aligned) and spans
 * `len` bytes. After the switch "returns" into the trampoline, rsp is 16 bytes below top. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    void **sp = (void **)(top - 280);
    memset(sp, 0, 264);
    sp[20] = (void *)top;                 /* StackBase */
    sp[21] = (void *)(top - len);         /* StackLimit */
    sp[22] = (void *)(top - len);         /* DeallocationStack */
    sp[24 + 2] = (void *)gm_fiber_entry;  /* r13 */
    sp[24 + 3] = fb;                      /* r12 */
    sp[24 + 8] = (void *)gm_rt_fiber_tramp;
    return sp;
}
#elif defined(__x86_64__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    pushq %rbp\n"
    "    pushq %rbx\n"
    "    pushq %r12\n"
    "    pushq %r13\n"
    "    pushq %r14\n"
    "    pushq %r15\n"
    "    movq %rsp, (%rdi)\n"
    "    movq %rsi, %rsp\n"
    "    popq %r15\n"
    "    popq %r14\n"
    "    popq %r13\n"
    "    popq %r12\n"
    "    popq %rbx\n"
    "    popq %rbp\n"
    "    movq %rdx, %rax\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    movq %r12, %rdi\n"
    "    callq *%r13\n"
    "    ud2\n");

/* The initial context of a fiber whose stack ends at `top` (16-byte aligned). */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 72);
    sp[0] = NULL;                       /* r15 */
    sp[1] = NULL;                       /* r14 */
    sp[2] = (void *)gm_fiber_entry;     /* r13 */
    sp[3] = fb;                         /* r12 */
    sp[4] = NULL;                       /* rbx */
    sp[5] = NULL;                       /* rbp */
    sp[6] = (void *)gm_rt_fiber_tramp;  /* return address */
    return sp;
}
#elif defined(__aarch64__) && defined(_WIN32)
/* AArch64 Windows: the AAPCS64 callee-saved registers as on other systems (x18 is the
 * platform register, which holds the thread information block and is left alone), and, as
 * on x86-64 Windows, the running stack's bounds in that block (StackBase, StackLimit,
 * DeallocationStack at x18 + 0x08, 0x10, 0x1478), which exception dispatch consults. The
 * saved context is 192 bytes: x19-x30 at 0, d8-d15 at 96, the three bounds at 160. */
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    sub sp, sp, #192\n"
    "    stp x19, x20, [sp, #0]\n"
    "    stp x21, x22, [sp, #16]\n"
    "    stp x23, x24, [sp, #32]\n"
    "    stp x25, x26, [sp, #48]\n"
    "    stp x27, x28, [sp, #64]\n"
    "    stp x29, x30, [sp, #80]\n"
    "    stp d8, d9, [sp, #96]\n"
    "    stp d10, d11, [sp, #112]\n"
    "    stp d12, d13, [sp, #128]\n"
    "    stp d14, d15, [sp, #144]\n"
    "    ldr x9, [x18, #0x08]\n"
    "    ldr x10, [x18, #0x10]\n"
    "    ldr x11, [x18, #0x1478]\n"
    "    stp x9, x10, [sp, #160]\n"
    "    str x11, [sp, #176]\n"
    "    mov x9, sp\n"
    "    str x9, [x0]\n"
    "    mov sp, x1\n"
    "    ldp x9, x10, [sp, #160]\n"
    "    ldr x11, [sp, #176]\n"
    "    str x9, [x18, #0x08]\n"
    "    str x10, [x18, #0x10]\n"
    "    str x11, [x18, #0x1478]\n"
    "    ldp x19, x20, [sp, #0]\n"
    "    ldp x21, x22, [sp, #16]\n"
    "    ldp x23, x24, [sp, #32]\n"
    "    ldp x25, x26, [sp, #48]\n"
    "    ldp x27, x28, [sp, #64]\n"
    "    ldp x29, x30, [sp, #80]\n"
    "    ldp d8, d9, [sp, #96]\n"
    "    ldp d10, d11, [sp, #112]\n"
    "    ldp d12, d13, [sp, #128]\n"
    "    ldp d14, d15, [sp, #144]\n"
    "    add sp, sp, #192\n"
    "    mov x0, x2\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    mov x0, x19\n"
    "    blr x20\n"
    "    brk #0\n");

static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    void **sp = (void **)(top - 192);
    memset(sp, 0, 192);
    sp[0] = fb;                         /* x19 */
    sp[1] = (void *)gm_fiber_entry;     /* x20 */
    sp[11] = (void *)gm_rt_fiber_tramp; /* x30 */
    sp[20] = (void *)top;               /* StackBase */
    sp[21] = (void *)(top - len);       /* StackLimit */
    sp[22] = (void *)(top - len);       /* DeallocationStack */
    return sp;
}
#elif defined(__aarch64__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    sub sp, sp, #160\n"
    "    stp x19, x20, [sp, #0]\n"
    "    stp x21, x22, [sp, #16]\n"
    "    stp x23, x24, [sp, #32]\n"
    "    stp x25, x26, [sp, #48]\n"
    "    stp x27, x28, [sp, #64]\n"
    "    stp x29, x30, [sp, #80]\n"
    "    stp d8, d9, [sp, #96]\n"
    "    stp d10, d11, [sp, #112]\n"
    "    stp d12, d13, [sp, #128]\n"
    "    stp d14, d15, [sp, #144]\n"
    "    mov x9, sp\n"
    "    str x9, [x0]\n"
    "    mov sp, x1\n"
    "    ldp x19, x20, [sp, #0]\n"
    "    ldp x21, x22, [sp, #16]\n"
    "    ldp x23, x24, [sp, #32]\n"
    "    ldp x25, x26, [sp, #48]\n"
    "    ldp x27, x28, [sp, #64]\n"
    "    ldp x29, x30, [sp, #80]\n"
    "    ldp d8, d9, [sp, #96]\n"
    "    ldp d10, d11, [sp, #112]\n"
    "    ldp d12, d13, [sp, #128]\n"
    "    ldp d14, d15, [sp, #144]\n"
    "    add sp, sp, #160\n"
    "    mov x0, x2\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    mov x0, x19\n"
    "    blr x20\n"
    "    brk #0\n");

static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 160);
    memset(sp, 0, 160);
    sp[0] = fb;                         /* x19 */
    sp[1] = (void *)gm_fiber_entry;     /* x20 */
    sp[11] = (void *)gm_rt_fiber_tramp; /* x30 */
    return sp;
}
#elif defined(__s390x__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
/* The saved context is 144 bytes: r6-r14 at 0, f8-f15 at 72. */
__asm__(
    ".text\n"
    ".align 8\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    aghi %r15, -144\n"
    "    stmg %r6, %r14, 0(%r15)\n"
    "    std %f8, 72(%r15)\n"
    "    std %f9, 80(%r15)\n"
    "    std %f10, 88(%r15)\n"
    "    std %f11, 96(%r15)\n"
    "    std %f12, 104(%r15)\n"
    "    std %f13, 112(%r15)\n"
    "    std %f14, 120(%r15)\n"
    "    std %f15, 128(%r15)\n"
    "    stg %r15, 0(%r2)\n"
    "    lgr %r15, %r3\n"
    "    lmg %r6, %r14, 0(%r15)\n"
    "    ld %f8, 72(%r15)\n"
    "    ld %f9, 80(%r15)\n"
    "    ld %f10, 88(%r15)\n"
    "    ld %f11, 96(%r15)\n"
    "    ld %f12, 104(%r15)\n"
    "    ld %f13, 112(%r15)\n"
    "    ld %f14, 120(%r15)\n"
    "    ld %f15, 128(%r15)\n"
    "    aghi %r15, 144\n"
    "    lgr %r2, %r4\n"
    "    br %r14\n"
    ".align 8\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    lgr %r2, %r6\n"
    "    basr %r14, %r7\n"
    "    .short 0\n");

/* The initial context of a fiber whose stack ends at `top`: the 144 saved bytes, and above
 * them the 160-byte register save area the entry function's frame sits on. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 144 - 160);
    memset(sp, 0, 144);
    sp[0] = fb;                         /* r6 */
    sp[1] = (void *)gm_fiber_entry;     /* r7 */
    sp[8] = (void *)gm_rt_fiber_tramp;  /* r14 */
    return sp;
}
#elif defined(__arm__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
/* 32-bit Arm, in instructions that A32, Thumb-2 and Thumb-1 (Cortex-M0) all have. The saved
 * context is 40 bytes: r3 (padding), r8-r11, r4-r7 and lr. With floating-point registers
 * d8-d15 are above it, which the callee saves whichever way floats are passed. */
#ifdef __thumb__
#define GM_ARM_FUNC(name) ".thumb\n.p2align 2\n" GM_ASM_GLOBL name "\n.type " name ", %function\n.thumb_func\n" name ":\n"
#else
#define GM_ARM_FUNC(name) ".arm\n.p2align 2\n" GM_ASM_GLOBL name "\n.type " name ", %function\n" name ":\n"
#endif
#ifdef __ARM_FP
#define GM_ARM_FP_BYTES 64
#define GM_ARM_FP(i) "    " i " {d8-d15}\n"
#else
#define GM_ARM_FP_BYTES 0
#define GM_ARM_FP(i)
#endif
__asm__(
    ".syntax unified\n"
    ".text\n"
    GM_ARM_FUNC(GM_SYM("gm_rt_switch"))
    GM_ARM_FP("vpush")
    "    push {r4-r7, lr}\n"
    "    mov r4, r8\n"
    "    mov r5, r9\n"
    "    mov r6, r10\n"
    "    mov r7, r11\n"
    "    push {r3-r7}\n"
    "    mov r3, sp\n"
    "    str r3, [r0]\n"
    "    mov sp, r1\n"
    "    pop {r3-r7}\n"
    "    mov r8, r4\n"
    "    mov r9, r5\n"
    "    mov r10, r6\n"
    "    mov r11, r7\n"
    "    pop {r4-r7}\n"
    "    pop {r3}\n"
    "    mov lr, r3\n"
    GM_ARM_FP("vpop")
    "    mov r0, r2\n"
    "    bx lr\n"
    GM_ARM_FUNC(GM_SYM("gm_rt_fiber_tramp"))
    "    mov r0, r4\n"
    "    blx r5\n"
    "    udf #0\n");

/* The initial context of a fiber whose stack ends at `top`. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 40 - GM_ARM_FP_BYTES);
    memset(sp, 0, 40 + GM_ARM_FP_BYTES);
    sp[5] = fb;                         /* r4 */
    sp[6] = (void *)gm_fiber_entry;     /* r5 */
    sp[9] = (void *)gm_rt_fiber_tramp;  /* lr */
    return sp;
}
#elif defined(__riscv) && !defined(__riscv_32e) && !defined(__riscv_64e)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
/* RISC-V, 32-bit and 64-bit: ra and s0-s11 in the first 16 words of the saved context, and
 * above them fs0-fs11 as wide as the calling convention passes them. (Under the
 * soft-float conventions no floating-point register keeps its value over a call.) */
#if __riscv_xlen == 64
#define GM_RV_L "ld"
#define GM_RV_S "sd"
#define GM_RV_X(i) "8*" #i
#define GM_RV_WORDS 128
#else
#define GM_RV_L "lw"
#define GM_RV_S "sw"
#define GM_RV_X(i) "4*" #i
#define GM_RV_WORDS 64
#endif
#if defined(__riscv_float_abi_double)
#define GM_RV_FP_BYTES 96
#define GM_RV_FP(op, i) "    f" op "d fs" #i ", " GM_RV_STR(GM_RV_WORDS) "+8*" #i "(sp)\n"
#elif defined(__riscv_float_abi_single)
#define GM_RV_FP_BYTES 48
#define GM_RV_FP(op, i) "    f" op "w fs" #i ", " GM_RV_STR(GM_RV_WORDS) "+4*" #i "(sp)\n"
#else
#define GM_RV_FP_BYTES 0
#define GM_RV_FP(op, i)
#endif
#define GM_RV_STR_(x) #x
#define GM_RV_STR(x) GM_RV_STR_(x)
#define GM_RV_ALL(x, f) \
    "    " x " ra, " GM_RV_X(0) "(sp)\n" \
    "    " x " s0, " GM_RV_X(1) "(sp)\n" \
    "    " x " s1, " GM_RV_X(2) "(sp)\n" \
    "    " x " s2, " GM_RV_X(3) "(sp)\n" \
    "    " x " s3, " GM_RV_X(4) "(sp)\n" \
    "    " x " s4, " GM_RV_X(5) "(sp)\n" \
    "    " x " s5, " GM_RV_X(6) "(sp)\n" \
    "    " x " s6, " GM_RV_X(7) "(sp)\n" \
    "    " x " s7, " GM_RV_X(8) "(sp)\n" \
    "    " x " s8, " GM_RV_X(9) "(sp)\n" \
    "    " x " s9, " GM_RV_X(10) "(sp)\n" \
    "    " x " s10, " GM_RV_X(11) "(sp)\n" \
    "    " x " s11, " GM_RV_X(12) "(sp)\n" \
    GM_RV_FP(f, 0) GM_RV_FP(f, 1) GM_RV_FP(f, 2) GM_RV_FP(f, 3) GM_RV_FP(f, 4) GM_RV_FP(f, 5) \
    GM_RV_FP(f, 6) GM_RV_FP(f, 7) GM_RV_FP(f, 8) GM_RV_FP(f, 9) GM_RV_FP(f, 10) GM_RV_FP(f, 11)
#define GM_RV_BYTES (GM_RV_WORDS + GM_RV_FP_BYTES)
__asm__(
    ".text\n"
    ".p2align 2\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    addi sp, sp, -(" GM_RV_STR(GM_RV_WORDS) "+" GM_RV_STR(GM_RV_FP_BYTES) ")\n"
    GM_RV_ALL(GM_RV_S, "s")
    "    " GM_RV_S " sp, 0(a0)\n"
    "    mv sp, a1\n"
    GM_RV_ALL(GM_RV_L, "l")
    "    addi sp, sp, " GM_RV_STR(GM_RV_WORDS) "+" GM_RV_STR(GM_RV_FP_BYTES) "\n"
    "    mv a0, a2\n"
    "    ret\n"
    ".p2align 2\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    mv a0, s0\n"
    "    jalr s1\n"
    "    ebreak\n");

/* The initial context of a fiber whose stack ends at `top` (16-byte aligned). */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - GM_RV_BYTES);
    memset(sp, 0, GM_RV_BYTES);
    sp[0] = (void *)gm_rt_fiber_tramp;  /* ra */
    sp[1] = fb;                         /* s0 */
    sp[2] = (void *)gm_fiber_entry;     /* s1 */
    return sp;
}
#else
static void *gm_rt_switch(void **save, void *to, void *arg) {
    (void)save; (void)to; (void)arg;
    gm_trap("fibers are not supported on this architecture", NULL, 0, 0);
}
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)top; (void)len; (void)fb;
    return NULL;
}
#endif

/* ---- fibers ---------------------------------------------------------------------------- */

static GM_TLS gm_fiber *gm_fiber_pool;
#ifdef GM_FREESTANDING
#ifndef GM_MAX_FIBERS
#define GM_MAX_FIBERS 32
#endif
static gm_fiber gm_fiber_slab[GM_MAX_FIBERS];
static size_t gm_fiber_slab_used;
#endif

#ifdef GM_SAFE
#ifdef GM_FREESTANDING
static gm_fiber *gm_fiber_at(uintptr_t id) {
    return id - 1 < gm_fiber_slab_used ? &gm_fiber_slab[id - 1] : NULL;
}

GM_API bool gm_safe_unlent(gm_cap *c, uintptr_t a, size_t len) {
    if (a < c->lo || a - c->lo > c->orig_size || len > c->orig_size - (a - c->lo)) return false;
    for (size_t i = 0; i < gm_fiber_slab_used; i++) {
        gm_fiber *fb = &gm_fiber_slab[i];
        if (fb->safe_lent != 0 && gm_safe_live(fb->safe_lent) == c && a < (uintptr_t)fb->safe_stack + fb->safe_stack_len &&
            (uintptr_t)fb->safe_stack < a + len) return false;
    }
    return true;
}

/* Without a heap, a fiber runs on the memory that the program gave it, which the program
 * must leave alone until the fiber's `with` has ended. */
static uint8_t *gm_fiber_lend(gm_fiber *fb, gm_sptr stack, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(stack, len, file, line, col);
    fb->safe_lent = stack.cap;
    fb->safe_stack = (uint8_t *)stack.ptr;
    fb->safe_stack_len = len;
    c->gen_flags |= GM_CAP_LENT;
    c->r_size = c->w_size = 0;
    return fb->safe_stack;
}

static void gm_fiber_unlend(gm_fiber *fb) {
    uint64_t h = fb->safe_lent;
    fb->safe_lent = 0;
    gm_cap *c = gm_safe_live(h);
    if (c == NULL) return;
    if (c->aux != NULL) gm_safe_clear_aux(c->aux, (size_t)((uintptr_t)fb->safe_stack - c->lo), fb->safe_stack_len);
    for (size_t i = 0; i < gm_fiber_slab_used; i++) {
        if (gm_fiber_slab[i].safe_lent == h) return;
    }
    c->gen_flags &= ~(uint64_t)GM_CAP_LENT;
    c->r_size = c->w_size = c->orig_size;
}
#else
/* The records of all fibers by number, and those that no thread keeps (guarded by
 * gm_rt_lock). They are never freed: a continuation may outlive its fiber's thread. */
#define GM_FIBER_CHUNK_BITS 10
static gm_fiber **gm_fiber_chunks[4096];
static size_t gm_fiber_count;
static gm_fiber *gm_fiber_spare;

static gm_fiber *gm_fiber_at(uintptr_t id) {
    if (id - 1 >= __atomic_load_n(&gm_fiber_count, __ATOMIC_ACQUIRE)) return NULL;
    return gm_fiber_chunks[(id - 1) >> GM_FIBER_CHUNK_BITS][(id - 1) & ((1u << GM_FIBER_CHUNK_BITS) - 1)];
}

static gm_fiber *gm_fiber_record(void) {
    gm_rt_acquire();
    gm_fiber *fb = gm_fiber_spare;
    if (fb != NULL) {
        gm_fiber_spare = fb->pool_next;
        gm_rt_release();
        return fb;
    }
    size_t i = gm_fiber_count, chunk = i >> GM_FIBER_CHUNK_BITS;
    if (chunk < sizeof gm_fiber_chunks / sizeof gm_fiber_chunks[0]) {
        if (gm_fiber_chunks[chunk] == NULL) gm_fiber_chunks[chunk] = (gm_fiber **)calloc((size_t)1 << GM_FIBER_CHUNK_BITS, sizeof(gm_fiber *));
        if (gm_fiber_chunks[chunk] != NULL) fb = (gm_fiber *)calloc(1, sizeof *fb);
    }
    if (fb != NULL) {
        fb->safe_id = i + 1;
        gm_fiber_chunks[chunk][i & ((1u << GM_FIBER_CHUNK_BITS) - 1)] = fb;
        __atomic_store_n(&gm_fiber_count, i + 1, __ATOMIC_RELEASE);
    }
    gm_rt_release();
    return fb;
}

/* What the checks of a Safe build add to the frames on a fiber's stack, about. */
#define GM_SAFE_STACK_EXTRA 8192

/* A fiber runs on memory of its own, as large as what the program gave it: return addresses
 * must not be in memory that the program can write, or free. The record keeps it for the
 * next fiber. */
static uint8_t *gm_fiber_own_stack(gm_fiber *fb, size_t *len) {
    size_t need = *len < SIZE_MAX - GM_SAFE_STACK_EXTRA ? *len + GM_SAFE_STACK_EXTRA : *len;
    if (fb->safe_stack_len < need) {
        free(fb->safe_stack);
        fb->safe_stack = (uint8_t *)malloc(need);
        fb->safe_stack_len = fb->safe_stack != NULL ? need : 0;
    }
    *len = need;
    return fb->safe_stack;
}
#endif
#endif

#ifndef GM_FREESTANDING
/* Frees the records the calling thread keeps for its next fibers, as it ends. */
static void gm_fiber_pool_free(void) {
    while (gm_fiber_pool != NULL) {
        gm_fiber *fb = gm_fiber_pool;
        gm_fiber_pool = fb->pool_next;
#ifdef GM_SAFE
        free(fb->safe_stack);
        fb->safe_stack = NULL;
        fb->safe_stack_len = 0;
        gm_rt_acquire();
        fb->pool_next = gm_fiber_spare;
        gm_fiber_spare = fb;
        gm_rt_release();
#else
        free(fb);
#endif
    }
}
#endif

GM_API _Noreturn void gm_stack_overflow(void) {
    gm_overflowing = 1;
    const char *msg = gm_cur_fiber ? "stack overflow on a fiber stack" : "stack overflow";
    /* In Debug builds, the call that overflowed is the last one the caller recorded. */
    gm_bt *b = gm_bt_top;
    if (b != NULL && b->file != NULL) gm_trap(msg, b->file, b->line, b->col);
    gm_trap(msg, NULL, 0, 0);
}

GM_API _Noreturn void gm_frame_overflow(const char *name, uint64_t bytes) {
    char m[256];
    snprintf(m, sizeof m, "stack overflow: `%s` needs a frame of %llu bytes", name, (unsigned long long)bytes);
    gm_bt *b = gm_bt_top;
    if (b != NULL && b->file != NULL) gm_trap(m, b->file, b->line, b->col);
    gm_trap(m, NULL, 0, 0);
}

/* The space kept below a thread's limit for reporting the overflow. */
#define GM_THREAD_STACK_RESERVE ((size_t)256 << 10)

#if defined(_WIN32) && !defined(GM_NO_FRAME_PROBES)
/* A fault just below a thread's stack limit, an access violation with the stack pointer
 * below the running stack's limit, or the system's own stack overflow exception is the
 * trap this is for; any other exception gets the default action. */
static LONG CALLBACK gm_veh(PEXCEPTION_POINTERS ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW) gm_stack_overflow();
#ifdef GM_SAFE_C_HEAP
    /* (The heap's own memory may be just below a stack.) */
    if (gm_heap_probe == GM_HEAP_ASKS_VALID) return EXCEPTION_CONTINUE_SEARCH;
    if (gm_heap_probe == GM_HEAP_ASKS_SIZE && code == EXCEPTION_ACCESS_VIOLATION) {
        gm_heap_probe = GM_HEAP_FAILED;
        *ep->ContextRecord = *gm_heap_back;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
#endif
    if (code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2) {
        uintptr_t a = (uintptr_t)ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t limit = gm_thread_stack_limit;
#if defined(__aarch64__) || defined(_M_ARM64)
        uintptr_t sp = (uintptr_t)ep->ContextRecord->Sp;
#else
        uintptr_t sp = (uintptr_t)ep->ContextRecord->Rsp;
#endif
        if (limit != 0 && a < limit && a + GM_THREAD_STACK_RESERVE + ((uintptr_t)1 << 20) >= limit)
            gm_stack_overflow();
        if (gm_stack_limit != 0 && sp < gm_stack_limit) gm_stack_overflow();
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static INIT_ONCE gm_veh_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK gm_veh_install(PINIT_ONCE o, PVOID p, PVOID *c) {
    (void)o; (void)p; (void)c;
    AddVectoredExceptionHandler(1, gm_veh);
    return TRUE;
}

/* Keeps room on the calling thread's stack for gm_veh to report an overflow, and installs
 * the handler once per process. */
static void gm_overflow_handler(void) {
    ULONG guarantee = 64 << 10;
    SetThreadStackGuarantee(&guarantee);
    InitOnceExecuteOnce(&gm_veh_once, gm_veh_install, NULL, NULL);
}
#elif !defined(GM_NO_FRAME_PROBES)
#if defined(__APPLE__)
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
/* The stack pointer of the interrupted code, or 0 where it is not known. */
static uintptr_t gm_fault_sp(void *uc) {
    ucontext_t *u = uc;
#if defined(__linux__) && defined(__x86_64__)
    return (uintptr_t)u->uc_mcontext.gregs[REG_RSP];
#elif defined(__linux__) && defined(__aarch64__)
    return (uintptr_t)u->uc_mcontext.sp;
#elif defined(__linux__) && defined(__s390x__)
    return (uintptr_t)u->uc_mcontext.gregs[15];
#elif defined(__linux__) && defined(__arm__)
    return (uintptr_t)u->uc_mcontext.arm_sp;
#elif defined(__linux__) && defined(__riscv)
    return (uintptr_t)u->uc_mcontext.__gregs[2];
#elif defined(__APPLE__) && defined(__x86_64__)
    return (uintptr_t)u->uc_mcontext->__ss.__rsp;
#elif defined(__APPLE__) && defined(__aarch64__)
    return (uintptr_t)u->uc_mcontext->__ss.__sp;
#else
    (void)u;
    return 0;
#endif
}

/* A fault just below a thread's stack limit is an overflow that a function's prologue
 * hit before its stack check ran (compilers probe each page of a large frame), and so is
 * any fault while the stack pointer is below the limit (a frame so large that it skipped
 * the guard pages, with the check inlined after the frame was allocated): report it as
 * the trap it is. Any other fault gets the default action. */
static void gm_segv(int sig, siginfo_t *si, void *uc) {
    uintptr_t a = (uintptr_t)si->si_addr;
    uintptr_t limit = gm_thread_stack_limit;
    uintptr_t sp = gm_fault_sp(uc);
    if (limit != 0 && a < limit && a + GM_THREAD_STACK_RESERVE + ((uintptr_t)1 << 20) >= limit)
        gm_stack_overflow();
    /* The running stack may be a fiber's, whose limit is its own. */
    if (gm_stack_limit != 0 && sp != 0 && sp < gm_stack_limit) gm_stack_overflow();
    signal(sig, SIG_DFL);
}

static void gm_overflow_install(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = gm_segv;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
}

/* The calling thread's alternate stack, released when the thread ends. */
static pthread_key_t gm_altstack_key;
static bool gm_altstack_keyed;

static void gm_altstack_free(void *sp) {
    stack_t ss;
    memset(&ss, 0, sizeof ss);
    ss.ss_flags = SS_DISABLE;
    sigaltstack(&ss, NULL);
    free(sp);
}

static void gm_altstack_init(void) {
    gm_overflow_install();
    gm_altstack_keyed = pthread_key_create(&gm_altstack_key, gm_altstack_free) == 0;
}

/* Gives the calling thread a stack for gm_segv, and installs it once per process. */
static void gm_overflow_handler(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, gm_altstack_init);
    if (!gm_altstack_keyed || pthread_getspecific(gm_altstack_key) != NULL) return;
    size_t size = (size_t)64 << 10;
    stack_t ss;
    ss.ss_sp = malloc(size);
    ss.ss_size = size;
    ss.ss_flags = 0;
    if (ss.ss_sp == NULL) return;
    if (sigaltstack(&ss, NULL) != 0) {
        free(ss.ss_sp);
    } else if (pthread_setspecific(gm_altstack_key, ss.ss_sp) != 0) {
        gm_altstack_free(ss.ss_sp);
    }
}
#endif

GM_API void gm_thread_stack(void) {
    uintptr_t low = 0;
    size_t size = 0;
#if defined(GM_FREESTANDING)
    /* The program's stack is its own; no limit is known. */
#elif defined(GM_WASI)
    /* The module's stack, as the linker laid it out (first in memory, so that running off its
     * end is an out-of-bounds access). It may start at address 0. */
    low = (uintptr_t)&__stack_low;
    size = (size_t)(&__stack_high - &__stack_low);
    gm_thread_stack_limit = size > 2 * GM_THREAD_STACK_RESERVE ? low + GM_THREAD_STACK_RESERVE : 0;
    gm_stack_limit = gm_thread_stack_limit;
    return;
#elif defined(__APPLE__)
    pthread_t me = pthread_self();
    size = pthread_get_stacksize_np(me);
    low = (uintptr_t)pthread_get_stackaddr_np(me) - size;
#elif defined(_WIN32)
    ULONG_PTR lo, hi;
    GetCurrentThreadStackLimits(&lo, &hi);
    low = (uintptr_t)lo;
    size = (size_t)(hi - lo);
#elif defined(__linux__)
    pthread_attr_t a;
    void *addr;
    if (pthread_getattr_np(pthread_self(), &a) == 0) {
        if (pthread_attr_getstack(&a, &addr, &size) == 0) low = (uintptr_t)addr;
        pthread_attr_destroy(&a);
    }
#endif
    /* Without a known stack (other systems), nothing is checked. */
    gm_thread_stack_limit = low != 0 && size > 2 * GM_THREAD_STACK_RESERVE ? low + GM_THREAD_STACK_RESERVE : 0;
    gm_stack_limit = gm_thread_stack_limit;
#ifndef GM_NO_FRAME_PROBES
    if (gm_thread_stack_limit != 0) gm_overflow_handler();
#endif
}

/* AddressSanitizer keeps the bounds of the running stack: each switch between a fiber and
 * the code that runs it must tell it of the stack that runs next, and the code that runs
 * after the switch must confirm it, or it takes frames on the other stack for overflows of
 * this one and reports errors that are not there. `fake` keeps the fake stack (of frames
 * moved off the real one, for use-after-return checks) of the code that switches away
 * while it does not run. A fiber learns the bounds of the stack it returns to from the
 * switch that started or resumed it. */
#ifdef GM_ASAN
void __sanitizer_start_switch_fiber(void **fake_stack_save, const void *bottom, size_t size);
void __sanitizer_finish_switch_fiber(void *fake_stack_save, const void **bottom_old, size_t *size_old);
#endif

/* Before switching from the code that runs `fb` to `fb`. */
static inline void gm_asan_to_fiber(gm_fiber *fb, void **fake) {
#ifdef GM_ASAN
    __sanitizer_start_switch_fiber(fake, fb->stack_lo, fb->stack_len);
#else
    (void)fb, (void)fake;
#endif
}

/* After switching back from a fiber. */
static inline void gm_asan_from_fiber(void *fake) {
#ifdef GM_ASAN
    __sanitizer_finish_switch_fiber(fake, NULL, NULL);
#else
    (void)fake;
#endif
}

/* Before `fb` switches back to the code that ran it; `fake` is NULL if it never runs again. */
static inline void gm_asan_leave_fiber(gm_fiber *fb, void **fake) {
#ifdef GM_ASAN
    __sanitizer_start_switch_fiber(fake, fb->from_lo, fb->from_len);
#else
    (void)fb, (void)fake;
#endif
}

/* After `fb` starts or is resumed; `fake` is NULL when it starts. */
static inline void gm_asan_enter_fiber(gm_fiber *fb, void *fake) {
#ifdef GM_ASAN
    __sanitizer_finish_switch_fiber(fake, &fb->from_lo, &fb->from_len);
#else
    (void)fb, (void)fake;
#endif
}

/* Makes `fb` (NULL: the thread's own stack) the running stack. */
static void gm_set_cur_fiber(gm_fiber *fb) {
    gm_cur_fiber = fb;
    gm_stack_limit = fb ? fb->limit : gm_thread_stack_limit;
}

static void gm_fiber_entry(gm_fiber *fb) {
    gm_asan_enter_fiber(fb, NULL);
    fb->start(fb);
    gm_fiber_finish(fb);
}

#ifdef GM_SAFE
GM_API gm_fiber *gm_fiber_new(gm_with *w, gm_sptr stack_sptr, size_t len, void (*start)(gm_fiber *), size_t arg_size,
                              const char *file, uint32_t line, uint32_t col) {
    if (gm_checks && len < GM_MIN_STACK) {
        char msg[128];
        snprintf(msg, sizeof msg, "a fiber stack needs at least %d bytes (`@min_stack`), but this one has %llu",
                 GM_MIN_STACK, (unsigned long long)len);
        gm_trap(msg, file, line, col);
    }
    (void)gm_safe_check_w(stack_sptr, len, file, line, col);
#else
GM_API gm_fiber *gm_fiber_new(gm_with *w, uint8_t *stack, size_t len, void (*start)(gm_fiber *), size_t arg_size,
                              const char *file, uint32_t line, uint32_t col) {
    if (gm_checks && len < GM_MIN_STACK) {
        char msg[128];
        snprintf(msg, sizeof msg, "a fiber stack needs at least %d bytes (`@min_stack`), but this one has %llu",
                 GM_MIN_STACK, (unsigned long long)len);
        gm_trap(msg, file, line, col);
    }
#endif
    gm_fiber *fb = gm_fiber_pool;
    if (fb != NULL) {
        gm_fiber_pool = fb->pool_next;
    } else {
#ifdef GM_FREESTANDING
        /* The fibers' records come from a static slab; their stacks are the program's. */
        if (gm_fiber_slab_used < GM_MAX_FIBERS) {
            fb = &gm_fiber_slab[gm_fiber_slab_used++];
#ifdef GM_SAFE
            fb->safe_id = gm_fiber_slab_used;
#endif
        }
#elif defined(GM_SAFE)
        fb = gm_fiber_record();
#else
        fb = (gm_fiber *)calloc(1, sizeof *fb);
#endif
        if (fb == NULL) gm_trap("out of memory creating a fiber", file, line, col);
    }
    uintptr_t epoch = fb->epoch + 1;
#ifdef GM_SAFE
    uintptr_t id = fb->safe_id;
    uint8_t *stack = fb->safe_stack;
    size_t stack_len = fb->safe_stack_len;
    memset(fb, 0, sizeof *fb);
    fb->safe_id = id;
    fb->safe_stack = stack;
    fb->safe_stack_len = stack_len;
#ifdef GM_FREESTANDING
    stack = gm_fiber_lend(fb, stack_sptr, len, file, line, col);
#else
    stack = gm_fiber_own_stack(fb, &len);
    if (stack == NULL) gm_trap("out of memory creating a fiber", file, line, col);
#endif
#else
    memset(fb, 0, sizeof *fb);
#endif
    fb->epoch = epoch;
    fb->owner = w;
    fb->start = start;
    fb->state = GM_FB_NEW;
    fb->own_next = w->owned;
    w->owned = fb;
    uintptr_t top = ((uintptr_t)stack + len) & ~(uintptr_t)15;
    if (arg_size > 0) {
        top = (top - arg_size) & ~(uintptr_t)15;
        fb->arg = stack + (top - (uintptr_t)stack);
    }
    fb->limit = (uintptr_t)stack + GM_STACK_RESERVE;
    fb->sp = gm_ctx_init(top, top - (uintptr_t)stack, fb);
#ifdef GM_ASAN
    fb->stack_lo = stack;
    fb->stack_len = len;
#endif
    return fb;
}

static void gm_susp_link(gm_with *w, gm_fiber *fb) {
    fb->state = GM_FB_SUSPENDED;
    fb->susp_with = w;
    fb->susp_prev = NULL;
    fb->susp_next = w->suspended;
    if (w->suspended) w->suspended->susp_prev = fb;
    w->suspended = fb;
    w->nsuspended++;
}

static void gm_susp_unlink(gm_with *w, gm_fiber *fb) {
    if (fb->susp_prev) fb->susp_prev->susp_next = fb->susp_next;
    else w->suspended = fb->susp_next;
    if (fb->susp_next) fb->susp_next->susp_prev = fb->susp_prev;
    fb->susp_next = fb->susp_prev = NULL;
    fb->susp_with = NULL;
    fb->state = GM_FB_RUNNING;
    w->nsuspended--;
}

static gm_cont gm_cont_of(gm_fiber *fb) {
#ifdef GM_SAFE
    return (gm_cont){fb->safe_id, fb->epoch};
#else
    return (gm_cont){fb, fb->epoch};
#endif
}

GM_API gm_cont gm_fiber_cont(gm_with *w, gm_fiber *fb) {
    fb->epoch++;
    gm_susp_link(w, fb);
    return gm_cont_of(fb);
}

GM_API void gm_with_go(gm_with *w, gm_fiber *fb) {
    gm_fiber *me = gm_cur_fiber;
    gm_bt *bt = gm_bt_top;
#ifdef GM_SAFE
    gm_safe_frame_cap *saved_caps = gm_safe_stack_top;
    gm_safe_stack_top = fb->safe_caps;
#endif
    gm_set_cur_fiber(fb);
    if (!fb->started) fb->bt = bt;
    gm_bt_top = fb->bt;
    fb->state = GM_FB_RUNNING;
    fb->started = 1;
    w->event = 0;
    void *fake = NULL;
    gm_asan_to_fiber(fb, &fake);
    gm_rt_switch(&w->driver_sp, fb->sp, NULL);
    gm_asan_from_fiber(fake);
    fb->bt = gm_bt_top;
    gm_bt_top = bt;
#ifdef GM_SAFE
    fb->safe_caps = gm_safe_stack_top;
    gm_safe_stack_top = saved_caps;
#endif
    gm_set_cur_fiber(me);
}

GM_API void gm_with_clause(gm_with *w) {
    gm_fiber *fb = w->event_fiber;
    fb->thunk(fb->req, gm_cont_of(fb));
}

GM_API void gm_ctl_perform(gm_with *w, gm_clause_thunk thunk, void *req, void *res) {
    gm_fiber *fb = gm_cur_fiber;
    if (fb == NULL || w == NULL) gm_trap("internal error: a `ctl` operation performed outside a fiber", NULL, 0, 0);
    fb->thunk = thunk;
    fb->req = req;
    fb->res = res;
    fb->epoch++;
    gm_susp_link(w, fb);
    w->event = GM_EV_PERFORM;
    w->event_fiber = fb;
    void *fake = NULL;
    gm_asan_leave_fiber(fb, &fake);
    gm_rt_switch(&fb->sp, w->driver_sp, NULL);
    gm_asan_enter_fiber(fb, fake);
    if (fb->cancel) {
        fb->cancel = 0;
        gm_unw.kind = GM_CANCEL;
        gm_unw.frame = NULL;
        gm_unw.label = 0;
        gm_unw.is_err = 0;
    }
}

GM_API _Noreturn void gm_fiber_finish(gm_fiber *fb) {
    gm_with *w = fb->owner;
#ifdef GM_SAFE
    gm_safe_stack_pop(NULL);
#ifdef GM_FREESTANDING
    gm_fiber_unlend(fb);
#endif
#endif
    fb->state = GM_FB_DONE;
    w->event = GM_EV_DONE;
    w->event_fiber = fb;
    gm_asan_leave_fiber(fb, NULL);
    gm_rt_switch(&fb->sp, w->driver_sp, NULL);
    __builtin_trap();
}

/* Checks continuation *k for consumption by a clause of `w` and takes it off w's list. */
static gm_fiber *gm_cont_take(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col) {
    gm_cont c;
    memcpy(&c, k, sizeof c);
#ifdef GM_SAFE
    gm_fiber *fb = gm_fiber_at(c.fiber);
#else
    gm_fiber *fb = c.fiber;
#endif
    if (fb == NULL || fb->epoch != c.epoch || fb->state != GM_FB_SUSPENDED) {
        gm_trap("this continuation was already consumed (§14.2)", file, line, col);
    }
    if (fb->susp_with != w) {
        gm_trap("a continuation can be consumed only by a clause of the `with` that produced it (§14.2)", file, line,
                col);
    }
    gm_susp_unlink(w, fb);
    return fb;
}

GM_API void *gm_resume(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col) {
    gm_fiber *fb = gm_cont_take(w, k, file, line, col);
    w->next = fb;
    return fb->res;
}

/* Cancels fiber `fb` (no longer on any list): it unwinds to its base, running its defers. */
static void gm_cancel(gm_with *w, gm_fiber *fb, const char *file, uint32_t line, uint32_t col) {
    if (!fb->started) {
        fb->state = GM_FB_DONE;
#if defined(GM_SAFE) && defined(GM_FREESTANDING)
        gm_fiber_unlend(fb);
#endif
        return;
    }
    gm_unwind saved = gm_unw;
    gm_unw.kind = GM_NONE;
    fb->cancel = 1;
    gm_with_go(w, fb);
    if (w->event != GM_EV_DONE) {
        gm_trap("a `ctl` operation was performed while a fiber was being discarded", file, line, col);
    }
    /* An exit started by a deferred statement of the fiber goes on; otherwise the code
     * that discarded the fiber continues. */
    if (gm_unw.kind == GM_CANCEL || gm_unw.kind == GM_NONE) gm_unw = saved;
}

GM_API void gm_cancel_cont(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col) {
    gm_fiber *fb = gm_cont_take(w, k, file, line, col);
    gm_cancel(w, fb, file, line, col);
}

GM_API void gm_with_end(gm_with *w, bool crossing, const char *file, uint32_t line, uint32_t col) {
    if (gm_unw.kind != GM_EXIT) {
        if (crossing) {
            gm_unwind saved = gm_unw;
            while (w->suspended) {
                gm_fiber *fb = w->suspended;
                gm_susp_unlink(w, fb);
                gm_cancel(w, fb, file, line, col);
            }
            gm_unw = saved;
        } else if (w->nsuspended > 0) {
            char msg[96];
            snprintf(msg, sizeof msg, "with completed while %u fiber%s suspended", (unsigned)w->nsuspended,
                     w->nsuspended == 1 ? " is" : "s are");
            gm_trap(msg, file, line, col);
        }
    }
    while (w->owned) {
        gm_fiber *fb = w->owned;
        w->owned = fb->own_next;
#ifdef GM_SAFE
        gm_safe_frame_cap *cur = fb->safe_caps;
        while (cur != NULL) {
            gm_safe_frame_cap *prev = cur->prev;
            gm_safe_cap_revoke(cur->cap);
            cur = prev;
        }
        fb->safe_caps = NULL;
#ifdef GM_FREESTANDING
        gm_fiber_unlend(fb);
#endif
#endif
        fb->state = GM_FB_DONE;
        fb->pool_next = gm_fiber_pool;
        gm_fiber_pool = fb;
    }
}
