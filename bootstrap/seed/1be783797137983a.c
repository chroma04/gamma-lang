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
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
typedef struct gm_cssufuop7ld70p { gm_cs6mnftt383dnt f0; } gm_cssufuop7ld70p;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_cssufuop7ld70p) == 16 && _Alignof(gm_cssufuop7ld70p) == 8 && offsetof(gm_cssufuop7ld70p, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
struct gm_fr_allocator_2ivv0j1 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_clear_1tf0nio {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_current_o6n418e {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_div_limb_4qvm6h9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_div_rem_dg65a5k {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_tl7hpf5nlilqq l3; /* d */
    gm_trqfvmjtt4sij l4; /* q */
    gm_b0_1 ret;
};
struct gm_fr_divisor_71igmiv {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_trqfvmjtt4sij l5; /* c */
    gm_tl7hpf5nlilqq ret;
};
struct gm_fr_divrem_mag_j637r0g {
    gm_frame h;
    uint32_t l17; /* s */
    gm_b0_1 ret;
};
struct gm_fr_empty_req518t {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
    gm_trqfvmjtt4sij w0;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_exchange_poamn09 {
    gm_frame h;
    gm_tbci5ospk5nnn l2; /* t */
    gm_b0_1 ret;
};
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_gcd_6st9rec {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn l2; /* x */
    gm_tbci5ospk5nnn l3; /* y */
    gm_b0_1 ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_new_in_kpkgdpu {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rem_rh2pjkj {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_tl7hpf5nlilqq l2; /* d */
    gm_trqfvmjtt4sij l3; /* q */
    gm_b0_1 ret;
};
struct gm_fr_replace_kn0tjf9 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b0_1 ret;
};
struct gm_fr_reserve_nfvqel3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_trapping_6oah7tu {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_truncate_ab8ltaf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_up_74o3d23 {
    gm_frame h;
    uint64_t ret;
};
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_2ivv0j1(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_1tf0nio(void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_o6n418e(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) uint64_t gm_f_div_limb_4qvm6h9(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_divisor_71igmiv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_divisor_71igmiv_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_divisor_71igmiv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_divisor_71igmiv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_empty_req518t(void *gm_out, gm_cs6mnftt383dnt a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) void gm_f_exchange_poamn09(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_gcd_6st9rec(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_gcd_6st9rec_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sj8os3n(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_new_in_kpkgdpu(void *gm_out, gm_cs6mnftt383dnt a0);
__attribute__((aligned(4))) gm_tbci5ospk5nnn gm_f_new_in_kpkgdpu_c(gm_cs6mnftt383dnt a0);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_rem_rh2pjkj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_rem_rh2pjkj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_replace_kn0tjf9(void * a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0);
inline __attribute__((aligned(4))) void gm_f_truncate_ab8ltaf(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint64_t gm_f_up_74o3d23(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
extern void *const gm_hd3vv13rje3f[];
extern const uint8_t gm_spp8lu72pum02[26];
extern const char gm_src8rkcvgj0m67m[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_2ivv0j1(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_allocator_2ivv0j1 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t3mf58gv9kf3n t3 = GM_LD(gm_t3mf58gv9kf3n, (((uint8_t *)t2) + 24));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_clear_1tf0nio(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_1tf0nio F;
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
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_o6n418e(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0) {
    struct gm_fr_current_o6n418e F;
    gm_t2cmv53p8kr8d gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3mf58gv9kf3n t2 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)&gm_l0));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_bmj0um5 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_f_deinit_v2ik7pl(t3);
    void * t4 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t4), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_v2ik7pl F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 24) + 8));
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 16));
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 24));
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = t11;
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_84b0b46();
    GM_ST(gm_b16_8, ((uint8_t *)t20), t21);
    void * t22 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t22) + 16), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_empty_req518t(void *gm_out, gm_cs6mnftt383dnt a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_req518t F;
    gm_t3mf58gv9kf3n gm_l0; /* a */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_t3mf58gv9kf3n, a0);
    gm_trqfvmjtt4sij gm_l1;
    {
        gm_t3mf58gv9kf3n t3 = gm_l0;
        gm_t2cmv53p8kr8d t4 = GM_CONV(gm_t2cmv53p8kr8d, gm_f_trapping_6oah7tu(GM_CONV(gm_cs6mnftt383dnt, t3)));
        gm_t2cmv53p8kr8d t5 = t4;
        gm_node wn6 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3vv13rje3f, .env = (void *)&t5, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_f_list_kl0t9m0_sj8os3n((void *)&gm_l1, (void *)NULL, (&wn6), NULL);
    }
gm_lb1:;
    F.w0 = gm_l1;
we7:;
    gm_l1 = F.w0;
    memmove(gm_out, ((uint8_t *)&gm_l1), 40);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) void gm_f_exchange_poamn09(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_exchange_poamn09 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        memmove(((uint8_t *)&F.l2), ((uint8_t *)t2), 48);
    }
    {
        void * t3 = gm_l0;
        void * t4 = gm_l1;
        memmove(((uint8_t *)t3), ((uint8_t *)t4), 48);
    }
    {
        void * t5 = gm_l1;
        memmove(((uint8_t *)t5), ((uint8_t *)&F.l2), 48);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_s3ehn79((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sj8os3n(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_o6n418e(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_new_in_kpkgdpu(void *gm_out, gm_cs6mnftt383dnt a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_new_in_kpkgdpu F;
    gm_t3mf58gv9kf3n gm_l0; /* a */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_t3mf58gv9kf3n, a0);
    gm_t3mf58gv9kf3n t2 = gm_l0;
    gm_trqfvmjtt4sij t3;
    gm_f_empty_req518t((void *)&t3, GM_CONV(gm_cs6mnftt383dnt, t2));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_replace_kn0tjf9(void * a0, const void * a1, uint8_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_replace_kn0tjf9 F;
    void * gm_l0; /* z */
    uint8_t gm_l2; /* negative */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_f_deinit_v2ik7pl(t3);
    void * t4 = gm_l0;
    memmove((((uint8_t *)t4) + 8), ((uint8_t *)&F.l1), 40);
    void * t5 = gm_l0;
    uint8_t t6 = gm_l2;
    GM_ST(uint8_t, ((uint8_t *)t5), t6);
    void * t7 = gm_l0;
    gm_f_norm_2c73j8u(t7);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_nfvqel3 F;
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
    gm_b16_8 t15 = gm_f_empty_slice_84b0b46();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_nfvqel3 F;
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
    gm_b16_8 t15 = gm_f_empty_slice_84b0b46();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_s3ehn79((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_nfvqel3 F;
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
    gm_b16_8 t15 = gm_f_empty_slice_84b0b46();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_nfvqel3 F;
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
    gm_b16_8 t15 = gm_f_empty_slice_84b0b46();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trapping_6oah7tu F;
    gm_t3mf58gv9kf3n gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_t3mf58gv9kf3n, a0);
    gm_t3mf58gv9kf3n t2 = gm_l0;
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
gm_fprop:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_truncate_ab8ltaf(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_ab8ltaf F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
inline __attribute__((aligned(4))) uint64_t gm_f_div_limb_4qvm6h9(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_div_limb_4qvm6h9 F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* d */
    unsigned __int128 gm_l2; /* rem */
    gm_b16_8 gm_l3; /* l */
    uint64_t gm_l4; /* i */
    unsigned __int128 gm_l5; /* cur */
    GM_STACK_CHECK_SHALLOW(&F, 417u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    void * t5 = gm_l0;
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t5) + 8));
    gm_l3 = t6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l4 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l4;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 216, 9);
                uint64_t t14 = r11;
                gm_l4 = t14;
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_src8rkcvgj0m67m, 217, 17);
                unsigned __int128 r17 = (unsigned __int128)((unsigned __int128)t15 << (int)n16);
                bool o18 = (unsigned __int128)(r17 >> (int)n16) != t15;
                if (o18) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 217, 17);
                unsigned __int128 t19 = r17;
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t22 = gm_l4;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_src8rkcvgj0m67m, 217, 35);
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t20) + (uintptr_t)t22 * 8));
                unsigned __int128 t24 = (unsigned __int128)t23;
                unsigned __int128 t25 = (unsigned __int128)(t19 | t24);
                gm_l5 = t25;
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t28 = gm_l4;
                if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_src8rkcvgj0m67m, 218, 9);
                unsigned __int128 t29 = gm_l5;
                uint64_t t30 = gm_l1;
                unsigned __int128 t31 = (unsigned __int128)t30;
                if (t31 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 218, 17);
                unsigned __int128 t32 = (unsigned __int128)(t29 / t31);
                uint64_t t33 = (uint64_t)t32;
                GM_ST(uint64_t, (((uint8_t *)t26) + (uintptr_t)t28 * 8), t33);
                unsigned __int128 t34 = gm_l5;
                uint64_t t35 = gm_l1;
                unsigned __int128 t36 = (unsigned __int128)t35;
                if (t36 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 219, 15);
                unsigned __int128 t37 = (unsigned __int128)(t34 % t36);
                gm_l2 = t37;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t38 = gm_l0;
    gm_f_norm_2c73j8u(t38);
    unsigned __int128 t39 = gm_l2;
    uint64_t t40 = (uint64_t)t39;
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_div_rem_dg65a5k F;
    void * gm_l0; /* z */
    void * gm_l2; /* r */
    uint8_t gm_l5; /* negative */
    GM_STACK_CHECK(&F, 303u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
        if (t5) {
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_spp8lu72pum02));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(25));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8), gm_src8rkcvgj0m67m, 107, 27);
        }
        {
            void * t7 = gm_l0;
            void * t8 = gm_l2;
            gm_tl7hpf5nlilqq t9;
            gm_f_divisor_71igmiv((void *)&t9, (void *)NULL, cx, NULL, t7, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)), t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t9;
        }
        {
            void * t10 = gm_l0;
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            gm_t3mf58gv9kf3n t12 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t11));
            gm_trqfvmjtt4sij t13;
            gm_f_empty_req518t((void *)&t13, GM_CONV(gm_cs6mnftt383dnt, t12));
            F.l4 = t13;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t18 = gm_f_divrem_mag_j637r0g((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_ld3_2;
        }
        void * t19 = gm_l0;
        uint8_t t20 = GM_LD(uint8_t, ((uint8_t *)t19));
        gm_l5 = t20;
        {
            void * t21 = gm_l2;
            void * t22 = gm_l0;
            uint8_t t23 = gm_l5;
            gm_f_replace_kn0tjf9(t21, &(*(gm_trqfvmjtt4sij *)(((uint8_t *)t22) + 8)), t23);
        }
        {
            void * t24 = gm_l0;
            memmove((((uint8_t *)t24) + 8), ((uint8_t *)&F.l4), 40);
        }
        void * t25 = gm_l0;
        uint8_t t26 = gm_l5;
        uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)a1));
        uint8_t t28 = (!(t26 == t27));
        GM_ST(uint8_t, ((uint8_t *)t25), t28);
        void * t29 = gm_l0;
        gm_f_norm_2c73j8u(t29);
    }
    {
        void * t31 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t31);
    }
    goto gm_ls32;
gm_ld3_2:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t34 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_v2ik7pl(t34);
        gm_unw = gm_saved;
    }
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t36 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t36);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls32:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_div_rem_dg65a5k F;
    void * gm_l0; /* z */
    void * gm_l2; /* r */
    uint8_t gm_l5; /* negative */
    GM_STACK_CHECK(&F, 303u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
        if (t5) {
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_spp8lu72pum02));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(25));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8), gm_src8rkcvgj0m67m, 107, 27);
        }
        {
            void * t7 = gm_l0;
            void * t8 = gm_l2;
            gm_tl7hpf5nlilqq t9;
            gm_f_divisor_71igmiv_s3ehn79((void *)&t9, (void *)NULL, cx, NULL, t7, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)), t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t9;
        }
        {
            void * t10 = gm_l0;
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            gm_t3mf58gv9kf3n t12 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t11));
            gm_trqfvmjtt4sij t13;
            gm_f_empty_req518t((void *)&t13, GM_CONV(gm_cs6mnftt383dnt, t12));
            F.l4 = t13;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t18 = gm_f_divrem_mag_j637r0g_s3ehn79((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_ld3_2;
        }
        void * t19 = gm_l0;
        uint8_t t20 = GM_LD(uint8_t, ((uint8_t *)t19));
        gm_l5 = t20;
        {
            void * t21 = gm_l2;
            void * t22 = gm_l0;
            uint8_t t23 = gm_l5;
            gm_f_replace_kn0tjf9(t21, &(*(gm_trqfvmjtt4sij *)(((uint8_t *)t22) + 8)), t23);
        }
        {
            void * t24 = gm_l0;
            memmove((((uint8_t *)t24) + 8), ((uint8_t *)&F.l4), 40);
        }
        void * t25 = gm_l0;
        uint8_t t26 = gm_l5;
        uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)a1));
        uint8_t t28 = (!(t26 == t27));
        GM_ST(uint8_t, ((uint8_t *)t25), t28);
        void * t29 = gm_l0;
        gm_f_norm_2c73j8u(t29);
    }
    {
        void * t31 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t31);
    }
    goto gm_ls32;
gm_ld3_2:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t34 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_v2ik7pl(t34);
        gm_unw = gm_saved;
    }
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t36 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t36);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls32:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_div_rem_dg65a5k F;
    void * gm_l0; /* z */
    void * gm_l2; /* r */
    uint8_t gm_l5; /* negative */
    GM_STACK_CHECK(&F, 303u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
        if (t5) {
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_spp8lu72pum02));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(25));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8), gm_src8rkcvgj0m67m, 107, 27);
        }
        {
            void * t7 = gm_l0;
            void * t8 = gm_l2;
            gm_tl7hpf5nlilqq t9;
            gm_f_divisor_71igmiv_s8bq5vr((void *)&t9, (void *)NULL, cx, NULL, t7, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)), t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t9;
        }
        {
            void * t10 = gm_l0;
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            gm_t3mf58gv9kf3n t12 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t11));
            gm_trqfvmjtt4sij t13;
            gm_f_empty_req518t((void *)&t13, GM_CONV(gm_cs6mnftt383dnt, t12));
            F.l4 = t13;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t18 = gm_f_divrem_mag_j637r0g_s8bq5vr((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_ld3_2;
        }
        void * t19 = gm_l0;
        uint8_t t20 = GM_LD(uint8_t, ((uint8_t *)t19));
        gm_l5 = t20;
        {
            void * t21 = gm_l2;
            void * t22 = gm_l0;
            uint8_t t23 = gm_l5;
            gm_f_replace_kn0tjf9(t21, &(*(gm_trqfvmjtt4sij *)(((uint8_t *)t22) + 8)), t23);
        }
        {
            void * t24 = gm_l0;
            memmove((((uint8_t *)t24) + 8), ((uint8_t *)&F.l4), 40);
        }
        void * t25 = gm_l0;
        uint8_t t26 = gm_l5;
        uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)a1));
        uint8_t t28 = (!(t26 == t27));
        GM_ST(uint8_t, ((uint8_t *)t25), t28);
        void * t29 = gm_l0;
        gm_f_norm_2c73j8u(t29);
    }
    {
        void * t31 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t31);
    }
    goto gm_ls32;
gm_ld3_2:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t34 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_v2ik7pl(t34);
        gm_unw = gm_saved;
    }
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t36 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t36);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls32:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_div_rem_dg65a5k F;
    void * gm_l0; /* z */
    void * gm_l2; /* r */
    uint8_t gm_l5; /* negative */
    GM_STACK_CHECK(&F, 303u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
        if (t5) {
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_spp8lu72pum02));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(25));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8), gm_src8rkcvgj0m67m, 107, 27);
        }
        {
            void * t7 = gm_l0;
            void * t8 = gm_l2;
            gm_tl7hpf5nlilqq t9;
            gm_f_divisor_71igmiv_sso7d0d((void *)&t9, (void *)NULL, cx, NULL, t7, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)), t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t9;
        }
        {
            void * t10 = gm_l0;
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            gm_t3mf58gv9kf3n t12 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t11));
            gm_trqfvmjtt4sij t13;
            gm_f_empty_req518t((void *)&t13, GM_CONV(gm_cs6mnftt383dnt, t12));
            F.l4 = t13;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t18 = gm_f_divrem_mag_j637r0g_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_ld3_2;
        }
        void * t19 = gm_l0;
        uint8_t t20 = GM_LD(uint8_t, ((uint8_t *)t19));
        gm_l5 = t20;
        {
            void * t21 = gm_l2;
            void * t22 = gm_l0;
            uint8_t t23 = gm_l5;
            gm_f_replace_kn0tjf9(t21, &(*(gm_trqfvmjtt4sij *)(((uint8_t *)t22) + 8)), t23);
        }
        {
            void * t24 = gm_l0;
            memmove((((uint8_t *)t24) + 8), ((uint8_t *)&F.l4), 40);
        }
        void * t25 = gm_l0;
        uint8_t t26 = gm_l5;
        uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)a1));
        uint8_t t28 = (!(t26 == t27));
        GM_ST(uint8_t, ((uint8_t *)t25), t28);
        void * t29 = gm_l0;
        gm_f_norm_2c73j8u(t29);
    }
    {
        void * t31 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t31);
    }
    goto gm_ls32;
gm_ld3_2:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t34 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_v2ik7pl(t34);
        gm_unw = gm_saved;
    }
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t36 = (void *)(((uint8_t *)&F.l3) + 16);
        gm_f_deinit_v2ik7pl(t36);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls32:;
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
inline __attribute__((aligned(4))) void gm_f_divisor_71igmiv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_divisor_71igmiv F;
    void * gm_l0; /* z */
    void * gm_l2; /* other */
    void * gm_l3; /* r */
    uint8_t gm_l4; /* shared */
    GM_STACK_CHECK(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tl7hpf5nlilqq gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        void * t6 = GM_LD(void *, (((uint8_t *)a1) + 8));
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
        uint8_t t9 = ((t6 == t8));
        if (t9) {
            gm_l7 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                    if (!t10) {
                        goto gm_lb3;
                    }
                    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    gm_l3 = t11;
                    void * t12 = GM_LD(void *, (((uint8_t *)a1) + 8));
                    void * t13 = gm_l3;
                    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
                    uint8_t t15 = ((t12 == t14));
                    gm_l8 = t15;
                    goto gm_lb2;
                }
gm_lb3:;
                gm_l8 = ((uint8_t)0);
            }
gm_lb2:;
            uint8_t t16 = gm_l8;
            gm_l7 = t16;
        }
        uint8_t t17 = gm_l7;
        gm_l4 = t17;
        uint8_t t18 = gm_l4;
        uint8_t t19 = (uint8_t)!t18;
        if (t19) {
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
            void * t22 = gm_l0;
            void * t23 = (void *)(((uint8_t *)t22) + 8);
            gm_t3mf58gv9kf3n t24 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t23));
            gm_trqfvmjtt4sij t25;
            gm_f_empty_req518t((void *)&t25, GM_CONV(gm_cs6mnftt383dnt, t24));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 0), t21);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 16), t25);
            goto gm_fdone;
        }
        {
            void * t26 = gm_l0;
            void * t27 = (void *)(((uint8_t *)t26) + 8);
            gm_t3mf58gv9kf3n t28 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t27));
            gm_trqfvmjtt4sij t29;
            gm_f_empty_req518t((void *)&t29, GM_CONV(gm_cs6mnftt383dnt, t28));
            F.l5 = t29;
        }
        void * t30 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b0_1 t33 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t30, t32);
        if (gm_unw.kind) {
            goto gm_ld5_1;
        }
        {
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l6 + 0), t35);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l6 + 16), t36);
        }
    }
    goto gm_ls37;
gm_ld5_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t39 = (void *)((uint8_t *)&F.l5);
        gm_f_deinit_v2ik7pl(t39);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls37:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l6), 56);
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
inline __attribute__((aligned(4))) void gm_f_divisor_71igmiv_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_divisor_71igmiv F;
    void * gm_l0; /* z */
    void * gm_l2; /* other */
    void * gm_l3; /* r */
    uint8_t gm_l4; /* shared */
    GM_STACK_CHECK(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tl7hpf5nlilqq gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        void * t6 = GM_LD(void *, (((uint8_t *)a1) + 8));
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
        uint8_t t9 = ((t6 == t8));
        if (t9) {
            gm_l7 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                    if (!t10) {
                        goto gm_lb3;
                    }
                    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    gm_l3 = t11;
                    void * t12 = GM_LD(void *, (((uint8_t *)a1) + 8));
                    void * t13 = gm_l3;
                    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
                    uint8_t t15 = ((t12 == t14));
                    gm_l8 = t15;
                    goto gm_lb2;
                }
gm_lb3:;
                gm_l8 = ((uint8_t)0);
            }
gm_lb2:;
            uint8_t t16 = gm_l8;
            gm_l7 = t16;
        }
        uint8_t t17 = gm_l7;
        gm_l4 = t17;
        uint8_t t18 = gm_l4;
        uint8_t t19 = (uint8_t)!t18;
        if (t19) {
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
            void * t22 = gm_l0;
            void * t23 = (void *)(((uint8_t *)t22) + 8);
            gm_t3mf58gv9kf3n t24 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t23));
            gm_trqfvmjtt4sij t25;
            gm_f_empty_req518t((void *)&t25, GM_CONV(gm_cs6mnftt383dnt, t24));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 0), t21);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 16), t25);
            goto gm_fdone;
        }
        {
            void * t26 = gm_l0;
            void * t27 = (void *)(((uint8_t *)t26) + 8);
            gm_t3mf58gv9kf3n t28 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t27));
            gm_trqfvmjtt4sij t29;
            gm_f_empty_req518t((void *)&t29, GM_CONV(gm_cs6mnftt383dnt, t28));
            F.l5 = t29;
        }
        void * t30 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b0_1 t33 = gm_f_extend_ll5819n_s3ehn79((void *)NULL, cx, NULL, t30, t32);
        if (gm_unw.kind) {
            goto gm_ld5_1;
        }
        {
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l6 + 0), t35);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l6 + 16), t36);
        }
    }
    goto gm_ls37;
gm_ld5_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t39 = (void *)((uint8_t *)&F.l5);
        gm_f_deinit_v2ik7pl(t39);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls37:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l6), 56);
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
inline __attribute__((aligned(4))) void gm_f_divisor_71igmiv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_divisor_71igmiv F;
    void * gm_l0; /* z */
    void * gm_l2; /* other */
    void * gm_l3; /* r */
    uint8_t gm_l4; /* shared */
    GM_STACK_CHECK(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tl7hpf5nlilqq gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        void * t6 = GM_LD(void *, (((uint8_t *)a1) + 8));
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
        uint8_t t9 = ((t6 == t8));
        if (t9) {
            gm_l7 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                    if (!t10) {
                        goto gm_lb3;
                    }
                    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    gm_l3 = t11;
                    void * t12 = GM_LD(void *, (((uint8_t *)a1) + 8));
                    void * t13 = gm_l3;
                    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
                    uint8_t t15 = ((t12 == t14));
                    gm_l8 = t15;
                    goto gm_lb2;
                }
gm_lb3:;
                gm_l8 = ((uint8_t)0);
            }
