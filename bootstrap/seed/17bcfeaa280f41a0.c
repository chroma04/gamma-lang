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
 * (see "context switching" in rt_ctx_switch.c). */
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
 * bottom of the stack (which brings in the code of the switch, see rt_ctx_switch.c). */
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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1gev8o1ql3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kk497im4qpp_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t a[1]; } gm_tdvq40fmif5j0;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { int64_t f0; int64_t f1; int64_t f2; } gm_tflhakvra2h8o;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint32_t a[2]; } gm_ts570389m931o;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; } gm_t8d5d2ep1fo6t;
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; } gm_t9rbkbpjtolar;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tdvq40fmif5j0) == 4 && _Alignof(gm_tdvq40fmif5j0) == 4 && offsetof(gm_tdvq40fmif5j0, a) == 0, "layout of `[1]u32`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tflhakvra2h8o) == 24 && _Alignof(gm_tflhakvra2h8o) == 8 && offsetof(gm_tflhakvra2h8o, f0) == 0 && offsetof(gm_tflhakvra2h8o, f1) == 8 && offsetof(gm_tflhakvra2h8o, f2) == 16, "layout of `(i64, i64, i64)`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ts570389m931o) == 8 && _Alignof(gm_ts570389m931o) == 4 && offsetof(gm_ts570389m931o, a) == 0, "layout of `[2]u32`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t8d5d2ep1fo6t) == 4 && _Alignof(gm_t8d5d2ep1fo6t) == 1 && offsetof(gm_t8d5d2ep1fo6t, f0) == 0 && offsetof(gm_t8d5d2ep1fo6t, f1) == 1 && offsetof(gm_t8d5d2ep1fo6t, f2) == 2 && offsetof(gm_t8d5d2ep1fo6t, f3) == 3, "layout of `(Punct, Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_t9rbkbpjtolar) == 6 && _Alignof(gm_t9rbkbpjtolar) == 1 && offsetof(gm_t9rbkbpjtolar, f0) == 0 && offsetof(gm_t9rbkbpjtolar, f1) == 1 && offsetof(gm_t9rbkbpjtolar, f2) == 2 && offsetof(gm_t9rbkbpjtolar, f3) == 3 && offsetof(gm_t9rbkbpjtolar, f4) == 4 && offsetof(gm_t9rbkbpjtolar, f5) == 5, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_trqfvmjtt4sij f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_te82engiqkm1j;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; uint32_t f3; uint8_t f4; uint8_t pe[3]; } gm_tei40htbc5s42;
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
typedef struct { void * f0; gm_trqfvmjtt4sij f1; uint32_t f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; } gm_tovs8dbk32vt9;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_te82engiqkm1j) == 104 && _Alignof(gm_te82engiqkm1j) == 8 && offsetof(gm_te82engiqkm1j, f0) == 0 && offsetof(gm_te82engiqkm1j, f1) == 40 && offsetof(gm_te82engiqkm1j, f2) == 56 && offsetof(gm_te82engiqkm1j, f3) == 72 && offsetof(gm_te82engiqkm1j, f4) == 88, "layout of `Dom`");
_Static_assert(sizeof(gm_tei40htbc5s42) == 96 && _Alignof(gm_tei40htbc5s42) == 8 && offsetof(gm_tei40htbc5s42, f0) == 0 && offsetof(gm_tei40htbc5s42, f1) == 8 && offsetof(gm_tei40htbc5s42, f2) == 48 && offsetof(gm_tei40htbc5s42, f3) == 88 && offsetof(gm_tei40htbc5s42, f4) == 92, "layout of `Loop`");
_Static_assert(sizeof(gm_tovs8dbk32vt9) == 96 && _Alignof(gm_tovs8dbk32vt9) == 8 && offsetof(gm_tovs8dbk32vt9, f0) == 0 && offsetof(gm_tovs8dbk32vt9, f1) == 8 && offsetof(gm_tovs8dbk32vt9, f2) == 48 && offsetof(gm_tovs8dbk32vt9, f3) == 56, "layout of `Cloner`");
struct gm_fr_add_855f8p4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_arm_cost_gr4aftb {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_clear_4s443ju {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_convert_branch_ndm7khd {
    gm_frame h;
    gm_tv02ib90236ti l4; /* t */
    gm_tv02ib90236ti l38; /* i */
    uint8_t ret;
};
struct gm_fr_convert_branches_s33ju3u {
    gm_frame h;
    gm_te82engiqkm1j l2; /* dom */
    uint8_t ret;
};
struct gm_fr_current_pi1jlgk {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_decide_egniob2 {
    gm_frame h;
    uint32_t l2; /* to */
    gm_tv02ib90236ti l3; /* t */
    gm_trqfvmjtt4sij l4; /* gone */
    gm_b0_1 ret;
};
struct gm_fr_distinct_5ojs3tk {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_drop_last_kk3u1r8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_7do8l5f {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_find_loops_pbf4fm9 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 l3; /* seen */
    gm_tei40htbc5s42 l6; /* l */
    uint32_t l10; /* me */
    gm_trqfvmjtt4sij l11; /* work */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_fn_ct7c12b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_j82rb7a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_improve_flow_dekvvag {
    gm_frame h;
    gm_te82engiqkm1j l8; /* dom */
    gm_b0_1 ret;
};
struct gm_fr_is_float_mt_r8s24bo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_remat_hp629pm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_sh741iv {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_hbcm1h0 {
    gm_frame h;
    gm_tei40htbc5s42 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_17fovth {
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
struct gm_fr_remove_pred_h4c1fge {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_thread_jumps_rtpjf05 {
    gm_frame h;
    gm_te82engiqkm1j l5; /* dom */
    gm_tovs8dbk32vt9 l6; /* c */
    gm_trqfvmjtt4sij l8; /* loops */
    gm_trqfvmjtt4sij l25; /* from */
    gm_trqfvmjtt4sij l26; /* to */
    uint64_t l40; /* inside */
    gm_tei40htbc5s42 l43; /* l */
    gm_trqfvmjtt4sij l47; /* moved */
    uint8_t ret;
};
struct gm_fr_truncate_eoppkeo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_value_from_t5sivoa {
    gm_frame h;
    gm_t913bb735pvt5 ret;
};
struct gm_fr_way_from_f1vqm5f {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b);
inline bool gm_eqsqt22rph28(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_855f8p4(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_align_loops_5i7era9(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_align_loops_5i7era9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_align_loops_5i7era9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_arm_cost_gr4aftb(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_carry_loads_521g0nj(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_carry_loads_521g0nj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_carry_loads_521g0nj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_4s443ju(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_const_of_nsm1q4e(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_convert_branch_ndm7khd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_convert_branch_ndm7khd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_convert_branch_ndm7khd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_convert_branches_s33ju3u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_convert_branches_s33ju3u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_convert_branches_s33ju3u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_decide_egniob2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_decide_egniob2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_decide_egniob2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_distinct_5ojs3tk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_distinct_5ojs3tk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_distinct_5ojs3tk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_dominates_c1fcs99(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_dominators_g74qqe3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dominators_g74qqe3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dominators_g74qqe3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_drop_last_kk3u1r8(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_drop_pred_hmprk48(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7do8l5f(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
__attribute__((aligned(4))) uint8_t gm_f_eval_cc_1rr6gpt(gm_t9qkh0rsooc8d a0, int64_t a1, int64_t a2);
__attribute__((aligned(4))) int64_t gm_f_eval_ext_olnjpha(gm_t9qkh0rsooc8d a0, int64_t a1);
__attribute__((aligned(4))) void gm_f_find_loops_pbf4fm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_find_loops_pbf4fm9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_find_loops_pbf4fm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ct7c12b(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_j82rb7a(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_for_each_target_ceojvht(void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) uint8_t gm_f_has_phis_5lud84e(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_hoist_8d7evsd(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_hoist_8d7evsd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_hoist_8d7evsd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_improve_flow_dekvvag(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_improve_flow_dekvvag_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_improve_flow_dekvvag_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_invert_loops_3plf9id(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_invert_loops_3plf9id_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_invert_loops_3plf9id_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_mt_r8s24bo(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) uint8_t gm_f_is_float_val_hdprjk5(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_pure_ik3hok8(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_remat_hp629pm(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_touched_0lrfoic(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_sh741iv(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_sh741iv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_sh741iv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_preheaders_s218p5q(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_preheaders_s218p5q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_preheaders_s218p5q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_make_switches_k79v28u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_make_switches_k79v28u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_make_switches_k79v28u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hbcm1h0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hbcm1h0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hbcm1h0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_17fovth(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_17fovth_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_17fovth_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint32_t gm_f_remove_10muhi8(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_remove_pred_h4c1fge(void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_simplify_4a96d0e(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_simplify_4a96d0e_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_simplify_4a96d0e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint8_t a3);
__attribute__((aligned(4))) void * gm_f_terminator_vfgmu2g(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_thread_jumps_rtpjf05(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_thread_jumps_rtpjf05_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_thread_jumps_rtpjf05_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_value_from_t5sivoa(void * a0, uint32_t a1, uint64_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint8_t gm_f_vectorize_4tfd533(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_vectorize_4tfd533_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_vectorize_4tfd533_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_from_f1vqm5f(void * a0, void * a1, uint32_t a2, uint64_t a3);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const gm_k1gev8o1ql3_t gm_k1gev8o1ql3[1] __attribute__((aligned(8)));
extern const gm_kk497im4qpp_t gm_kk497im4qpp[1] __attribute__((aligned(8)));
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcismcavhg9rl5[];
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
inline bool gm_eqsqt22rph28(const uint8_t *a, const uint8_t *b) {
    return GM_LD(int64_t, a) == GM_LD(int64_t, b);
}
inline __attribute__((aligned(4))) void gm_f_clear_4s443ju(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_4s443ju F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_pi1jlgk F;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_pi1jlgk F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7do8l5f(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7do8l5f F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ct7c12b(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_ct7c12b F;
    uint32_t gm_l0; /* s */
    GM_STACK_CHECK(&F, 25u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_decide_egniob2 *)((&F.h)->up))->l2));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        void * t5 = (void *)((uint8_t *)&((struct gm_fr_decide_egniob2 *)((&F.h)->up))->l4);
        uint32_t t6 = gm_l0;
        gm_b0_1 t7 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t5, t6);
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
    gm_t3mf58gv9kf3n t3 = gm_f_current_pi1jlgk_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
    gm_t3mf58gv9kf3n t3 = gm_f_current_pi1jlgk(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_sh741iv(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_sh741iv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7do8l5f();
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
inline __attribute__((aligned(4))) void gm_f_list_sh741iv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_sh741iv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7do8l5f();
    gm_t3mf58gv9kf3n t3 = gm_f_current_pi1jlgk_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_sh741iv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_sh741iv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7do8l5f();
    gm_t3mf58gv9kf3n t3 = gm_f_current_pi1jlgk(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 347, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 347, 5);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 347, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 347, 5);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 347, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 347, 5);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hbcm1h0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_hbcm1h0 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7do8l5f();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_17fovth((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hbcm1h0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_hbcm1h0 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7do8l5f();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_17fovth_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hbcm1h0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_hbcm1h0 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7do8l5f();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_17fovth_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_17fovth(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_17fovth F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_17fovth_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_17fovth F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_17fovth_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_17fovth F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_eoppkeo F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_855f8p4(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_add_855f8p4 F;
    uint32_t gm_l0; /* b */
    GM_STACK_CHECK(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l3));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l3) + 8));
    uint32_t t4 = gm_l0;
    if ((uintptr_t)t4 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t4, t3, gm_srcismcavhg9rl5, 31, 16);
    uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)t2) + (uintptr_t)t4 * 4));
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l10));
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l3));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l3) + 8));
    uint32_t t10 = gm_l0;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcismcavhg9rl5, 32, 16);
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t10 * 4));
    uint8_t t12 = (!(t11 == ((uint32_t)4294967295ULL)));
    if (t12) {
        GM_ST(uint8_t, (((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l6) + 92), ((uint8_t)1));
    }
    void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l3));
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l3) + 8));
    uint32_t t15 = gm_l0;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcismcavhg9rl5, 33, 13);
    uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l10));
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t15 * 4), t16);
    void * t17 = (void *)(((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l6) + 8);
    uint32_t t18 = gm_l0;
    gm_b0_1 t19 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t20 = (void *)((uint8_t *)&((struct gm_fr_find_loops_pbf4fm9 *)((&F.h)->up))->l11);
    uint32_t t21 = gm_l0;
    gm_b0_1 t22 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t20, t21);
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
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_arm_cost_gr4aftb(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arm_cost_gr4aftb F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* x */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* xs */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* v */
    void * gm_l7; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 661u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint64_t gm_l12;
    uint8_t gm_l13;
    uint64_t gm_l14;
    uint8_t gm_l15;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 88));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 88) + 8));
    uint32_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcismcavhg9rl5, 238, 8);
    uint64_t t13 = GM_LD(uint64_t, (((((uint8_t *)t10) + (uintptr_t)t12 * 88) + 40) + 8));
    uint8_t t14 = (!(t13 == ((uint64_t)1ULL)));
    if (t14) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, (((uint8_t *)t15) + 88));
        uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 88) + 8));
        uint32_t t18 = gm_l1;
        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srcismcavhg9rl5, 238, 42);
        uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t16) + (uintptr_t)t18 * 88) + 80));
        gm_l9 = t19;
    }
    uint8_t t20 = gm_l9;
    if (t20) {
        gm_l8 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint32_t t22 = gm_l1;
        void * t23 = gm_f_terminator_vfgmu2g(t21, t22);
        gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t23));
        uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t24) + 0));
        uint8_t t26 = (uint8_t)(!(t25 == ((uint8_t)72ULL)));
        gm_t9qkh0rsooc8d t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)72ULL));
        gm_l8 = t26;
    }
    uint8_t t28 = gm_l8;
    if (t28) {
        gm_tf5srh4mp4b3i t29;
        memset(&t29, 0, sizeof t29);
        F.ret = t29;
        goto gm_fret;
    }
    gm_l2 = ((uint64_t)0ULL);
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 88));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 88) + 8));
    uint32_t t33 = gm_l1;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcismcavhg9rl5, 240, 11);
    gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t31) + (uintptr_t)t33 * 88));
    gm_l3 = t34;
    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t x40 = t37;
    uint64_t r38 = (uint64_t)(x40 - ((uint64_t)1ULL)); bool o39 = r38 > x40;
    if (o39) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 241, 19);
    uint64_t t41 = r38;
    uint64_t t42 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t43 = (uintptr_t)t41;
    if (t42 > t43 || t43 > (uintptr_t)t36) gm_trap_slice(t42, t43, t36, gm_srcismcavhg9rl5, 241, 14);
    uint64_t t44 = ((uintptr_t)t41) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(((uint8_t *)t35 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(t44));
    gm_l4 = t45;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t46 = gm_l5;
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t48 = (t46 < t47);
            if (!t48) {
                goto gm_lb1;
            }
            {
                void * t49 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t51 = gm_l5;
                {
                    {
                        uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t51 * 4));
                        gm_l6 = t52;
                        void * t53 = gm_l0;
                        void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
                        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 8) + 8));
                        uint32_t t56 = gm_l6;
                        if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srcismcavhg9rl5, 242, 15);
                        void * t57 = (void *)(((uint8_t *)t54) + (uintptr_t)t56 * 40);
                        gm_l7 = t57;
                        void * t58 = gm_l7;
                        gm_t9qkh0rsooc8d t59 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t58));
                        uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&t59) + 0));
                        uint8_t t61 = (uint8_t)((t60 == ((uint8_t)71ULL)));
                        gm_t9qkh0rsooc8d t62;
                        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)71ULL));
                        if (t61) {
                            goto gm_lb3;
                        }
                        void * t63 = gm_l7;
                        gm_t9qkh0rsooc8d t64 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t63));
                        uint8_t t65 = gm_f_is_pure_ik3hok8(t64);
                        uint8_t t66 = (uint8_t)!t65;
                        if (t66) {
                            gm_l11 = ((uint8_t)1);
                        } else {
                            void * t67 = gm_l7;
                            uint8_t t68 = gm_f_is_float_val_hdprjk5(t67);
                            gm_l11 = t68;
                        }
                        uint8_t t69 = gm_l11;
                        if (t69) {
                            gm_l10 = ((uint8_t)1);
                        } else {
                            void * t70 = gm_l7;
                            gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t70));
                            gm_t9qkh0rsooc8d t72;
                            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)21ULL));
                            gm_t9qkh0rsooc8d t73;
                            GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)22ULL));
                            gm_t9qkh0rsooc8d t74;
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)5ULL));
                            gm_tk22flr9mh3ql t75;
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t75 + 0), t72);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t75 + 1), t73);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t75 + 2), t74);
                            uint8_t t76 = 0;
                            if (gm_eqskds3peaki(((uint8_t *)&t75) + 0, ((uint8_t *)&t71))) t76 = 1;
                            if (gm_eqskds3peaki(((uint8_t *)&t75) + 1, ((uint8_t *)&t71))) t76 = 1;
                            if (gm_eqskds3peaki(((uint8_t *)&t75) + 2, ((uint8_t *)&t71))) t76 = 1;
                            uint8_t t77 = (uint8_t)(t76);
                            gm_l10 = t77;
                        }
                        uint8_t t78 = gm_l10;
                        if (t78) {
                            gm_tf5srh4mp4b3i t79;
                            memset(&t79, 0, sizeof t79);
                            F.ret = t79;
                            goto gm_fret;
                        }
                        uint64_t t80 = gm_l2;
                        {
                            {
                                void * t81 = gm_l7;
                                gm_t9qkh0rsooc8d t82 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t81));
                                uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
                                uint8_t t84 = (uint8_t)((t83 == ((uint8_t)11ULL)));
                                if (!t84) {
                                    goto gm_lb7;
                                }
                                void * t85 = gm_l7;
                                uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)t85) + 12));
                                uint8_t t87 = ((t86 == ((uint32_t)4294967295ULL)));
                                gm_t9qkh0rsooc8d t88;
                                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)11ULL));
                                if (t87) {
                                    void * t89 = gm_l7;
                                    int64_t t90 = GM_LD(int64_t, (((uint8_t *)t89) + 32));
                                    gm_tflhakvra2h8o t91;
                                    GM_ST(int64_t, ((uint8_t *)&t91 + 0), ((int64_t)3LL));
                                    GM_ST(int64_t, ((uint8_t *)&t91 + 8), ((int64_t)5LL));
                                    GM_ST(int64_t, ((uint8_t *)&t91 + 16), ((int64_t)9LL));
                                    uint8_t t92 = 0;
                                    if (gm_eqsqt22rph28(((uint8_t *)&t91) + 0, ((uint8_t *)&t90))) t92 = 1;
                                    if (gm_eqsqt22rph28(((uint8_t *)&t91) + 8, ((uint8_t *)&t90))) t92 = 1;
                                    if (gm_eqsqt22rph28(((uint8_t *)&t91) + 16, ((uint8_t *)&t90))) t92 = 1;
                                    uint8_t t93 = (uint8_t)(t92);
                                    gm_l13 = t93;
                                } else {
                                    gm_l13 = ((uint8_t)0);
                                }
                                uint8_t t94 = gm_l13;
                                uint8_t t95 = (uint8_t)!t94;
                                if (!t95) {
                                    goto gm_lb7;
                                }
                                gm_l12 = ((uint64_t)2ULL);
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t96 = gm_l7;
                            uint8_t t97 = gm_f_is_remat_hp629pm(t96);
                            if (t97) {
                                gm_l15 = ((uint8_t)1);
                            } else {
                                void * t98 = gm_l7;
                                gm_t9qkh0rsooc8d t99 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t98));
                                uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&t99) + 0));
                                uint8_t t101 = (uint8_t)((t100 == ((uint8_t)8ULL)));
                                gm_t9qkh0rsooc8d t102;
                                GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)8ULL));
                                gm_l15 = t101;
                            }
                            uint8_t t103 = gm_l15;
                            if (t103) {
                                gm_l14 = ((uint64_t)0ULL);
                            } else {
                                gm_l14 = ((uint64_t)1ULL);
                            }
                            uint64_t t104 = gm_l14;
                            gm_l12 = t104;
                        }
gm_lb6:;
                        uint64_t t105 = gm_l12;
                        uint64_t r106; bool o107 = __builtin_add_overflow(t80, t105, &r106);
                        if (o107) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 245, 9);
                        uint64_t t108 = r106;
                        gm_l2 = t108;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 241, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t109 = gm_l5;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t110;
        }
    }
gm_lb1:;
    uint64_t t111 = gm_l2;
    gm_tf5srh4mp4b3i t112;
    GM_ST(uint8_t, (uint8_t *)&t112 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t112 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t112 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t112), t111);
    ((uint8_t *)&t112)[8] = 1;
    F.ret = t112;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_convert_branch_ndm7khd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_convert_branch_ndm7khd F;
    void * gm_l0; /* f */
    void * gm_l1; /* dom */
    uint32_t gm_l2; /* b */
    gm_b16_8 gm_l3; /* xs */
    gm_tf5srh4mp4b3i gm_l5; /* x */
    gm_tf5srh4mp4b3i gm_l6; /* y */
    uint32_t gm_l7; /* to_x */
    uint32_t gm_l8; /* to_y */
    uint32_t gm_l9; /* meet */
    uint32_t gm_l10; /* from_x */
    uint32_t gm_l11; /* from_y */
    uint64_t gm_l12; /* cost */
    gm_b16_8 gm_l13; /* ps */
    uint64_t gm_l14; /* kx */
    uint64_t gm_l15; /* ky */
    void * gm_l16; /* next */
    uint64_t gm_l17; /* n */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* v */
    void * gm_l21; /* i */
    uint32_t gm_l22; /* p */
    uint32_t gm_l23; /* q */
    void * gm_l24; /* out */
    gm_tcc1rq4n1avb2 gm_l25; /* <tmp> */
    gm_ts570389m931o gm_l26; /* <tmp> */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint32_t gm_l29; /* a */
    gm_b16_8 gm_l30; /* ys */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* v */
    uint32_t gm_l34; /* cond */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint32_t gm_l37; /* v */
    uint32_t gm_l39; /* p */
    uint32_t gm_l40; /* q */
    uint32_t gm_l41; /* s */
    uint64_t gm_l42; /* last */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint32_t gm_l45; /* v */
    void * gm_l46; /* i */
    uint32_t gm_l47; /* <tmp> */
    uint32_t gm_l48; /* <tmp> */
    uint32_t gm_l49; /* k */
    gm_tcc1rq4n1avb2 gm_l50; /* <tmp> */
    gm_ts570389m931o gm_l51; /* <tmp> */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* a */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l57; /* v */
    void * gm_l58; /* i */
    GM_STACK_CHECK(&F, 3536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    gm_tf5srh4mp4b3i gm_l70;
    gm_tf5srh4mp4b3i gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_t9805qtonbsag gm_l74;
    uint8_t gm_l75;
    gm_t9805qtonbsag gm_l76;
    uint8_t gm_l77;
    uint8_t gm_l78;
    uint8_t gm_l79;
    {
        void * t76 = gm_l0;
        void * t77 = GM_LD(void *, (((uint8_t *)t76) + 88));
        uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 88) + 8));
        uint32_t t79 = gm_l2;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcismcavhg9rl5, 251, 11);
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)t77) + (uintptr_t)t79 * 88));
        gm_l3 = t80;
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t82 = ((t81 == ((uint64_t)0ULL)));
        if (t82) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t83 = gm_l0;
        void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
        uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 8) + 8));
        void * t86 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t x91 = t88;
        uint64_t r89 = (uint64_t)(x91 - ((uint64_t)1ULL)); bool o90 = r89 > x91;
        if (o90) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 253, 19);
        uint64_t t92 = r89;
        if ((uintptr_t)t92 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t92, t87, gm_srcismcavhg9rl5, 253, 16);
        uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t92 * 4));
        if ((uintptr_t)t93 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t93, t85, gm_srcismcavhg9rl5, 253, 10);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t84) + (uintptr_t)t93 * 40), 40);
        gm_t9qkh0rsooc8d t94 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
        gm_t9qkh0rsooc8d t95;
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)73ULL));
        gm_t9qkh0rsooc8d t96;
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)74ULL));
        gm_t0am46iohlpol t97;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 0), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 1), t96);
        uint8_t t98 = 0;
        if (gm_eqskds3peaki(((uint8_t *)&t97) + 0, ((uint8_t *)&t94))) t98 = 1;
        if (gm_eqskds3peaki(((uint8_t *)&t97) + 1, ((uint8_t *)&t94))) t98 = 1;
        uint8_t t99 = (uint8_t)(!t98);
        if (t99) {
            gm_l60 = ((uint8_t)1);
        } else {
            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            uint8_t t102 = ((t100 == t101));
            gm_l60 = t102;
        }
        uint8_t t103 = gm_l60;
        if (t103) {
            gm_l59 = ((uint8_t)1);
        } else {
            void * t104 = gm_l0;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 88));
            uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 88) + 8));
            uint32_t t107 = gm_l2;
            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srcismcavhg9rl5, 254, 51);
            uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t105) + (uintptr_t)t107 * 88) + 80));
            gm_l59 = t108;
        }
        uint8_t t109 = gm_l59;
        if (t109) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t110 = gm_l0;
        uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
        gm_tf5srh4mp4b3i t112 = gm_f_arm_cost_gr4aftb(t110, t111);
        gm_l5 = t112;
        void * t113 = gm_l0;
        uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
        gm_tf5srh4mp4b3i t115 = gm_f_arm_cost_gr4aftb(t113, t114);
        gm_l6 = t115;
        {
            {
                uint8_t t116 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                if (t116) {
                    goto gm_lb2;
                }
                gm_l61 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l61 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 258, 16);
        }
gm_lb1:;
    }
    {
        uint8_t t117 = gm_l61;
        if (t117) {
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            gm_l7 = t118;
        } else {
            void * t119 = gm_l0;
            uint32_t t120 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            void * t121 = gm_f_terminator_vfgmu2g(t119, t120);
            uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)t121) + 20));
            gm_l7 = t122;
        }
        {
            {
                uint8_t t123 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (t123) {
                    goto gm_lb5;
                }
                gm_l62 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l62 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 259, 16);
        }
gm_lb4:;
        uint8_t t124 = gm_l62;
        if (t124) {
            uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            gm_l8 = t125;
        } else {
            void * t126 = gm_l0;
            uint32_t t127 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            void * t128 = gm_f_terminator_vfgmu2g(t126, t127);
            uint32_t t129 = GM_LD(uint32_t, (((uint8_t *)t128) + 20));
            gm_l8 = t129;
        }
        gm_l9 = ((uint32_t)4294967295ULL);
        uint32_t t130 = gm_l2;
        gm_l10 = t130;
        uint32_t t131 = gm_l2;
        gm_l11 = t131;
        gm_l12 = ((uint64_t)0ULL);
        {
            {
                {
                    {
                        uint8_t t132 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                        if (t132) {
                            goto gm_lb10;
                        }
                        gm_l63 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l63 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 264, 8);
                }
gm_lb9:;
                uint8_t t133 = gm_l63;
                if (!t133) {
                    goto gm_lb8;
                }
                {
                    {
                        uint8_t t134 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (t134) {
                            goto gm_lb13;
                        }
                        gm_l64 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l64 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 264, 26);
                }
gm_lb12:;
                uint8_t t135 = gm_l64;
                if (!t135) {
                    goto gm_lb8;
                }
                uint32_t t136 = gm_l7;
                uint32_t t137 = gm_l8;
                uint8_t t138 = ((t136 == t137));
                if (!t138) {
                    goto gm_lb8;
                }
                uint32_t t139 = gm_l7;
                gm_l9 = t139;
                uint32_t t140 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                gm_l10 = t140;
                uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                gm_l11 = t141;
                uint8_t t142 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                if (!t142) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 268, 16);
                uint64_t t143 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                uint8_t t144 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (!t144) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 268, 21);
                uint64_t t145 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                uint64_t r146; bool o147 = __builtin_add_overflow(t143, t145, &r146);
                if (o147) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 268, 16);
                uint64_t t148 = r146;
                gm_l12 = t148;
                goto gm_lb7;
            }
gm_lb8:;
            {
                {
                    {
                        {
                            uint8_t t149 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                            if (t149) {
                                goto gm_lb18;
                            }
                            gm_l65 = ((uint8_t)0);
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            gm_l65 = ((uint8_t)1);
                            goto gm_lb17;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 269, 15);
                    }
gm_lb17:;
                    uint8_t t150 = gm_l65;
                    if (!t150) {
                        goto gm_lb16;
                    }
                    uint32_t t151 = gm_l7;
                    uint32_t t152 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                    uint8_t t153 = ((t151 == t152));
                    if (!t153) {
                        goto gm_lb16;
                    }
                    uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                    gm_l9 = t154;
                    uint32_t t155 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                    gm_l10 = t155;
                    uint8_t t156 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                    if (!t156) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 272, 16);
                    uint64_t t157 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                    gm_l12 = t157;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    {
                        {
                            {
                                uint8_t t158 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                                if (t158) {
                                    goto gm_lb23;
                                }
                                gm_l66 = ((uint8_t)0);
                                goto gm_lb22;
                            }
gm_lb23:;
                            {
                                gm_l66 = ((uint8_t)1);
                                goto gm_lb22;
                            }
gm_lb24:;
                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 273, 15);
                        }
gm_lb22:;
                        uint8_t t159 = gm_l66;
                        if (!t159) {
                            goto gm_lb21;
                        }
                        uint32_t t160 = gm_l8;
                        uint32_t t161 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                        uint8_t t162 = ((t160 == t161));
                        if (!t162) {
                            goto gm_lb21;
                        }
                        uint32_t t163 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                        gm_l9 = t163;
                        uint32_t t164 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                        gm_l11 = t164;
                        uint8_t t165 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (!t165) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 276, 16);
                        uint64_t t166 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l12 = t166;
                        goto gm_lb20;
                    }
gm_lb21:;
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb20:;
            }
gm_lb15:;
        }
gm_lb7:;
    }
    {
        uint64_t t167 = gm_l12;
        uint8_t t168 = (t167 > ((uint64_t)3ULL));
        if (t168) {
            gm_l69 = ((uint8_t)1);
        } else {
            uint32_t t169 = gm_l9;
            uint32_t t170 = gm_l2;
            uint8_t t171 = ((t169 == t170));
            gm_l69 = t171;
        }
        uint8_t t172 = gm_l69;
        if (t172) {
            gm_l68 = ((uint8_t)1);
        } else {
            uint32_t t173 = gm_l9;
            uint32_t t174 = gm_l10;
            uint8_t t175 = ((t173 == t174));
            gm_l68 = t175;
        }
        uint8_t t176 = gm_l68;
        if (t176) {
            gm_l67 = ((uint8_t)1);
        } else {
            uint32_t t177 = gm_l9;
            uint32_t t178 = gm_l11;
            uint8_t t179 = ((t177 == t178));
            gm_l67 = t179;
        }
        uint8_t t180 = gm_l67;
        if (t180) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t181 = gm_l0;
        void * t182 = GM_LD(void *, (((uint8_t *)t181) + 88));
        uint64_t t183 = GM_LD(uint64_t, ((((uint8_t *)t181) + 88) + 8));
        uint32_t t184 = gm_l9;
        if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcismcavhg9rl5, 279, 11);
        gm_b16_8 t185 = GM_LD(gm_b16_8, ((((uint8_t *)t182) + (uintptr_t)t184 * 88) + 40));
        gm_l13 = t185;
        gm_b16_8 t186 = gm_l13;
        gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&t186));
        uint32_t t188 = gm_l10;
        gm_tf5srh4mp4b3i t189 = gm_f_index_of_41b084m(t187, t188);
        gm_l70 = t189;
        uint8_t t190 = (uint8_t)((((uint8_t *)&gm_l70))[8] != 0);
        if (t190) {
            uint64_t t191 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
            gm_l14 = t191;
        } else {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_b16_8 t192 = gm_l13;
        gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
        uint32_t t194 = gm_l11;
        gm_tf5srh4mp4b3i t195 = gm_f_index_of_41b084m(t193, t194);
        gm_l71 = t195;
        uint8_t t196 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
        if (t196) {
            uint64_t t197 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
            gm_l15 = t197;
        } else {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t198 = gm_l0;
        uint32_t t199 = gm_l9;
        void * t200 = gm_f_terminator_vfgmu2g(t198, t199);
        gm_l16 = t200;
        {
            {
                void * t201 = gm_l16;
                gm_t9qkh0rsooc8d t202 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t201));
                gm_t9qkh0rsooc8d t203;
                GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)73ULL));
                gm_t9qkh0rsooc8d t204;
                GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)74ULL));
                gm_t9qkh0rsooc8d t205;
                GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)77ULL));
                gm_tk22flr9mh3ql t206;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 0), t203);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 1), t204);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 2), t205);
                uint8_t t207 = 0;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 0, ((uint8_t *)&t202))) t207 = 1;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 1, ((uint8_t *)&t202))) t207 = 1;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 2, ((uint8_t *)&t202))) t207 = 1;
                uint8_t t208 = (uint8_t)(t207);
                if (!t208) {
                    goto gm_lb26;
                }
                void * t209 = gm_l0;
                void * t210 = gm_l1;
                uint32_t t211 = gm_l9;
                uint64_t t212 = gm_l14;
                gm_t9805qtonbsag t213 = gm_f_way_from_f1vqm5f(t209, t210, t211, t212);
                gm_l74 = t213;
                {
                    {
                        uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l74))[4] != 0);
                        if (t214) {
                            goto gm_lb28;
                        }
                        gm_l73 = ((uint8_t)0);
                        goto gm_lb27;
                    }
gm_lb28:;
                    {
                        gm_l73 = ((uint8_t)1);
                        goto gm_lb27;
                    }
gm_lb29:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 284, 47);
                }
gm_lb27:;
                uint8_t t215 = gm_l73;
                if (t215) {
                    gm_l72 = ((uint8_t)1);
                } else {
                    void * t216 = gm_l0;
                    void * t217 = gm_l1;
                    uint32_t t218 = gm_l9;
                    uint64_t t219 = gm_l15;
                    gm_t9805qtonbsag t220 = gm_f_way_from_f1vqm5f(t216, t217, t218, t219);
                    gm_l76 = t220;
                    {
                        {
                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l76))[4] != 0);
                            if (t221) {
                                goto gm_lb31;
                            }
                            gm_l75 = ((uint8_t)0);
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_l75 = ((uint8_t)1);
                            goto gm_lb30;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 284, 89);
                    }
gm_lb30:;
                    uint8_t t222 = gm_l75;
                    gm_l72 = t222;
                }
                uint8_t t223 = gm_l72;
                if (!t223) {
                    goto gm_lb26;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
gm_lb26:;
        }
gm_lb25:;
    }
    {
        gm_l17 = ((uint64_t)0ULL);
        void * t224 = gm_l0;
        void * t225 = GM_LD(void *, (((uint8_t *)t224) + 88));
        uint64_t t226 = GM_LD(uint64_t, ((((uint8_t *)t224) + 88) + 8));
        uint32_t t227 = gm_l9;
        if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srcismcavhg9rl5, 287, 14);
        gm_b16_8 t228 = GM_LD(gm_b16_8, (((uint8_t *)t225) + (uintptr_t)t227 * 88));
        gm_l18 = t228;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t229 = gm_l19;
                uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t231 = (t229 < t230);
                if (!t231) {
                    goto gm_lb33;
                }
                {
                    void * t232 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t234 = gm_l19;
                    {
                        {
                            uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                            gm_l20 = t235;
                            void * t236 = gm_l0;
                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                            uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t236) + 8) + 8));
                            uint32_t t239 = gm_l20;
                            if ((uintptr_t)t239 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t239, t238, gm_srcismcavhg9rl5, 288, 15);
                            void * t240 = (void *)(((uint8_t *)t237) + (uintptr_t)t239 * 40);
                            gm_l21 = t240;
                            void * t241 = gm_l21;
                            gm_t9qkh0rsooc8d t242 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t241));
                            uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&t242) + 0));
                            uint8_t t244 = (uint8_t)(!(t243 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t245;
                            GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)7ULL));
                            if (t244) {
                                goto gm_lb33;
                            }
                            void * t246 = gm_l0;
                            void * t247 = GM_LD(void *, (((uint8_t *)t246) + 48));
                            uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t246) + 48) + 8));
                            void * t249 = gm_l21;
                            uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t249) + 20));
                            uint64_t t251 = gm_l14;
                            if (!((uint64_t)(t251) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 290, 27);
                            uint32_t t252 = (uint32_t)t251;
                            uint32_t r253; bool o254 = __builtin_add_overflow(t250, t252, &r253);
                            if (o254) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 290, 21);
                            uint32_t t255 = r253;
                            if ((uintptr_t)t255 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t255, t248, gm_srcismcavhg9rl5, 290, 14);
                            uint32_t t256 = GM_LD(uint32_t, (((uint8_t *)t247) + (uintptr_t)t255 * 4));
                            gm_l22 = t256;
                            void * t257 = gm_l0;
                            void * t258 = GM_LD(void *, (((uint8_t *)t257) + 48));
                            uint64_t t259 = GM_LD(uint64_t, ((((uint8_t *)t257) + 48) + 8));
                            void * t260 = gm_l21;
                            uint32_t t261 = GM_LD(uint32_t, (((uint8_t *)t260) + 20));
                            uint64_t t262 = gm_l15;
                            if (!((uint64_t)(t262) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 291, 27);
                            uint32_t t263 = (uint32_t)t262;
                            uint32_t r264; bool o265 = __builtin_add_overflow(t261, t263, &r264);
                            if (o265) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 291, 21);
                            uint32_t t266 = r264;
                            if ((uintptr_t)t266 >= (uintptr_t)(t259)) gm_trap_index((uintptr_t)t266, t259, gm_srcismcavhg9rl5, 291, 14);
                            uint32_t t267 = GM_LD(uint32_t, (((uint8_t *)t258) + (uintptr_t)t266 * 4));
                            gm_l23 = t267;
                            uint32_t t268 = gm_l22;
                            uint32_t t269 = gm_l23;
                            uint8_t t270 = ((t268 == t269));
                            if (t270) {
                                goto gm_lb35;
                            }
                            uint32_t t271 = gm_l22;
                            uint8_t t272 = ((t271 == ((uint32_t)4294967295ULL)));
                            if (t272) {
                                gm_l78 = ((uint8_t)1);
                            } else {
                                uint32_t t273 = gm_l23;
                                uint8_t t274 = ((t273 == ((uint32_t)4294967295ULL)));
                                gm_l78 = t274;
                            }
                            uint8_t t275 = gm_l78;
                            if (t275) {
                                gm_l77 = ((uint8_t)1);
                            } else {
                                void * t276 = gm_l21;
                                gm_t9qkh0rsooc8d t277 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t276) + 1));
                                uint8_t t278 = gm_f_is_float_mt_r8s24bo(t277);
                                gm_l77 = t278;
                            }
                            uint8_t t279 = gm_l77;
                            if (t279) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            uint64_t t280 = gm_l17;
                            uint64_t r281; bool o282 = __builtin_add_overflow(t280, ((uint64_t)1ULL), &r281);
                            if (o282) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 294, 9);
                            uint64_t t283 = r281;
                            gm_l17 = t283;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 287, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t284 = gm_l19;
                uint64_t t285 = (uint64_t)((uint64_t)t284 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t285;
            }
        }
gm_lb33:;
    }
    {
        uint64_t t286 = gm_l17;
        uint8_t t287 = ((t286 == ((uint64_t)0ULL)));
        if (t287) {
            gm_l79 = ((uint8_t)1);
        } else {
            uint64_t t288 = gm_l17;
            uint8_t t289 = (t288 > ((uint64_t)2ULL));
            gm_l79 = t289;
        }
        uint8_t t290 = gm_l79;
        if (t290) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t291 = gm_l0;
        void * t292 = GM_LD(void *, (((uint8_t *)t291) + 88));
        uint64_t t293 = GM_LD(uint64_t, ((((uint8_t *)t291) + 88) + 8));
        uint32_t t294 = gm_l2;
        if ((uintptr_t)t294 >= (uintptr_t)(t293)) gm_trap_index((uintptr_t)t294, t293, gm_srcismcavhg9rl5, 297, 13);
        void * t295 = (void *)(((uint8_t *)t292) + (uintptr_t)t294 * 88);
        gm_l24 = t295;
        void * t296 = gm_l24;
        gm_t9805qtonbsag t297 = gm_f_pop_570g79n(t296);
        uint32_t t298 = gm_l10;
        uint32_t t299 = gm_l11;
        gm_tcc1rq4n1avb2 t300;
        GM_ST(uint32_t, ((uint8_t *)&t300 + 0), t298);
        GM_ST(uint32_t, ((uint8_t *)&t300 + 4), t299);
        gm_l25 = t300;
        uint32_t t301 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
        uint32_t t302 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
        gm_ts570389m931o t303;
        GM_ST(uint32_t, ((uint8_t *)&t303 + 0), t301);
        GM_ST(uint32_t, ((uint8_t *)&t303 + 4), t302);
        gm_l26 = t303;
        void * t304 = (void *)((uint8_t *)&gm_l26);
        uint64_t t305 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t306;
        GM_ST(void *, (uint8_t *)&t306, (void *)(((uint8_t *)t304 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t306 + 8, (uintptr_t)(t305));
        gm_l27 = t306;
        gm_l28 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t307 = gm_l28;
                uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                uint8_t t309 = (t307 < t308);
                if (!t309) {
                    goto gm_lb38;
                }
                {
                    void * t310 = GM_LD(void *, ((uint8_t *)&gm_l27));
                    uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint64_t t312 = gm_l28;
                    {
                        {
                            uint32_t t313 = GM_LD(uint32_t, (((uint8_t *)t310) + (uintptr_t)t312 * 4));
                            gm_l29 = t313;
                            uint32_t t314 = gm_l29;
                            uint32_t t315 = gm_l2;
                            uint8_t t316 = ((t314 == t315));
                            if (t316) {
                                goto gm_lb40;
                            }
                            void * t317 = gm_l0;
                            void * t318 = GM_LD(void *, (((uint8_t *)t317) + 88));
                            uint64_t t319 = GM_LD(uint64_t, ((((uint8_t *)t317) + 88) + 8));
                            uint32_t t320 = gm_l29;
                            if ((uintptr_t)t320 >= (uintptr_t)(t319)) gm_trap_index((uintptr_t)t320, t319, gm_srcismcavhg9rl5, 301, 15);
                            gm_b16_8 t321 = GM_LD(gm_b16_8, (((uint8_t *)t318) + (uintptr_t)t320 * 88));
                            gm_l30 = t321;
                            void * t322 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t x327 = t324;
                            uint64_t r325 = (uint64_t)(x327 - ((uint64_t)1ULL)); bool o326 = r325 > x327;
                            if (o326) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 302, 23);
                            uint64_t t328 = r325;
                            uint64_t t329 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t330 = (uintptr_t)t328;
                            if (t329 > t330 || t330 > (uintptr_t)t323) gm_trap_slice(t329, t330, t323, gm_srcismcavhg9rl5, 302, 18);
                            uint64_t t331 = ((uintptr_t)t328) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t332;
                            GM_ST(void *, (uint8_t *)&t332, (void *)(((uint8_t *)t322 + (uintptr_t)((uint64_t)0ULL) * 4)));
                            GM_ST(uintptr_t, (uint8_t *)&t332 + 8, (uintptr_t)(t331));
                            gm_l31 = t332;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t333 = gm_l32;
                                    uint64_t t334 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t335 = (t333 < t334);
                                    if (!t335) {
                                        goto gm_lb43;
                                    }
                                    {
                                        void * t336 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t338 = gm_l32;
                                        {
                                            {
                                                uint32_t t339 = GM_LD(uint32_t, (((uint8_t *)t336) + (uintptr_t)t338 * 4));
                                                gm_l33 = t339;
                                                void * t340 = gm_l24;
                                                uint32_t t341 = gm_l33;
                                                gm_b0_1 t342 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t340, t341);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb46;
                                            }
gm_lb47:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 302, 9);
                                        }
gm_lb46:;
                                    }
gm_lb45:;
                                    uint64_t t343 = gm_l32;
                                    uint64_t t344 = (uint64_t)((uint64_t)t343 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t344;
                                }
                            }
gm_lb43:;
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 299, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t345 = gm_l28;
                uint64_t t346 = (uint64_t)((uint64_t)t345 + (uint64_t)((uint64_t)1ULL));
                gm_l28 = t346;
            }
        }
gm_lb38:;
    }
    {
        uint32_t t347 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
        gm_l34 = t347;
        gm_t9qkh0rsooc8d t348 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
        uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&t348) + 0));
        uint8_t t350 = (uint8_t)((t349 == ((uint8_t)74ULL)));
        gm_t9qkh0rsooc8d t351;
        GM_ST(uint8_t, ((uint8_t *)&t351 + 0), ((uint8_t)74ULL));
        if (t350) {
            void * t352 = gm_l0;
            gm_t9qkh0rsooc8d t353 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
            gm_t9qkh0rsooc8d t354 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
            gm_t9qkh0rsooc8d t355 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
            uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            int64_t t358 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
            gm_t9qkh0rsooc8d t359;
            GM_ST(uint8_t, ((uint8_t *)&t359 + 0), ((uint8_t)35ULL));
            gm_tv02ib90236ti t360;
            GM_ST(uint8_t, (uint8_t *)&t360 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t360 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t360 + 28, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 0), t359);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 1), t353);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 2), t354);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 3), t355);
            GM_ST(uint8_t, ((uint8_t *)&t360 + 4), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 8), t356);
            GM_ST(uint32_t, ((uint8_t *)&t360 + 12), t357);
            GM_ST(uint32_t, ((uint8_t *)&t360 + 16), ((uint32_t)4294967295ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 20), ((uint32_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 24), ((uint32_t)0ULL));
            GM_ST(int64_t, ((uint8_t *)&t360 + 32), t358);
            uint32_t t361 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t352, &t360);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l34 = t361;
            void * t362 = gm_l24;
            uint32_t t363 = gm_l34;
            gm_b0_1 t364 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t362, t363);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t365 = gm_l0;
        void * t366 = GM_LD(void *, (((uint8_t *)t365) + 88));
        uint64_t t367 = GM_LD(uint64_t, ((((uint8_t *)t365) + 88) + 8));
        uint32_t t368 = gm_l9;
        if ((uintptr_t)t368 >= (uintptr_t)(t367)) gm_trap_index((uintptr_t)t368, t367, gm_srcismcavhg9rl5, 309, 14);
        gm_b16_8 t369 = GM_LD(gm_b16_8, (((uint8_t *)t366) + (uintptr_t)t368 * 88));
        gm_l35 = t369;
        gm_l36 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t370 = gm_l36;
                uint64_t t371 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                uint8_t t372 = (t370 < t371);
                if (!t372) {
                    goto gm_lb48;
                }
                {
                    void * t373 = GM_LD(void *, ((uint8_t *)&gm_l35));
                    uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                    uint64_t t375 = gm_l36;
                    {
                        {
                            uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t373) + (uintptr_t)t375 * 4));
                            gm_l37 = t376;
                            void * t377 = gm_l0;
                            void * t378 = GM_LD(void *, (((uint8_t *)t377) + 8));
                            uint64_t t379 = GM_LD(uint64_t, ((((uint8_t *)t377) + 8) + 8));
                            uint32_t t380 = gm_l37;
                            if ((uintptr_t)t380 >= (uintptr_t)(t379)) gm_trap_index((uintptr_t)t380, t379, gm_srcismcavhg9rl5, 310, 14);
                            memmove(((uint8_t *)&F.l38), (((uint8_t *)t378) + (uintptr_t)t380 * 40), 40);
                            gm_t9qkh0rsooc8d t381 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l38));
                            uint8_t t382 = GM_LD(uint8_t, (((uint8_t *)&t381) + 0));
                            uint8_t t383 = (uint8_t)(!(t382 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t384;
                            GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)7ULL));
                            if (t383) {
                                goto gm_lb48;
                            }
                            void * t385 = gm_l0;
                            void * t386 = GM_LD(void *, (((uint8_t *)t385) + 48));
                            uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t385) + 48) + 8));
                            uint32_t t388 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t389 = gm_l14;
                            if (!((uint64_t)(t389) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 312, 27);
                            uint32_t t390 = (uint32_t)t389;
                            uint32_t r391; bool o392 = __builtin_add_overflow(t388, t390, &r391);
                            if (o392) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 312, 21);
                            uint32_t t393 = r391;
                            if ((uintptr_t)t393 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t393, t387, gm_srcismcavhg9rl5, 312, 14);
                            uint32_t t394 = GM_LD(uint32_t, (((uint8_t *)t386) + (uintptr_t)t393 * 4));
                            gm_l39 = t394;
                            void * t395 = gm_l0;
                            void * t396 = GM_LD(void *, (((uint8_t *)t395) + 48));
                            uint64_t t397 = GM_LD(uint64_t, ((((uint8_t *)t395) + 48) + 8));
                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t399 = gm_l15;
                            if (!((uint64_t)(t399) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 313, 27);
                            uint32_t t400 = (uint32_t)t399;
                            uint32_t r401; bool o402 = __builtin_add_overflow(t398, t400, &r401);
                            if (o402) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 313, 21);
                            uint32_t t403 = r401;
                            if ((uintptr_t)t403 >= (uintptr_t)(t397)) gm_trap_index((uintptr_t)t403, t397, gm_srcismcavhg9rl5, 313, 14);
                            uint32_t t404 = GM_LD(uint32_t, (((uint8_t *)t396) + (uintptr_t)t403 * 4));
                            gm_l40 = t404;
                            uint32_t t405 = gm_l39;
                            gm_l41 = t405;
                            uint32_t t406 = gm_l39;
                            uint32_t t407 = gm_l40;
                            uint8_t t408 = (!(t406 == t407));
                            if (t408) {
                                void * t409 = gm_l0;
                                gm_t9qkh0rsooc8d t410 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l38) + 1));
                                gm_t9qkh0rsooc8d t411 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t412 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t413 = gm_l39;
                                uint32_t t414 = gm_l40;
                                uint32_t t415 = gm_l34;
                                gm_t9qkh0rsooc8d t416;
                                GM_ST(uint8_t, ((uint8_t *)&t416 + 0), ((uint8_t)37ULL));
                                gm_tv02ib90236ti t417;
                                GM_ST(uint8_t, (uint8_t *)&t417 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t417 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t417 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 0), t416);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 1), t410);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 2), t411);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 3), t412);
                                GM_ST(uint8_t, ((uint8_t *)&t417 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 8), t413);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 12), t414);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 16), t415);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t417 + 32), ((int64_t)0LL));
                                uint32_t t418 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t409, &t417);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l41 = t418;
                                void * t419 = gm_l24;
                                uint32_t t420 = gm_l41;
                                gm_b0_1 t421 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t419, t420);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t422 = gm_l0;
                            void * t423 = GM_LD(void *, (((uint8_t *)t422) + 48));
                            uint64_t t424 = GM_LD(uint64_t, ((((uint8_t *)t422) + 48) + 8));
                            uint32_t t425 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t426 = gm_l14;
                            if (!((uint64_t)(t426) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 319, 22);
                            uint32_t t427 = (uint32_t)t426;
                            uint32_t r428; bool o429 = __builtin_add_overflow(t425, t427, &r428);
                            if (o429) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 319, 16);
                            uint32_t t430 = r428;
                            if ((uintptr_t)t430 >= (uintptr_t)(t424)) gm_trap_index((uintptr_t)t430, t424, gm_srcismcavhg9rl5, 319, 9);
                            uint32_t t431 = gm_l41;
                            GM_ST(uint32_t, (((uint8_t *)t423) + (uintptr_t)t430 * 4), t431);
                            goto gm_lb51;
                        }
gm_lb52:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 309, 5);
                    }
gm_lb51:;
                }
gm_lb50:;
                uint64_t t432 = gm_l36;
                uint64_t t433 = (uint64_t)((uint64_t)t432 + (uint64_t)((uint64_t)1ULL));
                gm_l36 = t433;
            }
        }
gm_lb48:;
    }
    {
        void * t434 = gm_l24;
        void * t435 = gm_l0;
        gm_t9qkh0rsooc8d t436 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t437 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t438 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t439 = gm_l9;
        gm_t9qkh0rsooc8d t440;
        GM_ST(uint8_t, ((uint8_t *)&t440 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t441;
        GM_ST(uint8_t, (uint8_t *)&t441 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t441 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t441 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 0), t440);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 1), t436);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 2), t437);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 3), t438);
        GM_ST(uint8_t, ((uint8_t *)&t441 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 20), t439);
        GM_ST(uint32_t, ((uint8_t *)&t441 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t441 + 32), ((int64_t)0LL));
        uint32_t t442 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t435, &t441);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t443 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t434, t442);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t444 = gm_l0;
        void * t445 = GM_LD(void *, (((uint8_t *)t444) + 88));
        uint64_t t446 = GM_LD(uint64_t, ((((uint8_t *)t444) + 88) + 8));
        uint32_t t447 = gm_l9;
        if ((uintptr_t)t447 >= (uintptr_t)(t446)) gm_trap_index((uintptr_t)t447, t446, gm_srcismcavhg9rl5, 323, 5);
        void * t448 = GM_LD(void *, ((((uint8_t *)t445) + (uintptr_t)t447 * 88) + 40));
        uint64_t t449 = GM_LD(uint64_t, (((((uint8_t *)t445) + (uintptr_t)t447 * 88) + 40) + 8));
        uint64_t t450 = gm_l14;
        if ((uintptr_t)t450 >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)t450, t449, gm_srcismcavhg9rl5, 323, 5);
        uint32_t t451 = gm_l2;
        GM_ST(uint32_t, (((uint8_t *)t448) + (uintptr_t)t450 * 4), t451);
        uint64_t t452 = gm_l15;
        gm_l42 = t452;
        void * t453 = gm_l0;
        void * t454 = GM_LD(void *, (((uint8_t *)t453) + 88));
        uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t453) + 88) + 8));
        uint32_t t456 = gm_l9;
        if ((uintptr_t)t456 >= (uintptr_t)(t455)) gm_trap_index((uintptr_t)t456, t455, gm_srcismcavhg9rl5, 325, 9);
        void * t457 = (void *)((((uint8_t *)t454) + (uintptr_t)t456 * 88) + 40);
        uint64_t t458 = gm_l42;
        uint32_t t459 = gm_f_remove_10muhi8(t457, t458);
        void * t460 = gm_l0;
        void * t461 = GM_LD(void *, (((uint8_t *)t460) + 88));
        uint64_t t462 = GM_LD(uint64_t, ((((uint8_t *)t460) + 88) + 8));
        uint32_t t463 = gm_l9;
        if ((uintptr_t)t463 >= (uintptr_t)(t462)) gm_trap_index((uintptr_t)t463, t462, gm_srcismcavhg9rl5, 326, 14);
        gm_b16_8 t464 = GM_LD(gm_b16_8, (((uint8_t *)t461) + (uintptr_t)t463 * 88));
        gm_l43 = t464;
        gm_l44 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t465 = gm_l44;
                uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                uint8_t t467 = (t465 < t466);
                if (!t467) {
                    goto gm_lb53;
                }
                {
                    void * t468 = GM_LD(void *, ((uint8_t *)&gm_l43));
                    uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                    uint64_t t470 = gm_l44;
                    {
                        {
                            uint32_t t471 = GM_LD(uint32_t, (((uint8_t *)t468) + (uintptr_t)t470 * 4));
                            gm_l45 = t471;
                            void * t472 = gm_l0;
                            void * t473 = GM_LD(void *, (((uint8_t *)t472) + 8));
                            uint64_t t474 = GM_LD(uint64_t, ((((uint8_t *)t472) + 8) + 8));
                            uint32_t t475 = gm_l45;
                            if ((uintptr_t)t475 >= (uintptr_t)(t474)) gm_trap_index((uintptr_t)t475, t474, gm_srcismcavhg9rl5, 327, 15);
                            void * t476 = (void *)(((uint8_t *)t473) + (uintptr_t)t475 * 40);
                            gm_l46 = t476;
                            void * t477 = gm_l46;
                            gm_t9qkh0rsooc8d t478 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t477));
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&t478) + 0));
                            uint8_t t480 = (uint8_t)(!(t479 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t481;
                            GM_ST(uint8_t, ((uint8_t *)&t481 + 0), ((uint8_t)7ULL));
                            if (t480) {
                                goto gm_lb53;
                            }
                            void * t482 = gm_l46;
                            uint32_t t483 = GM_LD(uint32_t, (((uint8_t *)t482) + 20));
                            uint64_t t484 = gm_l42;
                            if (!((uint64_t)(t484) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 329, 24);
                            uint32_t t485 = (uint32_t)t484;
                            uint32_t r486; bool o487 = __builtin_add_overflow(t483, t485, &r486);
                            if (o487) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 18);
                            uint32_t t488 = r486;
                            gm_l48 = t488;
                            void * t489 = gm_l46;
                            uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t489) + 20));
                            void * t491 = gm_l46;
                            uint32_t t492 = GM_LD(uint32_t, (((uint8_t *)t491) + 24));
                            uint32_t r493; bool o494 = __builtin_add_overflow(t490, t492, &r493);
                            if (o494) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 38);
                            uint32_t t495 = r493;
                            uint32_t x498 = t495;
                            uint32_t r496 = (uint32_t)(x498 - ((uint32_t)1ULL)); bool o497 = r496 > x498;
                            if (o497) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 329, 38);
                            uint32_t t499 = r496;
                            gm_l47 = t499;
                            {
                                for (;;) {
                                    uint32_t t500 = gm_l48;
                                    uint32_t t501 = gm_l47;
                                    uint8_t t502 = (t500 < t501);
                                    if (!t502) {
                                        goto gm_lb58;
                                    }
                                    {
                                        {
                                            {
                                                uint32_t t503 = gm_l48;
                                                gm_l49 = t503;
                                                void * t504 = gm_l0;
                                                void * t505 = GM_LD(void *, (((uint8_t *)t504) + 48));
                                                uint64_t t506 = GM_LD(uint64_t, ((((uint8_t *)t504) + 48) + 8));
                                                uint32_t t507 = gm_l49;
                                                if ((uintptr_t)t507 >= (uintptr_t)(t506)) gm_trap_index((uintptr_t)t507, t506, gm_srcismcavhg9rl5, 329, 54);
                                                void * t508 = gm_l0;
                                                void * t509 = GM_LD(void *, (((uint8_t *)t508) + 48));
                                                uint64_t t510 = GM_LD(uint64_t, ((((uint8_t *)t508) + 48) + 8));
                                                uint32_t t511 = gm_l49;
                                                uint32_t r512; bool o513 = __builtin_add_overflow(t511, ((uint32_t)1ULL), &r512);
                                                if (o513) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 73);
                                                uint32_t t514 = r512;
                                                if ((uintptr_t)t514 >= (uintptr_t)(t510)) gm_trap_index((uintptr_t)t514, t510, gm_srcismcavhg9rl5, 329, 66);
                                                uint32_t t515 = GM_LD(uint32_t, (((uint8_t *)t509) + (uintptr_t)t514 * 4));
                                                GM_ST(uint32_t, (((uint8_t *)t505) + (uintptr_t)t507 * 4), t515);
                                                goto gm_lb61;
                                            }
gm_lb62:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 329, 9);
                                        }
gm_lb61:;
                                    }
gm_lb60:;
                                    uint32_t t516 = gm_l48;
                                    uint32_t t517 = (uint32_t)((uint32_t)t516 + (uint32_t)((uint32_t)1ULL));
                                    gm_l48 = t517;
                                }
                            }
gm_lb58:;
                            void * t518 = gm_l46;
                            void * t519 = gm_l46;
                            uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)t519) + 24));
                            uint32_t x523 = t520;
                            uint32_t r521 = (uint32_t)(x523 - ((uint32_t)1ULL)); bool o522 = r521 > x523;
                            if (o522) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 330, 9);
                            uint32_t t524 = r521;
                            GM_ST(uint32_t, (((uint8_t *)t518) + 24), t524);
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 326, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t525 = gm_l44;
                uint64_t t526 = (uint64_t)((uint64_t)t525 + (uint64_t)((uint64_t)1ULL));
                gm_l44 = t526;
            }
        }
gm_lb53:;
    }
    {
        uint32_t t527 = gm_l10;
        uint32_t t528 = gm_l11;
        gm_tcc1rq4n1avb2 t529;
        GM_ST(uint32_t, ((uint8_t *)&t529 + 0), t527);
        GM_ST(uint32_t, ((uint8_t *)&t529 + 4), t528);
        gm_l50 = t529;
        uint32_t t530 = GM_LD(uint32_t, ((uint8_t *)&gm_l50));
        uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 4));
        gm_ts570389m931o t532;
        GM_ST(uint32_t, ((uint8_t *)&t532 + 0), t530);
        GM_ST(uint32_t, ((uint8_t *)&t532 + 4), t531);
        gm_l51 = t532;
        void * t533 = (void *)((uint8_t *)&gm_l51);
        uint64_t t534 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t535;
        GM_ST(void *, (uint8_t *)&t535, (void *)(((uint8_t *)t533 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t535 + 8, (uintptr_t)(t534));
        gm_l52 = t535;
        gm_l53 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t536 = gm_l53;
                uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                uint8_t t538 = (t536 < t537);
                if (!t538) {
                    goto gm_lb63;
                }
                {
                    void * t539 = GM_LD(void *, ((uint8_t *)&gm_l52));
                    uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                    uint64_t t541 = gm_l53;
                    {
                        {
                            uint32_t t542 = GM_LD(uint32_t, (((uint8_t *)t539) + (uintptr_t)t541 * 4));
                            gm_l54 = t542;
                            uint32_t t543 = gm_l54;
                            uint32_t t544 = gm_l2;
                            uint8_t t545 = ((t543 == t544));
                            if (t545) {
                                goto gm_lb65;
                            }
                            void * t546 = gm_l0;
                            void * t547 = GM_LD(void *, (((uint8_t *)t546) + 88));
                            uint64_t t548 = GM_LD(uint64_t, ((((uint8_t *)t546) + 88) + 8));
                            uint32_t t549 = gm_l54;
                            if ((uintptr_t)t549 >= (uintptr_t)(t548)) gm_trap_index((uintptr_t)t549, t548, gm_srcismcavhg9rl5, 334, 9);
                            void * t550 = (void *)(((uint8_t *)t547) + (uintptr_t)t549 * 88);
                            gm_f_truncate_eoppkeo(t550, ((uint64_t)0ULL));
                            void * t551 = gm_l0;
                            void * t552 = GM_LD(void *, (((uint8_t *)t551) + 88));
                            uint64_t t553 = GM_LD(uint64_t, ((((uint8_t *)t551) + 88) + 8));
                            uint32_t t554 = gm_l54;
                            if ((uintptr_t)t554 >= (uintptr_t)(t553)) gm_trap_index((uintptr_t)t554, t553, gm_srcismcavhg9rl5, 335, 9);
                            void * t555 = (void *)(((uint8_t *)t552) + (uintptr_t)t554 * 88);
                            void * t556 = gm_l0;
                            gm_t9qkh0rsooc8d t557 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t558 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t559 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            gm_t9qkh0rsooc8d t560;
                            GM_ST(uint8_t, ((uint8_t *)&t560 + 0), ((uint8_t)80ULL));
                            gm_tv02ib90236ti t561;
                            GM_ST(uint8_t, (uint8_t *)&t561 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t561 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t561 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 0), t560);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 1), t557);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 2), t558);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 3), t559);
                            GM_ST(uint8_t, ((uint8_t *)&t561 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 8), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t561 + 32), ((int64_t)0LL));
                            uint32_t t562 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t556, &t561);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t563 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t555, t562);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t564 = gm_l0;
                            void * t565 = GM_LD(void *, (((uint8_t *)t564) + 88));
                            uint64_t t566 = GM_LD(uint64_t, ((((uint8_t *)t564) + 88) + 8));
                            uint32_t t567 = gm_l54;
                            if ((uintptr_t)t567 >= (uintptr_t)(t566)) gm_trap_index((uintptr_t)t567, t566, gm_srcismcavhg9rl5, 336, 9);
                            void * t568 = (void *)((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40);
                            gm_f_clear_4s443ju(t568);
                            goto gm_lb66;
                        }
gm_lb67:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 332, 5);
                    }
gm_lb66:;
                }
gm_lb65:;
                uint64_t t569 = gm_l53;
                uint64_t t570 = (uint64_t)((uint64_t)t569 + (uint64_t)((uint64_t)1ULL));
                gm_l53 = t570;
            }
        }
gm_lb63:;
    }
    {
        {
            {
                void * t571 = gm_l0;
                void * t572 = GM_LD(void *, (((uint8_t *)t571) + 88));
                uint64_t t573 = GM_LD(uint64_t, ((((uint8_t *)t571) + 88) + 8));
                uint32_t t574 = gm_l9;
                if ((uintptr_t)t574 >= (uintptr_t)(t573)) gm_trap_index((uintptr_t)t574, t573, gm_srcismcavhg9rl5, 338, 8);
                uint64_t t575 = GM_LD(uint64_t, (((((uint8_t *)t572) + (uintptr_t)t574 * 88) + 40) + 8));
                uint8_t t576 = ((t575 == ((uint64_t)1ULL)));
                if (!t576) {
                    goto gm_lb69;
                }
                uint32_t t577 = gm_l9;
                void * t578 = gm_l0;
                void * t579 = GM_LD(void *, (((uint8_t *)t578) + 128));
                uint64_t t580 = GM_LD(uint64_t, ((((uint8_t *)t578) + 128) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t580)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t580, gm_srcismcavhg9rl5, 338, 54);
                uint32_t t581 = GM_LD(uint32_t, (((uint8_t *)t579) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint8_t t582 = (!(t577 == t581));
                if (!t582) {
                    goto gm_lb69;
                }
                void * t583 = gm_l0;
                void * t584 = GM_LD(void *, (((uint8_t *)t583) + 88));
                uint64_t t585 = GM_LD(uint64_t, ((((uint8_t *)t583) + 88) + 8));
                uint32_t t586 = gm_l9;
                if ((uintptr_t)t586 >= (uintptr_t)(t585)) gm_trap_index((uintptr_t)t586, t585, gm_srcismcavhg9rl5, 340, 18);
                gm_b16_8 t587 = GM_LD(gm_b16_8, (((uint8_t *)t584) + (uintptr_t)t586 * 88));
                gm_l55 = t587;
                gm_l56 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t588 = gm_l56;
                        uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                        uint8_t t590 = (t588 < t589);
                        if (!t590) {
                            goto gm_lb70;
                        }
                        {
                            void * t591 = GM_LD(void *, ((uint8_t *)&gm_l55));
                            uint64_t t592 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                            uint64_t t593 = gm_l56;
                            {
                                {
                                    uint32_t t594 = GM_LD(uint32_t, (((uint8_t *)t591) + (uintptr_t)t593 * 4));
                                    gm_l57 = t594;
                                    void * t595 = gm_l0;
                                    void * t596 = GM_LD(void *, (((uint8_t *)t595) + 8));
                                    uint64_t t597 = GM_LD(uint64_t, ((((uint8_t *)t595) + 8) + 8));
                                    uint32_t t598 = gm_l57;
                                    if ((uintptr_t)t598 >= (uintptr_t)(t597)) gm_trap_index((uintptr_t)t598, t597, gm_srcismcavhg9rl5, 341, 19);
                                    void * t599 = (void *)(((uint8_t *)t596) + (uintptr_t)t598 * 40);
                                    gm_l58 = t599;
                                    void * t600 = gm_l58;
                                    gm_t9qkh0rsooc8d t601 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t600));
                                    uint8_t t602 = GM_LD(uint8_t, (((uint8_t *)&t601) + 0));
                                    uint8_t t603 = (uint8_t)((t602 == ((uint8_t)7ULL)));
                                    gm_t9qkh0rsooc8d t604;
                                    GM_ST(uint8_t, ((uint8_t *)&t604 + 0), ((uint8_t)7ULL));
                                    if (t603) {
                                        void * t605 = gm_l58;
                                        void * t606 = gm_l58;
                                        gm_t9qkh0rsooc8d t607 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t606) + 1));
                                        gm_t9qkh0rsooc8d t608 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                        gm_t9qkh0rsooc8d t609 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                        void * t610 = gm_l0;
                                        void * t611 = GM_LD(void *, (((uint8_t *)t610) + 48));
                                        uint64_t t612 = GM_LD(uint64_t, ((((uint8_t *)t610) + 48) + 8));
                                        void * t613 = gm_l58;
                                        uint32_t t614 = GM_LD(uint32_t, (((uint8_t *)t613) + 20));
                                        if ((uintptr_t)t614 >= (uintptr_t)(t612)) gm_trap_index((uintptr_t)t614, t612, gm_srcismcavhg9rl5, 342, 64);
                                        uint32_t t615 = GM_LD(uint32_t, (((uint8_t *)t611) + (uintptr_t)t614 * 4));
                                        gm_t9qkh0rsooc8d t616;
                                        GM_ST(uint8_t, ((uint8_t *)&t616 + 0), ((uint8_t)8ULL));
                                        gm_tv02ib90236ti t617;
                                        GM_ST(uint8_t, (uint8_t *)&t617 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t617 + 6, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t617 + 28, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 0), t616);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 1), t607);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 2), t608);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 3), t609);
                                        GM_ST(uint8_t, ((uint8_t *)&t617 + 4), ((uint8_t)1ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 8), t615);
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 12), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 16), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 20), ((uint32_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 24), ((uint32_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&t617 + 32), ((int64_t)0LL));
                                        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t605), t617);
                                    }
                                    goto gm_lb73;
                                }
gm_lb74:;
                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 340, 9);
                            }
gm_lb73:;
                        }
gm_lb72:;
                        uint64_t t618 = gm_l56;
                        uint64_t t619 = (uint64_t)((uint64_t)t618 + (uint64_t)((uint64_t)1ULL));
                        gm_l56 = t619;
                    }
                }
gm_lb70:;
                goto gm_lb68;
            }
gm_lb69:;
        }
gm_lb68:;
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
__attribute__((aligned(4))) uint8_t gm_f_convert_branch_ndm7khd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_convert_branch_ndm7khd F;
    void * gm_l0; /* f */
    void * gm_l1; /* dom */
    uint32_t gm_l2; /* b */
    gm_b16_8 gm_l3; /* xs */
    gm_tf5srh4mp4b3i gm_l5; /* x */
    gm_tf5srh4mp4b3i gm_l6; /* y */
    uint32_t gm_l7; /* to_x */
    uint32_t gm_l8; /* to_y */
    uint32_t gm_l9; /* meet */
    uint32_t gm_l10; /* from_x */
    uint32_t gm_l11; /* from_y */
    uint64_t gm_l12; /* cost */
    gm_b16_8 gm_l13; /* ps */
    uint64_t gm_l14; /* kx */
    uint64_t gm_l15; /* ky */
    void * gm_l16; /* next */
    uint64_t gm_l17; /* n */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* v */
    void * gm_l21; /* i */
    uint32_t gm_l22; /* p */
    uint32_t gm_l23; /* q */
    void * gm_l24; /* out */
    gm_tcc1rq4n1avb2 gm_l25; /* <tmp> */
    gm_ts570389m931o gm_l26; /* <tmp> */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint32_t gm_l29; /* a */
    gm_b16_8 gm_l30; /* ys */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* v */
    uint32_t gm_l34; /* cond */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint32_t gm_l37; /* v */
    uint32_t gm_l39; /* p */
    uint32_t gm_l40; /* q */
    uint32_t gm_l41; /* s */
    uint64_t gm_l42; /* last */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint32_t gm_l45; /* v */
    void * gm_l46; /* i */
    uint32_t gm_l47; /* <tmp> */
    uint32_t gm_l48; /* <tmp> */
    uint32_t gm_l49; /* k */
    gm_tcc1rq4n1avb2 gm_l50; /* <tmp> */
    gm_ts570389m931o gm_l51; /* <tmp> */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* a */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l57; /* v */
    void * gm_l58; /* i */
    GM_STACK_CHECK(&F, 3536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    gm_tf5srh4mp4b3i gm_l70;
    gm_tf5srh4mp4b3i gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_t9805qtonbsag gm_l74;
    uint8_t gm_l75;
    gm_t9805qtonbsag gm_l76;
    uint8_t gm_l77;
    uint8_t gm_l78;
    uint8_t gm_l79;
    {
        void * t76 = gm_l0;
        void * t77 = GM_LD(void *, (((uint8_t *)t76) + 88));
        uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 88) + 8));
        uint32_t t79 = gm_l2;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcismcavhg9rl5, 251, 11);
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)t77) + (uintptr_t)t79 * 88));
        gm_l3 = t80;
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t82 = ((t81 == ((uint64_t)0ULL)));
        if (t82) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t83 = gm_l0;
        void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
        uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 8) + 8));
        void * t86 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t x91 = t88;
        uint64_t r89 = (uint64_t)(x91 - ((uint64_t)1ULL)); bool o90 = r89 > x91;
        if (o90) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 253, 19);
        uint64_t t92 = r89;
        if ((uintptr_t)t92 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t92, t87, gm_srcismcavhg9rl5, 253, 16);
        uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t92 * 4));
        if ((uintptr_t)t93 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t93, t85, gm_srcismcavhg9rl5, 253, 10);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t84) + (uintptr_t)t93 * 40), 40);
        gm_t9qkh0rsooc8d t94 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
        gm_t9qkh0rsooc8d t95;
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)73ULL));
        gm_t9qkh0rsooc8d t96;
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)74ULL));
        gm_t0am46iohlpol t97;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 0), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 1), t96);
        uint8_t t98 = 0;
        if (gm_eqskds3peaki(((uint8_t *)&t97) + 0, ((uint8_t *)&t94))) t98 = 1;
        if (gm_eqskds3peaki(((uint8_t *)&t97) + 1, ((uint8_t *)&t94))) t98 = 1;
        uint8_t t99 = (uint8_t)(!t98);
        if (t99) {
            gm_l60 = ((uint8_t)1);
        } else {
            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            uint8_t t102 = ((t100 == t101));
            gm_l60 = t102;
        }
        uint8_t t103 = gm_l60;
        if (t103) {
            gm_l59 = ((uint8_t)1);
        } else {
            void * t104 = gm_l0;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 88));
            uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 88) + 8));
            uint32_t t107 = gm_l2;
            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srcismcavhg9rl5, 254, 51);
            uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t105) + (uintptr_t)t107 * 88) + 80));
            gm_l59 = t108;
        }
        uint8_t t109 = gm_l59;
        if (t109) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t110 = gm_l0;
        uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
        gm_tf5srh4mp4b3i t112 = gm_f_arm_cost_gr4aftb(t110, t111);
        gm_l5 = t112;
        void * t113 = gm_l0;
        uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
        gm_tf5srh4mp4b3i t115 = gm_f_arm_cost_gr4aftb(t113, t114);
        gm_l6 = t115;
        {
            {
                uint8_t t116 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                if (t116) {
                    goto gm_lb2;
                }
                gm_l61 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l61 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 258, 16);
        }
gm_lb1:;
    }
    {
        uint8_t t117 = gm_l61;
        if (t117) {
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            gm_l7 = t118;
        } else {
            void * t119 = gm_l0;
            uint32_t t120 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            void * t121 = gm_f_terminator_vfgmu2g(t119, t120);
            uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)t121) + 20));
            gm_l7 = t122;
        }
        {
            {
                uint8_t t123 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (t123) {
                    goto gm_lb5;
                }
                gm_l62 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l62 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 259, 16);
        }
gm_lb4:;
        uint8_t t124 = gm_l62;
        if (t124) {
            uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            gm_l8 = t125;
        } else {
            void * t126 = gm_l0;
            uint32_t t127 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            void * t128 = gm_f_terminator_vfgmu2g(t126, t127);
            uint32_t t129 = GM_LD(uint32_t, (((uint8_t *)t128) + 20));
            gm_l8 = t129;
        }
        gm_l9 = ((uint32_t)4294967295ULL);
        uint32_t t130 = gm_l2;
        gm_l10 = t130;
        uint32_t t131 = gm_l2;
        gm_l11 = t131;
        gm_l12 = ((uint64_t)0ULL);
        {
            {
                {
                    {
                        uint8_t t132 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                        if (t132) {
                            goto gm_lb10;
                        }
                        gm_l63 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l63 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 264, 8);
                }
gm_lb9:;
                uint8_t t133 = gm_l63;
                if (!t133) {
                    goto gm_lb8;
                }
                {
                    {
                        uint8_t t134 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (t134) {
                            goto gm_lb13;
                        }
                        gm_l64 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l64 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 264, 26);
                }
gm_lb12:;
                uint8_t t135 = gm_l64;
                if (!t135) {
                    goto gm_lb8;
                }
                uint32_t t136 = gm_l7;
                uint32_t t137 = gm_l8;
                uint8_t t138 = ((t136 == t137));
                if (!t138) {
                    goto gm_lb8;
                }
                uint32_t t139 = gm_l7;
                gm_l9 = t139;
                uint32_t t140 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                gm_l10 = t140;
                uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                gm_l11 = t141;
                uint8_t t142 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                if (!t142) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 268, 16);
                uint64_t t143 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                uint8_t t144 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (!t144) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 268, 21);
                uint64_t t145 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                uint64_t r146; bool o147 = __builtin_add_overflow(t143, t145, &r146);
                if (o147) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 268, 16);
                uint64_t t148 = r146;
                gm_l12 = t148;
                goto gm_lb7;
            }
gm_lb8:;
            {
                {
                    {
                        {
                            uint8_t t149 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                            if (t149) {
                                goto gm_lb18;
                            }
                            gm_l65 = ((uint8_t)0);
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            gm_l65 = ((uint8_t)1);
                            goto gm_lb17;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 269, 15);
                    }
gm_lb17:;
                    uint8_t t150 = gm_l65;
                    if (!t150) {
                        goto gm_lb16;
                    }
                    uint32_t t151 = gm_l7;
                    uint32_t t152 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                    uint8_t t153 = ((t151 == t152));
                    if (!t153) {
                        goto gm_lb16;
                    }
                    uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                    gm_l9 = t154;
                    uint32_t t155 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                    gm_l10 = t155;
                    uint8_t t156 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                    if (!t156) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 272, 16);
                    uint64_t t157 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                    gm_l12 = t157;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    {
                        {
                            {
                                uint8_t t158 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                                if (t158) {
                                    goto gm_lb23;
                                }
                                gm_l66 = ((uint8_t)0);
                                goto gm_lb22;
                            }
gm_lb23:;
                            {
                                gm_l66 = ((uint8_t)1);
                                goto gm_lb22;
                            }
gm_lb24:;
                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 273, 15);
                        }
gm_lb22:;
                        uint8_t t159 = gm_l66;
                        if (!t159) {
                            goto gm_lb21;
                        }
                        uint32_t t160 = gm_l8;
                        uint32_t t161 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                        uint8_t t162 = ((t160 == t161));
                        if (!t162) {
                            goto gm_lb21;
                        }
                        uint32_t t163 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                        gm_l9 = t163;
                        uint32_t t164 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                        gm_l11 = t164;
                        uint8_t t165 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (!t165) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 276, 16);
                        uint64_t t166 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l12 = t166;
                        goto gm_lb20;
                    }
gm_lb21:;
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb20:;
            }
gm_lb15:;
        }
gm_lb7:;
    }
    {
        uint64_t t167 = gm_l12;
        uint8_t t168 = (t167 > ((uint64_t)3ULL));
        if (t168) {
            gm_l69 = ((uint8_t)1);
        } else {
            uint32_t t169 = gm_l9;
            uint32_t t170 = gm_l2;
            uint8_t t171 = ((t169 == t170));
            gm_l69 = t171;
        }
        uint8_t t172 = gm_l69;
        if (t172) {
            gm_l68 = ((uint8_t)1);
        } else {
            uint32_t t173 = gm_l9;
            uint32_t t174 = gm_l10;
            uint8_t t175 = ((t173 == t174));
            gm_l68 = t175;
        }
        uint8_t t176 = gm_l68;
        if (t176) {
            gm_l67 = ((uint8_t)1);
        } else {
            uint32_t t177 = gm_l9;
            uint32_t t178 = gm_l11;
            uint8_t t179 = ((t177 == t178));
            gm_l67 = t179;
        }
        uint8_t t180 = gm_l67;
        if (t180) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t181 = gm_l0;
        void * t182 = GM_LD(void *, (((uint8_t *)t181) + 88));
        uint64_t t183 = GM_LD(uint64_t, ((((uint8_t *)t181) + 88) + 8));
        uint32_t t184 = gm_l9;
        if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcismcavhg9rl5, 279, 11);
        gm_b16_8 t185 = GM_LD(gm_b16_8, ((((uint8_t *)t182) + (uintptr_t)t184 * 88) + 40));
        gm_l13 = t185;
        gm_b16_8 t186 = gm_l13;
        gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&t186));
        uint32_t t188 = gm_l10;
        gm_tf5srh4mp4b3i t189 = gm_f_index_of_41b084m(t187, t188);
        gm_l70 = t189;
        uint8_t t190 = (uint8_t)((((uint8_t *)&gm_l70))[8] != 0);
        if (t190) {
            uint64_t t191 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
            gm_l14 = t191;
        } else {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_b16_8 t192 = gm_l13;
        gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
        uint32_t t194 = gm_l11;
        gm_tf5srh4mp4b3i t195 = gm_f_index_of_41b084m(t193, t194);
        gm_l71 = t195;
        uint8_t t196 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
        if (t196) {
            uint64_t t197 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
            gm_l15 = t197;
        } else {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t198 = gm_l0;
        uint32_t t199 = gm_l9;
        void * t200 = gm_f_terminator_vfgmu2g(t198, t199);
        gm_l16 = t200;
        {
            {
                void * t201 = gm_l16;
                gm_t9qkh0rsooc8d t202 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t201));
                gm_t9qkh0rsooc8d t203;
                GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)73ULL));
                gm_t9qkh0rsooc8d t204;
                GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)74ULL));
                gm_t9qkh0rsooc8d t205;
                GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)77ULL));
                gm_tk22flr9mh3ql t206;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 0), t203);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 1), t204);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 2), t205);
                uint8_t t207 = 0;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 0, ((uint8_t *)&t202))) t207 = 1;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 1, ((uint8_t *)&t202))) t207 = 1;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 2, ((uint8_t *)&t202))) t207 = 1;
                uint8_t t208 = (uint8_t)(t207);
                if (!t208) {
                    goto gm_lb26;
                }
                void * t209 = gm_l0;
                void * t210 = gm_l1;
                uint32_t t211 = gm_l9;
                uint64_t t212 = gm_l14;
                gm_t9805qtonbsag t213 = gm_f_way_from_f1vqm5f(t209, t210, t211, t212);
                gm_l74 = t213;
                {
                    {
                        uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l74))[4] != 0);
                        if (t214) {
                            goto gm_lb28;
                        }
                        gm_l73 = ((uint8_t)0);
                        goto gm_lb27;
                    }
gm_lb28:;
                    {
                        gm_l73 = ((uint8_t)1);
                        goto gm_lb27;
                    }
gm_lb29:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 284, 47);
                }
gm_lb27:;
                uint8_t t215 = gm_l73;
                if (t215) {
                    gm_l72 = ((uint8_t)1);
                } else {
                    void * t216 = gm_l0;
                    void * t217 = gm_l1;
                    uint32_t t218 = gm_l9;
                    uint64_t t219 = gm_l15;
                    gm_t9805qtonbsag t220 = gm_f_way_from_f1vqm5f(t216, t217, t218, t219);
                    gm_l76 = t220;
                    {
                        {
                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l76))[4] != 0);
                            if (t221) {
                                goto gm_lb31;
                            }
                            gm_l75 = ((uint8_t)0);
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_l75 = ((uint8_t)1);
                            goto gm_lb30;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 284, 89);
                    }
gm_lb30:;
                    uint8_t t222 = gm_l75;
                    gm_l72 = t222;
                }
                uint8_t t223 = gm_l72;
                if (!t223) {
                    goto gm_lb26;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
gm_lb26:;
        }
gm_lb25:;
    }
    {
        gm_l17 = ((uint64_t)0ULL);
        void * t224 = gm_l0;
        void * t225 = GM_LD(void *, (((uint8_t *)t224) + 88));
        uint64_t t226 = GM_LD(uint64_t, ((((uint8_t *)t224) + 88) + 8));
        uint32_t t227 = gm_l9;
        if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srcismcavhg9rl5, 287, 14);
        gm_b16_8 t228 = GM_LD(gm_b16_8, (((uint8_t *)t225) + (uintptr_t)t227 * 88));
        gm_l18 = t228;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t229 = gm_l19;
                uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t231 = (t229 < t230);
                if (!t231) {
                    goto gm_lb33;
                }
                {
                    void * t232 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t234 = gm_l19;
                    {
                        {
                            uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                            gm_l20 = t235;
                            void * t236 = gm_l0;
                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                            uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t236) + 8) + 8));
                            uint32_t t239 = gm_l20;
                            if ((uintptr_t)t239 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t239, t238, gm_srcismcavhg9rl5, 288, 15);
                            void * t240 = (void *)(((uint8_t *)t237) + (uintptr_t)t239 * 40);
                            gm_l21 = t240;
                            void * t241 = gm_l21;
                            gm_t9qkh0rsooc8d t242 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t241));
                            uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&t242) + 0));
                            uint8_t t244 = (uint8_t)(!(t243 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t245;
                            GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)7ULL));
                            if (t244) {
                                goto gm_lb33;
                            }
                            void * t246 = gm_l0;
                            void * t247 = GM_LD(void *, (((uint8_t *)t246) + 48));
                            uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t246) + 48) + 8));
                            void * t249 = gm_l21;
                            uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t249) + 20));
                            uint64_t t251 = gm_l14;
                            if (!((uint64_t)(t251) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 290, 27);
                            uint32_t t252 = (uint32_t)t251;
                            uint32_t r253; bool o254 = __builtin_add_overflow(t250, t252, &r253);
                            if (o254) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 290, 21);
                            uint32_t t255 = r253;
                            if ((uintptr_t)t255 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t255, t248, gm_srcismcavhg9rl5, 290, 14);
                            uint32_t t256 = GM_LD(uint32_t, (((uint8_t *)t247) + (uintptr_t)t255 * 4));
                            gm_l22 = t256;
                            void * t257 = gm_l0;
                            void * t258 = GM_LD(void *, (((uint8_t *)t257) + 48));
                            uint64_t t259 = GM_LD(uint64_t, ((((uint8_t *)t257) + 48) + 8));
                            void * t260 = gm_l21;
                            uint32_t t261 = GM_LD(uint32_t, (((uint8_t *)t260) + 20));
                            uint64_t t262 = gm_l15;
                            if (!((uint64_t)(t262) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 291, 27);
                            uint32_t t263 = (uint32_t)t262;
                            uint32_t r264; bool o265 = __builtin_add_overflow(t261, t263, &r264);
                            if (o265) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 291, 21);
                            uint32_t t266 = r264;
                            if ((uintptr_t)t266 >= (uintptr_t)(t259)) gm_trap_index((uintptr_t)t266, t259, gm_srcismcavhg9rl5, 291, 14);
                            uint32_t t267 = GM_LD(uint32_t, (((uint8_t *)t258) + (uintptr_t)t266 * 4));
                            gm_l23 = t267;
                            uint32_t t268 = gm_l22;
                            uint32_t t269 = gm_l23;
                            uint8_t t270 = ((t268 == t269));
                            if (t270) {
                                goto gm_lb35;
                            }
                            uint32_t t271 = gm_l22;
                            uint8_t t272 = ((t271 == ((uint32_t)4294967295ULL)));
                            if (t272) {
                                gm_l78 = ((uint8_t)1);
                            } else {
                                uint32_t t273 = gm_l23;
                                uint8_t t274 = ((t273 == ((uint32_t)4294967295ULL)));
                                gm_l78 = t274;
                            }
                            uint8_t t275 = gm_l78;
                            if (t275) {
                                gm_l77 = ((uint8_t)1);
                            } else {
                                void * t276 = gm_l21;
                                gm_t9qkh0rsooc8d t277 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t276) + 1));
                                uint8_t t278 = gm_f_is_float_mt_r8s24bo(t277);
                                gm_l77 = t278;
                            }
                            uint8_t t279 = gm_l77;
                            if (t279) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            uint64_t t280 = gm_l17;
                            uint64_t r281; bool o282 = __builtin_add_overflow(t280, ((uint64_t)1ULL), &r281);
                            if (o282) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 294, 9);
                            uint64_t t283 = r281;
                            gm_l17 = t283;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 287, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t284 = gm_l19;
                uint64_t t285 = (uint64_t)((uint64_t)t284 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t285;
            }
        }
gm_lb33:;
    }
    {
        uint64_t t286 = gm_l17;
        uint8_t t287 = ((t286 == ((uint64_t)0ULL)));
        if (t287) {
            gm_l79 = ((uint8_t)1);
        } else {
            uint64_t t288 = gm_l17;
            uint8_t t289 = (t288 > ((uint64_t)2ULL));
            gm_l79 = t289;
        }
        uint8_t t290 = gm_l79;
        if (t290) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t291 = gm_l0;
        void * t292 = GM_LD(void *, (((uint8_t *)t291) + 88));
        uint64_t t293 = GM_LD(uint64_t, ((((uint8_t *)t291) + 88) + 8));
        uint32_t t294 = gm_l2;
        if ((uintptr_t)t294 >= (uintptr_t)(t293)) gm_trap_index((uintptr_t)t294, t293, gm_srcismcavhg9rl5, 297, 13);
        void * t295 = (void *)(((uint8_t *)t292) + (uintptr_t)t294 * 88);
        gm_l24 = t295;
        void * t296 = gm_l24;
        gm_t9805qtonbsag t297 = gm_f_pop_570g79n(t296);
        uint32_t t298 = gm_l10;
        uint32_t t299 = gm_l11;
        gm_tcc1rq4n1avb2 t300;
        GM_ST(uint32_t, ((uint8_t *)&t300 + 0), t298);
        GM_ST(uint32_t, ((uint8_t *)&t300 + 4), t299);
        gm_l25 = t300;
        uint32_t t301 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
        uint32_t t302 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
        gm_ts570389m931o t303;
        GM_ST(uint32_t, ((uint8_t *)&t303 + 0), t301);
        GM_ST(uint32_t, ((uint8_t *)&t303 + 4), t302);
        gm_l26 = t303;
        void * t304 = (void *)((uint8_t *)&gm_l26);
        uint64_t t305 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t306;
        GM_ST(void *, (uint8_t *)&t306, (void *)(((uint8_t *)t304 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t306 + 8, (uintptr_t)(t305));
        gm_l27 = t306;
        gm_l28 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t307 = gm_l28;
                uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                uint8_t t309 = (t307 < t308);
                if (!t309) {
                    goto gm_lb38;
                }
                {
                    void * t310 = GM_LD(void *, ((uint8_t *)&gm_l27));
                    uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint64_t t312 = gm_l28;
                    {
                        {
                            uint32_t t313 = GM_LD(uint32_t, (((uint8_t *)t310) + (uintptr_t)t312 * 4));
                            gm_l29 = t313;
                            uint32_t t314 = gm_l29;
                            uint32_t t315 = gm_l2;
                            uint8_t t316 = ((t314 == t315));
                            if (t316) {
                                goto gm_lb40;
                            }
                            void * t317 = gm_l0;
                            void * t318 = GM_LD(void *, (((uint8_t *)t317) + 88));
                            uint64_t t319 = GM_LD(uint64_t, ((((uint8_t *)t317) + 88) + 8));
                            uint32_t t320 = gm_l29;
                            if ((uintptr_t)t320 >= (uintptr_t)(t319)) gm_trap_index((uintptr_t)t320, t319, gm_srcismcavhg9rl5, 301, 15);
                            gm_b16_8 t321 = GM_LD(gm_b16_8, (((uint8_t *)t318) + (uintptr_t)t320 * 88));
                            gm_l30 = t321;
                            void * t322 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t x327 = t324;
                            uint64_t r325 = (uint64_t)(x327 - ((uint64_t)1ULL)); bool o326 = r325 > x327;
                            if (o326) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 302, 23);
                            uint64_t t328 = r325;
                            uint64_t t329 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t330 = (uintptr_t)t328;
                            if (t329 > t330 || t330 > (uintptr_t)t323) gm_trap_slice(t329, t330, t323, gm_srcismcavhg9rl5, 302, 18);
                            uint64_t t331 = ((uintptr_t)t328) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t332;
                            GM_ST(void *, (uint8_t *)&t332, (void *)(((uint8_t *)t322 + (uintptr_t)((uint64_t)0ULL) * 4)));
                            GM_ST(uintptr_t, (uint8_t *)&t332 + 8, (uintptr_t)(t331));
                            gm_l31 = t332;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t333 = gm_l32;
                                    uint64_t t334 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t335 = (t333 < t334);
                                    if (!t335) {
                                        goto gm_lb43;
                                    }
                                    {
                                        void * t336 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t338 = gm_l32;
                                        {
                                            {
                                                uint32_t t339 = GM_LD(uint32_t, (((uint8_t *)t336) + (uintptr_t)t338 * 4));
                                                gm_l33 = t339;
                                                void * t340 = gm_l24;
                                                uint32_t t341 = gm_l33;
                                                gm_b0_1 t342 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t340, t341);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb46;
                                            }
gm_lb47:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 302, 9);
                                        }
gm_lb46:;
                                    }
gm_lb45:;
                                    uint64_t t343 = gm_l32;
                                    uint64_t t344 = (uint64_t)((uint64_t)t343 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t344;
                                }
                            }
gm_lb43:;
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 299, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t345 = gm_l28;
                uint64_t t346 = (uint64_t)((uint64_t)t345 + (uint64_t)((uint64_t)1ULL));
                gm_l28 = t346;
            }
        }
gm_lb38:;
    }
    {
        uint32_t t347 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
        gm_l34 = t347;
        gm_t9qkh0rsooc8d t348 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
        uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&t348) + 0));
        uint8_t t350 = (uint8_t)((t349 == ((uint8_t)74ULL)));
        gm_t9qkh0rsooc8d t351;
        GM_ST(uint8_t, ((uint8_t *)&t351 + 0), ((uint8_t)74ULL));
        if (t350) {
            void * t352 = gm_l0;
            gm_t9qkh0rsooc8d t353 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
            gm_t9qkh0rsooc8d t354 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
            gm_t9qkh0rsooc8d t355 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
            uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            int64_t t358 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
            gm_t9qkh0rsooc8d t359;
            GM_ST(uint8_t, ((uint8_t *)&t359 + 0), ((uint8_t)35ULL));
            gm_tv02ib90236ti t360;
            GM_ST(uint8_t, (uint8_t *)&t360 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t360 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t360 + 28, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 0), t359);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 1), t353);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 2), t354);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 3), t355);
            GM_ST(uint8_t, ((uint8_t *)&t360 + 4), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 8), t356);
            GM_ST(uint32_t, ((uint8_t *)&t360 + 12), t357);
            GM_ST(uint32_t, ((uint8_t *)&t360 + 16), ((uint32_t)4294967295ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 20), ((uint32_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 24), ((uint32_t)0ULL));
            GM_ST(int64_t, ((uint8_t *)&t360 + 32), t358);
            uint32_t t361 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t352, &t360);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l34 = t361;
            void * t362 = gm_l24;
            uint32_t t363 = gm_l34;
            gm_b0_1 t364 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t362, t363);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t365 = gm_l0;
        void * t366 = GM_LD(void *, (((uint8_t *)t365) + 88));
        uint64_t t367 = GM_LD(uint64_t, ((((uint8_t *)t365) + 88) + 8));
        uint32_t t368 = gm_l9;
        if ((uintptr_t)t368 >= (uintptr_t)(t367)) gm_trap_index((uintptr_t)t368, t367, gm_srcismcavhg9rl5, 309, 14);
        gm_b16_8 t369 = GM_LD(gm_b16_8, (((uint8_t *)t366) + (uintptr_t)t368 * 88));
        gm_l35 = t369;
        gm_l36 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t370 = gm_l36;
                uint64_t t371 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                uint8_t t372 = (t370 < t371);
                if (!t372) {
                    goto gm_lb48;
                }
                {
                    void * t373 = GM_LD(void *, ((uint8_t *)&gm_l35));
                    uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                    uint64_t t375 = gm_l36;
                    {
                        {
                            uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t373) + (uintptr_t)t375 * 4));
                            gm_l37 = t376;
                            void * t377 = gm_l0;
                            void * t378 = GM_LD(void *, (((uint8_t *)t377) + 8));
                            uint64_t t379 = GM_LD(uint64_t, ((((uint8_t *)t377) + 8) + 8));
                            uint32_t t380 = gm_l37;
                            if ((uintptr_t)t380 >= (uintptr_t)(t379)) gm_trap_index((uintptr_t)t380, t379, gm_srcismcavhg9rl5, 310, 14);
                            memmove(((uint8_t *)&F.l38), (((uint8_t *)t378) + (uintptr_t)t380 * 40), 40);
                            gm_t9qkh0rsooc8d t381 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l38));
                            uint8_t t382 = GM_LD(uint8_t, (((uint8_t *)&t381) + 0));
                            uint8_t t383 = (uint8_t)(!(t382 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t384;
                            GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)7ULL));
                            if (t383) {
                                goto gm_lb48;
                            }
                            void * t385 = gm_l0;
                            void * t386 = GM_LD(void *, (((uint8_t *)t385) + 48));
                            uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t385) + 48) + 8));
                            uint32_t t388 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t389 = gm_l14;
                            if (!((uint64_t)(t389) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 312, 27);
                            uint32_t t390 = (uint32_t)t389;
                            uint32_t r391; bool o392 = __builtin_add_overflow(t388, t390, &r391);
                            if (o392) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 312, 21);
                            uint32_t t393 = r391;
                            if ((uintptr_t)t393 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t393, t387, gm_srcismcavhg9rl5, 312, 14);
                            uint32_t t394 = GM_LD(uint32_t, (((uint8_t *)t386) + (uintptr_t)t393 * 4));
                            gm_l39 = t394;
                            void * t395 = gm_l0;
                            void * t396 = GM_LD(void *, (((uint8_t *)t395) + 48));
                            uint64_t t397 = GM_LD(uint64_t, ((((uint8_t *)t395) + 48) + 8));
                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t399 = gm_l15;
                            if (!((uint64_t)(t399) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 313, 27);
                            uint32_t t400 = (uint32_t)t399;
                            uint32_t r401; bool o402 = __builtin_add_overflow(t398, t400, &r401);
                            if (o402) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 313, 21);
                            uint32_t t403 = r401;
                            if ((uintptr_t)t403 >= (uintptr_t)(t397)) gm_trap_index((uintptr_t)t403, t397, gm_srcismcavhg9rl5, 313, 14);
                            uint32_t t404 = GM_LD(uint32_t, (((uint8_t *)t396) + (uintptr_t)t403 * 4));
                            gm_l40 = t404;
                            uint32_t t405 = gm_l39;
                            gm_l41 = t405;
                            uint32_t t406 = gm_l39;
                            uint32_t t407 = gm_l40;
                            uint8_t t408 = (!(t406 == t407));
                            if (t408) {
                                void * t409 = gm_l0;
                                gm_t9qkh0rsooc8d t410 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l38) + 1));
                                gm_t9qkh0rsooc8d t411 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t412 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t413 = gm_l39;
                                uint32_t t414 = gm_l40;
                                uint32_t t415 = gm_l34;
                                gm_t9qkh0rsooc8d t416;
                                GM_ST(uint8_t, ((uint8_t *)&t416 + 0), ((uint8_t)37ULL));
                                gm_tv02ib90236ti t417;
                                GM_ST(uint8_t, (uint8_t *)&t417 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t417 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t417 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 0), t416);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 1), t410);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 2), t411);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 3), t412);
                                GM_ST(uint8_t, ((uint8_t *)&t417 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 8), t413);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 12), t414);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 16), t415);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t417 + 32), ((int64_t)0LL));
                                uint32_t t418 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t409, &t417);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l41 = t418;
                                void * t419 = gm_l24;
                                uint32_t t420 = gm_l41;
                                gm_b0_1 t421 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t419, t420);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t422 = gm_l0;
                            void * t423 = GM_LD(void *, (((uint8_t *)t422) + 48));
                            uint64_t t424 = GM_LD(uint64_t, ((((uint8_t *)t422) + 48) + 8));
                            uint32_t t425 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t426 = gm_l14;
                            if (!((uint64_t)(t426) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 319, 22);
                            uint32_t t427 = (uint32_t)t426;
                            uint32_t r428; bool o429 = __builtin_add_overflow(t425, t427, &r428);
                            if (o429) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 319, 16);
                            uint32_t t430 = r428;
                            if ((uintptr_t)t430 >= (uintptr_t)(t424)) gm_trap_index((uintptr_t)t430, t424, gm_srcismcavhg9rl5, 319, 9);
                            uint32_t t431 = gm_l41;
                            GM_ST(uint32_t, (((uint8_t *)t423) + (uintptr_t)t430 * 4), t431);
                            goto gm_lb51;
                        }
gm_lb52:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 309, 5);
                    }
gm_lb51:;
                }
gm_lb50:;
                uint64_t t432 = gm_l36;
                uint64_t t433 = (uint64_t)((uint64_t)t432 + (uint64_t)((uint64_t)1ULL));
                gm_l36 = t433;
            }
        }
gm_lb48:;
    }
    {
        void * t434 = gm_l24;
        void * t435 = gm_l0;
        gm_t9qkh0rsooc8d t436 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t437 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t438 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t439 = gm_l9;
        gm_t9qkh0rsooc8d t440;
        GM_ST(uint8_t, ((uint8_t *)&t440 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t441;
        GM_ST(uint8_t, (uint8_t *)&t441 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t441 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t441 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 0), t440);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 1), t436);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 2), t437);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 3), t438);
        GM_ST(uint8_t, ((uint8_t *)&t441 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 20), t439);
        GM_ST(uint32_t, ((uint8_t *)&t441 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t441 + 32), ((int64_t)0LL));
        uint32_t t442 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t435, &t441);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t443 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t434, t442);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t444 = gm_l0;
        void * t445 = GM_LD(void *, (((uint8_t *)t444) + 88));
        uint64_t t446 = GM_LD(uint64_t, ((((uint8_t *)t444) + 88) + 8));
        uint32_t t447 = gm_l9;
        if ((uintptr_t)t447 >= (uintptr_t)(t446)) gm_trap_index((uintptr_t)t447, t446, gm_srcismcavhg9rl5, 323, 5);
        void * t448 = GM_LD(void *, ((((uint8_t *)t445) + (uintptr_t)t447 * 88) + 40));
        uint64_t t449 = GM_LD(uint64_t, (((((uint8_t *)t445) + (uintptr_t)t447 * 88) + 40) + 8));
        uint64_t t450 = gm_l14;
        if ((uintptr_t)t450 >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)t450, t449, gm_srcismcavhg9rl5, 323, 5);
        uint32_t t451 = gm_l2;
        GM_ST(uint32_t, (((uint8_t *)t448) + (uintptr_t)t450 * 4), t451);
        uint64_t t452 = gm_l15;
        gm_l42 = t452;
        void * t453 = gm_l0;
        void * t454 = GM_LD(void *, (((uint8_t *)t453) + 88));
        uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t453) + 88) + 8));
        uint32_t t456 = gm_l9;
        if ((uintptr_t)t456 >= (uintptr_t)(t455)) gm_trap_index((uintptr_t)t456, t455, gm_srcismcavhg9rl5, 325, 9);
        void * t457 = (void *)((((uint8_t *)t454) + (uintptr_t)t456 * 88) + 40);
        uint64_t t458 = gm_l42;
        uint32_t t459 = gm_f_remove_10muhi8(t457, t458);
        void * t460 = gm_l0;
        void * t461 = GM_LD(void *, (((uint8_t *)t460) + 88));
        uint64_t t462 = GM_LD(uint64_t, ((((uint8_t *)t460) + 88) + 8));
        uint32_t t463 = gm_l9;
        if ((uintptr_t)t463 >= (uintptr_t)(t462)) gm_trap_index((uintptr_t)t463, t462, gm_srcismcavhg9rl5, 326, 14);
        gm_b16_8 t464 = GM_LD(gm_b16_8, (((uint8_t *)t461) + (uintptr_t)t463 * 88));
        gm_l43 = t464;
        gm_l44 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t465 = gm_l44;
                uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                uint8_t t467 = (t465 < t466);
                if (!t467) {
                    goto gm_lb53;
                }
                {
                    void * t468 = GM_LD(void *, ((uint8_t *)&gm_l43));
                    uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                    uint64_t t470 = gm_l44;
                    {
                        {
                            uint32_t t471 = GM_LD(uint32_t, (((uint8_t *)t468) + (uintptr_t)t470 * 4));
                            gm_l45 = t471;
                            void * t472 = gm_l0;
                            void * t473 = GM_LD(void *, (((uint8_t *)t472) + 8));
                            uint64_t t474 = GM_LD(uint64_t, ((((uint8_t *)t472) + 8) + 8));
                            uint32_t t475 = gm_l45;
                            if ((uintptr_t)t475 >= (uintptr_t)(t474)) gm_trap_index((uintptr_t)t475, t474, gm_srcismcavhg9rl5, 327, 15);
                            void * t476 = (void *)(((uint8_t *)t473) + (uintptr_t)t475 * 40);
                            gm_l46 = t476;
                            void * t477 = gm_l46;
                            gm_t9qkh0rsooc8d t478 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t477));
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&t478) + 0));
                            uint8_t t480 = (uint8_t)(!(t479 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t481;
                            GM_ST(uint8_t, ((uint8_t *)&t481 + 0), ((uint8_t)7ULL));
                            if (t480) {
                                goto gm_lb53;
                            }
                            void * t482 = gm_l46;
                            uint32_t t483 = GM_LD(uint32_t, (((uint8_t *)t482) + 20));
                            uint64_t t484 = gm_l42;
                            if (!((uint64_t)(t484) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 329, 24);
                            uint32_t t485 = (uint32_t)t484;
                            uint32_t r486; bool o487 = __builtin_add_overflow(t483, t485, &r486);
                            if (o487) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 18);
                            uint32_t t488 = r486;
                            gm_l48 = t488;
                            void * t489 = gm_l46;
                            uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t489) + 20));
                            void * t491 = gm_l46;
                            uint32_t t492 = GM_LD(uint32_t, (((uint8_t *)t491) + 24));
                            uint32_t r493; bool o494 = __builtin_add_overflow(t490, t492, &r493);
                            if (o494) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 38);
                            uint32_t t495 = r493;
                            uint32_t x498 = t495;
                            uint32_t r496 = (uint32_t)(x498 - ((uint32_t)1ULL)); bool o497 = r496 > x498;
                            if (o497) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 329, 38);
                            uint32_t t499 = r496;
                            gm_l47 = t499;
                            {
                                for (;;) {
                                    uint32_t t500 = gm_l48;
                                    uint32_t t501 = gm_l47;
                                    uint8_t t502 = (t500 < t501);
                                    if (!t502) {
                                        goto gm_lb58;
                                    }
                                    {
                                        {
                                            {
                                                uint32_t t503 = gm_l48;
                                                gm_l49 = t503;
                                                void * t504 = gm_l0;
                                                void * t505 = GM_LD(void *, (((uint8_t *)t504) + 48));
                                                uint64_t t506 = GM_LD(uint64_t, ((((uint8_t *)t504) + 48) + 8));
                                                uint32_t t507 = gm_l49;
                                                if ((uintptr_t)t507 >= (uintptr_t)(t506)) gm_trap_index((uintptr_t)t507, t506, gm_srcismcavhg9rl5, 329, 54);
                                                void * t508 = gm_l0;
                                                void * t509 = GM_LD(void *, (((uint8_t *)t508) + 48));
                                                uint64_t t510 = GM_LD(uint64_t, ((((uint8_t *)t508) + 48) + 8));
                                                uint32_t t511 = gm_l49;
                                                uint32_t r512; bool o513 = __builtin_add_overflow(t511, ((uint32_t)1ULL), &r512);
                                                if (o513) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 73);
                                                uint32_t t514 = r512;
                                                if ((uintptr_t)t514 >= (uintptr_t)(t510)) gm_trap_index((uintptr_t)t514, t510, gm_srcismcavhg9rl5, 329, 66);
                                                uint32_t t515 = GM_LD(uint32_t, (((uint8_t *)t509) + (uintptr_t)t514 * 4));
                                                GM_ST(uint32_t, (((uint8_t *)t505) + (uintptr_t)t507 * 4), t515);
                                                goto gm_lb61;
                                            }
gm_lb62:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 329, 9);
                                        }
gm_lb61:;
                                    }
gm_lb60:;
                                    uint32_t t516 = gm_l48;
                                    uint32_t t517 = (uint32_t)((uint32_t)t516 + (uint32_t)((uint32_t)1ULL));
                                    gm_l48 = t517;
                                }
                            }
gm_lb58:;
                            void * t518 = gm_l46;
                            void * t519 = gm_l46;
                            uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)t519) + 24));
                            uint32_t x523 = t520;
                            uint32_t r521 = (uint32_t)(x523 - ((uint32_t)1ULL)); bool o522 = r521 > x523;
                            if (o522) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 330, 9);
                            uint32_t t524 = r521;
                            GM_ST(uint32_t, (((uint8_t *)t518) + 24), t524);
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 326, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t525 = gm_l44;
                uint64_t t526 = (uint64_t)((uint64_t)t525 + (uint64_t)((uint64_t)1ULL));
                gm_l44 = t526;
            }
        }
gm_lb53:;
    }
    {
        uint32_t t527 = gm_l10;
        uint32_t t528 = gm_l11;
        gm_tcc1rq4n1avb2 t529;
        GM_ST(uint32_t, ((uint8_t *)&t529 + 0), t527);
        GM_ST(uint32_t, ((uint8_t *)&t529 + 4), t528);
        gm_l50 = t529;
        uint32_t t530 = GM_LD(uint32_t, ((uint8_t *)&gm_l50));
        uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 4));
        gm_ts570389m931o t532;
        GM_ST(uint32_t, ((uint8_t *)&t532 + 0), t530);
        GM_ST(uint32_t, ((uint8_t *)&t532 + 4), t531);
        gm_l51 = t532;
        void * t533 = (void *)((uint8_t *)&gm_l51);
        uint64_t t534 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t535;
        GM_ST(void *, (uint8_t *)&t535, (void *)(((uint8_t *)t533 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t535 + 8, (uintptr_t)(t534));
        gm_l52 = t535;
        gm_l53 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t536 = gm_l53;
                uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                uint8_t t538 = (t536 < t537);
                if (!t538) {
                    goto gm_lb63;
                }
                {
                    void * t539 = GM_LD(void *, ((uint8_t *)&gm_l52));
                    uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                    uint64_t t541 = gm_l53;
                    {
                        {
                            uint32_t t542 = GM_LD(uint32_t, (((uint8_t *)t539) + (uintptr_t)t541 * 4));
                            gm_l54 = t542;
                            uint32_t t543 = gm_l54;
                            uint32_t t544 = gm_l2;
                            uint8_t t545 = ((t543 == t544));
                            if (t545) {
                                goto gm_lb65;
                            }
                            void * t546 = gm_l0;
                            void * t547 = GM_LD(void *, (((uint8_t *)t546) + 88));
                            uint64_t t548 = GM_LD(uint64_t, ((((uint8_t *)t546) + 88) + 8));
                            uint32_t t549 = gm_l54;
                            if ((uintptr_t)t549 >= (uintptr_t)(t548)) gm_trap_index((uintptr_t)t549, t548, gm_srcismcavhg9rl5, 334, 9);
                            void * t550 = (void *)(((uint8_t *)t547) + (uintptr_t)t549 * 88);
                            gm_f_truncate_eoppkeo(t550, ((uint64_t)0ULL));
                            void * t551 = gm_l0;
                            void * t552 = GM_LD(void *, (((uint8_t *)t551) + 88));
                            uint64_t t553 = GM_LD(uint64_t, ((((uint8_t *)t551) + 88) + 8));
                            uint32_t t554 = gm_l54;
                            if ((uintptr_t)t554 >= (uintptr_t)(t553)) gm_trap_index((uintptr_t)t554, t553, gm_srcismcavhg9rl5, 335, 9);
                            void * t555 = (void *)(((uint8_t *)t552) + (uintptr_t)t554 * 88);
                            void * t556 = gm_l0;
                            gm_t9qkh0rsooc8d t557 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t558 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t559 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            gm_t9qkh0rsooc8d t560;
                            GM_ST(uint8_t, ((uint8_t *)&t560 + 0), ((uint8_t)80ULL));
                            gm_tv02ib90236ti t561;
                            GM_ST(uint8_t, (uint8_t *)&t561 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t561 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t561 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 0), t560);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 1), t557);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 2), t558);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 3), t559);
                            GM_ST(uint8_t, ((uint8_t *)&t561 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 8), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t561 + 32), ((int64_t)0LL));
                            uint32_t t562 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t556, &t561);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t563 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t555, t562);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t564 = gm_l0;
                            void * t565 = GM_LD(void *, (((uint8_t *)t564) + 88));
                            uint64_t t566 = GM_LD(uint64_t, ((((uint8_t *)t564) + 88) + 8));
                            uint32_t t567 = gm_l54;
                            if ((uintptr_t)t567 >= (uintptr_t)(t566)) gm_trap_index((uintptr_t)t567, t566, gm_srcismcavhg9rl5, 336, 9);
                            void * t568 = (void *)((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40);
                            gm_f_clear_4s443ju(t568);
                            goto gm_lb66;
                        }
gm_lb67:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 332, 5);
                    }
gm_lb66:;
                }
gm_lb65:;
                uint64_t t569 = gm_l53;
                uint64_t t570 = (uint64_t)((uint64_t)t569 + (uint64_t)((uint64_t)1ULL));
                gm_l53 = t570;
            }
        }
gm_lb63:;
    }
    {
        {
            {
                void * t571 = gm_l0;
                void * t572 = GM_LD(void *, (((uint8_t *)t571) + 88));
                uint64_t t573 = GM_LD(uint64_t, ((((uint8_t *)t571) + 88) + 8));
                uint32_t t574 = gm_l9;
                if ((uintptr_t)t574 >= (uintptr_t)(t573)) gm_trap_index((uintptr_t)t574, t573, gm_srcismcavhg9rl5, 338, 8);
                uint64_t t575 = GM_LD(uint64_t, (((((uint8_t *)t572) + (uintptr_t)t574 * 88) + 40) + 8));
                uint8_t t576 = ((t575 == ((uint64_t)1ULL)));
                if (!t576) {
                    goto gm_lb69;
                }
                uint32_t t577 = gm_l9;
                void * t578 = gm_l0;
                void * t579 = GM_LD(void *, (((uint8_t *)t578) + 128));
                uint64_t t580 = GM_LD(uint64_t, ((((uint8_t *)t578) + 128) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t580)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t580, gm_srcismcavhg9rl5, 338, 54);
                uint32_t t581 = GM_LD(uint32_t, (((uint8_t *)t579) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint8_t t582 = (!(t577 == t581));
                if (!t582) {
                    goto gm_lb69;
                }
                void * t583 = gm_l0;
                void * t584 = GM_LD(void *, (((uint8_t *)t583) + 88));
                uint64_t t585 = GM_LD(uint64_t, ((((uint8_t *)t583) + 88) + 8));
                uint32_t t586 = gm_l9;
                if ((uintptr_t)t586 >= (uintptr_t)(t585)) gm_trap_index((uintptr_t)t586, t585, gm_srcismcavhg9rl5, 340, 18);
                gm_b16_8 t587 = GM_LD(gm_b16_8, (((uint8_t *)t584) + (uintptr_t)t586 * 88));
                gm_l55 = t587;
                gm_l56 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t588 = gm_l56;
                        uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                        uint8_t t590 = (t588 < t589);
                        if (!t590) {
                            goto gm_lb70;
                        }
                        {
                            void * t591 = GM_LD(void *, ((uint8_t *)&gm_l55));
                            uint64_t t592 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                            uint64_t t593 = gm_l56;
                            {
                                {
                                    uint32_t t594 = GM_LD(uint32_t, (((uint8_t *)t591) + (uintptr_t)t593 * 4));
                                    gm_l57 = t594;
                                    void * t595 = gm_l0;
                                    void * t596 = GM_LD(void *, (((uint8_t *)t595) + 8));
                                    uint64_t t597 = GM_LD(uint64_t, ((((uint8_t *)t595) + 8) + 8));
                                    uint32_t t598 = gm_l57;
                                    if ((uintptr_t)t598 >= (uintptr_t)(t597)) gm_trap_index((uintptr_t)t598, t597, gm_srcismcavhg9rl5, 341, 19);
                                    void * t599 = (void *)(((uint8_t *)t596) + (uintptr_t)t598 * 40);
                                    gm_l58 = t599;
                                    void * t600 = gm_l58;
                                    gm_t9qkh0rsooc8d t601 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t600));
                                    uint8_t t602 = GM_LD(uint8_t, (((uint8_t *)&t601) + 0));
                                    uint8_t t603 = (uint8_t)((t602 == ((uint8_t)7ULL)));
                                    gm_t9qkh0rsooc8d t604;
                                    GM_ST(uint8_t, ((uint8_t *)&t604 + 0), ((uint8_t)7ULL));
                                    if (t603) {
                                        void * t605 = gm_l58;
                                        void * t606 = gm_l58;
                                        gm_t9qkh0rsooc8d t607 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t606) + 1));
                                        gm_t9qkh0rsooc8d t608 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                        gm_t9qkh0rsooc8d t609 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                        void * t610 = gm_l0;
                                        void * t611 = GM_LD(void *, (((uint8_t *)t610) + 48));
                                        uint64_t t612 = GM_LD(uint64_t, ((((uint8_t *)t610) + 48) + 8));
                                        void * t613 = gm_l58;
                                        uint32_t t614 = GM_LD(uint32_t, (((uint8_t *)t613) + 20));
                                        if ((uintptr_t)t614 >= (uintptr_t)(t612)) gm_trap_index((uintptr_t)t614, t612, gm_srcismcavhg9rl5, 342, 64);
                                        uint32_t t615 = GM_LD(uint32_t, (((uint8_t *)t611) + (uintptr_t)t614 * 4));
                                        gm_t9qkh0rsooc8d t616;
                                        GM_ST(uint8_t, ((uint8_t *)&t616 + 0), ((uint8_t)8ULL));
                                        gm_tv02ib90236ti t617;
                                        GM_ST(uint8_t, (uint8_t *)&t617 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t617 + 6, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t617 + 28, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 0), t616);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 1), t607);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 2), t608);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 3), t609);
                                        GM_ST(uint8_t, ((uint8_t *)&t617 + 4), ((uint8_t)1ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 8), t615);
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 12), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 16), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 20), ((uint32_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 24), ((uint32_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&t617 + 32), ((int64_t)0LL));
                                        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t605), t617);
                                    }
                                    goto gm_lb73;
                                }
gm_lb74:;
                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 340, 9);
                            }
gm_lb73:;
                        }
gm_lb72:;
                        uint64_t t618 = gm_l56;
                        uint64_t t619 = (uint64_t)((uint64_t)t618 + (uint64_t)((uint64_t)1ULL));
                        gm_l56 = t619;
                    }
                }
gm_lb70:;
                goto gm_lb68;
            }
gm_lb69:;
        }
gm_lb68:;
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
__attribute__((aligned(4))) uint8_t gm_f_convert_branch_ndm7khd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_convert_branch_ndm7khd F;
    void * gm_l0; /* f */
    void * gm_l1; /* dom */
    uint32_t gm_l2; /* b */
    gm_b16_8 gm_l3; /* xs */
    gm_tf5srh4mp4b3i gm_l5; /* x */
    gm_tf5srh4mp4b3i gm_l6; /* y */
    uint32_t gm_l7; /* to_x */
    uint32_t gm_l8; /* to_y */
    uint32_t gm_l9; /* meet */
    uint32_t gm_l10; /* from_x */
    uint32_t gm_l11; /* from_y */
    uint64_t gm_l12; /* cost */
    gm_b16_8 gm_l13; /* ps */
    uint64_t gm_l14; /* kx */
    uint64_t gm_l15; /* ky */
    void * gm_l16; /* next */
    uint64_t gm_l17; /* n */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* v */
    void * gm_l21; /* i */
    uint32_t gm_l22; /* p */
    uint32_t gm_l23; /* q */
    void * gm_l24; /* out */
    gm_tcc1rq4n1avb2 gm_l25; /* <tmp> */
    gm_ts570389m931o gm_l26; /* <tmp> */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint32_t gm_l29; /* a */
    gm_b16_8 gm_l30; /* ys */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* v */
    uint32_t gm_l34; /* cond */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint32_t gm_l37; /* v */
    uint32_t gm_l39; /* p */
    uint32_t gm_l40; /* q */
    uint32_t gm_l41; /* s */
    uint64_t gm_l42; /* last */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint32_t gm_l45; /* v */
    void * gm_l46; /* i */
    uint32_t gm_l47; /* <tmp> */
    uint32_t gm_l48; /* <tmp> */
    uint32_t gm_l49; /* k */
    gm_tcc1rq4n1avb2 gm_l50; /* <tmp> */
    gm_ts570389m931o gm_l51; /* <tmp> */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* a */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l57; /* v */
    void * gm_l58; /* i */
    GM_STACK_CHECK(&F, 3536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    gm_tf5srh4mp4b3i gm_l70;
    gm_tf5srh4mp4b3i gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_t9805qtonbsag gm_l74;
    uint8_t gm_l75;
    gm_t9805qtonbsag gm_l76;
    uint8_t gm_l77;
    uint8_t gm_l78;
    uint8_t gm_l79;
    {
        void * t76 = gm_l0;
        void * t77 = GM_LD(void *, (((uint8_t *)t76) + 88));
        uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 88) + 8));
        uint32_t t79 = gm_l2;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcismcavhg9rl5, 251, 11);
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)t77) + (uintptr_t)t79 * 88));
        gm_l3 = t80;
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t82 = ((t81 == ((uint64_t)0ULL)));
        if (t82) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t83 = gm_l0;
        void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
        uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 8) + 8));
        void * t86 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t x91 = t88;
        uint64_t r89 = (uint64_t)(x91 - ((uint64_t)1ULL)); bool o90 = r89 > x91;
        if (o90) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 253, 19);
        uint64_t t92 = r89;
        if ((uintptr_t)t92 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t92, t87, gm_srcismcavhg9rl5, 253, 16);
        uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t92 * 4));
        if ((uintptr_t)t93 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t93, t85, gm_srcismcavhg9rl5, 253, 10);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t84) + (uintptr_t)t93 * 40), 40);
        gm_t9qkh0rsooc8d t94 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
        gm_t9qkh0rsooc8d t95;
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)73ULL));
        gm_t9qkh0rsooc8d t96;
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)74ULL));
        gm_t0am46iohlpol t97;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 0), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 1), t96);
        uint8_t t98 = 0;
        if (gm_eqskds3peaki(((uint8_t *)&t97) + 0, ((uint8_t *)&t94))) t98 = 1;
        if (gm_eqskds3peaki(((uint8_t *)&t97) + 1, ((uint8_t *)&t94))) t98 = 1;
        uint8_t t99 = (uint8_t)(!t98);
        if (t99) {
            gm_l60 = ((uint8_t)1);
        } else {
            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            uint8_t t102 = ((t100 == t101));
            gm_l60 = t102;
        }
        uint8_t t103 = gm_l60;
        if (t103) {
            gm_l59 = ((uint8_t)1);
        } else {
            void * t104 = gm_l0;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 88));
            uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 88) + 8));
            uint32_t t107 = gm_l2;
            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srcismcavhg9rl5, 254, 51);
            uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t105) + (uintptr_t)t107 * 88) + 80));
            gm_l59 = t108;
        }
        uint8_t t109 = gm_l59;
        if (t109) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t110 = gm_l0;
        uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
        gm_tf5srh4mp4b3i t112 = gm_f_arm_cost_gr4aftb(t110, t111);
        gm_l5 = t112;
        void * t113 = gm_l0;
        uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
        gm_tf5srh4mp4b3i t115 = gm_f_arm_cost_gr4aftb(t113, t114);
        gm_l6 = t115;
        {
            {
                uint8_t t116 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                if (t116) {
                    goto gm_lb2;
                }
                gm_l61 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l61 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 258, 16);
        }
gm_lb1:;
    }
    {
        uint8_t t117 = gm_l61;
        if (t117) {
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            gm_l7 = t118;
        } else {
            void * t119 = gm_l0;
            uint32_t t120 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
            void * t121 = gm_f_terminator_vfgmu2g(t119, t120);
            uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)t121) + 20));
            gm_l7 = t122;
        }
        {
            {
                uint8_t t123 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (t123) {
                    goto gm_lb5;
                }
                gm_l62 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l62 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 259, 16);
        }
gm_lb4:;
        uint8_t t124 = gm_l62;
        if (t124) {
            uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            gm_l8 = t125;
        } else {
            void * t126 = gm_l0;
            uint32_t t127 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
            void * t128 = gm_f_terminator_vfgmu2g(t126, t127);
            uint32_t t129 = GM_LD(uint32_t, (((uint8_t *)t128) + 20));
            gm_l8 = t129;
        }
        gm_l9 = ((uint32_t)4294967295ULL);
        uint32_t t130 = gm_l2;
        gm_l10 = t130;
        uint32_t t131 = gm_l2;
        gm_l11 = t131;
        gm_l12 = ((uint64_t)0ULL);
        {
            {
                {
                    {
                        uint8_t t132 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                        if (t132) {
                            goto gm_lb10;
                        }
                        gm_l63 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l63 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 264, 8);
                }
gm_lb9:;
                uint8_t t133 = gm_l63;
                if (!t133) {
                    goto gm_lb8;
                }
                {
                    {
                        uint8_t t134 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (t134) {
                            goto gm_lb13;
                        }
                        gm_l64 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l64 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 264, 26);
                }
gm_lb12:;
                uint8_t t135 = gm_l64;
                if (!t135) {
                    goto gm_lb8;
                }
                uint32_t t136 = gm_l7;
                uint32_t t137 = gm_l8;
                uint8_t t138 = ((t136 == t137));
                if (!t138) {
                    goto gm_lb8;
                }
                uint32_t t139 = gm_l7;
                gm_l9 = t139;
                uint32_t t140 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                gm_l10 = t140;
                uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                gm_l11 = t141;
                uint8_t t142 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                if (!t142) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 268, 16);
                uint64_t t143 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                uint8_t t144 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (!t144) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 268, 21);
                uint64_t t145 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                uint64_t r146; bool o147 = __builtin_add_overflow(t143, t145, &r146);
                if (o147) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 268, 16);
                uint64_t t148 = r146;
                gm_l12 = t148;
                goto gm_lb7;
            }
gm_lb8:;
            {
                {
                    {
                        {
                            uint8_t t149 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                            if (t149) {
                                goto gm_lb18;
                            }
                            gm_l65 = ((uint8_t)0);
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            gm_l65 = ((uint8_t)1);
                            goto gm_lb17;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 269, 15);
                    }
gm_lb17:;
                    uint8_t t150 = gm_l65;
                    if (!t150) {
                        goto gm_lb16;
                    }
                    uint32_t t151 = gm_l7;
                    uint32_t t152 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                    uint8_t t153 = ((t151 == t152));
                    if (!t153) {
                        goto gm_lb16;
                    }
                    uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                    gm_l9 = t154;
                    uint32_t t155 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                    gm_l10 = t155;
                    uint8_t t156 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                    if (!t156) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 272, 16);
                    uint64_t t157 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                    gm_l12 = t157;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    {
                        {
                            {
                                uint8_t t158 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                                if (t158) {
                                    goto gm_lb23;
                                }
                                gm_l66 = ((uint8_t)0);
                                goto gm_lb22;
                            }
gm_lb23:;
                            {
                                gm_l66 = ((uint8_t)1);
                                goto gm_lb22;
                            }
gm_lb24:;
                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 273, 15);
                        }
gm_lb22:;
                        uint8_t t159 = gm_l66;
                        if (!t159) {
                            goto gm_lb21;
                        }
                        uint32_t t160 = gm_l8;
                        uint32_t t161 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                        uint8_t t162 = ((t160 == t161));
                        if (!t162) {
                            goto gm_lb21;
                        }
                        uint32_t t163 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 20));
                        gm_l9 = t163;
                        uint32_t t164 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 24));
                        gm_l11 = t164;
                        uint8_t t165 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                        if (!t165) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 276, 16);
                        uint64_t t166 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l12 = t166;
                        goto gm_lb20;
                    }
gm_lb21:;
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb20:;
            }
gm_lb15:;
        }
gm_lb7:;
    }
    {
        uint64_t t167 = gm_l12;
        uint8_t t168 = (t167 > ((uint64_t)3ULL));
        if (t168) {
            gm_l69 = ((uint8_t)1);
        } else {
            uint32_t t169 = gm_l9;
            uint32_t t170 = gm_l2;
            uint8_t t171 = ((t169 == t170));
            gm_l69 = t171;
        }
        uint8_t t172 = gm_l69;
        if (t172) {
            gm_l68 = ((uint8_t)1);
        } else {
            uint32_t t173 = gm_l9;
            uint32_t t174 = gm_l10;
            uint8_t t175 = ((t173 == t174));
            gm_l68 = t175;
        }
        uint8_t t176 = gm_l68;
        if (t176) {
            gm_l67 = ((uint8_t)1);
        } else {
            uint32_t t177 = gm_l9;
            uint32_t t178 = gm_l11;
            uint8_t t179 = ((t177 == t178));
            gm_l67 = t179;
        }
        uint8_t t180 = gm_l67;
        if (t180) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t181 = gm_l0;
        void * t182 = GM_LD(void *, (((uint8_t *)t181) + 88));
        uint64_t t183 = GM_LD(uint64_t, ((((uint8_t *)t181) + 88) + 8));
        uint32_t t184 = gm_l9;
        if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcismcavhg9rl5, 279, 11);
        gm_b16_8 t185 = GM_LD(gm_b16_8, ((((uint8_t *)t182) + (uintptr_t)t184 * 88) + 40));
        gm_l13 = t185;
        gm_b16_8 t186 = gm_l13;
        gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&t186));
        uint32_t t188 = gm_l10;
        gm_tf5srh4mp4b3i t189 = gm_f_index_of_41b084m(t187, t188);
        gm_l70 = t189;
        uint8_t t190 = (uint8_t)((((uint8_t *)&gm_l70))[8] != 0);
        if (t190) {
            uint64_t t191 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
            gm_l14 = t191;
        } else {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_b16_8 t192 = gm_l13;
        gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
        uint32_t t194 = gm_l11;
        gm_tf5srh4mp4b3i t195 = gm_f_index_of_41b084m(t193, t194);
        gm_l71 = t195;
        uint8_t t196 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
        if (t196) {
            uint64_t t197 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
            gm_l15 = t197;
        } else {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t198 = gm_l0;
        uint32_t t199 = gm_l9;
        void * t200 = gm_f_terminator_vfgmu2g(t198, t199);
        gm_l16 = t200;
        {
            {
                void * t201 = gm_l16;
                gm_t9qkh0rsooc8d t202 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t201));
                gm_t9qkh0rsooc8d t203;
                GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)73ULL));
                gm_t9qkh0rsooc8d t204;
                GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)74ULL));
                gm_t9qkh0rsooc8d t205;
                GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)77ULL));
                gm_tk22flr9mh3ql t206;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 0), t203);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 1), t204);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t206 + 2), t205);
                uint8_t t207 = 0;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 0, ((uint8_t *)&t202))) t207 = 1;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 1, ((uint8_t *)&t202))) t207 = 1;
                if (gm_eqskds3peaki(((uint8_t *)&t206) + 2, ((uint8_t *)&t202))) t207 = 1;
                uint8_t t208 = (uint8_t)(t207);
                if (!t208) {
                    goto gm_lb26;
                }
                void * t209 = gm_l0;
                void * t210 = gm_l1;
                uint32_t t211 = gm_l9;
                uint64_t t212 = gm_l14;
                gm_t9805qtonbsag t213 = gm_f_way_from_f1vqm5f(t209, t210, t211, t212);
                gm_l74 = t213;
                {
                    {
                        uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l74))[4] != 0);
                        if (t214) {
                            goto gm_lb28;
                        }
                        gm_l73 = ((uint8_t)0);
                        goto gm_lb27;
                    }
gm_lb28:;
                    {
                        gm_l73 = ((uint8_t)1);
                        goto gm_lb27;
                    }
gm_lb29:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 284, 47);
                }
gm_lb27:;
                uint8_t t215 = gm_l73;
                if (t215) {
                    gm_l72 = ((uint8_t)1);
                } else {
                    void * t216 = gm_l0;
                    void * t217 = gm_l1;
                    uint32_t t218 = gm_l9;
                    uint64_t t219 = gm_l15;
                    gm_t9805qtonbsag t220 = gm_f_way_from_f1vqm5f(t216, t217, t218, t219);
                    gm_l76 = t220;
                    {
                        {
                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l76))[4] != 0);
                            if (t221) {
                                goto gm_lb31;
                            }
                            gm_l75 = ((uint8_t)0);
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_l75 = ((uint8_t)1);
                            goto gm_lb30;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 284, 89);
                    }
gm_lb30:;
                    uint8_t t222 = gm_l75;
                    gm_l72 = t222;
                }
                uint8_t t223 = gm_l72;
                if (!t223) {
                    goto gm_lb26;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
gm_lb26:;
        }
gm_lb25:;
    }
    {
        gm_l17 = ((uint64_t)0ULL);
        void * t224 = gm_l0;
        void * t225 = GM_LD(void *, (((uint8_t *)t224) + 88));
        uint64_t t226 = GM_LD(uint64_t, ((((uint8_t *)t224) + 88) + 8));
        uint32_t t227 = gm_l9;
        if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srcismcavhg9rl5, 287, 14);
        gm_b16_8 t228 = GM_LD(gm_b16_8, (((uint8_t *)t225) + (uintptr_t)t227 * 88));
        gm_l18 = t228;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t229 = gm_l19;
                uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t231 = (t229 < t230);
                if (!t231) {
                    goto gm_lb33;
                }
                {
                    void * t232 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t234 = gm_l19;
                    {
                        {
                            uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                            gm_l20 = t235;
                            void * t236 = gm_l0;
                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                            uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t236) + 8) + 8));
                            uint32_t t239 = gm_l20;
                            if ((uintptr_t)t239 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t239, t238, gm_srcismcavhg9rl5, 288, 15);
                            void * t240 = (void *)(((uint8_t *)t237) + (uintptr_t)t239 * 40);
                            gm_l21 = t240;
                            void * t241 = gm_l21;
                            gm_t9qkh0rsooc8d t242 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t241));
                            uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&t242) + 0));
                            uint8_t t244 = (uint8_t)(!(t243 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t245;
                            GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)7ULL));
                            if (t244) {
                                goto gm_lb33;
                            }
                            void * t246 = gm_l0;
                            void * t247 = GM_LD(void *, (((uint8_t *)t246) + 48));
                            uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t246) + 48) + 8));
                            void * t249 = gm_l21;
                            uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t249) + 20));
                            uint64_t t251 = gm_l14;
                            if (!((uint64_t)(t251) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 290, 27);
                            uint32_t t252 = (uint32_t)t251;
                            uint32_t r253; bool o254 = __builtin_add_overflow(t250, t252, &r253);
                            if (o254) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 290, 21);
                            uint32_t t255 = r253;
                            if ((uintptr_t)t255 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t255, t248, gm_srcismcavhg9rl5, 290, 14);
                            uint32_t t256 = GM_LD(uint32_t, (((uint8_t *)t247) + (uintptr_t)t255 * 4));
                            gm_l22 = t256;
                            void * t257 = gm_l0;
                            void * t258 = GM_LD(void *, (((uint8_t *)t257) + 48));
                            uint64_t t259 = GM_LD(uint64_t, ((((uint8_t *)t257) + 48) + 8));
                            void * t260 = gm_l21;
                            uint32_t t261 = GM_LD(uint32_t, (((uint8_t *)t260) + 20));
                            uint64_t t262 = gm_l15;
                            if (!((uint64_t)(t262) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 291, 27);
                            uint32_t t263 = (uint32_t)t262;
                            uint32_t r264; bool o265 = __builtin_add_overflow(t261, t263, &r264);
                            if (o265) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 291, 21);
                            uint32_t t266 = r264;
                            if ((uintptr_t)t266 >= (uintptr_t)(t259)) gm_trap_index((uintptr_t)t266, t259, gm_srcismcavhg9rl5, 291, 14);
                            uint32_t t267 = GM_LD(uint32_t, (((uint8_t *)t258) + (uintptr_t)t266 * 4));
                            gm_l23 = t267;
                            uint32_t t268 = gm_l22;
                            uint32_t t269 = gm_l23;
                            uint8_t t270 = ((t268 == t269));
                            if (t270) {
                                goto gm_lb35;
                            }
                            uint32_t t271 = gm_l22;
                            uint8_t t272 = ((t271 == ((uint32_t)4294967295ULL)));
                            if (t272) {
                                gm_l78 = ((uint8_t)1);
                            } else {
                                uint32_t t273 = gm_l23;
                                uint8_t t274 = ((t273 == ((uint32_t)4294967295ULL)));
                                gm_l78 = t274;
                            }
                            uint8_t t275 = gm_l78;
                            if (t275) {
                                gm_l77 = ((uint8_t)1);
                            } else {
                                void * t276 = gm_l21;
                                gm_t9qkh0rsooc8d t277 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t276) + 1));
                                uint8_t t278 = gm_f_is_float_mt_r8s24bo(t277);
                                gm_l77 = t278;
                            }
                            uint8_t t279 = gm_l77;
                            if (t279) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            uint64_t t280 = gm_l17;
                            uint64_t r281; bool o282 = __builtin_add_overflow(t280, ((uint64_t)1ULL), &r281);
                            if (o282) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 294, 9);
                            uint64_t t283 = r281;
                            gm_l17 = t283;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 287, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t284 = gm_l19;
                uint64_t t285 = (uint64_t)((uint64_t)t284 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t285;
            }
        }
gm_lb33:;
    }
    {
        uint64_t t286 = gm_l17;
        uint8_t t287 = ((t286 == ((uint64_t)0ULL)));
        if (t287) {
            gm_l79 = ((uint8_t)1);
        } else {
            uint64_t t288 = gm_l17;
            uint8_t t289 = (t288 > ((uint64_t)2ULL));
            gm_l79 = t289;
        }
        uint8_t t290 = gm_l79;
        if (t290) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t291 = gm_l0;
        void * t292 = GM_LD(void *, (((uint8_t *)t291) + 88));
        uint64_t t293 = GM_LD(uint64_t, ((((uint8_t *)t291) + 88) + 8));
        uint32_t t294 = gm_l2;
        if ((uintptr_t)t294 >= (uintptr_t)(t293)) gm_trap_index((uintptr_t)t294, t293, gm_srcismcavhg9rl5, 297, 13);
        void * t295 = (void *)(((uint8_t *)t292) + (uintptr_t)t294 * 88);
        gm_l24 = t295;
        void * t296 = gm_l24;
        gm_t9805qtonbsag t297 = gm_f_pop_570g79n(t296);
        uint32_t t298 = gm_l10;
        uint32_t t299 = gm_l11;
        gm_tcc1rq4n1avb2 t300;
        GM_ST(uint32_t, ((uint8_t *)&t300 + 0), t298);
        GM_ST(uint32_t, ((uint8_t *)&t300 + 4), t299);
        gm_l25 = t300;
        uint32_t t301 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
        uint32_t t302 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
        gm_ts570389m931o t303;
        GM_ST(uint32_t, ((uint8_t *)&t303 + 0), t301);
        GM_ST(uint32_t, ((uint8_t *)&t303 + 4), t302);
        gm_l26 = t303;
        void * t304 = (void *)((uint8_t *)&gm_l26);
        uint64_t t305 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t306;
        GM_ST(void *, (uint8_t *)&t306, (void *)(((uint8_t *)t304 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t306 + 8, (uintptr_t)(t305));
        gm_l27 = t306;
        gm_l28 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t307 = gm_l28;
                uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                uint8_t t309 = (t307 < t308);
                if (!t309) {
                    goto gm_lb38;
                }
                {
                    void * t310 = GM_LD(void *, ((uint8_t *)&gm_l27));
                    uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint64_t t312 = gm_l28;
                    {
                        {
                            uint32_t t313 = GM_LD(uint32_t, (((uint8_t *)t310) + (uintptr_t)t312 * 4));
                            gm_l29 = t313;
                            uint32_t t314 = gm_l29;
                            uint32_t t315 = gm_l2;
                            uint8_t t316 = ((t314 == t315));
                            if (t316) {
                                goto gm_lb40;
                            }
                            void * t317 = gm_l0;
                            void * t318 = GM_LD(void *, (((uint8_t *)t317) + 88));
                            uint64_t t319 = GM_LD(uint64_t, ((((uint8_t *)t317) + 88) + 8));
                            uint32_t t320 = gm_l29;
                            if ((uintptr_t)t320 >= (uintptr_t)(t319)) gm_trap_index((uintptr_t)t320, t319, gm_srcismcavhg9rl5, 301, 15);
                            gm_b16_8 t321 = GM_LD(gm_b16_8, (((uint8_t *)t318) + (uintptr_t)t320 * 88));
                            gm_l30 = t321;
                            void * t322 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t x327 = t324;
                            uint64_t r325 = (uint64_t)(x327 - ((uint64_t)1ULL)); bool o326 = r325 > x327;
                            if (o326) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 302, 23);
                            uint64_t t328 = r325;
                            uint64_t t329 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t330 = (uintptr_t)t328;
                            if (t329 > t330 || t330 > (uintptr_t)t323) gm_trap_slice(t329, t330, t323, gm_srcismcavhg9rl5, 302, 18);
                            uint64_t t331 = ((uintptr_t)t328) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t332;
                            GM_ST(void *, (uint8_t *)&t332, (void *)(((uint8_t *)t322 + (uintptr_t)((uint64_t)0ULL) * 4)));
                            GM_ST(uintptr_t, (uint8_t *)&t332 + 8, (uintptr_t)(t331));
                            gm_l31 = t332;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t333 = gm_l32;
                                    uint64_t t334 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t335 = (t333 < t334);
                                    if (!t335) {
                                        goto gm_lb43;
                                    }
                                    {
                                        void * t336 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t338 = gm_l32;
                                        {
                                            {
                                                uint32_t t339 = GM_LD(uint32_t, (((uint8_t *)t336) + (uintptr_t)t338 * 4));
                                                gm_l33 = t339;
                                                void * t340 = gm_l24;
                                                uint32_t t341 = gm_l33;
                                                gm_b0_1 t342 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t340, t341);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb46;
                                            }
gm_lb47:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 302, 9);
                                        }
gm_lb46:;
                                    }
gm_lb45:;
                                    uint64_t t343 = gm_l32;
                                    uint64_t t344 = (uint64_t)((uint64_t)t343 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t344;
                                }
                            }
gm_lb43:;
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 299, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t345 = gm_l28;
                uint64_t t346 = (uint64_t)((uint64_t)t345 + (uint64_t)((uint64_t)1ULL));
                gm_l28 = t346;
            }
        }
gm_lb38:;
    }
    {
        uint32_t t347 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
        gm_l34 = t347;
        gm_t9qkh0rsooc8d t348 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
        uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&t348) + 0));
        uint8_t t350 = (uint8_t)((t349 == ((uint8_t)74ULL)));
        gm_t9qkh0rsooc8d t351;
        GM_ST(uint8_t, ((uint8_t *)&t351 + 0), ((uint8_t)74ULL));
        if (t350) {
            void * t352 = gm_l0;
            gm_t9qkh0rsooc8d t353 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
            gm_t9qkh0rsooc8d t354 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
            gm_t9qkh0rsooc8d t355 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 3));
            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
            uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 12));
            int64_t t358 = GM_LD(int64_t, (((uint8_t *)&F.l4) + 32));
            gm_t9qkh0rsooc8d t359;
            GM_ST(uint8_t, ((uint8_t *)&t359 + 0), ((uint8_t)35ULL));
            gm_tv02ib90236ti t360;
            GM_ST(uint8_t, (uint8_t *)&t360 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t360 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t360 + 28, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 0), t359);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 1), t353);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 2), t354);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t360 + 3), t355);
            GM_ST(uint8_t, ((uint8_t *)&t360 + 4), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 8), t356);
            GM_ST(uint32_t, ((uint8_t *)&t360 + 12), t357);
            GM_ST(uint32_t, ((uint8_t *)&t360 + 16), ((uint32_t)4294967295ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 20), ((uint32_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t360 + 24), ((uint32_t)0ULL));
            GM_ST(int64_t, ((uint8_t *)&t360 + 32), t358);
            uint32_t t361 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t352, &t360);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l34 = t361;
            void * t362 = gm_l24;
            uint32_t t363 = gm_l34;
            gm_b0_1 t364 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t362, t363);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t365 = gm_l0;
        void * t366 = GM_LD(void *, (((uint8_t *)t365) + 88));
        uint64_t t367 = GM_LD(uint64_t, ((((uint8_t *)t365) + 88) + 8));
        uint32_t t368 = gm_l9;
        if ((uintptr_t)t368 >= (uintptr_t)(t367)) gm_trap_index((uintptr_t)t368, t367, gm_srcismcavhg9rl5, 309, 14);
        gm_b16_8 t369 = GM_LD(gm_b16_8, (((uint8_t *)t366) + (uintptr_t)t368 * 88));
        gm_l35 = t369;
        gm_l36 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t370 = gm_l36;
                uint64_t t371 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                uint8_t t372 = (t370 < t371);
                if (!t372) {
                    goto gm_lb48;
                }
                {
                    void * t373 = GM_LD(void *, ((uint8_t *)&gm_l35));
                    uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                    uint64_t t375 = gm_l36;
                    {
                        {
                            uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t373) + (uintptr_t)t375 * 4));
                            gm_l37 = t376;
                            void * t377 = gm_l0;
                            void * t378 = GM_LD(void *, (((uint8_t *)t377) + 8));
                            uint64_t t379 = GM_LD(uint64_t, ((((uint8_t *)t377) + 8) + 8));
                            uint32_t t380 = gm_l37;
                            if ((uintptr_t)t380 >= (uintptr_t)(t379)) gm_trap_index((uintptr_t)t380, t379, gm_srcismcavhg9rl5, 310, 14);
                            memmove(((uint8_t *)&F.l38), (((uint8_t *)t378) + (uintptr_t)t380 * 40), 40);
                            gm_t9qkh0rsooc8d t381 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l38));
                            uint8_t t382 = GM_LD(uint8_t, (((uint8_t *)&t381) + 0));
                            uint8_t t383 = (uint8_t)(!(t382 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t384;
                            GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)7ULL));
                            if (t383) {
                                goto gm_lb48;
                            }
                            void * t385 = gm_l0;
                            void * t386 = GM_LD(void *, (((uint8_t *)t385) + 48));
                            uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t385) + 48) + 8));
                            uint32_t t388 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t389 = gm_l14;
                            if (!((uint64_t)(t389) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 312, 27);
                            uint32_t t390 = (uint32_t)t389;
                            uint32_t r391; bool o392 = __builtin_add_overflow(t388, t390, &r391);
                            if (o392) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 312, 21);
                            uint32_t t393 = r391;
                            if ((uintptr_t)t393 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t393, t387, gm_srcismcavhg9rl5, 312, 14);
                            uint32_t t394 = GM_LD(uint32_t, (((uint8_t *)t386) + (uintptr_t)t393 * 4));
                            gm_l39 = t394;
                            void * t395 = gm_l0;
                            void * t396 = GM_LD(void *, (((uint8_t *)t395) + 48));
                            uint64_t t397 = GM_LD(uint64_t, ((((uint8_t *)t395) + 48) + 8));
                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t399 = gm_l15;
                            if (!((uint64_t)(t399) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 313, 27);
                            uint32_t t400 = (uint32_t)t399;
                            uint32_t r401; bool o402 = __builtin_add_overflow(t398, t400, &r401);
                            if (o402) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 313, 21);
                            uint32_t t403 = r401;
                            if ((uintptr_t)t403 >= (uintptr_t)(t397)) gm_trap_index((uintptr_t)t403, t397, gm_srcismcavhg9rl5, 313, 14);
                            uint32_t t404 = GM_LD(uint32_t, (((uint8_t *)t396) + (uintptr_t)t403 * 4));
                            gm_l40 = t404;
                            uint32_t t405 = gm_l39;
                            gm_l41 = t405;
                            uint32_t t406 = gm_l39;
                            uint32_t t407 = gm_l40;
                            uint8_t t408 = (!(t406 == t407));
                            if (t408) {
                                void * t409 = gm_l0;
                                gm_t9qkh0rsooc8d t410 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l38) + 1));
                                gm_t9qkh0rsooc8d t411 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t412 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t413 = gm_l39;
                                uint32_t t414 = gm_l40;
                                uint32_t t415 = gm_l34;
                                gm_t9qkh0rsooc8d t416;
                                GM_ST(uint8_t, ((uint8_t *)&t416 + 0), ((uint8_t)37ULL));
                                gm_tv02ib90236ti t417;
                                GM_ST(uint8_t, (uint8_t *)&t417 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t417 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t417 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 0), t416);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 1), t410);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 2), t411);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 3), t412);
                                GM_ST(uint8_t, ((uint8_t *)&t417 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 8), t413);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 12), t414);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 16), t415);
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t417 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t417 + 32), ((int64_t)0LL));
                                uint32_t t418 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t409, &t417);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l41 = t418;
                                void * t419 = gm_l24;
                                uint32_t t420 = gm_l41;
                                gm_b0_1 t421 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t419, t420);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t422 = gm_l0;
                            void * t423 = GM_LD(void *, (((uint8_t *)t422) + 48));
                            uint64_t t424 = GM_LD(uint64_t, ((((uint8_t *)t422) + 48) + 8));
                            uint32_t t425 = GM_LD(uint32_t, (((uint8_t *)&F.l38) + 20));
                            uint64_t t426 = gm_l14;
                            if (!((uint64_t)(t426) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 319, 22);
                            uint32_t t427 = (uint32_t)t426;
                            uint32_t r428; bool o429 = __builtin_add_overflow(t425, t427, &r428);
                            if (o429) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 319, 16);
                            uint32_t t430 = r428;
                            if ((uintptr_t)t430 >= (uintptr_t)(t424)) gm_trap_index((uintptr_t)t430, t424, gm_srcismcavhg9rl5, 319, 9);
                            uint32_t t431 = gm_l41;
                            GM_ST(uint32_t, (((uint8_t *)t423) + (uintptr_t)t430 * 4), t431);
                            goto gm_lb51;
                        }
gm_lb52:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 309, 5);
                    }
gm_lb51:;
                }
gm_lb50:;
                uint64_t t432 = gm_l36;
                uint64_t t433 = (uint64_t)((uint64_t)t432 + (uint64_t)((uint64_t)1ULL));
                gm_l36 = t433;
            }
        }
gm_lb48:;
    }
    {
        void * t434 = gm_l24;
        void * t435 = gm_l0;
        gm_t9qkh0rsooc8d t436 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t437 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t438 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t439 = gm_l9;
        gm_t9qkh0rsooc8d t440;
        GM_ST(uint8_t, ((uint8_t *)&t440 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t441;
        GM_ST(uint8_t, (uint8_t *)&t441 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t441 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t441 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 0), t440);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 1), t436);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 2), t437);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 3), t438);
        GM_ST(uint8_t, ((uint8_t *)&t441 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t441 + 20), t439);
        GM_ST(uint32_t, ((uint8_t *)&t441 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t441 + 32), ((int64_t)0LL));
        uint32_t t442 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t435, &t441);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t443 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t434, t442);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t444 = gm_l0;
        void * t445 = GM_LD(void *, (((uint8_t *)t444) + 88));
        uint64_t t446 = GM_LD(uint64_t, ((((uint8_t *)t444) + 88) + 8));
        uint32_t t447 = gm_l9;
        if ((uintptr_t)t447 >= (uintptr_t)(t446)) gm_trap_index((uintptr_t)t447, t446, gm_srcismcavhg9rl5, 323, 5);
        void * t448 = GM_LD(void *, ((((uint8_t *)t445) + (uintptr_t)t447 * 88) + 40));
        uint64_t t449 = GM_LD(uint64_t, (((((uint8_t *)t445) + (uintptr_t)t447 * 88) + 40) + 8));
        uint64_t t450 = gm_l14;
        if ((uintptr_t)t450 >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)t450, t449, gm_srcismcavhg9rl5, 323, 5);
        uint32_t t451 = gm_l2;
        GM_ST(uint32_t, (((uint8_t *)t448) + (uintptr_t)t450 * 4), t451);
        uint64_t t452 = gm_l15;
        gm_l42 = t452;
        void * t453 = gm_l0;
        void * t454 = GM_LD(void *, (((uint8_t *)t453) + 88));
        uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t453) + 88) + 8));
        uint32_t t456 = gm_l9;
        if ((uintptr_t)t456 >= (uintptr_t)(t455)) gm_trap_index((uintptr_t)t456, t455, gm_srcismcavhg9rl5, 325, 9);
        void * t457 = (void *)((((uint8_t *)t454) + (uintptr_t)t456 * 88) + 40);
        uint64_t t458 = gm_l42;
        uint32_t t459 = gm_f_remove_10muhi8(t457, t458);
        void * t460 = gm_l0;
        void * t461 = GM_LD(void *, (((uint8_t *)t460) + 88));
        uint64_t t462 = GM_LD(uint64_t, ((((uint8_t *)t460) + 88) + 8));
        uint32_t t463 = gm_l9;
        if ((uintptr_t)t463 >= (uintptr_t)(t462)) gm_trap_index((uintptr_t)t463, t462, gm_srcismcavhg9rl5, 326, 14);
        gm_b16_8 t464 = GM_LD(gm_b16_8, (((uint8_t *)t461) + (uintptr_t)t463 * 88));
        gm_l43 = t464;
        gm_l44 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t465 = gm_l44;
                uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                uint8_t t467 = (t465 < t466);
                if (!t467) {
                    goto gm_lb53;
                }
                {
                    void * t468 = GM_LD(void *, ((uint8_t *)&gm_l43));
                    uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                    uint64_t t470 = gm_l44;
                    {
                        {
                            uint32_t t471 = GM_LD(uint32_t, (((uint8_t *)t468) + (uintptr_t)t470 * 4));
                            gm_l45 = t471;
                            void * t472 = gm_l0;
                            void * t473 = GM_LD(void *, (((uint8_t *)t472) + 8));
                            uint64_t t474 = GM_LD(uint64_t, ((((uint8_t *)t472) + 8) + 8));
                            uint32_t t475 = gm_l45;
                            if ((uintptr_t)t475 >= (uintptr_t)(t474)) gm_trap_index((uintptr_t)t475, t474, gm_srcismcavhg9rl5, 327, 15);
                            void * t476 = (void *)(((uint8_t *)t473) + (uintptr_t)t475 * 40);
                            gm_l46 = t476;
                            void * t477 = gm_l46;
                            gm_t9qkh0rsooc8d t478 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t477));
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&t478) + 0));
                            uint8_t t480 = (uint8_t)(!(t479 == ((uint8_t)7ULL)));
                            gm_t9qkh0rsooc8d t481;
                            GM_ST(uint8_t, ((uint8_t *)&t481 + 0), ((uint8_t)7ULL));
                            if (t480) {
                                goto gm_lb53;
                            }
                            void * t482 = gm_l46;
                            uint32_t t483 = GM_LD(uint32_t, (((uint8_t *)t482) + 20));
                            uint64_t t484 = gm_l42;
                            if (!((uint64_t)(t484) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 329, 24);
                            uint32_t t485 = (uint32_t)t484;
                            uint32_t r486; bool o487 = __builtin_add_overflow(t483, t485, &r486);
                            if (o487) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 18);
                            uint32_t t488 = r486;
                            gm_l48 = t488;
                            void * t489 = gm_l46;
                            uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t489) + 20));
                            void * t491 = gm_l46;
                            uint32_t t492 = GM_LD(uint32_t, (((uint8_t *)t491) + 24));
                            uint32_t r493; bool o494 = __builtin_add_overflow(t490, t492, &r493);
                            if (o494) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 38);
                            uint32_t t495 = r493;
                            uint32_t x498 = t495;
                            uint32_t r496 = (uint32_t)(x498 - ((uint32_t)1ULL)); bool o497 = r496 > x498;
                            if (o497) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 329, 38);
                            uint32_t t499 = r496;
                            gm_l47 = t499;
                            {
                                for (;;) {
                                    uint32_t t500 = gm_l48;
                                    uint32_t t501 = gm_l47;
                                    uint8_t t502 = (t500 < t501);
                                    if (!t502) {
                                        goto gm_lb58;
                                    }
                                    {
                                        {
                                            {
                                                uint32_t t503 = gm_l48;
                                                gm_l49 = t503;
                                                void * t504 = gm_l0;
                                                void * t505 = GM_LD(void *, (((uint8_t *)t504) + 48));
                                                uint64_t t506 = GM_LD(uint64_t, ((((uint8_t *)t504) + 48) + 8));
                                                uint32_t t507 = gm_l49;
                                                if ((uintptr_t)t507 >= (uintptr_t)(t506)) gm_trap_index((uintptr_t)t507, t506, gm_srcismcavhg9rl5, 329, 54);
                                                void * t508 = gm_l0;
                                                void * t509 = GM_LD(void *, (((uint8_t *)t508) + 48));
                                                uint64_t t510 = GM_LD(uint64_t, ((((uint8_t *)t508) + 48) + 8));
                                                uint32_t t511 = gm_l49;
                                                uint32_t r512; bool o513 = __builtin_add_overflow(t511, ((uint32_t)1ULL), &r512);
                                                if (o513) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 329, 73);
                                                uint32_t t514 = r512;
                                                if ((uintptr_t)t514 >= (uintptr_t)(t510)) gm_trap_index((uintptr_t)t514, t510, gm_srcismcavhg9rl5, 329, 66);
                                                uint32_t t515 = GM_LD(uint32_t, (((uint8_t *)t509) + (uintptr_t)t514 * 4));
                                                GM_ST(uint32_t, (((uint8_t *)t505) + (uintptr_t)t507 * 4), t515);
                                                goto gm_lb61;
                                            }
gm_lb62:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 329, 9);
                                        }
gm_lb61:;
                                    }
gm_lb60:;
                                    uint32_t t516 = gm_l48;
                                    uint32_t t517 = (uint32_t)((uint32_t)t516 + (uint32_t)((uint32_t)1ULL));
                                    gm_l48 = t517;
                                }
                            }
gm_lb58:;
                            void * t518 = gm_l46;
                            void * t519 = gm_l46;
                            uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)t519) + 24));
                            uint32_t x523 = t520;
                            uint32_t r521 = (uint32_t)(x523 - ((uint32_t)1ULL)); bool o522 = r521 > x523;
                            if (o522) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 330, 9);
                            uint32_t t524 = r521;
                            GM_ST(uint32_t, (((uint8_t *)t518) + 24), t524);
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 326, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t525 = gm_l44;
                uint64_t t526 = (uint64_t)((uint64_t)t525 + (uint64_t)((uint64_t)1ULL));
                gm_l44 = t526;
            }
        }
gm_lb53:;
    }
    {
        uint32_t t527 = gm_l10;
        uint32_t t528 = gm_l11;
        gm_tcc1rq4n1avb2 t529;
        GM_ST(uint32_t, ((uint8_t *)&t529 + 0), t527);
        GM_ST(uint32_t, ((uint8_t *)&t529 + 4), t528);
        gm_l50 = t529;
        uint32_t t530 = GM_LD(uint32_t, ((uint8_t *)&gm_l50));
        uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 4));
        gm_ts570389m931o t532;
        GM_ST(uint32_t, ((uint8_t *)&t532 + 0), t530);
        GM_ST(uint32_t, ((uint8_t *)&t532 + 4), t531);
        gm_l51 = t532;
        void * t533 = (void *)((uint8_t *)&gm_l51);
        uint64_t t534 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t535;
        GM_ST(void *, (uint8_t *)&t535, (void *)(((uint8_t *)t533 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t535 + 8, (uintptr_t)(t534));
        gm_l52 = t535;
        gm_l53 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t536 = gm_l53;
                uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                uint8_t t538 = (t536 < t537);
                if (!t538) {
                    goto gm_lb63;
                }
                {
                    void * t539 = GM_LD(void *, ((uint8_t *)&gm_l52));
                    uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                    uint64_t t541 = gm_l53;
                    {
                        {
                            uint32_t t542 = GM_LD(uint32_t, (((uint8_t *)t539) + (uintptr_t)t541 * 4));
                            gm_l54 = t542;
                            uint32_t t543 = gm_l54;
                            uint32_t t544 = gm_l2;
                            uint8_t t545 = ((t543 == t544));
                            if (t545) {
                                goto gm_lb65;
                            }
                            void * t546 = gm_l0;
                            void * t547 = GM_LD(void *, (((uint8_t *)t546) + 88));
                            uint64_t t548 = GM_LD(uint64_t, ((((uint8_t *)t546) + 88) + 8));
                            uint32_t t549 = gm_l54;
                            if ((uintptr_t)t549 >= (uintptr_t)(t548)) gm_trap_index((uintptr_t)t549, t548, gm_srcismcavhg9rl5, 334, 9);
                            void * t550 = (void *)(((uint8_t *)t547) + (uintptr_t)t549 * 88);
                            gm_f_truncate_eoppkeo(t550, ((uint64_t)0ULL));
                            void * t551 = gm_l0;
                            void * t552 = GM_LD(void *, (((uint8_t *)t551) + 88));
                            uint64_t t553 = GM_LD(uint64_t, ((((uint8_t *)t551) + 88) + 8));
                            uint32_t t554 = gm_l54;
                            if ((uintptr_t)t554 >= (uintptr_t)(t553)) gm_trap_index((uintptr_t)t554, t553, gm_srcismcavhg9rl5, 335, 9);
                            void * t555 = (void *)(((uint8_t *)t552) + (uintptr_t)t554 * 88);
                            void * t556 = gm_l0;
                            gm_t9qkh0rsooc8d t557 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t558 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t559 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            gm_t9qkh0rsooc8d t560;
                            GM_ST(uint8_t, ((uint8_t *)&t560 + 0), ((uint8_t)80ULL));
                            gm_tv02ib90236ti t561;
                            GM_ST(uint8_t, (uint8_t *)&t561 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t561 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t561 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 0), t560);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 1), t557);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 2), t558);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t561 + 3), t559);
                            GM_ST(uint8_t, ((uint8_t *)&t561 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 8), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t561 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t561 + 32), ((int64_t)0LL));
                            uint32_t t562 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t556, &t561);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t563 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t555, t562);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t564 = gm_l0;
                            void * t565 = GM_LD(void *, (((uint8_t *)t564) + 88));
                            uint64_t t566 = GM_LD(uint64_t, ((((uint8_t *)t564) + 88) + 8));
                            uint32_t t567 = gm_l54;
                            if ((uintptr_t)t567 >= (uintptr_t)(t566)) gm_trap_index((uintptr_t)t567, t566, gm_srcismcavhg9rl5, 336, 9);
                            void * t568 = (void *)((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40);
                            gm_f_clear_4s443ju(t568);
                            goto gm_lb66;
                        }
gm_lb67:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 332, 5);
                    }
gm_lb66:;
                }
gm_lb65:;
                uint64_t t569 = gm_l53;
                uint64_t t570 = (uint64_t)((uint64_t)t569 + (uint64_t)((uint64_t)1ULL));
                gm_l53 = t570;
            }
        }
gm_lb63:;
    }
    {
        {
            {
                void * t571 = gm_l0;
                void * t572 = GM_LD(void *, (((uint8_t *)t571) + 88));
                uint64_t t573 = GM_LD(uint64_t, ((((uint8_t *)t571) + 88) + 8));
                uint32_t t574 = gm_l9;
                if ((uintptr_t)t574 >= (uintptr_t)(t573)) gm_trap_index((uintptr_t)t574, t573, gm_srcismcavhg9rl5, 338, 8);
                uint64_t t575 = GM_LD(uint64_t, (((((uint8_t *)t572) + (uintptr_t)t574 * 88) + 40) + 8));
                uint8_t t576 = ((t575 == ((uint64_t)1ULL)));
                if (!t576) {
                    goto gm_lb69;
                }
                uint32_t t577 = gm_l9;
                void * t578 = gm_l0;
                void * t579 = GM_LD(void *, (((uint8_t *)t578) + 128));
                uint64_t t580 = GM_LD(uint64_t, ((((uint8_t *)t578) + 128) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t580)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t580, gm_srcismcavhg9rl5, 338, 54);
                uint32_t t581 = GM_LD(uint32_t, (((uint8_t *)t579) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint8_t t582 = (!(t577 == t581));
                if (!t582) {
                    goto gm_lb69;
                }
                void * t583 = gm_l0;
                void * t584 = GM_LD(void *, (((uint8_t *)t583) + 88));
                uint64_t t585 = GM_LD(uint64_t, ((((uint8_t *)t583) + 88) + 8));
                uint32_t t586 = gm_l9;
                if ((uintptr_t)t586 >= (uintptr_t)(t585)) gm_trap_index((uintptr_t)t586, t585, gm_srcismcavhg9rl5, 340, 18);
                gm_b16_8 t587 = GM_LD(gm_b16_8, (((uint8_t *)t584) + (uintptr_t)t586 * 88));
                gm_l55 = t587;
                gm_l56 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t588 = gm_l56;
                        uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                        uint8_t t590 = (t588 < t589);
                        if (!t590) {
                            goto gm_lb70;
                        }
                        {
                            void * t591 = GM_LD(void *, ((uint8_t *)&gm_l55));
                            uint64_t t592 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                            uint64_t t593 = gm_l56;
                            {
                                {
                                    uint32_t t594 = GM_LD(uint32_t, (((uint8_t *)t591) + (uintptr_t)t593 * 4));
                                    gm_l57 = t594;
                                    void * t595 = gm_l0;
                                    void * t596 = GM_LD(void *, (((uint8_t *)t595) + 8));
                                    uint64_t t597 = GM_LD(uint64_t, ((((uint8_t *)t595) + 8) + 8));
                                    uint32_t t598 = gm_l57;
                                    if ((uintptr_t)t598 >= (uintptr_t)(t597)) gm_trap_index((uintptr_t)t598, t597, gm_srcismcavhg9rl5, 341, 19);
                                    void * t599 = (void *)(((uint8_t *)t596) + (uintptr_t)t598 * 40);
                                    gm_l58 = t599;
                                    void * t600 = gm_l58;
                                    gm_t9qkh0rsooc8d t601 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t600));
                                    uint8_t t602 = GM_LD(uint8_t, (((uint8_t *)&t601) + 0));
                                    uint8_t t603 = (uint8_t)((t602 == ((uint8_t)7ULL)));
                                    gm_t9qkh0rsooc8d t604;
                                    GM_ST(uint8_t, ((uint8_t *)&t604 + 0), ((uint8_t)7ULL));
                                    if (t603) {
                                        void * t605 = gm_l58;
                                        void * t606 = gm_l58;
                                        gm_t9qkh0rsooc8d t607 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t606) + 1));
                                        gm_t9qkh0rsooc8d t608 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                        gm_t9qkh0rsooc8d t609 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                        void * t610 = gm_l0;
                                        void * t611 = GM_LD(void *, (((uint8_t *)t610) + 48));
                                        uint64_t t612 = GM_LD(uint64_t, ((((uint8_t *)t610) + 48) + 8));
                                        void * t613 = gm_l58;
                                        uint32_t t614 = GM_LD(uint32_t, (((uint8_t *)t613) + 20));
                                        if ((uintptr_t)t614 >= (uintptr_t)(t612)) gm_trap_index((uintptr_t)t614, t612, gm_srcismcavhg9rl5, 342, 64);
                                        uint32_t t615 = GM_LD(uint32_t, (((uint8_t *)t611) + (uintptr_t)t614 * 4));
                                        gm_t9qkh0rsooc8d t616;
                                        GM_ST(uint8_t, ((uint8_t *)&t616 + 0), ((uint8_t)8ULL));
                                        gm_tv02ib90236ti t617;
                                        GM_ST(uint8_t, (uint8_t *)&t617 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t617 + 6, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t617 + 28, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 0), t616);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 1), t607);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 2), t608);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t617 + 3), t609);
                                        GM_ST(uint8_t, ((uint8_t *)&t617 + 4), ((uint8_t)1ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 8), t615);
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 12), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 16), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 20), ((uint32_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t617 + 24), ((uint32_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&t617 + 32), ((int64_t)0LL));
                                        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t605), t617);
                                    }
                                    goto gm_lb73;
                                }
gm_lb74:;
                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 340, 9);
                            }
gm_lb73:;
                        }
gm_lb72:;
                        uint64_t t618 = gm_l56;
                        uint64_t t619 = (uint64_t)((uint64_t)t618 + (uint64_t)((uint64_t)1ULL));
                        gm_l56 = t619;
                    }
                }
gm_lb70:;
                goto gm_lb68;
            }
gm_lb69:;
        }
gm_lb68:;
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
inline __attribute__((aligned(4))) uint8_t gm_f_convert_branches_s33ju3u(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_convert_branches_s33ju3u F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* any */
    uint64_t gm_l3; /* j */
    uint32_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint8_t)0);
    void * t8 = gm_l0;
    gm_te82engiqkm1j t9;
    gm_f_dominators_g74qqe3((void *)&t9, (void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t9;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 128) + 8));
    gm_l3 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t12 > ((uint64_t)0ULL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l3;
                uint64_t x17 = t14;
                uint64_t r15 = (uint64_t)(x17 - ((uint64_t)1ULL)); bool o16 = r15 > x17;
                if (o16) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 227, 9);
                uint64_t t18 = r15;
                gm_l3 = t18;
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 128));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 128) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcismcavhg9rl5, 228, 14);
                uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t22 * 4));
                gm_l4 = t23;
                {
                    for (;;) {
                        void * t24 = gm_l0;
                        void * t25 = (void *)((uint8_t *)&F.l2);
                        uint32_t t26 = gm_l4;
                        uint8_t t27 = gm_f_convert_branch_ndm7khd((void *)NULL, cx, NULL, t24, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (!t27) {
                            goto gm_lb4;
                        }
                        {
                            gm_l1 = ((uint8_t)1);
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t28 = gm_l1;
    if (t28) {
        void * t29 = gm_l0;
        gm_b0_1 t30 = gm_f_update_preds_3o2akde((void *)NULL, cx, NULL, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = gm_l1;
    F.ret = t31;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_convert_branches_s33ju3u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_convert_branches_s33ju3u F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* any */
    uint64_t gm_l3; /* j */
    uint32_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint8_t)0);
    void * t8 = gm_l0;
    gm_te82engiqkm1j t9;
    gm_f_dominators_g74qqe3_s8bq5vr((void *)&t9, (void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t9;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 128) + 8));
    gm_l3 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t12 > ((uint64_t)0ULL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l3;
                uint64_t x17 = t14;
                uint64_t r15 = (uint64_t)(x17 - ((uint64_t)1ULL)); bool o16 = r15 > x17;
                if (o16) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 227, 9);
                uint64_t t18 = r15;
                gm_l3 = t18;
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 128));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 128) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcismcavhg9rl5, 228, 14);
                uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t22 * 4));
                gm_l4 = t23;
                {
                    for (;;) {
                        void * t24 = gm_l0;
                        void * t25 = (void *)((uint8_t *)&F.l2);
                        uint32_t t26 = gm_l4;
                        uint8_t t27 = gm_f_convert_branch_ndm7khd_s8bq5vr((void *)NULL, cx, NULL, t24, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (!t27) {
                            goto gm_lb4;
                        }
                        {
                            gm_l1 = ((uint8_t)1);
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t28 = gm_l1;
    if (t28) {
        void * t29 = gm_l0;
        gm_b0_1 t30 = gm_f_update_preds_3o2akde_s8bq5vr((void *)NULL, cx, NULL, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = gm_l1;
    F.ret = t31;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_convert_branches_s33ju3u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_convert_branches_s33ju3u F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* any */
    uint64_t gm_l3; /* j */
    uint32_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint8_t)0);
    void * t8 = gm_l0;
    gm_te82engiqkm1j t9;
    gm_f_dominators_g74qqe3_sso7d0d((void *)&t9, (void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t9;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 128) + 8));
    gm_l3 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t12 > ((uint64_t)0ULL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l3;
                uint64_t x17 = t14;
                uint64_t r15 = (uint64_t)(x17 - ((uint64_t)1ULL)); bool o16 = r15 > x17;
                if (o16) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 227, 9);
                uint64_t t18 = r15;
                gm_l3 = t18;
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 128));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 128) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcismcavhg9rl5, 228, 14);
                uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t22 * 4));
                gm_l4 = t23;
                {
                    for (;;) {
                        void * t24 = gm_l0;
                        void * t25 = (void *)((uint8_t *)&F.l2);
                        uint32_t t26 = gm_l4;
                        uint8_t t27 = gm_f_convert_branch_ndm7khd_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (!t27) {
                            goto gm_lb4;
                        }
                        {
                            gm_l1 = ((uint8_t)1);
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t28 = gm_l1;
    if (t28) {
        void * t29 = gm_l0;
        gm_b0_1 t30 = gm_f_update_preds_3o2akde_sso7d0d((void *)NULL, cx, NULL, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = gm_l1;
    F.ret = t31;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_decide_egniob2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_decide_egniob2 F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* s */
    int32_t gm_l8; /* n */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* p */
    GM_STACK_CHECK(&F, 516u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    {
        void * t15 = gm_l0;
        uint32_t t16 = gm_l1;
        void * t17 = gm_f_terminator_vfgmu2g(t15, t16);
        memmove(((uint8_t *)&F.l3), ((uint8_t *)t17), 40);
    }
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_go2qg0b((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t18;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)((uint8_t *)&F.l3);
    gm_closure t21 = ((gm_closure){(void *)gm_f_fn_ct7c12b, (void *)&F.h, cx});
    gm_b0_1 t22 = gm_f_for_each_target_sfeq8sn((void *)NULL, cx, NULL, t19, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b16_8 t25 = gm_f_distinct_5ojs3tk((void *)NULL, cx, NULL, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t25;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l6;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t32 = gm_l6;
                {
                    {
                        uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t30) + (uintptr_t)t32 * 4));
                        gm_l7 = t33;
                        void * t34 = gm_l0;
                        uint32_t t35 = gm_l7;
                        uint32_t t36 = gm_l1;
                        gm_f_drop_pred_hmprk48(t34, t35, t36);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 186, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l6;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t38;
        }
    }
gm_lb1:;
    gm_l8 = ((int32_t)0LL);
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 88));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 88) + 8));
    uint32_t t42 = F.l2;
    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcismcavhg9rl5, 189, 14);
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((((uint8_t *)t40) + (uintptr_t)t42 * 88) + 40));
    gm_l9 = t43;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l10;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb6;
            }
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t50 = gm_l10;
                {
                    {
                        uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t48) + (uintptr_t)t50 * 4));
                        gm_l11 = t51;
                        uint32_t t52 = gm_l11;
                        uint32_t t53 = gm_l1;
                        uint8_t t54 = ((t52 == t53));
                        if (t54) {
                            int32_t t55 = gm_l8;
                            int32_t r56; bool o57 = __builtin_add_overflow(t55, ((int32_t)1LL), &r56);
                            if (o57) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 189, 47);
                            int32_t t58 = r56;
                            gm_l8 = t58;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 189, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t59 = gm_l10;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t60;
        }
    }
gm_lb6:;
    {
        for (;;) {
            int32_t t62 = gm_l8;
            uint8_t t63 = (t62 > ((int32_t)1LL));
            if (!t63) {
                goto gm_lb11;
            }
            {
                void * t64 = gm_l0;
                uint32_t t65 = F.l2;
                uint32_t t66 = gm_l1;
                gm_f_drop_last_kk3u1r8(t64, t65, t66);
                int32_t t67 = gm_l8;
                int32_t r68; bool o69 = __builtin_sub_overflow(t67, ((int32_t)1LL), &r68);
                if (o69) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 192, 9);
                int32_t t70 = r68;
                gm_l8 = t70;
            }
gm_lb13:;
        }
    }
gm_lb11:;
    {
        void * t71 = gm_l0;
        uint32_t t72 = gm_l1;
        void * t73 = gm_f_terminator_vfgmu2g(t71, t72);
        gm_t9qkh0rsooc8d t74 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t77 = F.l2;
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t79;
        GM_ST(uint8_t, (uint8_t *)&t79 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t79 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t79 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 0), t78);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 1), t74);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 2), t75);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 3), t76);
        GM_ST(uint8_t, ((uint8_t *)&t79 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 20), t77);
        GM_ST(uint32_t, ((uint8_t *)&t79 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t79 + 32), ((int64_t)0LL));
        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t73), t79);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_decide_egniob2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_decide_egniob2 F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* s */
    int32_t gm_l8; /* n */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* p */
    GM_STACK_CHECK(&F, 516u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    {
        void * t15 = gm_l0;
        uint32_t t16 = gm_l1;
        void * t17 = gm_f_terminator_vfgmu2g(t15, t16);
        memmove(((uint8_t *)&F.l3), ((uint8_t *)t17), 40);
    }
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t18;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)((uint8_t *)&F.l3);
    gm_closure t21 = ((gm_closure){(void *)gm_f_fn_ct7c12b, (void *)&F.h, cx});
    gm_b0_1 t22 = gm_f_for_each_target_sfeq8sn_s8bq5vr((void *)NULL, cx, NULL, t19, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b16_8 t25 = gm_f_distinct_5ojs3tk_s8bq5vr((void *)NULL, cx, NULL, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t25;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l6;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t32 = gm_l6;
                {
                    {
                        uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t30) + (uintptr_t)t32 * 4));
                        gm_l7 = t33;
                        void * t34 = gm_l0;
                        uint32_t t35 = gm_l7;
                        uint32_t t36 = gm_l1;
                        gm_f_drop_pred_hmprk48(t34, t35, t36);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 186, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l6;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t38;
        }
    }
gm_lb1:;
    gm_l8 = ((int32_t)0LL);
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 88));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 88) + 8));
    uint32_t t42 = F.l2;
    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcismcavhg9rl5, 189, 14);
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((((uint8_t *)t40) + (uintptr_t)t42 * 88) + 40));
    gm_l9 = t43;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l10;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb6;
            }
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t50 = gm_l10;
                {
                    {
                        uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t48) + (uintptr_t)t50 * 4));
                        gm_l11 = t51;
                        uint32_t t52 = gm_l11;
                        uint32_t t53 = gm_l1;
                        uint8_t t54 = ((t52 == t53));
                        if (t54) {
                            int32_t t55 = gm_l8;
                            int32_t r56; bool o57 = __builtin_add_overflow(t55, ((int32_t)1LL), &r56);
                            if (o57) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 189, 47);
                            int32_t t58 = r56;
                            gm_l8 = t58;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 189, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t59 = gm_l10;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t60;
        }
    }
gm_lb6:;
    {
        for (;;) {
            int32_t t62 = gm_l8;
            uint8_t t63 = (t62 > ((int32_t)1LL));
            if (!t63) {
                goto gm_lb11;
            }
            {
                void * t64 = gm_l0;
                uint32_t t65 = F.l2;
                uint32_t t66 = gm_l1;
                gm_f_drop_last_kk3u1r8(t64, t65, t66);
                int32_t t67 = gm_l8;
                int32_t r68; bool o69 = __builtin_sub_overflow(t67, ((int32_t)1LL), &r68);
                if (o69) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 192, 9);
                int32_t t70 = r68;
                gm_l8 = t70;
            }
gm_lb13:;
        }
    }
gm_lb11:;
    {
        void * t71 = gm_l0;
        uint32_t t72 = gm_l1;
        void * t73 = gm_f_terminator_vfgmu2g(t71, t72);
        gm_t9qkh0rsooc8d t74 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t77 = F.l2;
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t79;
        GM_ST(uint8_t, (uint8_t *)&t79 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t79 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t79 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 0), t78);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 1), t74);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 2), t75);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 3), t76);
        GM_ST(uint8_t, ((uint8_t *)&t79 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 20), t77);
        GM_ST(uint32_t, ((uint8_t *)&t79 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t79 + 32), ((int64_t)0LL));
        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t73), t79);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_decide_egniob2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_decide_egniob2 F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* s */
    int32_t gm_l8; /* n */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* p */
    GM_STACK_CHECK(&F, 516u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    {
        void * t15 = gm_l0;
        uint32_t t16 = gm_l1;
        void * t17 = gm_f_terminator_vfgmu2g(t15, t16);
        memmove(((uint8_t *)&F.l3), ((uint8_t *)t17), 40);
    }
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_go2qg0b_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t18;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)((uint8_t *)&F.l3);
    gm_closure t21 = ((gm_closure){(void *)gm_f_fn_ct7c12b, (void *)&F.h, cx});
    gm_b0_1 t22 = gm_f_for_each_target_sfeq8sn_sso7d0d((void *)NULL, cx, NULL, t19, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b16_8 t25 = gm_f_distinct_5ojs3tk_sso7d0d((void *)NULL, cx, NULL, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t25;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l6;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t32 = gm_l6;
                {
                    {
                        uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t30) + (uintptr_t)t32 * 4));
                        gm_l7 = t33;
                        void * t34 = gm_l0;
                        uint32_t t35 = gm_l7;
                        uint32_t t36 = gm_l1;
                        gm_f_drop_pred_hmprk48(t34, t35, t36);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 186, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l6;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t38;
        }
    }
gm_lb1:;
    gm_l8 = ((int32_t)0LL);
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 88));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 88) + 8));
    uint32_t t42 = F.l2;
    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcismcavhg9rl5, 189, 14);
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((((uint8_t *)t40) + (uintptr_t)t42 * 88) + 40));
    gm_l9 = t43;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l10;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb6;
            }
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t50 = gm_l10;
                {
                    {
                        uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t48) + (uintptr_t)t50 * 4));
                        gm_l11 = t51;
                        uint32_t t52 = gm_l11;
                        uint32_t t53 = gm_l1;
                        uint8_t t54 = ((t52 == t53));
                        if (t54) {
                            int32_t t55 = gm_l8;
                            int32_t r56; bool o57 = __builtin_add_overflow(t55, ((int32_t)1LL), &r56);
                            if (o57) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 189, 47);
                            int32_t t58 = r56;
                            gm_l8 = t58;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 189, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t59 = gm_l10;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t60;
        }
    }
gm_lb6:;
    {
        for (;;) {
            int32_t t62 = gm_l8;
            uint8_t t63 = (t62 > ((int32_t)1LL));
            if (!t63) {
                goto gm_lb11;
            }
            {
                void * t64 = gm_l0;
                uint32_t t65 = F.l2;
                uint32_t t66 = gm_l1;
                gm_f_drop_last_kk3u1r8(t64, t65, t66);
                int32_t t67 = gm_l8;
                int32_t r68; bool o69 = __builtin_sub_overflow(t67, ((int32_t)1LL), &r68);
                if (o69) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 192, 9);
                int32_t t70 = r68;
                gm_l8 = t70;
            }
gm_lb13:;
        }
    }
gm_lb11:;
    {
        void * t71 = gm_l0;
        uint32_t t72 = gm_l1;
        void * t73 = gm_f_terminator_vfgmu2g(t71, t72);
        gm_t9qkh0rsooc8d t74 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t77 = F.l2;
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t79;
        GM_ST(uint8_t, (uint8_t *)&t79 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t79 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t79 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 0), t78);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 1), t74);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 2), t75);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 3), t76);
        GM_ST(uint8_t, ((uint8_t *)&t79 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t79 + 20), t77);
        GM_ST(uint32_t, ((uint8_t *)&t79 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t79 + 32), ((int64_t)0LL));
        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t73), t79);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_distinct_5ojs3tk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_distinct_5ojs3tk F;
    gm_b16_8 gm_l0; /* xs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* x */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    gm_trqfvmjtt4sij t10;
    gm_f_list_go2qg0b((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t10;
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                        gm_l4 = t18;
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
                        uint32_t t21 = gm_l4;
                        gm_tf5srh4mp4b3i t22 = gm_f_index_of_41b084m(t20, t21);
                        gm_l6 = t22;
                        {
                            {
                                uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                                if (t23) {
                                    goto gm_lb7;
                                }
                                gm_l5 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l5 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 177, 22);
                        }
gm_lb6:;
                        uint8_t t24 = gm_l5;
                        if (t24) {
                            void * t25 = (void *)((uint8_t *)&F.l1);
                            uint32_t t26 = gm_l4;
                            gm_b0_1 t27 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t25, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 177, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_distinct_5ojs3tk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_distinct_5ojs3tk F;
    gm_b16_8 gm_l0; /* xs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* x */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    gm_trqfvmjtt4sij t10;
    gm_f_list_go2qg0b_s8bq5vr((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t10;
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                        gm_l4 = t18;
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
                        uint32_t t21 = gm_l4;
                        gm_tf5srh4mp4b3i t22 = gm_f_index_of_41b084m(t20, t21);
                        gm_l6 = t22;
                        {
                            {
                                uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                                if (t23) {
                                    goto gm_lb7;
                                }
                                gm_l5 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l5 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 177, 22);
                        }
gm_lb6:;
                        uint8_t t24 = gm_l5;
                        if (t24) {
                            void * t25 = (void *)((uint8_t *)&F.l1);
                            uint32_t t26 = gm_l4;
                            gm_b0_1 t27 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t25, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 177, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_distinct_5ojs3tk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_distinct_5ojs3tk F;
    gm_b16_8 gm_l0; /* xs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* x */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    gm_trqfvmjtt4sij t10;
    gm_f_list_go2qg0b_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t10;
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                        gm_l4 = t18;
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
                        uint32_t t21 = gm_l4;
                        gm_tf5srh4mp4b3i t22 = gm_f_index_of_41b084m(t20, t21);
                        gm_l6 = t22;
                        {
                            {
                                uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                                if (t23) {
                                    goto gm_lb7;
                                }
                                gm_l5 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l5 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 177, 22);
                        }
gm_lb6:;
                        uint8_t t24 = gm_l5;
                        if (t24) {
                            void * t25 = (void *)((uint8_t *)&F.l1);
                            uint32_t t26 = gm_l4;
                            gm_b0_1 t27 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t25, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 177, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_drop_last_kk3u1r8(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_drop_last_kk3u1r8 F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    uint32_t gm_l2; /* p */
    void * gm_l3; /* ps */
    uint64_t gm_l4; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 88));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 88) + 8));
    uint32_t t8 = gm_l1;
    if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srcismcavhg9rl5, 199, 12);
    void * t9 = (void *)((((uint8_t *)t6) + (uintptr_t)t8 * 88) + 40);
    gm_l3 = t9;
    void * t10 = gm_l3;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 8));
    uint64_t x14 = t11;
    uint64_t r12 = (uint64_t)(x14 - ((uint64_t)1ULL)); bool o13 = r12 > x14;
    if (o13) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 200, 10);
    uint64_t t15 = r12;
    gm_l4 = t15;
    {
        for (;;) {
            void * t16 = gm_l3;
            void * t17 = GM_LD(void *, ((uint8_t *)t16));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
            uint64_t t19 = gm_l4;
            if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcismcavhg9rl5, 201, 11);
            uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)t17) + (uintptr_t)t19 * 4));
            uint32_t t21 = gm_l2;
            uint8_t t22 = (!(t20 == t21));
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l4;
                uint64_t x26 = t23;
                uint64_t r24 = (uint64_t)(x26 - ((uint64_t)1ULL)); bool o25 = r24 > x26;
                if (o25) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 201, 28);
                uint64_t t27 = r24;
                gm_l4 = t27;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t28 = gm_l0;
    uint32_t t29 = gm_l1;
    uint64_t t30 = gm_l4;
    gm_f_remove_pred_h4c1fge(t28, t29, t30);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) void gm_f_find_loops_pbf4fm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_find_loops_pbf4fm9 F;
    void * gm_l0; /* f */
    void * gm_l1; /* dom */
    uint64_t gm_l4; /* k */
    uint32_t gm_l5; /* h */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* p */
    gm_closure gm_l12; /* add */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* p */
    uint32_t gm_l16; /* b */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* p */
    gm_b16_8 gm_l20; /* depth */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* j */
    void * gm_l24; /* l */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint32_t gm_l27; /* b */
    void * gm_l28; /* <tmp> */
    GM_STACK_CHECK(&F, 1536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l29;
    {
        gm_trqfvmjtt4sij t35;
        gm_f_list_sh741iv((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t35;
        void * t36 = gm_l0;
        uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 88) + 8));
        gm_b16_8 t38 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t37, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk497im4qpp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t38;
        void * t39 = gm_l1;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 8));
        gm_l4 = t40;
        {
            for (;;) {
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t42 > ((uint64_t)0ULL));
                if (!t43) {
                    goto gm_lb1;
                }
                {
                    uint64_t t44 = gm_l4;
                    uint64_t x47 = t44;
                    uint64_t r45 = (uint64_t)(x47 - ((uint64_t)1ULL)); bool o46 = r45 > x47;
                    if (o46) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 23, 9);
                    uint64_t t48 = r45;
                    gm_l4 = t48;
                    void * t49 = gm_l1;
                    void * t50 = GM_LD(void *, ((uint8_t *)t49));
                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t49) + 8));
                    uint64_t t52 = gm_l4;
                    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcismcavhg9rl5, 24, 14);
                    uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
                    gm_l5 = t53;
                    {
                        uint32_t t54 = gm_l5;
                        gm_trqfvmjtt4sij t55;
                        gm_f_list_go2qg0b((void *)&t55, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        gm_trqfvmjtt4sij t56;
                        gm_f_list_go2qg0b((void *)&t56, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        gm_tei40htbc5s42 t57;
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t57 + 93, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 94, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t54);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 8), t55);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 48), t56);
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 88), ((uint32_t)1ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 92), ((uint8_t)0));
                        F.l6 = t57;
                    }
                    void * t58 = gm_l0;
                    void * t59 = GM_LD(void *, (((uint8_t *)t58) + 88));
                    uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 88) + 8));
                    uint32_t t61 = gm_l5;
                    if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_srcismcavhg9rl5, 26, 18);
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((((uint8_t *)t59) + (uintptr_t)t61 * 88) + 40));
                    gm_l7 = t62;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t64 = gm_l8;
                            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t66 = (t64 < t65);
                            if (!t66) {
                                goto gm_lb4;
                            }
                            {
                                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t69 = gm_l8;
                                {
                                    {
                                        uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)t67) + (uintptr_t)t69 * 4));
                                        gm_l9 = t70;
                                        {
                                            {
                                                void * t71 = gm_l1;
                                                void * t72 = GM_LD(void *, (((uint8_t *)t71) + 40));
                                                uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t71) + 40) + 8));
                                                uint32_t t74 = gm_l9;
                                                if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcismcavhg9rl5, 26, 41);
                                                uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                                                uint8_t t76 = (!(t75 == ((uint32_t)4294967295ULL)));
                                                if (!t76) {
                                                    goto gm_lb10;
                                                }
                                                void * t77 = gm_l1;
                                                uint32_t t78 = gm_l5;
                                                uint32_t t79 = gm_l9;
                                                uint8_t t80 = gm_f_dominates_c1fcs99(t77, t78, t79);
                                                if (!t80) {
                                                    goto gm_lb10;
                                                }
                                                void * t81 = (void *)(((uint8_t *)&F.l6) + 48);
                                                uint32_t t82 = gm_l9;
                                                gm_b0_1 t83 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t81, t82);
                                                if (gm_unw.kind) {
                                                    goto gm_ll63;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                        }
gm_lb9:;
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 26, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t84 = gm_l8;
                            uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t85;
                        }
                    }
                    goto gm_ls86;
gm_ll63:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb4; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb6; }
                    }
                    goto gm_ll41;
gm_ls86:;
gm_lb4:;
                    uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 48) + 8));
                    uint8_t t88 = ((t87 == ((uint64_t)0ULL)));
                    if (t88) {
                        goto gm_lb3;
                    }
                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    if (!((uint64_t)(t89) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 28, 15);
                    uint32_t t90 = (uint32_t)t89;
                    F.l10 = t90;
                    {
                        gm_trqfvmjtt4sij t91;
                        gm_f_list_go2qg0b((void *)&t91, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        F.l11 = t91;
                    }
                    gm_closure t92 = ((gm_closure){(void *)gm_f_add_855f8p4, (void *)&F.h, cx});
                    gm_l12 = t92;
                    void * t93 = GM_LD(void *, ((uint8_t *)&F.l3));
                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                    uint32_t t95 = gm_l5;
                    if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srcismcavhg9rl5, 37, 9);
                    uint32_t t96 = F.l10;
                    GM_ST(uint32_t, (((uint8_t *)t93) + (uintptr_t)t95 * 4), t96);
                    void * t97 = (void *)(((uint8_t *)&F.l6) + 8);
                    uint32_t t98 = gm_l5;
                    gm_b0_1 t99 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_ll41;
                    }
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 48));
                    gm_l13 = t100;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t102 = gm_l14;
                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t104 = (t102 < t103);
                            if (!t104) {
                                goto gm_lb11;
                            }
                            {
                                void * t105 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t107 = gm_l14;
                                {
                                    {
                                        uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
                                        gm_l15 = t108;
                                        gm_closure t109 = gm_l12;
                                        uint32_t t110 = gm_l15;
                                        gm_closure t111 = t109;
                                        gm_node *ccx112 = t111.cx;
                                        gm_node cn113; { gm_node *f = gm_find(cx, 587034433); if (f) { cn113 = *f; cn113.next = ccx112; ccx112 = &cn113; } }
                                        void * t114 = t111.code;
                                        gm_b0_1 t115;
                                        if (GM_PTR_TAGGED(t114)) {
                                            ((void (*)(uint32_t))GM_PTR_UNTAG(t114))(t110);
                                        } else {
                                            t115 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t114)(t111.env, ccx112, NULL, t110);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll101;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 39, 9);
                                }
gm_lb14:;
                            }
gm_lb13:;
                            uint64_t t116 = gm_l14;
                            uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t117;
                        }
                    }
                    goto gm_ls118;
gm_ll101:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb13; }
                    }
                    goto gm_ll41;
gm_ls118:;
gm_lb11:;
                    {
                        for (;;) {
                            void * t120 = (void *)((uint8_t *)&F.l11);
                            gm_t9805qtonbsag t121 = gm_f_pop_570g79n(t120);
                            gm_l29 = t121;
                            uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l29))[4] != 0);
                            if (!t122) {
                                goto gm_lb16;
                            }
                            uint32_t t123 = GM_LD(uint32_t, ((uint8_t *)&gm_l29));
                            gm_l16 = t123;
                            {
                                uint32_t t124 = gm_l16;
                                uint32_t t125 = gm_l5;
                                uint8_t t126 = (!(t124 == t125));
                                if (t126) {
                                    void * t127 = gm_l0;
                                    void * t128 = GM_LD(void *, (((uint8_t *)t127) + 88));
                                    uint64_t t129 = GM_LD(uint64_t, ((((uint8_t *)t127) + 88) + 8));
                                    uint32_t t130 = gm_l16;
                                    if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_srcismcavhg9rl5, 40, 58);
                                    gm_b16_8 t131 = GM_LD(gm_b16_8, ((((uint8_t *)t128) + (uintptr_t)t130 * 88) + 40));
                                    gm_l17 = t131;
                                    gm_l18 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t133 = gm_l18;
                                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint8_t t135 = (t133 < t134);
                                            if (!t135) {
                                                goto gm_lb19;
                                            }
                                            {
                                                void * t136 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                uint64_t t138 = gm_l18;
                                                {
                                                    {
                                                        uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                        gm_l19 = t139;
                                                        void * t140 = gm_l1;
                                                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 40));
                                                        uint64_t t142 = GM_LD(uint64_t, ((((uint8_t *)t140) + 40) + 8));
                                                        uint32_t t143 = gm_l19;
                                                        if ((uintptr_t)t143 >= (uintptr_t)(t142)) gm_trap_index((uintptr_t)t143, t142, gm_srcismcavhg9rl5, 40, 81);
                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t141) + (uintptr_t)t143 * 4));
                                                        uint8_t t145 = (!(t144 == ((uint32_t)4294967295ULL)));
                                                        if (t145) {
                                                            gm_closure t146 = gm_l12;
                                                            uint32_t t147 = gm_l19;
                                                            gm_closure t148 = t146;
                                                            gm_node *ccx149 = t148.cx;
                                                            gm_node cn150; { gm_node *f = gm_find(cx, 587034433); if (f) { cn150 = *f; cn150.next = ccx149; ccx149 = &cn150; } }
                                                            void * t151 = t148.code;
                                                            gm_b0_1 t152;
                                                            if (GM_PTR_TAGGED(t151)) {
                                                                ((void (*)(uint32_t))GM_PTR_UNTAG(t151))(t147);
                                                            } else {
                                                                t152 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t151)(t148.env, ccx149, NULL, t147);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll132;
                                                            }
                                                        }
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 40, 49);
                                                }
gm_lb22:;
                                            }
gm_lb21:;
                                            uint64_t t153 = gm_l18;
                                            uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
                                            gm_l18 = t154;
                                        }
                                    }
                                    goto gm_ls155;
gm_ll132:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb19; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb21; }
                                    }
                                    goto gm_ll119;
gm_ls155:;
gm_lb19:;
                                }
                            }
gm_lb18:;
                        }
                    }
                    goto gm_ls156;
gm_ll119:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb16; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb18; }
                    }
                    goto gm_ll41;
gm_ls156:;
gm_lb16:;
                    {
                        void * t157 = (void *)((uint8_t *)&F.l2);
                        gm_b0_1 t158 = gm_f_push_hbcm1h0((void *)NULL, cx, NULL, t157, &(*(gm_tei40htbc5s42 *)((uint8_t *)&F.l6)));
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                    }
                }
gm_lb3:;
            }
        }
        goto gm_ls159;
gm_ll41:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls159:;
gm_lb1:;
    }
    {
        void * t160 = gm_l0;
        uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t160) + 88) + 8));
        gm_b16_8 t162 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t161, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1gev8o1ql3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t162;
        gm_l22 = ((uint64_t)0ULL);
        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_l21 = t163;
        {
            for (;;) {
                uint64_t t165 = gm_l22;
                uint64_t t166 = gm_l21;
                uint8_t t167 = (t165 < t166);
                if (!t167) {
                    goto gm_lb24;
                }
                {
                    {
                        {
                            uint64_t t168 = gm_l22;
                            gm_l23 = t168;
                            void * t169 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t x174 = t171;
                            uint64_t r172 = (uint64_t)(x174 - ((uint64_t)1ULL)); bool o173 = r172 > x174;
                            if (o173) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 46, 19);
                            uint64_t t175 = r172;
                            uint64_t t176 = gm_l23;
                            uint64_t x179 = t175;
                            uint64_t r177 = (uint64_t)(x179 - t176); bool o178 = r177 > x179;
                            if (o178) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 46, 19);
                            uint64_t t180 = r177;
                            if ((uintptr_t)t180 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t180, t170, gm_srcismcavhg9rl5, 46, 15);
                            void * t181 = (void *)(((uint8_t *)t169) + (uintptr_t)t180 * 96);
                            gm_l24 = t181;
                            void * t182 = gm_l24;
                            gm_b16_8 t183 = GM_LD(gm_b16_8, (((uint8_t *)t182) + 8));
                            gm_l25 = t183;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t185 = gm_l26;
                                    uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t187 = (t185 < t186);
                                    if (!t187) {
                                        goto gm_lb29;
                                    }
                                    {
                                        void * t188 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                        uint64_t t190 = gm_l26;
                                        {
                                            {
                                                uint32_t t191 = GM_LD(uint32_t, (((uint8_t *)t188) + (uintptr_t)t190 * 4));
                                                gm_l27 = t191;
                                                void * t192 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                uint32_t t194 = gm_l27;
                                                if ((uintptr_t)t194 >= (uintptr_t)(t193)) gm_trap_index((uintptr_t)t194, t193, gm_srcismcavhg9rl5, 47, 29);
                                                void * t195 = (void *)(((uint8_t *)t192) + (uintptr_t)t194 * 4);
                                                gm_l28 = t195;
                                                void * t196 = gm_l28;
                                                void * t197 = gm_l28;
                                                uint32_t t198 = GM_LD(uint32_t, ((uint8_t *)t197));
                                                uint32_t r199; bool o200 = __builtin_add_overflow(t198, ((uint32_t)1ULL), &r199);
                                                if (o200) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 47, 29);
                                                uint32_t t201 = r199;
                                                GM_ST(uint32_t, ((uint8_t *)t196), t201);
                                                goto gm_lb32;
                                            }
gm_lb33:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 47, 9);
                                        }
gm_lb32:;
                                    }
gm_lb31:;
                                    uint64_t t202 = gm_l26;
                                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t203;
                                }
                            }
gm_lb29:;
                            void * t204 = gm_l24;
                            void * t205 = GM_LD(void *, ((uint8_t *)&gm_l20));
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            void * t207 = gm_l24;
                            uint32_t t208 = GM_LD(uint32_t, ((uint8_t *)t207));
                            if ((uintptr_t)t208 >= (uintptr_t)(t206)) gm_trap_index((uintptr_t)t208, t206, gm_srcismcavhg9rl5, 48, 19);
                            uint32_t t209 = GM_LD(uint32_t, (((uint8_t *)t205) + (uintptr_t)t208 * 4));
                            GM_ST(uint32_t, (((uint8_t *)t204) + 88), t209);
                            goto gm_lb27;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 44, 5);
                    }
gm_lb27:;
                }
gm_lb26:;
                uint64_t t210 = gm_l22;
                uint64_t t211 = (uint64_t)((uint64_t)t210 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t211;
            }
        }
gm_lb24:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_find_loops_pbf4fm9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_find_loops_pbf4fm9 F;
    void * gm_l0; /* f */
    void * gm_l1; /* dom */
    uint64_t gm_l4; /* k */
    uint32_t gm_l5; /* h */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* p */
    gm_closure gm_l12; /* add */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* p */
    uint32_t gm_l16; /* b */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* p */
    gm_b16_8 gm_l20; /* depth */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* j */
    void * gm_l24; /* l */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint32_t gm_l27; /* b */
    void * gm_l28; /* <tmp> */
    GM_STACK_CHECK(&F, 1536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l29;
    {
        gm_trqfvmjtt4sij t35;
        gm_f_list_sh741iv_s8bq5vr((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t35;
        void * t36 = gm_l0;
        uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 88) + 8));
        gm_b16_8 t38 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t37, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk497im4qpp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t38;
        void * t39 = gm_l1;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 8));
        gm_l4 = t40;
        {
            for (;;) {
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t42 > ((uint64_t)0ULL));
                if (!t43) {
                    goto gm_lb1;
                }
                {
                    uint64_t t44 = gm_l4;
                    uint64_t x47 = t44;
                    uint64_t r45 = (uint64_t)(x47 - ((uint64_t)1ULL)); bool o46 = r45 > x47;
                    if (o46) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 23, 9);
                    uint64_t t48 = r45;
                    gm_l4 = t48;
                    void * t49 = gm_l1;
                    void * t50 = GM_LD(void *, ((uint8_t *)t49));
                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t49) + 8));
                    uint64_t t52 = gm_l4;
                    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcismcavhg9rl5, 24, 14);
                    uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
                    gm_l5 = t53;
                    {
                        uint32_t t54 = gm_l5;
                        gm_trqfvmjtt4sij t55;
                        gm_f_list_go2qg0b_s8bq5vr((void *)&t55, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        gm_trqfvmjtt4sij t56;
                        gm_f_list_go2qg0b_s8bq5vr((void *)&t56, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        gm_tei40htbc5s42 t57;
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t57 + 93, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 94, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t54);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 8), t55);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 48), t56);
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 88), ((uint32_t)1ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 92), ((uint8_t)0));
                        F.l6 = t57;
                    }
                    void * t58 = gm_l0;
                    void * t59 = GM_LD(void *, (((uint8_t *)t58) + 88));
                    uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 88) + 8));
                    uint32_t t61 = gm_l5;
                    if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_srcismcavhg9rl5, 26, 18);
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((((uint8_t *)t59) + (uintptr_t)t61 * 88) + 40));
                    gm_l7 = t62;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t64 = gm_l8;
                            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t66 = (t64 < t65);
                            if (!t66) {
                                goto gm_lb4;
                            }
                            {
                                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t69 = gm_l8;
                                {
                                    {
                                        uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)t67) + (uintptr_t)t69 * 4));
                                        gm_l9 = t70;
                                        {
                                            {
                                                void * t71 = gm_l1;
                                                void * t72 = GM_LD(void *, (((uint8_t *)t71) + 40));
                                                uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t71) + 40) + 8));
                                                uint32_t t74 = gm_l9;
                                                if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcismcavhg9rl5, 26, 41);
                                                uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                                                uint8_t t76 = (!(t75 == ((uint32_t)4294967295ULL)));
                                                if (!t76) {
                                                    goto gm_lb10;
                                                }
                                                void * t77 = gm_l1;
                                                uint32_t t78 = gm_l5;
                                                uint32_t t79 = gm_l9;
                                                uint8_t t80 = gm_f_dominates_c1fcs99(t77, t78, t79);
                                                if (!t80) {
                                                    goto gm_lb10;
                                                }
                                                void * t81 = (void *)(((uint8_t *)&F.l6) + 48);
                                                uint32_t t82 = gm_l9;
                                                gm_b0_1 t83 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t81, t82);
                                                if (gm_unw.kind) {
                                                    goto gm_ll63;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                        }
gm_lb9:;
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 26, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t84 = gm_l8;
                            uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t85;
                        }
                    }
                    goto gm_ls86;
gm_ll63:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb4; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb6; }
                    }
                    goto gm_ll41;
gm_ls86:;
gm_lb4:;
                    uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 48) + 8));
                    uint8_t t88 = ((t87 == ((uint64_t)0ULL)));
                    if (t88) {
                        goto gm_lb3;
                    }
                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    if (!((uint64_t)(t89) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 28, 15);
                    uint32_t t90 = (uint32_t)t89;
                    F.l10 = t90;
                    {
                        gm_trqfvmjtt4sij t91;
                        gm_f_list_go2qg0b_s8bq5vr((void *)&t91, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        F.l11 = t91;
                    }
                    gm_closure t92 = ((gm_closure){(void *)gm_f_add_855f8p4, (void *)&F.h, cx});
                    gm_l12 = t92;
                    void * t93 = GM_LD(void *, ((uint8_t *)&F.l3));
                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                    uint32_t t95 = gm_l5;
                    if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srcismcavhg9rl5, 37, 9);
                    uint32_t t96 = F.l10;
                    GM_ST(uint32_t, (((uint8_t *)t93) + (uintptr_t)t95 * 4), t96);
                    void * t97 = (void *)(((uint8_t *)&F.l6) + 8);
                    uint32_t t98 = gm_l5;
                    gm_b0_1 t99 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_ll41;
                    }
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 48));
                    gm_l13 = t100;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t102 = gm_l14;
                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t104 = (t102 < t103);
                            if (!t104) {
                                goto gm_lb11;
                            }
                            {
                                void * t105 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t107 = gm_l14;
                                {
                                    {
                                        uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
                                        gm_l15 = t108;
                                        gm_closure t109 = gm_l12;
                                        uint32_t t110 = gm_l15;
                                        gm_closure t111 = t109;
                                        gm_node *ccx112 = t111.cx;
                                        gm_node cn113; { gm_node *f = gm_find(cx, 587034433); if (f) { cn113 = *f; cn113.next = ccx112; ccx112 = &cn113; } }
                                        void * t114 = t111.code;
                                        gm_b0_1 t115;
                                        if (GM_PTR_TAGGED(t114)) {
                                            ((void (*)(uint32_t))GM_PTR_UNTAG(t114))(t110);
                                        } else {
                                            t115 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t114)(t111.env, ccx112, NULL, t110);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll101;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 39, 9);
                                }
gm_lb14:;
                            }
gm_lb13:;
                            uint64_t t116 = gm_l14;
                            uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t117;
                        }
                    }
                    goto gm_ls118;
gm_ll101:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb13; }
                    }
                    goto gm_ll41;
gm_ls118:;
gm_lb11:;
                    {
                        for (;;) {
                            void * t120 = (void *)((uint8_t *)&F.l11);
                            gm_t9805qtonbsag t121 = gm_f_pop_570g79n(t120);
                            gm_l29 = t121;
                            uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l29))[4] != 0);
                            if (!t122) {
                                goto gm_lb16;
                            }
                            uint32_t t123 = GM_LD(uint32_t, ((uint8_t *)&gm_l29));
                            gm_l16 = t123;
                            {
                                uint32_t t124 = gm_l16;
                                uint32_t t125 = gm_l5;
                                uint8_t t126 = (!(t124 == t125));
                                if (t126) {
                                    void * t127 = gm_l0;
                                    void * t128 = GM_LD(void *, (((uint8_t *)t127) + 88));
                                    uint64_t t129 = GM_LD(uint64_t, ((((uint8_t *)t127) + 88) + 8));
                                    uint32_t t130 = gm_l16;
                                    if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_srcismcavhg9rl5, 40, 58);
                                    gm_b16_8 t131 = GM_LD(gm_b16_8, ((((uint8_t *)t128) + (uintptr_t)t130 * 88) + 40));
                                    gm_l17 = t131;
                                    gm_l18 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t133 = gm_l18;
                                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint8_t t135 = (t133 < t134);
                                            if (!t135) {
                                                goto gm_lb19;
                                            }
                                            {
                                                void * t136 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                uint64_t t138 = gm_l18;
                                                {
                                                    {
                                                        uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                        gm_l19 = t139;
                                                        void * t140 = gm_l1;
                                                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 40));
                                                        uint64_t t142 = GM_LD(uint64_t, ((((uint8_t *)t140) + 40) + 8));
                                                        uint32_t t143 = gm_l19;
                                                        if ((uintptr_t)t143 >= (uintptr_t)(t142)) gm_trap_index((uintptr_t)t143, t142, gm_srcismcavhg9rl5, 40, 81);
                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t141) + (uintptr_t)t143 * 4));
                                                        uint8_t t145 = (!(t144 == ((uint32_t)4294967295ULL)));
                                                        if (t145) {
                                                            gm_closure t146 = gm_l12;
                                                            uint32_t t147 = gm_l19;
                                                            gm_closure t148 = t146;
                                                            gm_node *ccx149 = t148.cx;
                                                            gm_node cn150; { gm_node *f = gm_find(cx, 587034433); if (f) { cn150 = *f; cn150.next = ccx149; ccx149 = &cn150; } }
                                                            void * t151 = t148.code;
                                                            gm_b0_1 t152;
                                                            if (GM_PTR_TAGGED(t151)) {
                                                                ((void (*)(uint32_t))GM_PTR_UNTAG(t151))(t147);
                                                            } else {
                                                                t152 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t151)(t148.env, ccx149, NULL, t147);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll132;
                                                            }
                                                        }
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 40, 49);
                                                }
gm_lb22:;
                                            }
gm_lb21:;
                                            uint64_t t153 = gm_l18;
                                            uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
                                            gm_l18 = t154;
                                        }
                                    }
                                    goto gm_ls155;
gm_ll132:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb19; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb21; }
                                    }
                                    goto gm_ll119;
gm_ls155:;
gm_lb19:;
                                }
                            }
gm_lb18:;
                        }
                    }
                    goto gm_ls156;
gm_ll119:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb16; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb18; }
                    }
                    goto gm_ll41;
gm_ls156:;
gm_lb16:;
                    {
                        void * t157 = (void *)((uint8_t *)&F.l2);
                        gm_b0_1 t158 = gm_f_push_hbcm1h0_s8bq5vr((void *)NULL, cx, NULL, t157, &(*(gm_tei40htbc5s42 *)((uint8_t *)&F.l6)));
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                    }
                }
gm_lb3:;
            }
        }
        goto gm_ls159;
gm_ll41:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls159:;
gm_lb1:;
    }
    {
        void * t160 = gm_l0;
        uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t160) + 88) + 8));
        gm_b16_8 t162 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t161, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1gev8o1ql3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t162;
        gm_l22 = ((uint64_t)0ULL);
        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_l21 = t163;
        {
            for (;;) {
                uint64_t t165 = gm_l22;
                uint64_t t166 = gm_l21;
                uint8_t t167 = (t165 < t166);
                if (!t167) {
                    goto gm_lb24;
                }
                {
                    {
                        {
                            uint64_t t168 = gm_l22;
                            gm_l23 = t168;
                            void * t169 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t x174 = t171;
                            uint64_t r172 = (uint64_t)(x174 - ((uint64_t)1ULL)); bool o173 = r172 > x174;
                            if (o173) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 46, 19);
                            uint64_t t175 = r172;
                            uint64_t t176 = gm_l23;
                            uint64_t x179 = t175;
                            uint64_t r177 = (uint64_t)(x179 - t176); bool o178 = r177 > x179;
                            if (o178) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 46, 19);
                            uint64_t t180 = r177;
                            if ((uintptr_t)t180 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t180, t170, gm_srcismcavhg9rl5, 46, 15);
                            void * t181 = (void *)(((uint8_t *)t169) + (uintptr_t)t180 * 96);
                            gm_l24 = t181;
                            void * t182 = gm_l24;
                            gm_b16_8 t183 = GM_LD(gm_b16_8, (((uint8_t *)t182) + 8));
                            gm_l25 = t183;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t185 = gm_l26;
                                    uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t187 = (t185 < t186);
                                    if (!t187) {
                                        goto gm_lb29;
                                    }
                                    {
                                        void * t188 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                        uint64_t t190 = gm_l26;
                                        {
                                            {
                                                uint32_t t191 = GM_LD(uint32_t, (((uint8_t *)t188) + (uintptr_t)t190 * 4));
                                                gm_l27 = t191;
                                                void * t192 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                uint32_t t194 = gm_l27;
                                                if ((uintptr_t)t194 >= (uintptr_t)(t193)) gm_trap_index((uintptr_t)t194, t193, gm_srcismcavhg9rl5, 47, 29);
                                                void * t195 = (void *)(((uint8_t *)t192) + (uintptr_t)t194 * 4);
                                                gm_l28 = t195;
                                                void * t196 = gm_l28;
                                                void * t197 = gm_l28;
                                                uint32_t t198 = GM_LD(uint32_t, ((uint8_t *)t197));
                                                uint32_t r199; bool o200 = __builtin_add_overflow(t198, ((uint32_t)1ULL), &r199);
                                                if (o200) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 47, 29);
                                                uint32_t t201 = r199;
                                                GM_ST(uint32_t, ((uint8_t *)t196), t201);
                                                goto gm_lb32;
                                            }
gm_lb33:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 47, 9);
                                        }
gm_lb32:;
                                    }
gm_lb31:;
                                    uint64_t t202 = gm_l26;
                                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t203;
                                }
                            }
gm_lb29:;
                            void * t204 = gm_l24;
                            void * t205 = GM_LD(void *, ((uint8_t *)&gm_l20));
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            void * t207 = gm_l24;
                            uint32_t t208 = GM_LD(uint32_t, ((uint8_t *)t207));
                            if ((uintptr_t)t208 >= (uintptr_t)(t206)) gm_trap_index((uintptr_t)t208, t206, gm_srcismcavhg9rl5, 48, 19);
                            uint32_t t209 = GM_LD(uint32_t, (((uint8_t *)t205) + (uintptr_t)t208 * 4));
                            GM_ST(uint32_t, (((uint8_t *)t204) + 88), t209);
                            goto gm_lb27;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 44, 5);
                    }
gm_lb27:;
                }
gm_lb26:;
                uint64_t t210 = gm_l22;
                uint64_t t211 = (uint64_t)((uint64_t)t210 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t211;
            }
        }
gm_lb24:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_find_loops_pbf4fm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_find_loops_pbf4fm9 F;
    void * gm_l0; /* f */
    void * gm_l1; /* dom */
    uint64_t gm_l4; /* k */
    uint32_t gm_l5; /* h */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* p */
    gm_closure gm_l12; /* add */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* p */
    uint32_t gm_l16; /* b */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* p */
    gm_b16_8 gm_l20; /* depth */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* j */
    void * gm_l24; /* l */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint32_t gm_l27; /* b */
    void * gm_l28; /* <tmp> */
    GM_STACK_CHECK(&F, 1536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l29;
    {
        gm_trqfvmjtt4sij t35;
        gm_f_list_sh741iv_sso7d0d((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t35;
        void * t36 = gm_l0;
        uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 88) + 8));
        gm_b16_8 t38 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t37, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk497im4qpp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t38;
        void * t39 = gm_l1;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 8));
        gm_l4 = t40;
        {
            for (;;) {
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t42 > ((uint64_t)0ULL));
                if (!t43) {
                    goto gm_lb1;
                }
                {
                    uint64_t t44 = gm_l4;
                    uint64_t x47 = t44;
                    uint64_t r45 = (uint64_t)(x47 - ((uint64_t)1ULL)); bool o46 = r45 > x47;
                    if (o46) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 23, 9);
                    uint64_t t48 = r45;
                    gm_l4 = t48;
                    void * t49 = gm_l1;
                    void * t50 = GM_LD(void *, ((uint8_t *)t49));
                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t49) + 8));
                    uint64_t t52 = gm_l4;
                    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcismcavhg9rl5, 24, 14);
                    uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
                    gm_l5 = t53;
                    {
                        uint32_t t54 = gm_l5;
                        gm_trqfvmjtt4sij t55;
                        gm_f_list_go2qg0b_sso7d0d((void *)&t55, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        gm_trqfvmjtt4sij t56;
                        gm_f_list_go2qg0b_sso7d0d((void *)&t56, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        gm_tei40htbc5s42 t57;
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t57 + 93, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 94, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t54);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 8), t55);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 48), t56);
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 88), ((uint32_t)1ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 92), ((uint8_t)0));
                        F.l6 = t57;
                    }
                    void * t58 = gm_l0;
                    void * t59 = GM_LD(void *, (((uint8_t *)t58) + 88));
                    uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 88) + 8));
                    uint32_t t61 = gm_l5;
                    if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_srcismcavhg9rl5, 26, 18);
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((((uint8_t *)t59) + (uintptr_t)t61 * 88) + 40));
                    gm_l7 = t62;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t64 = gm_l8;
                            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t66 = (t64 < t65);
                            if (!t66) {
                                goto gm_lb4;
                            }
                            {
                                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t69 = gm_l8;
                                {
                                    {
                                        uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)t67) + (uintptr_t)t69 * 4));
                                        gm_l9 = t70;
                                        {
                                            {
                                                void * t71 = gm_l1;
                                                void * t72 = GM_LD(void *, (((uint8_t *)t71) + 40));
                                                uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t71) + 40) + 8));
                                                uint32_t t74 = gm_l9;
                                                if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcismcavhg9rl5, 26, 41);
                                                uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                                                uint8_t t76 = (!(t75 == ((uint32_t)4294967295ULL)));
                                                if (!t76) {
                                                    goto gm_lb10;
                                                }
                                                void * t77 = gm_l1;
                                                uint32_t t78 = gm_l5;
                                                uint32_t t79 = gm_l9;
                                                uint8_t t80 = gm_f_dominates_c1fcs99(t77, t78, t79);
                                                if (!t80) {
                                                    goto gm_lb10;
                                                }
                                                void * t81 = (void *)(((uint8_t *)&F.l6) + 48);
                                                uint32_t t82 = gm_l9;
                                                gm_b0_1 t83 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t81, t82);
                                                if (gm_unw.kind) {
                                                    goto gm_ll63;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                        }
gm_lb9:;
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 26, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t84 = gm_l8;
                            uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t85;
                        }
                    }
                    goto gm_ls86;
gm_ll63:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb4; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb6; }
                    }
                    goto gm_ll41;
gm_ls86:;
gm_lb4:;
                    uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 48) + 8));
                    uint8_t t88 = ((t87 == ((uint64_t)0ULL)));
                    if (t88) {
                        goto gm_lb3;
                    }
                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    if (!((uint64_t)(t89) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 28, 15);
                    uint32_t t90 = (uint32_t)t89;
                    F.l10 = t90;
                    {
                        gm_trqfvmjtt4sij t91;
                        gm_f_list_go2qg0b_sso7d0d((void *)&t91, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                        F.l11 = t91;
                    }
                    gm_closure t92 = ((gm_closure){(void *)gm_f_add_855f8p4, (void *)&F.h, cx});
                    gm_l12 = t92;
                    void * t93 = GM_LD(void *, ((uint8_t *)&F.l3));
                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                    uint32_t t95 = gm_l5;
                    if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srcismcavhg9rl5, 37, 9);
                    uint32_t t96 = F.l10;
                    GM_ST(uint32_t, (((uint8_t *)t93) + (uintptr_t)t95 * 4), t96);
                    void * t97 = (void *)(((uint8_t *)&F.l6) + 8);
                    uint32_t t98 = gm_l5;
                    gm_b0_1 t99 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_ll41;
                    }
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 48));
                    gm_l13 = t100;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t102 = gm_l14;
                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t104 = (t102 < t103);
                            if (!t104) {
                                goto gm_lb11;
                            }
                            {
                                void * t105 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t107 = gm_l14;
                                {
                                    {
                                        uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
                                        gm_l15 = t108;
                                        gm_closure t109 = gm_l12;
                                        uint32_t t110 = gm_l15;
                                        gm_closure t111 = t109;
                                        gm_node *ccx112 = t111.cx;
                                        gm_node cn113; { gm_node *f = gm_find(cx, 587034433); if (f) { cn113 = *f; cn113.next = ccx112; ccx112 = &cn113; } }
                                        void * t114 = t111.code;
                                        gm_b0_1 t115;
                                        if (GM_PTR_TAGGED(t114)) {
                                            ((void (*)(uint32_t))GM_PTR_UNTAG(t114))(t110);
                                        } else {
                                            t115 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t114)(t111.env, ccx112, NULL, t110);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll101;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 39, 9);
                                }
gm_lb14:;
                            }
gm_lb13:;
                            uint64_t t116 = gm_l14;
                            uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t117;
                        }
                    }
                    goto gm_ls118;
gm_ll101:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb13; }
                    }
                    goto gm_ll41;
gm_ls118:;
gm_lb11:;
                    {
                        for (;;) {
                            void * t120 = (void *)((uint8_t *)&F.l11);
                            gm_t9805qtonbsag t121 = gm_f_pop_570g79n(t120);
                            gm_l29 = t121;
                            uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l29))[4] != 0);
                            if (!t122) {
                                goto gm_lb16;
                            }
                            uint32_t t123 = GM_LD(uint32_t, ((uint8_t *)&gm_l29));
                            gm_l16 = t123;
                            {
                                uint32_t t124 = gm_l16;
                                uint32_t t125 = gm_l5;
                                uint8_t t126 = (!(t124 == t125));
                                if (t126) {
                                    void * t127 = gm_l0;
                                    void * t128 = GM_LD(void *, (((uint8_t *)t127) + 88));
                                    uint64_t t129 = GM_LD(uint64_t, ((((uint8_t *)t127) + 88) + 8));
                                    uint32_t t130 = gm_l16;
                                    if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_srcismcavhg9rl5, 40, 58);
                                    gm_b16_8 t131 = GM_LD(gm_b16_8, ((((uint8_t *)t128) + (uintptr_t)t130 * 88) + 40));
                                    gm_l17 = t131;
                                    gm_l18 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t133 = gm_l18;
                                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint8_t t135 = (t133 < t134);
                                            if (!t135) {
                                                goto gm_lb19;
                                            }
                                            {
                                                void * t136 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                uint64_t t138 = gm_l18;
                                                {
                                                    {
                                                        uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                        gm_l19 = t139;
                                                        void * t140 = gm_l1;
                                                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 40));
                                                        uint64_t t142 = GM_LD(uint64_t, ((((uint8_t *)t140) + 40) + 8));
                                                        uint32_t t143 = gm_l19;
                                                        if ((uintptr_t)t143 >= (uintptr_t)(t142)) gm_trap_index((uintptr_t)t143, t142, gm_srcismcavhg9rl5, 40, 81);
                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t141) + (uintptr_t)t143 * 4));
                                                        uint8_t t145 = (!(t144 == ((uint32_t)4294967295ULL)));
                                                        if (t145) {
                                                            gm_closure t146 = gm_l12;
                                                            uint32_t t147 = gm_l19;
                                                            gm_closure t148 = t146;
                                                            gm_node *ccx149 = t148.cx;
                                                            gm_node cn150; { gm_node *f = gm_find(cx, 587034433); if (f) { cn150 = *f; cn150.next = ccx149; ccx149 = &cn150; } }
                                                            void * t151 = t148.code;
                                                            gm_b0_1 t152;
                                                            if (GM_PTR_TAGGED(t151)) {
                                                                ((void (*)(uint32_t))GM_PTR_UNTAG(t151))(t147);
                                                            } else {
                                                                t152 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t151)(t148.env, ccx149, NULL, t147);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll132;
                                                            }
                                                        }
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 40, 49);
                                                }
gm_lb22:;
                                            }
gm_lb21:;
                                            uint64_t t153 = gm_l18;
                                            uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
                                            gm_l18 = t154;
                                        }
                                    }
                                    goto gm_ls155;
gm_ll132:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb19; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb21; }
                                    }
                                    goto gm_ll119;
gm_ls155:;
gm_lb19:;
                                }
                            }
gm_lb18:;
                        }
                    }
                    goto gm_ls156;
gm_ll119:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb16; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb18; }
                    }
                    goto gm_ll41;
gm_ls156:;
gm_lb16:;
                    {
                        void * t157 = (void *)((uint8_t *)&F.l2);
                        gm_b0_1 t158 = gm_f_push_hbcm1h0_sso7d0d((void *)NULL, cx, NULL, t157, &(*(gm_tei40htbc5s42 *)((uint8_t *)&F.l6)));
                        if (gm_unw.kind) {
                            goto gm_ll41;
                        }
                    }
                }
gm_lb3:;
            }
        }
        goto gm_ls159;
gm_ll41:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls159:;
gm_lb1:;
    }
    {
        void * t160 = gm_l0;
        uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t160) + 88) + 8));
        gm_b16_8 t162 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t161, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1gev8o1ql3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t162;
        gm_l22 = ((uint64_t)0ULL);
        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_l21 = t163;
        {
            for (;;) {
                uint64_t t165 = gm_l22;
                uint64_t t166 = gm_l21;
                uint8_t t167 = (t165 < t166);
                if (!t167) {
                    goto gm_lb24;
                }
                {
                    {
                        {
                            uint64_t t168 = gm_l22;
                            gm_l23 = t168;
                            void * t169 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t x174 = t171;
                            uint64_t r172 = (uint64_t)(x174 - ((uint64_t)1ULL)); bool o173 = r172 > x174;
                            if (o173) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 46, 19);
                            uint64_t t175 = r172;
                            uint64_t t176 = gm_l23;
                            uint64_t x179 = t175;
                            uint64_t r177 = (uint64_t)(x179 - t176); bool o178 = r177 > x179;
                            if (o178) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 46, 19);
                            uint64_t t180 = r177;
                            if ((uintptr_t)t180 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t180, t170, gm_srcismcavhg9rl5, 46, 15);
                            void * t181 = (void *)(((uint8_t *)t169) + (uintptr_t)t180 * 96);
                            gm_l24 = t181;
                            void * t182 = gm_l24;
                            gm_b16_8 t183 = GM_LD(gm_b16_8, (((uint8_t *)t182) + 8));
                            gm_l25 = t183;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t185 = gm_l26;
                                    uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t187 = (t185 < t186);
                                    if (!t187) {
                                        goto gm_lb29;
                                    }
                                    {
                                        void * t188 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                        uint64_t t190 = gm_l26;
                                        {
                                            {
                                                uint32_t t191 = GM_LD(uint32_t, (((uint8_t *)t188) + (uintptr_t)t190 * 4));
                                                gm_l27 = t191;
                                                void * t192 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                uint32_t t194 = gm_l27;
                                                if ((uintptr_t)t194 >= (uintptr_t)(t193)) gm_trap_index((uintptr_t)t194, t193, gm_srcismcavhg9rl5, 47, 29);
                                                void * t195 = (void *)(((uint8_t *)t192) + (uintptr_t)t194 * 4);
                                                gm_l28 = t195;
                                                void * t196 = gm_l28;
                                                void * t197 = gm_l28;
                                                uint32_t t198 = GM_LD(uint32_t, ((uint8_t *)t197));
                                                uint32_t r199; bool o200 = __builtin_add_overflow(t198, ((uint32_t)1ULL), &r199);
                                                if (o200) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 47, 29);
                                                uint32_t t201 = r199;
                                                GM_ST(uint32_t, ((uint8_t *)t196), t201);
                                                goto gm_lb32;
                                            }
gm_lb33:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 47, 9);
                                        }
gm_lb32:;
                                    }
gm_lb31:;
                                    uint64_t t202 = gm_l26;
                                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t203;
                                }
                            }
gm_lb29:;
                            void * t204 = gm_l24;
                            void * t205 = GM_LD(void *, ((uint8_t *)&gm_l20));
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            void * t207 = gm_l24;
                            uint32_t t208 = GM_LD(uint32_t, ((uint8_t *)t207));
                            if ((uintptr_t)t208 >= (uintptr_t)(t206)) gm_trap_index((uintptr_t)t208, t206, gm_srcismcavhg9rl5, 48, 19);
                            uint32_t t209 = GM_LD(uint32_t, (((uint8_t *)t205) + (uintptr_t)t208 * 4));
                            GM_ST(uint32_t, (((uint8_t *)t204) + 88), t209);
                            goto gm_lb27;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 44, 5);
                    }
gm_lb27:;
                }
gm_lb26:;
                uint64_t t210 = gm_l22;
                uint64_t t211 = (uint64_t)((uint64_t)t210 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t211;
            }
        }
gm_lb24:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ct7c12b(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j82rb7a(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_j82rb7a F;
    uint32_t gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 91u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_tf5srh4mp4b3i gm_l2;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&((struct gm_fr_thread_jumps_rtpjf05 *)((&F.h)->up))->l43) + 8));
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
        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 158, 55);
    }
gm_lb1:;
    uint8_t t10 = gm_l1;
    if (t10) {
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_thread_jumps_rtpjf05 *)((&F.h)->up))->l40));
        uint64_t r12; bool o13 = __builtin_add_overflow(t11, ((uint64_t)1ULL), &r12);
        if (o13) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 158, 96);
        uint64_t t14 = r12;
        GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_thread_jumps_rtpjf05 *)((&F.h)->up))->l40), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_improve_flow_dekvvag(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_improve_flow_dekvvag F;
    void * gm_l0; /* f */
    void * gm_l1; /* m */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* a */
    uint8_t gm_l5; /* s */
    uint8_t gm_l6; /* b */
    uint8_t gm_l7; /* loops */
    uint8_t gm_l9; /* a */
    uint8_t gm_l10; /* b */
    GM_STACK_CHECK(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l11;
    gm_trqfvmjtt4sij gm_l12;
    gm_b16_8 gm_l13;
    uint8_t gm_l14;
    gm_l3 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)4ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t12 = gm_l0;
                        uint8_t t13 = gm_f_thread_jumps_rtpjf05((void *)NULL, cx, NULL, t12);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l4 = t13;
                        uint8_t t14 = gm_l4;
                        if (t14) {
                            void * t15 = gm_l0;
                            void * t16 = gm_l1;
                            gm_b0_1 t17 = gm_f_simplify_4a96d0e((void *)NULL, cx, NULL, t15, t16, ((uint32_t)1ULL), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t18 = gm_l0;
                        uint8_t t19 = gm_f_make_switches_k79v28u((void *)NULL, cx, NULL, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l5 = t19;
                        void * t20 = gm_l0;
                        uint8_t t21 = gm_f_convert_branches_s33ju3u((void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = t21;
                        uint8_t t22 = gm_l5;
                        if (t22) {
                            gm_l11 = ((uint8_t)1);
                        } else {
                            uint8_t t23 = gm_l6;
                            gm_l11 = t23;
                        }
                        uint8_t t24 = gm_l11;
                        if (t24) {
                            void * t25 = gm_l0;
                            void * t26 = gm_l1;
                            gm_b0_1 t27 = gm_f_simplify_4a96d0e((void *)NULL, cx, NULL, t25, t26, ((uint32_t)1ULL), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t28 = gm_l4;
                                uint8_t t29 = (uint8_t)!t28;
                                if (!t29) {
                                    goto gm_lb7;
                                }
                                uint8_t t30 = gm_l6;
                                uint8_t t31 = (uint8_t)!t30;
                                if (!t31) {
                                    goto gm_lb7;
                                }
                                goto gm_lb1;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 353, 5);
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
    gm_l7 = ((uint8_t)0);
    {
        void * t34 = gm_l0;
        gm_te82engiqkm1j t35;
        gm_f_dominators_g74qqe3((void *)&t35, (void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t35;
    }
    {
        void * t36 = gm_l0;
        void * t37 = (void *)((uint8_t *)&F.l8);
        gm_f_find_loops_pbf4fm9((void *)&gm_l12, (void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
    gm_l13 = t38;
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
    uint8_t t40 = (t39 > ((uint64_t)0ULL));
    gm_l7 = t40;
    uint8_t t41 = gm_l7;
    uint8_t t42 = (uint8_t)!t41;
    if (t42) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t43 = gm_l0;
    gm_b0_1 t44 = gm_f_make_preheaders_s218p5q((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = gm_l0;
    uint8_t t46 = gm_f_hoist_8d7evsd((void *)NULL, cx, NULL, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t46) {
        void * t47 = gm_l0;
        void * t48 = gm_l1;
        gm_b0_1 t49 = gm_f_simplify_4a96d0e((void *)NULL, cx, NULL, t47, t48, ((uint32_t)1ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t50 = gm_l0;
    gm_b0_1 t51 = gm_f_make_preheaders_s218p5q((void *)NULL, cx, NULL, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t52 = gm_l0;
    uint8_t t53 = gm_f_vectorize_4tfd533((void *)NULL, cx, NULL, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t53) {
        void * t54 = gm_l0;
        void * t55 = gm_l1;
        gm_b0_1 t56 = gm_f_simplify_4a96d0e((void *)NULL, cx, NULL, t54, t55, ((uint32_t)2ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t57 = gm_l0;
    gm_b0_1 t58 = gm_f_make_preheaders_s218p5q((void *)NULL, cx, NULL, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t59 = gm_l0;
    uint8_t t60 = gm_f_invert_loops_3plf9id((void *)NULL, cx, NULL, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t60) {
        void * t61 = gm_l0;
        void * t62 = gm_l1;
        gm_b0_1 t63 = gm_f_simplify_4a96d0e((void *)NULL, cx, NULL, t61, t62, ((uint32_t)1ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t64 = gm_l0;
        gm_b0_1 t65 = gm_f_make_preheaders_s218p5q((void *)NULL, cx, NULL, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t66 = gm_l0;
        uint8_t t67 = gm_f_hoist_8d7evsd((void *)NULL, cx, NULL, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t67;
        void * t68 = gm_l0;
        uint8_t t69 = gm_f_carry_loads_521g0nj((void *)NULL, cx, NULL, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t69;
        uint8_t t70 = gm_l9;
        if (t70) {
            gm_l14 = ((uint8_t)1);
        } else {
            uint8_t t71 = gm_l10;
            gm_l14 = t71;
        }
        uint8_t t72 = gm_l14;
        if (t72) {
            void * t73 = gm_l0;
            void * t74 = gm_l1;
            gm_b0_1 t75 = gm_f_simplify_4a96d0e((void *)NULL, cx, NULL, t73, t74, ((uint32_t)1ULL), ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t76 = gm_l0;
    gm_b0_1 t77 = gm_f_align_loops_5i7era9((void *)NULL, cx, NULL, t76);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_improve_flow_dekvvag_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_improve_flow_dekvvag F;
    void * gm_l0; /* f */
    void * gm_l1; /* m */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* a */
    uint8_t gm_l5; /* s */
    uint8_t gm_l6; /* b */
    uint8_t gm_l7; /* loops */
    uint8_t gm_l9; /* a */
    uint8_t gm_l10; /* b */
    GM_STACK_CHECK(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l11;
    gm_trqfvmjtt4sij gm_l12;
    gm_b16_8 gm_l13;
    uint8_t gm_l14;
    gm_l3 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)4ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t12 = gm_l0;
                        uint8_t t13 = gm_f_thread_jumps_rtpjf05_s8bq5vr((void *)NULL, cx, NULL, t12);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l4 = t13;
                        uint8_t t14 = gm_l4;
                        if (t14) {
                            void * t15 = gm_l0;
                            void * t16 = gm_l1;
                            gm_b0_1 t17 = gm_f_simplify_4a96d0e_s8bq5vr((void *)NULL, cx, NULL, t15, t16, ((uint32_t)1ULL), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t18 = gm_l0;
                        uint8_t t19 = gm_f_make_switches_k79v28u_s8bq5vr((void *)NULL, cx, NULL, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l5 = t19;
                        void * t20 = gm_l0;
                        uint8_t t21 = gm_f_convert_branches_s33ju3u_s8bq5vr((void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = t21;
                        uint8_t t22 = gm_l5;
                        if (t22) {
                            gm_l11 = ((uint8_t)1);
                        } else {
                            uint8_t t23 = gm_l6;
                            gm_l11 = t23;
                        }
                        uint8_t t24 = gm_l11;
                        if (t24) {
                            void * t25 = gm_l0;
                            void * t26 = gm_l1;
                            gm_b0_1 t27 = gm_f_simplify_4a96d0e_s8bq5vr((void *)NULL, cx, NULL, t25, t26, ((uint32_t)1ULL), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t28 = gm_l4;
                                uint8_t t29 = (uint8_t)!t28;
                                if (!t29) {
                                    goto gm_lb7;
                                }
                                uint8_t t30 = gm_l6;
                                uint8_t t31 = (uint8_t)!t30;
                                if (!t31) {
                                    goto gm_lb7;
                                }
                                goto gm_lb1;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 353, 5);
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
    gm_l7 = ((uint8_t)0);
    {
        void * t34 = gm_l0;
        gm_te82engiqkm1j t35;
        gm_f_dominators_g74qqe3_s8bq5vr((void *)&t35, (void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t35;
    }
    {
        void * t36 = gm_l0;
        void * t37 = (void *)((uint8_t *)&F.l8);
        gm_f_find_loops_pbf4fm9_s8bq5vr((void *)&gm_l12, (void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
    gm_l13 = t38;
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
    uint8_t t40 = (t39 > ((uint64_t)0ULL));
    gm_l7 = t40;
    uint8_t t41 = gm_l7;
    uint8_t t42 = (uint8_t)!t41;
    if (t42) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t43 = gm_l0;
    gm_b0_1 t44 = gm_f_make_preheaders_s218p5q_s8bq5vr((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = gm_l0;
    uint8_t t46 = gm_f_hoist_8d7evsd_s8bq5vr((void *)NULL, cx, NULL, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t46) {
        void * t47 = gm_l0;
        void * t48 = gm_l1;
        gm_b0_1 t49 = gm_f_simplify_4a96d0e_s8bq5vr((void *)NULL, cx, NULL, t47, t48, ((uint32_t)1ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t50 = gm_l0;
    gm_b0_1 t51 = gm_f_make_preheaders_s218p5q_s8bq5vr((void *)NULL, cx, NULL, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t52 = gm_l0;
    uint8_t t53 = gm_f_vectorize_4tfd533_s8bq5vr((void *)NULL, cx, NULL, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t53) {
        void * t54 = gm_l0;
        void * t55 = gm_l1;
        gm_b0_1 t56 = gm_f_simplify_4a96d0e_s8bq5vr((void *)NULL, cx, NULL, t54, t55, ((uint32_t)2ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t57 = gm_l0;
    gm_b0_1 t58 = gm_f_make_preheaders_s218p5q_s8bq5vr((void *)NULL, cx, NULL, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t59 = gm_l0;
    uint8_t t60 = gm_f_invert_loops_3plf9id_s8bq5vr((void *)NULL, cx, NULL, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t60) {
        void * t61 = gm_l0;
        void * t62 = gm_l1;
        gm_b0_1 t63 = gm_f_simplify_4a96d0e_s8bq5vr((void *)NULL, cx, NULL, t61, t62, ((uint32_t)1ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t64 = gm_l0;
        gm_b0_1 t65 = gm_f_make_preheaders_s218p5q_s8bq5vr((void *)NULL, cx, NULL, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t66 = gm_l0;
        uint8_t t67 = gm_f_hoist_8d7evsd_s8bq5vr((void *)NULL, cx, NULL, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t67;
        void * t68 = gm_l0;
        uint8_t t69 = gm_f_carry_loads_521g0nj_s8bq5vr((void *)NULL, cx, NULL, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t69;
        uint8_t t70 = gm_l9;
        if (t70) {
            gm_l14 = ((uint8_t)1);
        } else {
            uint8_t t71 = gm_l10;
            gm_l14 = t71;
        }
        uint8_t t72 = gm_l14;
        if (t72) {
            void * t73 = gm_l0;
            void * t74 = gm_l1;
            gm_b0_1 t75 = gm_f_simplify_4a96d0e_s8bq5vr((void *)NULL, cx, NULL, t73, t74, ((uint32_t)1ULL), ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t76 = gm_l0;
    gm_b0_1 t77 = gm_f_align_loops_5i7era9_s8bq5vr((void *)NULL, cx, NULL, t76);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_improve_flow_dekvvag_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_improve_flow_dekvvag F;
    void * gm_l0; /* f */
    void * gm_l1; /* m */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* a */
    uint8_t gm_l5; /* s */
    uint8_t gm_l6; /* b */
    uint8_t gm_l7; /* loops */
    uint8_t gm_l9; /* a */
    uint8_t gm_l10; /* b */
    GM_STACK_CHECK(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l11;
    gm_trqfvmjtt4sij gm_l12;
    gm_b16_8 gm_l13;
    uint8_t gm_l14;
    gm_l3 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)4ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t12 = gm_l0;
                        uint8_t t13 = gm_f_thread_jumps_rtpjf05_sso7d0d((void *)NULL, cx, NULL, t12);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l4 = t13;
                        uint8_t t14 = gm_l4;
                        if (t14) {
                            void * t15 = gm_l0;
                            void * t16 = gm_l1;
                            gm_b0_1 t17 = gm_f_simplify_4a96d0e_sso7d0d((void *)NULL, cx, NULL, t15, t16, ((uint32_t)1ULL), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t18 = gm_l0;
                        uint8_t t19 = gm_f_make_switches_k79v28u_sso7d0d((void *)NULL, cx, NULL, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l5 = t19;
                        void * t20 = gm_l0;
                        uint8_t t21 = gm_f_convert_branches_s33ju3u_sso7d0d((void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = t21;
                        uint8_t t22 = gm_l5;
                        if (t22) {
                            gm_l11 = ((uint8_t)1);
                        } else {
                            uint8_t t23 = gm_l6;
                            gm_l11 = t23;
                        }
                        uint8_t t24 = gm_l11;
                        if (t24) {
                            void * t25 = gm_l0;
                            void * t26 = gm_l1;
                            gm_b0_1 t27 = gm_f_simplify_4a96d0e_sso7d0d((void *)NULL, cx, NULL, t25, t26, ((uint32_t)1ULL), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t28 = gm_l4;
                                uint8_t t29 = (uint8_t)!t28;
                                if (!t29) {
                                    goto gm_lb7;
                                }
                                uint8_t t30 = gm_l6;
                                uint8_t t31 = (uint8_t)!t30;
                                if (!t31) {
                                    goto gm_lb7;
                                }
                                goto gm_lb1;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 353, 5);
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
    gm_l7 = ((uint8_t)0);
    {
        void * t34 = gm_l0;
        gm_te82engiqkm1j t35;
        gm_f_dominators_g74qqe3_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t35;
    }
    {
        void * t36 = gm_l0;
        void * t37 = (void *)((uint8_t *)&F.l8);
        gm_f_find_loops_pbf4fm9_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
    gm_l13 = t38;
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
    uint8_t t40 = (t39 > ((uint64_t)0ULL));
    gm_l7 = t40;
    uint8_t t41 = gm_l7;
    uint8_t t42 = (uint8_t)!t41;
    if (t42) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t43 = gm_l0;
    gm_b0_1 t44 = gm_f_make_preheaders_s218p5q_sso7d0d((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = gm_l0;
    uint8_t t46 = gm_f_hoist_8d7evsd_sso7d0d((void *)NULL, cx, NULL, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t46) {
        void * t47 = gm_l0;
        void * t48 = gm_l1;
        gm_b0_1 t49 = gm_f_simplify_4a96d0e_sso7d0d((void *)NULL, cx, NULL, t47, t48, ((uint32_t)1ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t50 = gm_l0;
    gm_b0_1 t51 = gm_f_make_preheaders_s218p5q_sso7d0d((void *)NULL, cx, NULL, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t52 = gm_l0;
    uint8_t t53 = gm_f_vectorize_4tfd533_sso7d0d((void *)NULL, cx, NULL, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t53) {
        void * t54 = gm_l0;
        void * t55 = gm_l1;
        gm_b0_1 t56 = gm_f_simplify_4a96d0e_sso7d0d((void *)NULL, cx, NULL, t54, t55, ((uint32_t)2ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t57 = gm_l0;
    gm_b0_1 t58 = gm_f_make_preheaders_s218p5q_sso7d0d((void *)NULL, cx, NULL, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t59 = gm_l0;
    uint8_t t60 = gm_f_invert_loops_3plf9id_sso7d0d((void *)NULL, cx, NULL, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t60) {
        void * t61 = gm_l0;
        void * t62 = gm_l1;
        gm_b0_1 t63 = gm_f_simplify_4a96d0e_sso7d0d((void *)NULL, cx, NULL, t61, t62, ((uint32_t)1ULL), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t64 = gm_l0;
        gm_b0_1 t65 = gm_f_make_preheaders_s218p5q_sso7d0d((void *)NULL, cx, NULL, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t66 = gm_l0;
        uint8_t t67 = gm_f_hoist_8d7evsd_sso7d0d((void *)NULL, cx, NULL, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t67;
        void * t68 = gm_l0;
        uint8_t t69 = gm_f_carry_loads_521g0nj_sso7d0d((void *)NULL, cx, NULL, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t69;
        uint8_t t70 = gm_l9;
        if (t70) {
            gm_l14 = ((uint8_t)1);
        } else {
            uint8_t t71 = gm_l10;
            gm_l14 = t71;
        }
        uint8_t t72 = gm_l14;
        if (t72) {
            void * t73 = gm_l0;
            void * t74 = gm_l1;
            gm_b0_1 t75 = gm_f_simplify_4a96d0e_sso7d0d((void *)NULL, cx, NULL, t73, t74, ((uint32_t)1ULL), ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t76 = gm_l0;
    gm_b0_1 t77 = gm_f_align_loops_5i7era9_sso7d0d((void *)NULL, cx, NULL, t76);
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
__attribute__((aligned(4))) void gm_f_remove_pred_h4c1fge(void * a0, uint32_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_remove_pred_h4c1fge F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    uint64_t gm_l2; /* k */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* v */
    void * gm_l6; /* i */
    uint32_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 438u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 88));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 88) + 8));
    uint32_t t15 = gm_l1;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcismcavhg9rl5, 207, 9);
    void * t16 = (void *)((((uint8_t *)t13) + (uintptr_t)t15 * 88) + 40);
    uint64_t t17 = gm_l2;
    uint32_t t18 = gm_f_remove_10muhi8(t16, t17);
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 88));
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 88) + 8));
    uint32_t t22 = gm_l1;
    if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcismcavhg9rl5, 208, 14);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t20) + (uintptr_t)t22 * 88));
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
                        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t27) + (uintptr_t)t29 * 4));
                        gm_l5 = t30;
                        void * t31 = gm_l0;
                        void * t32 = GM_LD(void *, (((uint8_t *)t31) + 8));
                        uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 8) + 8));
                        uint32_t t34 = gm_l5;
                        if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srcismcavhg9rl5, 209, 15);
                        void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 40);
                        gm_l6 = t35;
                        void * t36 = gm_l6;
                        gm_t9qkh0rsooc8d t37 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t36));
                        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                        uint8_t t39 = (uint8_t)(!(t38 == ((uint8_t)7ULL)));
                        gm_t9qkh0rsooc8d t40;
                        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)7ULL));
                        if (t39) {
                            goto gm_lb1;
                        }
                        void * t41 = gm_l6;
                        uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t41) + 20));
                        uint64_t t43 = gm_l2;
                        if (!((uint64_t)(t43) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 211, 24);
                        uint32_t t44 = (uint32_t)t43;
                        uint32_t r45; bool o46 = __builtin_add_overflow(t42, t44, &r45);
                        if (o46) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 211, 18);
                        uint32_t t47 = r45;
                        gm_l8 = t47;
                        void * t48 = gm_l6;
                        uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t48) + 20));
                        void * t50 = gm_l6;
                        uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t50) + 24));
                        uint32_t r52; bool o53 = __builtin_add_overflow(t49, t51, &r52);
                        if (o53) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 211, 35);
                        uint32_t t54 = r52;
                        uint32_t x57 = t54;
                        uint32_t r55 = (uint32_t)(x57 - ((uint32_t)1ULL)); bool o56 = r55 > x57;
                        if (o56) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 211, 35);
                        uint32_t t58 = r55;
                        gm_l7 = t58;
                        {
                            for (;;) {
                                uint32_t t59 = gm_l8;
                                uint32_t t60 = gm_l7;
                                uint8_t t61 = (t59 < t60);
                                if (!t61) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            uint32_t t62 = gm_l8;
                                            gm_l9 = t62;
                                            void * t63 = gm_l0;
                                            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 48));
                                            uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 48) + 8));
                                            uint32_t t66 = gm_l9;
                                            if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcismcavhg9rl5, 211, 51);
                                            void * t67 = gm_l0;
                                            void * t68 = GM_LD(void *, (((uint8_t *)t67) + 48));
                                            uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t67) + 48) + 8));
                                            uint32_t t70 = gm_l9;
                                            uint32_t r71; bool o72 = __builtin_add_overflow(t70, ((uint32_t)1ULL), &r71);
                                            if (o72) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 211, 70);
                                            uint32_t t73 = r71;
                                            if ((uintptr_t)t73 >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)t73, t69, gm_srcismcavhg9rl5, 211, 63);
                                            uint32_t t74 = GM_LD(uint32_t, (((uint8_t *)t68) + (uintptr_t)t73 * 4));
                                            GM_ST(uint32_t, (((uint8_t *)t64) + (uintptr_t)t66 * 4), t74);
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 211, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint32_t t75 = gm_l8;
                                uint32_t t76 = (uint32_t)((uint32_t)t75 + (uint32_t)((uint32_t)1ULL));
                                gm_l8 = t76;
                            }
                        }
gm_lb6:;
                        void * t77 = gm_l6;
                        void * t78 = gm_l6;
                        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)t78) + 24));
                        uint32_t x82 = t79;
                        uint32_t r80 = (uint32_t)(x82 - ((uint32_t)1ULL)); bool o81 = r80 > x82;
                        if (o81) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 212, 9);
                        uint32_t t83 = r80;
                        GM_ST(uint32_t, (((uint8_t *)t77) + 24), t83);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 208, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t84 = gm_l4;
            uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t85;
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
__attribute__((aligned(4))) uint8_t gm_f_thread_jumps_rtpjf05(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_thread_jumps_rtpjf05 F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* some */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    uint8_t gm_l7; /* any */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* b */
    gm_b16_8 gm_l12; /* xs */
    void * gm_l13; /* t */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* ok */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* v */
    void * gm_l19; /* i */
    gm_tdvq40fmif5j0 gm_l20; /* <temporary array> */
    uint8_t gm_l21; /* fresh */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint32_t gm_l24; /* p */
    uint8_t gm_l27; /* back_all */
    uint8_t gm_l28; /* head */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* k */
    uint32_t gm_l32; /* p */
    uint8_t gm_l33; /* back */
    gm_t9805qtonbsag gm_l34; /* way */
    uint8_t gm_l35; /* twice */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* j */
    uint32_t gm_l39; /* q */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    uint32_t gm_l46; /* s */
    uint64_t gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* k */
    gm_tdvq40fmif5j0 gm_l51; /* <temporary array> */
    gm_b16_8 gm_l52; /* copy */
    GM_STACK_CHECK(&F, 2599u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    gm_tn68el8d14vku gm_l58;
    uint8_t gm_l59;
    gm_tn68el8d14vku gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    {
        gm_l1 = ((uint8_t)0);
        void * t54 = gm_l0;
        gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t54) + 128));
        gm_l2 = t55;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t57 = gm_l3;
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t59 = (t57 < t58);
                if (!t59) {
                    goto gm_lb1;
                }
                {
                    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t62 = gm_l3;
                    {
                        {
                            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
                            gm_l4 = t63;
                            {
                                {
                                    void * t64 = gm_l0;
                                    void * t65 = GM_LD(void *, (((uint8_t *)t64) + 88));
                                    uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t64) + 88) + 8));
                                    uint32_t t67 = gm_l4;
                                    if ((uintptr_t)t67 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t67, t66, gm_srcismcavhg9rl5, 104, 12);
                                    uint64_t t68 = GM_LD(uint64_t, (((((uint8_t *)t65) + (uintptr_t)t67 * 88) + 40) + 8));
                                    uint8_t t69 = (t68 > ((uint64_t)1ULL));
                                    if (!t69) {
                                        goto gm_lb7;
                                    }
                                    void * t70 = gm_l0;
                                    uint32_t t71 = gm_l4;
                                    uint8_t t72 = gm_f_has_phis_5lud84e(t70, t71);
                                    if (!t72) {
                                        goto gm_lb7;
                                    }
                                    void * t73 = gm_l0;
                                    uint32_t t74 = gm_l4;
                                    void * t75 = gm_f_terminator_vfgmu2g(t73, t74);
                                    gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t75));
                                    gm_t9qkh0rsooc8d t77;
                                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)73ULL));
                                    gm_t9qkh0rsooc8d t78;
                                    GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)74ULL));
                                    gm_t9qkh0rsooc8d t79;
                                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)77ULL));
                                    gm_tk22flr9mh3ql t80;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 0), t77);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 1), t78);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 2), t79);
                                    uint8_t t81 = 0;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 0, ((uint8_t *)&t76))) t81 = 1;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 1, ((uint8_t *)&t76))) t81 = 1;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 2, ((uint8_t *)&t76))) t81 = 1;
                                    uint8_t t82 = (uint8_t)(t81);
                                    if (!t82) {
                                        goto gm_lb7;
                                    }
                                    gm_l1 = ((uint8_t)1);
                                    goto gm_lb1;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 103, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t83 = gm_l3;
                uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t84;
            }
        }
gm_lb1:;
        uint8_t t85 = gm_l1;
        uint8_t t86 = (uint8_t)!t85;
        if (t86) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t87 = gm_l0;
        gm_te82engiqkm1j t88;
        gm_f_dominators_g74qqe3((void *)&t88, (void *)NULL, cx, NULL, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t88;
        void * t89 = gm_l0;
        gm_tovs8dbk32vt9 t90;
        gm_f_new_cloner_kbjqogq((void *)&t90, (void *)NULL, cx, NULL, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t90;
        gm_l7 = ((uint8_t)0);
    }
    {
        void * t91 = gm_l0;
        void * t92 = (void *)((uint8_t *)&F.l5);
        gm_f_find_loops_pbf4fm9((void *)&F.l8, (void *)NULL, cx, NULL, t91, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l9 = t93;
        gm_l10 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t95 = gm_l10;
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t97 = (t95 < t96);
                    if (!t97) {
                        goto gm_lb8;
                    }
                    {
                        {
                            void * t98 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            uint64_t t100 = gm_l10;
                            {
                                {
                                    {
                                        {
                                            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t98) + (uintptr_t)t100 * 4));
                                            gm_l11 = t101;
                                            void * t102 = gm_l0;
                                            void * t103 = GM_LD(void *, (((uint8_t *)t102) + 88));
                                            uint64_t t104 = GM_LD(uint64_t, ((((uint8_t *)t102) + 88) + 8));
                                            uint32_t t105 = gm_l11;
                                            if ((uintptr_t)t105 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t105, t104, gm_srcismcavhg9rl5, 115, 15);
                                            gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)t103) + (uintptr_t)t105 * 88));
                                            gm_l12 = t106;
                                            void * t107 = gm_l0;
                                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 88));
                                            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 88) + 8));
                                            uint32_t t110 = gm_l11;
                                            if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcismcavhg9rl5, 116, 12);
                                            uint8_t t111 = GM_LD(uint8_t, ((((uint8_t *)t108) + (uintptr_t)t110 * 88) + 80));
                                            if (t111) {
                                                gm_l55 = ((uint8_t)1);
                                            } else {
                                                uint32_t t112 = gm_l11;
                                                void * t113 = gm_l0;
                                                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 128));
                                                uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 128) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t115, gm_srcismcavhg9rl5, 116, 37);
                                                uint32_t t116 = GM_LD(uint32_t, (((uint8_t *)t114) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                uint8_t t117 = ((t112 == t116));
                                                gm_l55 = t117;
                                            }
                                            uint8_t t118 = gm_l55;
                                            if (t118) {
                                                gm_l54 = ((uint8_t)1);
                                            } else {
                                                void * t119 = gm_l0;
                                                void * t120 = GM_LD(void *, (((uint8_t *)t119) + 88));
                                                uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)t119) + 88) + 8));
                                                uint32_t t122 = gm_l11;
                                                if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srcismcavhg9rl5, 116, 51);
                                                uint64_t t123 = GM_LD(uint64_t, (((((uint8_t *)t120) + (uintptr_t)t122 * 88) + 40) + 8));
                                                uint8_t t124 = (t123 < ((uint64_t)2ULL));
                                                gm_l54 = t124;
                                            }
                                            uint8_t t125 = gm_l54;
                                            if (t125) {
                                                gm_l53 = ((uint8_t)1);
                                            } else {
                                                void * t126 = gm_l0;
                                                void * t127 = GM_LD(void *, (((uint8_t *)t126) + 8));
                                                uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)t126) + 8) + 8));
                                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t130, gm_srcismcavhg9rl5, 116, 86);
                                                uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                if ((uintptr_t)t131 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t131, t128, gm_srcismcavhg9rl5, 116, 80);
                                                gm_t9qkh0rsooc8d t132 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t127) + (uintptr_t)t131 * 40));
                                                uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&t132) + 0));
                                                uint8_t t134 = (uint8_t)(!(t133 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t135;
                                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)7ULL));
                                                gm_l53 = t134;
                                            }
                                            uint8_t t136 = gm_l53;
                                            if (t136) {
                                                goto gm_lb10;
                                            }
                                            void * t137 = gm_l0;
                                            uint32_t t138 = gm_l11;
                                            void * t139 = gm_f_terminator_vfgmu2g(t137, t138);
                                            gm_l13 = t139;
                                            void * t140 = gm_l13;
                                            gm_t9qkh0rsooc8d t141 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t140));
                                            gm_t9qkh0rsooc8d t142;
                                            GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)73ULL));
                                            gm_t9qkh0rsooc8d t143;
                                            GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)74ULL));
                                            gm_t9qkh0rsooc8d t144;
                                            GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)77ULL));
                                            gm_tk22flr9mh3ql t145;
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 0), t142);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 1), t143);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 2), t144);
                                            uint8_t t146 = 0;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 0, ((uint8_t *)&t141))) t146 = 1;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 1, ((uint8_t *)&t141))) t146 = 1;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 2, ((uint8_t *)&t141))) t146 = 1;
                                            uint8_t t147 = (uint8_t)(!t146);
                                            if (t147) {
                                                goto gm_lb10;
                                            }
                                        }
                                        {
                                            gm_l14 = ((uint64_t)0ULL);
                                            gm_l15 = ((uint8_t)1);
                                            void * t148 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint64_t x153 = t150;
                                            uint64_t r151 = (uint64_t)(x153 - ((uint64_t)1ULL)); bool o152 = r151 > x153;
                                            if (o152) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 121, 23);
                                            uint64_t t154 = r151;
                                            uint64_t t155 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t156 = (uintptr_t)t154;
                                            if (t155 > t156 || t156 > (uintptr_t)t149) gm_trap_slice(t155, t156, t149, gm_srcismcavhg9rl5, 121, 18);
                                            uint64_t t157 = ((uintptr_t)t154) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t158;
                                            GM_ST(void *, (uint8_t *)&t158, (void *)(((uint8_t *)t148 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(t157));
                                            gm_l16 = t158;
                                            gm_l17 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t160 = gm_l17;
                                                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t162 = (t160 < t161);
                                                    if (!t162) {
                                                        goto gm_lb13;
                                                    }
                                                    {
                                                        void * t163 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t165 = gm_l17;
                                                        {
                                                            {
                                                                uint32_t t166 = GM_LD(uint32_t, (((uint8_t *)t163) + (uintptr_t)t165 * 4));
                                                                gm_l18 = t166;
                                                                void * t167 = gm_l0;
                                                                void * t168 = GM_LD(void *, (((uint8_t *)t167) + 8));
                                                                uint64_t t169 = GM_LD(uint64_t, ((((uint8_t *)t167) + 8) + 8));
                                                                uint32_t t170 = gm_l18;
                                                                if ((uintptr_t)t170 >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)t170, t169, gm_srcismcavhg9rl5, 122, 19);
                                                                void * t171 = (void *)(((uint8_t *)t168) + (uintptr_t)t170 * 40);
                                                                gm_l19 = t171;
                                                                void * t172 = gm_l19;
                                                                gm_t9qkh0rsooc8d t173 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t172));
                                                                gm_t9qkh0rsooc8d t174;
                                                                GM_ST(uint8_t, ((uint8_t *)&t174 + 0), ((uint8_t)7ULL));
                                                                gm_t9qkh0rsooc8d t175;
                                                                GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)71ULL));
                                                                gm_t0am46iohlpol t176;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 0), t174);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 1), t175);
                                                                uint8_t t177 = 0;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t176) + 0, ((uint8_t *)&t173))) t177 = 1;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t176) + 1, ((uint8_t *)&t173))) t177 = 1;
                                                                uint8_t t178 = (uint8_t)(t177);
                                                                if (t178) {
                                                                    goto gm_lb15;
                                                                }
                                                                void * t179 = gm_l19;
                                                                gm_t9qkh0rsooc8d t180 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t179));
                                                                uint8_t t181 = gm_f_is_pure_ik3hok8(t180);
                                                                uint8_t t182 = (uint8_t)!t181;
                                                                if (t182) {
                                                                    gm_l15 = ((uint8_t)0);
                                                                }
                                                                void * t183 = gm_l19;
                                                                uint8_t t184 = gm_f_is_remat_hp629pm(t183);
                                                                uint8_t t185 = (uint8_t)!t184;
                                                                if (t185) {
                                                                    uint64_t t186 = gm_l14;
                                                                    uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
                                                                    if (o188) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 125, 34);
                                                                    uint64_t t189 = r187;
                                                                    gm_l14 = t189;
                                                                }
                                                                goto gm_lb16;
                                                            }
gm_lb17:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 121, 9);
                                                        }
gm_lb16:;
                                                    }
gm_lb15:;
                                                    uint64_t t190 = gm_l17;
                                                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l17 = t191;
                                                }
                                            }
gm_lb13:;
                                            uint8_t t192 = gm_l15;
                                            uint8_t t193 = (uint8_t)!t192;
                                            if (t193) {
                                                gm_l57 = ((uint8_t)1);
                                            } else {
                                                uint64_t t194 = gm_l14;
                                                uint8_t t195 = (t194 > ((uint64_t)4ULL));
                                                gm_l57 = t195;
                                            }
                                        }
                                        {
                                            uint8_t t196 = gm_l57;
                                            if (t196) {
                                                gm_l56 = ((uint8_t)1);
                                            } else {
                                                void * t197 = (void *)((uint8_t *)&F.l6);
                                                uint32_t t198 = gm_l11;
                                                gm_tdvq40fmif5j0 t199;
                                                GM_ST(uint32_t, ((uint8_t *)&t199 + 0), t198);
                                                gm_l20 = t199;
                                                void * t200 = (void *)((uint8_t *)&gm_l20);
                                                uint64_t t201 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                gm_b16_8 t202;
                                                GM_ST(void *, (uint8_t *)&t202, (void *)(((uint8_t *)t200 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                                GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(t201));
                                                uint8_t t203 = gm_f_is_touched_0lrfoic(t197, t202);
                                                gm_l56 = t203;
                                            }
                                            uint8_t t204 = gm_l56;
                                            if (t204) {
                                                goto gm_lb10;
                                            }
                                            gm_l21 = ((uint8_t)0);
                                            void * t205 = gm_l0;
                                            void * t206 = GM_LD(void *, (((uint8_t *)t205) + 88));
                                            uint64_t t207 = GM_LD(uint64_t, ((((uint8_t *)t205) + 88) + 8));
                                            uint32_t t208 = gm_l11;
                                            if ((uintptr_t)t208 >= (uintptr_t)(t207)) gm_trap_index((uintptr_t)t208, t207, gm_srcismcavhg9rl5, 130, 18);
                                            gm_b16_8 t209 = GM_LD(gm_b16_8, ((((uint8_t *)t206) + (uintptr_t)t208 * 88) + 40));
                                            gm_l22 = t209;
                                            gm_l23 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t211 = gm_l23;
                                                    uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                    uint8_t t213 = (t211 < t212);
                                                    if (!t213) {
                                                        goto gm_lb18;
                                                    }
                                                    {
                                                        void * t214 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint64_t t216 = gm_l23;
                                                        {
                                                            {
                                                                uint32_t t217 = GM_LD(uint32_t, (((uint8_t *)t214) + (uintptr_t)t216 * 4));
                                                                gm_l24 = t217;
                                                                uint32_t t218 = gm_l24;
                                                                uint64_t t219 = (uint64_t)t218;
                                                                uint64_t t220 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                                                uint8_t t221 = (t219 >= t220);
                                                                if (t221) {
                                                                    gm_l21 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 130, 9);
                                                        }
gm_lb21:;
                                                    }
gm_lb20:;
                                                    uint64_t t222 = gm_l23;
                                                    uint64_t t223 = (uint64_t)((uint64_t)t222 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l23 = t223;
                                                }
                                            }
gm_lb18:;
                                            uint8_t t224 = gm_l21;
                                            if (t224) {
                                                goto gm_lb10;
                                            }
                                            gm_trqfvmjtt4sij t225;
                                            gm_f_list_go2qg0b((void *)&t225, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            F.l25 = t225;
                                            gm_trqfvmjtt4sij t226;
                                            gm_f_list_go2qg0b((void *)&t226, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            F.l26 = t226;
                                            gm_l27 = ((uint8_t)1);
                                            gm_l28 = ((uint8_t)0);
                                            void * t227 = gm_l0;
                                            void * t228 = GM_LD(void *, (((uint8_t *)t227) + 88));
                                            uint64_t t229 = GM_LD(uint64_t, ((((uint8_t *)t227) + 88) + 8));
                                            uint32_t t230 = gm_l11;
                                            if ((uintptr_t)t230 >= (uintptr_t)(t229)) gm_trap_index((uintptr_t)t230, t229, gm_srcismcavhg9rl5, 137, 31);
                                            gm_b16_8 t231 = GM_LD(gm_b16_8, ((((uint8_t *)t228) + (uintptr_t)t230 * 88) + 40));
                                            gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&t231));
                                            gm_l29 = t232;
                                        }
                                        {
                                            gm_l30 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t234 = gm_l30;
                                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint8_t t236 = (t234 < t235);
                                                    if (!t236) {
                                                        goto gm_lb23;
                                                    }
                                                    {
                                                        uint64_t t237 = gm_l30;
                                                        void * t238 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                        uint64_t t240 = gm_l30;
                                                        uint32_t t241 = GM_LD(uint32_t, (((uint8_t *)t238) + (uintptr_t)t240 * 4));
                                                        gm_tn68el8d14vku t242;
                                                        GM_ST(uint32_t, (uint8_t *)&t242 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t242 + 0), t237);
                                                        GM_ST(uint32_t, ((uint8_t *)&t242 + 8), t241);
                                                        gm_l58 = t242;
                                                        {
                                                            {
                                                                uint64_t t243 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                                                gm_l31 = t243;
                                                                uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)&gm_l58) + 8));
                                                                gm_l32 = t244;
                                                                void * t245 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
                                                                uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                                                uint32_t t247 = gm_l32;
                                                                if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcismcavhg9rl5, 138, 21);
                                                                uint32_t t248 = GM_LD(uint32_t, (((uint8_t *)t245) + (uintptr_t)t247 * 4));
                                                                uint8_t t249 = (!(t248 == ((uint32_t)4294967295ULL)));
                                                                if (t249) {
                                                                    void * t250 = (void *)((uint8_t *)&F.l5);
                                                                    uint32_t t251 = gm_l11;
                                                                    uint32_t t252 = gm_l32;
                                                                    uint8_t t253 = gm_f_dominates_c1fcs99(t250, t251, t252);
                                                                    gm_l59 = t253;
                                                                } else {
                                                                    gm_l59 = ((uint8_t)0);
                                                                }
                                                                uint8_t t254 = gm_l59;
                                                                gm_l33 = t254;
                                                                uint8_t t255 = gm_l33;
                                                                if (t255) {
                                                                    gm_l28 = ((uint8_t)1);
                                                                }
                                                                void * t256 = gm_l0;
                                                                void * t257 = (void *)((uint8_t *)&F.l5);
                                                                uint32_t t258 = gm_l11;
                                                                uint64_t t259 = gm_l31;
                                                                gm_t9805qtonbsag t260 = gm_f_way_from_f1vqm5f(t256, t257, t258, t259);
                                                                gm_l34 = t260;
                                                                gm_l35 = ((uint8_t)0);
                                                                void * t261 = gm_l0;
                                                                void * t262 = GM_LD(void *, (((uint8_t *)t261) + 88));
                                                                uint64_t t263 = GM_LD(uint64_t, ((((uint8_t *)t261) + 88) + 8));
                                                                uint32_t t264 = gm_l11;
                                                                if ((uintptr_t)t264 >= (uintptr_t)(t263)) gm_trap_index((uintptr_t)t264, t263, gm_srcismcavhg9rl5, 142, 35);
                                                                gm_b16_8 t265 = GM_LD(gm_b16_8, ((((uint8_t *)t262) + (uintptr_t)t264 * 88) + 40));
                                                                gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                                                                gm_l36 = t266;
                                                                gm_l37 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t268 = gm_l37;
                                                                        uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                        uint8_t t270 = (t268 < t269);
                                                                        if (!t270) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        {
                                                                            uint64_t t271 = gm_l37;
                                                                            void * t272 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                            uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                            uint64_t t274 = gm_l37;
                                                                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)t272) + (uintptr_t)t274 * 4));
                                                                            gm_tn68el8d14vku t276;
                                                                            GM_ST(uint32_t, (uint8_t *)&t276 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t276 + 0), t271);
                                                                            GM_ST(uint32_t, ((uint8_t *)&t276 + 8), t275);
                                                                            gm_l60 = t276;
                                                                            {
                                                                                {
                                                                                    uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                                                                                    gm_l38 = t277;
                                                                                    uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l60) + 8));
                                                                                    gm_l39 = t278;
                                                                                    {
                                                                                        {
                                                                                            uint32_t t279 = gm_l39;
                                                                                            uint32_t t280 = gm_l32;
                                                                                            uint8_t t281 = ((t279 == t280));
                                                                                            if (!t281) {
                                                                                                goto gm_lb34;
                                                                                            }
                                                                                            uint64_t t282 = gm_l38;
                                                                                            uint64_t t283 = gm_l31;
                                                                                            uint8_t t284 = (!(t282 == t283));
                                                                                            if (!t284) {
                                                                                                goto gm_lb34;
                                                                                            }
                                                                                            gm_l35 = ((uint8_t)1);
                                                                                            goto gm_lb33;
                                                                                        }
gm_lb34:;
                                                                                    }
gm_lb33:;
                                                                                    goto gm_lb31;
                                                                                }
gm_lb32:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 142, 13);
                                                                            }
gm_lb31:;
                                                                        }
gm_lb30:;
                                                                        uint64_t t285 = gm_l37;
                                                                        uint64_t t286 = (uint64_t)((uint64_t)t285 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l37 = t286;
                                                                    }
                                                                }
gm_lb28:;
                                                                {
                                                                    {
                                                                        uint8_t t287 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                                                                        if (t287) {
                                                                            goto gm_lb36;
                                                                        }
                                                                        gm_l63 = ((uint8_t)1);
                                                                        goto gm_lb35;
                                                                    }
gm_lb36:;
                                                                    {
                                                                        gm_l63 = ((uint8_t)0);
                                                                        goto gm_lb35;
                                                                    }
gm_lb37:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 143, 16);
                                                                }
gm_lb35:;
                                                                uint8_t t288 = gm_l63;
                                                                if (t288) {
                                                                    gm_l62 = ((uint8_t)1);
                                                                } else {
                                                                    uint8_t t289 = gm_l35;
                                                                    gm_l62 = t289;
                                                                }
                                                                uint8_t t290 = gm_l62;
                                                                if (t290) {
                                                                    gm_l61 = ((uint8_t)1);
                                                                } else {
                                                                    uint32_t t291 = gm_l32;
                                                                    uint32_t t292 = gm_l11;
                                                                    uint8_t t293 = ((t291 == t292));
                                                                    gm_l61 = t293;
                                                                }
                                                                uint8_t t294 = gm_l61;
                                                                if (t294) {
                                                                    uint8_t t295 = gm_l33;
                                                                    if (t295) {
                                                                        gm_l27 = ((uint8_t)0);
                                                                    }
                                                                    goto gm_lb25;
                                                                }
                                                                void * t296 = (void *)((uint8_t *)&F.l25);
                                                                uint32_t t297 = gm_l32;
                                                                gm_b0_1 t298 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t296, t297);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll233;
                                                                }
                                                                void * t299 = (void *)((uint8_t *)&F.l26);
                                                                uint8_t t300 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                                                                if (!t300) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 148, 21);
                                                                uint32_t t301 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                                                                gm_b0_1 t302 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t299, t301);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll233;
                                                                }
                                                                goto gm_lb26;
                                                            }
gm_lb27:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 137, 9);
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    uint64_t t303 = gm_l30;
                                                    uint64_t t304 = (uint64_t)((uint64_t)t303 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l30 = t304;
                                                }
                                            }
                                            goto gm_ls305;
gm_ll233:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                                            }
                                            goto gm_ll94;
gm_ls305:;
gm_lb23:;
                                        }
                                        {
                                            uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                            uint8_t t307 = ((t306 == ((uint64_t)0ULL)));
                                            if (t307) {
                                                goto gm_lb10;
                                            }
                                            uint8_t t308 = gm_l28;
                                            if (t308) {
                                                uint8_t t309 = gm_l27;
                                                uint8_t t310 = (uint8_t)!t309;
                                                if (t310) {
                                                    goto gm_lb10;
                                                }
                                                F.l40 = ((uint64_t)0ULL);
                                                gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                                gm_l41 = t311;
                                                gm_l42 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t313 = gm_l42;
                                                        uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                        uint8_t t315 = (t313 < t314);
                                                        if (!t315) {
                                                            goto gm_lb38;
                                                        }
                                                        {
                                                            void * t316 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                            uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                            uint64_t t318 = gm_l42;
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&F.l43), (((uint8_t *)t316) + (uintptr_t)t318 * 96), 96);
                                                                    uint32_t t319 = GM_LD(uint32_t, ((uint8_t *)&F.l43));
                                                                    uint32_t t320 = gm_l11;
                                                                    uint8_t t321 = (!(t319 == t320));
                                                                    if (t321) {
                                                                        goto gm_lb40;
                                                                    }
                                                                    void * t322 = gm_l0;
                                                                    void * t323 = gm_l13;
                                                                    gm_closure t324 = ((gm_closure){(void *)gm_f_fn_j82rb7a, (void *)&F.h, cx});
                                                                    gm_f_for_each_target_ceojvht(t322, t323, t324);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll312;
                                                                    }
                                                                    goto gm_lb41;
                                                                }
gm_lb42:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 156, 13);
                                                            }
gm_lb41:;
                                                        }
gm_lb40:;
                                                        uint64_t t325 = gm_l42;
                                                        uint64_t t326 = (uint64_t)((uint64_t)t325 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l42 = t326;
                                                    }
                                                }
                                                goto gm_ls327;
gm_ll312:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb38; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb40; }
                                                }
                                                goto gm_ll94;
gm_ls327:;
gm_lb38:;
                                                uint64_t t328 = F.l40;
                                                uint8_t t329 = (t328 > ((uint64_t)1ULL));
                                                if (t329) {
                                                    goto gm_lb10;
                                                }
                                            }
                                            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
                                            gm_b16_8 t332 = gm_f_distinct_5ojs3tk((void *)NULL, cx, NULL, t331);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            gm_l44 = t332;
                                            gm_l45 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t334 = gm_l45;
                                                    uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                    uint8_t t336 = (t334 < t335);
                                                    if (!t336) {
                                                        goto gm_lb43;
                                                    }
                                                    {
                                                        void * t337 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                                        uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                        uint64_t t339 = gm_l45;
                                                        {
                                                            {
                                                                uint32_t t340 = GM_LD(uint32_t, (((uint8_t *)t337) + (uintptr_t)t339 * 4));
                                                                gm_l46 = t340;
                                                                gm_trqfvmjtt4sij t341;
                                                                gm_f_list_go2qg0b((void *)&t341, (void *)NULL, cx, NULL);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                F.l47 = t341;
                                                                gm_l49 = ((uint64_t)0ULL);
                                                                uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                gm_l48 = t342;
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t344 = gm_l49;
                                                                        uint64_t t345 = gm_l48;
                                                                        uint8_t t346 = (t344 < t345);
                                                                        if (!t346) {
                                                                            goto gm_lb48;
                                                                        }
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint64_t t347 = gm_l49;
                                                                                    gm_l50 = t347;
                                                                                    void * t348 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                                                    uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                                                    uint64_t t350 = gm_l50;
                                                                                    if ((uintptr_t)t350 >= (uintptr_t)(t349)) gm_trap_index((uintptr_t)t350, t349, gm_srcismcavhg9rl5, 164, 39);
                                                                                    uint32_t t351 = GM_LD(uint32_t, (((uint8_t *)t348) + (uintptr_t)t350 * 4));
                                                                                    uint32_t t352 = gm_l46;
                                                                                    uint8_t t353 = ((t351 == t352));
                                                                                    if (t353) {
                                                                                        void * t354 = (void *)((uint8_t *)&F.l47);
                                                                                        void * t355 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                        uint64_t t356 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                        uint64_t t357 = gm_l50;
                                                                                        if ((uintptr_t)t357 >= (uintptr_t)(t356)) gm_trap_index((uintptr_t)t357, t356, gm_srcismcavhg9rl5, 164, 63);
                                                                                        uint32_t t358 = GM_LD(uint32_t, (((uint8_t *)t355) + (uintptr_t)t357 * 4));
                                                                                        gm_b0_1 t359 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t354, t358);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll343;
                                                                                        }
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb52:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 164, 13);
                                                                            }
gm_lb51:;
                                                                        }
gm_lb50:;
                                                                        uint64_t t360 = gm_l49;
                                                                        uint64_t t361 = (uint64_t)((uint64_t)t360 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l49 = t361;
                                                                    }
                                                                }
                                                                goto gm_ls362;
gm_ll343:;
                                                                if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                if (gm_unw.kind == GM_BREAK) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb48; }
                                                                if (gm_unw.kind == GM_CONTINUE) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb50; }
                                                                }
                                                                goto gm_ll333;
gm_ls362:;
gm_lb48:;
                                                                void * t363 = (void *)((uint8_t *)&F.l6);
                                                                uint32_t t364 = gm_l11;
                                                                gm_tdvq40fmif5j0 t365;
                                                                GM_ST(uint32_t, ((uint8_t *)&t365 + 0), t364);
                                                                gm_l51 = t365;
                                                                void * t366 = (void *)((uint8_t *)&gm_l51);
                                                                uint64_t t367 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                                gm_b16_8 t368;
                                                                GM_ST(void *, (uint8_t *)&t368, (void *)(((uint8_t *)t366 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t368 + 8, (uintptr_t)(t367));
                                                                uint32_t t369 = gm_l11;
                                                                gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&F.l47));
                                                                gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&t370));
                                                                gm_b16_8 t372 = gm_f_clone_region_867ft3u((void *)NULL, cx, NULL, t363, t368, t369, t371);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                gm_l52 = t372;
                                                                void * t373 = gm_l0;
                                                                void * t374 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                                                uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t375)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t375, gm_srcismcavhg9rl5, 166, 23);
                                                                uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t374) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                                uint32_t t377 = gm_l46;
                                                                gm_b0_1 t378 = gm_f_decide_egniob2((void *)NULL, cx, NULL, t373, t376, t377);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                goto gm_lb46;
                                                            }
gm_lb47:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 162, 9);
                                                        }
gm_lb46:;
                                                    }
gm_lb45:;
                                                    uint64_t t379 = gm_l45;
                                                    uint64_t t380 = (uint64_t)((uint64_t)t379 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l45 = t380;
                                                }
                                            }
                                            goto gm_ls381;
gm_ll333:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb43; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb45; }
                                            }
                                            goto gm_ll94;
gm_ls381:;
gm_lb43:;
                                        }
                                        {
                                            gm_l7 = ((uint8_t)1);
                                            goto gm_lb11;
                                        }
                                    }
gm_lb12:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 114, 5);
                                }
                            }
gm_lb11:;
                        }
                    }
gm_lb10:;
                }
                {
                    uint64_t t382 = gm_l10;
                    uint64_t t383 = (uint64_t)((uint64_t)t382 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t383;
                }
            }
        }
        goto gm_ls384;
gm_ll94:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb10; }
        }
        goto gm_lad;
gm_ls384:;
gm_lb8:;
    }
    {
        uint8_t t385 = gm_l7;
        if (t385) {
            void * t386 = (void *)((uint8_t *)&F.l6);
            gm_b0_1 t387 = gm_f_join_copies_h5qldds((void *)NULL, cx, NULL, t386);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t388 = gm_l7;
        F.ret = t388;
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
__attribute__((aligned(4))) uint8_t gm_f_thread_jumps_rtpjf05_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_thread_jumps_rtpjf05 F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* some */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    uint8_t gm_l7; /* any */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* b */
    gm_b16_8 gm_l12; /* xs */
    void * gm_l13; /* t */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* ok */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* v */
    void * gm_l19; /* i */
    gm_tdvq40fmif5j0 gm_l20; /* <temporary array> */
    uint8_t gm_l21; /* fresh */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint32_t gm_l24; /* p */
    uint8_t gm_l27; /* back_all */
    uint8_t gm_l28; /* head */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* k */
    uint32_t gm_l32; /* p */
    uint8_t gm_l33; /* back */
    gm_t9805qtonbsag gm_l34; /* way */
    uint8_t gm_l35; /* twice */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* j */
    uint32_t gm_l39; /* q */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    uint32_t gm_l46; /* s */
    uint64_t gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* k */
    gm_tdvq40fmif5j0 gm_l51; /* <temporary array> */
    gm_b16_8 gm_l52; /* copy */
    GM_STACK_CHECK(&F, 2599u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    gm_tn68el8d14vku gm_l58;
    uint8_t gm_l59;
    gm_tn68el8d14vku gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    {
        gm_l1 = ((uint8_t)0);
        void * t54 = gm_l0;
        gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t54) + 128));
        gm_l2 = t55;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t57 = gm_l3;
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t59 = (t57 < t58);
                if (!t59) {
                    goto gm_lb1;
                }
                {
                    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t62 = gm_l3;
                    {
                        {
                            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
                            gm_l4 = t63;
                            {
                                {
                                    void * t64 = gm_l0;
                                    void * t65 = GM_LD(void *, (((uint8_t *)t64) + 88));
                                    uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t64) + 88) + 8));
                                    uint32_t t67 = gm_l4;
                                    if ((uintptr_t)t67 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t67, t66, gm_srcismcavhg9rl5, 104, 12);
                                    uint64_t t68 = GM_LD(uint64_t, (((((uint8_t *)t65) + (uintptr_t)t67 * 88) + 40) + 8));
                                    uint8_t t69 = (t68 > ((uint64_t)1ULL));
                                    if (!t69) {
                                        goto gm_lb7;
                                    }
                                    void * t70 = gm_l0;
                                    uint32_t t71 = gm_l4;
                                    uint8_t t72 = gm_f_has_phis_5lud84e(t70, t71);
                                    if (!t72) {
                                        goto gm_lb7;
                                    }
                                    void * t73 = gm_l0;
                                    uint32_t t74 = gm_l4;
                                    void * t75 = gm_f_terminator_vfgmu2g(t73, t74);
                                    gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t75));
                                    gm_t9qkh0rsooc8d t77;
                                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)73ULL));
                                    gm_t9qkh0rsooc8d t78;
                                    GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)74ULL));
                                    gm_t9qkh0rsooc8d t79;
                                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)77ULL));
                                    gm_tk22flr9mh3ql t80;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 0), t77);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 1), t78);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 2), t79);
                                    uint8_t t81 = 0;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 0, ((uint8_t *)&t76))) t81 = 1;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 1, ((uint8_t *)&t76))) t81 = 1;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 2, ((uint8_t *)&t76))) t81 = 1;
                                    uint8_t t82 = (uint8_t)(t81);
                                    if (!t82) {
                                        goto gm_lb7;
                                    }
                                    gm_l1 = ((uint8_t)1);
                                    goto gm_lb1;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 103, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t83 = gm_l3;
                uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t84;
            }
        }
gm_lb1:;
        uint8_t t85 = gm_l1;
        uint8_t t86 = (uint8_t)!t85;
        if (t86) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t87 = gm_l0;
        gm_te82engiqkm1j t88;
        gm_f_dominators_g74qqe3_s8bq5vr((void *)&t88, (void *)NULL, cx, NULL, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t88;
        void * t89 = gm_l0;
        gm_tovs8dbk32vt9 t90;
        gm_f_new_cloner_kbjqogq_s8bq5vr((void *)&t90, (void *)NULL, cx, NULL, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t90;
        gm_l7 = ((uint8_t)0);
    }
    {
        void * t91 = gm_l0;
        void * t92 = (void *)((uint8_t *)&F.l5);
        gm_f_find_loops_pbf4fm9_s8bq5vr((void *)&F.l8, (void *)NULL, cx, NULL, t91, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l9 = t93;
        gm_l10 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t95 = gm_l10;
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t97 = (t95 < t96);
                    if (!t97) {
                        goto gm_lb8;
                    }
                    {
                        {
                            void * t98 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            uint64_t t100 = gm_l10;
                            {
                                {
                                    {
                                        {
                                            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t98) + (uintptr_t)t100 * 4));
                                            gm_l11 = t101;
                                            void * t102 = gm_l0;
                                            void * t103 = GM_LD(void *, (((uint8_t *)t102) + 88));
                                            uint64_t t104 = GM_LD(uint64_t, ((((uint8_t *)t102) + 88) + 8));
                                            uint32_t t105 = gm_l11;
                                            if ((uintptr_t)t105 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t105, t104, gm_srcismcavhg9rl5, 115, 15);
                                            gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)t103) + (uintptr_t)t105 * 88));
                                            gm_l12 = t106;
                                            void * t107 = gm_l0;
                                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 88));
                                            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 88) + 8));
                                            uint32_t t110 = gm_l11;
                                            if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcismcavhg9rl5, 116, 12);
                                            uint8_t t111 = GM_LD(uint8_t, ((((uint8_t *)t108) + (uintptr_t)t110 * 88) + 80));
                                            if (t111) {
                                                gm_l55 = ((uint8_t)1);
                                            } else {
                                                uint32_t t112 = gm_l11;
                                                void * t113 = gm_l0;
                                                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 128));
                                                uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 128) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t115, gm_srcismcavhg9rl5, 116, 37);
                                                uint32_t t116 = GM_LD(uint32_t, (((uint8_t *)t114) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                uint8_t t117 = ((t112 == t116));
                                                gm_l55 = t117;
                                            }
                                            uint8_t t118 = gm_l55;
                                            if (t118) {
                                                gm_l54 = ((uint8_t)1);
                                            } else {
                                                void * t119 = gm_l0;
                                                void * t120 = GM_LD(void *, (((uint8_t *)t119) + 88));
                                                uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)t119) + 88) + 8));
                                                uint32_t t122 = gm_l11;
                                                if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srcismcavhg9rl5, 116, 51);
                                                uint64_t t123 = GM_LD(uint64_t, (((((uint8_t *)t120) + (uintptr_t)t122 * 88) + 40) + 8));
                                                uint8_t t124 = (t123 < ((uint64_t)2ULL));
                                                gm_l54 = t124;
                                            }
                                            uint8_t t125 = gm_l54;
                                            if (t125) {
                                                gm_l53 = ((uint8_t)1);
                                            } else {
                                                void * t126 = gm_l0;
                                                void * t127 = GM_LD(void *, (((uint8_t *)t126) + 8));
                                                uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)t126) + 8) + 8));
                                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t130, gm_srcismcavhg9rl5, 116, 86);
                                                uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                if ((uintptr_t)t131 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t131, t128, gm_srcismcavhg9rl5, 116, 80);
                                                gm_t9qkh0rsooc8d t132 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t127) + (uintptr_t)t131 * 40));
                                                uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&t132) + 0));
                                                uint8_t t134 = (uint8_t)(!(t133 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t135;
                                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)7ULL));
                                                gm_l53 = t134;
                                            }
                                            uint8_t t136 = gm_l53;
                                            if (t136) {
                                                goto gm_lb10;
                                            }
                                            void * t137 = gm_l0;
                                            uint32_t t138 = gm_l11;
                                            void * t139 = gm_f_terminator_vfgmu2g(t137, t138);
                                            gm_l13 = t139;
                                            void * t140 = gm_l13;
                                            gm_t9qkh0rsooc8d t141 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t140));
                                            gm_t9qkh0rsooc8d t142;
                                            GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)73ULL));
                                            gm_t9qkh0rsooc8d t143;
                                            GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)74ULL));
                                            gm_t9qkh0rsooc8d t144;
                                            GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)77ULL));
                                            gm_tk22flr9mh3ql t145;
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 0), t142);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 1), t143);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 2), t144);
                                            uint8_t t146 = 0;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 0, ((uint8_t *)&t141))) t146 = 1;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 1, ((uint8_t *)&t141))) t146 = 1;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 2, ((uint8_t *)&t141))) t146 = 1;
                                            uint8_t t147 = (uint8_t)(!t146);
                                            if (t147) {
                                                goto gm_lb10;
                                            }
                                        }
                                        {
                                            gm_l14 = ((uint64_t)0ULL);
                                            gm_l15 = ((uint8_t)1);
                                            void * t148 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint64_t x153 = t150;
                                            uint64_t r151 = (uint64_t)(x153 - ((uint64_t)1ULL)); bool o152 = r151 > x153;
                                            if (o152) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 121, 23);
                                            uint64_t t154 = r151;
                                            uint64_t t155 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t156 = (uintptr_t)t154;
                                            if (t155 > t156 || t156 > (uintptr_t)t149) gm_trap_slice(t155, t156, t149, gm_srcismcavhg9rl5, 121, 18);
                                            uint64_t t157 = ((uintptr_t)t154) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t158;
                                            GM_ST(void *, (uint8_t *)&t158, (void *)(((uint8_t *)t148 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(t157));
                                            gm_l16 = t158;
                                            gm_l17 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t160 = gm_l17;
                                                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t162 = (t160 < t161);
                                                    if (!t162) {
                                                        goto gm_lb13;
                                                    }
                                                    {
                                                        void * t163 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t165 = gm_l17;
                                                        {
                                                            {
                                                                uint32_t t166 = GM_LD(uint32_t, (((uint8_t *)t163) + (uintptr_t)t165 * 4));
                                                                gm_l18 = t166;
                                                                void * t167 = gm_l0;
                                                                void * t168 = GM_LD(void *, (((uint8_t *)t167) + 8));
                                                                uint64_t t169 = GM_LD(uint64_t, ((((uint8_t *)t167) + 8) + 8));
                                                                uint32_t t170 = gm_l18;
                                                                if ((uintptr_t)t170 >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)t170, t169, gm_srcismcavhg9rl5, 122, 19);
                                                                void * t171 = (void *)(((uint8_t *)t168) + (uintptr_t)t170 * 40);
                                                                gm_l19 = t171;
                                                                void * t172 = gm_l19;
                                                                gm_t9qkh0rsooc8d t173 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t172));
                                                                gm_t9qkh0rsooc8d t174;
                                                                GM_ST(uint8_t, ((uint8_t *)&t174 + 0), ((uint8_t)7ULL));
                                                                gm_t9qkh0rsooc8d t175;
                                                                GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)71ULL));
                                                                gm_t0am46iohlpol t176;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 0), t174);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 1), t175);
                                                                uint8_t t177 = 0;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t176) + 0, ((uint8_t *)&t173))) t177 = 1;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t176) + 1, ((uint8_t *)&t173))) t177 = 1;
                                                                uint8_t t178 = (uint8_t)(t177);
                                                                if (t178) {
                                                                    goto gm_lb15;
                                                                }
                                                                void * t179 = gm_l19;
                                                                gm_t9qkh0rsooc8d t180 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t179));
                                                                uint8_t t181 = gm_f_is_pure_ik3hok8(t180);
                                                                uint8_t t182 = (uint8_t)!t181;
                                                                if (t182) {
                                                                    gm_l15 = ((uint8_t)0);
                                                                }
                                                                void * t183 = gm_l19;
                                                                uint8_t t184 = gm_f_is_remat_hp629pm(t183);
                                                                uint8_t t185 = (uint8_t)!t184;
                                                                if (t185) {
                                                                    uint64_t t186 = gm_l14;
                                                                    uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
                                                                    if (o188) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 125, 34);
                                                                    uint64_t t189 = r187;
                                                                    gm_l14 = t189;
                                                                }
                                                                goto gm_lb16;
                                                            }
gm_lb17:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 121, 9);
                                                        }
gm_lb16:;
                                                    }
gm_lb15:;
                                                    uint64_t t190 = gm_l17;
                                                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l17 = t191;
                                                }
                                            }
gm_lb13:;
                                            uint8_t t192 = gm_l15;
                                            uint8_t t193 = (uint8_t)!t192;
                                            if (t193) {
                                                gm_l57 = ((uint8_t)1);
                                            } else {
                                                uint64_t t194 = gm_l14;
                                                uint8_t t195 = (t194 > ((uint64_t)4ULL));
                                                gm_l57 = t195;
                                            }
                                        }
                                        {
                                            uint8_t t196 = gm_l57;
                                            if (t196) {
                                                gm_l56 = ((uint8_t)1);
                                            } else {
                                                void * t197 = (void *)((uint8_t *)&F.l6);
                                                uint32_t t198 = gm_l11;
                                                gm_tdvq40fmif5j0 t199;
                                                GM_ST(uint32_t, ((uint8_t *)&t199 + 0), t198);
                                                gm_l20 = t199;
                                                void * t200 = (void *)((uint8_t *)&gm_l20);
                                                uint64_t t201 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                gm_b16_8 t202;
                                                GM_ST(void *, (uint8_t *)&t202, (void *)(((uint8_t *)t200 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                                GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(t201));
                                                uint8_t t203 = gm_f_is_touched_0lrfoic(t197, t202);
                                                gm_l56 = t203;
                                            }
                                            uint8_t t204 = gm_l56;
                                            if (t204) {
                                                goto gm_lb10;
                                            }
                                            gm_l21 = ((uint8_t)0);
                                            void * t205 = gm_l0;
                                            void * t206 = GM_LD(void *, (((uint8_t *)t205) + 88));
                                            uint64_t t207 = GM_LD(uint64_t, ((((uint8_t *)t205) + 88) + 8));
                                            uint32_t t208 = gm_l11;
                                            if ((uintptr_t)t208 >= (uintptr_t)(t207)) gm_trap_index((uintptr_t)t208, t207, gm_srcismcavhg9rl5, 130, 18);
                                            gm_b16_8 t209 = GM_LD(gm_b16_8, ((((uint8_t *)t206) + (uintptr_t)t208 * 88) + 40));
                                            gm_l22 = t209;
                                            gm_l23 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t211 = gm_l23;
                                                    uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                    uint8_t t213 = (t211 < t212);
                                                    if (!t213) {
                                                        goto gm_lb18;
                                                    }
                                                    {
                                                        void * t214 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint64_t t216 = gm_l23;
                                                        {
                                                            {
                                                                uint32_t t217 = GM_LD(uint32_t, (((uint8_t *)t214) + (uintptr_t)t216 * 4));
                                                                gm_l24 = t217;
                                                                uint32_t t218 = gm_l24;
                                                                uint64_t t219 = (uint64_t)t218;
                                                                uint64_t t220 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                                                uint8_t t221 = (t219 >= t220);
                                                                if (t221) {
                                                                    gm_l21 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 130, 9);
                                                        }
gm_lb21:;
                                                    }
gm_lb20:;
                                                    uint64_t t222 = gm_l23;
                                                    uint64_t t223 = (uint64_t)((uint64_t)t222 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l23 = t223;
                                                }
                                            }
gm_lb18:;
                                            uint8_t t224 = gm_l21;
                                            if (t224) {
                                                goto gm_lb10;
                                            }
                                            gm_trqfvmjtt4sij t225;
                                            gm_f_list_go2qg0b_s8bq5vr((void *)&t225, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            F.l25 = t225;
                                            gm_trqfvmjtt4sij t226;
                                            gm_f_list_go2qg0b_s8bq5vr((void *)&t226, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            F.l26 = t226;
                                            gm_l27 = ((uint8_t)1);
                                            gm_l28 = ((uint8_t)0);
                                            void * t227 = gm_l0;
                                            void * t228 = GM_LD(void *, (((uint8_t *)t227) + 88));
                                            uint64_t t229 = GM_LD(uint64_t, ((((uint8_t *)t227) + 88) + 8));
                                            uint32_t t230 = gm_l11;
                                            if ((uintptr_t)t230 >= (uintptr_t)(t229)) gm_trap_index((uintptr_t)t230, t229, gm_srcismcavhg9rl5, 137, 31);
                                            gm_b16_8 t231 = GM_LD(gm_b16_8, ((((uint8_t *)t228) + (uintptr_t)t230 * 88) + 40));
                                            gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&t231));
                                            gm_l29 = t232;
                                        }
                                        {
                                            gm_l30 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t234 = gm_l30;
                                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint8_t t236 = (t234 < t235);
                                                    if (!t236) {
                                                        goto gm_lb23;
                                                    }
                                                    {
                                                        uint64_t t237 = gm_l30;
                                                        void * t238 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                        uint64_t t240 = gm_l30;
                                                        uint32_t t241 = GM_LD(uint32_t, (((uint8_t *)t238) + (uintptr_t)t240 * 4));
                                                        gm_tn68el8d14vku t242;
                                                        GM_ST(uint32_t, (uint8_t *)&t242 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t242 + 0), t237);
                                                        GM_ST(uint32_t, ((uint8_t *)&t242 + 8), t241);
                                                        gm_l58 = t242;
                                                        {
                                                            {
                                                                uint64_t t243 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                                                gm_l31 = t243;
                                                                uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)&gm_l58) + 8));
                                                                gm_l32 = t244;
                                                                void * t245 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
                                                                uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                                                uint32_t t247 = gm_l32;
                                                                if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcismcavhg9rl5, 138, 21);
                                                                uint32_t t248 = GM_LD(uint32_t, (((uint8_t *)t245) + (uintptr_t)t247 * 4));
                                                                uint8_t t249 = (!(t248 == ((uint32_t)4294967295ULL)));
                                                                if (t249) {
                                                                    void * t250 = (void *)((uint8_t *)&F.l5);
                                                                    uint32_t t251 = gm_l11;
                                                                    uint32_t t252 = gm_l32;
                                                                    uint8_t t253 = gm_f_dominates_c1fcs99(t250, t251, t252);
                                                                    gm_l59 = t253;
                                                                } else {
                                                                    gm_l59 = ((uint8_t)0);
                                                                }
                                                                uint8_t t254 = gm_l59;
                                                                gm_l33 = t254;
                                                                uint8_t t255 = gm_l33;
                                                                if (t255) {
                                                                    gm_l28 = ((uint8_t)1);
                                                                }
                                                                void * t256 = gm_l0;
                                                                void * t257 = (void *)((uint8_t *)&F.l5);
                                                                uint32_t t258 = gm_l11;
                                                                uint64_t t259 = gm_l31;
                                                                gm_t9805qtonbsag t260 = gm_f_way_from_f1vqm5f(t256, t257, t258, t259);
                                                                gm_l34 = t260;
                                                                gm_l35 = ((uint8_t)0);
                                                                void * t261 = gm_l0;
                                                                void * t262 = GM_LD(void *, (((uint8_t *)t261) + 88));
                                                                uint64_t t263 = GM_LD(uint64_t, ((((uint8_t *)t261) + 88) + 8));
                                                                uint32_t t264 = gm_l11;
                                                                if ((uintptr_t)t264 >= (uintptr_t)(t263)) gm_trap_index((uintptr_t)t264, t263, gm_srcismcavhg9rl5, 142, 35);
                                                                gm_b16_8 t265 = GM_LD(gm_b16_8, ((((uint8_t *)t262) + (uintptr_t)t264 * 88) + 40));
                                                                gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                                                                gm_l36 = t266;
                                                                gm_l37 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t268 = gm_l37;
                                                                        uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                        uint8_t t270 = (t268 < t269);
                                                                        if (!t270) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        {
                                                                            uint64_t t271 = gm_l37;
                                                                            void * t272 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                            uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                            uint64_t t274 = gm_l37;
                                                                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)t272) + (uintptr_t)t274 * 4));
                                                                            gm_tn68el8d14vku t276;
                                                                            GM_ST(uint32_t, (uint8_t *)&t276 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t276 + 0), t271);
                                                                            GM_ST(uint32_t, ((uint8_t *)&t276 + 8), t275);
                                                                            gm_l60 = t276;
                                                                            {
                                                                                {
                                                                                    uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                                                                                    gm_l38 = t277;
                                                                                    uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l60) + 8));
                                                                                    gm_l39 = t278;
                                                                                    {
                                                                                        {
                                                                                            uint32_t t279 = gm_l39;
                                                                                            uint32_t t280 = gm_l32;
                                                                                            uint8_t t281 = ((t279 == t280));
                                                                                            if (!t281) {
                                                                                                goto gm_lb34;
                                                                                            }
                                                                                            uint64_t t282 = gm_l38;
                                                                                            uint64_t t283 = gm_l31;
                                                                                            uint8_t t284 = (!(t282 == t283));
                                                                                            if (!t284) {
                                                                                                goto gm_lb34;
                                                                                            }
                                                                                            gm_l35 = ((uint8_t)1);
                                                                                            goto gm_lb33;
                                                                                        }
gm_lb34:;
                                                                                    }
gm_lb33:;
                                                                                    goto gm_lb31;
                                                                                }
gm_lb32:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 142, 13);
                                                                            }
gm_lb31:;
                                                                        }
gm_lb30:;
                                                                        uint64_t t285 = gm_l37;
                                                                        uint64_t t286 = (uint64_t)((uint64_t)t285 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l37 = t286;
                                                                    }
                                                                }
gm_lb28:;
                                                                {
                                                                    {
                                                                        uint8_t t287 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                                                                        if (t287) {
                                                                            goto gm_lb36;
                                                                        }
                                                                        gm_l63 = ((uint8_t)1);
                                                                        goto gm_lb35;
                                                                    }
gm_lb36:;
                                                                    {
                                                                        gm_l63 = ((uint8_t)0);
                                                                        goto gm_lb35;
                                                                    }
gm_lb37:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 143, 16);
                                                                }
gm_lb35:;
                                                                uint8_t t288 = gm_l63;
                                                                if (t288) {
                                                                    gm_l62 = ((uint8_t)1);
                                                                } else {
                                                                    uint8_t t289 = gm_l35;
                                                                    gm_l62 = t289;
                                                                }
                                                                uint8_t t290 = gm_l62;
                                                                if (t290) {
                                                                    gm_l61 = ((uint8_t)1);
                                                                } else {
                                                                    uint32_t t291 = gm_l32;
                                                                    uint32_t t292 = gm_l11;
                                                                    uint8_t t293 = ((t291 == t292));
                                                                    gm_l61 = t293;
                                                                }
                                                                uint8_t t294 = gm_l61;
                                                                if (t294) {
                                                                    uint8_t t295 = gm_l33;
                                                                    if (t295) {
                                                                        gm_l27 = ((uint8_t)0);
                                                                    }
                                                                    goto gm_lb25;
                                                                }
                                                                void * t296 = (void *)((uint8_t *)&F.l25);
                                                                uint32_t t297 = gm_l32;
                                                                gm_b0_1 t298 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t296, t297);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll233;
                                                                }
                                                                void * t299 = (void *)((uint8_t *)&F.l26);
                                                                uint8_t t300 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                                                                if (!t300) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 148, 21);
                                                                uint32_t t301 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                                                                gm_b0_1 t302 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t299, t301);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll233;
                                                                }
                                                                goto gm_lb26;
                                                            }
gm_lb27:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 137, 9);
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    uint64_t t303 = gm_l30;
                                                    uint64_t t304 = (uint64_t)((uint64_t)t303 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l30 = t304;
                                                }
                                            }
                                            goto gm_ls305;
gm_ll233:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                                            }
                                            goto gm_ll94;
gm_ls305:;
gm_lb23:;
                                        }
                                        {
                                            uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                            uint8_t t307 = ((t306 == ((uint64_t)0ULL)));
                                            if (t307) {
                                                goto gm_lb10;
                                            }
                                            uint8_t t308 = gm_l28;
                                            if (t308) {
                                                uint8_t t309 = gm_l27;
                                                uint8_t t310 = (uint8_t)!t309;
                                                if (t310) {
                                                    goto gm_lb10;
                                                }
                                                F.l40 = ((uint64_t)0ULL);
                                                gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                                gm_l41 = t311;
                                                gm_l42 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t313 = gm_l42;
                                                        uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                        uint8_t t315 = (t313 < t314);
                                                        if (!t315) {
                                                            goto gm_lb38;
                                                        }
                                                        {
                                                            void * t316 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                            uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                            uint64_t t318 = gm_l42;
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&F.l43), (((uint8_t *)t316) + (uintptr_t)t318 * 96), 96);
                                                                    uint32_t t319 = GM_LD(uint32_t, ((uint8_t *)&F.l43));
                                                                    uint32_t t320 = gm_l11;
                                                                    uint8_t t321 = (!(t319 == t320));
                                                                    if (t321) {
                                                                        goto gm_lb40;
                                                                    }
                                                                    void * t322 = gm_l0;
                                                                    void * t323 = gm_l13;
                                                                    gm_closure t324 = ((gm_closure){(void *)gm_f_fn_j82rb7a, (void *)&F.h, cx});
                                                                    gm_f_for_each_target_ceojvht(t322, t323, t324);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll312;
                                                                    }
                                                                    goto gm_lb41;
                                                                }
gm_lb42:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 156, 13);
                                                            }
gm_lb41:;
                                                        }
gm_lb40:;
                                                        uint64_t t325 = gm_l42;
                                                        uint64_t t326 = (uint64_t)((uint64_t)t325 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l42 = t326;
                                                    }
                                                }
                                                goto gm_ls327;
gm_ll312:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb38; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb40; }
                                                }
                                                goto gm_ll94;
gm_ls327:;
gm_lb38:;
                                                uint64_t t328 = F.l40;
                                                uint8_t t329 = (t328 > ((uint64_t)1ULL));
                                                if (t329) {
                                                    goto gm_lb10;
                                                }
                                            }
                                            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
                                            gm_b16_8 t332 = gm_f_distinct_5ojs3tk_s8bq5vr((void *)NULL, cx, NULL, t331);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            gm_l44 = t332;
                                            gm_l45 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t334 = gm_l45;
                                                    uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                    uint8_t t336 = (t334 < t335);
                                                    if (!t336) {
                                                        goto gm_lb43;
                                                    }
                                                    {
                                                        void * t337 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                                        uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                        uint64_t t339 = gm_l45;
                                                        {
                                                            {
                                                                uint32_t t340 = GM_LD(uint32_t, (((uint8_t *)t337) + (uintptr_t)t339 * 4));
                                                                gm_l46 = t340;
                                                                gm_trqfvmjtt4sij t341;
                                                                gm_f_list_go2qg0b_s8bq5vr((void *)&t341, (void *)NULL, cx, NULL);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                F.l47 = t341;
                                                                gm_l49 = ((uint64_t)0ULL);
                                                                uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                gm_l48 = t342;
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t344 = gm_l49;
                                                                        uint64_t t345 = gm_l48;
                                                                        uint8_t t346 = (t344 < t345);
                                                                        if (!t346) {
                                                                            goto gm_lb48;
                                                                        }
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint64_t t347 = gm_l49;
                                                                                    gm_l50 = t347;
                                                                                    void * t348 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                                                    uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                                                    uint64_t t350 = gm_l50;
                                                                                    if ((uintptr_t)t350 >= (uintptr_t)(t349)) gm_trap_index((uintptr_t)t350, t349, gm_srcismcavhg9rl5, 164, 39);
                                                                                    uint32_t t351 = GM_LD(uint32_t, (((uint8_t *)t348) + (uintptr_t)t350 * 4));
                                                                                    uint32_t t352 = gm_l46;
                                                                                    uint8_t t353 = ((t351 == t352));
                                                                                    if (t353) {
                                                                                        void * t354 = (void *)((uint8_t *)&F.l47);
                                                                                        void * t355 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                        uint64_t t356 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                        uint64_t t357 = gm_l50;
                                                                                        if ((uintptr_t)t357 >= (uintptr_t)(t356)) gm_trap_index((uintptr_t)t357, t356, gm_srcismcavhg9rl5, 164, 63);
                                                                                        uint32_t t358 = GM_LD(uint32_t, (((uint8_t *)t355) + (uintptr_t)t357 * 4));
                                                                                        gm_b0_1 t359 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t354, t358);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll343;
                                                                                        }
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb52:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 164, 13);
                                                                            }
gm_lb51:;
                                                                        }
gm_lb50:;
                                                                        uint64_t t360 = gm_l49;
                                                                        uint64_t t361 = (uint64_t)((uint64_t)t360 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l49 = t361;
                                                                    }
                                                                }
                                                                goto gm_ls362;
gm_ll343:;
                                                                if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                if (gm_unw.kind == GM_BREAK) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb48; }
                                                                if (gm_unw.kind == GM_CONTINUE) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb50; }
                                                                }
                                                                goto gm_ll333;
gm_ls362:;
gm_lb48:;
                                                                void * t363 = (void *)((uint8_t *)&F.l6);
                                                                uint32_t t364 = gm_l11;
                                                                gm_tdvq40fmif5j0 t365;
                                                                GM_ST(uint32_t, ((uint8_t *)&t365 + 0), t364);
                                                                gm_l51 = t365;
                                                                void * t366 = (void *)((uint8_t *)&gm_l51);
                                                                uint64_t t367 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                                gm_b16_8 t368;
                                                                GM_ST(void *, (uint8_t *)&t368, (void *)(((uint8_t *)t366 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t368 + 8, (uintptr_t)(t367));
                                                                uint32_t t369 = gm_l11;
                                                                gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&F.l47));
                                                                gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&t370));
                                                                gm_b16_8 t372 = gm_f_clone_region_867ft3u_s8bq5vr((void *)NULL, cx, NULL, t363, t368, t369, t371);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                gm_l52 = t372;
                                                                void * t373 = gm_l0;
                                                                void * t374 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                                                uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t375)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t375, gm_srcismcavhg9rl5, 166, 23);
                                                                uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t374) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                                uint32_t t377 = gm_l46;
                                                                gm_b0_1 t378 = gm_f_decide_egniob2_s8bq5vr((void *)NULL, cx, NULL, t373, t376, t377);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                goto gm_lb46;
                                                            }
gm_lb47:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 162, 9);
                                                        }
gm_lb46:;
                                                    }
gm_lb45:;
                                                    uint64_t t379 = gm_l45;
                                                    uint64_t t380 = (uint64_t)((uint64_t)t379 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l45 = t380;
                                                }
                                            }
                                            goto gm_ls381;
gm_ll333:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb43; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb45; }
                                            }
                                            goto gm_ll94;
gm_ls381:;
gm_lb43:;
                                        }
                                        {
                                            gm_l7 = ((uint8_t)1);
                                            goto gm_lb11;
                                        }
                                    }
gm_lb12:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 114, 5);
                                }
                            }
gm_lb11:;
                        }
                    }
gm_lb10:;
                }
                {
                    uint64_t t382 = gm_l10;
                    uint64_t t383 = (uint64_t)((uint64_t)t382 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t383;
                }
            }
        }
        goto gm_ls384;
gm_ll94:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb10; }
        }
        goto gm_lad;
gm_ls384:;
gm_lb8:;
    }
    {
        uint8_t t385 = gm_l7;
        if (t385) {
            void * t386 = (void *)((uint8_t *)&F.l6);
            gm_b0_1 t387 = gm_f_join_copies_h5qldds_s8bq5vr((void *)NULL, cx, NULL, t386);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t388 = gm_l7;
        F.ret = t388;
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
__attribute__((aligned(4))) uint8_t gm_f_thread_jumps_rtpjf05_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_thread_jumps_rtpjf05 F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* some */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    uint8_t gm_l7; /* any */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* b */
    gm_b16_8 gm_l12; /* xs */
    void * gm_l13; /* t */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* ok */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* v */
    void * gm_l19; /* i */
    gm_tdvq40fmif5j0 gm_l20; /* <temporary array> */
    uint8_t gm_l21; /* fresh */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint32_t gm_l24; /* p */
    uint8_t gm_l27; /* back_all */
    uint8_t gm_l28; /* head */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* k */
    uint32_t gm_l32; /* p */
    uint8_t gm_l33; /* back */
    gm_t9805qtonbsag gm_l34; /* way */
    uint8_t gm_l35; /* twice */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* j */
    uint32_t gm_l39; /* q */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    uint32_t gm_l46; /* s */
    uint64_t gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* k */
    gm_tdvq40fmif5j0 gm_l51; /* <temporary array> */
    gm_b16_8 gm_l52; /* copy */
    GM_STACK_CHECK(&F, 2599u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    gm_tn68el8d14vku gm_l58;
    uint8_t gm_l59;
    gm_tn68el8d14vku gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    {
        gm_l1 = ((uint8_t)0);
        void * t54 = gm_l0;
        gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t54) + 128));
        gm_l2 = t55;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t57 = gm_l3;
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t59 = (t57 < t58);
                if (!t59) {
                    goto gm_lb1;
                }
                {
                    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t62 = gm_l3;
                    {
                        {
                            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
                            gm_l4 = t63;
                            {
                                {
                                    void * t64 = gm_l0;
                                    void * t65 = GM_LD(void *, (((uint8_t *)t64) + 88));
                                    uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t64) + 88) + 8));
                                    uint32_t t67 = gm_l4;
                                    if ((uintptr_t)t67 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t67, t66, gm_srcismcavhg9rl5, 104, 12);
                                    uint64_t t68 = GM_LD(uint64_t, (((((uint8_t *)t65) + (uintptr_t)t67 * 88) + 40) + 8));
                                    uint8_t t69 = (t68 > ((uint64_t)1ULL));
                                    if (!t69) {
                                        goto gm_lb7;
                                    }
                                    void * t70 = gm_l0;
                                    uint32_t t71 = gm_l4;
                                    uint8_t t72 = gm_f_has_phis_5lud84e(t70, t71);
                                    if (!t72) {
                                        goto gm_lb7;
                                    }
                                    void * t73 = gm_l0;
                                    uint32_t t74 = gm_l4;
                                    void * t75 = gm_f_terminator_vfgmu2g(t73, t74);
                                    gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t75));
                                    gm_t9qkh0rsooc8d t77;
                                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)73ULL));
                                    gm_t9qkh0rsooc8d t78;
                                    GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)74ULL));
                                    gm_t9qkh0rsooc8d t79;
                                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)77ULL));
                                    gm_tk22flr9mh3ql t80;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 0), t77);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 1), t78);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 2), t79);
                                    uint8_t t81 = 0;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 0, ((uint8_t *)&t76))) t81 = 1;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 1, ((uint8_t *)&t76))) t81 = 1;
                                    if (gm_eqskds3peaki(((uint8_t *)&t80) + 2, ((uint8_t *)&t76))) t81 = 1;
                                    uint8_t t82 = (uint8_t)(t81);
                                    if (!t82) {
                                        goto gm_lb7;
                                    }
                                    gm_l1 = ((uint8_t)1);
                                    goto gm_lb1;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 103, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t83 = gm_l3;
                uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t84;
            }
        }
gm_lb1:;
        uint8_t t85 = gm_l1;
        uint8_t t86 = (uint8_t)!t85;
        if (t86) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t87 = gm_l0;
        gm_te82engiqkm1j t88;
        gm_f_dominators_g74qqe3_sso7d0d((void *)&t88, (void *)NULL, cx, NULL, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t88;
        void * t89 = gm_l0;
        gm_tovs8dbk32vt9 t90;
        gm_f_new_cloner_kbjqogq_sso7d0d((void *)&t90, (void *)NULL, cx, NULL, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t90;
        gm_l7 = ((uint8_t)0);
    }
    {
        void * t91 = gm_l0;
        void * t92 = (void *)((uint8_t *)&F.l5);
        gm_f_find_loops_pbf4fm9_sso7d0d((void *)&F.l8, (void *)NULL, cx, NULL, t91, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_l9 = t93;
        gm_l10 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t95 = gm_l10;
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t97 = (t95 < t96);
                    if (!t97) {
                        goto gm_lb8;
                    }
                    {
                        {
                            void * t98 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            uint64_t t100 = gm_l10;
                            {
                                {
                                    {
                                        {
                                            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t98) + (uintptr_t)t100 * 4));
                                            gm_l11 = t101;
                                            void * t102 = gm_l0;
                                            void * t103 = GM_LD(void *, (((uint8_t *)t102) + 88));
                                            uint64_t t104 = GM_LD(uint64_t, ((((uint8_t *)t102) + 88) + 8));
                                            uint32_t t105 = gm_l11;
                                            if ((uintptr_t)t105 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t105, t104, gm_srcismcavhg9rl5, 115, 15);
                                            gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)t103) + (uintptr_t)t105 * 88));
                                            gm_l12 = t106;
                                            void * t107 = gm_l0;
                                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 88));
                                            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 88) + 8));
                                            uint32_t t110 = gm_l11;
                                            if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcismcavhg9rl5, 116, 12);
                                            uint8_t t111 = GM_LD(uint8_t, ((((uint8_t *)t108) + (uintptr_t)t110 * 88) + 80));
                                            if (t111) {
                                                gm_l55 = ((uint8_t)1);
                                            } else {
                                                uint32_t t112 = gm_l11;
                                                void * t113 = gm_l0;
                                                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 128));
                                                uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 128) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t115, gm_srcismcavhg9rl5, 116, 37);
                                                uint32_t t116 = GM_LD(uint32_t, (((uint8_t *)t114) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                uint8_t t117 = ((t112 == t116));
                                                gm_l55 = t117;
                                            }
                                            uint8_t t118 = gm_l55;
                                            if (t118) {
                                                gm_l54 = ((uint8_t)1);
                                            } else {
                                                void * t119 = gm_l0;
                                                void * t120 = GM_LD(void *, (((uint8_t *)t119) + 88));
                                                uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)t119) + 88) + 8));
                                                uint32_t t122 = gm_l11;
                                                if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srcismcavhg9rl5, 116, 51);
                                                uint64_t t123 = GM_LD(uint64_t, (((((uint8_t *)t120) + (uintptr_t)t122 * 88) + 40) + 8));
                                                uint8_t t124 = (t123 < ((uint64_t)2ULL));
                                                gm_l54 = t124;
                                            }
                                            uint8_t t125 = gm_l54;
                                            if (t125) {
                                                gm_l53 = ((uint8_t)1);
                                            } else {
                                                void * t126 = gm_l0;
                                                void * t127 = GM_LD(void *, (((uint8_t *)t126) + 8));
                                                uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)t126) + 8) + 8));
                                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t130, gm_srcismcavhg9rl5, 116, 86);
                                                uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                if ((uintptr_t)t131 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t131, t128, gm_srcismcavhg9rl5, 116, 80);
                                                gm_t9qkh0rsooc8d t132 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t127) + (uintptr_t)t131 * 40));
                                                uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&t132) + 0));
                                                uint8_t t134 = (uint8_t)(!(t133 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t135;
                                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)7ULL));
                                                gm_l53 = t134;
                                            }
                                            uint8_t t136 = gm_l53;
                                            if (t136) {
                                                goto gm_lb10;
                                            }
                                            void * t137 = gm_l0;
                                            uint32_t t138 = gm_l11;
                                            void * t139 = gm_f_terminator_vfgmu2g(t137, t138);
                                            gm_l13 = t139;
                                            void * t140 = gm_l13;
                                            gm_t9qkh0rsooc8d t141 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t140));
                                            gm_t9qkh0rsooc8d t142;
                                            GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)73ULL));
                                            gm_t9qkh0rsooc8d t143;
                                            GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)74ULL));
                                            gm_t9qkh0rsooc8d t144;
                                            GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)77ULL));
                                            gm_tk22flr9mh3ql t145;
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 0), t142);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 1), t143);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 2), t144);
                                            uint8_t t146 = 0;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 0, ((uint8_t *)&t141))) t146 = 1;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 1, ((uint8_t *)&t141))) t146 = 1;
                                            if (gm_eqskds3peaki(((uint8_t *)&t145) + 2, ((uint8_t *)&t141))) t146 = 1;
                                            uint8_t t147 = (uint8_t)(!t146);
                                            if (t147) {
                                                goto gm_lb10;
                                            }
                                        }
                                        {
                                            gm_l14 = ((uint64_t)0ULL);
                                            gm_l15 = ((uint8_t)1);
                                            void * t148 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint64_t x153 = t150;
                                            uint64_t r151 = (uint64_t)(x153 - ((uint64_t)1ULL)); bool o152 = r151 > x153;
                                            if (o152) gm_trap("integer overflow in `-`", gm_srcismcavhg9rl5, 121, 23);
                                            uint64_t t154 = r151;
                                            uint64_t t155 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t156 = (uintptr_t)t154;
                                            if (t155 > t156 || t156 > (uintptr_t)t149) gm_trap_slice(t155, t156, t149, gm_srcismcavhg9rl5, 121, 18);
                                            uint64_t t157 = ((uintptr_t)t154) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t158;
                                            GM_ST(void *, (uint8_t *)&t158, (void *)(((uint8_t *)t148 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(t157));
                                            gm_l16 = t158;
                                            gm_l17 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t160 = gm_l17;
                                                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t162 = (t160 < t161);
                                                    if (!t162) {
                                                        goto gm_lb13;
                                                    }
                                                    {
                                                        void * t163 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t165 = gm_l17;
                                                        {
                                                            {
                                                                uint32_t t166 = GM_LD(uint32_t, (((uint8_t *)t163) + (uintptr_t)t165 * 4));
                                                                gm_l18 = t166;
                                                                void * t167 = gm_l0;
                                                                void * t168 = GM_LD(void *, (((uint8_t *)t167) + 8));
                                                                uint64_t t169 = GM_LD(uint64_t, ((((uint8_t *)t167) + 8) + 8));
                                                                uint32_t t170 = gm_l18;
                                                                if ((uintptr_t)t170 >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)t170, t169, gm_srcismcavhg9rl5, 122, 19);
                                                                void * t171 = (void *)(((uint8_t *)t168) + (uintptr_t)t170 * 40);
                                                                gm_l19 = t171;
                                                                void * t172 = gm_l19;
                                                                gm_t9qkh0rsooc8d t173 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t172));
                                                                gm_t9qkh0rsooc8d t174;
                                                                GM_ST(uint8_t, ((uint8_t *)&t174 + 0), ((uint8_t)7ULL));
                                                                gm_t9qkh0rsooc8d t175;
                                                                GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)71ULL));
                                                                gm_t0am46iohlpol t176;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 0), t174);
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 1), t175);
                                                                uint8_t t177 = 0;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t176) + 0, ((uint8_t *)&t173))) t177 = 1;
                                                                if (gm_eqskds3peaki(((uint8_t *)&t176) + 1, ((uint8_t *)&t173))) t177 = 1;
                                                                uint8_t t178 = (uint8_t)(t177);
                                                                if (t178) {
                                                                    goto gm_lb15;
                                                                }
                                                                void * t179 = gm_l19;
                                                                gm_t9qkh0rsooc8d t180 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t179));
                                                                uint8_t t181 = gm_f_is_pure_ik3hok8(t180);
                                                                uint8_t t182 = (uint8_t)!t181;
                                                                if (t182) {
                                                                    gm_l15 = ((uint8_t)0);
                                                                }
                                                                void * t183 = gm_l19;
                                                                uint8_t t184 = gm_f_is_remat_hp629pm(t183);
                                                                uint8_t t185 = (uint8_t)!t184;
                                                                if (t185) {
                                                                    uint64_t t186 = gm_l14;
                                                                    uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
                                                                    if (o188) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 125, 34);
                                                                    uint64_t t189 = r187;
                                                                    gm_l14 = t189;
                                                                }
                                                                goto gm_lb16;
                                                            }
gm_lb17:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 121, 9);
                                                        }
gm_lb16:;
                                                    }
gm_lb15:;
                                                    uint64_t t190 = gm_l17;
                                                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l17 = t191;
                                                }
                                            }
gm_lb13:;
                                            uint8_t t192 = gm_l15;
                                            uint8_t t193 = (uint8_t)!t192;
                                            if (t193) {
                                                gm_l57 = ((uint8_t)1);
                                            } else {
                                                uint64_t t194 = gm_l14;
                                                uint8_t t195 = (t194 > ((uint64_t)4ULL));
                                                gm_l57 = t195;
                                            }
                                        }
                                        {
                                            uint8_t t196 = gm_l57;
                                            if (t196) {
                                                gm_l56 = ((uint8_t)1);
                                            } else {
                                                void * t197 = (void *)((uint8_t *)&F.l6);
                                                uint32_t t198 = gm_l11;
                                                gm_tdvq40fmif5j0 t199;
                                                GM_ST(uint32_t, ((uint8_t *)&t199 + 0), t198);
                                                gm_l20 = t199;
                                                void * t200 = (void *)((uint8_t *)&gm_l20);
                                                uint64_t t201 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                gm_b16_8 t202;
                                                GM_ST(void *, (uint8_t *)&t202, (void *)(((uint8_t *)t200 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                                GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(t201));
                                                uint8_t t203 = gm_f_is_touched_0lrfoic(t197, t202);
                                                gm_l56 = t203;
                                            }
                                            uint8_t t204 = gm_l56;
                                            if (t204) {
                                                goto gm_lb10;
                                            }
                                            gm_l21 = ((uint8_t)0);
                                            void * t205 = gm_l0;
                                            void * t206 = GM_LD(void *, (((uint8_t *)t205) + 88));
                                            uint64_t t207 = GM_LD(uint64_t, ((((uint8_t *)t205) + 88) + 8));
                                            uint32_t t208 = gm_l11;
                                            if ((uintptr_t)t208 >= (uintptr_t)(t207)) gm_trap_index((uintptr_t)t208, t207, gm_srcismcavhg9rl5, 130, 18);
                                            gm_b16_8 t209 = GM_LD(gm_b16_8, ((((uint8_t *)t206) + (uintptr_t)t208 * 88) + 40));
                                            gm_l22 = t209;
                                            gm_l23 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t211 = gm_l23;
                                                    uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                    uint8_t t213 = (t211 < t212);
                                                    if (!t213) {
                                                        goto gm_lb18;
                                                    }
                                                    {
                                                        void * t214 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint64_t t216 = gm_l23;
                                                        {
                                                            {
                                                                uint32_t t217 = GM_LD(uint32_t, (((uint8_t *)t214) + (uintptr_t)t216 * 4));
                                                                gm_l24 = t217;
                                                                uint32_t t218 = gm_l24;
                                                                uint64_t t219 = (uint64_t)t218;
                                                                uint64_t t220 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                                                uint8_t t221 = (t219 >= t220);
                                                                if (t221) {
                                                                    gm_l21 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 130, 9);
                                                        }
gm_lb21:;
                                                    }
gm_lb20:;
                                                    uint64_t t222 = gm_l23;
                                                    uint64_t t223 = (uint64_t)((uint64_t)t222 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l23 = t223;
                                                }
                                            }
gm_lb18:;
                                            uint8_t t224 = gm_l21;
                                            if (t224) {
                                                goto gm_lb10;
                                            }
                                            gm_trqfvmjtt4sij t225;
                                            gm_f_list_go2qg0b_sso7d0d((void *)&t225, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            F.l25 = t225;
                                            gm_trqfvmjtt4sij t226;
                                            gm_f_list_go2qg0b_sso7d0d((void *)&t226, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            F.l26 = t226;
                                            gm_l27 = ((uint8_t)1);
                                            gm_l28 = ((uint8_t)0);
                                            void * t227 = gm_l0;
                                            void * t228 = GM_LD(void *, (((uint8_t *)t227) + 88));
                                            uint64_t t229 = GM_LD(uint64_t, ((((uint8_t *)t227) + 88) + 8));
                                            uint32_t t230 = gm_l11;
                                            if ((uintptr_t)t230 >= (uintptr_t)(t229)) gm_trap_index((uintptr_t)t230, t229, gm_srcismcavhg9rl5, 137, 31);
                                            gm_b16_8 t231 = GM_LD(gm_b16_8, ((((uint8_t *)t228) + (uintptr_t)t230 * 88) + 40));
                                            gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&t231));
                                            gm_l29 = t232;
                                        }
                                        {
                                            gm_l30 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t234 = gm_l30;
                                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint8_t t236 = (t234 < t235);
                                                    if (!t236) {
                                                        goto gm_lb23;
                                                    }
                                                    {
                                                        uint64_t t237 = gm_l30;
                                                        void * t238 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                        uint64_t t240 = gm_l30;
                                                        uint32_t t241 = GM_LD(uint32_t, (((uint8_t *)t238) + (uintptr_t)t240 * 4));
                                                        gm_tn68el8d14vku t242;
                                                        GM_ST(uint32_t, (uint8_t *)&t242 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t242 + 0), t237);
                                                        GM_ST(uint32_t, ((uint8_t *)&t242 + 8), t241);
                                                        gm_l58 = t242;
                                                        {
                                                            {
                                                                uint64_t t243 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                                                gm_l31 = t243;
                                                                uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)&gm_l58) + 8));
                                                                gm_l32 = t244;
                                                                void * t245 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
                                                                uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                                                uint32_t t247 = gm_l32;
                                                                if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcismcavhg9rl5, 138, 21);
                                                                uint32_t t248 = GM_LD(uint32_t, (((uint8_t *)t245) + (uintptr_t)t247 * 4));
                                                                uint8_t t249 = (!(t248 == ((uint32_t)4294967295ULL)));
                                                                if (t249) {
                                                                    void * t250 = (void *)((uint8_t *)&F.l5);
                                                                    uint32_t t251 = gm_l11;
                                                                    uint32_t t252 = gm_l32;
                                                                    uint8_t t253 = gm_f_dominates_c1fcs99(t250, t251, t252);
                                                                    gm_l59 = t253;
                                                                } else {
                                                                    gm_l59 = ((uint8_t)0);
                                                                }
                                                                uint8_t t254 = gm_l59;
                                                                gm_l33 = t254;
                                                                uint8_t t255 = gm_l33;
                                                                if (t255) {
                                                                    gm_l28 = ((uint8_t)1);
                                                                }
                                                                void * t256 = gm_l0;
                                                                void * t257 = (void *)((uint8_t *)&F.l5);
                                                                uint32_t t258 = gm_l11;
                                                                uint64_t t259 = gm_l31;
                                                                gm_t9805qtonbsag t260 = gm_f_way_from_f1vqm5f(t256, t257, t258, t259);
                                                                gm_l34 = t260;
                                                                gm_l35 = ((uint8_t)0);
                                                                void * t261 = gm_l0;
                                                                void * t262 = GM_LD(void *, (((uint8_t *)t261) + 88));
                                                                uint64_t t263 = GM_LD(uint64_t, ((((uint8_t *)t261) + 88) + 8));
                                                                uint32_t t264 = gm_l11;
                                                                if ((uintptr_t)t264 >= (uintptr_t)(t263)) gm_trap_index((uintptr_t)t264, t263, gm_srcismcavhg9rl5, 142, 35);
                                                                gm_b16_8 t265 = GM_LD(gm_b16_8, ((((uint8_t *)t262) + (uintptr_t)t264 * 88) + 40));
                                                                gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                                                                gm_l36 = t266;
                                                                gm_l37 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t268 = gm_l37;
                                                                        uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                        uint8_t t270 = (t268 < t269);
                                                                        if (!t270) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        {
                                                                            uint64_t t271 = gm_l37;
                                                                            void * t272 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                            uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                            uint64_t t274 = gm_l37;
                                                                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)t272) + (uintptr_t)t274 * 4));
                                                                            gm_tn68el8d14vku t276;
                                                                            GM_ST(uint32_t, (uint8_t *)&t276 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t276 + 0), t271);
                                                                            GM_ST(uint32_t, ((uint8_t *)&t276 + 8), t275);
                                                                            gm_l60 = t276;
                                                                            {
                                                                                {
                                                                                    uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                                                                                    gm_l38 = t277;
                                                                                    uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l60) + 8));
                                                                                    gm_l39 = t278;
                                                                                    {
                                                                                        {
                                                                                            uint32_t t279 = gm_l39;
                                                                                            uint32_t t280 = gm_l32;
                                                                                            uint8_t t281 = ((t279 == t280));
                                                                                            if (!t281) {
                                                                                                goto gm_lb34;
                                                                                            }
                                                                                            uint64_t t282 = gm_l38;
                                                                                            uint64_t t283 = gm_l31;
                                                                                            uint8_t t284 = (!(t282 == t283));
                                                                                            if (!t284) {
                                                                                                goto gm_lb34;
                                                                                            }
                                                                                            gm_l35 = ((uint8_t)1);
                                                                                            goto gm_lb33;
                                                                                        }
gm_lb34:;
                                                                                    }
gm_lb33:;
                                                                                    goto gm_lb31;
                                                                                }
gm_lb32:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 142, 13);
                                                                            }
gm_lb31:;
                                                                        }
gm_lb30:;
                                                                        uint64_t t285 = gm_l37;
                                                                        uint64_t t286 = (uint64_t)((uint64_t)t285 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l37 = t286;
                                                                    }
                                                                }
gm_lb28:;
                                                                {
                                                                    {
                                                                        uint8_t t287 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                                                                        if (t287) {
                                                                            goto gm_lb36;
                                                                        }
                                                                        gm_l63 = ((uint8_t)1);
                                                                        goto gm_lb35;
                                                                    }
gm_lb36:;
                                                                    {
                                                                        gm_l63 = ((uint8_t)0);
                                                                        goto gm_lb35;
                                                                    }
gm_lb37:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 143, 16);
                                                                }
gm_lb35:;
                                                                uint8_t t288 = gm_l63;
                                                                if (t288) {
                                                                    gm_l62 = ((uint8_t)1);
                                                                } else {
                                                                    uint8_t t289 = gm_l35;
                                                                    gm_l62 = t289;
                                                                }
                                                                uint8_t t290 = gm_l62;
                                                                if (t290) {
                                                                    gm_l61 = ((uint8_t)1);
                                                                } else {
                                                                    uint32_t t291 = gm_l32;
                                                                    uint32_t t292 = gm_l11;
                                                                    uint8_t t293 = ((t291 == t292));
                                                                    gm_l61 = t293;
                                                                }
                                                                uint8_t t294 = gm_l61;
                                                                if (t294) {
                                                                    uint8_t t295 = gm_l33;
                                                                    if (t295) {
                                                                        gm_l27 = ((uint8_t)0);
                                                                    }
                                                                    goto gm_lb25;
                                                                }
                                                                void * t296 = (void *)((uint8_t *)&F.l25);
                                                                uint32_t t297 = gm_l32;
                                                                gm_b0_1 t298 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t296, t297);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll233;
                                                                }
                                                                void * t299 = (void *)((uint8_t *)&F.l26);
                                                                uint8_t t300 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                                                                if (!t300) gm_trap("unwrap of null", gm_srcismcavhg9rl5, 148, 21);
                                                                uint32_t t301 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                                                                gm_b0_1 t302 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t299, t301);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll233;
                                                                }
                                                                goto gm_lb26;
                                                            }
gm_lb27:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 137, 9);
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    uint64_t t303 = gm_l30;
                                                    uint64_t t304 = (uint64_t)((uint64_t)t303 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l30 = t304;
                                                }
                                            }
                                            goto gm_ls305;
gm_ll233:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                                            }
                                            goto gm_ll94;
gm_ls305:;
gm_lb23:;
                                        }
                                        {
                                            uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                            uint8_t t307 = ((t306 == ((uint64_t)0ULL)));
                                            if (t307) {
                                                goto gm_lb10;
                                            }
                                            uint8_t t308 = gm_l28;
                                            if (t308) {
                                                uint8_t t309 = gm_l27;
                                                uint8_t t310 = (uint8_t)!t309;
                                                if (t310) {
                                                    goto gm_lb10;
                                                }
                                                F.l40 = ((uint64_t)0ULL);
                                                gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                                gm_l41 = t311;
                                                gm_l42 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t313 = gm_l42;
                                                        uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                        uint8_t t315 = (t313 < t314);
                                                        if (!t315) {
                                                            goto gm_lb38;
                                                        }
                                                        {
                                                            void * t316 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                            uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                            uint64_t t318 = gm_l42;
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&F.l43), (((uint8_t *)t316) + (uintptr_t)t318 * 96), 96);
                                                                    uint32_t t319 = GM_LD(uint32_t, ((uint8_t *)&F.l43));
                                                                    uint32_t t320 = gm_l11;
                                                                    uint8_t t321 = (!(t319 == t320));
                                                                    if (t321) {
                                                                        goto gm_lb40;
                                                                    }
                                                                    void * t322 = gm_l0;
                                                                    void * t323 = gm_l13;
                                                                    gm_closure t324 = ((gm_closure){(void *)gm_f_fn_j82rb7a, (void *)&F.h, cx});
                                                                    gm_f_for_each_target_ceojvht(t322, t323, t324);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll312;
                                                                    }
                                                                    goto gm_lb41;
                                                                }
gm_lb42:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 156, 13);
                                                            }
gm_lb41:;
                                                        }
gm_lb40:;
                                                        uint64_t t325 = gm_l42;
                                                        uint64_t t326 = (uint64_t)((uint64_t)t325 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l42 = t326;
                                                    }
                                                }
                                                goto gm_ls327;
gm_ll312:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb38; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb40; }
                                                }
                                                goto gm_ll94;
gm_ls327:;
gm_lb38:;
                                                uint64_t t328 = F.l40;
                                                uint8_t t329 = (t328 > ((uint64_t)1ULL));
                                                if (t329) {
                                                    goto gm_lb10;
                                                }
                                            }
                                            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
                                            gm_b16_8 t332 = gm_f_distinct_5ojs3tk_sso7d0d((void *)NULL, cx, NULL, t331);
                                            if (gm_unw.kind) {
                                                goto gm_ll94;
                                            }
                                            gm_l44 = t332;
                                            gm_l45 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t334 = gm_l45;
                                                    uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                    uint8_t t336 = (t334 < t335);
                                                    if (!t336) {
                                                        goto gm_lb43;
                                                    }
                                                    {
                                                        void * t337 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                                        uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                        uint64_t t339 = gm_l45;
                                                        {
                                                            {
                                                                uint32_t t340 = GM_LD(uint32_t, (((uint8_t *)t337) + (uintptr_t)t339 * 4));
                                                                gm_l46 = t340;
                                                                gm_trqfvmjtt4sij t341;
                                                                gm_f_list_go2qg0b_sso7d0d((void *)&t341, (void *)NULL, cx, NULL);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                F.l47 = t341;
                                                                gm_l49 = ((uint64_t)0ULL);
                                                                uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                gm_l48 = t342;
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t344 = gm_l49;
                                                                        uint64_t t345 = gm_l48;
                                                                        uint8_t t346 = (t344 < t345);
                                                                        if (!t346) {
                                                                            goto gm_lb48;
                                                                        }
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint64_t t347 = gm_l49;
                                                                                    gm_l50 = t347;
                                                                                    void * t348 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                                                    uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                                                    uint64_t t350 = gm_l50;
                                                                                    if ((uintptr_t)t350 >= (uintptr_t)(t349)) gm_trap_index((uintptr_t)t350, t349, gm_srcismcavhg9rl5, 164, 39);
                                                                                    uint32_t t351 = GM_LD(uint32_t, (((uint8_t *)t348) + (uintptr_t)t350 * 4));
                                                                                    uint32_t t352 = gm_l46;
                                                                                    uint8_t t353 = ((t351 == t352));
                                                                                    if (t353) {
                                                                                        void * t354 = (void *)((uint8_t *)&F.l47);
                                                                                        void * t355 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                                                        uint64_t t356 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                                                        uint64_t t357 = gm_l50;
                                                                                        if ((uintptr_t)t357 >= (uintptr_t)(t356)) gm_trap_index((uintptr_t)t357, t356, gm_srcismcavhg9rl5, 164, 63);
                                                                                        uint32_t t358 = GM_LD(uint32_t, (((uint8_t *)t355) + (uintptr_t)t357 * 4));
                                                                                        gm_b0_1 t359 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t354, t358);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll343;
                                                                                        }
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb52:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 164, 13);
                                                                            }
gm_lb51:;
                                                                        }
gm_lb50:;
                                                                        uint64_t t360 = gm_l49;
                                                                        uint64_t t361 = (uint64_t)((uint64_t)t360 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l49 = t361;
                                                                    }
                                                                }
                                                                goto gm_ls362;
gm_ll343:;
                                                                if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                if (gm_unw.kind == GM_BREAK) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb48; }
                                                                if (gm_unw.kind == GM_CONTINUE) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb50; }
                                                                }
                                                                goto gm_ll333;
gm_ls362:;
gm_lb48:;
                                                                void * t363 = (void *)((uint8_t *)&F.l6);
                                                                uint32_t t364 = gm_l11;
                                                                gm_tdvq40fmif5j0 t365;
                                                                GM_ST(uint32_t, ((uint8_t *)&t365 + 0), t364);
                                                                gm_l51 = t365;
                                                                void * t366 = (void *)((uint8_t *)&gm_l51);
                                                                uint64_t t367 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                                gm_b16_8 t368;
                                                                GM_ST(void *, (uint8_t *)&t368, (void *)(((uint8_t *)t366 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t368 + 8, (uintptr_t)(t367));
                                                                uint32_t t369 = gm_l11;
                                                                gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&F.l47));
                                                                gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&t370));
                                                                gm_b16_8 t372 = gm_f_clone_region_867ft3u_sso7d0d((void *)NULL, cx, NULL, t363, t368, t369, t371);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                gm_l52 = t372;
                                                                void * t373 = gm_l0;
                                                                void * t374 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                                                uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t375)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t375, gm_srcismcavhg9rl5, 166, 23);
                                                                uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t374) + (uintptr_t)((uint64_t)0ULL) * 4));
                                                                uint32_t t377 = gm_l46;
                                                                gm_b0_1 t378 = gm_f_decide_egniob2_sso7d0d((void *)NULL, cx, NULL, t373, t376, t377);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll333;
                                                                }
                                                                goto gm_lb46;
                                                            }
gm_lb47:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 162, 9);
                                                        }
gm_lb46:;
                                                    }
gm_lb45:;
                                                    uint64_t t379 = gm_l45;
                                                    uint64_t t380 = (uint64_t)((uint64_t)t379 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l45 = t380;
                                                }
                                            }
                                            goto gm_ls381;
gm_ll333:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb43; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb45; }
                                            }
                                            goto gm_ll94;
gm_ls381:;
gm_lb43:;
                                        }
                                        {
                                            gm_l7 = ((uint8_t)1);
                                            goto gm_lb11;
                                        }
                                    }
gm_lb12:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 114, 5);
                                }
                            }
gm_lb11:;
                        }
                    }
gm_lb10:;
                }
                {
                    uint64_t t382 = gm_l10;
                    uint64_t t383 = (uint64_t)((uint64_t)t382 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t383;
                }
            }
        }
        goto gm_ls384;
gm_ll94:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb10; }
        }
        goto gm_lad;
gm_ls384:;
gm_lb8:;
    }
    {
        uint8_t t385 = gm_l7;
        if (t385) {
            void * t386 = (void *)((uint8_t *)&F.l6);
            gm_b0_1 t387 = gm_f_join_copies_h5qldds_sso7d0d((void *)NULL, cx, NULL, t386);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t388 = gm_l7;
        F.ret = t388;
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
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_value_from_t5sivoa(void * a0, uint32_t a1, uint64_t a2, uint32_t a3, uint32_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_value_from_t5sivoa F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    uint64_t gm_l2; /* k */
    uint32_t gm_l3; /* v */
    uint32_t gm_l4; /* depth */
    void * gm_l5; /* i */
    uint8_t gm_l6; /* here */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* x */
    int64_t gm_l10; /* x */
    int64_t gm_l11; /* y */
    GM_STACK_CHECK(&F, 1074u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l12;
    gm_t913bb735pvt5 gm_l13;
    int64_t gm_l14;
    gm_t913bb735pvt5 gm_l15;
    gm_t913bb735pvt5 gm_l16;
    gm_t913bb735pvt5 gm_l17;
    uint32_t t13 = gm_l3;
    uint8_t t14 = ((t13 == ((uint32_t)4294967295ULL)));
    if (t14) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint32_t t15 = gm_l4;
        uint8_t t16 = (t15 > ((uint32_t)4ULL));
        gm_l12 = t16;
    }
    uint8_t t17 = gm_l12;
    if (t17) {
        gm_t913bb735pvt5 t18;
        memset(&t18, 0, sizeof t18);
        F.ret = t18;
        goto gm_fret;
    }
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 8));
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 8) + 8));
    uint32_t t22 = gm_l3;
    if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcismcavhg9rl5, 59, 11);
    void * t23 = (void *)(((uint8_t *)t20) + (uintptr_t)t22 * 40);
    gm_l5 = t23;
    void * t24 = gm_l5;
    gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t24));
    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&t25) + 0));
    uint8_t t27 = (uint8_t)((t26 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)1ULL));
    if (t27) {
        void * t29 = gm_l5;
        int64_t t30 = GM_LD(int64_t, (((uint8_t *)t29) + 32));
        gm_t913bb735pvt5 t31;
        GM_ST(uint8_t, (uint8_t *)&t31 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t31 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t31 + 12, 0);
        GM_ST(int64_t, ((uint8_t *)&t31), t30);
        ((uint8_t *)&t31)[8] = 1;
        F.ret = t31;
        goto gm_fret;
    }
    gm_l6 = ((uint8_t)0);
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, (((uint8_t *)t32) + 88));
    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 88) + 8));
    uint32_t t35 = gm_l1;
    if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcismcavhg9rl5, 62, 14);
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t33) + (uintptr_t)t35 * 88));
    gm_l7 = t36;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l8;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb1;
            }
            {
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t42 = gm_l8;
                {
                    {
                        uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t40) + (uintptr_t)t42 * 4));
                        gm_l9 = t43;
                        uint32_t t44 = gm_l9;
                        uint32_t t45 = gm_l3;
                        uint8_t t46 = ((t44 == t45));
                        if (t46) {
                            gm_l6 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 62, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l8;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t48;
        }
    }
gm_lb1:;
    uint8_t t49 = gm_l6;
    uint8_t t50 = (uint8_t)!t49;
    if (t50) {
        gm_t913bb735pvt5 t51;
        memset(&t51, 0, sizeof t51);
        F.ret = t51;
        goto gm_fret;
    }
    void * t52 = gm_l5;
    gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t52));
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&t53) + 0));
    uint8_t t55 = (uint8_t)((t54 == ((uint8_t)7ULL)));
    gm_t9qkh0rsooc8d t56;
    GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)7ULL));
    if (t55) {
        void * t57 = gm_l0;
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, (((uint8_t *)t58) + 48));
        uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 48) + 8));
        void * t61 = gm_l5;
        uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)t61) + 20));
        uint64_t t63 = gm_l2;
        if (!((uint64_t)(t63) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 64, 55);
        uint32_t t64 = (uint32_t)t63;
        uint32_t r65; bool o66 = __builtin_add_overflow(t62, t64, &r65);
        if (o66) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 64, 49);
        uint32_t t67 = r65;
        if ((uintptr_t)t67 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t67, t60, gm_srcismcavhg9rl5, 64, 42);
        uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)t59) + (uintptr_t)t67 * 4));
        gm_t913bb735pvt5 t69 = gm_f_const_of_nsm1q4e(t57, t68);
        F.ret = t69;
        goto gm_fret;
    }
    void * t70 = gm_l5;
    gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t70));
    gm_t9qkh0rsooc8d t72;
    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)35ULL));
    gm_t9qkh0rsooc8d t73;
    GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t74;
    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)12ULL));
    gm_t9qkh0rsooc8d t75;
    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)13ULL));
    gm_t9qkh0rsooc8d t76;
    GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t77;
    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)29ULL));
    gm_t9rbkbpjtolar t78;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 0), t72);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 1), t73);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 2), t74);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 3), t75);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 4), t76);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 5), t77);
    uint8_t t79 = 0;
    if (gm_eqskds3peaki(((uint8_t *)&t78) + 0, ((uint8_t *)&t71))) t79 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t78) + 1, ((uint8_t *)&t71))) t79 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t78) + 2, ((uint8_t *)&t71))) t79 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t78) + 3, ((uint8_t *)&t71))) t79 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t78) + 4, ((uint8_t *)&t71))) t79 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t78) + 5, ((uint8_t *)&t71))) t79 = 1;
    uint8_t t80 = (uint8_t)(!t79);
    if (t80) {
        gm_t913bb735pvt5 t81;
        memset(&t81, 0, sizeof t81);
        F.ret = t81;
        goto gm_fret;
    }
    void * t82 = gm_l0;
    uint32_t t83 = gm_l1;
    uint64_t t84 = gm_l2;
    void * t85 = gm_l5;
    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)t85) + 8));
    uint32_t t87 = gm_l4;
    uint32_t r88; bool o89 = __builtin_add_overflow(t87, ((uint32_t)1ULL), &r88);
    if (o89) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 66, 35);
    uint32_t t90 = r88;
    gm_t913bb735pvt5 t91 = gm_f_value_from_t5sivoa(t82, t83, t84, t86, t90);
    gm_l13 = t91;
    uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
    if (t92) {
        int64_t t93 = GM_LD(int64_t, ((uint8_t *)&gm_l13));
        gm_l10 = t93;
    } else {
        gm_t913bb735pvt5 t94;
        memset(&t94, 0, sizeof t94);
        F.ret = t94;
        goto gm_fret;
    }
    void * t95 = gm_l5;
    gm_t9qkh0rsooc8d t96 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t95));
    uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&t96) + 0));
    uint8_t t98 = (uint8_t)((t97 == ((uint8_t)29ULL)));
    gm_t9qkh0rsooc8d t99;
    GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)29ULL));
    if (t98) {
        void * t100 = gm_l5;
        gm_t9qkh0rsooc8d t101 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t100) + 1));
        int64_t t102 = gm_l10;
        int64_t t103 = gm_f_eval_ext_olnjpha(t101, t102);
        gm_t913bb735pvt5 t104;
        GM_ST(uint8_t, (uint8_t *)&t104 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t104 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t104 + 12, 0);
        GM_ST(int64_t, ((uint8_t *)&t104), t103);
        ((uint8_t *)&t104)[8] = 1;
        F.ret = t104;
        goto gm_fret;
    }
    void * t105 = gm_l5;
    uint32_t t106 = GM_LD(uint32_t, (((uint8_t *)t105) + 12));
    uint8_t t107 = ((t106 == ((uint32_t)4294967295ULL)));
    if (t107) {
        void * t108 = gm_l5;
        int64_t t109 = GM_LD(int64_t, (((uint8_t *)t108) + 32));
        gm_l11 = t109;
    } else {
        void * t110 = gm_l0;
        uint32_t t111 = gm_l1;
        uint64_t t112 = gm_l2;
        void * t113 = gm_l5;
        uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)t113) + 12));
        uint32_t t115 = gm_l4;
        uint32_t r116; bool o117 = __builtin_add_overflow(t115, ((uint32_t)1ULL), &r116);
        if (o117) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 68, 64);
        uint32_t t118 = r116;
        gm_t913bb735pvt5 t119 = gm_f_value_from_t5sivoa(t110, t111, t112, t114, t118);
        gm_l15 = t119;
        uint8_t t120 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
        if (t120) {
            int64_t t121 = GM_LD(int64_t, ((uint8_t *)&gm_l15));
            gm_l14 = t121;
        } else {
            gm_t913bb735pvt5 t122;
            memset(&t122, 0, sizeof t122);
            F.ret = t122;
            goto gm_fret;
        }
        int64_t t123 = gm_l14;
        gm_l11 = t123;
    }
    void * t124 = gm_l5;
    {
        {
            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)t124) + 0));
            uint8_t t126 = (uint8_t)(t125 == ((uint8_t)35ULL));
            if (!t126) {
                goto gm_lb7;
            }
            void * t127 = gm_l5;
            gm_t9qkh0rsooc8d t128 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t127) + 3));
            int64_t t129 = gm_l10;
            int64_t t130 = gm_l11;
            uint8_t t131 = gm_f_eval_cc_1rr6gpt(t128, t129, t130);
            if (t131) {
                gm_t913bb735pvt5 t132;
                GM_ST(uint8_t, (uint8_t *)&t132 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t132 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t132 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t132), ((int64_t)1LL));
                ((uint8_t *)&t132)[8] = 1;
                gm_l17 = t132;
            } else {
                gm_t913bb735pvt5 t133;
                GM_ST(uint8_t, (uint8_t *)&t133 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t133 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t133 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t133), ((int64_t)0LL));
                ((uint8_t *)&t133)[8] = 1;
                gm_l17 = t133;
            }
            gm_t913bb735pvt5 t134 = gm_l17;
            gm_l16 = t134;
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)t124) + 0));
            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)14ULL));
            if (!t136) {
                goto gm_lb8;
            }
            int64_t t137 = gm_l10;
            int64_t t138 = gm_l11;
            int64_t t139 = (int64_t)(t137 ^ t138);
            gm_t913bb735pvt5 t140;
            GM_ST(uint8_t, (uint8_t *)&t140 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t140 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t140 + 12, 0);
            GM_ST(int64_t, ((uint8_t *)&t140), t139);
            ((uint8_t *)&t140)[8] = 1;
            gm_l16 = t140;
            goto gm_lb6;
        }
gm_lb8:;
        {
            uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)t124) + 0));
            uint8_t t142 = (uint8_t)(t141 == ((uint8_t)12ULL));
            if (!t142) {
                goto gm_lb9;
            }
            int64_t t143 = gm_l10;
            int64_t t144 = gm_l11;
            int64_t t145 = (int64_t)(t143 & t144);
            gm_t913bb735pvt5 t146;
            GM_ST(uint8_t, (uint8_t *)&t146 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t146 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t146 + 12, 0);
            GM_ST(int64_t, ((uint8_t *)&t146), t145);
            ((uint8_t *)&t146)[8] = 1;
            gm_l16 = t146;
            goto gm_lb6;
        }
gm_lb9:;
        {
            uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)t124) + 0));
            uint8_t t148 = (uint8_t)(t147 == ((uint8_t)13ULL));
            if (!t148) {
                goto gm_lb10;
            }
            int64_t t149 = gm_l10;
            int64_t t150 = gm_l11;
            int64_t t151 = (int64_t)(t149 | t150);
            gm_t913bb735pvt5 t152;
            GM_ST(uint8_t, (uint8_t *)&t152 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t152 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t152 + 12, 0);
            GM_ST(int64_t, ((uint8_t *)&t152), t151);
            ((uint8_t *)&t152)[8] = 1;
            gm_l16 = t152;
            goto gm_lb6;
        }
gm_lb10:;
        {
            int64_t t153 = gm_l10;
            int64_t t154 = gm_l11;
            int64_t t155 = (int64_t)((uint64_t)t153 + (uint64_t)t154);
            gm_t913bb735pvt5 t156;
            GM_ST(uint8_t, (uint8_t *)&t156 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t156 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t156 + 12, 0);
            GM_ST(int64_t, ((uint8_t *)&t156), t155);
            ((uint8_t *)&t156)[8] = 1;
            gm_l16 = t156;
            goto gm_lb6;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 69, 5);
    }
gm_lb6:;
    gm_t913bb735pvt5 t157 = gm_l16;
    F.ret = t157;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_way_from_f1vqm5f(void * a0, void * a1, uint32_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_way_from_f1vqm5f F;
    void * gm_l0; /* f */
    void * gm_l1; /* dom */
    uint32_t gm_l2; /* b */
    uint64_t gm_l3; /* k */
    void * gm_l4; /* t */
    uint32_t gm_l5; /* p */
    gm_tcc1rq4n1avb2 gm_l6; /* <tmp> */
    gm_ts570389m931o gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* s */
    int64_t gm_l11; /* x */
    int64_t gm_l12; /* y */
    GM_STACK_CHECK(&F, 1218u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l13;
    gm_tf5srh4mp4b3i gm_l14;
    gm_t913bb735pvt5 gm_l15;
    gm_t9805qtonbsag gm_l16;
    gm_t9805qtonbsag gm_l17;
    int64_t gm_l18;
    gm_t913bb735pvt5 gm_l19;
    gm_t9805qtonbsag gm_l20;
    gm_t9805qtonbsag gm_l21;
    void * t21 = gm_l0;
    uint32_t t22 = gm_l2;
    void * t23 = gm_f_terminator_vfgmu2g(t21, t22);
    gm_l4 = t23;
    {
        {
            void * t24 = gm_l4;
            gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t24));
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&t25) + 0));
            uint8_t t27 = (uint8_t)((t26 == ((uint8_t)73ULL)));
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, (((uint8_t *)t28) + 8));
            uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
            void * t31 = gm_l4;
            uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t31) + 8));
            if ((uintptr_t)t32 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t32, t30, gm_srcismcavhg9rl5, 81, 24);
            gm_t9qkh0rsooc8d t33 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t29) + (uintptr_t)t32 * 40));
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&t33) + 0));
            uint8_t t35 = (uint8_t)((t34 == ((uint8_t)7ULL)));
            if (!t35) {
                goto gm_lb2;
            }
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 48));
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 48) + 8));
            void * t39 = gm_l0;
            void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
            uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
            void * t42 = gm_l4;
            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t42) + 8));
            if ((uintptr_t)t43 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t43, t41, gm_srcismcavhg9rl5, 81, 57);
            uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t43 * 40) + 20));
            uint64_t t45 = gm_l3;
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)73ULL));
            gm_t9qkh0rsooc8d t47;
            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
            if (!((uint64_t)(t45) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 81, 72);
            uint32_t t48 = (uint32_t)t45;
            uint32_t r49; bool o50 = __builtin_add_overflow(t44, t48, &r49);
            if (o50) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 81, 57);
            uint32_t t51 = r49;
            if ((uintptr_t)t51 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t51, t38, gm_srcismcavhg9rl5, 81, 50);
            uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t37) + (uintptr_t)t51 * 4));
            void * t53 = gm_l4;
            uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t53) + 8));
            uint8_t t55 = ((t52 == t54));
            if (!t55) {
                goto gm_lb2;
            }
            void * t56 = gm_l0;
            void * t57 = GM_LD(void *, (((uint8_t *)t56) + 88));
            uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 88) + 8));
            uint32_t t59 = gm_l2;
            if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcismcavhg9rl5, 83, 14);
            void * t60 = GM_LD(void *, ((((uint8_t *)t57) + (uintptr_t)t59 * 88) + 40));
            uint64_t t61 = GM_LD(uint64_t, (((((uint8_t *)t57) + (uintptr_t)t59 * 88) + 40) + 8));
            uint64_t t62 = gm_l3;
            if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srcismcavhg9rl5, 83, 14);
            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
            gm_l5 = t63;
            void * t64 = gm_l4;
            uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t64) + 20));
            void * t66 = gm_l4;
            uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)t66) + 24));
            gm_tcc1rq4n1avb2 t68;
            GM_ST(uint32_t, ((uint8_t *)&t68 + 0), t65);
            GM_ST(uint32_t, ((uint8_t *)&t68 + 4), t67);
            gm_l6 = t68;
            uint32_t t69 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
            uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
            gm_ts570389m931o t71;
            GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t69);
            GM_ST(uint32_t, ((uint8_t *)&t71 + 4), t70);
            gm_l7 = t71;
            void * t72 = (void *)((uint8_t *)&gm_l7);
            uint64_t t73 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t74;
            GM_ST(void *, (uint8_t *)&t74, (void *)(((uint8_t *)t72 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(t73));
            gm_l8 = t74;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t75 = gm_l9;
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t77 = (t75 < t76);
                    if (!t77) {
                        goto gm_lb3;
                    }
                    {
                        void * t78 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t80 = gm_l9;
                        {
                            {
                                uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)t78) + (uintptr_t)t80 * 4));
                                gm_l10 = t81;
                                {
                                    {
                                        void * t82 = gm_l0;
                                        void * t83 = GM_LD(void *, (((uint8_t *)t82) + 88));
                                        uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)t82) + 88) + 8));
                                        uint32_t t85 = gm_l10;
                                        if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srcismcavhg9rl5, 84, 34);
                                        uint64_t t86 = GM_LD(uint64_t, (((((uint8_t *)t83) + (uintptr_t)t85 * 88) + 40) + 8));
                                        uint8_t t87 = ((t86 == ((uint64_t)1ULL)));
                                        if (!t87) {
                                            goto gm_lb9;
                                        }
                                        void * t88 = gm_l1;
                                        void * t89 = GM_LD(void *, (((uint8_t *)t88) + 40));
                                        uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 40) + 8));
                                        uint32_t t91 = gm_l5;
                                        if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_srcismcavhg9rl5, 84, 65);
                                        uint32_t t92 = GM_LD(uint32_t, (((uint8_t *)t89) + (uintptr_t)t91 * 4));
                                        uint8_t t93 = (!(t92 == ((uint32_t)4294967295ULL)));
                                        if (!t93) {
                                            goto gm_lb9;
                                        }
                                        void * t94 = gm_l1;
                                        uint32_t t95 = gm_l10;
                                        uint32_t t96 = gm_l5;
                                        uint8_t t97 = gm_f_dominates_c1fcs99(t94, t95, t96);
                                        if (!t97) {
                                            goto gm_lb9;
                                        }
                                        void * t98 = gm_l0;
                                        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 88));
                                        uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t98) + 88) + 8));
                                        uint32_t t101 = gm_l2;
                                        if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srcismcavhg9rl5, 84, 116);
                                        gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)t99) + (uintptr_t)t101 * 88));
                                        gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&t102));
                                        void * t104 = gm_l4;
                                        uint32_t t105 = GM_LD(uint32_t, (((uint8_t *)t104) + 8));
                                        gm_tf5srh4mp4b3i t106 = gm_f_index_of_41b084m(t103, t105);
                                        gm_l14 = t106;
                                        {
                                            {
                                                uint8_t t107 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                                                if (t107) {
                                                    goto gm_lb11;
                                                }
                                                gm_l13 = ((uint8_t)0);
                                                goto gm_lb10;
                                            }
gm_lb11:;
                                            {
                                                gm_l13 = ((uint8_t)1);
                                                goto gm_lb10;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 84, 116);
                                        }
gm_lb10:;
                                        uint8_t t108 = gm_l13;
                                        if (!t108) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t109 = gm_l10;
                                        gm_t9805qtonbsag t110;
                                        GM_ST(uint8_t, (uint8_t *)&t110 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t110 + 6, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t110), t109);
                                        ((uint8_t *)&t110)[4] = 1;
                                        F.ret = t110;
                                        goto gm_fret;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 84, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t111 = gm_l9;
                    uint64_t t112 = (uint64_t)((uint64_t)t111 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t112;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t113 = gm_l0;
    uint32_t t114 = gm_l2;
    uint64_t t115 = gm_l3;
    void * t116 = gm_l4;
    uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)t116) + 8));
    gm_t913bb735pvt5 t118 = gm_f_value_from_t5sivoa(t113, t114, t115, t117, ((uint32_t)0ULL));
    gm_l15 = t118;
    uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
    if (t119) {
        int64_t t120 = GM_LD(int64_t, ((uint8_t *)&gm_l15));
        gm_l11 = t120;
    } else {
        gm_t9805qtonbsag t121;
        memset(&t121, 0, sizeof t121);
        F.ret = t121;
        goto gm_fret;
    }
    void * t122 = gm_l4;
    {
        {
            uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)t122) + 0));
            uint8_t t124 = (uint8_t)(t123 == ((uint8_t)73ULL));
            if (!t124) {
                goto gm_lb14;
            }
            int64_t t125 = gm_l11;
            uint8_t t126 = (!(t125 == ((int64_t)0LL)));
            if (t126) {
                void * t127 = gm_l4;
                uint32_t t128 = GM_LD(uint32_t, (((uint8_t *)t127) + 20));
                gm_t9805qtonbsag t129;
                GM_ST(uint8_t, (uint8_t *)&t129 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t129 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t129), t128);
                ((uint8_t *)&t129)[4] = 1;
                gm_l17 = t129;
            } else {
                void * t130 = gm_l4;
                uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)t130) + 24));
                gm_t9805qtonbsag t132;
                GM_ST(uint8_t, (uint8_t *)&t132 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t132 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t132), t131);
                ((uint8_t *)&t132)[4] = 1;
                gm_l17 = t132;
            }
            gm_t9805qtonbsag t133 = gm_l17;
            gm_l16 = t133;
            goto gm_lb13;
        }
gm_lb14:;
        {
            uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t122) + 0));
            uint8_t t135 = (uint8_t)(t134 == ((uint8_t)74ULL));
            if (!t135) {
                goto gm_lb15;
            }
            void * t136 = gm_l4;
            uint32_t t137 = GM_LD(uint32_t, (((uint8_t *)t136) + 12));
            uint8_t t138 = ((t137 == ((uint32_t)4294967295ULL)));
            if (t138) {
                void * t139 = gm_l4;
                int64_t t140 = GM_LD(int64_t, (((uint8_t *)t139) + 32));
                gm_l12 = t140;
            } else {
                void * t141 = gm_l0;
                uint32_t t142 = gm_l2;
                uint64_t t143 = gm_l3;
                void * t144 = gm_l4;
                uint32_t t145 = GM_LD(uint32_t, (((uint8_t *)t144) + 12));
                gm_t913bb735pvt5 t146 = gm_f_value_from_t5sivoa(t141, t142, t143, t145, ((uint32_t)0ULL));
                gm_l19 = t146;
                uint8_t t147 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                if (t147) {
                    int64_t t148 = GM_LD(int64_t, ((uint8_t *)&gm_l19));
                    gm_l18 = t148;
                } else {
                    gm_t9805qtonbsag t149;
                    memset(&t149, 0, sizeof t149);
                    F.ret = t149;
                    goto gm_fret;
                }
                int64_t t150 = gm_l18;
                gm_l12 = t150;
            }
            void * t151 = gm_l4;
            gm_t9qkh0rsooc8d t152 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t151) + 3));
            int64_t t153 = gm_l11;
            int64_t t154 = gm_l12;
            uint8_t t155 = gm_f_eval_cc_1rr6gpt(t152, t153, t154);
            if (t155) {
                void * t156 = gm_l4;
                uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t156) + 20));
                gm_t9805qtonbsag t158;
                GM_ST(uint8_t, (uint8_t *)&t158 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t158 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t158), t157);
                ((uint8_t *)&t158)[4] = 1;
                gm_l20 = t158;
            } else {
                void * t159 = gm_l4;
                uint32_t t160 = GM_LD(uint32_t, (((uint8_t *)t159) + 24));
                gm_t9805qtonbsag t161;
                GM_ST(uint8_t, (uint8_t *)&t161 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t161 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t161), t160);
                ((uint8_t *)&t161)[4] = 1;
                gm_l20 = t161;
            }
            gm_t9805qtonbsag t162 = gm_l20;
            gm_l16 = t162;
            goto gm_lb13;
        }
gm_lb15:;
        {
            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)t122) + 0));
            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)77ULL));
            if (!t164) {
                goto gm_lb16;
            }
            {
                {
                    int64_t t165 = gm_l11;
                    uint8_t t166 = (t165 >= ((int64_t)0LL));
                    if (!t166) {
                        goto gm_lb18;
                    }
                    int64_t t167 = gm_l11;
                    void * t168 = gm_l4;
                    uint32_t t169 = GM_LD(uint32_t, (((uint8_t *)t168) + 24));
                    int64_t t170 = (int64_t)t169;
                    uint8_t t171 = (t167 < t170);
                    if (!t171) {
                        goto gm_lb18;
                    }
                    void * t172 = gm_l0;
                    void * t173 = GM_LD(void *, (((uint8_t *)t172) + 48));
                    uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 48) + 8));
                    void * t175 = gm_l4;
                    uint32_t t176 = GM_LD(uint32_t, (((uint8_t *)t175) + 20));
                    int64_t t177 = gm_l11;
                    if (!((int64_t)(t177) >= 0 && (int64_t)(t177) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srcismcavhg9rl5, 93, 63);
                    uint32_t t178 = (uint32_t)t177;
                    uint32_t r179; bool o180 = __builtin_add_overflow(t176, t178, &r179);
                    if (o180) gm_trap("integer overflow in `+`", gm_srcismcavhg9rl5, 93, 57);
                    uint32_t t181 = r179;
                    if ((uintptr_t)t181 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t181, t174, gm_srcismcavhg9rl5, 93, 50);
                    uint32_t t182 = GM_LD(uint32_t, (((uint8_t *)t173) + (uintptr_t)t181 * 4));
                    gm_t9805qtonbsag t183;
                    GM_ST(uint8_t, (uint8_t *)&t183 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t183 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t183), t182);
                    ((uint8_t *)&t183)[4] = 1;
                    gm_l21 = t183;
                    goto gm_lb17;
                }
gm_lb18:;
                void * t184 = gm_l4;
                uint32_t t185 = GM_LD(uint32_t, (((uint8_t *)t184) + 16));
                gm_t9805qtonbsag t186;
                GM_ST(uint8_t, (uint8_t *)&t186 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t186 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t186), t185);
                ((uint8_t *)&t186)[4] = 1;
                gm_l21 = t186;
            }
gm_lb17:;
            gm_t9805qtonbsag t187 = gm_l21;
            gm_l16 = t187;
            goto gm_lb13;
        }
gm_lb16:;
        {
            gm_t9805qtonbsag t188;
            memset(&t188, 0, sizeof t188);
            gm_l16 = t188;
            goto gm_lb13;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_srcismcavhg9rl5, 87, 5);
    }
gm_lb13:;
    gm_t9805qtonbsag t189 = gm_l16;
    F.ret = t189;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