gm_lb2:;
            uint8_t t16 = gm_l8;
            gm_l7 = t16;
        }
        uint8_t t17 = gm_l7;
        gm_l4 = t17;
        uint8_t t18 = gm_l4;
        uint8_t t19 = (uint8_t)!t18;
        if (t19) {
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
            void * t22 = gm_l0;
            void * t23 = (void *)(((uint8_t *)t22) + 8);
            gm_t3mf58gv9kf3n t24 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t23));
            gm_trqfvmjtt4sij t25;
            gm_f_empty_req518t((void *)&t25, GM_CONV(gm_cs6mnftt383dnt, t24));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 0), t21);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 16), t25);
            goto gm_fdone;
        }
        {
            void * t26 = gm_l0;
            void * t27 = (void *)(((uint8_t *)t26) + 8);
            gm_t3mf58gv9kf3n t28 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t27));
            gm_trqfvmjtt4sij t29;
            gm_f_empty_req518t((void *)&t29, GM_CONV(gm_cs6mnftt383dnt, t28));
            F.l5 = t29;
        }
        void * t30 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b0_1 t33 = gm_f_extend_ll5819n_s8bq5vr((void *)NULL, cx, NULL, t30, t32);
        if (gm_unw.kind) {
            goto gm_ld5_1;
        }
        {
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l6 + 0), t35);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l6 + 16), t36);
        }
    }
    goto gm_ls37;
gm_ld5_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t39 = (void *)((uint8_t *)&F.l5);
        gm_f_deinit_v2ik7pl(t39);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls37:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l6), 56);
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
inline __attribute__((aligned(4))) void gm_f_divisor_71igmiv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_divisor_71igmiv F;
    void * gm_l0; /* z */
    void * gm_l2; /* other */
    void * gm_l3; /* r */
    uint8_t gm_l4; /* shared */
    GM_STACK_CHECK(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tl7hpf5nlilqq gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        void * t6 = GM_LD(void *, (((uint8_t *)a1) + 8));
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
        uint8_t t9 = ((t6 == t8));
        if (t9) {
            gm_l7 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                    if (!t10) {
                        goto gm_lb3;
                    }
                    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    gm_l3 = t11;
                    void * t12 = GM_LD(void *, (((uint8_t *)a1) + 8));
                    void * t13 = gm_l3;
                    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
                    uint8_t t15 = ((t12 == t14));
                    gm_l8 = t15;
                    goto gm_lb2;
                }
gm_lb3:;
                gm_l8 = ((uint8_t)0);
            }
gm_lb2:;
            uint8_t t16 = gm_l8;
            gm_l7 = t16;
        }
        uint8_t t17 = gm_l7;
        gm_l4 = t17;
        uint8_t t18 = gm_l4;
        uint8_t t19 = (uint8_t)!t18;
        if (t19) {
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
            void * t22 = gm_l0;
            void * t23 = (void *)(((uint8_t *)t22) + 8);
            gm_t3mf58gv9kf3n t24 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t23));
            gm_trqfvmjtt4sij t25;
            gm_f_empty_req518t((void *)&t25, GM_CONV(gm_cs6mnftt383dnt, t24));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 0), t21);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tl7hpf5nlilqq *)gm_out) + 16), t25);
            goto gm_fdone;
        }
        {
            void * t26 = gm_l0;
            void * t27 = (void *)(((uint8_t *)t26) + 8);
            gm_t3mf58gv9kf3n t28 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t27));
            gm_trqfvmjtt4sij t29;
            gm_f_empty_req518t((void *)&t29, GM_CONV(gm_cs6mnftt383dnt, t28));
            F.l5 = t29;
        }
        void * t30 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b0_1 t33 = gm_f_extend_ll5819n_sso7d0d((void *)NULL, cx, NULL, t30, t32);
        if (gm_unw.kind) {
            goto gm_ld5_1;
        }
        {
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l6 + 0), t35);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l6 + 16), t36);
        }
    }
    goto gm_ls37;
gm_ld5_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t39 = (void *)((uint8_t *)&F.l5);
        gm_f_deinit_v2ik7pl(t39);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls37:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l6), 56);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_divrem_mag_j637r0g F;
    void * gm_l0; /* u */
    gm_b16_8 gm_l1; /* b */
    void * gm_l2; /* q */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* qs */
    gm_b16_8 gm_l7; /* l */
    unsigned __int128 gm_l8; /* d */
    unsigned __int128 gm_l9; /* rem */
    uint64_t gm_l10; /* i */
    unsigned __int128 gm_l11; /* cur */
    uint64_t gm_l12; /* m */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l15; /* l */
    gm_b16_8 gm_l16; /* qs */
    gm_closure gm_l18; /* up */
    unsigned __int128 gm_l19; /* base */
    unsigned __int128 gm_l20; /* mask */
    unsigned __int128 gm_l21; /* vtop */
    unsigned __int128 gm_l22; /* vnext */
    uint64_t gm_l23; /* j */
    unsigned __int128 gm_l24; /* num */
    unsigned __int128 gm_l25; /* qhat */
    unsigned __int128 gm_l26; /* rhat */
    unsigned __int128 gm_l27; /* carry */
    unsigned __int128 gm_l28; /* borrow */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    unsigned __int128 gm_l32; /* p */
    unsigned __int128 gm_l33; /* t */
    unsigned __int128 gm_l34; /* t */
    unsigned __int128 gm_l35; /* c */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* i */
    unsigned __int128 gm_l39; /* sum */
    GM_STACK_CHECK(&F, 4599u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l40;
    {
        void * t41 = gm_l2;
        gm_f_clear_1tf0nio(t41);
        void * t42 = gm_l0;
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_b16_8 t45 = gm_l1;
        int32_t t46 = gm_f_mag_cmp_4n5ua3o(t44, t45);
        uint8_t t47 = (t46 < ((int32_t)0LL));
        if (t47) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t48;
        uint64_t t49 = gm_l3;
        uint8_t t50 = ((t49 == ((uint64_t)1ULL)));
        if (t50) {
            void * t51 = gm_l2;
            void * t52 = gm_l0;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t52) + 8));
            gm_b0_1 t54 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t51, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = ((uint64_t)0ULL);
            void * t55 = gm_l0;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
            gm_l4 = t56;
            {
                for (;;) {
                    uint64_t t58 = gm_l5;
                    uint64_t t59 = gm_l4;
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                void * t61 = gm_l2;
                                gm_b0_1 t62 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t61, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll57;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 18, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t63 = gm_l5;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t64;
                }
            }
            goto gm_ls65;
gm_ll57:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            }
            goto gm_lad;
gm_ls65:;
gm_lb1:;
            void * t66 = gm_l2;
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
            gm_l6 = t67;
            void * t68 = gm_l0;
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)t68));
            gm_l7 = t69;
            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t71, gm_src8rkcvgj0m67m, 21, 19);
            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t70) + (uintptr_t)((uint64_t)0ULL) * 8));
            unsigned __int128 t73 = (unsigned __int128)t72;
            gm_l8 = t73;
            gm_l9 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            gm_l10 = t74;
            {
                for (;;) {
                    uint64_t t76 = gm_l10;
                    uint8_t t77 = (t76 > ((uint64_t)0ULL));
                    if (!t77) {
                        goto gm_lb6;
                    }
                    {
                        uint64_t t78 = gm_l10;
                        uint64_t x81 = t78;
                        uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                        if (o80) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 25, 13);
                        uint64_t t82 = r79;
                        gm_l10 = t82;
                        unsigned __int128 t83 = gm_l9;
                        unsigned __int128 n84 = (unsigned __int128)((uint64_t)64ULL);
                        if (n84 >= 128) gm_trap_shift((uint64_t)n84, "u128", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 r85 = (unsigned __int128)((unsigned __int128)t83 << (int)n84);
                        bool o86 = (unsigned __int128)(r85 >> (int)n84) != t83;
                        if (o86) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 t87 = r85;
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t90 = gm_l10;
                        if ((uintptr_t)t90 >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)t90, t89, gm_src8rkcvgj0m67m, 26, 39);
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t88) + (uintptr_t)t90 * 8));
                        unsigned __int128 t92 = (unsigned __int128)t91;
                        unsigned __int128 t93 = (unsigned __int128)(t87 | t92);
                        gm_l11 = t93;
                        void * t94 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t96 = gm_l10;
                        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src8rkcvgj0m67m, 27, 13);
                        unsigned __int128 t97 = gm_l11;
                        unsigned __int128 t98 = gm_l8;
                        if (t98 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 27, 22);
                        unsigned __int128 t99 = (unsigned __int128)(t97 / t98);
                        uint64_t t100 = (uint64_t)t99;
                        GM_ST(uint64_t, (((uint8_t *)t94) + (uintptr_t)t96 * 8), t100);
                        unsigned __int128 t101 = gm_l11;
                        unsigned __int128 t102 = gm_l8;
                        if (t102 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 28, 19);
                        unsigned __int128 t103 = (unsigned __int128)(t101 % t102);
                        gm_l9 = t103;
                    }
gm_lb8:;
                }
            }
gm_lb6:;
            void * t104 = gm_l0;
            gm_f_clear_1tf0nio(t104);
            unsigned __int128 t105 = gm_l9;
            uint8_t t106 = (t105 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (t106) {
                void * t107 = gm_l0;
                unsigned __int128 t108 = gm_l9;
                uint64_t t109 = (uint64_t)t108;
                gm_b0_1 t110 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t107, t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        void * t111 = gm_l0;
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t111) + 8));
        uint64_t t113 = gm_l3;
        uint64_t x116 = t112;
        uint64_t r114 = (uint64_t)(x116 - t113); bool o115 = r114 > x116;
        if (o115) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 34, 10);
        uint64_t t117 = r114;
        gm_l12 = t117;
        void * t118 = gm_l2;
        uint64_t t119 = gm_l12;
        uint64_t r120; bool o121 = __builtin_add_overflow(t119, ((uint64_t)1ULL), &r120);
        if (o121) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 35, 15);
        uint64_t t122 = r120;
        gm_b0_1 t123 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t118, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        uint64_t t124 = gm_l12;
        uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
        if (o126) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 36, 17);
        uint64_t t127 = r125;
        gm_l13 = t127;
        {
            for (;;) {
                uint64_t t129 = gm_l14;
                uint64_t t130 = gm_l13;
                uint8_t t131 = (t129 < t130);
                if (!t131) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            void * t132 = gm_l2;
                            gm_b0_1 t133 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t132, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_ll128;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 36, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t134 = gm_l14;
                uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t135;
            }
        }
        goto gm_ls136;
gm_ll128:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb9; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb11; }
        }
        goto gm_lad;
gm_ls136:;
gm_lb9:;
        void * t137 = gm_l0;
        gm_b0_1 t138 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t137, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t139 = gm_l0;
        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)t139));
        gm_l15 = t140;
        void * t141 = gm_l2;
        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)t141));
        gm_l16 = t142;
        void * t143 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t145 = gm_l3;
        uint64_t x148 = t145;
        uint64_t r146 = (uint64_t)(x148 - ((uint64_t)1ULL)); bool o147 = r146 > x148;
        if (o147) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 42, 17);
        uint64_t t149 = r146;
        if ((uintptr_t)t149 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t149, t144, gm_src8rkcvgj0m67m, 42, 15);
        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)t143) + (uintptr_t)t149 * 8));
        uint32_t t151 = (uint32_t)gm_clz(((unsigned __int128)(uint64_t)(t150) & (((unsigned __int128)1 << 64) - 1)), 64);
        F.l17 = t151;
        gm_closure t152 = ((gm_closure){(void *)gm_f_up_74o3d23, (void *)&F.h, cx});
        gm_l18 = t152;
        unsigned __int128 n153 = (unsigned __int128)((uint64_t)64ULL);
        if (n153 >= 128) gm_trap_shift((uint64_t)n153, "u128", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 r154 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n153);
        bool o155 = (unsigned __int128)(r154 >> (int)n153) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o155) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 t156 = r154;
        gm_l19 = t156;
        unsigned __int128 t157 = gm_l19;
        unsigned __int128 x160 = t157;
        unsigned __int128 r158 = (unsigned __int128)(x160 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o159 = r158 > x160;
        if (o159) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 50, 13);
        unsigned __int128 t161 = r158;
        gm_l20 = t161;
        gm_closure t162 = gm_l18;
        gm_b16_8 t163 = gm_l1;
        uint64_t t164 = gm_l3;
        uint64_t x167 = t164;
        uint64_t r165 = (uint64_t)(x167 - ((uint64_t)1ULL)); bool o166 = r165 > x167;
        if (o166) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 51, 24);
        uint64_t t168 = r165;
        gm_closure t169 = t162;
        gm_node *ccx170 = t169.cx;
        void * t171 = t169.code;
        uint64_t t172;
        if (GM_PTR_TAGGED(t171)) {
            t172 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t171))(t163, t168);
        } else {
            t172 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t171)(t169.env, ccx170, NULL, t163, t168);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t173 = (unsigned __int128)t172;
        gm_l21 = t173;
        gm_closure t174 = gm_l18;
        gm_b16_8 t175 = gm_l1;
        uint64_t t176 = gm_l3;
        uint64_t x179 = t176;
        uint64_t r177 = (uint64_t)(x179 - ((uint64_t)2ULL)); bool o178 = r177 > x179;
        if (o178) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 52, 25);
        uint64_t t180 = r177;
        gm_closure t181 = t174;
        gm_node *ccx182 = t181.cx;
        void * t183 = t181.code;
        uint64_t t184;
        if (GM_PTR_TAGGED(t183)) {
            t184 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t183))(t175, t180);
        } else {
            t184 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t183)(t181.env, ccx182, NULL, t175, t180);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t185 = (unsigned __int128)t184;
        gm_l22 = t185;
    }
    {
        uint64_t t186 = gm_l12;
        uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
        if (o188) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 53, 10);
        uint64_t t189 = r187;
        gm_l23 = t189;
        {
            for (;;) {
                {
                    uint64_t t191 = gm_l23;
                    uint8_t t192 = (t191 > ((uint64_t)0ULL));
                    if (!t192) {
                        goto gm_lb14;
                    }
                    {
                        {
                            uint64_t t193 = gm_l23;
                            uint64_t x196 = t193;
                            uint64_t r194 = (uint64_t)(x196 - ((uint64_t)1ULL)); bool o195 = r194 > x196;
                            if (o195) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 55, 9);
                            uint64_t t197 = r194;
                            gm_l23 = t197;
                            gm_closure t198 = gm_l18;
                            gm_b16_8 t199 = gm_l15;
                            gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                            uint64_t t201 = gm_l23;
                            uint64_t t202 = gm_l3;
                            uint64_t r203; bool o204 = __builtin_add_overflow(t201, t202, &r203);
                            if (o204) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 28);
                            uint64_t t205 = r203;
                            gm_closure t206 = t198;
                            gm_node *ccx207 = t206.cx;
                            void * t208 = t206.code;
                            uint64_t t209;
                            if (GM_PTR_TAGGED(t208)) {
                                t209 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t208))(t200, t205);
                            } else {
                                t209 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t208)(t206.env, ccx207, NULL, t200, t205);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t210 = (unsigned __int128)t209;
                            unsigned __int128 n211 = (unsigned __int128)((uint64_t)64ULL);
                            if (n211 >= 128) gm_trap_shift((uint64_t)n211, "u128", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 r212 = (unsigned __int128)((unsigned __int128)t210 << (int)n211);
                            bool o213 = (unsigned __int128)(r212 >> (int)n211) != t210;
                            if (o213) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 t214 = r212;
                            gm_closure t215 = gm_l18;
                            gm_b16_8 t216 = gm_l15;
                            gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                            uint64_t t218 = gm_l23;
                            uint64_t t219 = gm_l3;
                            uint64_t r220; bool o221 = __builtin_add_overflow(t218, t219, &r220);
                            if (o221) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t222 = r220;
                            uint64_t x225 = t222;
                            uint64_t r223 = (uint64_t)(x225 - ((uint64_t)1ULL)); bool o224 = r223 > x225;
                            if (o224) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t226 = r223;
                            gm_closure t227 = t215;
                            gm_node *ccx228 = t227.cx;
                            void * t229 = t227.code;
                            uint64_t t230;
                            if (GM_PTR_TAGGED(t229)) {
                                t230 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t229))(t217, t226);
                            } else {
                                t230 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t229)(t227.env, ccx228, NULL, t217, t226);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t231 = (unsigned __int128)t230;
                            unsigned __int128 t232 = (unsigned __int128)(t214 | t231);
                            gm_l24 = t232;
                            unsigned __int128 t233 = gm_l24;
                            unsigned __int128 t234 = gm_l21;
                            if (t234 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 57, 17);
                            unsigned __int128 t235 = (unsigned __int128)(t233 / t234);
                            gm_l25 = t235;
                            unsigned __int128 t236 = gm_l24;
                            unsigned __int128 t237 = gm_l21;
                            if (t237 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 58, 17);
                            unsigned __int128 t238 = (unsigned __int128)(t236 % t237);
                            gm_l26 = t238;
                            {
                                for (;;) {
                                    unsigned __int128 t240 = gm_l25;
                                    unsigned __int128 t241 = gm_l19;
                                    uint8_t t242 = (t240 >= t241);
                                    if (t242) {
                                        gm_l40 = ((uint8_t)1);
                                    } else {
                                        unsigned __int128 t243 = gm_l25;
                                        unsigned __int128 t244 = gm_l22;
                                        unsigned __int128 r245; bool o246 = __builtin_mul_overflow(t243, t244, &r245);
                                        if (o246) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 59, 31);
                                        unsigned __int128 t247 = r245;
                                        unsigned __int128 t248 = gm_l26;
                                        unsigned __int128 n249 = (unsigned __int128)((uint64_t)64ULL);
                                        if (n249 >= 128) gm_trap_shift((uint64_t)n249, "u128", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 r250 = (unsigned __int128)((unsigned __int128)t248 << (int)n249);
                                        bool o251 = (unsigned __int128)(r250 >> (int)n249) != t248;
                                        if (o251) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 t252 = r250;
                                        gm_closure t253 = gm_l18;
                                        gm_b16_8 t254 = gm_l15;
                                        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&t254));
                                        uint64_t t256 = gm_l23;
                                        uint64_t t257 = gm_l3;
                                        uint64_t r258; bool o259 = __builtin_add_overflow(t256, t257, &r258);
                                        if (o259) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t260 = r258;
                                        uint64_t x263 = t260;
                                        uint64_t r261 = (uint64_t)(x263 - ((uint64_t)2ULL)); bool o262 = r261 > x263;
                                        if (o262) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t264 = r261;
                                        gm_closure t265 = t253;
                                        gm_node *ccx266 = t265.cx;
                                        void * t267 = t265.code;
                                        uint64_t t268;
                                        if (GM_PTR_TAGGED(t267)) {
                                            t268 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t267))(t255, t264);
                                        } else {
                                            t268 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t267)(t265.env, ccx266, NULL, t255, t264);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll239;
                                        }
                                        unsigned __int128 t269 = (unsigned __int128)t268;
                                        unsigned __int128 t270 = (unsigned __int128)(t252 | t269);
                                        uint8_t t271 = (t247 > t270);
                                        gm_l40 = t271;
                                    }
                                    uint8_t t272 = gm_l40;
                                    if (!t272) {
                                        goto gm_lb17;
                                    }
                                    {
                                        unsigned __int128 t273 = gm_l25;
                                        unsigned __int128 x276 = t273;
                                        unsigned __int128 r274 = (unsigned __int128)(x276 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o275 = r274 > x276;
                                        if (o275) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 60, 13);
                                        unsigned __int128 t277 = r274;
                                        gm_l25 = t277;
                                        unsigned __int128 t278 = gm_l26;
                                        unsigned __int128 t279 = gm_l21;
                                        unsigned __int128 r280; bool o281 = __builtin_add_overflow(t278, t279, &r280);
                                        if (o281) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 61, 13);
                                        unsigned __int128 t282 = r280;
                                        gm_l26 = t282;
                                        unsigned __int128 t283 = gm_l26;
                                        unsigned __int128 t284 = gm_l19;
                                        uint8_t t285 = (t283 >= t284);
                                        if (t285) {
                                            goto gm_lb17;
                                        }
                                    }
gm_lb19:;
                                }
                            }
                            goto gm_ls286;
gm_ll239:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb17; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb19; }
                            }
                            goto gm_ll190;
gm_ls286:;
gm_lb17:;
                        }
                        {
                            gm_l27 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l28 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l30 = ((uint64_t)0ULL);
                            uint64_t t287 = gm_l3;
                            gm_l29 = t287;
                            {
                                {
                                    uint64_t t289 = gm_l30;
                                    uint64_t t290 = gm_l29;
                                    uint8_t t291 = (t289 < t290);
                                    if (!t291) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t292 = (uint64_t)((uint64_t)t290 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t293 = gm_l23;
                                    uint64_t t294 = (uint64_t)((uint64_t)t292 + (uint64_t)t293);
                                    uint8_t t295 = (t294 >= t292);
                                    if (!t295) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t297 = (t294 < t296);
                                    if (!t297) {
                                        goto gm_lb30;
                                    }
                                    for (;;) {
                                        uint64_t t298 = gm_l30;
                                        uint64_t t299 = gm_l29;
                                        uint8_t t300 = (t298 < t299);
                                        if (!t300) {
                                            goto gm_lb20;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t301 = gm_l30;
                                                    gm_l31 = t301;
                                                    unsigned __int128 t302 = gm_l25;
                                                    void * t303 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t305 = gm_l31;
                                                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)t303) + (uintptr_t)t305 * 8));
                                                    unsigned __int128 t307 = (unsigned __int128)t306;
                                                    unsigned __int128 r308; bool o309 = __builtin_mul_overflow(t302, t307, &r308);
                                                    if (o309) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t310 = r308;
                                                    unsigned __int128 t311 = gm_l27;
                                                    unsigned __int128 r312; bool o313 = __builtin_add_overflow(t310, t311, &r312);
                                                    if (o313) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t314 = r312;
                                                    gm_l32 = t314;
                                                    unsigned __int128 t315 = gm_l32;
                                                    unsigned __int128 n316 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n316 >= 128) gm_trap_shift((uint64_t)n316, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                    unsigned __int128 t317 = (unsigned __int128)(t315 >> (int)n316);
                                                    gm_l27 = t317;
                                                    void * t318 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t320 = gm_l31;
                                                    uint64_t t321 = gm_l23;
                                                    uint64_t t322 = (uint64_t)((uint64_t)t320 + (uint64_t)t321);
                                                    uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)t318) + (uintptr_t)t322 * 8));
                                                    unsigned __int128 t324 = (unsigned __int128)t323;
                                                    unsigned __int128 t325 = gm_l19;
                                                    unsigned __int128 r326; bool o327 = __builtin_add_overflow(t324, t325, &r326);
                                                    if (o327) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t328 = r326;
                                                    unsigned __int128 t329 = gm_l32;
                                                    unsigned __int128 t330 = gm_l20;
                                                    unsigned __int128 t331 = (unsigned __int128)(t329 & t330);
                                                    unsigned __int128 x334 = t328;
                                                    unsigned __int128 r332 = (unsigned __int128)(x334 - t331); bool o333 = r332 > x334;
                                                    if (o333) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t335 = r332;
                                                    unsigned __int128 t336 = gm_l28;
                                                    unsigned __int128 x339 = t335;
                                                    unsigned __int128 r337 = (unsigned __int128)(x339 - t336); bool o338 = r337 > x339;
                                                    if (o338) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t340 = r337;
                                                    gm_l33 = t340;
                                                    void * t341 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t343 = gm_l31;
                                                    uint64_t t344 = gm_l23;
                                                    uint64_t t345 = (uint64_t)((uint64_t)t343 + (uint64_t)t344);
                                                    unsigned __int128 t346 = gm_l33;
                                                    uint64_t t347 = (uint64_t)t346;
                                                    GM_ST(uint64_t, (((uint8_t *)t341) + (uintptr_t)t345 * 8), t347);
                                                    unsigned __int128 t348 = gm_l33;
                                                    unsigned __int128 n349 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n349 >= 128) gm_trap_shift((uint64_t)n349, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                    unsigned __int128 t350 = (unsigned __int128)(t348 >> (int)n349);
                                                    unsigned __int128 x353 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                    unsigned __int128 r351 = (unsigned __int128)(x353 - t350); bool o352 = r351 > x353;
                                                    if (o352) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                    unsigned __int128 t354 = r351;
                                                    gm_l28 = t354;
                                                    goto gm_lb32;
                                                }
gm_lb33:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                            }
gm_lb32:;
                                        }
gm_lb31:;
                                        uint64_t t355 = gm_l30;
                                        uint64_t t356 = (uint64_t)((uint64_t)t355 + (uint64_t)((uint64_t)1ULL));
                                        gm_l30 = t356;
                                    }
                                }
gm_lb30:;
                                for (;;) {
                                    uint64_t t357 = gm_l30;
                                    uint64_t t358 = gm_l29;
                                    uint8_t t359 = (t357 < t358);
                                    if (!t359) {
                                        goto gm_lb20;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t360 = gm_l30;
                                                gm_l31 = t360;
                                                unsigned __int128 t361 = gm_l25;
                                                void * t362 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t364 = gm_l31;
                                                uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)t362) + (uintptr_t)t364 * 8));
                                                unsigned __int128 t366 = (unsigned __int128)t365;
                                                unsigned __int128 r367; bool o368 = __builtin_mul_overflow(t361, t366, &r367);
                                                if (o368) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t369 = r367;
                                                unsigned __int128 t370 = gm_l27;
                                                unsigned __int128 r371; bool o372 = __builtin_add_overflow(t369, t370, &r371);
                                                if (o372) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t373 = r371;
                                                gm_l32 = t373;
                                                unsigned __int128 t374 = gm_l32;
                                                unsigned __int128 n375 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n375 >= 128) gm_trap_shift((uint64_t)n375, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                unsigned __int128 t376 = (unsigned __int128)(t374 >> (int)n375);
                                                gm_l27 = t376;
                                                void * t377 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t379 = gm_l31;
                                                uint64_t t380 = gm_l23;
                                                uint64_t r381; bool o382 = __builtin_add_overflow(t379, t380, &r381);
                                                if (o382) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 25);
                                                uint64_t t383 = r381;
                                                if ((uintptr_t)t383 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t383, t378, gm_src8rkcvgj0m67m, 70, 23);
                                                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)t377) + (uintptr_t)t383 * 8));
                                                unsigned __int128 t385 = (unsigned __int128)t384;
                                                unsigned __int128 t386 = gm_l19;
                                                unsigned __int128 r387; bool o388 = __builtin_add_overflow(t385, t386, &r387);
                                                if (o388) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t389 = r387;
                                                unsigned __int128 t390 = gm_l32;
                                                unsigned __int128 t391 = gm_l20;
                                                unsigned __int128 t392 = (unsigned __int128)(t390 & t391);
                                                unsigned __int128 x395 = t389;
                                                unsigned __int128 r393 = (unsigned __int128)(x395 - t392); bool o394 = r393 > x395;
                                                if (o394) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t396 = r393;
                                                unsigned __int128 t397 = gm_l28;
                                                unsigned __int128 x400 = t396;
                                                unsigned __int128 r398 = (unsigned __int128)(x400 - t397); bool o399 = r398 > x400;
                                                if (o399) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t401 = r398;
                                                gm_l33 = t401;
                                                void * t402 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t404 = gm_l31;
                                                uint64_t t405 = gm_l23;
                                                uint64_t r406; bool o407 = __builtin_add_overflow(t404, t405, &r406);
                                                if (o407) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 71, 15);
                                                uint64_t t408 = r406;
                                                if ((uintptr_t)t408 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t408, t403, gm_src8rkcvgj0m67m, 71, 13);
                                                unsigned __int128 t409 = gm_l33;
                                                uint64_t t410 = (uint64_t)t409;
                                                GM_ST(uint64_t, (((uint8_t *)t402) + (uintptr_t)t408 * 8), t410);
                                                unsigned __int128 t411 = gm_l33;
                                                unsigned __int128 n412 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n412 >= 128) gm_trap_shift((uint64_t)n412, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                unsigned __int128 t413 = (unsigned __int128)(t411 >> (int)n412);
                                                unsigned __int128 x416 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                unsigned __int128 r414 = (unsigned __int128)(x416 - t413); bool o415 = r414 > x416;
                                                if (o415) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                unsigned __int128 t417 = r414;
                                                gm_l28 = t417;
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                        }
gm_lb23:;
                                    }
gm_lb22:;
                                    uint64_t t418 = gm_l30;
                                    uint64_t t419 = (uint64_t)((uint64_t)t418 + (uint64_t)((uint64_t)1ULL));
                                    gm_l30 = t419;
                                }
                            }
gm_lb20:;
                        }
                        {
                            void * t420 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t422 = gm_l23;
                            uint64_t t423 = gm_l3;
                            uint64_t r424; bool o425 = __builtin_add_overflow(t422, t423, &r424);
                            if (o425) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 21);
                            uint64_t t426 = r424;
                            if ((uintptr_t)t426 >= (uintptr_t)(t421)) gm_trap_index((uintptr_t)t426, t421, gm_src8rkcvgj0m67m, 74, 19);
                            uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)t420) + (uintptr_t)t426 * 8));
                            unsigned __int128 t428 = (unsigned __int128)t427;
                            unsigned __int128 t429 = gm_l19;
                            unsigned __int128 r430; bool o431 = __builtin_add_overflow(t428, t429, &r430);
                            if (o431) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t432 = r430;
                            unsigned __int128 t433 = gm_l27;
                            unsigned __int128 x436 = t432;
                            unsigned __int128 r434 = (unsigned __int128)(x436 - t433); bool o435 = r434 > x436;
                            if (o435) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t437 = r434;
                            unsigned __int128 t438 = gm_l28;
                            unsigned __int128 x441 = t437;
                            unsigned __int128 r439 = (unsigned __int128)(x441 - t438); bool o440 = r439 > x441;
                            if (o440) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t442 = r439;
                            gm_l34 = t442;
                            void * t443 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t445 = gm_l23;
                            uint64_t t446 = gm_l3;
                            uint64_t r447; bool o448 = __builtin_add_overflow(t445, t446, &r447);
                            if (o448) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 75, 11);
                            uint64_t t449 = r447;
                            if ((uintptr_t)t449 >= (uintptr_t)(t444)) gm_trap_index((uintptr_t)t449, t444, gm_src8rkcvgj0m67m, 75, 9);
                            unsigned __int128 t450 = gm_l34;
                            uint64_t t451 = (uint64_t)t450;
                            GM_ST(uint64_t, (((uint8_t *)t443) + (uintptr_t)t449 * 8), t451);
                            unsigned __int128 t452 = gm_l34;
                            unsigned __int128 n453 = (unsigned __int128)((uint64_t)64ULL);
                            if (n453 >= 128) gm_trap_shift((uint64_t)n453, "u128", gm_src8rkcvgj0m67m, 76, 17);
                            unsigned __int128 t454 = (unsigned __int128)(t452 >> (int)n453);
                            unsigned __int128 x457 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                            unsigned __int128 r455 = (unsigned __int128)(x457 - t454); bool o456 = r455 > x457;
                            if (o456) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 76, 12);
                            unsigned __int128 t458 = r455;
                            uint8_t t459 = (t458 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                            if (t459) {
                                unsigned __int128 t460 = gm_l25;
                                unsigned __int128 x463 = t460;
                                unsigned __int128 r461 = (unsigned __int128)(x463 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o462 = r461 > x463;
                                if (o462) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 78, 13);
                                unsigned __int128 t464 = r461;
                                gm_l25 = t464;
                                gm_l35 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                gm_l37 = ((uint64_t)0ULL);
                                uint64_t t465 = gm_l3;
                                gm_l36 = t465;
                                {
                                    {
                                        uint64_t t467 = gm_l37;
                                        uint64_t t468 = gm_l36;
                                        uint8_t t469 = (t467 < t468);
                                        if (!t469) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t470 = (uint64_t)((uint64_t)t468 - (uint64_t)((uint64_t)1ULL));
                                        uint64_t t471 = gm_l23;
                                        uint64_t t472 = (uint64_t)((uint64_t)t470 + (uint64_t)t471);
                                        uint8_t t473 = (t472 >= t470);
                                        if (!t473) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t475 = (t472 < t474);
                                        if (!t475) {
                                            goto gm_lb35;
                                        }
                                        for (;;) {
                                            uint64_t t476 = gm_l37;
                                            uint64_t t477 = gm_l36;
                                            uint8_t t478 = (t476 < t477);
                                            if (!t478) {
                                                goto gm_lb25;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t479 = gm_l37;
                                                        gm_l38 = t479;
                                                        void * t480 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t481 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t482 = gm_l38;
                                                        uint64_t t483 = gm_l23;
                                                        uint64_t t484 = (uint64_t)((uint64_t)t482 + (uint64_t)t483);
                                                        uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)t480) + (uintptr_t)t484 * 8));
                                                        unsigned __int128 t486 = (unsigned __int128)t485;
                                                        void * t487 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                        uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                        uint64_t t489 = gm_l38;
                                                        uint64_t t490 = GM_LD(uint64_t, (((uint8_t *)t487) + (uintptr_t)t489 * 8));
                                                        unsigned __int128 t491 = (unsigned __int128)t490;
                                                        unsigned __int128 r492; bool o493 = __builtin_add_overflow(t486, t491, &r492);
                                                        if (o493) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t494 = r492;
                                                        unsigned __int128 t495 = gm_l35;
                                                        unsigned __int128 r496; bool o497 = __builtin_add_overflow(t494, t495, &r496);
                                                        if (o497) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t498 = r496;
                                                        gm_l39 = t498;
                                                        void * t499 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t501 = gm_l38;
                                                        uint64_t t502 = gm_l23;
                                                        uint64_t t503 = (uint64_t)((uint64_t)t501 + (uint64_t)t502);
                                                        unsigned __int128 t504 = gm_l39;
                                                        uint64_t t505 = (uint64_t)t504;
                                                        GM_ST(uint64_t, (((uint8_t *)t499) + (uintptr_t)t503 * 8), t505);
                                                        unsigned __int128 t506 = gm_l39;
                                                        unsigned __int128 n507 = (unsigned __int128)((uint64_t)64ULL);
                                                        if (n507 >= 128) gm_trap_shift((uint64_t)n507, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                        unsigned __int128 t508 = (unsigned __int128)(t506 >> (int)n507);
                                                        gm_l35 = t508;
                                                        goto gm_lb37;
                                                    }
gm_lb38:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                                }
gm_lb37:;
                                            }
gm_lb36:;
                                            uint64_t t509 = gm_l37;
                                            uint64_t t510 = (uint64_t)((uint64_t)t509 + (uint64_t)((uint64_t)1ULL));
                                            gm_l37 = t510;
                                        }
                                    }
gm_lb35:;
                                    for (;;) {
                                        uint64_t t511 = gm_l37;
                                        uint64_t t512 = gm_l36;
                                        uint8_t t513 = (t511 < t512);
                                        if (!t513) {
                                            goto gm_lb25;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t514 = gm_l37;
                                                    gm_l38 = t514;
                                                    void * t515 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t517 = gm_l38;
                                                    uint64_t t518 = gm_l23;
                                                    uint64_t r519; bool o520 = __builtin_add_overflow(t517, t518, &r519);
                                                    if (o520) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 31);
                                                    uint64_t t521 = r519;
                                                    if ((uintptr_t)t521 >= (uintptr_t)(t516)) gm_trap_index((uintptr_t)t521, t516, gm_src8rkcvgj0m67m, 81, 29);
                                                    uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t515) + (uintptr_t)t521 * 8));
                                                    unsigned __int128 t523 = (unsigned __int128)t522;
                                                    void * t524 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t525 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t526 = gm_l38;
                                                    uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)t524) + (uintptr_t)t526 * 8));
                                                    unsigned __int128 t528 = (unsigned __int128)t527;
                                                    unsigned __int128 r529; bool o530 = __builtin_add_overflow(t523, t528, &r529);
                                                    if (o530) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t531 = r529;
                                                    unsigned __int128 t532 = gm_l35;
                                                    unsigned __int128 r533; bool o534 = __builtin_add_overflow(t531, t532, &r533);
                                                    if (o534) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t535 = r533;
                                                    gm_l39 = t535;
                                                    void * t536 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t538 = gm_l38;
                                                    uint64_t t539 = gm_l23;
                                                    uint64_t r540; bool o541 = __builtin_add_overflow(t538, t539, &r540);
                                                    if (o541) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 82, 19);
                                                    uint64_t t542 = r540;
                                                    if ((uintptr_t)t542 >= (uintptr_t)(t537)) gm_trap_index((uintptr_t)t542, t537, gm_src8rkcvgj0m67m, 82, 17);
                                                    unsigned __int128 t543 = gm_l39;
                                                    uint64_t t544 = (uint64_t)t543;
                                                    GM_ST(uint64_t, (((uint8_t *)t536) + (uintptr_t)t542 * 8), t544);
                                                    unsigned __int128 t545 = gm_l39;
                                                    unsigned __int128 n546 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n546 >= 128) gm_trap_shift((uint64_t)n546, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                    unsigned __int128 t547 = (unsigned __int128)(t545 >> (int)n546);
                                                    gm_l35 = t547;
                                                    goto gm_lb28;
                                                }
gm_lb29:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                            }
gm_lb28:;
                                        }
gm_lb27:;
                                        uint64_t t548 = gm_l37;
                                        uint64_t t549 = (uint64_t)((uint64_t)t548 + (uint64_t)((uint64_t)1ULL));
                                        gm_l37 = t549;
                                    }
                                }
gm_lb25:;
                                void * t550 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t551 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t552 = gm_l23;
                                uint64_t t553 = gm_l3;
                                uint64_t r554; bool o555 = __builtin_add_overflow(t552, t553, &r554);
                                if (o555) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 15);
                                uint64_t t556 = r554;
                                if ((uintptr_t)t556 >= (uintptr_t)(t551)) gm_trap_index((uintptr_t)t556, t551, gm_src8rkcvgj0m67m, 85, 13);
                                void * t557 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t558 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t559 = gm_l23;
                                uint64_t t560 = gm_l3;
                                uint64_t r561; bool o562 = __builtin_add_overflow(t559, t560, &r561);
                                if (o562) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 26);
                                uint64_t t563 = r561;
                                if ((uintptr_t)t563 >= (uintptr_t)(t558)) gm_trap_index((uintptr_t)t563, t558, gm_src8rkcvgj0m67m, 85, 24);
                                uint64_t t564 = GM_LD(uint64_t, (((uint8_t *)t557) + (uintptr_t)t563 * 8));
                                unsigned __int128 t565 = gm_l35;
                                uint64_t t566 = (uint64_t)t565;
                                uint64_t t567 = (uint64_t)((uint64_t)t564 + (uint64_t)t566);
                                GM_ST(uint64_t, (((uint8_t *)t550) + (uintptr_t)t556 * 8), t567);
                            }
                        }
                        {
                            void * t568 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t569 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t570 = gm_l23;
                            if ((uintptr_t)t570 >= (uintptr_t)(t569)) gm_trap_index((uintptr_t)t570, t569, gm_src8rkcvgj0m67m, 87, 9);
                            unsigned __int128 t571 = gm_l25;
                            uint64_t t572 = (uint64_t)t571;
                            GM_ST(uint64_t, (((uint8_t *)t568) + (uintptr_t)t570 * 8), t572);
                        }
                    }
gm_lb16:;
                }
            }
        }
        goto gm_ls573;
gm_ll190:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb14; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        }
        goto gm_lad;
gm_ls573:;
gm_lb14:;
    }
    {
        void * t574 = gm_l0;
        uint64_t t575 = gm_l3;
        gm_f_truncate_ab8ltaf(t574, t575);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_divrem_mag_j637r0g F;
    void * gm_l0; /* u */
    gm_b16_8 gm_l1; /* b */
    void * gm_l2; /* q */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* qs */
    gm_b16_8 gm_l7; /* l */
    unsigned __int128 gm_l8; /* d */
    unsigned __int128 gm_l9; /* rem */
    uint64_t gm_l10; /* i */
    unsigned __int128 gm_l11; /* cur */
    uint64_t gm_l12; /* m */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l15; /* l */
    gm_b16_8 gm_l16; /* qs */
    gm_closure gm_l18; /* up */
    unsigned __int128 gm_l19; /* base */
    unsigned __int128 gm_l20; /* mask */
    unsigned __int128 gm_l21; /* vtop */
    unsigned __int128 gm_l22; /* vnext */
    uint64_t gm_l23; /* j */
    unsigned __int128 gm_l24; /* num */
    unsigned __int128 gm_l25; /* qhat */
    unsigned __int128 gm_l26; /* rhat */
    unsigned __int128 gm_l27; /* carry */
    unsigned __int128 gm_l28; /* borrow */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    unsigned __int128 gm_l32; /* p */
    unsigned __int128 gm_l33; /* t */
    unsigned __int128 gm_l34; /* t */
    unsigned __int128 gm_l35; /* c */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* i */
    unsigned __int128 gm_l39; /* sum */
    GM_STACK_CHECK(&F, 4599u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l40;
    {
        void * t41 = gm_l2;
        gm_f_clear_1tf0nio(t41);
        void * t42 = gm_l0;
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_b16_8 t45 = gm_l1;
        int32_t t46 = gm_f_mag_cmp_4n5ua3o(t44, t45);
        uint8_t t47 = (t46 < ((int32_t)0LL));
        if (t47) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t48;
        uint64_t t49 = gm_l3;
        uint8_t t50 = ((t49 == ((uint64_t)1ULL)));
        if (t50) {
            void * t51 = gm_l2;
            void * t52 = gm_l0;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t52) + 8));
            gm_b0_1 t54 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t51, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = ((uint64_t)0ULL);
            void * t55 = gm_l0;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
            gm_l4 = t56;
            {
                for (;;) {
                    uint64_t t58 = gm_l5;
                    uint64_t t59 = gm_l4;
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                void * t61 = gm_l2;
                                gm_b0_1 t62 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t61, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll57;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 18, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t63 = gm_l5;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t64;
                }
            }
            goto gm_ls65;
gm_ll57:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            }
            goto gm_lad;
gm_ls65:;
gm_lb1:;
            void * t66 = gm_l2;
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
            gm_l6 = t67;
            void * t68 = gm_l0;
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)t68));
            gm_l7 = t69;
            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t71, gm_src8rkcvgj0m67m, 21, 19);
            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t70) + (uintptr_t)((uint64_t)0ULL) * 8));
            unsigned __int128 t73 = (unsigned __int128)t72;
            gm_l8 = t73;
            gm_l9 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            gm_l10 = t74;
            {
                for (;;) {
                    uint64_t t76 = gm_l10;
                    uint8_t t77 = (t76 > ((uint64_t)0ULL));
                    if (!t77) {
                        goto gm_lb6;
                    }
                    {
                        uint64_t t78 = gm_l10;
                        uint64_t x81 = t78;
                        uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                        if (o80) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 25, 13);
                        uint64_t t82 = r79;
                        gm_l10 = t82;
                        unsigned __int128 t83 = gm_l9;
                        unsigned __int128 n84 = (unsigned __int128)((uint64_t)64ULL);
                        if (n84 >= 128) gm_trap_shift((uint64_t)n84, "u128", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 r85 = (unsigned __int128)((unsigned __int128)t83 << (int)n84);
                        bool o86 = (unsigned __int128)(r85 >> (int)n84) != t83;
                        if (o86) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 t87 = r85;
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t90 = gm_l10;
                        if ((uintptr_t)t90 >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)t90, t89, gm_src8rkcvgj0m67m, 26, 39);
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t88) + (uintptr_t)t90 * 8));
                        unsigned __int128 t92 = (unsigned __int128)t91;
                        unsigned __int128 t93 = (unsigned __int128)(t87 | t92);
                        gm_l11 = t93;
                        void * t94 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t96 = gm_l10;
                        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src8rkcvgj0m67m, 27, 13);
                        unsigned __int128 t97 = gm_l11;
                        unsigned __int128 t98 = gm_l8;
                        if (t98 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 27, 22);
                        unsigned __int128 t99 = (unsigned __int128)(t97 / t98);
                        uint64_t t100 = (uint64_t)t99;
                        GM_ST(uint64_t, (((uint8_t *)t94) + (uintptr_t)t96 * 8), t100);
                        unsigned __int128 t101 = gm_l11;
                        unsigned __int128 t102 = gm_l8;
                        if (t102 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 28, 19);
                        unsigned __int128 t103 = (unsigned __int128)(t101 % t102);
                        gm_l9 = t103;
                    }
gm_lb8:;
                }
            }
gm_lb6:;
            void * t104 = gm_l0;
            gm_f_clear_1tf0nio(t104);
            unsigned __int128 t105 = gm_l9;
            uint8_t t106 = (t105 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (t106) {
                void * t107 = gm_l0;
                unsigned __int128 t108 = gm_l9;
                uint64_t t109 = (uint64_t)t108;
                gm_b0_1 t110 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t107, t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        void * t111 = gm_l0;
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t111) + 8));
        uint64_t t113 = gm_l3;
        uint64_t x116 = t112;
        uint64_t r114 = (uint64_t)(x116 - t113); bool o115 = r114 > x116;
        if (o115) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 34, 10);
        uint64_t t117 = r114;
        gm_l12 = t117;
        void * t118 = gm_l2;
        uint64_t t119 = gm_l12;
        uint64_t r120; bool o121 = __builtin_add_overflow(t119, ((uint64_t)1ULL), &r120);
        if (o121) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 35, 15);
        uint64_t t122 = r120;
        gm_b0_1 t123 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t118, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        uint64_t t124 = gm_l12;
        uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
        if (o126) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 36, 17);
        uint64_t t127 = r125;
        gm_l13 = t127;
        {
            for (;;) {
                uint64_t t129 = gm_l14;
                uint64_t t130 = gm_l13;
                uint8_t t131 = (t129 < t130);
                if (!t131) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            void * t132 = gm_l2;
                            gm_b0_1 t133 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t132, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_ll128;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 36, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t134 = gm_l14;
                uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t135;
            }
        }
        goto gm_ls136;
gm_ll128:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb9; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb11; }
        }
        goto gm_lad;
gm_ls136:;
gm_lb9:;
        void * t137 = gm_l0;
        gm_b0_1 t138 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t137, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t139 = gm_l0;
        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)t139));
        gm_l15 = t140;
        void * t141 = gm_l2;
        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)t141));
        gm_l16 = t142;
        void * t143 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t145 = gm_l3;
        uint64_t x148 = t145;
        uint64_t r146 = (uint64_t)(x148 - ((uint64_t)1ULL)); bool o147 = r146 > x148;
        if (o147) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 42, 17);
        uint64_t t149 = r146;
        if ((uintptr_t)t149 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t149, t144, gm_src8rkcvgj0m67m, 42, 15);
        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)t143) + (uintptr_t)t149 * 8));
        uint32_t t151 = (uint32_t)gm_clz(((unsigned __int128)(uint64_t)(t150) & (((unsigned __int128)1 << 64) - 1)), 64);
        F.l17 = t151;
        gm_closure t152 = ((gm_closure){(void *)gm_f_up_74o3d23, (void *)&F.h, cx});
        gm_l18 = t152;
        unsigned __int128 n153 = (unsigned __int128)((uint64_t)64ULL);
        if (n153 >= 128) gm_trap_shift((uint64_t)n153, "u128", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 r154 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n153);
        bool o155 = (unsigned __int128)(r154 >> (int)n153) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o155) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 t156 = r154;
        gm_l19 = t156;
        unsigned __int128 t157 = gm_l19;
        unsigned __int128 x160 = t157;
        unsigned __int128 r158 = (unsigned __int128)(x160 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o159 = r158 > x160;
        if (o159) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 50, 13);
        unsigned __int128 t161 = r158;
        gm_l20 = t161;
        gm_closure t162 = gm_l18;
        gm_b16_8 t163 = gm_l1;
        uint64_t t164 = gm_l3;
        uint64_t x167 = t164;
        uint64_t r165 = (uint64_t)(x167 - ((uint64_t)1ULL)); bool o166 = r165 > x167;
        if (o166) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 51, 24);
        uint64_t t168 = r165;
        gm_closure t169 = t162;
        gm_node *ccx170 = t169.cx;
        void * t171 = t169.code;
        uint64_t t172;
        if (GM_PTR_TAGGED(t171)) {
            t172 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t171))(t163, t168);
        } else {
            t172 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t171)(t169.env, ccx170, NULL, t163, t168);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t173 = (unsigned __int128)t172;
        gm_l21 = t173;
        gm_closure t174 = gm_l18;
        gm_b16_8 t175 = gm_l1;
        uint64_t t176 = gm_l3;
        uint64_t x179 = t176;
        uint64_t r177 = (uint64_t)(x179 - ((uint64_t)2ULL)); bool o178 = r177 > x179;
        if (o178) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 52, 25);
        uint64_t t180 = r177;
        gm_closure t181 = t174;
        gm_node *ccx182 = t181.cx;
        void * t183 = t181.code;
        uint64_t t184;
        if (GM_PTR_TAGGED(t183)) {
            t184 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t183))(t175, t180);
        } else {
            t184 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t183)(t181.env, ccx182, NULL, t175, t180);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t185 = (unsigned __int128)t184;
        gm_l22 = t185;
    }
    {
        uint64_t t186 = gm_l12;
        uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
        if (o188) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 53, 10);
        uint64_t t189 = r187;
        gm_l23 = t189;
        {
            for (;;) {
                {
                    uint64_t t191 = gm_l23;
                    uint8_t t192 = (t191 > ((uint64_t)0ULL));
                    if (!t192) {
                        goto gm_lb14;
                    }
                    {
                        {
                            uint64_t t193 = gm_l23;
                            uint64_t x196 = t193;
                            uint64_t r194 = (uint64_t)(x196 - ((uint64_t)1ULL)); bool o195 = r194 > x196;
                            if (o195) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 55, 9);
                            uint64_t t197 = r194;
                            gm_l23 = t197;
                            gm_closure t198 = gm_l18;
                            gm_b16_8 t199 = gm_l15;
                            gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                            uint64_t t201 = gm_l23;
                            uint64_t t202 = gm_l3;
                            uint64_t r203; bool o204 = __builtin_add_overflow(t201, t202, &r203);
                            if (o204) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 28);
                            uint64_t t205 = r203;
                            gm_closure t206 = t198;
                            gm_node *ccx207 = t206.cx;
                            void * t208 = t206.code;
                            uint64_t t209;
                            if (GM_PTR_TAGGED(t208)) {
                                t209 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t208))(t200, t205);
                            } else {
                                t209 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t208)(t206.env, ccx207, NULL, t200, t205);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t210 = (unsigned __int128)t209;
                            unsigned __int128 n211 = (unsigned __int128)((uint64_t)64ULL);
                            if (n211 >= 128) gm_trap_shift((uint64_t)n211, "u128", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 r212 = (unsigned __int128)((unsigned __int128)t210 << (int)n211);
                            bool o213 = (unsigned __int128)(r212 >> (int)n211) != t210;
                            if (o213) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 t214 = r212;
                            gm_closure t215 = gm_l18;
                            gm_b16_8 t216 = gm_l15;
                            gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                            uint64_t t218 = gm_l23;
                            uint64_t t219 = gm_l3;
                            uint64_t r220; bool o221 = __builtin_add_overflow(t218, t219, &r220);
                            if (o221) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t222 = r220;
                            uint64_t x225 = t222;
                            uint64_t r223 = (uint64_t)(x225 - ((uint64_t)1ULL)); bool o224 = r223 > x225;
                            if (o224) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t226 = r223;
                            gm_closure t227 = t215;
                            gm_node *ccx228 = t227.cx;
                            void * t229 = t227.code;
                            uint64_t t230;
                            if (GM_PTR_TAGGED(t229)) {
                                t230 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t229))(t217, t226);
                            } else {
                                t230 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t229)(t227.env, ccx228, NULL, t217, t226);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t231 = (unsigned __int128)t230;
                            unsigned __int128 t232 = (unsigned __int128)(t214 | t231);
                            gm_l24 = t232;
                            unsigned __int128 t233 = gm_l24;
                            unsigned __int128 t234 = gm_l21;
                            if (t234 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 57, 17);
                            unsigned __int128 t235 = (unsigned __int128)(t233 / t234);
                            gm_l25 = t235;
                            unsigned __int128 t236 = gm_l24;
                            unsigned __int128 t237 = gm_l21;
                            if (t237 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 58, 17);
                            unsigned __int128 t238 = (unsigned __int128)(t236 % t237);
                            gm_l26 = t238;
                            {
                                for (;;) {
                                    unsigned __int128 t240 = gm_l25;
                                    unsigned __int128 t241 = gm_l19;
                                    uint8_t t242 = (t240 >= t241);
                                    if (t242) {
                                        gm_l40 = ((uint8_t)1);
                                    } else {
                                        unsigned __int128 t243 = gm_l25;
                                        unsigned __int128 t244 = gm_l22;
                                        unsigned __int128 r245; bool o246 = __builtin_mul_overflow(t243, t244, &r245);
                                        if (o246) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 59, 31);
                                        unsigned __int128 t247 = r245;
                                        unsigned __int128 t248 = gm_l26;
                                        unsigned __int128 n249 = (unsigned __int128)((uint64_t)64ULL);
                                        if (n249 >= 128) gm_trap_shift((uint64_t)n249, "u128", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 r250 = (unsigned __int128)((unsigned __int128)t248 << (int)n249);
                                        bool o251 = (unsigned __int128)(r250 >> (int)n249) != t248;
                                        if (o251) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 t252 = r250;
                                        gm_closure t253 = gm_l18;
                                        gm_b16_8 t254 = gm_l15;
                                        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&t254));
                                        uint64_t t256 = gm_l23;
                                        uint64_t t257 = gm_l3;
                                        uint64_t r258; bool o259 = __builtin_add_overflow(t256, t257, &r258);
                                        if (o259) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t260 = r258;
                                        uint64_t x263 = t260;
                                        uint64_t r261 = (uint64_t)(x263 - ((uint64_t)2ULL)); bool o262 = r261 > x263;
                                        if (o262) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t264 = r261;
                                        gm_closure t265 = t253;
                                        gm_node *ccx266 = t265.cx;
                                        void * t267 = t265.code;
                                        uint64_t t268;
                                        if (GM_PTR_TAGGED(t267)) {
                                            t268 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t267))(t255, t264);
                                        } else {
                                            t268 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t267)(t265.env, ccx266, NULL, t255, t264);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll239;
                                        }
                                        unsigned __int128 t269 = (unsigned __int128)t268;
                                        unsigned __int128 t270 = (unsigned __int128)(t252 | t269);
                                        uint8_t t271 = (t247 > t270);
                                        gm_l40 = t271;
                                    }
                                    uint8_t t272 = gm_l40;
                                    if (!t272) {
                                        goto gm_lb17;
                                    }
                                    {
                                        unsigned __int128 t273 = gm_l25;
                                        unsigned __int128 x276 = t273;
                                        unsigned __int128 r274 = (unsigned __int128)(x276 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o275 = r274 > x276;
                                        if (o275) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 60, 13);
                                        unsigned __int128 t277 = r274;
                                        gm_l25 = t277;
                                        unsigned __int128 t278 = gm_l26;
                                        unsigned __int128 t279 = gm_l21;
                                        unsigned __int128 r280; bool o281 = __builtin_add_overflow(t278, t279, &r280);
                                        if (o281) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 61, 13);
                                        unsigned __int128 t282 = r280;
                                        gm_l26 = t282;
                                        unsigned __int128 t283 = gm_l26;
                                        unsigned __int128 t284 = gm_l19;
                                        uint8_t t285 = (t283 >= t284);
                                        if (t285) {
                                            goto gm_lb17;
                                        }
                                    }
gm_lb19:;
                                }
                            }
                            goto gm_ls286;
gm_ll239:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb17; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb19; }
                            }
                            goto gm_ll190;
gm_ls286:;
gm_lb17:;
                        }
                        {
                            gm_l27 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l28 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l30 = ((uint64_t)0ULL);
                            uint64_t t287 = gm_l3;
                            gm_l29 = t287;
                            {
                                {
                                    uint64_t t289 = gm_l30;
                                    uint64_t t290 = gm_l29;
                                    uint8_t t291 = (t289 < t290);
                                    if (!t291) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t292 = (uint64_t)((uint64_t)t290 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t293 = gm_l23;
                                    uint64_t t294 = (uint64_t)((uint64_t)t292 + (uint64_t)t293);
                                    uint8_t t295 = (t294 >= t292);
                                    if (!t295) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t297 = (t294 < t296);
                                    if (!t297) {
                                        goto gm_lb30;
                                    }
                                    for (;;) {
                                        uint64_t t298 = gm_l30;
                                        uint64_t t299 = gm_l29;
                                        uint8_t t300 = (t298 < t299);
                                        if (!t300) {
                                            goto gm_lb20;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t301 = gm_l30;
                                                    gm_l31 = t301;
                                                    unsigned __int128 t302 = gm_l25;
                                                    void * t303 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t305 = gm_l31;
                                                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)t303) + (uintptr_t)t305 * 8));
                                                    unsigned __int128 t307 = (unsigned __int128)t306;
                                                    unsigned __int128 r308; bool o309 = __builtin_mul_overflow(t302, t307, &r308);
                                                    if (o309) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t310 = r308;
                                                    unsigned __int128 t311 = gm_l27;
                                                    unsigned __int128 r312; bool o313 = __builtin_add_overflow(t310, t311, &r312);
                                                    if (o313) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t314 = r312;
                                                    gm_l32 = t314;
                                                    unsigned __int128 t315 = gm_l32;
                                                    unsigned __int128 n316 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n316 >= 128) gm_trap_shift((uint64_t)n316, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                    unsigned __int128 t317 = (unsigned __int128)(t315 >> (int)n316);
                                                    gm_l27 = t317;
                                                    void * t318 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t320 = gm_l31;
                                                    uint64_t t321 = gm_l23;
                                                    uint64_t t322 = (uint64_t)((uint64_t)t320 + (uint64_t)t321);
                                                    uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)t318) + (uintptr_t)t322 * 8));
                                                    unsigned __int128 t324 = (unsigned __int128)t323;
                                                    unsigned __int128 t325 = gm_l19;
                                                    unsigned __int128 r326; bool o327 = __builtin_add_overflow(t324, t325, &r326);
                                                    if (o327) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t328 = r326;
                                                    unsigned __int128 t329 = gm_l32;
                                                    unsigned __int128 t330 = gm_l20;
                                                    unsigned __int128 t331 = (unsigned __int128)(t329 & t330);
                                                    unsigned __int128 x334 = t328;
                                                    unsigned __int128 r332 = (unsigned __int128)(x334 - t331); bool o333 = r332 > x334;
                                                    if (o333) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t335 = r332;
                                                    unsigned __int128 t336 = gm_l28;
                                                    unsigned __int128 x339 = t335;
                                                    unsigned __int128 r337 = (unsigned __int128)(x339 - t336); bool o338 = r337 > x339;
                                                    if (o338) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t340 = r337;
                                                    gm_l33 = t340;
                                                    void * t341 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t343 = gm_l31;
                                                    uint64_t t344 = gm_l23;
                                                    uint64_t t345 = (uint64_t)((uint64_t)t343 + (uint64_t)t344);
                                                    unsigned __int128 t346 = gm_l33;
                                                    uint64_t t347 = (uint64_t)t346;
                                                    GM_ST(uint64_t, (((uint8_t *)t341) + (uintptr_t)t345 * 8), t347);
                                                    unsigned __int128 t348 = gm_l33;
                                                    unsigned __int128 n349 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n349 >= 128) gm_trap_shift((uint64_t)n349, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                    unsigned __int128 t350 = (unsigned __int128)(t348 >> (int)n349);
                                                    unsigned __int128 x353 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                    unsigned __int128 r351 = (unsigned __int128)(x353 - t350); bool o352 = r351 > x353;
                                                    if (o352) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                    unsigned __int128 t354 = r351;
                                                    gm_l28 = t354;
                                                    goto gm_lb32;
                                                }
gm_lb33:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                            }
gm_lb32:;
                                        }
gm_lb31:;
                                        uint64_t t355 = gm_l30;
                                        uint64_t t356 = (uint64_t)((uint64_t)t355 + (uint64_t)((uint64_t)1ULL));
                                        gm_l30 = t356;
                                    }
                                }
gm_lb30:;
                                for (;;) {
                                    uint64_t t357 = gm_l30;
                                    uint64_t t358 = gm_l29;
                                    uint8_t t359 = (t357 < t358);
                                    if (!t359) {
                                        goto gm_lb20;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t360 = gm_l30;
                                                gm_l31 = t360;
                                                unsigned __int128 t361 = gm_l25;
                                                void * t362 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t364 = gm_l31;
                                                uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)t362) + (uintptr_t)t364 * 8));
                                                unsigned __int128 t366 = (unsigned __int128)t365;
                                                unsigned __int128 r367; bool o368 = __builtin_mul_overflow(t361, t366, &r367);
                                                if (o368) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t369 = r367;
                                                unsigned __int128 t370 = gm_l27;
                                                unsigned __int128 r371; bool o372 = __builtin_add_overflow(t369, t370, &r371);
                                                if (o372) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t373 = r371;
                                                gm_l32 = t373;
                                                unsigned __int128 t374 = gm_l32;
                                                unsigned __int128 n375 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n375 >= 128) gm_trap_shift((uint64_t)n375, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                unsigned __int128 t376 = (unsigned __int128)(t374 >> (int)n375);
                                                gm_l27 = t376;
                                                void * t377 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t379 = gm_l31;
                                                uint64_t t380 = gm_l23;
                                                uint64_t r381; bool o382 = __builtin_add_overflow(t379, t380, &r381);
                                                if (o382) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 25);
                                                uint64_t t383 = r381;
                                                if ((uintptr_t)t383 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t383, t378, gm_src8rkcvgj0m67m, 70, 23);
                                                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)t377) + (uintptr_t)t383 * 8));
                                                unsigned __int128 t385 = (unsigned __int128)t384;
                                                unsigned __int128 t386 = gm_l19;
                                                unsigned __int128 r387; bool o388 = __builtin_add_overflow(t385, t386, &r387);
                                                if (o388) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t389 = r387;
                                                unsigned __int128 t390 = gm_l32;
                                                unsigned __int128 t391 = gm_l20;
                                                unsigned __int128 t392 = (unsigned __int128)(t390 & t391);
                                                unsigned __int128 x395 = t389;
                                                unsigned __int128 r393 = (unsigned __int128)(x395 - t392); bool o394 = r393 > x395;
                                                if (o394) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t396 = r393;
                                                unsigned __int128 t397 = gm_l28;
                                                unsigned __int128 x400 = t396;
                                                unsigned __int128 r398 = (unsigned __int128)(x400 - t397); bool o399 = r398 > x400;
                                                if (o399) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t401 = r398;
                                                gm_l33 = t401;
                                                void * t402 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t404 = gm_l31;
                                                uint64_t t405 = gm_l23;
                                                uint64_t r406; bool o407 = __builtin_add_overflow(t404, t405, &r406);
                                                if (o407) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 71, 15);
                                                uint64_t t408 = r406;
                                                if ((uintptr_t)t408 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t408, t403, gm_src8rkcvgj0m67m, 71, 13);
                                                unsigned __int128 t409 = gm_l33;
                                                uint64_t t410 = (uint64_t)t409;
                                                GM_ST(uint64_t, (((uint8_t *)t402) + (uintptr_t)t408 * 8), t410);
                                                unsigned __int128 t411 = gm_l33;
                                                unsigned __int128 n412 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n412 >= 128) gm_trap_shift((uint64_t)n412, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                unsigned __int128 t413 = (unsigned __int128)(t411 >> (int)n412);
                                                unsigned __int128 x416 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                unsigned __int128 r414 = (unsigned __int128)(x416 - t413); bool o415 = r414 > x416;
                                                if (o415) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                unsigned __int128 t417 = r414;
                                                gm_l28 = t417;
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                        }
gm_lb23:;
                                    }
gm_lb22:;
                                    uint64_t t418 = gm_l30;
                                    uint64_t t419 = (uint64_t)((uint64_t)t418 + (uint64_t)((uint64_t)1ULL));
                                    gm_l30 = t419;
                                }
                            }
gm_lb20:;
                        }
                        {
                            void * t420 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t422 = gm_l23;
                            uint64_t t423 = gm_l3;
                            uint64_t r424; bool o425 = __builtin_add_overflow(t422, t423, &r424);
                            if (o425) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 21);
                            uint64_t t426 = r424;
                            if ((uintptr_t)t426 >= (uintptr_t)(t421)) gm_trap_index((uintptr_t)t426, t421, gm_src8rkcvgj0m67m, 74, 19);
                            uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)t420) + (uintptr_t)t426 * 8));
                            unsigned __int128 t428 = (unsigned __int128)t427;
                            unsigned __int128 t429 = gm_l19;
                            unsigned __int128 r430; bool o431 = __builtin_add_overflow(t428, t429, &r430);
                            if (o431) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t432 = r430;
                            unsigned __int128 t433 = gm_l27;
                            unsigned __int128 x436 = t432;
                            unsigned __int128 r434 = (unsigned __int128)(x436 - t433); bool o435 = r434 > x436;
                            if (o435) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t437 = r434;
                            unsigned __int128 t438 = gm_l28;
                            unsigned __int128 x441 = t437;
                            unsigned __int128 r439 = (unsigned __int128)(x441 - t438); bool o440 = r439 > x441;
                            if (o440) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t442 = r439;
                            gm_l34 = t442;
                            void * t443 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t445 = gm_l23;
                            uint64_t t446 = gm_l3;
                            uint64_t r447; bool o448 = __builtin_add_overflow(t445, t446, &r447);
                            if (o448) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 75, 11);
                            uint64_t t449 = r447;
                            if ((uintptr_t)t449 >= (uintptr_t)(t444)) gm_trap_index((uintptr_t)t449, t444, gm_src8rkcvgj0m67m, 75, 9);
                            unsigned __int128 t450 = gm_l34;
                            uint64_t t451 = (uint64_t)t450;
                            GM_ST(uint64_t, (((uint8_t *)t443) + (uintptr_t)t449 * 8), t451);
                            unsigned __int128 t452 = gm_l34;
                            unsigned __int128 n453 = (unsigned __int128)((uint64_t)64ULL);
                            if (n453 >= 128) gm_trap_shift((uint64_t)n453, "u128", gm_src8rkcvgj0m67m, 76, 17);
                            unsigned __int128 t454 = (unsigned __int128)(t452 >> (int)n453);
                            unsigned __int128 x457 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                            unsigned __int128 r455 = (unsigned __int128)(x457 - t454); bool o456 = r455 > x457;
                            if (o456) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 76, 12);
                            unsigned __int128 t458 = r455;
                            uint8_t t459 = (t458 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                            if (t459) {
                                unsigned __int128 t460 = gm_l25;
                                unsigned __int128 x463 = t460;
                                unsigned __int128 r461 = (unsigned __int128)(x463 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o462 = r461 > x463;
                                if (o462) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 78, 13);
                                unsigned __int128 t464 = r461;
                                gm_l25 = t464;
                                gm_l35 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                gm_l37 = ((uint64_t)0ULL);
                                uint64_t t465 = gm_l3;
                                gm_l36 = t465;
                                {
                                    {
                                        uint64_t t467 = gm_l37;
                                        uint64_t t468 = gm_l36;
                                        uint8_t t469 = (t467 < t468);
                                        if (!t469) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t470 = (uint64_t)((uint64_t)t468 - (uint64_t)((uint64_t)1ULL));
                                        uint64_t t471 = gm_l23;
                                        uint64_t t472 = (uint64_t)((uint64_t)t470 + (uint64_t)t471);
                                        uint8_t t473 = (t472 >= t470);
                                        if (!t473) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t475 = (t472 < t474);
                                        if (!t475) {
                                            goto gm_lb35;
                                        }
                                        for (;;) {
                                            uint64_t t476 = gm_l37;
                                            uint64_t t477 = gm_l36;
                                            uint8_t t478 = (t476 < t477);
                                            if (!t478) {
                                                goto gm_lb25;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t479 = gm_l37;
                                                        gm_l38 = t479;
                                                        void * t480 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t481 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t482 = gm_l38;
                                                        uint64_t t483 = gm_l23;
                                                        uint64_t t484 = (uint64_t)((uint64_t)t482 + (uint64_t)t483);
                                                        uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)t480) + (uintptr_t)t484 * 8));
                                                        unsigned __int128 t486 = (unsigned __int128)t485;
                                                        void * t487 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                        uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                        uint64_t t489 = gm_l38;
                                                        uint64_t t490 = GM_LD(uint64_t, (((uint8_t *)t487) + (uintptr_t)t489 * 8));
                                                        unsigned __int128 t491 = (unsigned __int128)t490;
                                                        unsigned __int128 r492; bool o493 = __builtin_add_overflow(t486, t491, &r492);
                                                        if (o493) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t494 = r492;
                                                        unsigned __int128 t495 = gm_l35;
                                                        unsigned __int128 r496; bool o497 = __builtin_add_overflow(t494, t495, &r496);
                                                        if (o497) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t498 = r496;
                                                        gm_l39 = t498;
                                                        void * t499 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t501 = gm_l38;
                                                        uint64_t t502 = gm_l23;
                                                        uint64_t t503 = (uint64_t)((uint64_t)t501 + (uint64_t)t502);
                                                        unsigned __int128 t504 = gm_l39;
                                                        uint64_t t505 = (uint64_t)t504;
                                                        GM_ST(uint64_t, (((uint8_t *)t499) + (uintptr_t)t503 * 8), t505);
                                                        unsigned __int128 t506 = gm_l39;
                                                        unsigned __int128 n507 = (unsigned __int128)((uint64_t)64ULL);
                                                        if (n507 >= 128) gm_trap_shift((uint64_t)n507, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                        unsigned __int128 t508 = (unsigned __int128)(t506 >> (int)n507);
                                                        gm_l35 = t508;
                                                        goto gm_lb37;
                                                    }
gm_lb38:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                                }
gm_lb37:;
                                            }
gm_lb36:;
                                            uint64_t t509 = gm_l37;
                                            uint64_t t510 = (uint64_t)((uint64_t)t509 + (uint64_t)((uint64_t)1ULL));
                                            gm_l37 = t510;
                                        }
                                    }
gm_lb35:;
                                    for (;;) {
                                        uint64_t t511 = gm_l37;
                                        uint64_t t512 = gm_l36;
                                        uint8_t t513 = (t511 < t512);
                                        if (!t513) {
                                            goto gm_lb25;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t514 = gm_l37;
                                                    gm_l38 = t514;
                                                    void * t515 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t517 = gm_l38;
                                                    uint64_t t518 = gm_l23;
                                                    uint64_t r519; bool o520 = __builtin_add_overflow(t517, t518, &r519);
                                                    if (o520) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 31);
                                                    uint64_t t521 = r519;
                                                    if ((uintptr_t)t521 >= (uintptr_t)(t516)) gm_trap_index((uintptr_t)t521, t516, gm_src8rkcvgj0m67m, 81, 29);
                                                    uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t515) + (uintptr_t)t521 * 8));
                                                    unsigned __int128 t523 = (unsigned __int128)t522;
                                                    void * t524 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t525 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t526 = gm_l38;
                                                    uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)t524) + (uintptr_t)t526 * 8));
                                                    unsigned __int128 t528 = (unsigned __int128)t527;
                                                    unsigned __int128 r529; bool o530 = __builtin_add_overflow(t523, t528, &r529);
                                                    if (o530) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t531 = r529;
                                                    unsigned __int128 t532 = gm_l35;
                                                    unsigned __int128 r533; bool o534 = __builtin_add_overflow(t531, t532, &r533);
                                                    if (o534) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t535 = r533;
                                                    gm_l39 = t535;
                                                    void * t536 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t538 = gm_l38;
                                                    uint64_t t539 = gm_l23;
                                                    uint64_t r540; bool o541 = __builtin_add_overflow(t538, t539, &r540);
                                                    if (o541) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 82, 19);
                                                    uint64_t t542 = r540;
                                                    if ((uintptr_t)t542 >= (uintptr_t)(t537)) gm_trap_index((uintptr_t)t542, t537, gm_src8rkcvgj0m67m, 82, 17);
                                                    unsigned __int128 t543 = gm_l39;
                                                    uint64_t t544 = (uint64_t)t543;
                                                    GM_ST(uint64_t, (((uint8_t *)t536) + (uintptr_t)t542 * 8), t544);
                                                    unsigned __int128 t545 = gm_l39;
                                                    unsigned __int128 n546 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n546 >= 128) gm_trap_shift((uint64_t)n546, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                    unsigned __int128 t547 = (unsigned __int128)(t545 >> (int)n546);
                                                    gm_l35 = t547;
                                                    goto gm_lb28;
                                                }
gm_lb29:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                            }
gm_lb28:;
                                        }
gm_lb27:;
                                        uint64_t t548 = gm_l37;
                                        uint64_t t549 = (uint64_t)((uint64_t)t548 + (uint64_t)((uint64_t)1ULL));
                                        gm_l37 = t549;
                                    }
                                }
gm_lb25:;
                                void * t550 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t551 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t552 = gm_l23;
                                uint64_t t553 = gm_l3;
                                uint64_t r554; bool o555 = __builtin_add_overflow(t552, t553, &r554);
                                if (o555) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 15);
                                uint64_t t556 = r554;
                                if ((uintptr_t)t556 >= (uintptr_t)(t551)) gm_trap_index((uintptr_t)t556, t551, gm_src8rkcvgj0m67m, 85, 13);
                                void * t557 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t558 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t559 = gm_l23;
                                uint64_t t560 = gm_l3;
                                uint64_t r561; bool o562 = __builtin_add_overflow(t559, t560, &r561);
                                if (o562) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 26);
                                uint64_t t563 = r561;
                                if ((uintptr_t)t563 >= (uintptr_t)(t558)) gm_trap_index((uintptr_t)t563, t558, gm_src8rkcvgj0m67m, 85, 24);
                                uint64_t t564 = GM_LD(uint64_t, (((uint8_t *)t557) + (uintptr_t)t563 * 8));
                                unsigned __int128 t565 = gm_l35;
                                uint64_t t566 = (uint64_t)t565;
                                uint64_t t567 = (uint64_t)((uint64_t)t564 + (uint64_t)t566);
                                GM_ST(uint64_t, (((uint8_t *)t550) + (uintptr_t)t556 * 8), t567);
                            }
                        }
                        {
                            void * t568 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t569 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t570 = gm_l23;
                            if ((uintptr_t)t570 >= (uintptr_t)(t569)) gm_trap_index((uintptr_t)t570, t569, gm_src8rkcvgj0m67m, 87, 9);
                            unsigned __int128 t571 = gm_l25;
                            uint64_t t572 = (uint64_t)t571;
                            GM_ST(uint64_t, (((uint8_t *)t568) + (uintptr_t)t570 * 8), t572);
                        }
                    }
gm_lb16:;
                }
            }
        }
        goto gm_ls573;
gm_ll190:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb14; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        }
        goto gm_lad;
gm_ls573:;
gm_lb14:;
    }
    {
        void * t574 = gm_l0;
        uint64_t t575 = gm_l3;
        gm_f_truncate_ab8ltaf(t574, t575);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_divrem_mag_j637r0g F;
    void * gm_l0; /* u */
    gm_b16_8 gm_l1; /* b */
    void * gm_l2; /* q */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* qs */
    gm_b16_8 gm_l7; /* l */
    unsigned __int128 gm_l8; /* d */
    unsigned __int128 gm_l9; /* rem */
    uint64_t gm_l10; /* i */
    unsigned __int128 gm_l11; /* cur */
    uint64_t gm_l12; /* m */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l15; /* l */
    gm_b16_8 gm_l16; /* qs */
    gm_closure gm_l18; /* up */
    unsigned __int128 gm_l19; /* base */
    unsigned __int128 gm_l20; /* mask */
    unsigned __int128 gm_l21; /* vtop */
    unsigned __int128 gm_l22; /* vnext */
    uint64_t gm_l23; /* j */
    unsigned __int128 gm_l24; /* num */
    unsigned __int128 gm_l25; /* qhat */
    unsigned __int128 gm_l26; /* rhat */
    unsigned __int128 gm_l27; /* carry */
    unsigned __int128 gm_l28; /* borrow */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    unsigned __int128 gm_l32; /* p */
    unsigned __int128 gm_l33; /* t */
    unsigned __int128 gm_l34; /* t */
    unsigned __int128 gm_l35; /* c */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* i */
    unsigned __int128 gm_l39; /* sum */
    GM_STACK_CHECK(&F, 4599u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l40;
    {
        void * t41 = gm_l2;
        gm_f_clear_1tf0nio(t41);
        void * t42 = gm_l0;
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_b16_8 t45 = gm_l1;
        int32_t t46 = gm_f_mag_cmp_4n5ua3o(t44, t45);
        uint8_t t47 = (t46 < ((int32_t)0LL));
        if (t47) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t48;
        uint64_t t49 = gm_l3;
        uint8_t t50 = ((t49 == ((uint64_t)1ULL)));
        if (t50) {
            void * t51 = gm_l2;
            void * t52 = gm_l0;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t52) + 8));
            gm_b0_1 t54 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t51, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = ((uint64_t)0ULL);
            void * t55 = gm_l0;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
            gm_l4 = t56;
            {
                for (;;) {
                    uint64_t t58 = gm_l5;
                    uint64_t t59 = gm_l4;
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                void * t61 = gm_l2;
                                gm_b0_1 t62 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t61, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll57;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 18, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t63 = gm_l5;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t64;
                }
            }
            goto gm_ls65;
gm_ll57:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            }
            goto gm_lad;
gm_ls65:;
gm_lb1:;
            void * t66 = gm_l2;
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
            gm_l6 = t67;
            void * t68 = gm_l0;
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)t68));
            gm_l7 = t69;
            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t71, gm_src8rkcvgj0m67m, 21, 19);
            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t70) + (uintptr_t)((uint64_t)0ULL) * 8));
            unsigned __int128 t73 = (unsigned __int128)t72;
            gm_l8 = t73;
            gm_l9 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            gm_l10 = t74;
            {
                for (;;) {
                    uint64_t t76 = gm_l10;
                    uint8_t t77 = (t76 > ((uint64_t)0ULL));
                    if (!t77) {
                        goto gm_lb6;
                    }
                    {
                        uint64_t t78 = gm_l10;
                        uint64_t x81 = t78;
                        uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                        if (o80) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 25, 13);
                        uint64_t t82 = r79;
                        gm_l10 = t82;
                        unsigned __int128 t83 = gm_l9;
                        unsigned __int128 n84 = (unsigned __int128)((uint64_t)64ULL);
                        if (n84 >= 128) gm_trap_shift((uint64_t)n84, "u128", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 r85 = (unsigned __int128)((unsigned __int128)t83 << (int)n84);
                        bool o86 = (unsigned __int128)(r85 >> (int)n84) != t83;
                        if (o86) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 t87 = r85;
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t90 = gm_l10;
                        if ((uintptr_t)t90 >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)t90, t89, gm_src8rkcvgj0m67m, 26, 39);
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t88) + (uintptr_t)t90 * 8));
                        unsigned __int128 t92 = (unsigned __int128)t91;
                        unsigned __int128 t93 = (unsigned __int128)(t87 | t92);
                        gm_l11 = t93;
                        void * t94 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t96 = gm_l10;
                        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src8rkcvgj0m67m, 27, 13);
                        unsigned __int128 t97 = gm_l11;
                        unsigned __int128 t98 = gm_l8;
                        if (t98 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 27, 22);
                        unsigned __int128 t99 = (unsigned __int128)(t97 / t98);
                        uint64_t t100 = (uint64_t)t99;
                        GM_ST(uint64_t, (((uint8_t *)t94) + (uintptr_t)t96 * 8), t100);
                        unsigned __int128 t101 = gm_l11;
                        unsigned __int128 t102 = gm_l8;
                        if (t102 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 28, 19);
                        unsigned __int128 t103 = (unsigned __int128)(t101 % t102);
                        gm_l9 = t103;
                    }
gm_lb8:;
                }
            }
gm_lb6:;
            void * t104 = gm_l0;
            gm_f_clear_1tf0nio(t104);
            unsigned __int128 t105 = gm_l9;
            uint8_t t106 = (t105 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (t106) {
                void * t107 = gm_l0;
                unsigned __int128 t108 = gm_l9;
                uint64_t t109 = (uint64_t)t108;
                gm_b0_1 t110 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t107, t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        void * t111 = gm_l0;
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t111) + 8));
        uint64_t t113 = gm_l3;
        uint64_t x116 = t112;
        uint64_t r114 = (uint64_t)(x116 - t113); bool o115 = r114 > x116;
        if (o115) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 34, 10);
        uint64_t t117 = r114;
        gm_l12 = t117;
        void * t118 = gm_l2;
        uint64_t t119 = gm_l12;
        uint64_t r120; bool o121 = __builtin_add_overflow(t119, ((uint64_t)1ULL), &r120);
        if (o121) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 35, 15);
        uint64_t t122 = r120;
        gm_b0_1 t123 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t118, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        uint64_t t124 = gm_l12;
        uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
        if (o126) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 36, 17);
        uint64_t t127 = r125;
        gm_l13 = t127;
        {
            for (;;) {
                uint64_t t129 = gm_l14;
                uint64_t t130 = gm_l13;
                uint8_t t131 = (t129 < t130);
                if (!t131) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            void * t132 = gm_l2;
                            gm_b0_1 t133 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t132, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_ll128;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 36, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t134 = gm_l14;
                uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t135;
            }
        }
        goto gm_ls136;
gm_ll128:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb9; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb11; }
        }
        goto gm_lad;
gm_ls136:;
gm_lb9:;
        void * t137 = gm_l0;
        gm_b0_1 t138 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t137, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t139 = gm_l0;
        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)t139));
        gm_l15 = t140;
        void * t141 = gm_l2;
        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)t141));
        gm_l16 = t142;
        void * t143 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t145 = gm_l3;
        uint64_t x148 = t145;
        uint64_t r146 = (uint64_t)(x148 - ((uint64_t)1ULL)); bool o147 = r146 > x148;
        if (o147) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 42, 17);
        uint64_t t149 = r146;
        if ((uintptr_t)t149 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t149, t144, gm_src8rkcvgj0m67m, 42, 15);
        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)t143) + (uintptr_t)t149 * 8));
        uint32_t t151 = (uint32_t)gm_clz(((unsigned __int128)(uint64_t)(t150) & (((unsigned __int128)1 << 64) - 1)), 64);
        F.l17 = t151;
        gm_closure t152 = ((gm_closure){(void *)gm_f_up_74o3d23, (void *)&F.h, cx});
        gm_l18 = t152;
        unsigned __int128 n153 = (unsigned __int128)((uint64_t)64ULL);
        if (n153 >= 128) gm_trap_shift((uint64_t)n153, "u128", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 r154 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n153);
        bool o155 = (unsigned __int128)(r154 >> (int)n153) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o155) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 t156 = r154;
        gm_l19 = t156;
        unsigned __int128 t157 = gm_l19;
        unsigned __int128 x160 = t157;
        unsigned __int128 r158 = (unsigned __int128)(x160 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o159 = r158 > x160;
        if (o159) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 50, 13);
        unsigned __int128 t161 = r158;
        gm_l20 = t161;
        gm_closure t162 = gm_l18;
        gm_b16_8 t163 = gm_l1;
        uint64_t t164 = gm_l3;
        uint64_t x167 = t164;
        uint64_t r165 = (uint64_t)(x167 - ((uint64_t)1ULL)); bool o166 = r165 > x167;
        if (o166) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 51, 24);
        uint64_t t168 = r165;
        gm_closure t169 = t162;
        gm_node *ccx170 = t169.cx;
        void * t171 = t169.code;
        uint64_t t172;
        if (GM_PTR_TAGGED(t171)) {
            t172 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t171))(t163, t168);
        } else {
            t172 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t171)(t169.env, ccx170, NULL, t163, t168);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t173 = (unsigned __int128)t172;
        gm_l21 = t173;
        gm_closure t174 = gm_l18;
        gm_b16_8 t175 = gm_l1;
        uint64_t t176 = gm_l3;
        uint64_t x179 = t176;
        uint64_t r177 = (uint64_t)(x179 - ((uint64_t)2ULL)); bool o178 = r177 > x179;
        if (o178) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 52, 25);
        uint64_t t180 = r177;
        gm_closure t181 = t174;
        gm_node *ccx182 = t181.cx;
        void * t183 = t181.code;
        uint64_t t184;
        if (GM_PTR_TAGGED(t183)) {
            t184 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t183))(t175, t180);
        } else {
            t184 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t183)(t181.env, ccx182, NULL, t175, t180);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t185 = (unsigned __int128)t184;
        gm_l22 = t185;
    }
    {
        uint64_t t186 = gm_l12;
        uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
        if (o188) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 53, 10);
        uint64_t t189 = r187;
        gm_l23 = t189;
        {
            for (;;) {
                {
                    uint64_t t191 = gm_l23;
                    uint8_t t192 = (t191 > ((uint64_t)0ULL));
                    if (!t192) {
                        goto gm_lb14;
                    }
                    {
                        {
                            uint64_t t193 = gm_l23;
                            uint64_t x196 = t193;
                            uint64_t r194 = (uint64_t)(x196 - ((uint64_t)1ULL)); bool o195 = r194 > x196;
                            if (o195) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 55, 9);
                            uint64_t t197 = r194;
                            gm_l23 = t197;
                            gm_closure t198 = gm_l18;
                            gm_b16_8 t199 = gm_l15;
                            gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                            uint64_t t201 = gm_l23;
                            uint64_t t202 = gm_l3;
                            uint64_t r203; bool o204 = __builtin_add_overflow(t201, t202, &r203);
                            if (o204) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 28);
                            uint64_t t205 = r203;
                            gm_closure t206 = t198;
                            gm_node *ccx207 = t206.cx;
                            void * t208 = t206.code;
                            uint64_t t209;
                            if (GM_PTR_TAGGED(t208)) {
                                t209 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t208))(t200, t205);
                            } else {
                                t209 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t208)(t206.env, ccx207, NULL, t200, t205);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t210 = (unsigned __int128)t209;
                            unsigned __int128 n211 = (unsigned __int128)((uint64_t)64ULL);
                            if (n211 >= 128) gm_trap_shift((uint64_t)n211, "u128", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 r212 = (unsigned __int128)((unsigned __int128)t210 << (int)n211);
                            bool o213 = (unsigned __int128)(r212 >> (int)n211) != t210;
                            if (o213) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 t214 = r212;
                            gm_closure t215 = gm_l18;
                            gm_b16_8 t216 = gm_l15;
                            gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                            uint64_t t218 = gm_l23;
                            uint64_t t219 = gm_l3;
                            uint64_t r220; bool o221 = __builtin_add_overflow(t218, t219, &r220);
                            if (o221) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t222 = r220;
                            uint64_t x225 = t222;
                            uint64_t r223 = (uint64_t)(x225 - ((uint64_t)1ULL)); bool o224 = r223 > x225;
                            if (o224) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t226 = r223;
                            gm_closure t227 = t215;
                            gm_node *ccx228 = t227.cx;
                            void * t229 = t227.code;
                            uint64_t t230;
                            if (GM_PTR_TAGGED(t229)) {
                                t230 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t229))(t217, t226);
                            } else {
                                t230 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t229)(t227.env, ccx228, NULL, t217, t226);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t231 = (unsigned __int128)t230;
                            unsigned __int128 t232 = (unsigned __int128)(t214 | t231);
                            gm_l24 = t232;
                            unsigned __int128 t233 = gm_l24;
                            unsigned __int128 t234 = gm_l21;
                            if (t234 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 57, 17);
                            unsigned __int128 t235 = (unsigned __int128)(t233 / t234);
                            gm_l25 = t235;
                            unsigned __int128 t236 = gm_l24;
                            unsigned __int128 t237 = gm_l21;
                            if (t237 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 58, 17);
                            unsigned __int128 t238 = (unsigned __int128)(t236 % t237);
                            gm_l26 = t238;
                            {
                                for (;;) {
                                    unsigned __int128 t240 = gm_l25;
                                    unsigned __int128 t241 = gm_l19;
                                    uint8_t t242 = (t240 >= t241);
                                    if (t242) {
                                        gm_l40 = ((uint8_t)1);
                                    } else {
                                        unsigned __int128 t243 = gm_l25;
                                        unsigned __int128 t244 = gm_l22;
                                        unsigned __int128 r245; bool o246 = __builtin_mul_overflow(t243, t244, &r245);
                                        if (o246) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 59, 31);
                                        unsigned __int128 t247 = r245;
                                        unsigned __int128 t248 = gm_l26;
                                        unsigned __int128 n249 = (unsigned __int128)((uint64_t)64ULL);
                                        if (n249 >= 128) gm_trap_shift((uint64_t)n249, "u128", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 r250 = (unsigned __int128)((unsigned __int128)t248 << (int)n249);
                                        bool o251 = (unsigned __int128)(r250 >> (int)n249) != t248;
                                        if (o251) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 t252 = r250;
                                        gm_closure t253 = gm_l18;
                                        gm_b16_8 t254 = gm_l15;
                                        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&t254));
                                        uint64_t t256 = gm_l23;
                                        uint64_t t257 = gm_l3;
                                        uint64_t r258; bool o259 = __builtin_add_overflow(t256, t257, &r258);
                                        if (o259) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t260 = r258;
                                        uint64_t x263 = t260;
                                        uint64_t r261 = (uint64_t)(x263 - ((uint64_t)2ULL)); bool o262 = r261 > x263;
                                        if (o262) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t264 = r261;
                                        gm_closure t265 = t253;
                                        gm_node *ccx266 = t265.cx;
                                        void * t267 = t265.code;
                                        uint64_t t268;
                                        if (GM_PTR_TAGGED(t267)) {
                                            t268 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t267))(t255, t264);
                                        } else {
                                            t268 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t267)(t265.env, ccx266, NULL, t255, t264);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll239;
                                        }
                                        unsigned __int128 t269 = (unsigned __int128)t268;
                                        unsigned __int128 t270 = (unsigned __int128)(t252 | t269);
                                        uint8_t t271 = (t247 > t270);
                                        gm_l40 = t271;
                                    }
                                    uint8_t t272 = gm_l40;
                                    if (!t272) {
                                        goto gm_lb17;
                                    }
                                    {
                                        unsigned __int128 t273 = gm_l25;
                                        unsigned __int128 x276 = t273;
                                        unsigned __int128 r274 = (unsigned __int128)(x276 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o275 = r274 > x276;
                                        if (o275) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 60, 13);
                                        unsigned __int128 t277 = r274;
                                        gm_l25 = t277;
                                        unsigned __int128 t278 = gm_l26;
                                        unsigned __int128 t279 = gm_l21;
                                        unsigned __int128 r280; bool o281 = __builtin_add_overflow(t278, t279, &r280);
                                        if (o281) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 61, 13);
                                        unsigned __int128 t282 = r280;
                                        gm_l26 = t282;
                                        unsigned __int128 t283 = gm_l26;
                                        unsigned __int128 t284 = gm_l19;
                                        uint8_t t285 = (t283 >= t284);
                                        if (t285) {
                                            goto gm_lb17;
                                        }
                                    }
gm_lb19:;
                                }
                            }
                            goto gm_ls286;
gm_ll239:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb17; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb19; }
                            }
                            goto gm_ll190;
gm_ls286:;
gm_lb17:;
                        }
                        {
                            gm_l27 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l28 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l30 = ((uint64_t)0ULL);
                            uint64_t t287 = gm_l3;
                            gm_l29 = t287;
                            {
                                {
                                    uint64_t t289 = gm_l30;
                                    uint64_t t290 = gm_l29;
                                    uint8_t t291 = (t289 < t290);
                                    if (!t291) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t292 = (uint64_t)((uint64_t)t290 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t293 = gm_l23;
                                    uint64_t t294 = (uint64_t)((uint64_t)t292 + (uint64_t)t293);
                                    uint8_t t295 = (t294 >= t292);
                                    if (!t295) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t297 = (t294 < t296);
                                    if (!t297) {
                                        goto gm_lb30;
                                    }
                                    for (;;) {
                                        uint64_t t298 = gm_l30;
                                        uint64_t t299 = gm_l29;
                                        uint8_t t300 = (t298 < t299);
                                        if (!t300) {
                                            goto gm_lb20;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t301 = gm_l30;
                                                    gm_l31 = t301;
                                                    unsigned __int128 t302 = gm_l25;
                                                    void * t303 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t305 = gm_l31;
                                                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)t303) + (uintptr_t)t305 * 8));
                                                    unsigned __int128 t307 = (unsigned __int128)t306;
                                                    unsigned __int128 r308; bool o309 = __builtin_mul_overflow(t302, t307, &r308);
                                                    if (o309) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t310 = r308;
                                                    unsigned __int128 t311 = gm_l27;
                                                    unsigned __int128 r312; bool o313 = __builtin_add_overflow(t310, t311, &r312);
                                                    if (o313) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t314 = r312;
                                                    gm_l32 = t314;
                                                    unsigned __int128 t315 = gm_l32;
                                                    unsigned __int128 n316 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n316 >= 128) gm_trap_shift((uint64_t)n316, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                    unsigned __int128 t317 = (unsigned __int128)(t315 >> (int)n316);
                                                    gm_l27 = t317;
                                                    void * t318 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t320 = gm_l31;
                                                    uint64_t t321 = gm_l23;
                                                    uint64_t t322 = (uint64_t)((uint64_t)t320 + (uint64_t)t321);
                                                    uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)t318) + (uintptr_t)t322 * 8));
                                                    unsigned __int128 t324 = (unsigned __int128)t323;
                                                    unsigned __int128 t325 = gm_l19;
                                                    unsigned __int128 r326; bool o327 = __builtin_add_overflow(t324, t325, &r326);
                                                    if (o327) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t328 = r326;
                                                    unsigned __int128 t329 = gm_l32;
                                                    unsigned __int128 t330 = gm_l20;
                                                    unsigned __int128 t331 = (unsigned __int128)(t329 & t330);
                                                    unsigned __int128 x334 = t328;
                                                    unsigned __int128 r332 = (unsigned __int128)(x334 - t331); bool o333 = r332 > x334;
                                                    if (o333) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t335 = r332;
                                                    unsigned __int128 t336 = gm_l28;
                                                    unsigned __int128 x339 = t335;
                                                    unsigned __int128 r337 = (unsigned __int128)(x339 - t336); bool o338 = r337 > x339;
                                                    if (o338) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t340 = r337;
                                                    gm_l33 = t340;
                                                    void * t341 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t343 = gm_l31;
                                                    uint64_t t344 = gm_l23;
                                                    uint64_t t345 = (uint64_t)((uint64_t)t343 + (uint64_t)t344);
                                                    unsigned __int128 t346 = gm_l33;
                                                    uint64_t t347 = (uint64_t)t346;
                                                    GM_ST(uint64_t, (((uint8_t *)t341) + (uintptr_t)t345 * 8), t347);
                                                    unsigned __int128 t348 = gm_l33;
                                                    unsigned __int128 n349 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n349 >= 128) gm_trap_shift((uint64_t)n349, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                    unsigned __int128 t350 = (unsigned __int128)(t348 >> (int)n349);
                                                    unsigned __int128 x353 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                    unsigned __int128 r351 = (unsigned __int128)(x353 - t350); bool o352 = r351 > x353;
                                                    if (o352) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                    unsigned __int128 t354 = r351;
                                                    gm_l28 = t354;
                                                    goto gm_lb32;
                                                }
gm_lb33:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                            }
gm_lb32:;
                                        }
gm_lb31:;
                                        uint64_t t355 = gm_l30;
                                        uint64_t t356 = (uint64_t)((uint64_t)t355 + (uint64_t)((uint64_t)1ULL));
                                        gm_l30 = t356;
                                    }
                                }
gm_lb30:;
                                for (;;) {
                                    uint64_t t357 = gm_l30;
                                    uint64_t t358 = gm_l29;
                                    uint8_t t359 = (t357 < t358);
                                    if (!t359) {
                                        goto gm_lb20;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t360 = gm_l30;
                                                gm_l31 = t360;
                                                unsigned __int128 t361 = gm_l25;
                                                void * t362 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t364 = gm_l31;
                                                uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)t362) + (uintptr_t)t364 * 8));
                                                unsigned __int128 t366 = (unsigned __int128)t365;
                                                unsigned __int128 r367; bool o368 = __builtin_mul_overflow(t361, t366, &r367);
                                                if (o368) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t369 = r367;
                                                unsigned __int128 t370 = gm_l27;
                                                unsigned __int128 r371; bool o372 = __builtin_add_overflow(t369, t370, &r371);
                                                if (o372) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t373 = r371;
                                                gm_l32 = t373;
                                                unsigned __int128 t374 = gm_l32;
                                                unsigned __int128 n375 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n375 >= 128) gm_trap_shift((uint64_t)n375, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                unsigned __int128 t376 = (unsigned __int128)(t374 >> (int)n375);
                                                gm_l27 = t376;
                                                void * t377 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t379 = gm_l31;
                                                uint64_t t380 = gm_l23;
                                                uint64_t r381; bool o382 = __builtin_add_overflow(t379, t380, &r381);
                                                if (o382) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 25);
                                                uint64_t t383 = r381;
                                                if ((uintptr_t)t383 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t383, t378, gm_src8rkcvgj0m67m, 70, 23);
                                                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)t377) + (uintptr_t)t383 * 8));
                                                unsigned __int128 t385 = (unsigned __int128)t384;
                                                unsigned __int128 t386 = gm_l19;
                                                unsigned __int128 r387; bool o388 = __builtin_add_overflow(t385, t386, &r387);
                                                if (o388) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t389 = r387;
                                                unsigned __int128 t390 = gm_l32;
                                                unsigned __int128 t391 = gm_l20;
                                                unsigned __int128 t392 = (unsigned __int128)(t390 & t391);
                                                unsigned __int128 x395 = t389;
                                                unsigned __int128 r393 = (unsigned __int128)(x395 - t392); bool o394 = r393 > x395;
                                                if (o394) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t396 = r393;
                                                unsigned __int128 t397 = gm_l28;
                                                unsigned __int128 x400 = t396;
                                                unsigned __int128 r398 = (unsigned __int128)(x400 - t397); bool o399 = r398 > x400;
                                                if (o399) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t401 = r398;
                                                gm_l33 = t401;
                                                void * t402 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t404 = gm_l31;
                                                uint64_t t405 = gm_l23;
                                                uint64_t r406; bool o407 = __builtin_add_overflow(t404, t405, &r406);
                                                if (o407) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 71, 15);
                                                uint64_t t408 = r406;
                                                if ((uintptr_t)t408 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t408, t403, gm_src8rkcvgj0m67m, 71, 13);
                                                unsigned __int128 t409 = gm_l33;
                                                uint64_t t410 = (uint64_t)t409;
                                                GM_ST(uint64_t, (((uint8_t *)t402) + (uintptr_t)t408 * 8), t410);
                                                unsigned __int128 t411 = gm_l33;
                                                unsigned __int128 n412 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n412 >= 128) gm_trap_shift((uint64_t)n412, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                unsigned __int128 t413 = (unsigned __int128)(t411 >> (int)n412);
                                                unsigned __int128 x416 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                unsigned __int128 r414 = (unsigned __int128)(x416 - t413); bool o415 = r414 > x416;
                                                if (o415) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                unsigned __int128 t417 = r414;
                                                gm_l28 = t417;
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                        }
gm_lb23:;
                                    }
gm_lb22:;
                                    uint64_t t418 = gm_l30;
                                    uint64_t t419 = (uint64_t)((uint64_t)t418 + (uint64_t)((uint64_t)1ULL));
                                    gm_l30 = t419;
                                }
                            }
gm_lb20:;
                        }
                        {
                            void * t420 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t422 = gm_l23;
                            uint64_t t423 = gm_l3;
                            uint64_t r424; bool o425 = __builtin_add_overflow(t422, t423, &r424);
                            if (o425) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 21);
                            uint64_t t426 = r424;
                            if ((uintptr_t)t426 >= (uintptr_t)(t421)) gm_trap_index((uintptr_t)t426, t421, gm_src8rkcvgj0m67m, 74, 19);
                            uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)t420) + (uintptr_t)t426 * 8));
                            unsigned __int128 t428 = (unsigned __int128)t427;
                            unsigned __int128 t429 = gm_l19;
                            unsigned __int128 r430; bool o431 = __builtin_add_overflow(t428, t429, &r430);
                            if (o431) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t432 = r430;
                            unsigned __int128 t433 = gm_l27;
                            unsigned __int128 x436 = t432;
                            unsigned __int128 r434 = (unsigned __int128)(x436 - t433); bool o435 = r434 > x436;
                            if (o435) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t437 = r434;
                            unsigned __int128 t438 = gm_l28;
                            unsigned __int128 x441 = t437;
                            unsigned __int128 r439 = (unsigned __int128)(x441 - t438); bool o440 = r439 > x441;
                            if (o440) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t442 = r439;
                            gm_l34 = t442;
                            void * t443 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t445 = gm_l23;
                            uint64_t t446 = gm_l3;
                            uint64_t r447; bool o448 = __builtin_add_overflow(t445, t446, &r447);
                            if (o448) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 75, 11);
                            uint64_t t449 = r447;
                            if ((uintptr_t)t449 >= (uintptr_t)(t444)) gm_trap_index((uintptr_t)t449, t444, gm_src8rkcvgj0m67m, 75, 9);
                            unsigned __int128 t450 = gm_l34;
                            uint64_t t451 = (uint64_t)t450;
                            GM_ST(uint64_t, (((uint8_t *)t443) + (uintptr_t)t449 * 8), t451);
                            unsigned __int128 t452 = gm_l34;
                            unsigned __int128 n453 = (unsigned __int128)((uint64_t)64ULL);
                            if (n453 >= 128) gm_trap_shift((uint64_t)n453, "u128", gm_src8rkcvgj0m67m, 76, 17);
                            unsigned __int128 t454 = (unsigned __int128)(t452 >> (int)n453);
                            unsigned __int128 x457 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                            unsigned __int128 r455 = (unsigned __int128)(x457 - t454); bool o456 = r455 > x457;
                            if (o456) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 76, 12);
                            unsigned __int128 t458 = r455;
                            uint8_t t459 = (t458 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                            if (t459) {
                                unsigned __int128 t460 = gm_l25;
                                unsigned __int128 x463 = t460;
                                unsigned __int128 r461 = (unsigned __int128)(x463 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o462 = r461 > x463;
                                if (o462) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 78, 13);
                                unsigned __int128 t464 = r461;
                                gm_l25 = t464;
                                gm_l35 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                gm_l37 = ((uint64_t)0ULL);
                                uint64_t t465 = gm_l3;
                                gm_l36 = t465;
                                {
                                    {
                                        uint64_t t467 = gm_l37;
                                        uint64_t t468 = gm_l36;
                                        uint8_t t469 = (t467 < t468);
                                        if (!t469) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t470 = (uint64_t)((uint64_t)t468 - (uint64_t)((uint64_t)1ULL));
                                        uint64_t t471 = gm_l23;
                                        uint64_t t472 = (uint64_t)((uint64_t)t470 + (uint64_t)t471);
                                        uint8_t t473 = (t472 >= t470);
                                        if (!t473) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t475 = (t472 < t474);
                                        if (!t475) {
                                            goto gm_lb35;
                                        }
                                        for (;;) {
                                            uint64_t t476 = gm_l37;
                                            uint64_t t477 = gm_l36;
                                            uint8_t t478 = (t476 < t477);
                                            if (!t478) {
                                                goto gm_lb25;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t479 = gm_l37;
                                                        gm_l38 = t479;
                                                        void * t480 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t481 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t482 = gm_l38;
                                                        uint64_t t483 = gm_l23;
                                                        uint64_t t484 = (uint64_t)((uint64_t)t482 + (uint64_t)t483);
                                                        uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)t480) + (uintptr_t)t484 * 8));
                                                        unsigned __int128 t486 = (unsigned __int128)t485;
                                                        void * t487 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                        uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                        uint64_t t489 = gm_l38;
                                                        uint64_t t490 = GM_LD(uint64_t, (((uint8_t *)t487) + (uintptr_t)t489 * 8));
                                                        unsigned __int128 t491 = (unsigned __int128)t490;
                                                        unsigned __int128 r492; bool o493 = __builtin_add_overflow(t486, t491, &r492);
                                                        if (o493) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t494 = r492;
                                                        unsigned __int128 t495 = gm_l35;
                                                        unsigned __int128 r496; bool o497 = __builtin_add_overflow(t494, t495, &r496);
                                                        if (o497) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t498 = r496;
                                                        gm_l39 = t498;
                                                        void * t499 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t501 = gm_l38;
                                                        uint64_t t502 = gm_l23;
                                                        uint64_t t503 = (uint64_t)((uint64_t)t501 + (uint64_t)t502);
                                                        unsigned __int128 t504 = gm_l39;
                                                        uint64_t t505 = (uint64_t)t504;
                                                        GM_ST(uint64_t, (((uint8_t *)t499) + (uintptr_t)t503 * 8), t505);
                                                        unsigned __int128 t506 = gm_l39;
                                                        unsigned __int128 n507 = (unsigned __int128)((uint64_t)64ULL);
                                                        if (n507 >= 128) gm_trap_shift((uint64_t)n507, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                        unsigned __int128 t508 = (unsigned __int128)(t506 >> (int)n507);
                                                        gm_l35 = t508;
                                                        goto gm_lb37;
                                                    }
gm_lb38:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                                }
gm_lb37:;
                                            }
gm_lb36:;
                                            uint64_t t509 = gm_l37;
                                            uint64_t t510 = (uint64_t)((uint64_t)t509 + (uint64_t)((uint64_t)1ULL));
                                            gm_l37 = t510;
                                        }
                                    }
gm_lb35:;
                                    for (;;) {
                                        uint64_t t511 = gm_l37;
                                        uint64_t t512 = gm_l36;
                                        uint8_t t513 = (t511 < t512);
                                        if (!t513) {
                                            goto gm_lb25;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t514 = gm_l37;
                                                    gm_l38 = t514;
                                                    void * t515 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t517 = gm_l38;
                                                    uint64_t t518 = gm_l23;
                                                    uint64_t r519; bool o520 = __builtin_add_overflow(t517, t518, &r519);
                                                    if (o520) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 31);
                                                    uint64_t t521 = r519;
                                                    if ((uintptr_t)t521 >= (uintptr_t)(t516)) gm_trap_index((uintptr_t)t521, t516, gm_src8rkcvgj0m67m, 81, 29);
                                                    uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t515) + (uintptr_t)t521 * 8));
                                                    unsigned __int128 t523 = (unsigned __int128)t522;
                                                    void * t524 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t525 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t526 = gm_l38;
                                                    uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)t524) + (uintptr_t)t526 * 8));
                                                    unsigned __int128 t528 = (unsigned __int128)t527;
                                                    unsigned __int128 r529; bool o530 = __builtin_add_overflow(t523, t528, &r529);
                                                    if (o530) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t531 = r529;
                                                    unsigned __int128 t532 = gm_l35;
                                                    unsigned __int128 r533; bool o534 = __builtin_add_overflow(t531, t532, &r533);
                                                    if (o534) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t535 = r533;
                                                    gm_l39 = t535;
                                                    void * t536 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t538 = gm_l38;
                                                    uint64_t t539 = gm_l23;
                                                    uint64_t r540; bool o541 = __builtin_add_overflow(t538, t539, &r540);
                                                    if (o541) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 82, 19);
                                                    uint64_t t542 = r540;
                                                    if ((uintptr_t)t542 >= (uintptr_t)(t537)) gm_trap_index((uintptr_t)t542, t537, gm_src8rkcvgj0m67m, 82, 17);
                                                    unsigned __int128 t543 = gm_l39;
                                                    uint64_t t544 = (uint64_t)t543;
                                                    GM_ST(uint64_t, (((uint8_t *)t536) + (uintptr_t)t542 * 8), t544);
                                                    unsigned __int128 t545 = gm_l39;
                                                    unsigned __int128 n546 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n546 >= 128) gm_trap_shift((uint64_t)n546, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                    unsigned __int128 t547 = (unsigned __int128)(t545 >> (int)n546);
                                                    gm_l35 = t547;
                                                    goto gm_lb28;
                                                }
gm_lb29:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                            }
gm_lb28:;
                                        }
gm_lb27:;
                                        uint64_t t548 = gm_l37;
                                        uint64_t t549 = (uint64_t)((uint64_t)t548 + (uint64_t)((uint64_t)1ULL));
                                        gm_l37 = t549;
                                    }
                                }
gm_lb25:;
                                void * t550 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t551 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t552 = gm_l23;
                                uint64_t t553 = gm_l3;
                                uint64_t r554; bool o555 = __builtin_add_overflow(t552, t553, &r554);
                                if (o555) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 15);
                                uint64_t t556 = r554;
                                if ((uintptr_t)t556 >= (uintptr_t)(t551)) gm_trap_index((uintptr_t)t556, t551, gm_src8rkcvgj0m67m, 85, 13);
                                void * t557 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t558 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t559 = gm_l23;
                                uint64_t t560 = gm_l3;
                                uint64_t r561; bool o562 = __builtin_add_overflow(t559, t560, &r561);
                                if (o562) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 26);
                                uint64_t t563 = r561;
                                if ((uintptr_t)t563 >= (uintptr_t)(t558)) gm_trap_index((uintptr_t)t563, t558, gm_src8rkcvgj0m67m, 85, 24);
                                uint64_t t564 = GM_LD(uint64_t, (((uint8_t *)t557) + (uintptr_t)t563 * 8));
                                unsigned __int128 t565 = gm_l35;
                                uint64_t t566 = (uint64_t)t565;
                                uint64_t t567 = (uint64_t)((uint64_t)t564 + (uint64_t)t566);
                                GM_ST(uint64_t, (((uint8_t *)t550) + (uintptr_t)t556 * 8), t567);
                            }
                        }
                        {
                            void * t568 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t569 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t570 = gm_l23;
                            if ((uintptr_t)t570 >= (uintptr_t)(t569)) gm_trap_index((uintptr_t)t570, t569, gm_src8rkcvgj0m67m, 87, 9);
                            unsigned __int128 t571 = gm_l25;
                            uint64_t t572 = (uint64_t)t571;
                            GM_ST(uint64_t, (((uint8_t *)t568) + (uintptr_t)t570 * 8), t572);
                        }
                    }
gm_lb16:;
                }
            }
        }
        goto gm_ls573;
gm_ll190:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb14; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        }
        goto gm_lad;
gm_ls573:;
gm_lb14:;
    }
    {
        void * t574 = gm_l0;
        uint64_t t575 = gm_l3;
        gm_f_truncate_ab8ltaf(t574, t575);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_divrem_mag_j637r0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_divrem_mag_j637r0g F;
    void * gm_l0; /* u */
    gm_b16_8 gm_l1; /* b */
    void * gm_l2; /* q */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* qs */
    gm_b16_8 gm_l7; /* l */
    unsigned __int128 gm_l8; /* d */
    unsigned __int128 gm_l9; /* rem */
    uint64_t gm_l10; /* i */
    unsigned __int128 gm_l11; /* cur */
    uint64_t gm_l12; /* m */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l15; /* l */
    gm_b16_8 gm_l16; /* qs */
    gm_closure gm_l18; /* up */
    unsigned __int128 gm_l19; /* base */
    unsigned __int128 gm_l20; /* mask */
    unsigned __int128 gm_l21; /* vtop */
    unsigned __int128 gm_l22; /* vnext */
    uint64_t gm_l23; /* j */
    unsigned __int128 gm_l24; /* num */
    unsigned __int128 gm_l25; /* qhat */
    unsigned __int128 gm_l26; /* rhat */
    unsigned __int128 gm_l27; /* carry */
    unsigned __int128 gm_l28; /* borrow */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    unsigned __int128 gm_l32; /* p */
    unsigned __int128 gm_l33; /* t */
    unsigned __int128 gm_l34; /* t */
    unsigned __int128 gm_l35; /* c */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* i */
    unsigned __int128 gm_l39; /* sum */
    GM_STACK_CHECK(&F, 4599u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l40;
    {
        void * t41 = gm_l2;
        gm_f_clear_1tf0nio(t41);
        void * t42 = gm_l0;
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_b16_8 t45 = gm_l1;
        int32_t t46 = gm_f_mag_cmp_4n5ua3o(t44, t45);
        uint8_t t47 = (t46 < ((int32_t)0LL));
        if (t47) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t48;
        uint64_t t49 = gm_l3;
        uint8_t t50 = ((t49 == ((uint64_t)1ULL)));
        if (t50) {
            void * t51 = gm_l2;
            void * t52 = gm_l0;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t52) + 8));
            gm_b0_1 t54 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t51, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = ((uint64_t)0ULL);
            void * t55 = gm_l0;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
            gm_l4 = t56;
            {
                for (;;) {
                    uint64_t t58 = gm_l5;
                    uint64_t t59 = gm_l4;
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                void * t61 = gm_l2;
                                gm_b0_1 t62 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t61, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll57;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 18, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t63 = gm_l5;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t64;
                }
            }
            goto gm_ls65;
gm_ll57:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            }
            goto gm_lad;
gm_ls65:;
gm_lb1:;
            void * t66 = gm_l2;
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
            gm_l6 = t67;
            void * t68 = gm_l0;
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)t68));
            gm_l7 = t69;
            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t71, gm_src8rkcvgj0m67m, 21, 19);
            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t70) + (uintptr_t)((uint64_t)0ULL) * 8));
            unsigned __int128 t73 = (unsigned __int128)t72;
            gm_l8 = t73;
            gm_l9 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            gm_l10 = t74;
            {
                for (;;) {
                    uint64_t t76 = gm_l10;
                    uint8_t t77 = (t76 > ((uint64_t)0ULL));
                    if (!t77) {
                        goto gm_lb6;
                    }
                    {
                        uint64_t t78 = gm_l10;
                        uint64_t x81 = t78;
                        uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                        if (o80) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 25, 13);
                        uint64_t t82 = r79;
                        gm_l10 = t82;
                        unsigned __int128 t83 = gm_l9;
                        unsigned __int128 n84 = (unsigned __int128)((uint64_t)64ULL);
                        if (n84 >= 128) gm_trap_shift((uint64_t)n84, "u128", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 r85 = (unsigned __int128)((unsigned __int128)t83 << (int)n84);
                        bool o86 = (unsigned __int128)(r85 >> (int)n84) != t83;
                        if (o86) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 26, 21);
                        unsigned __int128 t87 = r85;
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t90 = gm_l10;
                        if ((uintptr_t)t90 >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)t90, t89, gm_src8rkcvgj0m67m, 26, 39);
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t88) + (uintptr_t)t90 * 8));
                        unsigned __int128 t92 = (unsigned __int128)t91;
                        unsigned __int128 t93 = (unsigned __int128)(t87 | t92);
                        gm_l11 = t93;
                        void * t94 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t96 = gm_l10;
                        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src8rkcvgj0m67m, 27, 13);
                        unsigned __int128 t97 = gm_l11;
                        unsigned __int128 t98 = gm_l8;
                        if (t98 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 27, 22);
                        unsigned __int128 t99 = (unsigned __int128)(t97 / t98);
                        uint64_t t100 = (uint64_t)t99;
                        GM_ST(uint64_t, (((uint8_t *)t94) + (uintptr_t)t96 * 8), t100);
                        unsigned __int128 t101 = gm_l11;
                        unsigned __int128 t102 = gm_l8;
                        if (t102 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 28, 19);
                        unsigned __int128 t103 = (unsigned __int128)(t101 % t102);
                        gm_l9 = t103;
                    }
gm_lb8:;
                }
            }
gm_lb6:;
            void * t104 = gm_l0;
            gm_f_clear_1tf0nio(t104);
            unsigned __int128 t105 = gm_l9;
            uint8_t t106 = (t105 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (t106) {
                void * t107 = gm_l0;
                unsigned __int128 t108 = gm_l9;
                uint64_t t109 = (uint64_t)t108;
                gm_b0_1 t110 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t107, t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        void * t111 = gm_l0;
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t111) + 8));
        uint64_t t113 = gm_l3;
        uint64_t x116 = t112;
        uint64_t r114 = (uint64_t)(x116 - t113); bool o115 = r114 > x116;
        if (o115) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 34, 10);
        uint64_t t117 = r114;
        gm_l12 = t117;
        void * t118 = gm_l2;
        uint64_t t119 = gm_l12;
        uint64_t r120; bool o121 = __builtin_add_overflow(t119, ((uint64_t)1ULL), &r120);
        if (o121) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 35, 15);
        uint64_t t122 = r120;
        gm_b0_1 t123 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t118, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        uint64_t t124 = gm_l12;
        uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
        if (o126) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 36, 17);
        uint64_t t127 = r125;
        gm_l13 = t127;
        {
            for (;;) {
                uint64_t t129 = gm_l14;
                uint64_t t130 = gm_l13;
                uint8_t t131 = (t129 < t130);
                if (!t131) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            void * t132 = gm_l2;
                            gm_b0_1 t133 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t132, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_ll128;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 36, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t134 = gm_l14;
                uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t135;
            }
        }
        goto gm_ls136;
gm_ll128:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb9; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb11; }
        }
        goto gm_lad;
gm_ls136:;
gm_lb9:;
        void * t137 = gm_l0;
        gm_b0_1 t138 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t137, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t139 = gm_l0;
        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)t139));
        gm_l15 = t140;
        void * t141 = gm_l2;
        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)t141));
        gm_l16 = t142;
        void * t143 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t145 = gm_l3;
        uint64_t x148 = t145;
        uint64_t r146 = (uint64_t)(x148 - ((uint64_t)1ULL)); bool o147 = r146 > x148;
        if (o147) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 42, 17);
        uint64_t t149 = r146;
        if ((uintptr_t)t149 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t149, t144, gm_src8rkcvgj0m67m, 42, 15);
        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)t143) + (uintptr_t)t149 * 8));
        uint32_t t151 = (uint32_t)gm_clz(((unsigned __int128)(uint64_t)(t150) & (((unsigned __int128)1 << 64) - 1)), 64);
        F.l17 = t151;
        gm_closure t152 = ((gm_closure){(void *)gm_f_up_74o3d23, (void *)&F.h, cx});
        gm_l18 = t152;
        unsigned __int128 n153 = (unsigned __int128)((uint64_t)64ULL);
        if (n153 >= 128) gm_trap_shift((uint64_t)n153, "u128", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 r154 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n153);
        bool o155 = (unsigned __int128)(r154 >> (int)n153) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o155) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 49, 13);
        unsigned __int128 t156 = r154;
        gm_l19 = t156;
        unsigned __int128 t157 = gm_l19;
        unsigned __int128 x160 = t157;
        unsigned __int128 r158 = (unsigned __int128)(x160 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o159 = r158 > x160;
        if (o159) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 50, 13);
        unsigned __int128 t161 = r158;
        gm_l20 = t161;
        gm_closure t162 = gm_l18;
        gm_b16_8 t163 = gm_l1;
        uint64_t t164 = gm_l3;
        uint64_t x167 = t164;
        uint64_t r165 = (uint64_t)(x167 - ((uint64_t)1ULL)); bool o166 = r165 > x167;
        if (o166) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 51, 24);
        uint64_t t168 = r165;
        gm_closure t169 = t162;
        gm_node *ccx170 = t169.cx;
        void * t171 = t169.code;
        uint64_t t172;
        if (GM_PTR_TAGGED(t171)) {
            t172 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t171))(t163, t168);
        } else {
            t172 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t171)(t169.env, ccx170, NULL, t163, t168);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t173 = (unsigned __int128)t172;
        gm_l21 = t173;
        gm_closure t174 = gm_l18;
        gm_b16_8 t175 = gm_l1;
        uint64_t t176 = gm_l3;
        uint64_t x179 = t176;
        uint64_t r177 = (uint64_t)(x179 - ((uint64_t)2ULL)); bool o178 = r177 > x179;
        if (o178) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 52, 25);
        uint64_t t180 = r177;
        gm_closure t181 = t174;
        gm_node *ccx182 = t181.cx;
        void * t183 = t181.code;
        uint64_t t184;
        if (GM_PTR_TAGGED(t183)) {
            t184 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t183))(t175, t180);
        } else {
            t184 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t183)(t181.env, ccx182, NULL, t175, t180);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t185 = (unsigned __int128)t184;
        gm_l22 = t185;
    }
    {
        uint64_t t186 = gm_l12;
        uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
        if (o188) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 53, 10);
        uint64_t t189 = r187;
        gm_l23 = t189;
        {
            for (;;) {
                {
                    uint64_t t191 = gm_l23;
                    uint8_t t192 = (t191 > ((uint64_t)0ULL));
                    if (!t192) {
                        goto gm_lb14;
                    }
                    {
                        {
                            uint64_t t193 = gm_l23;
                            uint64_t x196 = t193;
                            uint64_t r194 = (uint64_t)(x196 - ((uint64_t)1ULL)); bool o195 = r194 > x196;
                            if (o195) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 55, 9);
                            uint64_t t197 = r194;
                            gm_l23 = t197;
                            gm_closure t198 = gm_l18;
                            gm_b16_8 t199 = gm_l15;
                            gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                            uint64_t t201 = gm_l23;
                            uint64_t t202 = gm_l3;
                            uint64_t r203; bool o204 = __builtin_add_overflow(t201, t202, &r203);
                            if (o204) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 28);
                            uint64_t t205 = r203;
                            gm_closure t206 = t198;
                            gm_node *ccx207 = t206.cx;
                            void * t208 = t206.code;
                            uint64_t t209;
                            if (GM_PTR_TAGGED(t208)) {
                                t209 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t208))(t200, t205);
                            } else {
                                t209 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t208)(t206.env, ccx207, NULL, t200, t205);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t210 = (unsigned __int128)t209;
                            unsigned __int128 n211 = (unsigned __int128)((uint64_t)64ULL);
                            if (n211 >= 128) gm_trap_shift((uint64_t)n211, "u128", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 r212 = (unsigned __int128)((unsigned __int128)t210 << (int)n211);
                            bool o213 = (unsigned __int128)(r212 >> (int)n211) != t210;
                            if (o213) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 56, 17);
                            unsigned __int128 t214 = r212;
                            gm_closure t215 = gm_l18;
                            gm_b16_8 t216 = gm_l15;
                            gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                            uint64_t t218 = gm_l23;
                            uint64_t t219 = gm_l3;
                            uint64_t r220; bool o221 = __builtin_add_overflow(t218, t219, &r220);
                            if (o221) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t222 = r220;
                            uint64_t x225 = t222;
                            uint64_t r223 = (uint64_t)(x225 - ((uint64_t)1ULL)); bool o224 = r223 > x225;
                            if (o224) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 56, 56);
                            uint64_t t226 = r223;
                            gm_closure t227 = t215;
                            gm_node *ccx228 = t227.cx;
                            void * t229 = t227.code;
                            uint64_t t230;
                            if (GM_PTR_TAGGED(t229)) {
                                t230 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t229))(t217, t226);
                            } else {
                                t230 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t229)(t227.env, ccx228, NULL, t217, t226);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll190;
                            }
                            unsigned __int128 t231 = (unsigned __int128)t230;
                            unsigned __int128 t232 = (unsigned __int128)(t214 | t231);
                            gm_l24 = t232;
                            unsigned __int128 t233 = gm_l24;
                            unsigned __int128 t234 = gm_l21;
                            if (t234 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 57, 17);
                            unsigned __int128 t235 = (unsigned __int128)(t233 / t234);
                            gm_l25 = t235;
                            unsigned __int128 t236 = gm_l24;
                            unsigned __int128 t237 = gm_l21;
                            if (t237 == 0) gm_trap("division by zero", gm_src8rkcvgj0m67m, 58, 17);
                            unsigned __int128 t238 = (unsigned __int128)(t236 % t237);
                            gm_l26 = t238;
                            {
                                for (;;) {
                                    unsigned __int128 t240 = gm_l25;
                                    unsigned __int128 t241 = gm_l19;
                                    uint8_t t242 = (t240 >= t241);
                                    if (t242) {
                                        gm_l40 = ((uint8_t)1);
                                    } else {
                                        unsigned __int128 t243 = gm_l25;
                                        unsigned __int128 t244 = gm_l22;
                                        unsigned __int128 r245; bool o246 = __builtin_mul_overflow(t243, t244, &r245);
                                        if (o246) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 59, 31);
                                        unsigned __int128 t247 = r245;
                                        unsigned __int128 t248 = gm_l26;
                                        unsigned __int128 n249 = (unsigned __int128)((uint64_t)64ULL);
                                        if (n249 >= 128) gm_trap_shift((uint64_t)n249, "u128", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 r250 = (unsigned __int128)((unsigned __int128)t248 << (int)n249);
                                        bool o251 = (unsigned __int128)(r250 >> (int)n249) != t248;
                                        if (o251) gm_trap("integer overflow in `<<`", gm_src8rkcvgj0m67m, 59, 48);
                                        unsigned __int128 t252 = r250;
                                        gm_closure t253 = gm_l18;
                                        gm_b16_8 t254 = gm_l15;
                                        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&t254));
                                        uint64_t t256 = gm_l23;
                                        uint64_t t257 = gm_l3;
                                        uint64_t r258; bool o259 = __builtin_add_overflow(t256, t257, &r258);
                                        if (o259) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t260 = r258;
                                        uint64_t x263 = t260;
                                        uint64_t r261 = (uint64_t)(x263 - ((uint64_t)2ULL)); bool o262 = r261 > x263;
                                        if (o262) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 59, 73);
                                        uint64_t t264 = r261;
                                        gm_closure t265 = t253;
                                        gm_node *ccx266 = t265.cx;
                                        void * t267 = t265.code;
                                        uint64_t t268;
                                        if (GM_PTR_TAGGED(t267)) {
                                            t268 = ((uint64_t (*)(gm_b16_8, uint64_t))GM_PTR_UNTAG(t267))(t255, t264);
                                        } else {
                                            t268 = ((uint64_t (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t))t267)(t265.env, ccx266, NULL, t255, t264);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll239;
                                        }
                                        unsigned __int128 t269 = (unsigned __int128)t268;
                                        unsigned __int128 t270 = (unsigned __int128)(t252 | t269);
                                        uint8_t t271 = (t247 > t270);
                                        gm_l40 = t271;
                                    }
                                    uint8_t t272 = gm_l40;
                                    if (!t272) {
                                        goto gm_lb17;
                                    }
                                    {
                                        unsigned __int128 t273 = gm_l25;
                                        unsigned __int128 x276 = t273;
                                        unsigned __int128 r274 = (unsigned __int128)(x276 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o275 = r274 > x276;
                                        if (o275) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 60, 13);
                                        unsigned __int128 t277 = r274;
                                        gm_l25 = t277;
                                        unsigned __int128 t278 = gm_l26;
                                        unsigned __int128 t279 = gm_l21;
                                        unsigned __int128 r280; bool o281 = __builtin_add_overflow(t278, t279, &r280);
                                        if (o281) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 61, 13);
                                        unsigned __int128 t282 = r280;
                                        gm_l26 = t282;
                                        unsigned __int128 t283 = gm_l26;
                                        unsigned __int128 t284 = gm_l19;
                                        uint8_t t285 = (t283 >= t284);
                                        if (t285) {
                                            goto gm_lb17;
                                        }
                                    }
gm_lb19:;
                                }
                            }
                            goto gm_ls286;
gm_ll239:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb17; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb19; }
                            }
                            goto gm_ll190;
gm_ls286:;
gm_lb17:;
                        }
                        {
                            gm_l27 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l28 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            gm_l30 = ((uint64_t)0ULL);
                            uint64_t t287 = gm_l3;
                            gm_l29 = t287;
                            {
                                {
                                    uint64_t t289 = gm_l30;
                                    uint64_t t290 = gm_l29;
                                    uint8_t t291 = (t289 < t290);
                                    if (!t291) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t292 = (uint64_t)((uint64_t)t290 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t293 = gm_l23;
                                    uint64_t t294 = (uint64_t)((uint64_t)t292 + (uint64_t)t293);
                                    uint8_t t295 = (t294 >= t292);
                                    if (!t295) {
                                        goto gm_lb30;
                                    }
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t297 = (t294 < t296);
                                    if (!t297) {
                                        goto gm_lb30;
                                    }
                                    for (;;) {
                                        uint64_t t298 = gm_l30;
                                        uint64_t t299 = gm_l29;
                                        uint8_t t300 = (t298 < t299);
                                        if (!t300) {
                                            goto gm_lb20;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t301 = gm_l30;
                                                    gm_l31 = t301;
                                                    unsigned __int128 t302 = gm_l25;
                                                    void * t303 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t305 = gm_l31;
                                                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)t303) + (uintptr_t)t305 * 8));
                                                    unsigned __int128 t307 = (unsigned __int128)t306;
                                                    unsigned __int128 r308; bool o309 = __builtin_mul_overflow(t302, t307, &r308);
                                                    if (o309) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t310 = r308;
                                                    unsigned __int128 t311 = gm_l27;
                                                    unsigned __int128 r312; bool o313 = __builtin_add_overflow(t310, t311, &r312);
                                                    if (o313) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                    unsigned __int128 t314 = r312;
                                                    gm_l32 = t314;
                                                    unsigned __int128 t315 = gm_l32;
                                                    unsigned __int128 n316 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n316 >= 128) gm_trap_shift((uint64_t)n316, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                    unsigned __int128 t317 = (unsigned __int128)(t315 >> (int)n316);
                                                    gm_l27 = t317;
                                                    void * t318 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t320 = gm_l31;
                                                    uint64_t t321 = gm_l23;
                                                    uint64_t t322 = (uint64_t)((uint64_t)t320 + (uint64_t)t321);
                                                    uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)t318) + (uintptr_t)t322 * 8));
                                                    unsigned __int128 t324 = (unsigned __int128)t323;
                                                    unsigned __int128 t325 = gm_l19;
                                                    unsigned __int128 r326; bool o327 = __builtin_add_overflow(t324, t325, &r326);
                                                    if (o327) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t328 = r326;
                                                    unsigned __int128 t329 = gm_l32;
                                                    unsigned __int128 t330 = gm_l20;
                                                    unsigned __int128 t331 = (unsigned __int128)(t329 & t330);
                                                    unsigned __int128 x334 = t328;
                                                    unsigned __int128 r332 = (unsigned __int128)(x334 - t331); bool o333 = r332 > x334;
                                                    if (o333) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t335 = r332;
                                                    unsigned __int128 t336 = gm_l28;
                                                    unsigned __int128 x339 = t335;
                                                    unsigned __int128 r337 = (unsigned __int128)(x339 - t336); bool o338 = r337 > x339;
                                                    if (o338) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                    unsigned __int128 t340 = r337;
                                                    gm_l33 = t340;
                                                    void * t341 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t343 = gm_l31;
                                                    uint64_t t344 = gm_l23;
                                                    uint64_t t345 = (uint64_t)((uint64_t)t343 + (uint64_t)t344);
                                                    unsigned __int128 t346 = gm_l33;
                                                    uint64_t t347 = (uint64_t)t346;
                                                    GM_ST(uint64_t, (((uint8_t *)t341) + (uintptr_t)t345 * 8), t347);
                                                    unsigned __int128 t348 = gm_l33;
                                                    unsigned __int128 n349 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n349 >= 128) gm_trap_shift((uint64_t)n349, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                    unsigned __int128 t350 = (unsigned __int128)(t348 >> (int)n349);
                                                    unsigned __int128 x353 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                    unsigned __int128 r351 = (unsigned __int128)(x353 - t350); bool o352 = r351 > x353;
                                                    if (o352) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                    unsigned __int128 t354 = r351;
                                                    gm_l28 = t354;
                                                    goto gm_lb32;
                                                }
gm_lb33:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                            }
gm_lb32:;
                                        }
gm_lb31:;
                                        uint64_t t355 = gm_l30;
                                        uint64_t t356 = (uint64_t)((uint64_t)t355 + (uint64_t)((uint64_t)1ULL));
                                        gm_l30 = t356;
                                    }
                                }
gm_lb30:;
                                for (;;) {
                                    uint64_t t357 = gm_l30;
                                    uint64_t t358 = gm_l29;
                                    uint8_t t359 = (t357 < t358);
                                    if (!t359) {
                                        goto gm_lb20;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t360 = gm_l30;
                                                gm_l31 = t360;
                                                unsigned __int128 t361 = gm_l25;
                                                void * t362 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t364 = gm_l31;
                                                uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)t362) + (uintptr_t)t364 * 8));
                                                unsigned __int128 t366 = (unsigned __int128)t365;
                                                unsigned __int128 r367; bool o368 = __builtin_mul_overflow(t361, t366, &r367);
                                                if (o368) gm_trap("integer overflow in `*`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t369 = r367;
                                                unsigned __int128 t370 = gm_l27;
                                                unsigned __int128 r371; bool o372 = __builtin_add_overflow(t369, t370, &r371);
                                                if (o372) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 68, 18);
                                                unsigned __int128 t373 = r371;
                                                gm_l32 = t373;
                                                unsigned __int128 t374 = gm_l32;
                                                unsigned __int128 n375 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n375 >= 128) gm_trap_shift((uint64_t)n375, "u128", gm_src8rkcvgj0m67m, 69, 21);
                                                unsigned __int128 t376 = (unsigned __int128)(t374 >> (int)n375);
                                                gm_l27 = t376;
                                                void * t377 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t379 = gm_l31;
                                                uint64_t t380 = gm_l23;
                                                uint64_t r381; bool o382 = __builtin_add_overflow(t379, t380, &r381);
                                                if (o382) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 25);
                                                uint64_t t383 = r381;
                                                if ((uintptr_t)t383 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t383, t378, gm_src8rkcvgj0m67m, 70, 23);
                                                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)t377) + (uintptr_t)t383 * 8));
                                                unsigned __int128 t385 = (unsigned __int128)t384;
                                                unsigned __int128 t386 = gm_l19;
                                                unsigned __int128 r387; bool o388 = __builtin_add_overflow(t385, t386, &r387);
                                                if (o388) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t389 = r387;
                                                unsigned __int128 t390 = gm_l32;
                                                unsigned __int128 t391 = gm_l20;
                                                unsigned __int128 t392 = (unsigned __int128)(t390 & t391);
                                                unsigned __int128 x395 = t389;
                                                unsigned __int128 r393 = (unsigned __int128)(x395 - t392); bool o394 = r393 > x395;
                                                if (o394) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t396 = r393;
                                                unsigned __int128 t397 = gm_l28;
                                                unsigned __int128 x400 = t396;
                                                unsigned __int128 r398 = (unsigned __int128)(x400 - t397); bool o399 = r398 > x400;
                                                if (o399) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 70, 18);
                                                unsigned __int128 t401 = r398;
                                                gm_l33 = t401;
                                                void * t402 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t404 = gm_l31;
                                                uint64_t t405 = gm_l23;
                                                uint64_t r406; bool o407 = __builtin_add_overflow(t404, t405, &r406);
                                                if (o407) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 71, 15);
                                                uint64_t t408 = r406;
                                                if ((uintptr_t)t408 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t408, t403, gm_src8rkcvgj0m67m, 71, 13);
                                                unsigned __int128 t409 = gm_l33;
                                                uint64_t t410 = (uint64_t)t409;
                                                GM_ST(uint64_t, (((uint8_t *)t402) + (uintptr_t)t408 * 8), t410);
                                                unsigned __int128 t411 = gm_l33;
                                                unsigned __int128 n412 = (unsigned __int128)((uint64_t)64ULL);
                                                if (n412 >= 128) gm_trap_shift((uint64_t)n412, "u128", gm_src8rkcvgj0m67m, 72, 27);
                                                unsigned __int128 t413 = (unsigned __int128)(t411 >> (int)n412);
                                                unsigned __int128 x416 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                unsigned __int128 r414 = (unsigned __int128)(x416 - t413); bool o415 = r414 > x416;
                                                if (o415) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 72, 22);
                                                unsigned __int128 t417 = r414;
                                                gm_l28 = t417;
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 67, 9);
                                        }
gm_lb23:;
                                    }
gm_lb22:;
                                    uint64_t t418 = gm_l30;
                                    uint64_t t419 = (uint64_t)((uint64_t)t418 + (uint64_t)((uint64_t)1ULL));
                                    gm_l30 = t419;
                                }
                            }
gm_lb20:;
                        }
                        {
                            void * t420 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t422 = gm_l23;
                            uint64_t t423 = gm_l3;
                            uint64_t r424; bool o425 = __builtin_add_overflow(t422, t423, &r424);
                            if (o425) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 21);
                            uint64_t t426 = r424;
                            if ((uintptr_t)t426 >= (uintptr_t)(t421)) gm_trap_index((uintptr_t)t426, t421, gm_src8rkcvgj0m67m, 74, 19);
                            uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)t420) + (uintptr_t)t426 * 8));
                            unsigned __int128 t428 = (unsigned __int128)t427;
                            unsigned __int128 t429 = gm_l19;
                            unsigned __int128 r430; bool o431 = __builtin_add_overflow(t428, t429, &r430);
                            if (o431) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t432 = r430;
                            unsigned __int128 t433 = gm_l27;
                            unsigned __int128 x436 = t432;
                            unsigned __int128 r434 = (unsigned __int128)(x436 - t433); bool o435 = r434 > x436;
                            if (o435) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t437 = r434;
                            unsigned __int128 t438 = gm_l28;
                            unsigned __int128 x441 = t437;
                            unsigned __int128 r439 = (unsigned __int128)(x441 - t438); bool o440 = r439 > x441;
                            if (o440) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 74, 14);
                            unsigned __int128 t442 = r439;
                            gm_l34 = t442;
                            void * t443 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t445 = gm_l23;
                            uint64_t t446 = gm_l3;
                            uint64_t r447; bool o448 = __builtin_add_overflow(t445, t446, &r447);
                            if (o448) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 75, 11);
                            uint64_t t449 = r447;
                            if ((uintptr_t)t449 >= (uintptr_t)(t444)) gm_trap_index((uintptr_t)t449, t444, gm_src8rkcvgj0m67m, 75, 9);
                            unsigned __int128 t450 = gm_l34;
                            uint64_t t451 = (uint64_t)t450;
                            GM_ST(uint64_t, (((uint8_t *)t443) + (uintptr_t)t449 * 8), t451);
                            unsigned __int128 t452 = gm_l34;
                            unsigned __int128 n453 = (unsigned __int128)((uint64_t)64ULL);
                            if (n453 >= 128) gm_trap_shift((uint64_t)n453, "u128", gm_src8rkcvgj0m67m, 76, 17);
                            unsigned __int128 t454 = (unsigned __int128)(t452 >> (int)n453);
                            unsigned __int128 x457 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                            unsigned __int128 r455 = (unsigned __int128)(x457 - t454); bool o456 = r455 > x457;
                            if (o456) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 76, 12);
                            unsigned __int128 t458 = r455;
                            uint8_t t459 = (t458 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                            if (t459) {
                                unsigned __int128 t460 = gm_l25;
                                unsigned __int128 x463 = t460;
                                unsigned __int128 r461 = (unsigned __int128)(x463 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o462 = r461 > x463;
                                if (o462) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 78, 13);
                                unsigned __int128 t464 = r461;
                                gm_l25 = t464;
                                gm_l35 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                gm_l37 = ((uint64_t)0ULL);
                                uint64_t t465 = gm_l3;
                                gm_l36 = t465;
                                {
                                    {
                                        uint64_t t467 = gm_l37;
                                        uint64_t t468 = gm_l36;
                                        uint8_t t469 = (t467 < t468);
                                        if (!t469) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t470 = (uint64_t)((uint64_t)t468 - (uint64_t)((uint64_t)1ULL));
                                        uint64_t t471 = gm_l23;
                                        uint64_t t472 = (uint64_t)((uint64_t)t470 + (uint64_t)t471);
                                        uint8_t t473 = (t472 >= t470);
                                        if (!t473) {
                                            goto gm_lb35;
                                        }
                                        uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t475 = (t472 < t474);
                                        if (!t475) {
                                            goto gm_lb35;
                                        }
                                        for (;;) {
                                            uint64_t t476 = gm_l37;
                                            uint64_t t477 = gm_l36;
                                            uint8_t t478 = (t476 < t477);
                                            if (!t478) {
                                                goto gm_lb25;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t479 = gm_l37;
                                                        gm_l38 = t479;
                                                        void * t480 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t481 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t482 = gm_l38;
                                                        uint64_t t483 = gm_l23;
                                                        uint64_t t484 = (uint64_t)((uint64_t)t482 + (uint64_t)t483);
                                                        uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)t480) + (uintptr_t)t484 * 8));
                                                        unsigned __int128 t486 = (unsigned __int128)t485;
                                                        void * t487 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                        uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                        uint64_t t489 = gm_l38;
                                                        uint64_t t490 = GM_LD(uint64_t, (((uint8_t *)t487) + (uintptr_t)t489 * 8));
                                                        unsigned __int128 t491 = (unsigned __int128)t490;
                                                        unsigned __int128 r492; bool o493 = __builtin_add_overflow(t486, t491, &r492);
                                                        if (o493) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t494 = r492;
                                                        unsigned __int128 t495 = gm_l35;
                                                        unsigned __int128 r496; bool o497 = __builtin_add_overflow(t494, t495, &r496);
                                                        if (o497) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                        unsigned __int128 t498 = r496;
                                                        gm_l39 = t498;
                                                        void * t499 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t501 = gm_l38;
                                                        uint64_t t502 = gm_l23;
                                                        uint64_t t503 = (uint64_t)((uint64_t)t501 + (uint64_t)t502);
                                                        unsigned __int128 t504 = gm_l39;
                                                        uint64_t t505 = (uint64_t)t504;
                                                        GM_ST(uint64_t, (((uint8_t *)t499) + (uintptr_t)t503 * 8), t505);
                                                        unsigned __int128 t506 = gm_l39;
                                                        unsigned __int128 n507 = (unsigned __int128)((uint64_t)64ULL);
                                                        if (n507 >= 128) gm_trap_shift((uint64_t)n507, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                        unsigned __int128 t508 = (unsigned __int128)(t506 >> (int)n507);
                                                        gm_l35 = t508;
                                                        goto gm_lb37;
                                                    }
gm_lb38:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                                }
gm_lb37:;
                                            }
gm_lb36:;
                                            uint64_t t509 = gm_l37;
                                            uint64_t t510 = (uint64_t)((uint64_t)t509 + (uint64_t)((uint64_t)1ULL));
                                            gm_l37 = t510;
                                        }
                                    }
gm_lb35:;
                                    for (;;) {
                                        uint64_t t511 = gm_l37;
                                        uint64_t t512 = gm_l36;
                                        uint8_t t513 = (t511 < t512);
                                        if (!t513) {
                                            goto gm_lb25;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t514 = gm_l37;
                                                    gm_l38 = t514;
                                                    void * t515 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t517 = gm_l38;
                                                    uint64_t t518 = gm_l23;
                                                    uint64_t r519; bool o520 = __builtin_add_overflow(t517, t518, &r519);
                                                    if (o520) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 31);
                                                    uint64_t t521 = r519;
                                                    if ((uintptr_t)t521 >= (uintptr_t)(t516)) gm_trap_index((uintptr_t)t521, t516, gm_src8rkcvgj0m67m, 81, 29);
                                                    uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t515) + (uintptr_t)t521 * 8));
                                                    unsigned __int128 t523 = (unsigned __int128)t522;
                                                    void * t524 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t525 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t526 = gm_l38;
                                                    uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)t524) + (uintptr_t)t526 * 8));
                                                    unsigned __int128 t528 = (unsigned __int128)t527;
                                                    unsigned __int128 r529; bool o530 = __builtin_add_overflow(t523, t528, &r529);
                                                    if (o530) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t531 = r529;
                                                    unsigned __int128 t532 = gm_l35;
                                                    unsigned __int128 r533; bool o534 = __builtin_add_overflow(t531, t532, &r533);
                                                    if (o534) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 81, 24);
                                                    unsigned __int128 t535 = r533;
                                                    gm_l39 = t535;
                                                    void * t536 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t538 = gm_l38;
                                                    uint64_t t539 = gm_l23;
                                                    uint64_t r540; bool o541 = __builtin_add_overflow(t538, t539, &r540);
                                                    if (o541) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 82, 19);
                                                    uint64_t t542 = r540;
                                                    if ((uintptr_t)t542 >= (uintptr_t)(t537)) gm_trap_index((uintptr_t)t542, t537, gm_src8rkcvgj0m67m, 82, 17);
                                                    unsigned __int128 t543 = gm_l39;
                                                    uint64_t t544 = (uint64_t)t543;
                                                    GM_ST(uint64_t, (((uint8_t *)t536) + (uintptr_t)t542 * 8), t544);
                                                    unsigned __int128 t545 = gm_l39;
                                                    unsigned __int128 n546 = (unsigned __int128)((uint64_t)64ULL);
                                                    if (n546 >= 128) gm_trap_shift((uint64_t)n546, "u128", gm_src8rkcvgj0m67m, 83, 21);
                                                    unsigned __int128 t547 = (unsigned __int128)(t545 >> (int)n546);
                                                    gm_l35 = t547;
                                                    goto gm_lb28;
                                                }
gm_lb29:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8rkcvgj0m67m, 80, 13);
                                            }
gm_lb28:;
                                        }
gm_lb27:;
                                        uint64_t t548 = gm_l37;
                                        uint64_t t549 = (uint64_t)((uint64_t)t548 + (uint64_t)((uint64_t)1ULL));
                                        gm_l37 = t549;
                                    }
                                }
gm_lb25:;
                                void * t550 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t551 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t552 = gm_l23;
                                uint64_t t553 = gm_l3;
                                uint64_t r554; bool o555 = __builtin_add_overflow(t552, t553, &r554);
                                if (o555) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 15);
                                uint64_t t556 = r554;
                                if ((uintptr_t)t556 >= (uintptr_t)(t551)) gm_trap_index((uintptr_t)t556, t551, gm_src8rkcvgj0m67m, 85, 13);
                                void * t557 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t558 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t559 = gm_l23;
                                uint64_t t560 = gm_l3;
                                uint64_t r561; bool o562 = __builtin_add_overflow(t559, t560, &r561);
                                if (o562) gm_trap("integer overflow in `+`", gm_src8rkcvgj0m67m, 85, 26);
                                uint64_t t563 = r561;
                                if ((uintptr_t)t563 >= (uintptr_t)(t558)) gm_trap_index((uintptr_t)t563, t558, gm_src8rkcvgj0m67m, 85, 24);
                                uint64_t t564 = GM_LD(uint64_t, (((uint8_t *)t557) + (uintptr_t)t563 * 8));
                                unsigned __int128 t565 = gm_l35;
                                uint64_t t566 = (uint64_t)t565;
                                uint64_t t567 = (uint64_t)((uint64_t)t564 + (uint64_t)t566);
                                GM_ST(uint64_t, (((uint8_t *)t550) + (uintptr_t)t556 * 8), t567);
                            }
                        }
                        {
                            void * t568 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t569 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t570 = gm_l23;
                            if ((uintptr_t)t570 >= (uintptr_t)(t569)) gm_trap_index((uintptr_t)t570, t569, gm_src8rkcvgj0m67m, 87, 9);
                            unsigned __int128 t571 = gm_l25;
                            uint64_t t572 = (uint64_t)t571;
                            GM_ST(uint64_t, (((uint8_t *)t568) + (uintptr_t)t570 * 8), t572);
                        }
                    }
gm_lb16:;
                }
            }
        }
        goto gm_ls573;
gm_ll190:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb14; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        }
        goto gm_lad;
gm_ls573:;
gm_lb14:;
    }
    {
        void * t574 = gm_l0;
        uint64_t t575 = gm_l3;
        gm_f_truncate_ab8ltaf(t574, t575);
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
extern __attribute__((aligned(4))) void gm_f_exchange_poamn09(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_gcd_6st9rec(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_gcd_6st9rec F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t7 = gm_l0;
            void * t8 = (void *)(((uint8_t *)t7) + 8);
            gm_t3mf58gv9kf3n t9 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t8));
            gm_tbci5ospk5nnn t10;
            gm_f_new_in_kpkgdpu((void *)&t10, GM_CONV(gm_cs6mnftt383dnt, t9));
            F.l2 = t10;
        }
        {
            void * t11 = (void *)((uint8_t *)&F.l2);
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_set_ikc6iap((void *)NULL, cx, NULL, t11, &(*(gm_tbci5ospk5nnn *)((uint8_t *)t12)));
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
        }
        {
            void * t14 = gm_l0;
            void * t15 = (void *)(((uint8_t *)t14) + 8);
            gm_t3mf58gv9kf3n t16 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t15));
            gm_tbci5ospk5nnn t17;
            gm_f_new_in_kpkgdpu((void *)&t17, GM_CONV(gm_cs6mnftt383dnt, t16));
            F.l3 = t17;
        }
        {
            void * t18 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t19 = gm_f_set_ikc6iap((void *)NULL, cx, NULL, t18, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
            if (gm_unw.kind) {
                goto gm_ld6_2;
            }
        }
        GM_ST(uint8_t, ((uint8_t *)&F.l2), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&F.l3), ((uint8_t)0));
        {
            for (;;) {
                uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 8) + 8));
                uint8_t t21 = (t20 > ((uint64_t)0ULL));
                if (!t21) {
                    goto gm_lb2;
                }
                {
                    void * t22 = (void *)((uint8_t *)&F.l2);
                    gm_b0_1 t23 = gm_f_rem_rh2pjkj((void *)NULL, cx, NULL, t22, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_ld6_2;
                    }
                    void * t24 = (void *)((uint8_t *)&F.l2);
                    void * t25 = (void *)((uint8_t *)&F.l3);
                    gm_f_exchange_poamn09(t24, t25);
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t26 = gm_l0;
        void * t27 = (void *)((uint8_t *)&F.l2);
        gm_f_exchange_poamn09(t26, t27);
    }
    {
        void * t29 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_bmj0um5(t29);
    }
    {
        void * t31 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_bmj0um5(t31);
    }
    goto gm_ls32;
gm_ld6_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t34 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_bmj0um5(t34);
        gm_unw = gm_saved;
    }
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t36 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_bmj0um5(t36);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls32:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_gcd_6st9rec_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_gcd_6st9rec F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t7 = gm_l0;
            void * t8 = (void *)(((uint8_t *)t7) + 8);
            gm_t3mf58gv9kf3n t9 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t8));
            gm_tbci5ospk5nnn t10;
            gm_f_new_in_kpkgdpu((void *)&t10, GM_CONV(gm_cs6mnftt383dnt, t9));
            F.l2 = t10;
        }
        {
            void * t11 = (void *)((uint8_t *)&F.l2);
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_set_ikc6iap_sso7d0d((void *)NULL, cx, NULL, t11, &(*(gm_tbci5ospk5nnn *)((uint8_t *)t12)));
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
        }
        {
            void * t14 = gm_l0;
            void * t15 = (void *)(((uint8_t *)t14) + 8);
            gm_t3mf58gv9kf3n t16 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t15));
            gm_tbci5ospk5nnn t17;
            gm_f_new_in_kpkgdpu((void *)&t17, GM_CONV(gm_cs6mnftt383dnt, t16));
            F.l3 = t17;
        }
        {
            void * t18 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t19 = gm_f_set_ikc6iap_sso7d0d((void *)NULL, cx, NULL, t18, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
            if (gm_unw.kind) {
                goto gm_ld6_2;
            }
        }
        GM_ST(uint8_t, ((uint8_t *)&F.l2), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&F.l3), ((uint8_t)0));
        {
            for (;;) {
                uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 8) + 8));
                uint8_t t21 = (t20 > ((uint64_t)0ULL));
                if (!t21) {
                    goto gm_lb2;
                }
                {
                    void * t22 = (void *)((uint8_t *)&F.l2);
                    gm_b0_1 t23 = gm_f_rem_rh2pjkj_sso7d0d((void *)NULL, cx, NULL, t22, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_ld6_2;
                    }
                    void * t24 = (void *)((uint8_t *)&F.l2);
                    void * t25 = (void *)((uint8_t *)&F.l3);
                    gm_f_exchange_poamn09(t24, t25);
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t26 = gm_l0;
        void * t27 = (void *)((uint8_t *)&F.l2);
        gm_f_exchange_poamn09(t26, t27);
    }
    {
        void * t29 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_bmj0um5(t29);
    }
    {
        void * t31 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_bmj0um5(t31);
    }
    goto gm_ls32;
gm_ld6_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t34 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_bmj0um5(t34);
        gm_unw = gm_saved;
    }
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t36 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_bmj0um5(t36);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls32:;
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
extern __attribute__((aligned(4))) void gm_f_new_in_kpkgdpu(void *gm_out, gm_cs6mnftt383dnt a0);
__attribute__((aligned(4))) gm_tbci5ospk5nnn gm_f_new_in_kpkgdpu_c(gm_cs6mnftt383dnt a0) { gm_tbci5ospk5nnn gm_r; gm_f_new_in_kpkgdpu(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rem_rh2pjkj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_rem_rh2pjkj F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
        if (t5) {
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_spp8lu72pum02));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(25));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8), gm_src8rkcvgj0m67m, 201, 27);
        }
        {
            void * t7 = gm_l0;
            gm_tl7hpf5nlilqq t8;
            gm_f_divisor_71igmiv((void *)&t8, (void *)NULL, cx, NULL, t7, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l1)), ((void *)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t8;
        }
        {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 8);
            gm_t3mf58gv9kf3n t11 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t10));
            gm_trqfvmjtt4sij t12;
            gm_f_empty_req518t((void *)&t12, GM_CONV(gm_cs6mnftt383dnt, t11));
            F.l3 = t12;
        }
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t17 = gm_f_divrem_mag_j637r0g((void *)NULL, cx, NULL, t14, t15, t16);
        if (gm_unw.kind) {
            goto gm_ld3_2;
        }
        void * t18 = gm_l0;
        gm_f_norm_2c73j8u(t18);
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_v2ik7pl(t20);
    }
    {
        void * t22 = (void *)(((uint8_t *)&F.l2) + 16);
        gm_f_deinit_v2ik7pl(t22);
    }
    goto gm_ls23;
gm_ld3_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t25 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_v2ik7pl(t25);
        gm_unw = gm_saved;
    }
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t27 = (void *)(((uint8_t *)&F.l2) + 16);
        gm_f_deinit_v2ik7pl(t27);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls23:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rem_rh2pjkj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_rem_rh2pjkj F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
        if (t5) {
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_spp8lu72pum02));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(25));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8), gm_src8rkcvgj0m67m, 201, 27);
        }
        {
            void * t7 = gm_l0;
            gm_tl7hpf5nlilqq t8;
            gm_f_divisor_71igmiv_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, t7, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l1)), ((void *)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t8;
        }
        {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 8);
            gm_t3mf58gv9kf3n t11 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t10));
            gm_trqfvmjtt4sij t12;
            gm_f_empty_req518t((void *)&t12, GM_CONV(gm_cs6mnftt383dnt, t11));
            F.l3 = t12;
        }
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t17 = gm_f_divrem_mag_j637r0g_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
        if (gm_unw.kind) {
            goto gm_ld3_2;
        }
        void * t18 = gm_l0;
        gm_f_norm_2c73j8u(t18);
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_v2ik7pl(t20);
    }
    {
        void * t22 = (void *)(((uint8_t *)&F.l2) + 16);
        gm_f_deinit_v2ik7pl(t22);
    }
    goto gm_ls23;
gm_ld3_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t25 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_v2ik7pl(t25);
        gm_unw = gm_saved;
    }
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t27 = (void *)(((uint8_t *)&F.l2) + 16);
        gm_f_deinit_v2ik7pl(t27);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls23:;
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
inline __attribute__((aligned(4))) uint64_t gm_f_up_74o3d23(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_up_74o3d23 F;
    gm_b16_8 gm_l0; /* x */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_divrem_mag_j637r0g *)((&F.h)->up))->l17));
    uint8_t t3 = ((t2 == ((uint32_t)0ULL)));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t6 = gm_l1;
        if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_src8rkcvgj0m67m, 45, 28);
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t4) + (uintptr_t)t6 * 8));
        F.ret = t7;
        goto gm_fret;
    }
    uint64_t t8 = gm_l1;
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        void * t10 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t11, gm_src8rkcvgj0m67m, 46, 28);
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)0ULL) * 8));
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_divrem_mag_j637r0g *)((&F.h)->up))->l17));
        unsigned __int128 n14 = (unsigned __int128)t13;
        if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_src8rkcvgj0m67m, 46, 28);
        uint64_t t15 = (uint64_t)((uint64_t)t12 << (int)n14);
        F.ret = t15;
        goto gm_fret;
    }
    void * t16 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t18 = gm_l1;
    if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_src8rkcvgj0m67m, 47, 10);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t16) + (uintptr_t)t18 * 8));
    uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_divrem_mag_j637r0g *)((&F.h)->up))->l17));
    unsigned __int128 n21 = (unsigned __int128)t20;
    if (n21 >= 64) gm_trap_shift((uint64_t)n21, "u64", gm_src8rkcvgj0m67m, 47, 10);
    uint64_t t22 = (uint64_t)((uint64_t)t19 << (int)n21);
    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t25 = gm_l1;
    uint64_t x28 = t25;
    uint64_t r26 = (uint64_t)(x28 - ((uint64_t)1ULL)); bool o27 = r26 > x28;
    if (o27) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 47, 27);
    uint64_t t29 = r26;
    if ((uintptr_t)t29 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t29, t24, gm_src8rkcvgj0m67m, 47, 25);
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t23) + (uintptr_t)t29 * 8));
    uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_divrem_mag_j637r0g *)((&F.h)->up))->l17));
    uint32_t x34 = ((uint32_t)64ULL);
    uint32_t r32 = (uint32_t)(x34 - t31); bool o33 = r32 > x34;
    if (o33) gm_trap("integer overflow in `-`", gm_src8rkcvgj0m67m, 47, 38);
    uint32_t t35 = r32;
    unsigned __int128 n36 = (unsigned __int128)t35;
    if (n36 >= 64) gm_trap_shift((uint64_t)n36, "u64", gm_src8rkcvgj0m67m, 47, 25);
    uint64_t t37 = (uint64_t)(t30 >> (int)n36);
    uint64_t t38 = (uint64_t)(t22 | t37);
    F.ret = t38;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
