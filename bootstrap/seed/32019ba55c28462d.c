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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3t36dlh4g5_t;
typedef struct { uint8_t f0[32]; const void *f1; uint8_t f2[40]; } gm_c7mc3uaor1r_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; } gm_c9kbl60m0p1_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cai164r033u_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; } gm_cev3sfhfj2p_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cigdn81ldc9_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; } gm_cka4oohkshv_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_ctngbflld19_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k03nns2cpek_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0el6r3nr2t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0gap5800iv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4fr9jbjtuo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k52gq7tjre0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9pqmu23ajk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka4u36tp38m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kb94e40l0br_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kb98qp21fd1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbd34hlnp6v_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbt28eca0gu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc790slprb6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdb6puvjcsq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdghfv9giu8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kds0k8jgluo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kg2nu7jeg7q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khlqnpgraph_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjmh68k3rds_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kl5pit792cd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klppibq7t5f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klr3j69lj9a_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmb044qsq6j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kms819qdvgs_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kn2b10r2eae_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq12qnsi1vi_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krj1v53ibu6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktide6mq64e_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktnrulhe6rp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kui3majutd0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kunlj60oree_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kuts1el21d9_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv2p70uk2vo_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_ta606rss5bi4r;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_b16_8 v1; } f1; } gm_t5o0tpv5jka2l;
_Static_assert(sizeof(gm_ta606rss5bi4r) == 64 && _Alignof(gm_ta606rss5bi4r) == 8 && offsetof(gm_ta606rss5bi4r, f0) == 0 && offsetof(gm_ta606rss5bi4r, f1) == 8 && offsetof(gm_ta606rss5bi4r, f2) == 16 && offsetof(gm_ta606rss5bi4r, f3) == 24 && offsetof(gm_ta606rss5bi4r, f4) == 40 && offsetof(gm_ta606rss5bi4r, f5) == 56, "layout of `Target`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t5o0tpv5jka2l) == 40 && _Alignof(gm_t5o0tpv5jka2l) == 8 && offsetof(gm_t5o0tpv5jka2l, f0) == 0 && offsetof(gm_t5o0tpv5jka2l, f1) == 8, "layout of `Unsup!string`");
struct gm_fr_check_triple_defs_f0u44ql {
    gm_frame h;
    gm_ta606rss5bi4r l2; /* tg */
    gm_trqfvmjtt4sij l3; /* parts */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_45c7fbe {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_4kveanr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_line_l6u87p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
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
struct gm_fr_safe_foreign_call_f6mrbu4 {
    gm_frame h;
    void * l0; /* fg */
    gm_trqfvmjtt4sij l9; /* named */
    gm_trqfvmjtt4sij l14; /* lines */
    gm_t5o0tpv5jka2l ret;
    gm_b0_1 w1;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
gm_b0_1 gm_dt3ip07hju0a_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_b0_1 gm_dt3ip07hju0a_1(void *env, gm_node *cx, gm_node *inst, void * a1, void * a2, gm_b16_8 a3, gm_b16_8 a4);
gm_b0_1 gm_dt3ip07hju0a_2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_b0_1 gm_dt3ip07hju0a_3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_b0_1 gm_dt3ip07hju0a_4(void *env, gm_node *cx, gm_node *inst, void * a1, gm_b16_8 a2);
gm_b0_1 gm_dt3ip07hju0a_5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a1, gm_b16_8 a2);
gm_t3mf58gv9kf3n gm_dt3t1u951rul_sjsa68r_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_sjsa68r_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1p1nv1s(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_36hlp7s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_45c7fbe_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4kveanr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7ac47cr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bufvhtk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_terksaa_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
extern const uint8_t gm_c0cvg403c0s[6] __attribute__((aligned(1)));
extern const uint8_t gm_c0fhj0gi05s[2] __attribute__((aligned(1)));
extern const uint8_t gm_c0lqc5l8usq[6] __attribute__((aligned(1)));
extern const uint8_t gm_c0on8osiuo6[5] __attribute__((aligned(1)));
extern const uint8_t gm_c16k3bd560r[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1fmjj3efs7[6] __attribute__((aligned(1)));
extern const uint8_t gm_c1qv4qjgsc9[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1rlmsn234s[7] __attribute__((aligned(1)));
extern const uint8_t gm_c214tpqcg1j[24] __attribute__((aligned(1)));
extern const uint8_t gm_c28e6r6fc17[3] __attribute__((aligned(1)));
extern const uint8_t gm_c2elhq7l2vf[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2jik3onaam[7] __attribute__((aligned(1)));
extern const uint8_t gm_c2t4q8gsqsl[3] __attribute__((aligned(1)));
extern const uint8_t gm_c311b27lqem[5] __attribute__((aligned(1)));
extern const uint8_t gm_c3pju9q9lgj[9] __attribute__((aligned(1)));
extern const gm_c3t36dlh4g5_t gm_c3t36dlh4g5[1] __attribute__((aligned(8)));
extern const uint8_t gm_c4elqijafqs[6] __attribute__((aligned(1)));
extern const uint8_t gm_c4j9utibsmh[6] __attribute__((aligned(1)));
extern const uint8_t gm_c4p7ihe8hno[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4snvpbutlj[1] __attribute__((aligned(1)));
extern const uint8_t gm_c4tkno4ihu4[3] __attribute__((aligned(1)));
extern const uint8_t gm_c532i2qj49b[17] __attribute__((aligned(1)));
extern const uint8_t gm_c55v2d26o12[7] __attribute__((aligned(1)));
extern const uint8_t gm_c59h4efnuab[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5gkjm6q9lt[18] __attribute__((aligned(1)));
extern const uint8_t gm_c5hfgidm9np[1] __attribute__((aligned(1)));
extern const uint8_t gm_c5j2c66qu9e[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5lrgm5j673[5] __attribute__((aligned(1)));
extern const uint8_t gm_c5vlmlnthab[17] __attribute__((aligned(1)));
extern const uint8_t gm_c608elhkbje[16] __attribute__((aligned(4)));
extern const uint8_t gm_c62vr6k5kdo[11] __attribute__((aligned(1)));
extern const uint8_t gm_c653lc0efgo[3] __attribute__((aligned(1)));
extern const uint8_t gm_c68kng0dmc9[4] __attribute__((aligned(1)));
extern const uint8_t gm_c6fgtimd3il[8] __attribute__((aligned(1)));
extern const uint8_t gm_c6glt8b6rqa[5] __attribute__((aligned(1)));
extern const uint8_t gm_c6ojdgkpe75[3] __attribute__((aligned(1)));
extern const uint8_t gm_c71kolrbm15[21] __attribute__((aligned(1)));
extern const uint8_t gm_c78e6kk236b[6] __attribute__((aligned(1)));
extern const gm_c7mc3uaor1r_t gm_c7mc3uaor1r[1] __attribute__((aligned(8)));
extern const uint8_t gm_c7vjsvuchav[4] __attribute__((aligned(1)));
extern const uint8_t gm_c816s01fg7o[9] __attribute__((aligned(1)));
extern const uint8_t gm_c88ce8ib2d1[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8fvd3tv1fs[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8je55vlhur[2] __attribute__((aligned(1)));
extern const uint8_t gm_c8n2snqh7oa[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8umbcba0h7[5] __attribute__((aligned(1)));
extern const uint8_t gm_c91b5015n9t[20] __attribute__((aligned(1)));
extern const uint8_t gm_c99virc36br[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9gbtic0o97[5] __attribute__((aligned(1)));
extern const uint8_t gm_c9ipcrgg7b1[4] __attribute__((aligned(1)));
extern const gm_c9kbl60m0p1_t gm_c9kbl60m0p1[1] __attribute__((aligned(8)));
extern const uint8_t gm_c9oe5gg82p1[2] __attribute__((aligned(1)));
extern const uint8_t gm_c9pbb4tt1vv[4] __attribute__((aligned(1)));
extern const uint8_t gm_ca20oine29q[15] __attribute__((aligned(1)));
extern const uint8_t gm_ca8mmmmm2cq[88] __attribute__((aligned(1)));
extern const uint8_t gm_cada944hsg8[22] __attribute__((aligned(1)));
extern const uint8_t gm_cadtqbi5abt[4] __attribute__((aligned(1)));
extern const gm_cai164r033u_t gm_cai164r033u[1] __attribute__((aligned(8)));
extern const uint8_t gm_can6n7m9ha1[20] __attribute__((aligned(1)));
extern const uint8_t gm_cbata63g83q[3] __attribute__((aligned(1)));
extern const uint8_t gm_cbpnb80vvaq[20] __attribute__((aligned(1)));
extern const uint8_t gm_cbtnl6c752m[6] __attribute__((aligned(1)));
extern const uint8_t gm_ccv8r51in2p[3] __attribute__((aligned(1)));
extern const uint8_t gm_cd4f93fbuq6[2] __attribute__((aligned(1)));
extern const uint8_t gm_cd4r2pn6h58[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd8jnvl8ujg[10] __attribute__((aligned(1)));
extern const uint8_t gm_cde2jmdok3i[1] __attribute__((aligned(4)));
extern const uint8_t gm_cdkanebk3cv[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdmjoiku6kf[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdn7nhdpp7m[4] __attribute__((aligned(1)));
extern const uint8_t gm_cdos8jtiikf[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdvl4a09e32[18] __attribute__((aligned(1)));
extern const uint8_t gm_cdvqet46qb2[2108] __attribute__((aligned(1)));
extern const uint8_t gm_ce60a0uriev[4] __attribute__((aligned(1)));
extern const uint8_t gm_ced26tlh2d3[12] __attribute__((aligned(1)));
extern const uint8_t gm_celsg2idnv3[15] __attribute__((aligned(1)));
extern const uint8_t gm_cengcve4em1[1] __attribute__((aligned(8)));
extern const uint8_t gm_ceq9kh1e7ck[7] __attribute__((aligned(1)));
extern const uint8_t gm_ceu6v9om2dk[15] __attribute__((aligned(1)));
extern const gm_cev3sfhfj2p_t gm_cev3sfhfj2p[1] __attribute__((aligned(8)));
extern const uint8_t gm_cevul129rob[10] __attribute__((aligned(1)));
extern const uint8_t gm_cf5loitcbc7[13] __attribute__((aligned(1)));
extern const uint8_t gm_cfi8o27oni0[3] __attribute__((aligned(1)));
extern const uint8_t gm_cfv7g68ca5r[8] __attribute__((aligned(1)));
extern const uint8_t gm_cfvbofvplh1[3] __attribute__((aligned(1)));
extern const uint8_t gm_cg7qavecf9k[3] __attribute__((aligned(1)));
extern const uint8_t gm_ch79ufn7ic1[13] __attribute__((aligned(1)));
extern const uint8_t gm_chk3efrbh24[14] __attribute__((aligned(1)));
extern const uint8_t gm_chkob26flgg[9] __attribute__((aligned(1)));
extern const uint8_t gm_chu416voice[17] __attribute__((aligned(1)));
extern const uint8_t gm_chu6kqk7n7m[3] __attribute__((aligned(1)));
extern const uint8_t gm_chvvo2jbclb[15] __attribute__((aligned(1)));
extern const uint8_t gm_ci5i3g6ghat[6] __attribute__((aligned(1)));
extern const uint8_t gm_ci5lqgheegc[61] __attribute__((aligned(1)));
extern const gm_cigdn81ldc9_t gm_cigdn81ldc9[1] __attribute__((aligned(8)));
extern const uint8_t gm_cir6vfjt2vb[15] __attribute__((aligned(1)));
extern const uint8_t gm_cj1bcregecg[7] __attribute__((aligned(1)));
extern const uint8_t gm_cj54a3hnqep[7] __attribute__((aligned(1)));
extern const uint8_t gm_cj54d91346t[2] __attribute__((aligned(1)));
extern const uint8_t gm_cjanhpmkq8u[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjf1ntkldrr[7] __attribute__((aligned(1)));
extern const uint8_t gm_ck26cld2a0p[15] __attribute__((aligned(1)));
extern const uint8_t gm_ck4pksg2re9[4] __attribute__((aligned(1)));
extern const gm_cka4oohkshv_t gm_cka4oohkshv[1] __attribute__((aligned(8)));
extern const uint8_t gm_ckahn0ehf27[1] __attribute__((aligned(8)));
extern const uint8_t gm_ckecold1giu[4] __attribute__((aligned(1)));
extern const uint8_t gm_cknark21q5r[14] __attribute__((aligned(1)));
extern const uint8_t gm_cleofv5o9c3[20] __attribute__((aligned(1)));
extern const uint8_t gm_clj49qvgrpn[3] __attribute__((aligned(1)));
extern const uint8_t gm_clps76qnh98[3] __attribute__((aligned(1)));
extern const uint8_t gm_cm9aodfhip7[5] __attribute__((aligned(1)));
extern const uint8_t gm_cmfv96v1t2i[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmpiulpvhp4[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmumimn4u17[6] __attribute__((aligned(1)));
extern const uint8_t gm_cne4qobdkk6[11] __attribute__((aligned(1)));
extern const uint8_t gm_cnf15t9ql2r[13] __attribute__((aligned(1)));
extern const uint8_t gm_cngqmjkctuq[6] __attribute__((aligned(1)));
extern const uint8_t gm_cnk4ekqee10[7] __attribute__((aligned(1)));
extern const uint8_t gm_cnmmbketou1[17] __attribute__((aligned(1)));
extern const uint8_t gm_co4h71b4ie7[10] __attribute__((aligned(1)));
extern const uint8_t gm_co83nucbck7[19] __attribute__((aligned(1)));
extern const uint8_t gm_coj5ig90obd[5] __attribute__((aligned(1)));
extern const uint8_t gm_cojub4vl0oh[5] __attribute__((aligned(1)));
extern const uint8_t gm_cop8vf1t852[5] __attribute__((aligned(1)));
extern const uint8_t gm_cou7r3820fq[8] __attribute__((aligned(1)));
extern const uint8_t gm_cp1oa1pobus[15] __attribute__((aligned(1)));
extern const uint8_t gm_cpgu9hj38k0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpkiil8fc4e[6] __attribute__((aligned(1)));
extern const uint8_t gm_cplbs650oco[4] __attribute__((aligned(1)));
extern const uint8_t gm_cq3c7vejjje[6] __attribute__((aligned(1)));
extern const uint8_t gm_cq3tl31s253[2] __attribute__((aligned(1)));
extern const uint8_t gm_cqa2rv7n0qs[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqb1jv05g6h[6] __attribute__((aligned(1)));
extern const uint8_t gm_cqhg57kpvb6[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqlq1ch69k9[7] __attribute__((aligned(1)));
extern const uint8_t gm_cqq41hlun1j[5] __attribute__((aligned(1)));
extern const uint8_t gm_crgf9erj2li[11] __attribute__((aligned(1)));
extern const uint8_t gm_crllbldg2oo[13] __attribute__((aligned(1)));
extern const uint8_t gm_cro0h2panct[24] __attribute__((aligned(8)));
extern const uint8_t gm_cro12otqfgk[12] __attribute__((aligned(1)));
extern const uint8_t gm_cs2vgeefngo[18] __attribute__((aligned(1)));
extern const uint8_t gm_cs67id93q5r[15] __attribute__((aligned(1)));
extern const uint8_t gm_csombk2s3b3[14] __attribute__((aligned(1)));
extern const uint8_t gm_csov9o3trgf[10] __attribute__((aligned(1)));
extern const uint8_t gm_css0is294pa[5] __attribute__((aligned(1)));
extern const uint8_t gm_css2alumsl1[5] __attribute__((aligned(1)));
extern const uint8_t gm_csugnm93cnb[6] __attribute__((aligned(1)));
extern const uint8_t gm_ct1fm60hrci[4] __attribute__((aligned(1)));
extern const uint8_t gm_ct6asj8mekt[34] __attribute__((aligned(1)));
extern const uint8_t gm_ctdos761qhv[24] __attribute__((aligned(1)));
extern const uint8_t gm_ctf8kltriqb[2] __attribute__((aligned(1)));
extern const uint8_t gm_cthjhcehb2p[13] __attribute__((aligned(1)));
extern const gm_ctngbflld19_t gm_ctngbflld19[1] __attribute__((aligned(8)));
extern const uint8_t gm_ctqojfo7tnc[13] __attribute__((aligned(1)));
extern const uint8_t gm_ctsgq16sumf[3] __attribute__((aligned(1)));
extern const uint8_t gm_cu7epimqni2[3] __attribute__((aligned(1)));
extern const uint8_t gm_cubqnpdse2d[4] __attribute__((aligned(1)));
extern const uint8_t gm_cukkfcs8q9h[12] __attribute__((aligned(1)));
extern const uint8_t gm_cv07oj84h51[17] __attribute__((aligned(1)));
extern const uint8_t gm_cv2uu36470m[4] __attribute__((aligned(1)));
extern const uint8_t gm_cv9tu098eh9[12] __attribute__((aligned(1)));
extern const uint8_t gm_cvlofh4n4fn[23] __attribute__((aligned(1)));
extern void *const gm_hd3ip07hju0a[];
extern void *const gm_hd3t1u951rul_sjsa68r[];
extern void *const gm_hl6s5gct9vkh_sso7d0d[];
extern void *const gm_hl6srek0vftc_sso7d0d[];
extern void *const gm_hl768apdfo08_sso7d0d[];
extern void *const gm_hl8ubgvihbvs_sso7d0d[];
extern void *const gm_hlmerj10poo3_sso7d0d[];
extern void *const gm_hls6rnbntl3a[];
extern void *const gm_hltgqqtdsnos_sso7d0d[];
extern const gm_k03nns2cpek_t gm_k03nns2cpek[1] __attribute__((aligned(8)));
extern const gm_k0el6r3nr2t_t gm_k0el6r3nr2t[1] __attribute__((aligned(8)));
extern const gm_k0gap5800iv_t gm_k0gap5800iv[1] __attribute__((aligned(8)));
extern const gm_k4fr9jbjtuo_t gm_k4fr9jbjtuo[1] __attribute__((aligned(8)));
extern const gm_k52gq7tjre0_t gm_k52gq7tjre0[1] __attribute__((aligned(8)));
extern const gm_k9pqmu23ajk_t gm_k9pqmu23ajk[1] __attribute__((aligned(8)));
extern const gm_ka4u36tp38m_t gm_ka4u36tp38m[1] __attribute__((aligned(8)));
extern const gm_kb94e40l0br_t gm_kb94e40l0br[1] __attribute__((aligned(8)));
extern const gm_kb98qp21fd1_t gm_kb98qp21fd1[1] __attribute__((aligned(8)));
extern const gm_kbd34hlnp6v_t gm_kbd34hlnp6v[1] __attribute__((aligned(8)));
extern const gm_kbt28eca0gu_t gm_kbt28eca0gu[1] __attribute__((aligned(8)));
extern const gm_kc790slprb6_t gm_kc790slprb6[1] __attribute__((aligned(8)));
extern const gm_kdb6puvjcsq_t gm_kdb6puvjcsq[1] __attribute__((aligned(8)));
extern const gm_kdghfv9giu8_t gm_kdghfv9giu8[1] __attribute__((aligned(8)));
extern const gm_kds0k8jgluo_t gm_kds0k8jgluo[1] __attribute__((aligned(8)));
extern const gm_kg2nu7jeg7q_t gm_kg2nu7jeg7q[1] __attribute__((aligned(8)));
extern const gm_khlqnpgraph_t gm_khlqnpgraph[1] __attribute__((aligned(8)));
extern const gm_kjmh68k3rds_t gm_kjmh68k3rds[1] __attribute__((aligned(8)));
extern const gm_kl5pit792cd_t gm_kl5pit792cd[1] __attribute__((aligned(8)));
extern const gm_klppibq7t5f_t gm_klppibq7t5f[1] __attribute__((aligned(8)));
extern const gm_klr3j69lj9a_t gm_klr3j69lj9a[1] __attribute__((aligned(8)));
extern const gm_kmb044qsq6j_t gm_kmb044qsq6j[1] __attribute__((aligned(8)));
extern const gm_kms819qdvgs_t gm_kms819qdvgs[1] __attribute__((aligned(8)));
extern const gm_kn2b10r2eae_t gm_kn2b10r2eae[1] __attribute__((aligned(8)));
extern const gm_kq12qnsi1vi_t gm_kq12qnsi1vi[1] __attribute__((aligned(8)));
extern const gm_krj1v53ibu6_t gm_krj1v53ibu6[1] __attribute__((aligned(8)));
extern const gm_ktide6mq64e_t gm_ktide6mq64e[1] __attribute__((aligned(8)));
extern const gm_ktnrulhe6rp_t gm_ktnrulhe6rp[1] __attribute__((aligned(8)));
extern const gm_kui3majutd0_t gm_kui3majutd0[1] __attribute__((aligned(8)));
extern const gm_kunlj60oree_t gm_kunlj60oree[1] __attribute__((aligned(8)));
extern const gm_kuts1el21d9_t gm_kuts1el21d9[1] __attribute__((aligned(8)));
extern const gm_kv2p70uk2vo_t gm_kv2p70uk2vo[1] __attribute__((aligned(8)));
extern const uint8_t gm_s014h3o6j2aj2[21];
extern const uint8_t gm_s018g1qkt4p93[9];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s0553bqciki4r[17];
extern const uint8_t gm_s08dcqdp58r5f[3];
extern const uint8_t gm_s0bmhg7t703ts[22];
extern const uint8_t gm_s0dtioet3p4f6[23];
extern const uint8_t gm_s0eqj4lpigq5t[7];
extern const uint8_t gm_s0ffe093dar6e[19];
extern const uint8_t gm_s0jhhkkbgc6ks[18];
extern const uint8_t gm_s0lh70hs4of8e[22];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0o39b1dtkr0r[26];
extern const uint8_t gm_s0of5gcf1i7ic[29];
extern const uint8_t gm_s0r9vb1qh90ue[116];
extern const uint8_t gm_s0s0al93tca7f[10];
extern const uint8_t gm_s0si75ormd2gn[15];
extern const uint8_t gm_s0tfhmgv1pal7[9];
extern const uint8_t gm_s0tjng49g04bk[15];
extern const uint8_t gm_s10h2l469ha76[77];
extern const uint8_t gm_s11md0m8iil36[10];
extern const uint8_t gm_s14t17ot1k4lh[24];
extern const uint8_t gm_s15gg5sblr4kl[4];
extern const uint8_t gm_s16bsnuu7i04s[3];
extern const uint8_t gm_s16dlpkbbl1iu[10];
extern const uint8_t gm_s17ncdq0e5tgu[62];
extern const uint8_t gm_s18e8dmribdb3[7];
extern const uint8_t gm_s1aecjev6ahg8[5];
extern const uint8_t gm_s1ak5vhpqj4ju[5];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1d20j48bjjln[12];
extern const uint8_t gm_s1d982oimmu24[7];
extern const uint8_t gm_s1dbslfck7laf[3];
extern const uint8_t gm_s1emqv9srjhhk[38];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1h7mtra40rtr[16];
extern const uint8_t gm_s1hbm05s14qo4[30];
extern const uint8_t gm_s1hha8fc2kd79[18];
extern const uint8_t gm_s1ika2tkjqt8k[46];
extern const uint8_t gm_s1ishc3mvan41[31];
extern const uint8_t gm_s1j5448m6ruti[10];
extern const uint8_t gm_s1jboc8lkvac0[6];
extern const uint8_t gm_s1k0n7mooc9hc[12];
extern const uint8_t gm_s1k6vrpuaktdj[13];
extern const uint8_t gm_s1lekaltijhvv[8];
extern const uint8_t gm_s1mvm8h5dem7h[13];
extern const uint8_t gm_s1nvbb638rr96[8];
extern const uint8_t gm_s1objv452j1q2[11];
extern const uint8_t gm_s1okgcsikv9p1[38];
extern const uint8_t gm_s1r58jmps9mcc[7];
extern const uint8_t gm_s1tqe3mtj6vb1[8];
extern const uint8_t gm_s1v98b8mab0uo[13];
extern const uint8_t gm_s1vmtsmtbio1j[15];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s20ceq2pdpd1i[14];
extern const uint8_t gm_s20qcu4sv6mcn[19];
extern const uint8_t gm_s20tdu9mtc6fi[8];
extern const uint8_t gm_s22tv9c5r20tl[4];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s26cjdp185rsj[16];
extern const uint8_t gm_s26crtotu14pn[3];
extern const uint8_t gm_s27jprdv4pn6e[10];
extern const uint8_t gm_s2a9t8smkevg0[4];
extern const uint8_t gm_s2buj1uhvd9a3[12];
extern const uint8_t gm_s2d2ar24n4if2[6];
extern const uint8_t gm_s2dssfe3261t2[2];
extern const uint8_t gm_s2ea46cnsj1sj[20];
extern const uint8_t gm_s2g391595qd1n[10];
extern const uint8_t gm_s2gnpj7k4l22n[2];
extern const uint8_t gm_s2jtuqdm8l0rd[6];
extern const uint8_t gm_s2kg96lb0hss7[28];
extern const uint8_t gm_s2lhokjucfplm[10];
extern const uint8_t gm_s2lp50v0ld3h3[12];
extern const uint8_t gm_s2lvi3hi0vkjl[30];
extern const uint8_t gm_s2n2ugogq2cq2[24];
extern const uint8_t gm_s2nom8f2fno3v[62];
extern const uint8_t gm_s2odv5tht4lj8[20];
extern const uint8_t gm_s2qk17n09116b[14];
extern const uint8_t gm_s2r68j08i2lia[5];
extern const uint8_t gm_s2romvl7mushg[35];
extern const uint8_t gm_s2sghqjh0qbk9[8];
extern const uint8_t gm_s2u0i5o1ej1mg[10];
extern const uint8_t gm_s2u7k18iev3v2[4];
extern const uint8_t gm_s2u7kalhku9i5[152];
extern const uint8_t gm_s2uam2aooc619[4];
extern const uint8_t gm_s2v8uomf8pkfv[13];
extern const uint8_t gm_s312ibu3ccl18[12];
extern const uint8_t gm_s315r4147rf48[40];
extern const uint8_t gm_s329kcr9363eu[11];
extern const uint8_t gm_s32oh2ue3o8m5[8];
extern const uint8_t gm_s3385032lmmqq[24];
extern const uint8_t gm_s33fm62gcdbhu[11];
extern const uint8_t gm_s33h2lce46bnm[9];
extern const uint8_t gm_s361hl447ggcv[20];
extern const uint8_t gm_s38qa2pnnt0lv[25];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s3a1gf31m3ei6[10];
extern const uint8_t gm_s3cu59itn73k7[23];
extern const uint8_t gm_s3d0v42kavhv7[19];
extern const uint8_t gm_s3gftv3r0boaq[5];
extern const uint8_t gm_s3jflb7gdk32k[32];
extern const uint8_t gm_s3mbo1s262isg[14];
extern const uint8_t gm_s3md83t7b4thr[10];
extern const uint8_t gm_s3nknbqjesra1[19];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3phpt25k93cc[39];
extern const uint8_t gm_s3pufl09hvbbf[6];
extern const uint8_t gm_s3qe1mopr7nu4[46];
extern const uint8_t gm_s3qkaiilgfm84[8];
extern const uint8_t gm_s3sgbpnnlr6sb[5];
extern const uint8_t gm_s3ss0hcg1h7js[7];
extern const uint8_t gm_s3tacjdl2ciei[13];
extern const uint8_t gm_s4108vvmvu0gn[70];
extern const uint8_t gm_s44hmpi9drj41[24];
extern const uint8_t gm_s48o8olsbqnph[12];
extern const uint8_t gm_s48vlq6lddb8m[29];
extern const uint8_t gm_s49o1oiv7k0po[4];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4acc6d5101lp[45];
extern const uint8_t gm_s4be485tkfn41[15];
extern const uint8_t gm_s4dqb8b35j0gp[24];
extern const uint8_t gm_s4e3q3n6msi6m[6];
extern const uint8_t gm_s4efr72f9s8j4[29];
extern const uint8_t gm_s4gda3ab1m4m9[54];
extern const uint8_t gm_s4j1eg5g5a64h[5];
extern const uint8_t gm_s4j3ecogbjkvn[13];
extern const uint8_t gm_s4jrltvkedvou[31];
extern const uint8_t gm_s4k5q4ehrakfe[15];
extern const uint8_t gm_s4l3p0f0c6mmc[44];
extern const uint8_t gm_s4l676io35g5u[12];
extern const uint8_t gm_s4ld5r1oi34jh[18];
extern const uint8_t gm_s4lqerquprpco[20];
extern const uint8_t gm_s4p5imo39raaq[40];
extern const uint8_t gm_s4qt17ehf3kel[16];
extern const uint8_t gm_s4tgvb7s2dbuj[20];
extern const uint8_t gm_s4ufkrqv2ag7g[7];
extern const uint8_t gm_s4uh375udgni3[206];
extern const uint8_t gm_s4ujp5fsfjtut[8];
extern const uint8_t gm_s4v09sn49l08n[7];
extern const uint8_t gm_s50pmptf3idds[2];
extern const uint8_t gm_s51b4e3pfnsq3[11];
extern const uint8_t gm_s52jn4s18md6n[16];
extern const uint8_t gm_s52ul4dg63jhe[11];
extern const uint8_t gm_s549ovfagm2jd[78];
extern const uint8_t gm_s54fgk81cum2e[18];
extern const uint8_t gm_s57gb1er2jfuk[127];
extern const uint8_t gm_s57nltf5qe9ik[35];
extern const uint8_t gm_s59324ebn9ll6[43];
extern const uint8_t gm_s5a98jvj83tqj[16];
extern const uint8_t gm_s5aj93skvhpnl[17];
extern const uint8_t gm_s5bh8t3p9l4nk[16];
extern const uint8_t gm_s5bj9cslts4df[34];
extern const uint8_t gm_s5bohs6opthjm[24];
extern const uint8_t gm_s5dpb04jti9nb[17];
extern const uint8_t gm_s5dqpb4hur24f[37];
extern const uint8_t gm_s5ekjpc01hg0v[6];
extern const uint8_t gm_s5f8d96lgq0sb[17];
extern const uint8_t gm_s5gkblcfbl1mv[121];
extern const uint8_t gm_s5glpb7fbtk4c[27];
extern const uint8_t gm_s5gn6cmh4thug[38];
extern const uint8_t gm_s5h56l0rhp6cl[6];
extern const uint8_t gm_s5hp4n46rtp6j[15];
extern const uint8_t gm_s5irlrsnb30cc[24];
extern const uint8_t gm_s5j95frjqt5af[8];
extern const uint8_t gm_s5jtsqa43tb6m[14];
extern const uint8_t gm_s5k1c58je5d4s[25];
extern const uint8_t gm_s5k1m00kjtc17[14];
extern const uint8_t gm_s5le7rpnp1iq6[9];
extern const uint8_t gm_s5nig6ebl26qo[61];
extern const uint8_t gm_s5pra70i8o734[14];
extern const uint8_t gm_s5qkai093c1q0[6];
extern const uint8_t gm_s5qpqp0tch0l9[7];
extern const uint8_t gm_s5u07ahpa78ud[27];
extern const uint8_t gm_s5us2hgd173vu[27];
extern const uint8_t gm_s5vakuk6ui4kj[9];
extern const uint8_t gm_s60n1k0cqjuaq[144];
extern const uint8_t gm_s61oa7qjdgj6d[57];
extern const uint8_t gm_s677r76pa1oks[7];
extern const uint8_t gm_s69bsqmeda76v[55];
extern const uint8_t gm_s6aamtn65omr1[7];
extern const uint8_t gm_s6bbu24cfq0ok[14];
extern const uint8_t gm_s6c128h826nsg[25];
extern const uint8_t gm_s6ccueucpa122[6];
extern const uint8_t gm_s6d57grm686e3[27];
extern const uint8_t gm_s6dpovcf17va4[4];
extern const uint8_t gm_s6g1iihs2bped[46];
extern const uint8_t gm_s6g1vvoofsgo5[21];
extern const uint8_t gm_s6hq50r4rk7e6[26];
extern const uint8_t gm_s6i2dst792b3t[54];
extern const uint8_t gm_s6i6nejkismkj[8];
extern const uint8_t gm_s6iuue4hdrbt9[5];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6kke10o4lf1a[153];
extern const uint8_t gm_s6mimndcv0cge[4];
extern const uint8_t gm_s6n54ifc6n4r8[13];
extern const uint8_t gm_s6qihcjfe8481[10];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6vg88ce880ha[13];
extern const uint8_t gm_s6vvtrmtnt3j1[5];
extern const uint8_t gm_s71idfs8d1gmo[12];
extern const uint8_t gm_s72hk5u5ngq4i[11];
extern const uint8_t gm_s73vt0nuu7890[28];
extern const uint8_t gm_s75m3dt9015lh[15];
extern const uint8_t gm_s76hg0po5usup[9];
extern const uint8_t gm_s79el5a3kii78[12];
extern const uint8_t gm_s79s3h98matgr[6];
extern const uint8_t gm_s7a42e93eb2m6[15];
extern const uint8_t gm_s7ah1q5ah26rj[12];
extern const uint8_t gm_s7atji10aaq5k[7];
extern const uint8_t gm_s7bj0qegifs5j[64];
extern const uint8_t gm_s7bpqsd6i8gc3[15];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7d1d0uk71q3u[19];
extern const uint8_t gm_s7doqph2gqafo[60];
extern const uint8_t gm_s7ekc2mcasshc[10];
extern const uint8_t gm_s7f8crhgefl4u[28];
extern const uint8_t gm_s7fe51b314hmf[7];
extern const uint8_t gm_s7j1ioljmsuka[19];
extern const uint8_t gm_s7jii1t87tmk5[36];
extern const uint8_t gm_s7lavhjsa5dc0[62];
extern const uint8_t gm_s7p349cm5h5jf[20];
extern const uint8_t gm_s7pbrplgjr4cq[11];
extern const uint8_t gm_s7pf02g8b6p6a[57];
extern const uint8_t gm_s7svim2n95chf[25];
extern const uint8_t gm_s7u3qhd03rfo3[17];
extern const uint8_t gm_s7ucknluds45h[5];
extern const uint8_t gm_s7v0kgsq3q7vf[57];
extern const uint8_t gm_s80p0ld1j6rfg[10];
extern const uint8_t gm_s80t4sc5bf88n[82];
extern const uint8_t gm_s81ppjm26jd5s[148];
extern const uint8_t gm_s83fjuj3ldigp[24];
extern const uint8_t gm_s852r4rtnj5dj[54];
extern const uint8_t gm_s86hrpo8kpcjh[24];
extern const uint8_t gm_s86js8lt7ibda[48];
extern const uint8_t gm_s873ct0as0vg4[48];
extern const uint8_t gm_s886i1jdl9jrl[13];
extern const uint8_t gm_s89gtqa9dnss0[35];
extern const uint8_t gm_s89j7s4avcmfs[28];
extern const uint8_t gm_s8aupotg4okcv[103];
extern const uint8_t gm_s8de5r2vp8807[20];
extern const uint8_t gm_s8eis4410oprq[21];
extern const uint8_t gm_s8krdq6a1r5nt[53];
extern const uint8_t gm_s8l5u1ln9m2k0[58];
extern const uint8_t gm_s8lkplgn6m7u9[8];
extern const uint8_t gm_s8nqtbn86t1qf[16];
extern const uint8_t gm_s8ovik98r39ct[13];
extern const uint8_t gm_s8ql024s4v28d[40];
extern const uint8_t gm_s8qpjmalo4drt[13];
extern const uint8_t gm_s8rsdirj4dmun[4];
extern const uint8_t gm_s8sgor7rtmf0c[16];
extern const uint8_t gm_s8sl52ot187i2[50];
extern const uint8_t gm_s8tcfoh4csv95[21];
extern const uint8_t gm_s8tq0rdmthkth[16];
extern const uint8_t gm_s8uplmiglsqkm[15];
extern const uint8_t gm_s8v8krjfns655[20];
extern const uint8_t gm_s8vjpeo1vp60m[16];
extern const uint8_t gm_s90v506qgl3r0[11];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s92bsau1tocac[12];
extern const uint8_t gm_s959ni36b80a4[4];
extern const uint8_t gm_s988kcbq5r7tp[14];
extern const uint8_t gm_s99scb3gc7vkm[29];
extern const uint8_t gm_s9aatfmgqhb47[7];
extern const uint8_t gm_s9c401vrbc2lj[21];
extern const uint8_t gm_s9co2b6h6nhos[16];
extern const uint8_t gm_s9d8lr4ogalse[23];
extern const uint8_t gm_s9e7jg1nv469k[6];
extern const uint8_t gm_s9es2tos1bhfp[5];
extern const uint8_t gm_s9f47s6tkuln3[42];
extern const uint8_t gm_s9grtrvtmi962[8];
extern const uint8_t gm_s9j0jokaa6cqi[113];
extern const uint8_t gm_s9k65bfq9n6l0[14];
extern const uint8_t gm_s9lc9q0nba0ng[8];
extern const uint8_t gm_s9lh30p1g8vti[54];
extern const uint8_t gm_s9lvs84vghure[12];
extern const uint8_t gm_s9mobcuagvrqt[26];
extern const uint8_t gm_s9nuud03bu2mh[11];
extern const uint8_t gm_s9ol82jrvi3ma[4];
extern const uint8_t gm_s9qv939r7cv21[88];
extern const uint8_t gm_s9rk6ipadg2pq[111];
extern const uint8_t gm_s9sev457i3j7n[5];
extern const uint8_t gm_s9tnrhv72lohp[8];
extern const uint8_t gm_s9u1dek1h1q8t[5];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa027i133kcv3[4];
extern const uint8_t gm_sa0fq0bcucas2[13];
extern const uint8_t gm_sa10lthaugqih[45];
extern const uint8_t gm_sa349un8b060v[19];
extern const uint8_t gm_sa39uag0oed9a[16];
extern const uint8_t gm_sa9sfrgc5vaao[5];
extern const uint8_t gm_saajlvjbobv7s[8];
extern const uint8_t gm_sab3up0q2ufi2[37];
extern const uint8_t gm_sadte2ukivobf[28];
extern const uint8_t gm_safiul2d9a6fl[14];
extern const uint8_t gm_safvj03783ie0[65];
extern const uint8_t gm_sagpv7fgcnm3e[64];
extern const uint8_t gm_sahim4484f9l7[3];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sal17k00cm1q9[23];
extern const uint8_t gm_sannl4idt68d4[42];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saqgvkkehjsjb[33];
extern const uint8_t gm_saqhrs072atsq[10];
extern const uint8_t gm_sar7ovt8nasdo[8];
extern const uint8_t gm_sau1b8ivpr0us[8];
extern const uint8_t gm_sb35te3dpkhv1[13];
extern const uint8_t gm_sb5it581p5nll[5];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb7lq2a8rdpq3[10];
extern const uint8_t gm_sb8c0irhu65ra[140];
extern const uint8_t gm_sb8kl54a499bf[7];
extern const uint8_t gm_sb9k4ip91d7oa[6];
extern const uint8_t gm_sbel6qookv0gl[54];
extern const uint8_t gm_sbf8eactntf1g[21];
extern const uint8_t gm_sbgj0biroecr0[13];
extern const uint8_t gm_sbh3nm117l7ra[35];
extern const uint8_t gm_sbl3pbs9195ho[4];
extern const uint8_t gm_sblao71d2av8h[22];
extern const uint8_t gm_sbmtphtelgust[29];
extern const uint8_t gm_sbngfgv31nmur[61];
extern const uint8_t gm_sbo52miqad506[4];
extern const uint8_t gm_sbolq9au959ov[24];
extern const uint8_t gm_sbrifoc7ea21m[7];
extern const uint8_t gm_sbrr14r7dj3rt[9];
extern const uint8_t gm_sbrtnmpf78kqq[10];
extern const uint8_t gm_sbs1lj6q8rfiu[44];
extern const uint8_t gm_sbtnbgj3h592u[19];
extern const uint8_t gm_sbu703qe4navl[5];
extern const uint8_t gm_sbu9dvh1hebne[26];
extern const uint8_t gm_sc0n2423qj2f3[117];
extern const uint8_t gm_sc103nruhmor7[3];
extern const uint8_t gm_sc24a25pi012e[8];
extern const uint8_t gm_sc4bbv9gsjj4b[8];
extern const uint8_t gm_sc6a0bb061ml0[4];
extern const uint8_t gm_sc6rpd4ht7619[4];
extern const uint8_t gm_scdriceva0ei2[11];
extern const uint8_t gm_scedkbh0j6d78[6];
extern const uint8_t gm_scfaafge0117j[7];
extern const uint8_t gm_scfb66ogf0spa[19];
extern const uint8_t gm_sch2ljca2kt47[12];
extern const uint8_t gm_schgt5qiipu2t[7];
extern const uint8_t gm_schoa5c6an89v[9];
extern const uint8_t gm_sck2rq9li012q[23];
extern const uint8_t gm_sckeklr60tlq3[34];
extern const uint8_t gm_scl6o9c83k1ou[23];
extern const uint8_t gm_scmupuja2g6ae[25];
extern const uint8_t gm_scnb11g2ghrd0[35];
extern const uint8_t gm_scohuf4dfj32r[37];
extern const uint8_t gm_scp8gj1kjauec[29];
extern const uint8_t gm_scq4j3j3c00j6[41];
extern const uint8_t gm_scstobchrdgiu[67];
extern const uint8_t gm_scte4ush0iqha[7];
extern const uint8_t gm_sd276t5aajuq8[3];
extern const uint8_t gm_sd7guj32ltqh8[47];
extern const uint8_t gm_sdbk1l5f0ecj0[46];
extern const uint8_t gm_sdcigk5ajbcfi[68];
extern const uint8_t gm_sdckdu8fe6iog[7];
extern const uint8_t gm_sdfgja91lo79d[116];
extern const uint8_t gm_sdib10lkj65nm[45];
extern const uint8_t gm_sdjba9ailb8m1[4];
extern const uint8_t gm_sdjfsrjr2b2ke[2];
extern const uint8_t gm_sdjk9c005ec9t[13];
extern const uint8_t gm_sdk5n6a42f7nl[3];
extern const uint8_t gm_sdkht7hv4j4q6[32];
extern const uint8_t gm_sdl79mh8cjas1[24];
extern const uint8_t gm_sdori1qhqiv1t[42];
extern const uint8_t gm_sdugj3qbhl84q[5];
extern const uint8_t gm_sdujhgrk0oln8[5];
extern const uint8_t gm_sdv6tt97thssp[22];
extern const uint8_t gm_sdvlseva8qvl4[77];
extern const uint8_t gm_sdvpeftn9n4aa[7];
extern const uint8_t gm_se1k4nnvujhnh[63];
extern const uint8_t gm_se3smlbkt8d02[37];
extern const uint8_t gm_se5tulnsn3o9s[10];
extern const uint8_t gm_se7h6nse0tc33[26];
extern const uint8_t gm_se7oqjo2sonp9[9];
extern const uint8_t gm_se8cpd8s09lkc[13];
extern const uint8_t gm_se8ggmq7h9bin[35];
extern const uint8_t gm_sea3fo99uorj3[15];
extern const uint8_t gm_sebojpbfjfgaf[3];
extern const uint8_t gm_sedq8b22f9agn[91];
extern const uint8_t gm_sefm4vafv1a3l[3];
extern const uint8_t gm_seg5mo9lt1vgq[11];
extern const uint8_t gm_seglpsc899j08[11];
extern const uint8_t gm_segv6dkv6t4tr[7];
extern const uint8_t gm_seiuio4eghuvu[19];
extern const uint8_t gm_sek0ue1rtvb2r[3];
extern const uint8_t gm_sel2c30qvm74f[7];
extern const uint8_t gm_selmorb0539e5[5];
extern const uint8_t gm_semf7otcecc6i[5];
extern const uint8_t gm_serjhblmoqpk4[15];
extern const uint8_t gm_set3pi1jhetbi[7];
extern const uint8_t gm_sf3fmcr9mrflm[15];
extern const uint8_t gm_sf46mekb18qm8[14];
extern const uint8_t gm_sf5llhuhdlajp[9];
extern const uint8_t gm_sf8e06i5juo6a[29];
extern const uint8_t gm_sfaeuqh39av6i[28];
extern const uint8_t gm_sfc624hllrs4g[6];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfeuhas7a05k6[6];
extern const uint8_t gm_sfh7t0gvf9bnt[5];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_sfir6p8a22i6s[31];
extern const uint8_t gm_sfk3r5va3vobm[5];
extern const uint8_t gm_sfk8bttmvd7ig[7];
extern const uint8_t gm_sfknvqdnjah7l[18];
extern const uint8_t gm_sfkrpkv21b1rq[4];
extern const uint8_t gm_sflhdmiiuubcb[9];
extern const uint8_t gm_sfm739ta4hkl2[6];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmkp2cto0rtg[24];
extern const uint8_t gm_sfr3tv65k63d4[16];
extern const uint8_t gm_sfrdbcc53tuv9[18];
extern const uint8_t gm_sfsnsm5njae7n[19];
extern const uint8_t gm_sfvbeam2o42hd[38];
extern const uint8_t gm_sg0bllfnuem4g[7];
extern const uint8_t gm_sg1uf2uigo01q[27];
extern const uint8_t gm_sg398rgmck67b[4];
extern const uint8_t gm_sg3ba4vpic0jb[19];
extern const uint8_t gm_sg46oe1nh64ub[9];
extern const uint8_t gm_sg4h3bjeu6uen[34];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg5o5gf2u71g7[9];
extern const uint8_t gm_sg7n1u5l63uaa[9];
extern const uint8_t gm_sgbcvt6rqctvd[7];
extern const uint8_t gm_sgcf5d2ehk7co[12];
extern const uint8_t gm_sgdopr7odbih9[10];
extern const uint8_t gm_sgfimrikqr96j[48];
extern const uint8_t gm_sgfogrdt8f9ab[10];
extern const uint8_t gm_sgge76tb2bmvi[32];
extern const uint8_t gm_sghk06svnbp7m[40];
extern const uint8_t gm_sgie3las787c9[31];
extern const uint8_t gm_sgip9ekbho6mc[11];
extern const uint8_t gm_sgjp5nurn7jdm[8];
extern const uint8_t gm_sgl9gdsg0790n[20];
extern const uint8_t gm_sgm565ktbj9ua[12];
extern const uint8_t gm_sgmep2sbh4p96[9];
extern const uint8_t gm_sgn7os0uu9nsh[6];
extern const uint8_t gm_sgn9uq6nipp5t[33];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgrpmaenv85i1[73];
extern const uint8_t gm_sgs96ai7rj93j[17];
extern const uint8_t gm_sgsd94uuisj8t[73];
extern const uint8_t gm_sgu789edodj19[70];
extern const uint8_t gm_sgukm1evmrjal[4];
extern const uint8_t gm_sh0huebkcvk29[20];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh43rpq1oqm5d[6];
extern const uint8_t gm_sh4i1199g8vkm[46];
extern const uint8_t gm_sh50kc23mi3vj[36];
extern const uint8_t gm_sh6h8rdicu443[23];
extern const uint8_t gm_sh82kb30j72sh[50];
extern const uint8_t gm_sh9g09icusqpu[14];
extern const uint8_t gm_shduoffa5u7ug[4];
extern const uint8_t gm_shh36vc8p1t4e[7];
extern const uint8_t gm_shhak6l2rrn43[15];
extern const uint8_t gm_shi1bosemf4bj[17];
extern const uint8_t gm_shiueud3hvtif[49];
extern const uint8_t gm_shj3jonnfj09m[8];
extern const uint8_t gm_shja5bmmh8ag2[30];
extern const uint8_t gm_shkhe2ptevja3[18];
extern const uint8_t gm_shl0ucmfrvk77[54];
extern const uint8_t gm_shlds5pd69pfn[16];
extern const uint8_t gm_shmagm5r3lrfl[25];
extern const uint8_t gm_shmdne5cle16i[8];
extern const uint8_t gm_shnig5tqtdedi[4];
extern const uint8_t gm_shptrfbv5pcir[7];
extern const uint8_t gm_shqseesnqrpjf[22];
extern const uint8_t gm_shr2dul5unlgn[16];
extern const uint8_t gm_shrlc4g1vtjsu[47];
extern const uint8_t gm_sht5g388qmj1f[15];
extern const uint8_t gm_shv4snn6f8hcr[29];
extern const uint8_t gm_si242242iachm[10];
extern const uint8_t gm_si430gujtnl9u[11];
extern const uint8_t gm_si4958uliigb9[20];
extern const uint8_t gm_si4k9tiofr8t2[7];
extern const uint8_t gm_si5jb1hd2qqp1[12];
extern const uint8_t gm_si6sr5gqkcui7[6];
extern const uint8_t gm_si7hg8a0jmhu5[3];
extern const uint8_t gm_si7pm1nlmobd4[19];
extern const uint8_t gm_si8s9ids0otre[44];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_siclrvk4249jc[40];
extern const uint8_t gm_sicq0s9qknrke[25];
extern const uint8_t gm_siddm9qkt382a[15];
extern const uint8_t gm_sidnluipf6dvu[21];
extern const uint8_t gm_sig89vu0mvqtm[19];
extern const uint8_t gm_sihdt3ld7f53j[16];
extern const uint8_t gm_siiln09e6475q[5];
extern const uint8_t gm_sijs25uglkpn8[9];
extern const uint8_t gm_sikspprj7od7l[43];
extern const uint8_t gm_simmbi8o1lo4k[46];
extern const uint8_t gm_siopg3b55pic9[12];
extern const uint8_t gm_sipnguisfnjrj[49];
extern const uint8_t gm_sj0ah0ccdpkiu[46];
extern const uint8_t gm_sj0qpc1n9qui9[7];
extern const uint8_t gm_sj1gcl0qo4i9p[7];
extern const uint8_t gm_sj1m58fkg956m[8];
extern const uint8_t gm_sj21lfdl9q0t4[6];
extern const uint8_t gm_sj3ehailc2pgo[52];
extern const uint8_t gm_sj7s3tnnvob4e[9];
extern const uint8_t gm_sj8b32e846r90[11];
extern const uint8_t gm_sj8jqb9ocvhbk[18];
extern const uint8_t gm_sj9s3rn9m1itt[9];
extern const uint8_t gm_sjdmecn43mg7g[5];
extern const uint8_t gm_sje5p1r4d76uk[57];
extern const uint8_t gm_sjeoqheucmn3m[19];
extern const uint8_t gm_sjerq54hvns79[11];
extern const uint8_t gm_sjfpr08jc3ep1[23];
extern const uint8_t gm_sjfqm9gvu1om9[8];
extern const uint8_t gm_sjgjjqhek1h0r[17];
extern const uint8_t gm_sjid61i849qic[3];
extern const uint8_t gm_sjkj5g78lejrj[4];
extern const uint8_t gm_sjlci8b0qvbpc[3];
extern const uint8_t gm_sjlktf1otofg9[10];
extern const uint8_t gm_sjltai3b82h79[4];
extern const uint8_t gm_sjm2vqdj9hddi[51];
extern const uint8_t gm_sjmmigkb19htg[4];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjoj5mss14s83[6];
extern const uint8_t gm_sjojf6rrbl49u[6];
extern const uint8_t gm_sjqk113ohikfd[50];
extern const uint8_t gm_sjqmjo9ak50j8[5];
extern const uint8_t gm_sjrn9tflr05vm[13];
extern const uint8_t gm_sk1r7pi2u5lgg[7];
extern const uint8_t gm_sk31jlojfl0rr[8];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk88tp2337lf6[13];
extern const uint8_t gm_ska87i9f7924f[8];
extern const uint8_t gm_skdgk7g9hikg0[25];
extern const uint8_t gm_skefd3dps40es[40];
extern const uint8_t gm_skeo8nnnc4o7f[40];
extern const uint8_t gm_skg4icucm86t1[14];
extern const uint8_t gm_skgcaidqnnhjr[11];
extern const uint8_t gm_skgi9mukd7uaa[4];
extern const uint8_t gm_skj7cpsc7j6g9[5];
extern const uint8_t gm_skkpbu0t25nrh[28];
extern const uint8_t gm_skn7gps778eo2[3];
extern const uint8_t gm_sko48juemga53[34];
extern const uint8_t gm_sko6jp7sp8n3u[31];
extern const uint8_t gm_skocj074p3r97[9];
extern const uint8_t gm_skpna6jsqumoc[9];
extern const uint8_t gm_sks5shc2qs9ve[49];
extern const uint8_t gm_sktf16uersaon[9];
extern const uint8_t gm_skvch52visg8i[13];
extern const uint8_t gm_sl1a3p7pocs82[15];
extern const uint8_t gm_sl21v08egpmih[119];
extern const uint8_t gm_sl2sr5fl46c73[48];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl66hhhp1j2a6[14];
extern const uint8_t gm_slacfld1shfsa[8];
extern const uint8_t gm_slahfmk66v1v4[15];
extern const uint8_t gm_slb3ondne09t1[28];
extern const uint8_t gm_slc0d2s6km3s5[5];
extern const uint8_t gm_slf1jt4j4vgli[9];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slh8704bfprt7[7];
extern const uint8_t gm_slj7i6lishtfg[47];
extern const uint8_t gm_sljn8aau5qd4v[23];
extern const uint8_t gm_sll7gknpe999d[4];
extern const uint8_t gm_slmlefe4cpf5e[15];
extern const uint8_t gm_slqgr0k308e4c[30];
extern const uint8_t gm_slsa15rinti36[12];
extern const uint8_t gm_slshl1j266n3l[7];
extern const uint8_t gm_slsmq9u0kk3l3[6];
extern const uint8_t gm_sm1kt2tr7m23b[4];
extern const uint8_t gm_sm3gke457vdm3[5];
extern const uint8_t gm_sm4ujt9jgj9au[8];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_sm6j3q0d4n2jp[3];
extern const uint8_t gm_sm922ui8k0oca[9];
extern const uint8_t gm_sm94b3smoinpd[60];
extern const uint8_t gm_smdj5floh97je[10];
extern const uint8_t gm_smggdkb5phvp0[56];
extern const uint8_t gm_smkjt85hud8qu[30];
extern const uint8_t gm_smnfu5n5pum1l[2];
extern const uint8_t gm_smo0niiqr9onn[11];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smpmtloh1fun3[36];
extern const uint8_t gm_smrahl8ppkcu9[34];
extern const uint8_t gm_smrc1u3r4i5hd[7];
extern const uint8_t gm_smsf0v36m37b1[66];
extern const uint8_t gm_smu6g4sneo92j[6];
extern const uint8_t gm_smumnu530ub6a[11];
extern const uint8_t gm_sn0ac8j2fho01[22];
extern const uint8_t gm_sn0d6pm4psq1h[21];
extern const uint8_t gm_sn0kh110541oo[23];
extern const uint8_t gm_sn1puqmdafub0[14];
extern const uint8_t gm_sn1seggk13bop[4];
extern const uint8_t gm_sn57k5bvqe4g3[28];
extern const uint8_t gm_sn5f6h6alcm9q[12];
extern const uint8_t gm_sn6gnsehoh5ru[7];
extern const uint8_t gm_sn9ukk6hbsimm[3];
extern const uint8_t gm_snaa0qqkutias[6];
extern const uint8_t gm_snaenr23tbgmb[23];
extern const uint8_t gm_sncti78voitis[76];
extern const uint8_t gm_sndecqp0v717o[11];
extern const uint8_t gm_sne2u6re4bssn[13];
extern const uint8_t gm_snhb827gevj6u[26];
extern const uint8_t gm_snhskkd5kfgfa[31];
extern const uint8_t gm_snie3oatf6n4v[153];
extern const uint8_t gm_snjfcgsh0d3ob[12];
extern const uint8_t gm_snk6krn32vlub[10];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snls9i3gr3n3f[41];
extern const uint8_t gm_snqmbfl2fr85m[17];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_snrrubbi4s05g[16];
extern const uint8_t gm_snrto1ppd4v61[13];
extern const uint8_t gm_snud2jia3fe8d[18];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_so20alk78dkna[62];
extern const uint8_t gm_so25i3en68imc[27];
extern const uint8_t gm_so2dhrd52m05k[49];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so7pbnda42pgd[9];
extern const uint8_t gm_so8oee2j1e9l0[6];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_soa9mnl4ahjud[8];
extern const uint8_t gm_soddt1qk53ki9[8];
extern const uint8_t gm_sodgjk6pvm3b4[21];
extern const uint8_t gm_soe9u7fedms9p[13];
extern const uint8_t gm_soeqlq3emh838[27];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_sojb2hhp0ln7r[31];
extern const uint8_t gm_sojts6dcvra33[35];
extern const uint8_t gm_sokiqvrhumq2m[26];
extern const uint8_t gm_solmvcv01i5lk[23];
extern const uint8_t gm_solsl3u2gfc4f[7];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_soogmlptfncs1[12];
extern const uint8_t gm_sopjc7gjg0pgu[32];
extern const uint8_t gm_soqiclv5uheou[8];
extern const uint8_t gm_sp0bci8i8o3nt[3];
extern const uint8_t gm_sp0ce5j43v7u2[26];
extern const uint8_t gm_sp1srk1sv0crk[52];
extern const uint8_t gm_sp24uj950qpkl[16];
extern const uint8_t gm_sp46pm3sna4bl[86];
extern const uint8_t gm_sp55ov14fpupk[28];
extern const uint8_t gm_sp796mgrgp4mj[45];
extern const uint8_t gm_sp9jtqh284d6q[10];
extern const uint8_t gm_spaa4sseck2fg[45];
extern const uint8_t gm_spaflckd9bou5[29];
extern const uint8_t gm_spasf3abnfbjh[8];
extern const uint8_t gm_spbdk1kpko0k2[141];
extern const uint8_t gm_spd3rfk05jq9n[32];
extern const uint8_t gm_spducfcn5c083[69];
extern const uint8_t gm_spervk999ikim[8];
extern const uint8_t gm_spfojlg262423[13];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const uint8_t gm_spl4qnmq2arsc[13];
extern const uint8_t gm_spm59q6pp4dtc[6];
extern const uint8_t gm_spmhbt07q6beu[9];
extern const uint8_t gm_spn4jhv77b56t[23];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spomjclfum4pk[55];
extern const uint8_t gm_spp2faaelnnt0[8];
extern const uint8_t gm_spr959sr1jhja[5];
extern const uint8_t gm_spt7rbjl7ucc9[8];
extern const uint8_t gm_spti3fu1uo0uf[17];
extern const uint8_t gm_sq2es9bij87b7[14];
extern const uint8_t gm_sq2ocipds96aa[19];
extern const uint8_t gm_sq2v6p3m3a5jn[26];
extern const uint8_t gm_sq32stff79ol1[22];
extern const uint8_t gm_sq6e9d3107t3s[11];
extern const uint8_t gm_sq7hosdc1dcud[25];
extern const uint8_t gm_sq7ijigadotf8[17];
extern const uint8_t gm_sq7k03hesnac1[30];
extern const uint8_t gm_sq8839lqmgrd7[11];
extern const uint8_t gm_sq8aqd2uj6ppq[12];
extern const uint8_t gm_sq9lne9r5j3u2[8];
extern const uint8_t gm_sq9org4qoda29[12];
extern const uint8_t gm_sq9qefps1uqei[10];
extern const uint8_t gm_sqa29afvhov50[6];
extern const uint8_t gm_sqbbhnhgkc31j[14];
extern const uint8_t gm_sqbfqgptkutrv[57];
extern const uint8_t gm_sqc929sfk15of[8];
extern const uint8_t gm_sqci13ris3rb0[16];
extern const uint8_t gm_sqcjuf1r2epl2[7];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqdprn20sgt9l[7];
extern const uint8_t gm_sqdqshat9srld[37];
extern const uint8_t gm_sqdvt3ooptrnc[5];
extern const uint8_t gm_sqflguscq1uc5[6];
extern const uint8_t gm_sqfsba89a30n8[26];
extern const uint8_t gm_sqg70d5uem21e[35];
extern const uint8_t gm_sqhumdq977996[19];
extern const uint8_t gm_sqi8fcv4bi7s6[10];
extern const uint8_t gm_sqit0ai5v3joc[23];
extern const uint8_t gm_sqiv5mfo3419m[6];
extern const uint8_t gm_sqj7amjbrd8g9[24];
extern const uint8_t gm_sql1qe620spbq[23];
extern const uint8_t gm_sqlqubis691m5[66];
extern const uint8_t gm_sqm6u7rqmi1il[19];
extern const uint8_t gm_sqn7kgtu67hrg[42];
extern const uint8_t gm_sqr1rjjq3dpuh[17];
extern const uint8_t gm_sqt8gk1nsci25[5];
extern const uint8_t gm_sqtabum90d47u[10];
extern const uint8_t gm_sqtultomupp4c[22];
extern const uint8_t gm_squ4ohvqdqaap[79];
extern const uint8_t gm_sqvn1en6c2n9e[32];
extern const uint8_t gm_sqvvajmjm3fif[11];
extern const uint8_t gm_sr04t1tcf6jsd[6];
extern const uint8_t gm_sr0hr1ep2j2vv[5];
extern const uint8_t gm_sr1771cdvnoir[23];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr5dv5eplgm5r[13];
extern const uint8_t gm_sr5mkle2k9poq[28];
extern const uint8_t gm_sr899jbhl9noj[3];
extern const uint8_t gm_sradcgi5tm29m[8];
extern const uint8_t gm_sranere51s6pl[29];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src273937kcgkuc[];
extern const char gm_src2pgaip05o19o[];
extern const char gm_src3dhhc4laniae[];
extern const char gm_src4tam33qo20j7[];
extern const char gm_src6unagr666v56[];
extern const char gm_src8rkcvgj0m67m[];
extern const char gm_src9vg8k4mbj38f[];
extern const char gm_srca29n3fkrpbdt[];
extern const char gm_srcbg7brok07hu6[];
extern const char gm_srccfhjr4r9mdef[];
extern const char gm_srcdup3tts0ljvi[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcgnue6os4vmvd[];
extern const char gm_srcihhtlsvd7f6i[];
extern const char gm_srclihpvinlr4pp[];
extern const char gm_srclt70oog8j9io[];
extern const char gm_srcmm27gepldtcm[];
extern const char gm_srcokt2jple4egm[];
extern const char gm_srcr9oeab0h5mup[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srct4pcukr5kqhq[];
extern const char gm_srcu4ee17t4impf[];
extern const char gm_srcue4ionbe9lgh[];
extern const char gm_srcuvj7t66sp6i8[];
extern const uint8_t gm_sri1d6adh4kkk[11];
extern const uint8_t gm_sri6fceeqvrql[19];
extern const uint8_t gm_srj7urnaf6a1u[9];
extern const uint8_t gm_srjcgu24i74p9[48];
extern const uint8_t gm_srk1d80eamfhd[15];
extern const uint8_t gm_srl1snka1o8mk[12];
extern const uint8_t gm_srlklqc70q6ju[3];
extern const uint8_t gm_srnn7fn5ngpbk[17];
extern const uint8_t gm_srp0famc1pr5q[14];
extern const uint8_t gm_srq25fqvivo2q[73];
extern const uint8_t gm_srq2sahpvo1os[5];
extern const uint8_t gm_srrm1sevfig2o[3];
extern const uint8_t gm_srs4r9h62u04l[13];
extern const uint8_t gm_sru4dh297ccek[19];
extern const uint8_t gm_ss03naco6s5l7[5];
extern const uint8_t gm_ss11dmjnlkgft[12];
extern const uint8_t gm_ss2mr550eav86[14];
extern const uint8_t gm_ss3cao14a6jed[13];
extern const uint8_t gm_ss4337v5p4tj3[5];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_ss52pcn7gi1ca[25];
extern const uint8_t gm_ss54u8us11c4v[42];
extern const uint8_t gm_ss7iv2kssvf80[7];
extern const uint8_t gm_ss8c96h4bt3ai[8];
extern const uint8_t gm_ss9sitl8h5uvg[18];
extern const uint8_t gm_ssb6m4k22290v[17];
extern const uint8_t gm_ssdhcleah4ujj[16];
extern const uint8_t gm_sse16dr2qj0im[3];
extern const uint8_t gm_sse7qh4b548mt[113];
extern const uint8_t gm_ssfg877iegnma[4];
extern const uint8_t gm_ssgn9mppmu3vl[16];
extern const uint8_t gm_ssgtj603shv6h[46];
extern const uint8_t gm_sshhi6fn3vfaa[45];
extern const uint8_t gm_sshi9ffc6nkc4[10];
extern const uint8_t gm_ssi4rrma2q00g[7];
extern const uint8_t gm_ssi8did36lp9o[12];
extern const uint8_t gm_ssi95ri2h4d02[28];
extern const uint8_t gm_ssici0eo813ko[17];
extern const uint8_t gm_sslm2oq18gln3[6];
extern const uint8_t gm_sslmdkmlcp6gf[3];
extern const uint8_t gm_ssmr7jgj9e42t[25];
extern const uint8_t gm_ssnku2e1q7u3k[13];
extern const uint8_t gm_ssoik29mo3fp0[53];
extern const uint8_t gm_sspmmsm16lqb6[29];
extern const uint8_t gm_ssr91slt3ah1c[11];
extern const uint8_t gm_ssrimgg91ape7[48];
extern const uint8_t gm_ssrs43uiql4p0[7];
extern const uint8_t gm_sstppps49t867[11];
extern const uint8_t gm_sstqe1228ic6k[51];
extern const uint8_t gm_ssv1lstjje7r5[7];
extern const uint8_t gm_ssvci9220kuoj[45];
extern const uint8_t gm_ssvcneuafnfds[8];
extern const uint8_t gm_ssvjkbkppltqv[10];
extern const uint8_t gm_st0jtdoe1b7a6[15];
extern const uint8_t gm_st28rv7m1lueb[9];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st3m5iduoqh8b[5];
extern const uint8_t gm_st3rnlu97af0r[63];
extern const uint8_t gm_st4r3sao0kja5[6];
extern const uint8_t gm_st518h9bgt9n7[22];
extern const uint8_t gm_st53sho4849cg[18];
extern const uint8_t gm_st62vtcrpam9i[17];
extern const uint8_t gm_st6ksn77egld4[13];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_stadskj9k22h7[30];
extern const uint8_t gm_staqoq6vf46ki[67];
extern const uint8_t gm_stcd71a4feia0[10];
extern const uint8_t gm_stddp43pjd9r1[51];
extern const uint8_t gm_stfg6elt037dh[6];
extern const uint8_t gm_stfp83525k3nr[7];
extern const uint8_t gm_sth0p0t3b0nta[24];
extern const uint8_t gm_stj45lnsahel3[30];
extern const uint8_t gm_stj8909h3frbt[18];
extern const uint8_t gm_stmgel74lrtrn[33];
extern const uint8_t gm_stn52kuiq0jk2[12];
extern const uint8_t gm_stoicv7ns2elf[14];
extern const uint8_t gm_stoidbi3vfa99[30];
extern const uint8_t gm_stomoc12qhmk1[14];
extern const uint8_t gm_stqlepc346jgk[85];
extern const uint8_t gm_str5r68bqb4m7[56];
extern const uint8_t gm_stuafrcojsc0h[249];
extern const uint8_t gm_stucn95m8hs6h[9];
extern const uint8_t gm_stum5f38vfqa2[15];
extern const uint8_t gm_stuutd7nfq21h[3];
extern const uint8_t gm_su06jr9k1rhdo[15];
extern const uint8_t gm_su20i5iji4ao3[4];
extern const uint8_t gm_su2ima1nbr01d[52];
extern const uint8_t gm_su2nh9k6p349e[7];
extern const uint8_t gm_su3ahsl9p584f[9];
extern const uint8_t gm_su41v0g030vmk[95];
extern const uint8_t gm_su67mqkmjgfo0[35];
extern const uint8_t gm_su6oav9vpqcnu[17];
extern const uint8_t gm_su8bu9ae1ds2f[19];
extern const uint8_t gm_suc581b27el81[166];
extern const uint8_t gm_suctpm7bivu2g[48];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_sueq72i41nnke[33];
extern const uint8_t gm_sufp89bevlq87[5];
extern const uint8_t gm_sug8c6iudr6on[18];
extern const uint8_t gm_suhlp72acbph4[43];
extern const uint8_t gm_suia0naoru7mp[7];
extern const uint8_t gm_sukj4damah3dd[85];
extern const uint8_t gm_sulvvqvd5gcql[15];
extern const uint8_t gm_sumvvvaqn43sl[10];
extern const uint8_t gm_suptun2ij7sq8[56];
extern const uint8_t gm_sut7mhrkhqp77[56];
extern const uint8_t gm_suup20cg9lo2d[8];
extern const uint8_t gm_suvsl6ie8luas[15];
extern const uint8_t gm_sv0odl408mcff[24];
extern const uint8_t gm_sv1bu4l4kq188[8];
extern const uint8_t gm_sv2qh30031o3v[5];
extern const uint8_t gm_sv4432h0fvte9[24];
extern const uint8_t gm_sv5ocddemulil[22];
extern const uint8_t gm_sv6dkmq38siqt[27];
extern const uint8_t gm_sv7tbc2gvmpa1[100];
extern const uint8_t gm_sv88crr1q89vj[5];
extern const uint8_t gm_sv8nahg0sbku0[73];
extern const uint8_t gm_sv8pauo1bhltl[9];
extern const uint8_t gm_sv9tp328880j3[8];
extern const uint8_t gm_svdcmt7tps0ma[57];
extern const uint8_t gm_sve2u8a7eapjo[18];
extern const uint8_t gm_svirf1u8t89n0[47];
extern const uint8_t gm_svjl1hr0jvvbv[9];
extern const uint8_t gm_svl0gta90bsdr[49];
extern const uint8_t gm_svmt0iljnadus[4];
extern const uint8_t gm_svpr02j6er8vd[15];
extern const uint8_t gm_svq6hhfarqhmv[10];
extern const uint8_t gm_svsf0pu3t8u6m[7];
extern const uint8_t gm_svutc5hf6cgiv[2];
extern const uint8_t gm_svuv1s37effsf[6];
extern const gm_spec *const gm_tpl07e4gjk0ub6d_s[];
extern const uint32_t gm_tpl0dd4lq7ke94q_i[];
extern const gm_tmpl_piece gm_tpl0dd4lq7ke94q_p[];
extern const uint32_t gm_tpl0e2i60vm7gtr_i[];
extern const gm_spec *const gm_tpl0epjr4745p10_s[];
extern const uint32_t gm_tpl0f11vet24cfp_i[];
extern const gm_tmpl gm_tpl0l1eib2605up;
extern const uint32_t gm_tpl0l1eib2605up_i[];
extern const gm_tmpl_piece gm_tpl0l1eib2605up_p[];
extern const gm_spec *const gm_tpl0l1eib2605up_s[];
extern const gm_tmpl gm_tpl0pva6pvhuq6i;
extern const uint32_t gm_tpl0pva6pvhuq6i_i[];
extern const gm_tmpl_piece gm_tpl0pva6pvhuq6i_p[];
extern const gm_spec *const gm_tpl0pva6pvhuq6i_s[];
extern const gm_tmpl gm_tpl0scna75sco5f;
extern const uint32_t gm_tpl0scna75sco5f_i[];
extern const gm_tmpl_piece gm_tpl0scna75sco5f_p[];
extern const gm_spec *const gm_tpl0scna75sco5f_s[];
extern const gm_spec *const gm_tpl16elqfq3d1nr_s[];
extern const uint32_t gm_tpl16gsv91msflc_i[];
extern const gm_tmpl_piece gm_tpl1bno78mc58dl_p[];
extern const gm_tmpl gm_tpl1dleoebfmvhp;
extern const uint32_t gm_tpl1dleoebfmvhp_i[];
extern const gm_tmpl_piece gm_tpl1dleoebfmvhp_p[];
extern const gm_spec *const gm_tpl1dleoebfmvhp_s[];
extern const uint32_t gm_tpl1f1njss89nj4_i[];
extern const gm_spec *const gm_tpl1f1njss89nj4_s[];
extern const gm_tmpl gm_tpl1g1lh0kp24oa;
extern const uint32_t gm_tpl1g1lh0kp24oa_i[];
extern const gm_tmpl_piece gm_tpl1g1lh0kp24oa_p[];
extern const gm_spec *const gm_tpl1g1lh0kp24oa_s[];
extern const gm_tmpl_piece gm_tpl1jdo63itgjkn_p[];
extern const gm_tmpl_piece gm_tpl1lvejpvpq0qh_p[];
extern const gm_tmpl_piece gm_tpl1m8i6hjdkujp_p[];
extern const gm_spec *const gm_tpl1nqa0en23gvp_s[];
extern const gm_spec *const gm_tpl1o2hk14gjjj0_s[];
extern const gm_tmpl gm_tpl1trglbf33oss;
extern const uint32_t gm_tpl1trglbf33oss_i[];
extern const gm_tmpl_piece gm_tpl1trglbf33oss_p[];
extern const gm_spec *const gm_tpl1trglbf33oss_s[];
extern const gm_tmpl_piece gm_tpl1ut7q7afn48u_p[];
extern const gm_tmpl gm_tpl24fci6dm83eo;
extern const uint32_t gm_tpl24fci6dm83eo_i[];
extern const gm_tmpl_piece gm_tpl24fci6dm83eo_p[];
extern const gm_spec *const gm_tpl24fci6dm83eo_s[];
extern const gm_tmpl gm_tpl25kthbf516e6;
extern const uint32_t gm_tpl25kthbf516e6_i[];
extern const gm_tmpl_piece gm_tpl25kthbf516e6_p[];
extern const gm_spec *const gm_tpl25kthbf516e6_s[];
extern const gm_tmpl_piece gm_tpl2bm4b6itkmm6_p[];
extern const uint32_t gm_tpl2cgrvj4ke42d_i[];
extern const gm_tmpl_piece gm_tpl2n21e2pibb33_p[];
extern const gm_spec *const gm_tpl2sqtkpkf81in_s[];
extern const gm_spec *const gm_tpl2uf0gbqi8flv_s[];
extern const gm_tmpl_piece gm_tpl328oas8hh4jg_p[];
extern const gm_tmpl gm_tpl32o7ct8vibbi;
extern const uint32_t gm_tpl32o7ct8vibbi_i[];
extern const gm_tmpl_piece gm_tpl32o7ct8vibbi_p[];
extern const gm_spec *const gm_tpl32o7ct8vibbi_s[];
extern const gm_tmpl gm_tpl33jf6q62dk07;
extern const uint32_t gm_tpl33jf6q62dk07_i[];
extern const gm_tmpl_piece gm_tpl33jf6q62dk07_p[];
extern const gm_spec *const gm_tpl33jf6q62dk07_s[];
extern const gm_tmpl gm_tpl344kemfor61g;
extern const uint32_t gm_tpl344kemfor61g_i[];
extern const gm_tmpl_piece gm_tpl344kemfor61g_p[];
extern const gm_spec *const gm_tpl344kemfor61g_s[];
extern const gm_tmpl gm_tpl34tavcs9635o;
extern const uint32_t gm_tpl34tavcs9635o_i[];
extern const gm_tmpl_piece gm_tpl34tavcs9635o_p[];
extern const gm_spec *const gm_tpl34tavcs9635o_s[];
extern const uint32_t gm_tpl3dghmndqn708_i[];
extern const gm_tmpl_piece gm_tpl3dghmndqn708_p[];
extern const uint32_t gm_tpl3dk57j0u1551_i[];
extern const uint32_t gm_tpl3kt8q9c3ih5v_i[];
extern const gm_tmpl_piece gm_tpl3lqpj3d2egtb_p[];
extern const gm_tmpl gm_tpl3n4tjpl0d8tk;
extern const uint32_t gm_tpl3n4tjpl0d8tk_i[];
extern const gm_tmpl_piece gm_tpl3n4tjpl0d8tk_p[];
extern const gm_spec *const gm_tpl3n4tjpl0d8tk_s[];
extern const gm_tmpl gm_tpl3qt6ss8l9cgf;
extern const uint32_t gm_tpl3qt6ss8l9cgf_i[];
extern const gm_tmpl_piece gm_tpl3qt6ss8l9cgf_p[];
extern const gm_spec *const gm_tpl3qt6ss8l9cgf_s[];
extern const gm_tmpl gm_tpl3ttr7njhqa54;
extern const uint32_t gm_tpl3ttr7njhqa54_i[];
extern const gm_tmpl_piece gm_tpl3ttr7njhqa54_p[];
extern const gm_spec *const gm_tpl3ttr7njhqa54_s[];
extern const gm_tmpl_piece gm_tpl3v2bn2jpabsf_p[];
extern const gm_spec *const gm_tpl3vthgbavjas4_s[];
extern const gm_tmpl_piece gm_tpl444untmuvpno_p[];
extern const gm_tmpl_piece gm_tpl4476c5bksft1_p[];
extern const gm_tmpl gm_tpl44b660pgg1c8;
extern const uint32_t gm_tpl44b660pgg1c8_i[];
extern const gm_tmpl_piece gm_tpl44b660pgg1c8_p[];
extern const gm_spec *const gm_tpl44b660pgg1c8_s[];
extern const gm_spec *const gm_tpl461nvut9qmgp_s[];
extern const gm_spec *const gm_tpl4cbbis3gd1k3_s[];
extern const gm_spec *const gm_tpl4g1h0tr3apfi_s[];
extern const gm_spec *const gm_tpl4l75up1u8gpg_s[];
extern const uint32_t gm_tpl4lt7abhi3ej4_i[];
extern const gm_tmpl gm_tpl4mli0f9rjihf;
extern const uint32_t gm_tpl4mli0f9rjihf_i[];
extern const gm_tmpl_piece gm_tpl4mli0f9rjihf_p[];
extern const gm_spec *const gm_tpl4mli0f9rjihf_s[];
extern const uint32_t gm_tpl4nfbp2ikscbk_i[];
extern const gm_spec *const gm_tpl4nfbp2ikscbk_s[];
extern const gm_spec *const gm_tpl4npct6bth1c7_s[];
extern const gm_tmpl_piece gm_tpl4o9g8c43tino_p[];
extern const gm_tmpl gm_tpl4phv0vr9as7f;
extern const uint32_t gm_tpl4phv0vr9as7f_i[];
extern const gm_tmpl_piece gm_tpl4phv0vr9as7f_p[];
extern const gm_spec *const gm_tpl4phv0vr9as7f_s[];
extern const uint32_t gm_tpl4q85bhnvebi6_i[];
extern const gm_tmpl gm_tpl4qnmv5o1ceod;
extern const uint32_t gm_tpl4qnmv5o1ceod_i[];
extern const gm_tmpl_piece gm_tpl4qnmv5o1ceod_p[];
extern const gm_spec *const gm_tpl4qnmv5o1ceod_s[];
extern const gm_spec *const gm_tpl4slc3so8u8pa_s[];
extern const gm_tmpl_piece gm_tpl4t11fkqh738f_p[];
extern const gm_tmpl gm_tpl5677p7i476ao;
extern const uint32_t gm_tpl5677p7i476ao_i[];
extern const gm_tmpl_piece gm_tpl5677p7i476ao_p[];
extern const gm_spec *const gm_tpl5677p7i476ao_s[];
extern const gm_spec *const gm_tpl586jbfqm7ens_s[];
extern const gm_tmpl_piece gm_tpl59lqltdr0h0r_p[];
extern const gm_spec *const gm_tpl5a7qf3e2brk4_s[];
extern const gm_spec *const gm_tpl5cbugllfe764_s[];
extern const gm_spec *const gm_tpl5d3ksa1ntdkn_s[];
extern const gm_spec *const gm_tpl5ib07ttm8l1f_s[];
extern const gm_spec *const gm_tpl5idbni8n88m7_s[];
extern const uint32_t gm_tpl5k9cbtln6m3f_i[];
extern const gm_tmpl gm_tpl5kgb1tfsut02;
extern const uint32_t gm_tpl5kgb1tfsut02_i[];
extern const gm_tmpl_piece gm_tpl5kgb1tfsut02_p[];
extern const gm_spec *const gm_tpl5kgb1tfsut02_s[];
extern const gm_tmpl_piece gm_tpl5ldtdub2029b_p[];
extern const uint32_t gm_tpl5lj49m6u83tb_i[];
extern const gm_spec *const gm_tpl5m2t8us2v800_s[];
extern const uint32_t gm_tpl5opkscth21e3_i[];
extern const uint32_t gm_tpl5pb2b05oa5sq_i[];
extern const gm_spec *const gm_tpl5pglutm4vnbh_s[];
extern const gm_tmpl_piece gm_tpl5prdhjdrg194_p[];
extern const gm_tmpl gm_tpl5q4rr3nd9637;
extern const uint32_t gm_tpl5q4rr3nd9637_i[];
extern const gm_tmpl_piece gm_tpl5q4rr3nd9637_p[];
extern const gm_spec *const gm_tpl5q4rr3nd9637_s[];
extern const gm_tmpl_piece gm_tpl5qm9nkkj1gjg_p[];
extern const gm_tmpl gm_tpl5r25bpo8hobt;
extern const uint32_t gm_tpl5r25bpo8hobt_i[];
extern const gm_tmpl_piece gm_tpl5r25bpo8hobt_p[];
extern const gm_spec *const gm_tpl5r25bpo8hobt_s[];
extern const gm_tmpl gm_tpl5s6q12qjusi2;
extern const uint32_t gm_tpl5s6q12qjusi2_i[];
extern const gm_tmpl_piece gm_tpl5s6q12qjusi2_p[];
extern const gm_spec *const gm_tpl5s6q12qjusi2_s[];
extern const gm_spec *const gm_tpl5uko75p49g56_s[];
extern const gm_spec *const gm_tpl5vbp9fc0mpc1_s[];
extern const uint32_t gm_tpl5vfcnh2qs08h_i[];
extern const gm_tmpl_piece gm_tpl60na9lt7qpkj_p[];
extern const uint32_t gm_tpl61lhai9t1j0r_i[];
extern const gm_tmpl_piece gm_tpl63djfct0mcad_p[];
extern const gm_tmpl gm_tpl63iuq3je4sbr;
extern const uint32_t gm_tpl63iuq3je4sbr_i[];
extern const gm_tmpl_piece gm_tpl63iuq3je4sbr_p[];
extern const gm_spec *const gm_tpl63iuq3je4sbr_s[];
extern const gm_tmpl gm_tpl63q0okjspir3;
extern const uint32_t gm_tpl63q0okjspir3_i[];
extern const gm_tmpl_piece gm_tpl63q0okjspir3_p[];
extern const gm_spec *const gm_tpl63q0okjspir3_s[];
extern const gm_tmpl gm_tpl65tpfh2uj3bg;
extern const uint32_t gm_tpl65tpfh2uj3bg_i[];
extern const gm_tmpl_piece gm_tpl65tpfh2uj3bg_p[];
extern const gm_spec *const gm_tpl65tpfh2uj3bg_s[];
extern const gm_tmpl gm_tpl6a59mrfvoo09;
extern const uint32_t gm_tpl6a59mrfvoo09_i[];
extern const gm_tmpl_piece gm_tpl6a59mrfvoo09_p[];
extern const gm_spec *const gm_tpl6a59mrfvoo09_s[];
extern const gm_tmpl_piece gm_tpl6getk9kgh5bo_p[];
extern const gm_spec *const gm_tpl6gp425a13qgr_s[];
extern const gm_tmpl gm_tpl6jvp14b95poe;
extern const uint32_t gm_tpl6jvp14b95poe_i[];
extern const gm_tmpl_piece gm_tpl6jvp14b95poe_p[];
extern const gm_spec *const gm_tpl6jvp14b95poe_s[];
extern const gm_tmpl_piece gm_tpl6lglgm4h86cm_p[];
extern const gm_spec *const gm_tpl6nq0lpkkblpc_s[];
extern const uint32_t gm_tpl6ptbf3l6su1b_i[];
extern const uint32_t gm_tpl6qj65gvm8vp3_i[];
extern const uint32_t gm_tpl6sma3t7grktc_i[];
extern const gm_spec *const gm_tpl6tarij4067fr_s[];
extern const uint32_t gm_tpl6ue06erksjt1_i[];
extern const gm_tmpl gm_tpl6vpun0o009om;
extern const uint32_t gm_tpl6vpun0o009om_i[];
extern const gm_tmpl_piece gm_tpl6vpun0o009om_p[];
extern const gm_spec *const gm_tpl6vpun0o009om_s[];
extern const gm_tmpl_piece gm_tpl70tkged35ahl_p[];
extern const gm_spec *const gm_tpl74dmth5ruhtv_s[];
extern const gm_spec *const gm_tpl75d11no80fsi_s[];
extern const gm_tmpl_piece gm_tpl75h0vbo3vani_p[];
extern const gm_tmpl gm_tpl76mlv2nmth18;
extern const uint32_t gm_tpl76mlv2nmth18_i[];
extern const gm_tmpl_piece gm_tpl76mlv2nmth18_p[];
extern const gm_spec *const gm_tpl76mlv2nmth18_s[];
extern const uint32_t gm_tpl79dl5q8ggblg_i[];
extern const gm_spec *const gm_tpl7apsnqatih57_s[];
extern const gm_tmpl gm_tpl7cdu91hhs7rd;
extern const uint32_t gm_tpl7cdu91hhs7rd_i[];
extern const gm_tmpl_piece gm_tpl7cdu91hhs7rd_p[];
extern const gm_spec *const gm_tpl7cdu91hhs7rd_s[];
extern const uint32_t gm_tpl7da8g7lhjmr1_i[];
extern const gm_tmpl_piece gm_tpl7eeir95ujdvn_p[];
extern const gm_tmpl gm_tpl7f353bgqsspm;
extern const uint32_t gm_tpl7f353bgqsspm_i[];
extern const gm_tmpl_piece gm_tpl7f353bgqsspm_p[];
extern const gm_spec *const gm_tpl7f353bgqsspm_s[];
extern const gm_spec *const gm_tpl7g7g3h6bn28m_s[];
extern const gm_tmpl_piece gm_tpl7kgo5i3aumd2_p[];
extern const gm_tmpl_piece gm_tpl7kmb2inm0gau_p[];
extern const uint32_t gm_tpl7m3t7r6fqpf7_i[];
extern const gm_tmpl_piece gm_tpl7qfg883s3b97_p[];
extern const gm_tmpl gm_tpl7r51aeh92b80;
extern const uint32_t gm_tpl7r51aeh92b80_i[];
extern const gm_tmpl_piece gm_tpl7r51aeh92b80_p[];
extern const gm_spec *const gm_tpl7r51aeh92b80_s[];
extern const uint32_t gm_tpl7sqjangpsngf_i[];
extern const gm_tmpl gm_tpl7t589bv3t4us;
extern const uint32_t gm_tpl7t589bv3t4us_i[];
extern const gm_tmpl_piece gm_tpl7t589bv3t4us_p[];
extern const gm_spec *const gm_tpl7t589bv3t4us_s[];
extern const uint32_t gm_tpl810t9tkid6i2_i[];
extern const uint32_t gm_tpl81nh98hgo1rk_i[];
extern const gm_tmpl_piece gm_tpl81uel28fst2a_p[];
extern const gm_tmpl_piece gm_tpl83cs07slead4_p[];
extern const gm_tmpl_piece gm_tpl84co505h34ud_p[];
extern const gm_tmpl_piece gm_tpl86pqqgq5ch0o_p[];
extern const gm_tmpl_piece gm_tpl87nh31l9js4u_p[];
extern const gm_tmpl_piece gm_tpl88ij4e6nvk4u_p[];
extern const gm_tmpl_piece gm_tpl8bar0du85qu4_p[];
extern const gm_tmpl_piece gm_tpl8d08a3q8htau_p[];
extern const gm_tmpl_piece gm_tpl8f1efhudc5d4_p[];
extern const gm_tmpl gm_tpl8geisveh2vug;
extern const uint32_t gm_tpl8geisveh2vug_i[];
extern const gm_tmpl_piece gm_tpl8geisveh2vug_p[];
extern const gm_spec *const gm_tpl8geisveh2vug_s[];
extern const gm_tmpl_piece gm_tpl8lt5kipnmd64_p[];
extern const uint32_t gm_tpl8qio6t1f01je_i[];
extern const gm_spec *const gm_tpl8ssnfo686ogd_s[];
extern const uint32_t gm_tpl8vbes2v6184u_i[];
extern const gm_tmpl_piece gm_tpl8vbes2v6184u_p[];
extern const uint32_t gm_tpl91b7sjgnmine_i[];
extern const gm_tmpl_piece gm_tpl91bl78hu4igt_p[];
extern const gm_tmpl gm_tpl941gb7vu8kgv;
extern const uint32_t gm_tpl941gb7vu8kgv_i[];
extern const gm_tmpl_piece gm_tpl941gb7vu8kgv_p[];
extern const gm_spec *const gm_tpl941gb7vu8kgv_s[];
extern const gm_tmpl_piece gm_tpl955dep3t38r6_p[];
extern const gm_tmpl gm_tpl96b8aktnf8jh;
extern const uint32_t gm_tpl96b8aktnf8jh_i[];
extern const gm_tmpl_piece gm_tpl96b8aktnf8jh_p[];
extern const gm_spec *const gm_tpl96b8aktnf8jh_s[];
extern const gm_tmpl gm_tpl9cnobsjbh0r2;
extern const uint32_t gm_tpl9cnobsjbh0r2_i[];
extern const gm_tmpl_piece gm_tpl9cnobsjbh0r2_p[];
extern const gm_spec *const gm_tpl9cnobsjbh0r2_s[];
extern const uint32_t gm_tpl9e7ektlc1vje_i[];
extern const gm_spec *const gm_tpl9kt3nn7p3a92_s[];
extern const uint32_t gm_tpl9ladvghiqr2c_i[];
extern const gm_tmpl_piece gm_tpl9qc0voknsp7g_p[];
extern const gm_spec *const gm_tpl9qchhbq9qlbm_s[];
extern const gm_spec *const gm_tpl9sh9d989om94_s[];
extern const uint32_t gm_tpl9va1ubk8bean_i[];
extern const gm_tmpl_piece gm_tpla0a5a633lqve_p[];
extern const uint32_t gm_tpla5rqmr49dnnk_i[];
extern const uint32_t gm_tpla6rojfclgc54_i[];
extern const gm_spec *const gm_tpla8nvlakostko_s[];
extern const gm_spec *const gm_tpla8ot4g3krbve_s[];
extern const gm_tmpl_piece gm_tpla93ou7df923g_p[];
extern const gm_tmpl gm_tplacjkb64s2e83;
extern const uint32_t gm_tplacjkb64s2e83_i[];
extern const gm_tmpl_piece gm_tplacjkb64s2e83_p[];
extern const gm_spec *const gm_tplacjkb64s2e83_s[];
extern const gm_tmpl_piece gm_tplak7vr9q0b05e_p[];
extern const gm_tmpl gm_tplaka4u9f9dfvk;
extern const uint32_t gm_tplaka4u9f9dfvk_i[];
extern const gm_tmpl_piece gm_tplaka4u9f9dfvk_p[];
extern const gm_spec *const gm_tplaka4u9f9dfvk_s[];
extern const gm_tmpl gm_tplakqm038i3loo;
extern const uint32_t gm_tplakqm038i3loo_i[];
extern const gm_tmpl_piece gm_tplakqm038i3loo_p[];
extern const gm_spec *const gm_tplakqm038i3loo_s[];
extern const gm_tmpl_piece gm_tplalgvrfo85soq_p[];
extern const gm_spec *const gm_tplalgvrfo85soq_s[];
extern const gm_tmpl_piece gm_tplanhmvcr622qo_p[];
extern const gm_spec *const gm_tplap4dl087fd4l_s[];
extern const gm_tmpl_piece gm_tplaq7jlj8i0s87_p[];
extern const gm_tmpl gm_tplar04pgor24ut;
extern const uint32_t gm_tplar04pgor24ut_i[];
extern const gm_tmpl_piece gm_tplar04pgor24ut_p[];
extern const gm_spec *const gm_tplar04pgor24ut_s[];
extern const uint32_t gm_tplb2ihdc8dbskd_i[];
extern const gm_tmpl_piece gm_tplb4rog3tmrj9n_p[];
extern const gm_tmpl gm_tplb899rpghqa93;
extern const uint32_t gm_tplb899rpghqa93_i[];
extern const gm_tmpl_piece gm_tplb899rpghqa93_p[];
extern const gm_spec *const gm_tplb899rpghqa93_s[];
extern const gm_tmpl_piece gm_tplb9surs05k5po_p[];
extern const gm_tmpl_piece gm_tplbbb2359ajcoh_p[];
extern const gm_tmpl gm_tplbckos3fl05qe;
extern const uint32_t gm_tplbckos3fl05qe_i[];
extern const gm_tmpl_piece gm_tplbckos3fl05qe_p[];
extern const gm_spec *const gm_tplbckos3fl05qe_s[];
extern const gm_tmpl_piece gm_tplbds86ojmcoik_p[];
extern const uint32_t gm_tplbds9vab28sq8_i[];
extern const gm_spec *const gm_tplbg97dugo9otc_s[];
extern const gm_tmpl_piece gm_tplbjh9dr2llnkb_p[];
extern const gm_spec *const gm_tplbnt69qpq91i8_s[];
extern const gm_spec *const gm_tplbo073da84pkc_s[];
extern const gm_tmpl_piece gm_tplbo9m7g1k1pso_p[];
extern const gm_tmpl_piece gm_tplbog2sc0rf3ot_p[];
extern const gm_tmpl gm_tplbulo51k20om4;
extern const uint32_t gm_tplbulo51k20om4_i[];
extern const gm_tmpl_piece gm_tplbulo51k20om4_p[];
extern const gm_spec *const gm_tplbulo51k20om4_s[];
extern const gm_spec *const gm_tplc1emmpcosf7b_s[];
extern const gm_spec *const gm_tplc2ekf83ggtj3_s[];
extern const gm_tmpl_piece gm_tplc47d0vivqs48_p[];
extern const gm_tmpl gm_tplc5prn5jeukj6;
extern const uint32_t gm_tplc5prn5jeukj6_i[];
extern const gm_tmpl_piece gm_tplc5prn5jeukj6_p[];
extern const gm_spec *const gm_tplc5prn5jeukj6_s[];
extern const uint32_t gm_tplc8kkdoja48ii_i[];
extern const uint32_t gm_tplc9e3pb6cfpe5_i[];
extern const gm_tmpl_piece gm_tplca6pmroagoou_p[];
extern const gm_spec *const gm_tplca6pmroagoou_s[];
extern const uint32_t gm_tplcd6nl7u265qf_i[];
extern const gm_tmpl gm_tplch6j1o92ejeu;
extern const uint32_t gm_tplch6j1o92ejeu_i[];
extern const gm_tmpl_piece gm_tplch6j1o92ejeu_p[];
extern const gm_spec *const gm_tplch6j1o92ejeu_s[];
extern const gm_spec *const gm_tplcic56vj3l629_s[];
extern const gm_tmpl gm_tplck20jih4okbk;
extern const uint32_t gm_tplck20jih4okbk_i[];
extern const gm_tmpl_piece gm_tplck20jih4okbk_p[];
extern const gm_spec *const gm_tplck20jih4okbk_s[];
extern const uint32_t gm_tplck4jpb6nd99p_i[];
extern const gm_tmpl_piece gm_tplck4jpb6nd99p_p[];
extern const uint32_t gm_tplcktokqd7n6fo_i[];
extern const gm_tmpl_piece gm_tplcl8es85s6qrs_p[];
extern const uint32_t gm_tplcn6c0fsph4j2_i[];
extern const gm_tmpl_piece gm_tplcoet0p57pg4s_p[];
extern const gm_tmpl_piece gm_tplcpt7hf5iscqd_p[];
extern const uint32_t gm_tplcqfaq9vjn7hh_i[];
extern const gm_tmpl_piece gm_tplcte0qqjaa0q0_p[];
extern const uint32_t gm_tplctjp7jb08m5t_i[];
extern const gm_tmpl_piece gm_tplctjp7jb08m5t_p[];
extern const gm_tmpl_piece gm_tpld0t14m1fld0p_p[];
extern const gm_tmpl_piece gm_tpld1ficc6ikf1e_p[];
extern const uint32_t gm_tpld1hhk0kef14l_i[];
extern const gm_spec *const gm_tpld4u3te7g9c5v_s[];
extern const uint32_t gm_tpld7d7u7to2a7u_i[];
extern const uint32_t gm_tpld7ebjjnpmsr0_i[];
extern const gm_tmpl gm_tpld9ts015fint3;
extern const uint32_t gm_tpld9ts015fint3_i[];
extern const gm_tmpl_piece gm_tpld9ts015fint3_p[];
extern const gm_spec *const gm_tpld9ts015fint3_s[];
extern const gm_tmpl_piece gm_tpldhlg8liga08k_p[];
extern const gm_spec *const gm_tpldn8tr7ddtik6_s[];
extern const gm_spec *const gm_tpldqjt9kdk4ntt_s[];
extern const gm_tmpl gm_tpldrcjvgmk3ig3;
extern const uint32_t gm_tpldrcjvgmk3ig3_i[];
extern const gm_tmpl_piece gm_tpldrcjvgmk3ig3_p[];
extern const gm_spec *const gm_tpldrcjvgmk3ig3_s[];
extern const uint32_t gm_tpldt4nur6h705h_i[];
extern const gm_tmpl gm_tpldvhfe50cnb69;
extern const uint32_t gm_tpldvhfe50cnb69_i[];
extern const gm_tmpl_piece gm_tpldvhfe50cnb69_p[];
extern const gm_spec *const gm_tpldvhfe50cnb69_s[];
extern const gm_tmpl_piece gm_tple031upaoq7p6_p[];
extern const gm_spec *const gm_tple4r0jrrru5m7_s[];
extern const uint32_t gm_tple4r1aumd134l_i[];
extern const gm_spec *const gm_tple4r1aumd134l_s[];
extern const gm_tmpl_piece gm_tple4tgekhme8ch_p[];
extern const gm_spec *const gm_tple59d4hgjgp3n_s[];
extern const gm_tmpl_piece gm_tple7i0r0sg6sjs_p[];
extern const uint32_t gm_tple7ipevcaonst_i[];
extern const uint32_t gm_tple9s39ddnk222_i[];
extern const gm_spec *const gm_tple9s39ddnk222_s[];
extern const uint32_t gm_tple9tgceob8qlf_i[];
extern const gm_spec *const gm_tple9tgceob8qlf_s[];
extern const gm_tmpl_piece gm_tplebqthjijvqt0_p[];
extern const gm_spec *const gm_tpleg5aqdp4emfg_s[];
extern const gm_tmpl_piece gm_tplegk945imac1h_p[];
extern const gm_spec *const gm_tplehc5f52ftol1_s[];
extern const gm_tmpl_piece gm_tplehdlhcjrkpdu_p[];
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const uint32_t gm_tplei8v65ors6jc_i[];
extern const gm_tmpl_piece gm_tplei8v65ors6jc_p[];
extern const gm_spec *const gm_tplei8v65ors6jc_s[];
extern const gm_tmpl gm_tplei9v853i04sp;
extern const uint32_t gm_tplei9v853i04sp_i[];
extern const gm_tmpl_piece gm_tplei9v853i04sp_p[];
extern const gm_spec *const gm_tplei9v853i04sp_s[];
extern const gm_tmpl_piece gm_tpleie0q8nvjqch_p[];
extern const gm_tmpl_piece gm_tplekqf1nlvckrn_p[];
extern const gm_tmpl_piece gm_tplenfl394nrin3_p[];
extern const gm_spec *const gm_tplengfdkso35ua_s[];
extern const uint32_t gm_tplenn999tbc1l8_i[];
extern const uint32_t gm_tpleoabj1u2rb54_i[];
extern const gm_tmpl_piece gm_tpleoabj1u2rb54_p[];
extern const gm_tmpl gm_tpleok4l3joh2vo;
extern const uint32_t gm_tpleok4l3joh2vo_i[];
extern const gm_tmpl_piece gm_tpleok4l3joh2vo_p[];
extern const gm_spec *const gm_tpleok4l3joh2vo_s[];
extern const gm_tmpl_piece gm_tpleonu21sc9fi7_p[];
extern const gm_tmpl gm_tplepdvp8ofjal7;
extern const uint32_t gm_tplepdvp8ofjal7_i[];
extern const gm_tmpl_piece gm_tplepdvp8ofjal7_p[];
extern const gm_spec *const gm_tplepdvp8ofjal7_s[];
extern const uint32_t gm_tplevafblg3gmq9_i[];
extern const gm_tmpl_piece gm_tplf13m40qk0qd0_p[];
extern const uint32_t gm_tplf27d39e1vcer_i[];
extern const gm_tmpl gm_tplf3c2iulsht2e;
extern const uint32_t gm_tplf3c2iulsht2e_i[];
extern const gm_tmpl_piece gm_tplf3c2iulsht2e_p[];
extern const gm_spec *const gm_tplf3c2iulsht2e_s[];
extern const gm_tmpl gm_tplfb2ai3ogr30d;
extern const uint32_t gm_tplfb2ai3ogr30d_i[];
extern const gm_tmpl_piece gm_tplfb2ai3ogr30d_p[];
extern const gm_spec *const gm_tplfb2ai3ogr30d_s[];
extern const gm_tmpl gm_tplfft5kohcphn8;
extern const uint32_t gm_tplfft5kohcphn8_i[];
extern const gm_tmpl_piece gm_tplfft5kohcphn8_p[];
extern const gm_spec *const gm_tplfft5kohcphn8_s[];
extern const gm_tmpl gm_tplfjobpnodgc6e;
extern const uint32_t gm_tplfjobpnodgc6e_i[];
extern const gm_tmpl_piece gm_tplfjobpnodgc6e_p[];
extern const gm_spec *const gm_tplfjobpnodgc6e_s[];
extern const uint32_t gm_tplfm527r729efa_i[];
extern const gm_spec *const gm_tplfo19v5itil8t_s[];
extern const uint32_t gm_tplfoosl93e8k5t_i[];
extern const gm_tmpl_piece gm_tplfqk35ejq39la_p[];
extern const gm_tmpl_piece gm_tplfqr816g9de0k_p[];
extern const gm_spec *const gm_tplfsstr25ojml5_s[];
extern const gm_spec *const gm_tplft4ksaprlqfg_s[];
extern const uint32_t gm_tplftchh41b473r_i[];
extern const gm_spec *const gm_tplfv85d3oogq60_s[];
extern const gm_spec *const gm_tplg0rms0t7302m_s[];
extern const gm_tmpl gm_tplg3ifbt1a32e1;
extern const uint32_t gm_tplg3ifbt1a32e1_i[];
extern const gm_tmpl_piece gm_tplg3ifbt1a32e1_p[];
extern const gm_spec *const gm_tplg3ifbt1a32e1_s[];
extern const gm_spec *const gm_tplg500ggupdf4i_s[];
extern const uint32_t gm_tplge7tbn4tc243_i[];
extern const gm_tmpl_piece gm_tplggcatbkggmn2_p[];
extern const gm_tmpl gm_tplghi16hba81gr;
extern const uint32_t gm_tplghi16hba81gr_i[];
extern const gm_tmpl_piece gm_tplghi16hba81gr_p[];
extern const gm_spec *const gm_tplghi16hba81gr_s[];
extern const uint32_t gm_tplgism5t1v67p6_i[];
extern const uint32_t gm_tplgjeridtvkml4_i[];
extern const uint32_t gm_tplgl79fs8kklen_i[];
extern const uint32_t gm_tplgldsm5csp2ge_i[];
extern const gm_tmpl gm_tplgp15dehsbtkk;
extern const uint32_t gm_tplgp15dehsbtkk_i[];
extern const gm_tmpl_piece gm_tplgp15dehsbtkk_p[];
extern const gm_spec *const gm_tplgp15dehsbtkk_s[];
extern const gm_tmpl_piece gm_tplgp3qh1m090bm_p[];
extern const uint32_t gm_tplgt8u7d5aku5b_i[];
extern const gm_tmpl gm_tplh0qrll9idrlf;
extern const uint32_t gm_tplh0qrll9idrlf_i[];
extern const gm_tmpl_piece gm_tplh0qrll9idrlf_p[];
extern const gm_spec *const gm_tplh0qrll9idrlf_s[];
extern const gm_tmpl gm_tplh1blptpemhkl;
extern const uint32_t gm_tplh1blptpemhkl_i[];
extern const gm_tmpl_piece gm_tplh1blptpemhkl_p[];
extern const gm_spec *const gm_tplh1blptpemhkl_s[];
extern const uint32_t gm_tplh5ff53j0j0d2_i[];
extern const gm_tmpl gm_tplh77qt2i1svjd;
extern const uint32_t gm_tplh77qt2i1svjd_i[];
extern const gm_tmpl_piece gm_tplh77qt2i1svjd_p[];
extern const gm_spec *const gm_tplh77qt2i1svjd_s[];
extern const gm_tmpl gm_tplhcdgfv6kmmph;
extern const uint32_t gm_tplhcdgfv6kmmph_i[];
extern const gm_tmpl_piece gm_tplhcdgfv6kmmph_p[];
extern const gm_spec *const gm_tplhcdgfv6kmmph_s[];
extern const gm_tmpl gm_tplhde3h0j19bik;
extern const uint32_t gm_tplhde3h0j19bik_i[];
extern const gm_tmpl_piece gm_tplhde3h0j19bik_p[];
extern const gm_spec *const gm_tplhde3h0j19bik_s[];
extern const gm_tmpl gm_tplhen8m8tu01kk;
extern const uint32_t gm_tplhen8m8tu01kk_i[];
extern const gm_tmpl_piece gm_tplhen8m8tu01kk_p[];
extern const gm_spec *const gm_tplhen8m8tu01kk_s[];
extern const uint32_t gm_tplhiqpct20jd67_i[];
extern const gm_tmpl gm_tplhkamq6lfutut;
extern const uint32_t gm_tplhkamq6lfutut_i[];
extern const gm_tmpl_piece gm_tplhkamq6lfutut_p[];
extern const gm_spec *const gm_tplhkamq6lfutut_s[];
extern const gm_tmpl_piece gm_tplhkjcpttbsqt0_p[];
extern const gm_tmpl gm_tplhnpn03800fme;
extern const uint32_t gm_tplhnpn03800fme_i[];
extern const gm_tmpl_piece gm_tplhnpn03800fme_p[];
extern const gm_spec *const gm_tplhnpn03800fme_s[];
extern const gm_tmpl gm_tplhrko1gs9n6tk;
extern const uint32_t gm_tplhrko1gs9n6tk_i[];
extern const gm_tmpl_piece gm_tplhrko1gs9n6tk_p[];
extern const gm_spec *const gm_tplhrko1gs9n6tk_s[];
extern const gm_spec *const gm_tpli3v24a6u14sa_s[];
extern const gm_tmpl_piece gm_tpli6589k90khul_p[];
extern const gm_spec *const gm_tpli7f4oqov8ksb_s[];
extern const gm_tmpl gm_tpli7ohq5o5sj5n;
extern const uint32_t gm_tpli7ohq5o5sj5n_i[];
extern const gm_tmpl_piece gm_tpli7ohq5o5sj5n_p[];
extern const gm_spec *const gm_tpli7ohq5o5sj5n_s[];
extern const gm_tmpl gm_tpli8i2223b0cge;
extern const uint32_t gm_tpli8i2223b0cge_i[];
extern const gm_tmpl_piece gm_tpli8i2223b0cge_p[];
extern const gm_spec *const gm_tpli8i2223b0cge_s[];
extern const gm_tmpl gm_tpli9uflldtkfq3;
extern const uint32_t gm_tpli9uflldtkfq3_i[];
extern const gm_tmpl_piece gm_tpli9uflldtkfq3_p[];
extern const gm_spec *const gm_tpli9uflldtkfq3_s[];
extern const gm_spec *const gm_tplibfhnj0illo7_s[];
extern const gm_spec *const gm_tplic8gc0qdtld4_s[];
extern const uint32_t gm_tpligbj3kvvunpr_i[];
extern const gm_tmpl gm_tpligtpf80arr7h;
extern const uint32_t gm_tpligtpf80arr7h_i[];
extern const gm_tmpl_piece gm_tpligtpf80arr7h_p[];
extern const gm_spec *const gm_tpligtpf80arr7h_s[];
extern const gm_tmpl gm_tplijibrlknrr0j;
extern const uint32_t gm_tplijibrlknrr0j_i[];
extern const gm_tmpl_piece gm_tplijibrlknrr0j_p[];
extern const gm_spec *const gm_tplijibrlknrr0j_s[];
extern const uint32_t gm_tplims1qainr636_i[];
extern const gm_tmpl_piece gm_tplin004j5gtkru_p[];
extern const gm_tmpl_piece gm_tplio7v2odie8p1_p[];
extern const gm_spec *const gm_tplio7v2odie8p1_s[];
extern const uint32_t gm_tplip1v4sd2477s_i[];
extern const gm_tmpl gm_tpliu52igp1lbt6;
extern const uint32_t gm_tpliu52igp1lbt6_i[];
extern const gm_tmpl_piece gm_tpliu52igp1lbt6_p[];
extern const gm_spec *const gm_tpliu52igp1lbt6_s[];
extern const gm_spec *const gm_tplivckk5jvcluc_s[];
extern const gm_tmpl gm_tplivip1s1762gt;
extern const uint32_t gm_tplivip1s1762gt_i[];
extern const gm_tmpl_piece gm_tplivip1s1762gt_p[];
extern const gm_spec *const gm_tplivip1s1762gt_s[];
extern const gm_spec *const gm_tplj2nt5hsf4u73_s[];
extern const gm_tmpl_piece gm_tplj4gqj9p0fguq_p[];
extern const uint32_t gm_tplj6cku46nvkj5_i[];
extern const gm_spec *const gm_tplj6imuu9dopvn_s[];
extern const gm_tmpl_piece gm_tplj78420ela1cg_p[];
extern const gm_spec *const gm_tplj7a4hf9tva3v_s[];
extern const gm_spec *const gm_tplj972sj9sp61d_s[];
extern const gm_tmpl_piece gm_tpljgv7fkm5ld25_p[];
extern const uint32_t gm_tpljkecvj49gp71_i[];
extern const gm_tmpl_piece gm_tpljq1be78i0ptp_p[];
extern const uint32_t gm_tpljv32on6ui3vn_i[];
extern const gm_tmpl_piece gm_tpljv32on6ui3vn_p[];
extern const uint32_t gm_tpljveu49ijrgsk_i[];
extern const gm_tmpl_piece gm_tpljveu49ijrgsk_p[];
extern const gm_tmpl_piece gm_tplk13976gpibvh_p[];
extern const gm_tmpl gm_tplk25d3iiaamil;
extern const uint32_t gm_tplk25d3iiaamil_i[];
extern const gm_tmpl_piece gm_tplk25d3iiaamil_p[];
extern const gm_spec *const gm_tplk25d3iiaamil_s[];
extern const uint32_t gm_tplk27ieg1b14ol_i[];
extern const uint32_t gm_tplk6g6bjh5rkat_i[];
extern const gm_tmpl_piece gm_tplk7hjamhd5jcl_p[];
extern const gm_tmpl_piece gm_tplk83cf3bpuiqb_p[];
extern const gm_spec *const gm_tplkg3pomogcrsa_s[];
extern const gm_tmpl_piece gm_tplkik9smkp1eb6_p[];
extern const gm_tmpl gm_tplkj8cf8psv8p6;
extern const uint32_t gm_tplkj8cf8psv8p6_i[];
extern const gm_tmpl_piece gm_tplkj8cf8psv8p6_p[];
extern const gm_spec *const gm_tplkj8cf8psv8p6_s[];
extern const gm_tmpl_piece gm_tplkjc5mpc5i80h_p[];
extern const uint32_t gm_tplknfbq49i74sp_i[];
extern const gm_spec *const gm_tplkodpfg3ik1kh_s[];
extern const gm_tmpl gm_tplkp06s34ois53;
extern const uint32_t gm_tplkp06s34ois53_i[];
extern const gm_tmpl_piece gm_tplkp06s34ois53_p[];
extern const gm_spec *const gm_tplkp06s34ois53_s[];
extern const gm_spec *const gm_tplkqb8bq1vg3ka_s[];
extern const gm_spec *const gm_tplksrq9kcn68vt_s[];
extern const uint32_t gm_tplkucr7969socr_i[];
extern const gm_tmpl gm_tplkun0h8smcrq9;
extern const uint32_t gm_tplkun0h8smcrq9_i[];
extern const gm_tmpl_piece gm_tplkun0h8smcrq9_p[];
extern const gm_spec *const gm_tplkun0h8smcrq9_s[];
extern const gm_tmpl gm_tpll1ot8bjie65s;
extern const uint32_t gm_tpll1ot8bjie65s_i[];
extern const gm_tmpl_piece gm_tpll1ot8bjie65s_p[];
extern const gm_spec *const gm_tpll1ot8bjie65s_s[];
extern const gm_spec *const gm_tpll7e7l256ra8m_s[];
extern const gm_tmpl gm_tpllak8uc09ui7v;
extern const uint32_t gm_tpllak8uc09ui7v_i[];
extern const gm_tmpl_piece gm_tpllak8uc09ui7v_p[];
extern const gm_spec *const gm_tpllak8uc09ui7v_s[];
extern const gm_tmpl gm_tpllcp48j1qim70;
extern const uint32_t gm_tpllcp48j1qim70_i[];
extern const gm_tmpl_piece gm_tpllcp48j1qim70_p[];
extern const gm_spec *const gm_tpllcp48j1qim70_s[];
extern const gm_spec *const gm_tplld08lp5kl07i_s[];
extern const gm_tmpl_piece gm_tplld9ec28u7qtd_p[];
extern const uint32_t gm_tplld9eu0oenqb7_i[];
extern const gm_spec *const gm_tplld9eu0oenqb7_s[];
extern const gm_spec *const gm_tpllddo4nlukosd_s[];
extern const uint32_t gm_tpllg6ik7v6st8g_i[];
extern const gm_tmpl_piece gm_tpllir4kiseuk2b_p[];
extern const gm_spec *const gm_tplliui9i6kojq8_s[];
extern const gm_spec *const gm_tpllnpq25q3a5a4_s[];
extern const gm_spec *const gm_tpllo1j5d36u8hp_s[];
extern const gm_spec *const gm_tpllovel7a2ips1_s[];
extern const gm_tmpl gm_tpllp752obmvr55;
extern const uint32_t gm_tpllp752obmvr55_i[];
extern const gm_tmpl_piece gm_tpllp752obmvr55_p[];
extern const gm_spec *const gm_tpllp752obmvr55_s[];
extern const gm_tmpl gm_tplls1lesito750;
extern const uint32_t gm_tplls1lesito750_i[];
extern const gm_tmpl_piece gm_tplls1lesito750_p[];
extern const gm_spec *const gm_tplls1lesito750_s[];
extern const gm_spec *const gm_tpllsaus03ne167_s[];
extern const gm_tmpl_piece gm_tpllsre3itruefn_p[];
extern const gm_tmpl_piece gm_tplm3f7baid20me_p[];
extern const gm_tmpl gm_tplm3qlt5n96af0;
extern const uint32_t gm_tplm3qlt5n96af0_i[];
extern const gm_tmpl_piece gm_tplm3qlt5n96af0_p[];
extern const gm_spec *const gm_tplm3qlt5n96af0_s[];
extern const gm_tmpl_piece gm_tplm6qp3tlbq28j_p[];
extern const gm_spec *const gm_tplm8s7gnb70j1j_s[];
extern const gm_spec *const gm_tplm9hj31tk9ip4_s[];
extern const gm_tmpl_piece gm_tplmaqqdmni75bf_p[];
extern const uint32_t gm_tplme3pul5hs3bf_i[];
extern const gm_tmpl_piece gm_tplmekan10d5buf_p[];
extern const gm_spec *const gm_tplmghq7vvcvnvi_s[];
extern const gm_tmpl gm_tplmh3jfplam66u;
extern const uint32_t gm_tplmh3jfplam66u_i[];
extern const gm_tmpl_piece gm_tplmh3jfplam66u_p[];
extern const gm_spec *const gm_tplmh3jfplam66u_s[];
extern const gm_tmpl gm_tplmiqlr2bu75gm;
extern const uint32_t gm_tplmiqlr2bu75gm_i[];
extern const gm_tmpl_piece gm_tplmiqlr2bu75gm_p[];
extern const gm_spec *const gm_tplmiqlr2bu75gm_s[];
extern const gm_tmpl_piece gm_tplmjku4vg3eupf_p[];
extern const gm_tmpl_piece gm_tplmjmservvuqtp_p[];
extern const gm_spec *const gm_tplmkb4jrr2jqel_s[];
extern const uint32_t gm_tplmo458jpb0n1e_i[];
extern const uint32_t gm_tplmoo8v17lb0ql_i[];
extern const uint32_t gm_tplmt4a97qd5cta_i[];
extern const gm_tmpl gm_tpln2i759e19cgt;
extern const uint32_t gm_tpln2i759e19cgt_i[];
extern const gm_tmpl_piece gm_tpln2i759e19cgt_p[];
extern const gm_spec *const gm_tpln2i759e19cgt_s[];
extern const gm_tmpl gm_tpln4i290aeoim9;
extern const uint32_t gm_tpln4i290aeoim9_i[];
extern const gm_tmpl_piece gm_tpln4i290aeoim9_p[];
extern const gm_spec *const gm_tpln4i290aeoim9_s[];
extern const uint32_t gm_tpln4t06vgusdj4_i[];
extern const gm_tmpl_piece gm_tpln4t9g9do4qg7_p[];
extern const uint32_t gm_tplna8gfl3ukgs3_i[];
extern const gm_tmpl_piece gm_tplncqge1lihp58_p[];
extern const gm_tmpl gm_tplnevoink17fov;
extern const uint32_t gm_tplnevoink17fov_i[];
extern const gm_tmpl_piece gm_tplnevoink17fov_p[];
extern const gm_spec *const gm_tplnevoink17fov_s[];
extern const gm_tmpl_piece gm_tplng1u8s5kl5ir_p[];
extern const gm_spec *const gm_tplng1u8s5kl5ir_s[];
extern const gm_spec *const gm_tplng9oodjda6bg_s[];
extern const gm_tmpl_piece gm_tplnm0o65j76qg0_p[];
extern const uint32_t gm_tplnm352386bmep_i[];
extern const uint32_t gm_tplnnlu3i25296k_i[];
extern const gm_tmpl gm_tplnodn319tb55r;
extern const uint32_t gm_tplnodn319tb55r_i[];
extern const gm_tmpl_piece gm_tplnodn319tb55r_p[];
extern const gm_spec *const gm_tplnodn319tb55r_s[];
extern const uint32_t gm_tplo12j44trajdm_i[];
extern const gm_spec *const gm_tplo4cs7gli8ts2_s[];
extern const gm_tmpl_piece gm_tplo4mr4l55q97r_p[];
extern const gm_spec *const gm_tplo5614u5649ka_s[];
extern const gm_spec *const gm_tplo867268s51oj_s[];
extern const gm_tmpl gm_tplo8vr0jo68llo;
extern const uint32_t gm_tplo8vr0jo68llo_i[];
extern const gm_tmpl_piece gm_tplo8vr0jo68llo_p[];
extern const gm_spec *const gm_tplo8vr0jo68llo_s[];
extern const gm_tmpl gm_tplob6co4svk3k5;
extern const uint32_t gm_tplob6co4svk3k5_i[];
extern const gm_tmpl_piece gm_tplob6co4svk3k5_p[];
extern const gm_spec *const gm_tplob6co4svk3k5_s[];
extern const uint32_t gm_tploblcdf1g38ca_i[];
extern const gm_tmpl gm_tplodl7i2apj0bs;
extern const uint32_t gm_tplodl7i2apj0bs_i[];
extern const gm_tmpl_piece gm_tplodl7i2apj0bs_p[];
extern const gm_spec *const gm_tplodl7i2apj0bs_s[];
extern const uint32_t gm_tplogq0vb9du4ii_i[];
extern const gm_tmpl_piece gm_tplogq0vb9du4ii_p[];
extern const gm_tmpl_piece gm_tploh2305pu3svo_p[];
extern const gm_tmpl_piece gm_tploj0vopi0n43l_p[];
extern const gm_spec *const gm_tploj0vopi0n43l_s[];
extern const uint32_t gm_tploj5r79v5kirr_i[];
extern const gm_spec *const gm_tploj5r79v5kirr_s[];
extern const gm_tmpl_piece gm_tplomrgvu31uqof_p[];
extern const gm_tmpl gm_tploqolhbpuoj57;
extern const uint32_t gm_tploqolhbpuoj57_i[];
extern const gm_tmpl_piece gm_tploqolhbpuoj57_p[];
extern const gm_spec *const gm_tploqolhbpuoj57_s[];
extern const gm_tmpl_piece gm_tplos649kqnf7fi_p[];
extern const gm_tmpl gm_tplotas2madniqp;
extern const uint32_t gm_tplotas2madniqp_i[];
extern const gm_tmpl_piece gm_tplotas2madniqp_p[];
extern const gm_spec *const gm_tplotas2madniqp_s[];
extern const gm_tmpl_piece gm_tploui9f30uh460_p[];
extern const gm_tmpl_piece gm_tplp4f8nloo6fdo_p[];
extern const uint32_t gm_tplp7faum694g3u_i[];
extern const gm_spec *const gm_tplp7gdl2lerimh_s[];
extern const gm_tmpl_piece gm_tplpa2ap60lqeo8_p[];
extern const uint32_t gm_tplpa4i214gb17v_i[];
extern const gm_tmpl_piece gm_tplpa4i214gb17v_p[];
extern const gm_spec *const gm_tplpa4i214gb17v_s[];
extern const uint32_t gm_tplpilpt4lu4sgv_i[];
extern const uint32_t gm_tplpjsmktfrt57b_i[];
extern const uint32_t gm_tplpqhejpqnulcm_i[];
extern const gm_tmpl_piece gm_tplpqhejpqnulcm_p[];
extern const uint32_t gm_tplprl3f63vi5u6_i[];
extern const gm_tmpl_piece gm_tplpsmnsqmt7n3e_p[];
extern const gm_spec *const gm_tplptgaia3s19c9_s[];
extern const gm_tmpl_piece gm_tplptk7v9d6qojh_p[];
extern const gm_tmpl gm_tplptu6sgqf50o0;
extern const uint32_t gm_tplptu6sgqf50o0_i[];
extern const gm_tmpl_piece gm_tplptu6sgqf50o0_p[];
extern const gm_spec *const gm_tplptu6sgqf50o0_s[];
extern const gm_spec *const gm_tplpv6nab1nov2l_s[];
extern const gm_tmpl_piece gm_tplpvfl1p0n8is8_p[];
extern const uint32_t gm_tplq22c8v3q90vp_i[];
extern const gm_spec *const gm_tplq22c8v3q90vp_s[];
extern const uint32_t gm_tplq2990pmh4vlq_i[];
extern const gm_tmpl_piece gm_tplq74l4dgr0l9g_p[];
extern const uint32_t gm_tplqbbl1qig0e0s_i[];
extern const gm_tmpl gm_tplqbbmojia0cmf;
extern const gm_tmpl_piece gm_tplqbbmojia0cmf_p[];
extern const gm_tmpl gm_tplqbglsd979t5c;
extern const uint32_t gm_tplqbglsd979t5c_i[];
extern const gm_tmpl_piece gm_tplqbglsd979t5c_p[];
extern const gm_spec *const gm_tplqbglsd979t5c_s[];
extern const uint32_t gm_tplqc1ev2l2fda9_i[];
extern const gm_tmpl gm_tplqfgvjo31nom3;
extern const uint32_t gm_tplqfgvjo31nom3_i[];
extern const gm_tmpl_piece gm_tplqfgvjo31nom3_p[];
extern const gm_spec *const gm_tplqfgvjo31nom3_s[];
extern const uint32_t gm_tplqhu7t9iljb1t_i[];
extern const uint32_t gm_tplql7vfevun5ae_i[];
extern const uint32_t gm_tplqm5shuhajt4a_i[];
extern const gm_spec *const gm_tplqm5shuhajt4a_s[];
extern const gm_spec *const gm_tplqn6e8rqmlvpo_s[];
extern const gm_spec *const gm_tplqpg9790rv4ki_s[];
extern const gm_spec *const gm_tplqrfpl6ht82bm_s[];
extern const gm_spec *const gm_tplr2tuff1mvdst_s[];
extern const uint32_t gm_tplr3ni3ai315ji_i[];
extern const gm_tmpl_piece gm_tplr7712ujh33fl_p[];
extern const uint32_t gm_tplr7pcqj5621b9_i[];
extern const gm_spec *const gm_tplr7pcqj5621b9_s[];
extern const gm_tmpl_piece gm_tplr8vkqgn7raqo_p[];
extern const gm_tmpl gm_tplr9mrmvfj4528;
extern const uint32_t gm_tplr9mrmvfj4528_i[];
extern const gm_tmpl_piece gm_tplr9mrmvfj4528_p[];
extern const gm_spec *const gm_tplr9mrmvfj4528_s[];
extern const gm_spec *const gm_tplrd5hip684e7e_s[];
extern const gm_tmpl_piece gm_tplre5cfbnr7ltv_p[];
extern const uint32_t gm_tplrkvt0j8tqlqg_i[];
extern const gm_tmpl_piece gm_tplrodjuj3fgmsa_p[];
extern const gm_spec *const gm_tplrof4shrhlnf8_s[];
extern const gm_tmpl gm_tplrqgv2l0evbdg;
extern const uint32_t gm_tplrqgv2l0evbdg_i[];
extern const gm_tmpl_piece gm_tplrqgv2l0evbdg_p[];
extern const gm_spec *const gm_tplrqgv2l0evbdg_s[];
extern const gm_tmpl gm_tplrsj391bsgr1p;
extern const uint32_t gm_tplrsj391bsgr1p_i[];
extern const gm_tmpl_piece gm_tplrsj391bsgr1p_p[];
extern const gm_spec *const gm_tplrsj391bsgr1p_s[];
extern const uint32_t gm_tplrumqd89erlgq_i[];
extern const gm_tmpl_piece gm_tpls2ou5a11vcn7_p[];
extern const gm_tmpl_piece gm_tpls4bcac20qnq6_p[];
extern const uint32_t gm_tpls4d1lh9jd2u8_i[];
extern const gm_spec *const gm_tpls5kpq7mskrde_s[];
extern const gm_spec *const gm_tpls7s61lfbg9l6_s[];
extern const gm_spec *const gm_tplsa4s74k8e6ci_s[];
extern const gm_spec *const gm_tplsb0p88vlp4a0_s[];
extern const gm_tmpl gm_tplscq8dbtjfamh;
extern const uint32_t gm_tplscq8dbtjfamh_i[];
extern const gm_tmpl_piece gm_tplscq8dbtjfamh_p[];
extern const gm_spec *const gm_tplscq8dbtjfamh_s[];
extern const gm_tmpl_piece gm_tplsg1jhb9vp948_p[];
extern const uint32_t gm_tplsh3mbm625h0g_i[];
extern const gm_spec *const gm_tplsiiifs0eedvi_s[];
extern const gm_tmpl gm_tplsjtf9pg2ergu;
extern const uint32_t gm_tplsjtf9pg2ergu_i[];
extern const gm_tmpl_piece gm_tplsjtf9pg2ergu_p[];
extern const gm_spec *const gm_tplsjtf9pg2ergu_s[];
extern const gm_tmpl gm_tplsk8in0nloalf;
extern const uint32_t gm_tplsk8in0nloalf_i[];
extern const gm_tmpl_piece gm_tplsk8in0nloalf_p[];
extern const gm_spec *const gm_tplsk8in0nloalf_s[];
extern const gm_tmpl gm_tplsl1s2bnhtmnn;
extern const uint32_t gm_tplsl1s2bnhtmnn_i[];
extern const gm_tmpl_piece gm_tplsl1s2bnhtmnn_p[];
extern const gm_spec *const gm_tplsl1s2bnhtmnn_s[];
extern const gm_tmpl_piece gm_tplsm5f7cplsvdp_p[];
extern const gm_tmpl gm_tplso01g2paq6o6;
extern const uint32_t gm_tplso01g2paq6o6_i[];
extern const gm_tmpl_piece gm_tplso01g2paq6o6_p[];
extern const gm_spec *const gm_tplso01g2paq6o6_s[];
extern const gm_spec *const gm_tplso4fjesdi372_s[];
extern const gm_spec *const gm_tplsogg2sp0m9p9_s[];
extern const gm_tmpl_piece gm_tplt0qsjg06adbb_p[];
extern const gm_tmpl_piece gm_tplt6nq68u4co32_p[];
extern const uint32_t gm_tplt7ak7qgojf4s_i[];
extern const gm_tmpl_piece gm_tplt7ak7qgojf4s_p[];
extern const gm_tmpl gm_tpltdoamgi2k9f9;
extern const uint32_t gm_tpltdoamgi2k9f9_i[];
extern const gm_tmpl_piece gm_tpltdoamgi2k9f9_p[];
extern const gm_spec *const gm_tpltdoamgi2k9f9_s[];
extern const gm_tmpl_piece gm_tplteu0ijrjjsvv_p[];
extern const uint32_t gm_tpltnai7di796d8_i[];
extern const gm_tmpl_piece gm_tpltntsi389cfqq_p[];
extern const gm_tmpl gm_tpltrvmjk8jhmh7;
extern const uint32_t gm_tpltrvmjk8jhmh7_i[];
extern const gm_tmpl_piece gm_tpltrvmjk8jhmh7_p[];
extern const gm_spec *const gm_tpltrvmjk8jhmh7_s[];
extern const gm_tmpl_piece gm_tpltur94fmrrcmk_p[];
extern const gm_spec *const gm_tplu65cpe6nhlbb_s[];
extern const uint32_t gm_tplu76evoc63de2_i[];
extern const gm_tmpl_piece gm_tplu76evoc63de2_p[];
extern const uint32_t gm_tplu7k4jvnnpqko_i[];
extern const uint32_t gm_tplu9j09sf50vch_i[];
extern const gm_tmpl_piece gm_tplu9uohqqitldd_p[];
extern const gm_tmpl gm_tpludqpd0ngjfu6;
extern const uint32_t gm_tpludqpd0ngjfu6_i[];
extern const gm_tmpl_piece gm_tpludqpd0ngjfu6_p[];
extern const gm_spec *const gm_tpludqpd0ngjfu6_s[];
extern const gm_spec *const gm_tplufdr5r98ll05_s[];
extern const uint32_t gm_tpluh0hed6nj59d_i[];
extern const gm_tmpl_piece gm_tpluhfd3hvppdji_p[];
extern const gm_tmpl gm_tplui5jhtbi10vv;
extern const uint32_t gm_tplui5jhtbi10vv_i[];
extern const gm_tmpl_piece gm_tplui5jhtbi10vv_p[];
extern const gm_spec *const gm_tplui5jhtbi10vv_s[];
extern const uint32_t gm_tplukjghf5ng2te_i[];
extern const gm_tmpl gm_tplulq1qidn3nog;
extern const uint32_t gm_tplulq1qidn3nog_i[];
extern const gm_tmpl_piece gm_tplulq1qidn3nog_p[];
extern const gm_spec *const gm_tplulq1qidn3nog_s[];
extern const gm_tmpl gm_tplum1i7fq87rvg;
extern const uint32_t gm_tplum1i7fq87rvg_i[];
extern const gm_tmpl_piece gm_tplum1i7fq87rvg_p[];
extern const gm_spec *const gm_tplum1i7fq87rvg_s[];
extern const gm_tmpl_piece gm_tpluoji9akrnj9c_p[];
extern const gm_tmpl_piece gm_tplut4ib9ov72oe_p[];
extern const gm_tmpl gm_tpluvp47iqcj4uv;
extern const uint32_t gm_tpluvp47iqcj4uv_i[];
extern const gm_tmpl_piece gm_tpluvp47iqcj4uv_p[];
extern const gm_spec *const gm_tpluvp47iqcj4uv_s[];
extern const gm_tmpl_piece gm_tplv0flrfdqimb1_p[];
extern const uint32_t gm_tplv28pi7i8vk84_i[];
extern const uint32_t gm_tplv3tv8ufguj7s_i[];
extern const gm_spec *const gm_tplvbcfr0k6nmhv_s[];
extern const gm_tmpl_piece gm_tplvcccam8nulr1_p[];
extern const gm_tmpl_piece gm_tplvj2lddfm3egc_p[];
extern const uint32_t gm_tplvk1pmcp9tr4p_i[];
extern const uint32_t gm_tplvkvnlb2orh55_i[];
extern const uint32_t gm_tplvm7e7lfhcheu_i[];
extern const uint32_t gm_tplvma8di86n64c_i[];
extern const gm_tmpl_piece gm_tplvonunpuh0kn8_p[];
extern const gm_spec *const gm_tplvqa6aqf5q6ij_s[];
extern const gm_tmpl_piece gm_tplvqfop4uu1u5q_p[];
extern const gm_tmpl_piece gm_tplvrmulr6rg858_p[];
extern const gm_variant gm_tyo89coao8kc_v[];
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_45c7fbe_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_45c7fbe F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* ln */
    gm_b16_8 gm_l2; /* t */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = gm_f_trim_fdrfe6i(t5);
            gm_l2 = t6;
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (t8) {
                void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_safe_foreign_call_f6mrbu4 *)((&F.h)->up))->l0));
                gm_b16_8 t10 = gm_l2;
                gm_b0_1 t11 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t9, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcuvj7t66sp6i8, 492, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4kveanr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_4kveanr F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_check_triple_defs_f0u44ql *)((&F.h)->up))->l3);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcmm27gepldtcm, 273, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_line_l6u87p9 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b0_1 t3 = gm_f_indent_line_b3mckqa_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 128);
    gm_b16_8 t6 = gm_l1;
    gm_b0_1 t7 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 128);
    gm_b0_1 t10 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t9, ((uint8_t)10ULL));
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
const char gm_src0ih77f43mhf2[] = "compiler/types/types.gm";
const char gm_src273937kcgkuc[] = "compiler/lir/lower_ctrl.gm";
const char gm_src2pgaip05o19o[] = "compiler/load/when.gm";
const char gm_src3dhhc4laniae[] = "compiler/repl/repl.gm";
const char gm_src4tam33qo20j7[] = "compiler/check/stack_size.gm";
const char gm_src6unagr666v56[] = "compiler/interp/bc.gm";
const char gm_src8rkcvgj0m67m[] = "lib/std/big/div.gm";
const char gm_src9vg8k4mbj38f[] = "compiler/eval/eval.gm";
const char gm_srca29n3fkrpbdt[] = "compiler/cgen/borrow.gm";
const char gm_srcbg7brok07hu6[] = "compiler/native/inline.gm";
const char gm_srccfhjr4r9mdef[] = "compiler/cgen/units.gm";
const char gm_srcdup3tts0ljvi[] = "compiler/lint/naming.gm";
const char gm_srcgnue6os4vmvd[] = "compiler/native/emit_wasm.gm";
const char gm_srcihhtlsvd7f6i[] = "compiler/cgen/fiber.gm";
const char gm_srclihpvinlr4pp[] = "compiler/native/lower_safe.gm";
const char gm_srclt70oog8j9io[] = "compiler/pkg/edit.gm";
const char gm_srcokt2jple4egm[] = "compiler/lir/spec.gm";
const char gm_srcr9oeab0h5mup[] = "lib/std/fiber/fiber.gm";
const char gm_srct4pcukr5kqhq[] = "compiler/check/perform.gm";
const char gm_srcu4ee17t4impf[] = "compiler/pkg/lock.gm";
const char gm_srcue4ionbe9lgh[] = "compiler/eval/ops.gm";
const gm_c3t36dlh4g5_t gm_c3t36dlh4g5[1] __attribute__((aligned(8))) = {{(const void *)(gm_cdvl4a09e32), {18,0,0,0,0,0,0,0}}};
const gm_c7mc3uaor1r_t gm_c7mc3uaor1r[1] __attribute__((aligned(8))) = {{{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cengcve4em1), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}}};
const gm_c9kbl60m0p1_t gm_c9kbl60m0p1[1] __attribute__((aligned(8))) = {{(const void *)(gm_cevul129rob), {10,0,0,0,0,0,0,0}, (const void *)(gm_c9oe5gg82p1), {2,0,0,0,0,0,0,0}, (const void *)(gm_ctdos761qhv), {24,0,0,0,0,0,0,0}, (const void *)(gm_c8n2snqh7oa), {7,0,0,0,0,0,0,0}, (const void *)(gm_cleofv5o9c3), {20,0,0,0,0,0,0,0}, (const void *)(gm_chu416voice), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmfv96v1t2i), {15,0,0,0,0,0,0,0}, (const void *)(gm_c91b5015n9t), {20,0,0,0,0,0,0,0}}};
const gm_cai164r033u_t gm_cai164r033u[1] __attribute__((aligned(8))) = {{(const void *)(gm_ct6asj8mekt), {34,0,0,0,0,0,0,0}}};
const gm_cev3sfhfj2p_t gm_cev3sfhfj2p[1] __attribute__((aligned(8))) = {{(const void *)(gm_c1qv4qjgsc9), {7,0,0,0,0,0,0,0}, (const void *)(gm_ceq9kh1e7ck), {7,0,0,0,0,0,0,0}, (const void *)(gm_cm9aodfhip7), {5,0,0,0,0,0,0,0}}};
const gm_cigdn81ldc9_t gm_cigdn81ldc9[1] __attribute__((aligned(8))) = {{(const void *)(gm_cpkiil8fc4e), {6,0,0,0,0,0,0,0}}};
const gm_cka4oohkshv_t gm_cka4oohkshv[1] __attribute__((aligned(8))) = {{(const void *)(gm_c2t4q8gsqsl), {3,0,0,0,0,0,0,0}, (const void *)(gm_c311b27lqem), {5,0,0,0,0,0,0,0}, (const void *)(gm_c6fgtimd3il), {8,0,0,0,0,0,0,0}, (const void *)(gm_clj49qvgrpn), {3,0,0,0,0,0,0,0}, (const void *)(gm_c5lrgm5j673), {5,0,0,0,0,0,0,0}, (const void *)(gm_c4j9utibsmh), {6,0,0,0,0,0,0,0}, (const void *)(gm_ct1fm60hrci), {4,0,0,0,0,0,0,0}, (const void *)(gm_ck4pksg2re9), {4,0,0,0,0,0,0,0}, (const void *)(gm_cfv7g68ca5r), {8,0,0,0,0,0,0,0}, (const void *)(gm_chu6kqk7n7m), {3,0,0,0,0,0,0,0}, (const void *)(gm_c0on8osiuo6), {5,0,0,0,0,0,0,0}, (const void *)(gm_c8je55vlhur), {2,0,0,0,0,0,0,0}, (const void *)(gm_c28e6r6fc17), {3,0,0,0,0,0,0,0}, (const void *)(gm_cj54d91346t), {2,0,0,0,0,0,0,0}, (const void *)(gm_csugnm93cnb), {6,0,0,0,0,0,0,0}, (const void *)(gm_ctf8kltriqb), {2,0,0,0,0,0,0,0}, (const void *)(gm_cq3tl31s253), {2,0,0,0,0,0,0,0}, (const void *)(gm_cqq41hlun1j), {5,0,0,0,0,0,0,0}, (const void *)(gm_cfi8o27oni0), {3,0,0,0,0,0,0,0}, (const void *)(gm_cdn7nhdpp7m), {4,0,0,0,0,0,0,0}, (const void *)(gm_c0fhj0gi05s), {2,0,0,0,0,0,0,0}, (const void *)(gm_cbata63g83q), {3,0,0,0,0,0,0,0}, (const void *)(gm_c0lqc5l8usq), {6,0,0,0,0,0,0,0}, (const void *)(gm_c1fmjj3efs7), {6,0,0,0,0,0,0,0}, (const void *)(gm_cqb1jv05g6h), {6,0,0,0,0,0,0,0}, (const void *)(gm_ce60a0uriev), {4,0,0,0,0,0,0,0}, (const void *)(gm_cg7qavecf9k), {3,0,0,0,0,0,0,0}, (const void *)(gm_cop8vf1t852), {5,0,0,0,0,0,0,0}, (const void *)(gm_c8umbcba0h7), {5,0,0,0,0,0,0,0}, (const void *)(gm_cubqnpdse2d), {4,0,0,0,0,0,0,0}, (const void *)(gm_coj5ig90obd), {5,0,0,0,0,0,0,0}, (const void *)(gm_c68kng0dmc9), {4,0,0,0,0,0,0,0}}};
const gm_ctngbflld19_t gm_ctngbflld19[1] __attribute__((aligned(8))) = {{(const void *)(gm_cdvqet46qb2), {60,8,0,0,0,0,0,0}}};
const gm_k03nns2cpek_t gm_k03nns2cpek[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh6h8rdicu443), {22,0,0,0,0,0,0,0,176,0,0,0,33,0,0,0}, (const void *)(gm_s3qkaiilgfm84), {7,0,0,0,0,0,0,0}}};
const gm_k0el6r3nr2t_t gm_k0el6r3nr2t[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,22,4,0,0,19,0,0,0}, (const void *)(gm_slh8704bfprt7), {6,0,0,0,0,0,0,0}}};
const gm_k0gap5800iv_t gm_k0gap5800iv[1] __attribute__((aligned(8))) = {{(const void *)(gm_sokiqvrhumq2m), {25,0,0,0,0,0,0,0,127,0,0,0,14,0,0,0}, (const void *)(gm_slacfld1shfsa), {7,0,0,0,0,0,0,0}}};
const gm_k4fr9jbjtuo_t gm_k4fr9jbjtuo[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,81,0,0,0,70,0,0,0}, (const void *)(gm_stucn95m8hs6h), {8,0,0,0,0,0,0,0}}};
const gm_k52gq7tjre0_t gm_k52gq7tjre0[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6c128h826nsg), {24,0,0,0,0,0,0,0,173,0,0,0,13,0,0,0}, (const void *)(gm_s7a42e93eb2m6), {14,0,0,0,0,0,0,0}}};
const gm_k9pqmu23ajk_t gm_k9pqmu23ajk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,68,0,0,0,11,0,0,0}, (const void *)(gm_stucn95m8hs6h), {8,0,0,0,0,0,0,0}}};
const gm_ka4u36tp38m_t gm_ka4u36tp38m[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7svim2n95chf), {24,0,0,0,0,0,0,0,45,0,0,0,16,0,0,0}, (const void *)(gm_s92bsau1tocac), {11,0,0,0,0,0,0,0}}};
const gm_kb94e40l0br_t gm_kb94e40l0br[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2odv5tht4lj8), {19,0,0,0,0,0,0,0,17,0,0,0,12,0,0,0}, (const void *)(gm_ss8c96h4bt3ai), {7,0,0,0,0,0,0,0}}};
const gm_kb98qp21fd1_t gm_kb98qp21fd1[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,64,1,0,0,14,0,0,0}, (const void *)(gm_sp9jtqh284d6q), {9,0,0,0,0,0,0,0}}};
const gm_kbd34hlnp6v_t gm_kbd34hlnp6v[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,186,1,0,0,14,0,0,0}, (const void *)(gm_sfh7t0gvf9bnt), {4,0,0,0,0,0,0,0}}};
const gm_kbt28eca0gu_t gm_kbt28eca0gu[1] __attribute__((aligned(8))) = {{(const void *)(gm_s86hrpo8kpcjh), {23,0,0,0,0,0,0,0,86,0,0,0,13,0,0,0}, (const void *)(gm_s5h56l0rhp6cl), {5,0,0,0,0,0,0,0}}};
const gm_kc790slprb6_t gm_kc790slprb6[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,129,1,0,0,15,0,0,0}, (const void *)(gm_sne2u6re4bssn), {12,0,0,0,0,0,0,0}}};
const gm_kdb6puvjcsq_t gm_kdb6puvjcsq[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2lvi3hi0vkjl), {29,0,0,0,0,0,0,0,118,2,0,0,36,0,0,0}, (const void *)(gm_soddt1qk53ki9), {7,0,0,0,0,0,0,0}}};
const gm_kdghfv9giu8_t gm_kdghfv9giu8[1] __attribute__((aligned(8))) = {{(const void *)(gm_snhb827gevj6u), {25,0,0,0,0,0,0,0,64,0,0,0,34,0,0,0}, (const void *)(gm_sqci13ris3rb0), {15,0,0,0,0,0,0,0}}};
const gm_kds0k8jgluo_t gm_kds0k8jgluo[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7hosdc1dcud), {24,0,0,0,0,0,0,0,241,1,0,0,17,0,0,0}, (const void *)(gm_sbu703qe4navl), {4,0,0,0,0,0,0,0}}};
const gm_kg2nu7jeg7q_t gm_kg2nu7jeg7q[1] __attribute__((aligned(8))) = {{(const void *)(gm_sljn8aau5qd4v), {22,0,0,0,0,0,0,0,20,0,0,0,133,0,0,0}, (const void *)(gm_s1k6vrpuaktdj), {12,0,0,0,0,0,0,0}}};
const gm_khlqnpgraph_t gm_khlqnpgraph[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,138,0,0,0,34,0,0,0}, (const void *)(gm_sjlktf1otofg9), {9,0,0,0,0,0,0,0}}};
const gm_kjmh68k3rds_t gm_kjmh68k3rds[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6d57grm686e3), {26,0,0,0,0,0,0,0,63,1,0,0,22,0,0,0}, (const void *)(gm_soogmlptfncs1), {11,0,0,0,0,0,0,0}}};
const gm_kl5pit792cd_t gm_kl5pit792cd[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6hq50r4rk7e6), {25,0,0,0,0,0,0,0,115,0,0,0,11,0,0,0}, (const void *)(gm_slsa15rinti36), {11,0,0,0,0,0,0,0}}};
const gm_klppibq7t5f_t gm_klppibq7t5f[1] __attribute__((aligned(8))) = {{(const void *)(gm_sicq0s9qknrke), {24,0,0,0,0,0,0,0,85,0,0,0,27,0,0,0}, (const void *)(gm_sr249jcbafdbm), {7,0,0,0,0,0,0,0}}};
const gm_klr3j69lj9a_t gm_klr3j69lj9a[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,9,1,0,0,32,0,0,0}, (const void *)(gm_s1r58jmps9mcc), {6,0,0,0,0,0,0,0}}};
const gm_kmb044qsq6j_t gm_kmb044qsq6j[1] __attribute__((aligned(8))) = {{(const void *)(gm_skdgk7g9hikg0), {24,0,0,0,0,0,0,0,11,1,0,0,30,0,0,0}, (const void *)(gm_s2buj1uhvd9a3), {11,0,0,0,0,0,0,0}}};
const gm_kms819qdvgs_t gm_kms819qdvgs[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2n2ugogq2cq2), {23,0,0,0,0,0,0,0,20,0,0,0,5,0,0,0}, (const void *)(gm_s9k65bfq9n6l0), {13,0,0,0,0,0,0,0}}};
const gm_kn2b10r2eae_t gm_kn2b10r2eae[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkpbu0t25nrh), {27,0,0,0,0,0,0,0,180,0,0,0,13,0,0,0}, (const void *)(gm_s8tcfoh4csv95), {20,0,0,0,0,0,0,0}}};
const gm_kq12qnsi1vi_t gm_kq12qnsi1vi[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbolq9au959ov), {23,0,0,0,0,0,0,0,200,1,0,0,13,0,0,0}, (const void *)(gm_sflhdmiiuubcb), {8,0,0,0,0,0,0,0}}};
const gm_krj1v53ibu6_t gm_krj1v53ibu6[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,21,4,0,0,16,0,0,0}, (const void *)(gm_ssi8did36lp9o), {11,0,0,0,0,0,0,0}}};
const gm_ktide6mq64e_t gm_ktide6mq64e[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,60,1,0,0,83,0,0,0}, (const void *)(gm_srnn7fn5ngpbk), {16,0,0,0,0,0,0,0}}};
const gm_ktnrulhe6rp_t gm_ktnrulhe6rp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgs96ai7rj93j), {16,0,0,0,0,0,0,0,178,1,0,0,11,0,0,0}, (const void *)(gm_ss3cao14a6jed), {12,0,0,0,0,0,0,0}}};
const gm_kui3majutd0_t gm_kui3majutd0[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,220,0,0,0,42,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_kunlj60oree_t gm_kunlj60oree[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,177,1,0,0,17,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_kuts1el21d9_t gm_kuts1el21d9[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,36,1,0,0,15,0,0,0}, (const void *)(gm_sp9jtqh284d6q), {9,0,0,0,0,0,0,0}}};
const gm_kv2p70uk2vo_t gm_kv2p70uk2vo[1] __attribute__((aligned(8))) = {{(const void *)(gm_st8vis9r8b4d9), {30,0,0,0,0,0,0,0,235,0,0,0,10,0,0,0}, (const void *)(gm_schgt5qiipu2t), {6,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl07e4gjk0ub6d_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0epjr4745p10_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl16elqfq3d1nr_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl1f1njss89nj4_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1nqa0en23gvp_s[] = {NULL};
const gm_spec *const gm_tpl1o2hk14gjjj0_s[] = {NULL};
const gm_spec *const gm_tpl2sqtkpkf81in_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2uf0gbqi8flv_s[] = {NULL, NULL};
const gm_spec *const gm_tpl3vthgbavjas4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl461nvut9qmgp_s[] = {NULL};
const gm_spec *const gm_tpl4cbbis3gd1k3_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4g1h0tr3apfi_s[] = {NULL};
const gm_spec *const gm_tpl4l75up1u8gpg_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4nfbp2ikscbk_s[] = {NULL};
const gm_spec *const gm_tpl4npct6bth1c7_s[] = {&(gm_spec){32, 0, 0, 0, 1, 2, 4u, -1}};
const gm_spec *const gm_tpl4slc3so8u8pa_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl586jbfqm7ens_s[] = {NULL};
const gm_spec *const gm_tpl5a7qf3e2brk4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5cbugllfe764_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5d3ksa1ntdkn_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5ib07ttm8l1f_s[] = {NULL};
const gm_spec *const gm_tpl5idbni8n88m7_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5m2t8us2v800_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5pglutm4vnbh_s[] = {NULL};
const gm_spec *const gm_tpl5uko75p49g56_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5vbp9fc0mpc1_s[] = {NULL};
const gm_spec *const gm_tpl6gp425a13qgr_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6nq0lpkkblpc_s[] = {NULL};
const gm_spec *const gm_tpl6tarij4067fr_s[] = {NULL, NULL};
const gm_spec *const gm_tpl74dmth5ruhtv_s[] = {NULL};
const gm_spec *const gm_tpl75d11no80fsi_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7apsnqatih57_s[] = {NULL};
const gm_spec *const gm_tpl7f353bgqsspm_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7g7g3h6bn28m_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7r51aeh92b80_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl8ssnfo686ogd_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl941gb7vu8kgv_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9kt3nn7p3a92_s[] = {NULL};
const gm_spec *const gm_tpl9qchhbq9qlbm_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9sh9d989om94_s[] = {NULL};
const gm_spec *const gm_tpla8nvlakostko_s[] = {NULL};
const gm_spec *const gm_tpla8ot4g3krbve_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplalgvrfo85soq_s[] = {NULL};
const gm_spec *const gm_tplap4dl087fd4l_s[] = {NULL};
const gm_spec *const gm_tplbg97dugo9otc_s[] = {NULL};
const gm_spec *const gm_tplbnt69qpq91i8_s[] = {NULL};
const gm_spec *const gm_tplbo073da84pkc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplc1emmpcosf7b_s[] = {NULL, NULL};
const gm_spec *const gm_tplc2ekf83ggtj3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplca6pmroagoou_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplcic56vj3l629_s[] = {NULL};
const gm_spec *const gm_tpld4u3te7g9c5v_s[] = {NULL};
const gm_spec *const gm_tpldn8tr7ddtik6_s[] = {NULL, NULL};
const gm_spec *const gm_tpldqjt9kdk4ntt_s[] = {NULL};
const gm_spec *const gm_tple4r0jrrru5m7_s[] = {NULL};
const gm_spec *const gm_tple4r1aumd134l_s[] = {NULL};
const gm_spec *const gm_tple59d4hgjgp3n_s[] = {NULL, NULL};
const gm_spec *const gm_tple9s39ddnk222_s[] = {NULL, NULL};
const gm_spec *const gm_tple9tgceob8qlf_s[] = {NULL};
const gm_spec *const gm_tpleg5aqdp4emfg_s[] = {NULL, NULL};
const gm_spec *const gm_tplehc5f52ftol1_s[] = {NULL, NULL};
const gm_spec *const gm_tplengfdkso35ua_s[] = {NULL, NULL};
const gm_spec *const gm_tplfb2ai3ogr30d_s[] = {NULL};
const gm_spec *const gm_tplfo19v5itil8t_s[] = {NULL, NULL};
const gm_spec *const gm_tplfsstr25ojml5_s[] = {NULL};
const gm_spec *const gm_tplft4ksaprlqfg_s[] = {NULL};
const gm_spec *const gm_tplfv85d3oogq60_s[] = {NULL};
const gm_spec *const gm_tplg0rms0t7302m_s[] = {NULL};
const gm_spec *const gm_tplg500ggupdf4i_s[] = {NULL};
const gm_spec *const gm_tpli3v24a6u14sa_s[] = {NULL};
const gm_spec *const gm_tpli7f4oqov8ksb_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplibfhnj0illo7_s[] = {NULL, NULL};
const gm_spec *const gm_tplic8gc0qdtld4_s[] = {NULL};
const gm_spec *const gm_tplio7v2odie8p1_s[] = {NULL, NULL};
const gm_spec *const gm_tplivckk5jvcluc_s[] = {NULL};
const gm_spec *const gm_tplj2nt5hsf4u73_s[] = {NULL};
const gm_spec *const gm_tplj6imuu9dopvn_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplj7a4hf9tva3v_s[] = {NULL};
const gm_spec *const gm_tplj972sj9sp61d_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplkg3pomogcrsa_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplkodpfg3ik1kh_s[] = {NULL};
const gm_spec *const gm_tplkqb8bq1vg3ka_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplksrq9kcn68vt_s[] = {NULL};
const gm_spec *const gm_tpll7e7l256ra8m_s[] = {NULL};
const gm_spec *const gm_tplld08lp5kl07i_s[] = {NULL};
const gm_spec *const gm_tplld9eu0oenqb7_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpllddo4nlukosd_s[] = {NULL};
const gm_spec *const gm_tplliui9i6kojq8_s[] = {NULL, NULL};
const gm_spec *const gm_tpllnpq25q3a5a4_s[] = {NULL, NULL};
const gm_spec *const gm_tpllo1j5d36u8hp_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpllovel7a2ips1_s[] = {NULL, NULL};
const gm_spec *const gm_tpllsaus03ne167_s[] = {NULL};
const gm_spec *const gm_tplm8s7gnb70j1j_s[] = {NULL};
const gm_spec *const gm_tplm9hj31tk9ip4_s[] = {NULL};
const gm_spec *const gm_tplmghq7vvcvnvi_s[] = {NULL};
const gm_spec *const gm_tplmkb4jrr2jqel_s[] = {NULL};
const gm_spec *const gm_tplng1u8s5kl5ir_s[] = {NULL};
const gm_spec *const gm_tplng9oodjda6bg_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplo4cs7gli8ts2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplo5614u5649ka_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplo867268s51oj_s[] = {NULL};
const gm_spec *const gm_tploj0vopi0n43l_s[] = {NULL};
const gm_spec *const gm_tploj5r79v5kirr_s[] = {NULL};
const gm_spec *const gm_tplp7gdl2lerimh_s[] = {NULL};
const gm_spec *const gm_tplpa4i214gb17v_s[] = {NULL};
const gm_spec *const gm_tplptgaia3s19c9_s[] = {NULL};
const gm_spec *const gm_tplpv6nab1nov2l_s[] = {NULL};
const gm_spec *const gm_tplq22c8v3q90vp_s[] = {NULL};
const gm_spec *const gm_tplqm5shuhajt4a_s[] = {NULL};
const gm_spec *const gm_tplqn6e8rqmlvpo_s[] = {NULL, NULL};
const gm_spec *const gm_tplqpg9790rv4ki_s[] = {NULL};
const gm_spec *const gm_tplqrfpl6ht82bm_s[] = {NULL};
const gm_spec *const gm_tplr2tuff1mvdst_s[] = {NULL};
const gm_spec *const gm_tplr7pcqj5621b9_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplrd5hip684e7e_s[] = {NULL};
const gm_spec *const gm_tplrof4shrhlnf8_s[] = {NULL};
const gm_spec *const gm_tplrqgv2l0evbdg_s[] = {NULL, NULL};
const gm_spec *const gm_tpls5kpq7mskrde_s[] = {NULL};
const gm_spec *const gm_tpls7s61lfbg9l6_s[] = {NULL};
const gm_spec *const gm_tplsa4s74k8e6ci_s[] = {NULL};
const gm_spec *const gm_tplsb0p88vlp4a0_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplsiiifs0eedvi_s[] = {NULL, NULL};
const gm_spec *const gm_tplso4fjesdi372_s[] = {NULL};
const gm_spec *const gm_tplsogg2sp0m9p9_s[] = {NULL, NULL};
const gm_spec *const gm_tplu65cpe6nhlbb_s[] = {NULL};
const gm_spec *const gm_tplufdr5r98ll05_s[] = {NULL, NULL};
const gm_spec *const gm_tplvbcfr0k6nmhv_s[] = {NULL, NULL};
const gm_spec *const gm_tplvqa6aqf5q6ij_s[] = {NULL};
const gm_tmpl gm_tpl0l1eib2605up = {1u, gm_tpl0l1eib2605up_p, gm_tpl0l1eib2605up_i, gm_tpl0l1eib2605up_s};
const gm_tmpl gm_tpl0pva6pvhuq6i = {3u, gm_tpl0pva6pvhuq6i_p, gm_tpl0pva6pvhuq6i_i, gm_tpl0pva6pvhuq6i_s};
const gm_tmpl gm_tpl0scna75sco5f = {2u, gm_tpl0scna75sco5f_p, gm_tpl0scna75sco5f_i, gm_tpl0scna75sco5f_s};
const gm_tmpl gm_tpl1dleoebfmvhp = {2u, gm_tpl1dleoebfmvhp_p, gm_tpl1dleoebfmvhp_i, gm_tpl1dleoebfmvhp_s};
const gm_tmpl gm_tpl1g1lh0kp24oa = {2u, gm_tpl1g1lh0kp24oa_p, gm_tpl1g1lh0kp24oa_i, gm_tpl1g1lh0kp24oa_s};
const gm_tmpl gm_tpl1trglbf33oss = {1u, gm_tpl1trglbf33oss_p, gm_tpl1trglbf33oss_i, gm_tpl1trglbf33oss_s};
const gm_tmpl gm_tpl24fci6dm83eo = {3u, gm_tpl24fci6dm83eo_p, gm_tpl24fci6dm83eo_i, gm_tpl24fci6dm83eo_s};
const gm_tmpl gm_tpl25kthbf516e6 = {2u, gm_tpl25kthbf516e6_p, gm_tpl25kthbf516e6_i, gm_tpl25kthbf516e6_s};
const gm_tmpl gm_tpl32o7ct8vibbi = {1u, gm_tpl32o7ct8vibbi_p, gm_tpl32o7ct8vibbi_i, gm_tpl32o7ct8vibbi_s};
const gm_tmpl gm_tpl33jf6q62dk07 = {1u, gm_tpl33jf6q62dk07_p, gm_tpl33jf6q62dk07_i, gm_tpl33jf6q62dk07_s};
const gm_tmpl gm_tpl344kemfor61g = {1u, gm_tpl344kemfor61g_p, gm_tpl344kemfor61g_i, gm_tpl344kemfor61g_s};
const gm_tmpl gm_tpl34tavcs9635o = {2u, gm_tpl34tavcs9635o_p, gm_tpl34tavcs9635o_i, gm_tpl34tavcs9635o_s};
const gm_tmpl gm_tpl3n4tjpl0d8tk = {1u, gm_tpl3n4tjpl0d8tk_p, gm_tpl3n4tjpl0d8tk_i, gm_tpl3n4tjpl0d8tk_s};
const gm_tmpl gm_tpl3qt6ss8l9cgf = {1u, gm_tpl3qt6ss8l9cgf_p, gm_tpl3qt6ss8l9cgf_i, gm_tpl3qt6ss8l9cgf_s};
const gm_tmpl gm_tpl3ttr7njhqa54 = {1u, gm_tpl3ttr7njhqa54_p, gm_tpl3ttr7njhqa54_i, gm_tpl3ttr7njhqa54_s};
const gm_tmpl gm_tpl44b660pgg1c8 = {2u, gm_tpl44b660pgg1c8_p, gm_tpl44b660pgg1c8_i, gm_tpl44b660pgg1c8_s};
const gm_tmpl gm_tpl4mli0f9rjihf = {4u, gm_tpl4mli0f9rjihf_p, gm_tpl4mli0f9rjihf_i, gm_tpl4mli0f9rjihf_s};
const gm_tmpl gm_tpl4phv0vr9as7f = {2u, gm_tpl4phv0vr9as7f_p, gm_tpl4phv0vr9as7f_i, gm_tpl4phv0vr9as7f_s};
const gm_tmpl gm_tpl4qnmv5o1ceod = {1u, gm_tpl4qnmv5o1ceod_p, gm_tpl4qnmv5o1ceod_i, gm_tpl4qnmv5o1ceod_s};
const gm_tmpl gm_tpl5677p7i476ao = {3u, gm_tpl5677p7i476ao_p, gm_tpl5677p7i476ao_i, gm_tpl5677p7i476ao_s};
const gm_tmpl gm_tpl5kgb1tfsut02 = {1u, gm_tpl5kgb1tfsut02_p, gm_tpl5kgb1tfsut02_i, gm_tpl5kgb1tfsut02_s};
const gm_tmpl gm_tpl5q4rr3nd9637 = {1u, gm_tpl5q4rr3nd9637_p, gm_tpl5q4rr3nd9637_i, gm_tpl5q4rr3nd9637_s};
const gm_tmpl gm_tpl5r25bpo8hobt = {2u, gm_tpl5r25bpo8hobt_p, gm_tpl5r25bpo8hobt_i, gm_tpl5r25bpo8hobt_s};
const gm_tmpl gm_tpl5s6q12qjusi2 = {5u, gm_tpl5s6q12qjusi2_p, gm_tpl5s6q12qjusi2_i, gm_tpl5s6q12qjusi2_s};
const gm_tmpl gm_tpl63iuq3je4sbr = {1u, gm_tpl63iuq3je4sbr_p, gm_tpl63iuq3je4sbr_i, gm_tpl63iuq3je4sbr_s};
const gm_tmpl gm_tpl63q0okjspir3 = {4u, gm_tpl63q0okjspir3_p, gm_tpl63q0okjspir3_i, gm_tpl63q0okjspir3_s};
const gm_tmpl gm_tpl65tpfh2uj3bg = {1u, gm_tpl65tpfh2uj3bg_p, gm_tpl65tpfh2uj3bg_i, gm_tpl65tpfh2uj3bg_s};
const gm_tmpl gm_tpl6a59mrfvoo09 = {1u, gm_tpl6a59mrfvoo09_p, gm_tpl6a59mrfvoo09_i, gm_tpl6a59mrfvoo09_s};
const gm_tmpl gm_tpl6jvp14b95poe = {2u, gm_tpl6jvp14b95poe_p, gm_tpl6jvp14b95poe_i, gm_tpl6jvp14b95poe_s};
const gm_tmpl gm_tpl6vpun0o009om = {5u, gm_tpl6vpun0o009om_p, gm_tpl6vpun0o009om_i, gm_tpl6vpun0o009om_s};
const gm_tmpl gm_tpl76mlv2nmth18 = {2u, gm_tpl76mlv2nmth18_p, gm_tpl76mlv2nmth18_i, gm_tpl76mlv2nmth18_s};
const gm_tmpl gm_tpl7cdu91hhs7rd = {1u, gm_tpl7cdu91hhs7rd_p, gm_tpl7cdu91hhs7rd_i, gm_tpl7cdu91hhs7rd_s};
const gm_tmpl gm_tpl7f353bgqsspm = {2u, gm_tpl7f353bgqsspm_p, gm_tpl7f353bgqsspm_i, gm_tpl7f353bgqsspm_s};
const gm_tmpl gm_tpl7r51aeh92b80 = {3u, gm_tpl7r51aeh92b80_p, gm_tpl7r51aeh92b80_i, gm_tpl7r51aeh92b80_s};
const gm_tmpl gm_tpl7t589bv3t4us = {1u, gm_tpl7t589bv3t4us_p, gm_tpl7t589bv3t4us_i, gm_tpl7t589bv3t4us_s};
const gm_tmpl gm_tpl8geisveh2vug = {10u, gm_tpl8geisveh2vug_p, gm_tpl8geisveh2vug_i, gm_tpl8geisveh2vug_s};
const gm_tmpl gm_tpl941gb7vu8kgv = {2u, gm_tpl941gb7vu8kgv_p, gm_tpl941gb7vu8kgv_i, gm_tpl941gb7vu8kgv_s};
const gm_tmpl gm_tpl96b8aktnf8jh = {5u, gm_tpl96b8aktnf8jh_p, gm_tpl96b8aktnf8jh_i, gm_tpl96b8aktnf8jh_s};
const gm_tmpl gm_tpl9cnobsjbh0r2 = {1u, gm_tpl9cnobsjbh0r2_p, gm_tpl9cnobsjbh0r2_i, gm_tpl9cnobsjbh0r2_s};
const gm_tmpl gm_tplacjkb64s2e83 = {3u, gm_tplacjkb64s2e83_p, gm_tplacjkb64s2e83_i, gm_tplacjkb64s2e83_s};
const gm_tmpl gm_tplaka4u9f9dfvk = {1u, gm_tplaka4u9f9dfvk_p, gm_tplaka4u9f9dfvk_i, gm_tplaka4u9f9dfvk_s};
const gm_tmpl gm_tplakqm038i3loo = {2u, gm_tplakqm038i3loo_p, gm_tplakqm038i3loo_i, gm_tplakqm038i3loo_s};
const gm_tmpl gm_tplar04pgor24ut = {1u, gm_tplar04pgor24ut_p, gm_tplar04pgor24ut_i, gm_tplar04pgor24ut_s};
const gm_tmpl gm_tplb899rpghqa93 = {2u, gm_tplb899rpghqa93_p, gm_tplb899rpghqa93_i, gm_tplb899rpghqa93_s};
const gm_tmpl gm_tplbckos3fl05qe = {2u, gm_tplbckos3fl05qe_p, gm_tplbckos3fl05qe_i, gm_tplbckos3fl05qe_s};
const gm_tmpl gm_tplbulo51k20om4 = {8u, gm_tplbulo51k20om4_p, gm_tplbulo51k20om4_i, gm_tplbulo51k20om4_s};
const gm_tmpl gm_tplc5prn5jeukj6 = {2u, gm_tplc5prn5jeukj6_p, gm_tplc5prn5jeukj6_i, gm_tplc5prn5jeukj6_s};
const gm_tmpl gm_tplch6j1o92ejeu = {4u, gm_tplch6j1o92ejeu_p, gm_tplch6j1o92ejeu_i, gm_tplch6j1o92ejeu_s};
const gm_tmpl gm_tplck20jih4okbk = {10u, gm_tplck20jih4okbk_p, gm_tplck20jih4okbk_i, gm_tplck20jih4okbk_s};
const gm_tmpl gm_tpld9ts015fint3 = {1u, gm_tpld9ts015fint3_p, gm_tpld9ts015fint3_i, gm_tpld9ts015fint3_s};
const gm_tmpl gm_tpldrcjvgmk3ig3 = {1u, gm_tpldrcjvgmk3ig3_p, gm_tpldrcjvgmk3ig3_i, gm_tpldrcjvgmk3ig3_s};
const gm_tmpl gm_tpldvhfe50cnb69 = {4u, gm_tpldvhfe50cnb69_p, gm_tpldvhfe50cnb69_i, gm_tpldvhfe50cnb69_s};
const gm_tmpl gm_tplei8v65ors6jc = {2u, gm_tplei8v65ors6jc_p, gm_tplei8v65ors6jc_i, gm_tplei8v65ors6jc_s};
const gm_tmpl gm_tplei9v853i04sp = {2u, gm_tplei9v853i04sp_p, gm_tplei9v853i04sp_i, gm_tplei9v853i04sp_s};
const gm_tmpl gm_tpleok4l3joh2vo = {2u, gm_tpleok4l3joh2vo_p, gm_tpleok4l3joh2vo_i, gm_tpleok4l3joh2vo_s};
const gm_tmpl gm_tplepdvp8ofjal7 = {1u, gm_tplepdvp8ofjal7_p, gm_tplepdvp8ofjal7_i, gm_tplepdvp8ofjal7_s};
const gm_tmpl gm_tplf3c2iulsht2e = {1u, gm_tplf3c2iulsht2e_p, gm_tplf3c2iulsht2e_i, gm_tplf3c2iulsht2e_s};
const gm_tmpl gm_tplfb2ai3ogr30d = {1u, gm_tplfb2ai3ogr30d_p, gm_tplfb2ai3ogr30d_i, gm_tplfb2ai3ogr30d_s};
const gm_tmpl gm_tplfft5kohcphn8 = {2u, gm_tplfft5kohcphn8_p, gm_tplfft5kohcphn8_i, gm_tplfft5kohcphn8_s};
const gm_tmpl gm_tplfjobpnodgc6e = {6u, gm_tplfjobpnodgc6e_p, gm_tplfjobpnodgc6e_i, gm_tplfjobpnodgc6e_s};
const gm_tmpl gm_tplg3ifbt1a32e1 = {3u, gm_tplg3ifbt1a32e1_p, gm_tplg3ifbt1a32e1_i, gm_tplg3ifbt1a32e1_s};
const gm_tmpl gm_tplghi16hba81gr = {1u, gm_tplghi16hba81gr_p, gm_tplghi16hba81gr_i, gm_tplghi16hba81gr_s};
const gm_tmpl gm_tplgp15dehsbtkk = {1u, gm_tplgp15dehsbtkk_p, gm_tplgp15dehsbtkk_i, gm_tplgp15dehsbtkk_s};
const gm_tmpl gm_tplh0qrll9idrlf = {3u, gm_tplh0qrll9idrlf_p, gm_tplh0qrll9idrlf_i, gm_tplh0qrll9idrlf_s};
const gm_tmpl gm_tplh1blptpemhkl = {1u, gm_tplh1blptpemhkl_p, gm_tplh1blptpemhkl_i, gm_tplh1blptpemhkl_s};
const gm_tmpl gm_tplh77qt2i1svjd = {9u, gm_tplh77qt2i1svjd_p, gm_tplh77qt2i1svjd_i, gm_tplh77qt2i1svjd_s};
const gm_tmpl gm_tplhcdgfv6kmmph = {2u, gm_tplhcdgfv6kmmph_p, gm_tplhcdgfv6kmmph_i, gm_tplhcdgfv6kmmph_s};
const gm_tmpl gm_tplhde3h0j19bik = {3u, gm_tplhde3h0j19bik_p, gm_tplhde3h0j19bik_i, gm_tplhde3h0j19bik_s};
const gm_tmpl gm_tplhen8m8tu01kk = {2u, gm_tplhen8m8tu01kk_p, gm_tplhen8m8tu01kk_i, gm_tplhen8m8tu01kk_s};
const gm_tmpl gm_tplhkamq6lfutut = {1u, gm_tplhkamq6lfutut_p, gm_tplhkamq6lfutut_i, gm_tplhkamq6lfutut_s};
const gm_tmpl gm_tplhnpn03800fme = {2u, gm_tplhnpn03800fme_p, gm_tplhnpn03800fme_i, gm_tplhnpn03800fme_s};
const gm_tmpl gm_tplhrko1gs9n6tk = {1u, gm_tplhrko1gs9n6tk_p, gm_tplhrko1gs9n6tk_i, gm_tplhrko1gs9n6tk_s};
const gm_tmpl gm_tpli7ohq5o5sj5n = {2u, gm_tpli7ohq5o5sj5n_p, gm_tpli7ohq5o5sj5n_i, gm_tpli7ohq5o5sj5n_s};
const gm_tmpl gm_tpli8i2223b0cge = {4u, gm_tpli8i2223b0cge_p, gm_tpli8i2223b0cge_i, gm_tpli8i2223b0cge_s};
const gm_tmpl gm_tpli9uflldtkfq3 = {2u, gm_tpli9uflldtkfq3_p, gm_tpli9uflldtkfq3_i, gm_tpli9uflldtkfq3_s};
const gm_tmpl gm_tpligtpf80arr7h = {3u, gm_tpligtpf80arr7h_p, gm_tpligtpf80arr7h_i, gm_tpligtpf80arr7h_s};
const gm_tmpl gm_tplijibrlknrr0j = {1u, gm_tplijibrlknrr0j_p, gm_tplijibrlknrr0j_i, gm_tplijibrlknrr0j_s};
const gm_tmpl gm_tpliu52igp1lbt6 = {4u, gm_tpliu52igp1lbt6_p, gm_tpliu52igp1lbt6_i, gm_tpliu52igp1lbt6_s};
const gm_tmpl gm_tplivip1s1762gt = {1u, gm_tplivip1s1762gt_p, gm_tplivip1s1762gt_i, gm_tplivip1s1762gt_s};
const gm_tmpl gm_tplk25d3iiaamil = {3u, gm_tplk25d3iiaamil_p, gm_tplk25d3iiaamil_i, gm_tplk25d3iiaamil_s};
const gm_tmpl gm_tplkj8cf8psv8p6 = {3u, gm_tplkj8cf8psv8p6_p, gm_tplkj8cf8psv8p6_i, gm_tplkj8cf8psv8p6_s};
const gm_tmpl gm_tplkp06s34ois53 = {2u, gm_tplkp06s34ois53_p, gm_tplkp06s34ois53_i, gm_tplkp06s34ois53_s};
const gm_tmpl gm_tplkun0h8smcrq9 = {1u, gm_tplkun0h8smcrq9_p, gm_tplkun0h8smcrq9_i, gm_tplkun0h8smcrq9_s};
const gm_tmpl gm_tpll1ot8bjie65s = {1u, gm_tpll1ot8bjie65s_p, gm_tpll1ot8bjie65s_i, gm_tpll1ot8bjie65s_s};
const gm_tmpl gm_tpllak8uc09ui7v = {2u, gm_tpllak8uc09ui7v_p, gm_tpllak8uc09ui7v_i, gm_tpllak8uc09ui7v_s};
const gm_tmpl gm_tpllcp48j1qim70 = {1u, gm_tpllcp48j1qim70_p, gm_tpllcp48j1qim70_i, gm_tpllcp48j1qim70_s};
const gm_tmpl gm_tpllp752obmvr55 = {1u, gm_tpllp752obmvr55_p, gm_tpllp752obmvr55_i, gm_tpllp752obmvr55_s};
const gm_tmpl gm_tplls1lesito750 = {1u, gm_tplls1lesito750_p, gm_tplls1lesito750_i, gm_tplls1lesito750_s};
const gm_tmpl gm_tplm3qlt5n96af0 = {3u, gm_tplm3qlt5n96af0_p, gm_tplm3qlt5n96af0_i, gm_tplm3qlt5n96af0_s};
const gm_tmpl gm_tplmh3jfplam66u = {2u, gm_tplmh3jfplam66u_p, gm_tplmh3jfplam66u_i, gm_tplmh3jfplam66u_s};
const gm_tmpl gm_tplmiqlr2bu75gm = {1u, gm_tplmiqlr2bu75gm_p, gm_tplmiqlr2bu75gm_i, gm_tplmiqlr2bu75gm_s};
const gm_tmpl gm_tpln2i759e19cgt = {1u, gm_tpln2i759e19cgt_p, gm_tpln2i759e19cgt_i, gm_tpln2i759e19cgt_s};
const gm_tmpl gm_tpln4i290aeoim9 = {2u, gm_tpln4i290aeoim9_p, gm_tpln4i290aeoim9_i, gm_tpln4i290aeoim9_s};
const gm_tmpl gm_tplnevoink17fov = {2u, gm_tplnevoink17fov_p, gm_tplnevoink17fov_i, gm_tplnevoink17fov_s};
const gm_tmpl gm_tplnodn319tb55r = {1u, gm_tplnodn319tb55r_p, gm_tplnodn319tb55r_i, gm_tplnodn319tb55r_s};
const gm_tmpl gm_tplo8vr0jo68llo = {1u, gm_tplo8vr0jo68llo_p, gm_tplo8vr0jo68llo_i, gm_tplo8vr0jo68llo_s};
const gm_tmpl gm_tplob6co4svk3k5 = {2u, gm_tplob6co4svk3k5_p, gm_tplob6co4svk3k5_i, gm_tplob6co4svk3k5_s};
const gm_tmpl gm_tplodl7i2apj0bs = {1u, gm_tplodl7i2apj0bs_p, gm_tplodl7i2apj0bs_i, gm_tplodl7i2apj0bs_s};
const gm_tmpl gm_tploqolhbpuoj57 = {5u, gm_tploqolhbpuoj57_p, gm_tploqolhbpuoj57_i, gm_tploqolhbpuoj57_s};
const gm_tmpl gm_tplotas2madniqp = {1u, gm_tplotas2madniqp_p, gm_tplotas2madniqp_i, gm_tplotas2madniqp_s};
const gm_tmpl gm_tplptu6sgqf50o0 = {1u, gm_tplptu6sgqf50o0_p, gm_tplptu6sgqf50o0_i, gm_tplptu6sgqf50o0_s};
const gm_tmpl gm_tplqbbmojia0cmf = {0u, gm_tplqbbmojia0cmf_p, NULL, NULL};
const gm_tmpl gm_tplqbglsd979t5c = {2u, gm_tplqbglsd979t5c_p, gm_tplqbglsd979t5c_i, gm_tplqbglsd979t5c_s};
const gm_tmpl gm_tplqfgvjo31nom3 = {3u, gm_tplqfgvjo31nom3_p, gm_tplqfgvjo31nom3_i, gm_tplqfgvjo31nom3_s};
const gm_tmpl gm_tplr9mrmvfj4528 = {1u, gm_tplr9mrmvfj4528_p, gm_tplr9mrmvfj4528_i, gm_tplr9mrmvfj4528_s};
const gm_tmpl gm_tplrqgv2l0evbdg = {2u, gm_tplrqgv2l0evbdg_p, gm_tplrqgv2l0evbdg_i, gm_tplrqgv2l0evbdg_s};
const gm_tmpl gm_tplrsj391bsgr1p = {1u, gm_tplrsj391bsgr1p_p, gm_tplrsj391bsgr1p_i, gm_tplrsj391bsgr1p_s};
const gm_tmpl gm_tplscq8dbtjfamh = {1u, gm_tplscq8dbtjfamh_p, gm_tplscq8dbtjfamh_i, gm_tplscq8dbtjfamh_s};
const gm_tmpl gm_tplsjtf9pg2ergu = {1u, gm_tplsjtf9pg2ergu_p, gm_tplsjtf9pg2ergu_i, gm_tplsjtf9pg2ergu_s};
const gm_tmpl gm_tplsk8in0nloalf = {5u, gm_tplsk8in0nloalf_p, gm_tplsk8in0nloalf_i, gm_tplsk8in0nloalf_s};
const gm_tmpl gm_tplsl1s2bnhtmnn = {2u, gm_tplsl1s2bnhtmnn_p, gm_tplsl1s2bnhtmnn_i, gm_tplsl1s2bnhtmnn_s};
const gm_tmpl gm_tplso01g2paq6o6 = {2u, gm_tplso01g2paq6o6_p, gm_tplso01g2paq6o6_i, gm_tplso01g2paq6o6_s};
const gm_tmpl gm_tpltdoamgi2k9f9 = {2u, gm_tpltdoamgi2k9f9_p, gm_tpltdoamgi2k9f9_i, gm_tpltdoamgi2k9f9_s};
const gm_tmpl gm_tpltrvmjk8jhmh7 = {1u, gm_tpltrvmjk8jhmh7_p, gm_tpltrvmjk8jhmh7_i, gm_tpltrvmjk8jhmh7_s};
const gm_tmpl gm_tpludqpd0ngjfu6 = {2u, gm_tpludqpd0ngjfu6_p, gm_tpludqpd0ngjfu6_i, gm_tpludqpd0ngjfu6_s};
const gm_tmpl gm_tplui5jhtbi10vv = {3u, gm_tplui5jhtbi10vv_p, gm_tplui5jhtbi10vv_i, gm_tplui5jhtbi10vv_s};
const gm_tmpl gm_tplulq1qidn3nog = {3u, gm_tplulq1qidn3nog_p, gm_tplulq1qidn3nog_i, gm_tplulq1qidn3nog_s};
const gm_tmpl gm_tplum1i7fq87rvg = {3u, gm_tplum1i7fq87rvg_p, gm_tplum1i7fq87rvg_i, gm_tplum1i7fq87rvg_s};
const gm_tmpl gm_tpluvp47iqcj4uv = {1u, gm_tpluvp47iqcj4uv_p, gm_tpluvp47iqcj4uv_i, gm_tpluvp47iqcj4uv_s};
const gm_tmpl_piece gm_tpl0dd4lq7ke94q_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl1bno78mc58dl_p[] = {{gm_sqdqshat9srld, 36}, {gm_ssb6m4k22290v, 16}};
const gm_tmpl_piece gm_tpl1jdo63itgjkn_p[] = {{gm_sjqk113ohikfd, 49}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl1lvejpvpq0qh_p[] = {{gm_s1vmtsmtbio1j, 14}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1m8i6hjdkujp_p[] = {{gm_shduoffa5u7ug, 3}, {gm_sv88crr1q89vj, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1ut7q7afn48u_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sfrdbcc53tuv9, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2bm4b6itkmm6_p[] = {{gm_sn5f6h6alcm9q, 11}, {gm_sbtnbgj3h592u, 18}};
const gm_tmpl_piece gm_tpl2n21e2pibb33_p[] = {{gm_scl6o9c83k1ou, 22}, {gm_si242242iachm, 9}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tpl328oas8hh4jg_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s48o8olsbqnph, 11}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl3dghmndqn708_p[] = {{gm_sopjc7gjg0pgu, 31}, {gm_s1hbm05s14qo4, 29}};
const gm_tmpl_piece gm_tpl3lqpj3d2egtb_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_stuutd7nfq21h, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3v2bn2jpabsf_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s16bsnuu7i04s, 2}};
const gm_tmpl_piece gm_tpl444untmuvpno_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sc6rpd4ht7619, 3}};
const gm_tmpl_piece gm_tpl4476c5bksft1_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4o9g8c43tino_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sslm2oq18gln3, 5}, {gm_sfkrpkv21b1rq, 3}, {gm_ssnku2e1q7u3k, 12}, {gm_s3ss0hcg1h7js, 6}};
const gm_tmpl_piece gm_tpl4t11fkqh738f_p[] = {{gm_sqfsba89a30n8, 25}, {gm_sm6j3q0d4n2jp, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl59lqltdr0h0r_p[] = {{gm_s3jflb7gdk32k, 31}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5ldtdub2029b_p[] = {{gm_shr2dul5unlgn, 15}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_s4e3q3n6msi6m, 5}};
const gm_tmpl_piece gm_tpl5prdhjdrg194_p[] = {{gm_su6oav9vpqcnu, 16}, {gm_scq4j3j3c00j6, 40}, {gm_sj1gcl0qo4i9p, 6}};
const gm_tmpl_piece gm_tpl5qm9nkkj1gjg_p[] = {{gm_st28rv7m1lueb, 8}, {gm_sq9lne9r5j3u2, 7}, {gm_s8l5u1ln9m2k0, 57}};
const gm_tmpl_piece gm_tpl60na9lt7qpkj_p[] = {{gm_sp0bci8i8o3nt, 2}, {gm_sek0ue1rtvb2r, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl63djfct0mcad_p[] = {{gm_sfi2ha42r1nr2, 1}, {gm_shlds5pd69pfn, 15}};
const gm_tmpl_piece gm_tpl6getk9kgh5bo_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sueq72i41nnke, 32}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl6lglgm4h86cm_p[] = {{gm_smooaouqmm8dj, 1}, {gm_snaa0qqkutias, 5}, {gm_s3p0rbs9hc3lg, 1}, {gm_sh1bhfq1aiqkg, 5}};
const gm_tmpl_piece gm_tpl70tkged35ahl_p[] = {{gm_sbmtphtelgust, 28}, {gm_so8oee2j1e9l0, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl75h0vbo3vani_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_simmbi8o1lo4k, 45}};
const gm_tmpl_piece gm_tpl7eeir95ujdvn_p[] = {{gm_s9e7jg1nv469k, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7kgo5i3aumd2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sk754mj3p1el6, 1}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tpl7kmb2inm0gau_p[] = {{gm_s2gnpj7k4l22n, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7qfg883s3b97_p[] = {{gm_s8tq0rdmthkth, 15}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl81uel28fst2a_p[] = {{gm_s2d2ar24n4if2, 5}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl83cs07slead4_p[] = {{gm_sjgjjqhek1h0r, 16}, {gm_stomoc12qhmk1, 13}, {gm_snkldl7hr4htt, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl84co505h34ud_p[] = {{gm_su8bu9ae1ds2f, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl86pqqgq5ch0o_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srlklqc70q6ju, 2}};
const gm_tmpl_piece gm_tpl87nh31l9js4u_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sgie3las787c9, 30}};
const gm_tmpl_piece gm_tpl88ij4e6nvk4u_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_se8ggmq7h9bin, 34}};
const gm_tmpl_piece gm_tpl8bar0du85qu4_p[] = {{gm_sq9org4qoda29, 11}, {gm_sg5gdnrith2i6, 2}, {gm_s3tacjdl2ciei, 12}, {gm_snkldl7hr4htt, 3}, {gm_sn1seggk13bop, 3}};
const gm_tmpl_piece gm_tpl8d08a3q8htau_p[] = {{gm_s50pmptf3idds, 1}, {gm_s5f8d96lgq0sb, 16}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl8f1efhudc5d4_p[] = {{gm_som0q53jqvjh3, 4}, {gm_ssv1lstjje7r5, 6}};
const gm_tmpl_piece gm_tpl8lt5kipnmd64_p[] = {{gm_smooaouqmm8dj, 1}, {gm_siddm9qkt382a, 14}, {gm_snkldl7hr4htt, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl8vbes2v6184u_p[] = {{gm_skocj074p3r97, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl91bl78hu4igt_p[] = {{gm_s16dlpkbbl1iu, 9}, {gm_sao4mumvadoct, 3}, {gm_s1k0n7mooc9hc, 11}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl955dep3t38r6_p[] = {{gm_se5tulnsn3o9s, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9qc0voknsp7g_p[] = {{gm_s2u0i5o1ej1mg, 9}, {gm_ss9sitl8h5uvg, 17}};
const gm_tmpl_piece gm_tpla0a5a633lqve_p[] = {{gm_s0of5gcf1i7ic, 28}, {gm_sth0p0t3b0nta, 23}};
const gm_tmpl_piece gm_tpla93ou7df923g_p[] = {{gm_sj8b32e846r90, 10}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplak7vr9q0b05e_p[] = {{gm_si7hg8a0jmhu5, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplakqm038i3loo_p[] = {{gm_s0553bqciki4r, 16}, {gm_sk754mj3p1el6, 1}, {gm_s4efr72f9s8j4, 28}};
const gm_tmpl_piece gm_tplalgvrfo85soq_p[] = {{gm_sdckdu8fe6iog, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplanhmvcr622qo_p[] = {{gm_s9rk6ipadg2pq, 110}, {gm_st518h9bgt9n7, 21}};
const gm_tmpl_piece gm_tplaq7jlj8i0s87_p[] = {{gm_s0ffe093dar6e, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplb4rog3tmrj9n_p[] = {{gm_s2kg96lb0hss7, 27}, {gm_so7pbnda42pgd, 8}, {gm_sg398rgmck67b, 3}};
const gm_tmpl_piece gm_tplb9surs05k5po_p[] = {{gm_ssfg877iegnma, 3}, {gm_sqdfr4k3vea5p, 3}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplbbb2359ajcoh_p[] = {{gm_sqhumdq977996, 18}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplbds86ojmcoik_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sbh3nm117l7ra, 34}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplbjh9dr2llnkb_p[] = {{gm_som0q53jqvjh3, 4}, {gm_selmorb0539e5, 4}, {gm_slb3ondne09t1, 27}};
const gm_tmpl_piece gm_tplbo9m7g1k1pso_p[] = {{gm_scl6o9c83k1ou, 22}, {gm_s32oh2ue3o8m5, 7}, {gm_su2nh9k6p349e, 6}};
const gm_tmpl_piece gm_tplbog2sc0rf3ot_p[] = {{gm_shl0ucmfrvk77, 53}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplc47d0vivqs48_p[] = {{gm_slqgr0k308e4c, 29}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplca6pmroagoou_p[] = {{gm_ss496b65r9omj, 5}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplck4jpb6nd99p_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s9lvs84vghure, 11}};
const gm_tmpl_piece gm_tplcl8es85s6qrs_p[] = {{gm_s99scb3gc7vkm, 28}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplcoet0p57pg4s_p[] = {{gm_sdv6tt97thssp, 21}, {gm_s9sev457i3j7n, 4}, {gm_s2u7k18iev3v2, 3}, {gm_s9u1dek1h1q8t, 4}, {gm_sqdvt3ooptrnc, 4}, {gm_sfm739ta4hkl2, 5}};
const gm_tmpl_piece gm_tplcpt7hf5iscqd_p[] = {{gm_suctpm7bivu2g, 47}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplcte0qqjaa0q0_p[] = {{gm_s677r76pa1oks, 6}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplctjp7jb08m5t_p[] = {{gm_sb8c0irhu65ra, 139}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tpld0t14m1fld0p_p[] = {{gm_sm55k23067j17, 15}, {gm_s24s9g8r9gc0v, 6}, {gm_s89gtqa9dnss0, 34}, {gm_sa39uag0oed9a, 15}};
const gm_tmpl_piece gm_tpld1ficc6ikf1e_p[] = {{gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}};
const gm_tmpl_piece gm_tpldhlg8liga08k_p[] = {{gm_smooaouqmm8dj, 1}, {gm_stoicv7ns2elf, 13}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_sg0bllfnuem4g, 6}};
const gm_tmpl_piece gm_tple031upaoq7p6_p[] = {{gm_ssvjkbkppltqv, 9}, {gm_ss2mr550eav86, 13}, {gm_s4lqerquprpco, 19}, {gm_sr04t1tcf6jsd, 5}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tple4tgekhme8ch_p[] = {{gm_spm59q6pp4dtc, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple7i0r0sg6sjs_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sbu9dvh1hebne, 25}};
const gm_tmpl_piece gm_tplebqthjijvqt0_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplegk945imac1h_p[] = {{gm_s4gda3ab1m4m9, 53}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplehdlhcjrkpdu_p[] = {{gm_ssdhcleah4ujj, 15}, {gm_s7pbrplgjr4cq, 10}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpleie0q8nvjqch_p[] = {{gm_sfc624hllrs4g, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplekqf1nlvckrn_p[] = {{gm_skgi9mukd7uaa, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplenfl394nrin3_p[] = {{gm_s3tacjdl2ciei, 12}, {gm_snkldl7hr4htt, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpleoabj1u2rb54_p[] = {{gm_sjlci8b0qvbpc, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpleonu21sc9fi7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sv2qh30031o3v, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplepdvp8ofjal7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sahim4484f9l7, 2}};
const gm_tmpl_piece gm_tplf13m40qk0qd0_p[] = {{gm_s8nqtbn86t1qf, 15}, {gm_s2uam2aooc619, 3}};
const gm_tmpl_piece gm_tplfqk35ejq39la_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s7d1d0uk71q3u, 18}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfqr816g9de0k_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplggcatbkggmn2_p[] = {{gm_ss7iv2kssvf80, 6}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplgp3qh1m090bm_p[] = {{gm_s20qcu4sv6mcn, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhkamq6lfutut_p[] = {{gm_sgfogrdt8f9ab, 9}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplhkjcpttbsqt0_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpli6589k90khul_p[] = {{gm_sebojpbfjfgaf, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplin004j5gtkru_p[] = {{gm_s3phpt25k93cc, 38}, {gm_stqlepc346jgk, 84}};
const gm_tmpl_piece gm_tplio7v2odie8p1_p[] = {{gm_so9fi6r28770a, 2}, {gm_s52ul4dg63jhe, 10}, {gm_segv6dkv6t4tr, 6}};
const gm_tmpl_piece gm_tplj4gqj9p0fguq_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s33h2lce46bnm, 8}, {gm_s8qpjmalo4drt, 12}};
const gm_tmpl_piece gm_tplj78420ela1cg_p[] = {{gm_sdjfsrjr2b2ke, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljgv7fkm5ld25_p[] = {{gm_sktf16uersaon, 8}, {gm_s3p0rbs9hc3lg, 1}, {gm_s48vlq6lddb8m, 28}, {gm_s4e3q3n6msi6m, 5}};
const gm_tmpl_piece gm_tpljq1be78i0ptp_p[] = {{gm_s5irlrsnb30cc, 23}, {gm_su2ima1nbr01d, 51}};
const gm_tmpl_piece gm_tpljv32on6ui3vn_p[] = {{gm_spp2faaelnnt0, 7}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpljveu49ijrgsk_p[] = {{gm_s2jtuqdm8l0rd, 5}, {gm_s7ekc2mcasshc, 9}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplk13976gpibvh_p[] = {{gm_sqi8fcv4bi7s6, 9}, {gm_s8de5r2vp8807, 19}};
const gm_tmpl_piece gm_tplk7hjamhd5jcl_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sojts6dcvra33, 34}, {gm_s1emqv9srjhhk, 37}, {gm_slmlefe4cpf5e, 14}};
const gm_tmpl_piece gm_tplk83cf3bpuiqb_p[] = {{gm_svutc5hf6cgiv, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkik9smkp1eb6_p[] = {{gm_sr5mkle2k9poq, 27}, {gm_srrm1sevfig2o, 2}};
const gm_tmpl_piece gm_tplkjc5mpc5i80h_p[] = {{gm_sm922ui8k0oca, 8}, {gm_sq8839lqmgrd7, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplld9ec28u7qtd_p[] = {{gm_stuafrcojsc0h, 248}, {gm_sri6fceeqvrql, 18}, {gm_spn4jhv77b56t, 22}, {gm_s54fgk81cum2e, 17}, {gm_si7pm1nlmobd4, 18}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpllir4kiseuk2b_p[] = {{gm_s5bj9cslts4df, 33}, {gm_s6mimndcv0cge, 3}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllsre3itruefn_p[] = {{gm_s988kcbq5r7tp, 13}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplm3f7baid20me_p[] = {{gm_s5glpb7fbtk4c, 26}, {gm_siopg3b55pic9, 11}, {gm_s959ni36b80a4, 3}};
const gm_tmpl_piece gm_tplm6qp3tlbq28j_p[] = {{gm_s76hg0po5usup, 8}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplmaqqdmni75bf_p[] = {{gm_s5pra70i8o734, 13}, {gm_s08dcqdp58r5f, 2}, {gm_scte4ush0iqha, 6}};
const gm_tmpl_piece gm_tplmekan10d5buf_p[] = {{gm_smnfu5n5pum1l, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmh3jfplam66u_p[] = {{gm_spti3fu1uo0uf, 16}, {gm_sk754mj3p1el6, 1}, {gm_sspmmsm16lqb6, 28}};
const gm_tmpl_piece gm_tplmjku4vg3eupf_p[] = {{gm_svq6hhfarqhmv, 9}, {gm_sgukm1evmrjal, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplmjmservvuqtp_p[] = {{gm_svjl1hr0jvvbv, 8}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpln4t9g9do4qg7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s9j0jokaa6cqi, 112}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tplncqge1lihp58_p[] = {{gm_s6n54ifc6n4r8, 12}, {gm_sea3fo99uorj3, 14}, {gm_s71idfs8d1gmo, 11}};
const gm_tmpl_piece gm_tplnevoink17fov_p[] = {{gm_sghk06svnbp7m, 39}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplng1u8s5kl5ir_p[] = {{gm_sdjk9c005ec9t, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnm0o65j76qg0_p[] = {{gm_s3tacjdl2ciei, 12}, {gm_sr4qbrk6tlgaa, 0}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplo4mr4l55q97r_p[] = {{gm_s4l676io35g5u, 11}, {gm_sql1qe620spbq, 22}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplogq0vb9du4ii_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sd276t5aajuq8, 2}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tploh2305pu3svo_p[] = {{gm_ssici0eo813ko, 16}, {gm_s15gg5sblr4kl, 3}};
const gm_tmpl_piece gm_tploj0vopi0n43l_p[] = {{gm_sikspprj7od7l, 42}, {gm_s2lhokjucfplm, 9}};
const gm_tmpl_piece gm_tplomrgvu31uqof_p[] = {{gm_sse16dr2qj0im, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplos649kqnf7fi_p[] = {{gm_sj8jqb9ocvhbk, 17}, {gm_s08dcqdp58r5f, 2}, {gm_scte4ush0iqha, 6}};
const gm_tmpl_piece gm_tploui9f30uh460_p[] = {{gm_ss52pcn7gi1ca, 24}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplp4f8nloo6fdo_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sfk3r5va3vobm, 4}};
const gm_tmpl_piece gm_tplpa2ap60lqeo8_p[] = {{gm_s9d8lr4ogalse, 22}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpa4i214gb17v_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_st3ja0nqi37bv, 1}};
const gm_tmpl_piece gm_tplpqhejpqnulcm_p[] = {{gm_s4j1eg5g5a64h, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpsmnsqmt7n3e_p[] = {{gm_sj21lfdl9q0t4, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplptk7v9d6qojh_p[] = {{gm_sqtabum90d47u, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpvfl1p0n8is8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sjkj5g78lejrj, 3}, {gm_s26crtotu14pn, 2}};
const gm_tmpl_piece gm_tplq74l4dgr0l9g_p[] = {{gm_spmhbt07q6beu, 8}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplr7712ujh33fl_p[] = {{gm_seglpsc899j08, 10}, {gm_s5gn6cmh4thug, 37}, {gm_sj1gcl0qo4i9p, 6}};
const gm_tmpl_piece gm_tplr8vkqgn7raqo_p[] = {{gm_su06jr9k1rhdo, 14}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplre5cfbnr7ltv_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sqr1rjjq3dpuh, 16}, {gm_s73vt0nuu7890, 27}};
const gm_tmpl_piece gm_tplrodjuj3fgmsa_p[] = {{gm_sh43rpq1oqm5d, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls2ou5a11vcn7_p[] = {{gm_s4ujp5fsfjtut, 7}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls4bcac20qnq6_p[] = {{gm_s8vjpeo1vp60m, 15}, {gm_sn0kh110541oo, 22}};
const gm_tmpl_piece gm_tplsg1jhb9vp948_p[] = {{gm_sgjp5nurn7jdm, 7}, {gm_slf1jt4j4vgli, 8}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplsm5f7cplsvdp_p[] = {{gm_s6g1vvoofsgo5, 20}, {gm_s2lp50v0ld3h3, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt0qsjg06adbb_p[] = {{gm_sf46mekb18qm8, 13}, {gm_sjfpr08jc3ep1, 22}, {gm_s72hk5u5ngq4i, 10}};
const gm_tmpl_piece gm_tplt6nq68u4co32_p[] = {{gm_si430gujtnl9u, 10}, {gm_sq7ijigadotf8, 16}, {gm_s0m0qaokk51g0, 3}, {gm_sjoj5mss14s83, 5}};
const gm_tmpl_piece gm_tplt7ak7qgojf4s_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_scdriceva0ei2, 10}};
const gm_tmpl_piece gm_tpltdoamgi2k9f9_p[] = {{gm_st28rv7m1lueb, 8}, {gm_sq9lne9r5j3u2, 7}, {gm_smpmtloh1fun3, 35}};
const gm_tmpl_piece gm_tplteu0ijrjjsvv_p[] = {{gm_sh0huebkcvk29, 19}, {gm_scstobchrdgiu, 66}};
const gm_tmpl_piece gm_tpltntsi389cfqq_p[] = {{gm_s59324ebn9ll6, 42}, {gm_shiueud3hvtif, 48}, {gm_s4qt17ehf3kel, 15}};
const gm_tmpl_piece gm_tpltur94fmrrcmk_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_slgmqgkioa4u6, 2}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplu76evoc63de2_p[] = {{gm_s0jhhkkbgc6ks, 17}, {gm_s7p349cm5h5jf, 19}, {gm_sj1gcl0qo4i9p, 6}};
const gm_tmpl_piece gm_tplu9uohqqitldd_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s22tv9c5r20tl, 3}, {gm_sjltai3b82h79, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpluhfd3hvppdji_p[] = {{gm_s03c24qg7i06q, 12}, {gm_sqdfr4k3vea5p, 3}, {gm_s4l3p0f0c6mmc, 43}};
const gm_tmpl_piece gm_tpluoji9akrnj9c_p[] = {{gm_siamquc19uikr, 1}, {gm_sb35te3dpkhv1, 12}, {gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplut4ib9ov72oe_p[] = {{gm_s6g1iihs2bped, 45}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpluvp47iqcj4uv_p[] = {{gm_s014h3o6j2aj2, 20}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplv0flrfdqimb1_p[] = {{gm_s8lkplgn6m7u9, 7}, {gm_s20tdu9mtc6fi, 7}};
const gm_tmpl_piece gm_tplvcccam8nulr1_p[] = {{gm_sg5o5gf2u71g7, 8}, {gm_sg5gdnrith2i6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvj2lddfm3egc_p[] = {{gm_ssrs43uiql4p0, 6}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvonunpuh0kn8_p[] = {{gm_sihdt3ld7f53j, 15}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvqfop4uu1u5q_p[] = {{gm_st28rv7m1lueb, 8}, {gm_sq9lne9r5j3u2, 7}, {gm_sig89vu0mvqtm, 18}};
const gm_tmpl_piece gm_tplvrmulr6rg858_p[] = {{gm_s5vakuk6ui4kj, 8}, {gm_so514oj5nbhcu, 1}};
const gm_variant gm_tyo89coao8kc_v[] = {{"None", 0, NULL}, {"U8", 1, NULL}, {"S8", 2, NULL}, {"U16", 3, NULL}, {"S16", 4, NULL}, {"U32", 5, NULL}, {"S32", 6, NULL}, {"I64", 7, NULL}, {"F32", 8, NULL}, {"F64", 9, NULL}, {"V128", 10, NULL}};
const uint32_t gm_tpl0dd4lq7ke94q_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl0e2i60vm7gtr_i[] = {0u};
const uint32_t gm_tpl0f11vet24cfp_i[] = {0u};
const uint32_t gm_tpl16gsv91msflc_i[] = {0u};
const uint32_t gm_tpl1f1njss89nj4_i[] = {0u, 1u};
const uint32_t gm_tpl2cgrvj4ke42d_i[] = {0u, 1u};
const uint32_t gm_tpl3dghmndqn708_i[] = {0u};
const uint32_t gm_tpl3dk57j0u1551_i[] = {0u};
const uint32_t gm_tpl3kt8q9c3ih5v_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl4lt7abhi3ej4_i[] = {0u};
const uint32_t gm_tpl4nfbp2ikscbk_i[] = {0u};
const uint32_t gm_tpl4q85bhnvebi6_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl5k9cbtln6m3f_i[] = {0u, 1u};
const uint32_t gm_tpl5lj49m6u83tb_i[] = {0u, 1u};
const uint32_t gm_tpl5opkscth21e3_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5pb2b05oa5sq_i[] = {0u};
const uint32_t gm_tpl5vfcnh2qs08h_i[] = {0u};
const uint32_t gm_tpl61lhai9t1j0r_i[] = {0u};
const uint32_t gm_tpl6ptbf3l6su1b_i[] = {0u};
const uint32_t gm_tpl6qj65gvm8vp3_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl6sma3t7grktc_i[] = {0u};
const uint32_t gm_tpl6ue06erksjt1_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl79dl5q8ggblg_i[] = {0u};
const uint32_t gm_tpl7da8g7lhjmr1_i[] = {0u};
const uint32_t gm_tpl7m3t7r6fqpf7_i[] = {0u};
const uint32_t gm_tpl7r51aeh92b80_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl7sqjangpsngf_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl810t9tkid6i2_i[] = {0u};
const uint32_t gm_tpl81nh98hgo1rk_i[] = {0u};
const uint32_t gm_tpl8qio6t1f01je_i[] = {0u};
const uint32_t gm_tpl8vbes2v6184u_i[] = {0u};
const uint32_t gm_tpl91b7sjgnmine_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl9e7ektlc1vje_i[] = {0u, 1u};
const uint32_t gm_tpl9ladvghiqr2c_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl9va1ubk8bean_i[] = {0u, 1u};
const uint32_t gm_tpla5rqmr49dnnk_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpla6rojfclgc54_i[] = {0u};
const uint32_t gm_tplb2ihdc8dbskd_i[] = {0u, 1u};
const uint32_t gm_tplbds9vab28sq8_i[] = {0u, 1u};
const uint32_t gm_tplc8kkdoja48ii_i[] = {0u, 1u, 2u};
const uint32_t gm_tplc9e3pb6cfpe5_i[] = {0u, 1u};
const uint32_t gm_tplcd6nl7u265qf_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplck4jpb6nd99p_i[] = {0u};
const uint32_t gm_tplcktokqd7n6fo_i[] = {0u};
const uint32_t gm_tplcn6c0fsph4j2_i[] = {0u};
const uint32_t gm_tplcqfaq9vjn7hh_i[] = {0u, 1u};
const uint32_t gm_tplctjp7jb08m5t_i[] = {0u};
const uint32_t gm_tpld1hhk0kef14l_i[] = {0u};
const uint32_t gm_tpld7d7u7to2a7u_i[] = {0u};
const uint32_t gm_tpld7ebjjnpmsr0_i[] = {0u};
const uint32_t gm_tpldt4nur6h705h_i[] = {0u, 1u};
const uint32_t gm_tple4r1aumd134l_i[] = {0u};
const uint32_t gm_tple7ipevcaonst_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tple9s39ddnk222_i[] = {0u, 1u};
const uint32_t gm_tple9tgceob8qlf_i[] = {0u};
const uint32_t gm_tplenn999tbc1l8_i[] = {0u, 1u, 2u};
const uint32_t gm_tpleoabj1u2rb54_i[] = {0u};
const uint32_t gm_tplevafblg3gmq9_i[] = {0u, 1u, 2u};
const uint32_t gm_tplf27d39e1vcer_i[] = {0u, 1u};
const uint32_t gm_tplfm527r729efa_i[] = {0u};
const uint32_t gm_tplfoosl93e8k5t_i[] = {0u};
const uint32_t gm_tplftchh41b473r_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplge7tbn4tc243_i[] = {0u};
const uint32_t gm_tplgism5t1v67p6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplgjeridtvkml4_i[] = {0u};
const uint32_t gm_tplgl79fs8kklen_i[] = {0u};
const uint32_t gm_tplgldsm5csp2ge_i[] = {0u};
const uint32_t gm_tplgt8u7d5aku5b_i[] = {0u, 1u};
const uint32_t gm_tplh5ff53j0j0d2_i[] = {0u};
const uint32_t gm_tplhiqpct20jd67_i[] = {0u};
const uint32_t gm_tpligbj3kvvunpr_i[] = {0u};
const uint32_t gm_tplims1qainr636_i[] = {0u};
const uint32_t gm_tplip1v4sd2477s_i[] = {0u};
const uint32_t gm_tplj6cku46nvkj5_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpljkecvj49gp71_i[] = {0u, 1u};
const uint32_t gm_tpljv32on6ui3vn_i[] = {0u, 1u, 2u};
const uint32_t gm_tpljveu49ijrgsk_i[] = {0u, 1u, 2u};
const uint32_t gm_tplk27ieg1b14ol_i[] = {0u, 1u, 2u};
const uint32_t gm_tplk6g6bjh5rkat_i[] = {0u};
const uint32_t gm_tplknfbq49i74sp_i[] = {0u, 1u};
const uint32_t gm_tplkucr7969socr_i[] = {0u};
const uint32_t gm_tplld9eu0oenqb7_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpllg6ik7v6st8g_i[] = {0u};
const uint32_t gm_tplm3qlt5n96af0_i[] = {0u, 1u, 2u};
const uint32_t gm_tplme3pul5hs3bf_i[] = {0u};
const uint32_t gm_tplmo458jpb0n1e_i[] = {0u, 1u, 2u};
const uint32_t gm_tplmoo8v17lb0ql_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplmt4a97qd5cta_i[] = {0u, 1u};
const uint32_t gm_tpln4t06vgusdj4_i[] = {0u, 1u, 2u};
const uint32_t gm_tplna8gfl3ukgs3_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnm352386bmep_i[] = {0u, 1u};
const uint32_t gm_tplnnlu3i25296k_i[] = {0u};
const uint32_t gm_tplo12j44trajdm_i[] = {0u};
const uint32_t gm_tplob6co4svk3k5_i[] = {0u, 1u};
const uint32_t gm_tploblcdf1g38ca_i[] = {0u};
const uint32_t gm_tplogq0vb9du4ii_i[] = {0u, 1u};
const uint32_t gm_tploj5r79v5kirr_i[] = {0u};
const uint32_t gm_tploqolhbpuoj57_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplp7faum694g3u_i[] = {0u, 1u};
const uint32_t gm_tplpa4i214gb17v_i[] = {0u};
const uint32_t gm_tplpilpt4lu4sgv_i[] = {0u, 1u};
const uint32_t gm_tplpjsmktfrt57b_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplpqhejpqnulcm_i[] = {0u};
const uint32_t gm_tplprl3f63vi5u6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplq22c8v3q90vp_i[] = {0u};
const uint32_t gm_tplq2990pmh4vlq_i[] = {0u, 1u, 2u};
const uint32_t gm_tplqbbl1qig0e0s_i[] = {0u, 1u};
const uint32_t gm_tplqc1ev2l2fda9_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplqhu7t9iljb1t_i[] = {0u, 1u};
const uint32_t gm_tplql7vfevun5ae_i[] = {0u};
const uint32_t gm_tplqm5shuhajt4a_i[] = {0u};
const uint32_t gm_tplr3ni3ai315ji_i[] = {0u};
const uint32_t gm_tplr7pcqj5621b9_i[] = {0u, 1u, 2u};
const uint32_t gm_tplrkvt0j8tqlqg_i[] = {0u};
const uint32_t gm_tplrumqd89erlgq_i[] = {0u, 1u};
const uint32_t gm_tpls4d1lh9jd2u8_i[] = {0u};
const uint32_t gm_tplsh3mbm625h0g_i[] = {0u, 1u};
const uint32_t gm_tplt7ak7qgojf4s_i[] = {0u};
const uint32_t gm_tpltnai7di796d8_i[] = {0u, 1u};
const uint32_t gm_tplu76evoc63de2_i[] = {0u, 1u};
const uint32_t gm_tplu7k4jvnnpqko_i[] = {0u};
const uint32_t gm_tplu9j09sf50vch_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpludqpd0ngjfu6_i[] = {0u, 1u};
const uint32_t gm_tpluh0hed6nj59d_i[] = {0u, 1u, 2u};
const uint32_t gm_tplukjghf5ng2te_i[] = {0u, 1u};
const uint32_t gm_tplv28pi7i8vk84_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplv3tv8ufguj7s_i[] = {0u, 1u};
const uint32_t gm_tplvk1pmcp9tr4p_i[] = {0u};
const uint32_t gm_tplvkvnlb2orh55_i[] = {0u, 1u, 2u};
const uint32_t gm_tplvm7e7lfhcheu_i[] = {0u, 1u};
const uint32_t gm_tplvma8di86n64c_i[] = {0u, 1u};
const uint8_t gm_c0cvg403c0s[6] __attribute__((aligned(1))) = {105,105,105,105,105,58};
const uint8_t gm_c16k3bd560r[7] __attribute__((aligned(1))) = {115,101,99,111,110,100,115};
const uint8_t gm_c1rlmsn234s[7] __attribute__((aligned(1))) = {105,105,108,105,105,105,58};
const uint8_t gm_c214tpqcg1j[24] __attribute__((aligned(1))) = {103,109,95,97,115,121,110,99,105,102,121,95,115,116,97,114,116,95,117,110,119,105,110,100};
const uint8_t gm_c2elhq7l2vf[4] __attribute__((aligned(1))) = {70,105,108,101};
const uint8_t gm_c2jik3onaam[7] __attribute__((aligned(1))) = {105,105,105,105,105,58,105};
const uint8_t gm_c3pju9q9lgj[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,105,120};
const uint8_t gm_c4elqijafqs[6] __attribute__((aligned(1))) = {7,6,2,1,8,9};
const uint8_t gm_c4p7ihe8hno[12] __attribute__((aligned(1))) = {84,121,112,101,32,97,108,105,97,115,101,115};
const uint8_t gm_c4snvpbutlj[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c4tkno4ihu4[3] __attribute__((aligned(1))) = {108,101,110};
const uint8_t gm_c532i2qj49b[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,98,101,103,105,110};
const uint8_t gm_c55v2d26o12[7] __attribute__((aligned(1))) = {102,111,114,101,105,103,110};
const uint8_t gm_c59h4efnuab[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,121,115,95,101,110,100};
const uint8_t gm_c5gkjm6q9lt[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,97,99,107,95,112,117,115,104};
const uint8_t gm_c5hfgidm9np[1] __attribute__((aligned(1))) = {110};
const uint8_t gm_c5j2c66qu9e[11] __attribute__((aligned(1))) = {103,109,95,102,110,95,117,110,116,97,103};
const uint8_t gm_c5vlmlnthab[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,108,108,111,99,95,97,117,120};
const uint8_t gm_c608elhkbje[16] __attribute__((aligned(4))) = {255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255};
const uint8_t gm_c62vr6k5kdo[11] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,101,110,100};
const uint8_t gm_c653lc0efgo[3] __attribute__((aligned(1))) = {102,111,114};
const uint8_t gm_c6glt8b6rqa[5] __attribute__((aligned(1))) = {108,108,108,58,100};
const uint8_t gm_c6ojdgkpe75[3] __attribute__((aligned(1))) = {69,110,118};
const uint8_t gm_c71kolrbm15[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,108,111,119,95,108,111,97,100,95,112,116,114};
const uint8_t gm_c78e6kk236b[6] __attribute__((aligned(1))) = {109,101,109,115,101,116};
const uint8_t gm_c7vjsvuchav[4] __attribute__((aligned(1))) = {105,105,105,58};
const uint8_t gm_c816s01fg7o[9] __attribute__((aligned(1))) = {103,109,95,114,101,115,117,109,101};
const uint8_t gm_c88ce8ib2d1[14] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,99,108,97,117,115,101};
const uint8_t gm_c8fvd3tv1fs[14] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,115,101,116,95,115,112};
const uint8_t gm_c91b5015n9t[20] __attribute__((aligned(1))) = {45,102,110,111,45,115,116,97,99,107,45,112,114,111,116,101,99,116,111,114};
const uint8_t gm_c99virc36br[15] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,105,110,115,116,97,108,108};
const uint8_t gm_c9gbtic0o97[5] __attribute__((aligned(1))) = {110,101,118,101,114};
const uint8_t gm_c9ipcrgg7b1[4] __attribute__((aligned(1))) = {115,111,114,116};
const uint8_t gm_c9pbb4tt1vv[4] __attribute__((aligned(1))) = {108,105,110,116};
const uint8_t gm_ca20oine29q[15] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,117,110,108,101,110,100};
const uint8_t gm_ca8mmmmm2cq[88] __attribute__((aligned(1))) = {105,110,99,108,117,100,101,32,116,104,101,32,109,111,100,117,108,101,115,32,111,102,32,116,104,101,32,112,97,99,107,97,103,101,32,116,104,97,116,32,110,111,116,104,105,110,103,10,105,109,112,111,114,116,115,32,40,101,118,101,114,121,32,100,105,114,101,99,116,111,114,121,32,119,105,116,104,32,46,103,109,32,102,105,108,101,115,41};
const uint8_t gm_cada944hsg8[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,95,116,104,114,101,97,100,95,107,101,121,101,100};
const uint8_t gm_cadtqbi5abt[4] __attribute__((aligned(1))) = {115,119,97,112};
const uint8_t gm_can6n7m9ha1[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,108,115,95,99,97,112,115,95,108,101,110};
const uint8_t gm_cbpnb80vvaq[20] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,101,120,112,111,114,116,95,102,105,98,101,114,115};
const uint8_t gm_cbtnl6c752m[6] __attribute__((aligned(1))) = {95,95,68,65,84,65};
const uint8_t gm_ccv8r51in2p[3] __attribute__((aligned(1))) = {105,105,58};
const uint8_t gm_cd4f93fbuq6[2] __attribute__((aligned(1))) = {58,105};
const uint8_t gm_cd4r2pn6h58[15] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,114,101,97,108,108,111,99};
const uint8_t gm_cd8jnvl8ujg[10] __attribute__((aligned(1))) = {46,114,100,97,116,97,36,114,101,108};
const uint8_t gm_cde2jmdok3i[1] __attribute__((aligned(4))) = {0};
const uint8_t gm_cdkanebk3cv[11] __attribute__((aligned(1))) = {114,111,116,97,116,101,95,108,101,102,116};
const uint8_t gm_cdmjoiku6kf[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,101,110,100};
const uint8_t gm_cdos8jtiikf[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,115,104,105,102,116};
const uint8_t gm_ced26tlh2d3[12] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,115,105,122,101};
const uint8_t gm_celsg2idnv3[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,101,99,107,95,114};
const uint8_t gm_ceu6v9om2dk[15] __attribute__((aligned(1))) = {97,32,116,97,114,103,101,116,32,116,114,105,112,108,101};
const uint8_t gm_cf5loitcbc7[13] __attribute__((aligned(1))) = {103,97,109,109,97,95,114,101,112,108,46,103,109};
const uint8_t gm_cfv7g68ca5r[8] __attribute__((aligned(1))) = {101,114,114,100,101,102,101,114};
const uint8_t gm_cfvbofvplh1[3] __attribute__((aligned(1))) = {105,105,58};
const uint8_t gm_ch79ufn7ic1[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,98,121,116,101,115};
const uint8_t gm_chk3efrbh24[14] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,101,110,116,114,121};
const uint8_t gm_chkob26flgg[9] __attribute__((aligned(1))) = {99,45,115,111,117,114,99,101,115};
const uint8_t gm_chvvo2jbclb[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,115,95,114,111,111,116};
const uint8_t gm_ci5i3g6ghat[6] __attribute__((aligned(1))) = {105,110,108,105,110,101};
const uint8_t gm_ci5lqgheegc[61] __attribute__((aligned(1))) = {97,32,108,111,99,97,108,32,118,97,114,105,97,98,108,101,32,111,114,32,112,97,116,116,101,114,110,32,98,105,110,100,105,110,103,32,119,104,111,115,101,32,118,97,108,117,101,32,105,115,32,110,101,118,101,114,32,114,101,97,100};
const uint8_t gm_cir6vfjt2vb[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,113,117,105,101,115,99,101};
const uint8_t gm_cj1bcregecg[7] __attribute__((aligned(1))) = {45,45,110,111,116,101,115};
const uint8_t gm_cj54a3hnqep[7] __attribute__((aligned(1))) = {73,109,112,111,114,116,115};
const uint8_t gm_cjanhpmkq8u[13] __attribute__((aligned(1))) = {95,95,116,104,114,101,97,100,95,118,97,114,115};
const uint8_t gm_cjf1ntkldrr[7] __attribute__((aligned(1))) = {108,108,108,105,105,105,58};
const uint8_t gm_ck26cld2a0p[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,112,116,114,95,97,100,100};
const uint8_t gm_ckahn0ehf27[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_ckecold1giu[4] __attribute__((aligned(1))) = {116,101,120,116};
const uint8_t gm_cknark21q5r[14] __attribute__((aligned(1))) = {103,109,95,102,105,110,105,115,104,95,109,97,105,110};
const uint8_t gm_cleofv5o9c3[20] __attribute__((aligned(1))) = {45,102,110,111,45,115,116,114,105,99,116,45,97,108,105,97,115,105,110,103};
const uint8_t gm_clps76qnh98[3] __attribute__((aligned(1))) = {79,117,116};
const uint8_t gm_cmpiulpvhp4[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,119,97,105,116,105,110,103};
const uint8_t gm_cmumimn4u17[6] __attribute__((aligned(1))) = {83,116,114,101,97,109};
const uint8_t gm_cne4qobdkk6[11] __attribute__((aligned(1))) = {103,109,95,117,49,50,56,95,100,101,99};
const uint8_t gm_cnf15t9ql2r[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,101,120,116,95,102,110};
const uint8_t gm_cngqmjkctuq[6] __attribute__((aligned(1))) = {105,108,105,105,58,105};
const uint8_t gm_cnk4ekqee10[7] __attribute__((aligned(1))) = {105,108,108,108,108,108,58};
const uint8_t gm_cnmmbketou1[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,119,111,114,100,115};
const uint8_t gm_co4h71b4ie7[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,101,120,116};
const uint8_t gm_co83nucbck7[19] __attribute__((aligned(1))) = {109,105,115,115,105,110,103,45,105,110,118,97,108,105,100,97,116,101,115};
const uint8_t gm_cojub4vl0oh[5] __attribute__((aligned(1))) = {100,101,100,117,112};
const uint8_t gm_cou7r3820fq[8] __attribute__((aligned(1))) = {103,109,95,99,118,95,117,95};
const uint8_t gm_cp1oa1pobus[15] __attribute__((aligned(1))) = {103,109,95,99,114,99,51,50,95,98,108,111,99,107,115};
const uint8_t gm_cpgu9hj38k0[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,98,97,116,99,104};
const uint8_t gm_cplbs650oco[4] __attribute__((aligned(1))) = {101,110,117,109};
const uint8_t gm_cq3c7vejjje[6] __attribute__((aligned(1))) = {105,105,105,105,58,105};
const uint8_t gm_cq3tl31s253[2] __attribute__((aligned(1))) = {105,115};
const uint8_t gm_cqa2rv7n0qs[11] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,108,111,103};
const uint8_t gm_cqhg57kpvb6[15] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,105,120,95,98,121,116,101,115};
const uint8_t gm_cqlq1ch69k9[7] __attribute__((aligned(1))) = {103,109,95,110,111,100,101};
const uint8_t gm_crgf9erj2li[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,118,97,108,117,101};
const uint8_t gm_crllbldg2oo[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,108,101,97,118,101};
const uint8_t gm_cro0h2panct[24] __attribute__((aligned(8))) = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
const uint8_t gm_cro12otqfgk[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,101,120,112,111,114,116};
const uint8_t gm_cs2vgeefngo[18] __attribute__((aligned(1))) = {103,109,95,97,115,97,110,95,102,114,111,109,95,102,105,98,101,114};
const uint8_t gm_cs67id93q5r[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,101,109,109,111,118,101};
const uint8_t gm_csombk2s3b3[14] __attribute__((aligned(1))) = {103,109,95,115,116,97,99,107,95,108,105,109,105,116};
const uint8_t gm_csov9o3trgf[10] __attribute__((aligned(1))) = {103,109,95,99,104,95,119,105,112,101};
const uint8_t gm_css0is294pa[5] __attribute__((aligned(1))) = {102,105,114,115,116};
const uint8_t gm_css2alumsl1[5] __attribute__((aligned(1))) = {105,108,105,105,58};
const uint8_t gm_cthjhcehb2p[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,117,108,104,105,95,115};
const uint8_t gm_ctqojfo7tnc[13] __attribute__((aligned(1))) = {103,109,95,115,112,97,110,95,117,110,109,97,112};
const uint8_t gm_ctsgq16sumf[3] __attribute__((aligned(1))) = {105,51,50};
const uint8_t gm_cu7epimqni2[3] __attribute__((aligned(1))) = {114,117,110};
const uint8_t gm_cukkfcs8q9h[12] __attribute__((aligned(1))) = {95,95,116,104,114,101,97,100,95,98,115,115};
const uint8_t gm_cv07oj84h51[17] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,104,111,111,107,95,99,97,108,108};
const uint8_t gm_cv2uu36470m[4] __attribute__((aligned(1))) = {119,105,116,104};
const uint8_t gm_cv9tu098eh9[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,112,111,111,108};
const uint8_t gm_cvlofh4n4fn[23] __attribute__((aligned(1))) = {103,109,95,97,115,121,110,99,105,102,121,95,115,116,111,112,95,117,110,119,105,110,100};
const uint8_t gm_s018g1qkt4p93[9] = "tmp_next";
const uint8_t gm_s0bmhg7t703ts[22] = "`--{}` takes no value";
const uint8_t gm_s0dtioet3p4f6[23] = "compiler/parse/expr.gm";
const uint8_t gm_s0eqj4lpigq5t[7] = ")) << ";
const uint8_t gm_s0lh70hs4of8e[22] = "didChangeWatchedFiles";
const uint8_t gm_s0o39b1dtkr0r[26] = "compiler/native/narrow.gm";
const uint8_t gm_s0r9vb1qh90ue[116] = "`: targets have no instruction that divides integer lanes, so the cost would be hidden; divide the lanes one by one";
const uint8_t gm_s0s0al93tca7f[10] = "struct { ";
const uint8_t gm_s0si75ormd2gn[15] = "    if (s) {}\012";
const uint8_t gm_s0tfhmgv1pal7[9] = "location";
const uint8_t gm_s0tjng49g04bk[15] = "checksum = {}\012";
const uint8_t gm_s10h2l469ha76[77] = "`#align` goes directly before a `struct` literal, or on a `#global` (\302\24720.2)";
const uint8_t gm_s11md0m8iil36[10] = "emit_wasm";
const uint8_t gm_s14t17ot1k4lh[24] = "GM_UNSPECIFIED({}, {});";
const uint8_t gm_s17ncdq0e5tgu[62] = "static const uint8_t {}[{}] __attribute__((aligned({}))) = {{";
const uint8_t gm_s18e8dmribdb3[7] = ")0 : (";
const uint8_t gm_s1aecjev6ahg8[5] = "Add(";
const uint8_t gm_s1ak5vhpqj4ju[5] = "u128";
const uint8_t gm_s1d20j48bjjln[12] = "__FreeBSD__";
const uint8_t gm_s1d982oimmu24[7] = "git+{}";
const uint8_t gm_s1dbslfck7laf[3] = "*%";
const uint8_t gm_s1f440st4mnkp[2] = "<";
const uint8_t gm_s1h7mtra40rtr[16] = "{} and {} => {}";
const uint8_t gm_s1hbm05s14qo4[30] = "`, which leaves its directory";
const uint8_t gm_s1hha8fc2kd79[18] = "remove the `else`";
const uint8_t gm_s1ika2tkjqt8k[46] = "both sides of `and` must fail the same way: `";
const uint8_t gm_s1ishc3mvan41[31] = "math vectors have no method `.";
const uint8_t gm_s1j5448m6ruti[10] = "HeapAlloc";
const uint8_t gm_s1jboc8lkvac0[6] = "field";
const uint8_t gm_s1lekaltijhvv[8] = "prog-{}";
const uint8_t gm_s1mvm8h5dem7h[13] = "prefer-arrow";
const uint8_t gm_s1nvbb638rr96[8] = "->arg, ";
const uint8_t gm_s1objv452j1q2[11] = "this slice";
const uint8_t gm_s1okgcsikv9p1[38] = "out of memory in a deferred statement";
const uint8_t gm_s1tqe3mtj6vb1[8] = "struct ";
const uint8_t gm_s1v98b8mab0uo[13] = "free_aligned";
const uint8_t gm_s20ceq2pdpd1i[14] = "parse_foreign";
const uint8_t gm_s26cjdp185rsj[16] = "    if (tg == (";
const uint8_t gm_s27jprdv4pn6e[10] = "passing `";
const uint8_t gm_s2a9t8smkevg0[4] = "Get";
const uint8_t gm_s2dssfe3261t2[2] = "2";
const uint8_t gm_s2ea46cnsj1sj[20] = "exited with status ";
const uint8_t gm_s2g391595qd1n[10] = "ident {}\012";
const uint8_t gm_s2nom8f2fno3v[62] = "union {{ {} a[{}]; {} v __attribute__((vector_size({}))); }};";
const uint8_t gm_s2qk17n09116b[14] = "-bit integer>";
const uint8_t gm_s2r68j08i2lia[5] = "<tr>";
const uint8_t gm_s2romvl7mushg[35] = " __attribute__((vector_size(16)));";
const uint8_t gm_s2sghqjh0qbk9[8] = "<bench>";
const uint8_t gm_s2u7kalhku9i5[152] = "the package contains the symbolic link `{}` -> `{}`, which points outside the package through other links; links must stay inside the package directory";
const uint8_t gm_s2v8uomf8pkfv[13] = " ta = GM_LD(";
const uint8_t gm_s312ibu3ccl18[12] = "{}|{}|{}|{}";
const uint8_t gm_s315r4147rf48[40] = "GM_PTR_ADD({}, {}((uintptr_t){} * {}u))";
const uint8_t gm_s329kcr9363eu[11] = "{}({}, {})";
const uint8_t gm_s3385032lmmqq[24] = "integer overflow in `%`";
const uint8_t gm_s33fm62gcdbhu[11] = "targets a ";
const uint8_t gm_s361hl447ggcv[20] = "compiler/fix/fix.gm";
const uint8_t gm_s38qa2pnnt0lv[25] = "#pragma pop_macro(\"{}\")\012";
const uint8_t gm_s3a1gf31m3ei6[10] = "(uint8_t)";
const uint8_t gm_s3cu59itn73k7[23] = "__attribute__((cold)) ";
const uint8_t gm_s3d0v42kavhv7[19] = "lib/std/str/str.gm";
const uint8_t gm_s3gftv3r0boaq[5] = "loop";
const uint8_t gm_s3mbo1s262isg[14] = "`@stack_size(";
const uint8_t gm_s3md83t7b4thr[10] = "this `in`";
const uint8_t gm_s3nknbqjesra1[19] = "array construction";
const uint8_t gm_s3phpt25k93cc[39] = "generic instantiations nest more than ";
const uint8_t gm_s3pufl09hvbbf[6] = "arm64";
const uint8_t gm_s3qe1mopr7nu4[46] = "    __asm__ volatile ({} : {} : {} : {});\012}}\012";
const uint8_t gm_s3sgbpnnlr6sb[5] = " are";
const uint8_t gm_s4108vvmvu0gn[70] = "`{}` modifies its receiver, which must be a variable, not a temporary";
const uint8_t gm_s44hmpi9drj41[24] = "` takes one pointer: `@";
const uint8_t gm_s49o1oiv7k0po[4] = "Oct";
const uint8_t gm_s4acc6d5101lp[45] = " parameters (the first is the handler value)";
const uint8_t gm_s4be485tkfn41[15] = "nvariants = {}";
const uint8_t gm_s4dqb8b35j0gp[24] = "textDocument/codeAction";
const uint8_t gm_s4j3ecogbjkvn[13] = "textDocument";
const uint8_t gm_s4jrltvkedvou[31] = "((gm_closure){{{}, NULL, {}}})";
const uint8_t gm_s4k5q4ehrakfe[15] = "(void *){}, {}";
const uint8_t gm_s4ld5r1oi34jh[18] = "the import path `";
const uint8_t gm_s4p5imo39raaq[40] = " is read where it is not written before";
const uint8_t gm_s4tgvb7s2dbuj[20] = ": warning: module `";
const uint8_t gm_s4ufkrqv2ag7g[7] = "--fail";
const uint8_t gm_s4uh375udgni3[206] = "GM_NOINLINE {} {{\012{}    {} a;\012    GM_ST(void *, (uint8_t *)&a, (void *)({}));\012    GM_ST(uintptr_t, (uint8_t *)&a + {}, (uintptr_t)({}));\012    {}{}(cx, a, file, line, col);\012{}    return gm_unw.kind != 0;\012}}\012";
const uint8_t gm_s4v09sn49l08n[7] = "_union";
const uint8_t gm_s51b4e3pfnsq3[11] = "gm_nt_main";
const uint8_t gm_s52jn4s18md6n[16] = " != 0) memmove(";
const uint8_t gm_s549ovfagm2jd[78] = "this value points into {} and is returned, but {} ends with the call (\302\24715.6)";
const uint8_t gm_s57gb1er2jfuk[127] = "this pattern does not match every `{}`, so its binding needs `else` to leave the sequence: `.V(x) = e else return \342\200\246` (\302\2474.5)";
const uint8_t gm_s57nltf5qe9ik[35] = "    gm_safe_frame_cap fc_m, fc_f;\012";
const uint8_t gm_s5a98jvj83tqj[16] = "gamma/debugTrap";
const uint8_t gm_s5aj93skvhpnl[17] = ")` or `.checked(";
const uint8_t gm_s5bh8t3p9l4nk[16] = "refs/gamma/head";
const uint8_t gm_s5bohs6opthjm[24] = "    return 0;\012#undef F\012";
const uint8_t gm_s5dpb04jti9nb[17] = "to begin a block";
const uint8_t gm_s5dqpb4hur24f[37] = "({} < {} \077 {} : ({} > {} \077 {} : {}))";
const uint8_t gm_s5ekjpc01hg0v[6] = "void ";
const uint8_t gm_s5gkblcfbl1mv[121] = "this `errdefer` never runs: it is the last statement of its block, so nothing after it can leave the block with an error";
const uint8_t gm_s5hp4n46rtp6j[15] = "fmt_shortest16";
const uint8_t gm_s5j95frjqt5af[8] = "{}[={}]";
const uint8_t gm_s5jtsqa43tb6m[14] = "gm_trap_lanes";
const uint8_t gm_s5k1c58je5d4s[25] = "integer overflow in `{}`";
const uint8_t gm_s5k1m00kjtc17[14] = "    {}: {}{}\012";
const uint8_t gm_s5le7rpnp1iq6[9] = "FileKind";
const uint8_t gm_s5nig6ebl26qo[61] = "`#trap_hook` applies only on a freestanding target (\302\2473.7.1)";
const uint8_t gm_s5qkai093c1q0[6] = "value";
const uint8_t gm_s5qpqp0tch0l9[7] = "[{}]{}";
const uint8_t gm_s5u07ahpa78ud[27] = "(({}){})({}{}, {}, NULL{})";
const uint8_t gm_s5us2hgd173vu[27] = "to close the argument list";
const uint8_t gm_s60n1k0cqjuaq[144] = "`{}` of dependency `{}` names `{}`, which is not inside the package; paths in a dependency's [build] must be relative and stay in its directory";
const uint8_t gm_s61oa7qjdgj6d[57] = "this value is given by `break`, but a deferred call of `";
const uint8_t gm_s69bsqmeda76v[55] = "a typed parameter after `const`, like `const N: usize`";
const uint8_t gm_s6aamtn65omr1[7] = "LaneNe";
const uint8_t gm_s6bbu24cfq0ok[14] = ", sha256 = {}";
const uint8_t gm_s6ccueucpa122[6] = "  {}\012";
const uint8_t gm_s6dpovcf17va4[4] = "F32";
const uint8_t gm_s6i2dst792b3t[54] = "expected a compile-time `{}`, found `{}` of type `{}`";
const uint8_t gm_s6i6nejkismkj[8] = "load_sb";
const uint8_t gm_s6iuue4hdrbt9[5] = "safe";
const uint8_t gm_s6kke10o4lf1a[153] = "a result is not an enum: match its error with `!e` (or `!.Variant`) and its success value with a plain pattern, as in `!e => \342\200\246` and `v => \342\200\246` (\302\2479.3)";
const uint8_t gm_s6qihcjfe8481[10] = "type_name";
const uint8_t gm_s6vg88ce880ha[13] = "unused-label";
const uint8_t gm_s6vvtrmtnt3j1[5] = "bits";
const uint8_t gm_s75m3dt9015lh[15] = "(gm_node *cx, ";
const uint8_t gm_s79el5a3kii78[12] = "gamma-test-";
const uint8_t gm_s79s3h98matgr[6] = "error";
const uint8_t gm_s7ah1q5ah26rj[12] = "not a union";
const uint8_t gm_s7atji10aaq5k[7] = " lift ";
const uint8_t gm_s7bj0qegifs5j[64] = "this continuation needs a value of type `{}`: `resume k, value`";
const uint8_t gm_s7bpqsd6i8gc3[15] = "gamma: {}\012\012{}\012";
const uint8_t gm_s7doqph2gqafo[60] = "internal error: a `ctl` operation performed outside a fiber";
const uint8_t gm_s7f8crhgefl4u[28] = "` does not match the open `";
const uint8_t gm_s7fe51b314hmf[7] = "primer";
const uint8_t gm_s7j1ioljmsuka[19] = "the default branch";
const uint8_t gm_s7jii1t87tmk5[36] = "gm_safe_atomic_load_ptr({}, {}, {})";
const uint8_t gm_s7lavhjsa5dc0[62] = "</title>\012<style>\012{}</style>\012</head>\012<body>\012{}</body>\012</html>\012";
const uint8_t gm_s7pf02g8b6p6a[57] = "`, which ends with the block that declares it; declare `";
const uint8_t gm_s7svim2n95chf[25] = "compiler/native/macho.gm";
const uint8_t gm_s7u3qhd03rfo3[17] = "unsupported URI ";
const uint8_t gm_s7ucknluds45h[5] = "gm_l";
const uint8_t gm_s7v0kgsq3q7vf[57] = "`#callconv` takes a convention name: `#callconv(.Win64)`";
const uint8_t gm_s80p0ld1j6rfg[10] = "link_name";
const uint8_t gm_s80t4sc5bf88n[82] = "a thread runs a `^fn(arg: rawptr) needs Sys` with the C calling convention, not `";
const uint8_t gm_s81ppjm26jd5s[148] = "the copy shares its elements with the original but not its length, so what is added through it is lost; to change the original, take its address: `";
const uint8_t gm_s83fjuj3ldigp[24] = "gm_safe_refresh_out_ptr";
const uint8_t gm_s852r4rtnj5dj[54] = "        gm_format(&b, {}, (uint8_t *)&r + {}, true);\012";
const uint8_t gm_s86js8lt7ibda[48] = "(gm_node *cx, const gm_type *d, const void *v, ";
const uint8_t gm_s873ct0as0vg4[48] = "gm_alloc_check({}, {}, {}, {}, {}, {}, {}, {});";
const uint8_t gm_s886i1jdl9jrl[13] = ".data.rel.ro";
const uint8_t gm_s89j7s4avcmfs[28] = "expected an integer literal";
const uint8_t gm_s8aupotg4okcv[103] = "gm_fret:\012    memcpy(gm_out, &F.ret, sizeof F.ret);\012gm_fdone:\012    {}return;\012gm_fprop:\012    {}return;\012}}\012";
const uint8_t gm_s8de5r2vp8807[20] = "` is supplied twice";
const uint8_t gm_s8eis4410oprq[21] = "` is returned, but `";
const uint8_t gm_s8krdq6a1r5nt[53] = "this compares a value with itself, so it is always `";
const uint8_t gm_s8l5u1ln9m2k0[58] = "`: use letters, digits and `_`, not starting with a digit";
const uint8_t gm_s8ovik98r39ct[13] = "uint8_t gm_g";
const uint8_t gm_s8ql024s4v28d[40] = "((gm_sptr){{(uintptr_t){}, gm_cap_{}}})";
const uint8_t gm_s8rsdirj4dmun[4] = "doc";
const uint8_t gm_s8sgor7rtmf0c[16] = "gm_safe_sys_end";
const uint8_t gm_s8sl52ot187i2[50] = "a string literal naming the module after `import`";
const uint8_t gm_s8uplmiglsqkm[15] = "the level of `";
const uint8_t gm_s8v8krjfns655[20] = "gamma-watched-files";
const uint8_t gm_s90v506qgl3r0[11] = "objects_of";
const uint8_t gm_s959ni36b80a4[4] = "));";
const uint8_t gm_s9aatfmgqhb47[7] = "break ";
const uint8_t gm_s9c401vrbc2lj[21] = "(uint8_t)(({}) != 0)";
const uint8_t gm_s9co2b6h6nhos[16] = "` in one `with`";
const uint8_t gm_s9es2tos1bhfp[5] = "else";
const uint8_t gm_s9f47s6tkuln3[42] = "`: No such file or directory (os error 2)";
const uint8_t gm_s9grtrvtmi962[8] = "uint8_t";
const uint8_t gm_s9lc9q0nba0ng[8] = "gm_args";
const uint8_t gm_s9lh30p1g8vti[54] = "; `v[..]` is a slice of its elements, which has `.{}`";
const uint8_t gm_s9mobcuagvrqt[26] = "gm_safe_expose({}.c[{}]);";
const uint8_t gm_s9nuud03bu2mh[11] = "++) GM_ST(";
const uint8_t gm_s9ol82jrvi3ma[4] = "*)(";
const uint8_t gm_s9qv939r7cv21[88] = "    for (uintptr_t i = 0; i < n; i++) if (!{}(pa + i * {}, pb + i * {})) return false;\012";
const uint8_t gm_s9sev457i3j7n[5] = " = {";
const uint8_t gm_s9tnrhv72lohp[8] = ", not `";
const uint8_t gm_s9vg8k4mbj38f[22] = "compiler/eval/eval.gm";
const uint8_t gm_sa027i133kcv3[4] = "F16";
const uint8_t gm_sa0fq0bcucas2[13] = "inline_calls";
const uint8_t gm_sa10lthaugqih[45] = "static const gm_tmpl_piece {}_p[] = {{{}}};\012";
const uint8_t gm_sa349un8b060v[19] = "unsigned __int128 ";
const uint8_t gm_sa9sfrgc5vaao[5] = " >> ";
const uint8_t gm_saajlvjbobv7s[8] = " (with)";
const uint8_t gm_sab3up0q2ufi2[37] = "    gm_safe_val_store_ptr(m.b, m.c, ";
const uint8_t gm_sadte2ukivobf[28] = "{} {} = ({})({})({} {} {});";
const uint8_t gm_safiul2d9a6fl[14] = "unterminated ";
const uint8_t gm_safvj03783ie0[65] = "declare it with `::` to make it a compile-time constant (\302\24717.2)";
const uint8_t gm_sagpv7fgcnm3e[64] = "-Wl,--thinlto-cache-policy=cache_size_bytes=1g:prune_after=168h";
const uint8_t gm_sajhum9b4nr96[2] = "+";
const uint8_t gm_sal17k00cm1q9[23] = "({})(({}){} {} ({}){})";
const uint8_t gm_sannl4idt68d4[42] = "`: it is immutable (declare it with `:=`)";
const uint8_t gm_saqgvkkehjsjb[33] = " (in an instantiation used here)";
const uint8_t gm_saqhrs072atsq[10] = "({} / {})";
const uint8_t gm_sar7ovt8nasdo[8] = "Riscv64";
const uint8_t gm_sau1b8ivpr0us[8] = "GM_F16(";
const uint8_t gm_sb5it581p5nll[5] = "Shl(";
const uint8_t gm_sb7lq2a8rdpq3[10] = "atomic_or";
const uint8_t gm_sb8kl54a499bf[7] = "(&F.h)";
const uint8_t gm_sb9k4ip91d7oa[6] = ": \", ";
const uint8_t gm_sbel6qookv0gl[54] = "internal error: `abs` of a value that is not a number";
const uint8_t gm_sbf8eactntf1g[21] = "{} cannot be ordered";
const uint8_t gm_sbgj0biroecr0[13] = "fs_close_dir";
const uint8_t gm_sbl3pbs9195ho[4] = "abs";
const uint8_t gm_sblao71d2av8h[22] = "unterminated {} quote";
const uint8_t gm_sbngfgv31nmur[61] = "`{}` has no arithmetic: only many-pointers `[^]T` do (\302\2475.5)";
const uint8_t gm_sbo52miqad506[4] = "uri";
const uint8_t gm_sbrifoc7ea21m[7] = "Wasm32";
const uint8_t gm_sbrr14r7dj3rt[9] = "type {}\012";
const uint8_t gm_sbrtnmpf78kqq[10] = "GM_RETURN";
const uint8_t gm_sbs1lj6q8rfiu[44] = "variadic arguments are written positionally";
const uint8_t gm_sc0n2423qj2f3[117] = "`{}.from_tag(x)` is written as the conversion `\077{}(x)`, which gives `null` for an integer that is not a tag (\302\2475.11)";
const uint8_t gm_sc103nruhmor7[3] = "\\x";
const uint8_t gm_sc24a25pi012e[8] = "))) \077 -";
const uint8_t gm_sc4bbv9gsjj4b[8] = "/// {}\012";
const uint8_t gm_sc6a0bb061ml0[4] = "== ";
const uint8_t gm_scedkbh0j6d78[6] = " r = ";
const uint8_t gm_scfaafge0117j[7] = "if (ts";
const uint8_t gm_scfb66ogf0spa[19] = "GM_ST({}, {}, {});";
const uint8_t gm_sch2ljca2kt47[12] = " #align({})";
const uint8_t gm_schoa5c6an89v[9] = "write `@";
const uint8_t gm_sck2rq9li012q[23] = "    gm_init_consts();\012";
const uint8_t gm_sckeklr60tlq3[34] = "integer overflow in `pow` ({}^{})";
const uint8_t gm_scmupuja2g6ae[25] = "gm_safe_frame_cap gm_fc_";
const uint8_t gm_scnb11g2ghrd0[35] = "after the pattern of the match arm";
const uint8_t gm_scohuf4dfj32r[37] = ".ascii \"gdb.inlined-script.gamma\\n\"\012";
const uint8_t gm_scp8gj1kjauec[29] = "(uint8_t)(__builtin_signbit(";
const uint8_t gm_scte4ush0iqha[7] = "] = 1;";
const uint8_t gm_sd7guj32ltqh8[47] = "expected a variant, constant or struct pattern";
const uint8_t gm_sdbk1l5f0ecj0[46] = "((gm_sview){{(const uint8_t *)&{}, NULL, 0}})";
const uint8_t gm_sdcigk5ajbcfi[68] = "the literal {} does not fit in `{}` (in an instantiation used here)";
const uint8_t gm_sdfgja91lo79d[116] = "an optional error type needs parentheses: `\077(E!T)` is an optional result, `(\077E)!T` a result whose error is optional";
const uint8_t gm_sdib10lkj65nm[45] = "` is not a C-compatible result type (\302\24719.1)";
const uint8_t gm_sdjba9ailb8m1[4] = "lsp";
const uint8_t gm_sdk5n6a42f7nl[3] = "0x";
const uint8_t gm_sdkht7hv4j4q6[32] = "` owns, but does not declare it";
const uint8_t gm_sdl79mh8cjas1[24] = ", (uintptr_t)(n));\012    ";
const uint8_t gm_sdori1qhqiv1t[42] = "    for (uint64_t i = 0; i < {}; i++) {}\012";
const uint8_t gm_sdugj3qbhl84q[5] = " : (";
const uint8_t gm_sdujhgrk0oln8[5] = "only";
const uint8_t gm_sdvlseva8qvl4[77] = "    uintptr_t na = GM_LD(uintptr_t, a + {}), nb = GM_LD(uintptr_t, b + {});\012";
const uint8_t gm_sdvpeftn9n4aa[7] = "{}_s{}";
const uint8_t gm_se1k4nnvujhnh[63] = "this value is the value of its block, but a deferred call of `";
const uint8_t gm_se3smlbkt8d02[37] = "if this is deliberate, name it `_{}`";
const uint8_t gm_se7h6nse0tc33[26] = "to begin the `when` block";
const uint8_t gm_se7oqjo2sonp9[9] = "\"><code>";
const uint8_t gm_se8cpd8s09lkc[13] = "the module `";
const uint8_t gm_sedq8b22f9agn[91] = "`cast` converts between pointer types, not from `{}` to `{}`; use `.addr()` for an address";
const uint8_t gm_sefm4vafv1a3l[3] = "\012/";
const uint8_t gm_seg5mo9lt1vgq[11] = "lc_op_node";
const uint8_t gm_seiuio4eghuvu[19] = "too many arguments";
const uint8_t gm_sel2c30qvm74f[7] = "BitXor";
const uint8_t gm_semf7otcecc6i[5] = ".cap";
const uint8_t gm_serjhblmoqpk4[15] = "the local `{}`";
const uint8_t gm_set3pi1jhetbi[7] = "` ends";
const uint8_t gm_sf3fmcr9mrflm[15] = "evok \077 {} : {}";
const uint8_t gm_sf5llhuhdlajp[9] = "FsRemove";
const uint8_t gm_sf8e06i5juo6a[29] = "static void {}(gm_fiber *fb)";
const uint8_t gm_sfaeuqh39av6i[28] = "unwrapping this error value";
const uint8_t gm_sfeuhas7a05k6[6] = "{}\012{}";
const uint8_t gm_sfir6p8a22i6s[31] = " parameters, but this one has ";
const uint8_t gm_sfk8bttmvd7ig[7] = "{} (C)";
const uint8_t gm_sfknvqdnjah7l[18] = "; gm_unw.label = ";
const uint8_t gm_sfmkp2cto0rtg[24] = "gm_safe_atomic_cas_ptr(";
const uint8_t gm_sfr3tv65k63d4[16] = "double-negation";
const uint8_t gm_sfsnsm5njae7n[19] = "static const char ";
const uint8_t gm_sfvbeam2o42hd[38] = "`--run-test` needs a number, not `{}`";
const uint8_t gm_sg1uf2uigo01q[27] = "this compile-time optional";
const uint8_t gm_sg398rgmck67b[4] = "};\012";
const uint8_t gm_sg3ba4vpic0jb[19] = "__atomic_fetch_xor";
const uint8_t gm_sg46oe1nh64ub[9] = "closure ";
const uint8_t gm_sg4h3bjeu6uen[34] = "(void)gm_safe_check_w({}, 0, {});";
const uint8_t gm_sg7n1u5l63uaa[9] = "soa_free";
const uint8_t gm_sgbcvt6rqctvd[7] = "->fw, ";
const uint8_t gm_sgcf5d2ehk7co[12] = "` is enough";
const uint8_t gm_sgdopr7odbih9[10] = "cancel {}";
const uint8_t gm_sgfimrikqr96j[48] = "`{}` = {} has type `{}`, but `{}` has type `{}`";
const uint8_t gm_sgge76tb2bmvi[32] = "workspace/didChangeWatchedFiles";
const uint8_t gm_sgip9ekbho6mc[11] = "` scales `";
const uint8_t gm_sgjp5nurn7jdm[8] = "memset(";
const uint8_t gm_sgl9gdsg0790n[20] = "InstanceDefault({})";
const uint8_t gm_sgm565ktbj9ua[12] = "ProcWriteIn";
const uint8_t gm_sgmep2sbh4p96[9] = "reloc.{}";
const uint8_t gm_sgn7os0uu9nsh[6] = ".tbss";
const uint8_t gm_sgn9uq6nipp5t[33] = "`ctl` operations at compile time";
const uint8_t gm_sgrpmaenv85i1[73] = "`#soa` takes no arguments and is written once: `#soa [N]S` or `#soa []S`";
const uint8_t gm_sgsd94uuisj8t[73] = ": instantiations with different arguments are different effects (\302\24712.3)";
const uint8_t gm_sgu789edodj19[70] = "gm_fiber *{} = gm_fiber_new(inst->fw, (uint8_t *){}, {}, {}, {}, {});";
const uint8_t gm_sh4i1199g8vkm[46] = "v{} (of phi v{}) is not set at the end of b{}";
const uint8_t gm_sh50kc23mi3vj[36] = "{}({}.code, {}.env, {}, {}, {}, {})";
const uint8_t gm_sh82kb30j72sh[50] = "`{}` does not satisfy `{}({})` required by `{}`{}";
const uint8_t gm_sh9g09icusqpu[14] = ": its field `";
const uint8_t gm_shh36vc8p1t4e[7] = " error";
const uint8_t gm_shhak6l2rrn43[15] = "({} - {} % {})";
const uint8_t gm_shi1bosemf4bj[17] = "\");\012    eprint(\"";
const uint8_t gm_shj3jonnfj09m[8] = "when {}";
const uint8_t gm_shja5bmmh8ag2[30] = "the import `{}` is never used";
const uint8_t gm_shkhe2ptevja3[18] = "</code></a></li>\012";
const uint8_t gm_shmagm5r3lrfl[25] = "gm_safe_sys_end({}, {});";
const uint8_t gm_shmdne5cle16i[8] = "write `";
const uint8_t gm_shnig5tqtdedi[4] = "f16";
const uint8_t gm_shptrfbv5pcir[7] = ".pdata";
const uint8_t gm_shqseesnqrpjf[22] = "expected comma after ";
const uint8_t gm_shrlc4g1vtjsu[47] = "` needs an element for every variant: missing ";
const uint8_t gm_sht5g388qmj1f[15] = "already exists";
const uint8_t gm_shv4snn6f8hcr[29] = ")` required by this function";
const uint8_t gm_si4958uliigb9[20] = "{}({}, {}, {}, {});";
const uint8_t gm_si4k9tiofr8t2[7] = "LaneEq";
const uint8_t gm_si5jb1hd2qqp1[12] = "slice{}{}{}";
const uint8_t gm_si6sr5gqkcui7[6] = "); }\012";
const uint8_t gm_si8s9ids0otre[44] = "` is a module, which is not a value (\302\2473.2)";
const uint8_t gm_siamquc19uikr[2] = "%";
const uint8_t gm_sicgmpca63jln[2] = "0";
const uint8_t gm_siclrvk4249jc[40] = "gm_safe_ptr_add({}, (uintptr_t){} * {})";
const uint8_t gm_sidnluipf6dvu[21] = "== {} {} after {}\012{}";
const uint8_t gm_siiln09e6475q[5] = "i128";
const uint8_t gm_sijs25uglkpn8[9] = "const {}";
const uint8_t gm_sipnguisfnjrj[49] = "{}->fn = (void *){}; {}->cx = inst->fw->body_cx;";
const uint8_t gm_sj0ah0ccdpkiu[46] = "# {}\012\012| Module | Description |\012| --- | --- |\012";
const uint8_t gm_sj0qpc1n9qui9[7] = "it was";
const uint8_t gm_sj1m58fkg956m[8] = "FromTag";
const uint8_t gm_sj3ehailc2pgo[52] = "`in` compares with `is`, which is not defined for `";
const uint8_t gm_sj7s3tnnvob4e[9] = "lanes_eq";
const uint8_t gm_sj9s3rn9m1itt[9] = "gm_sview";
const uint8_t gm_sjdmecn43mg7g[5] = ".c, ";
const uint8_t gm_sje5p1r4d76uk[57] = "a range cannot be an operand here; put it in parentheses";
const uint8_t gm_sjeoqheucmn3m[19] = "%{} = coerce {} {}";
const uint8_t gm_sjerq54hvns79[11] = "builtin {}";
const uint8_t gm_sjfqm9gvu1om9[8] = "` lanes";
const uint8_t gm_sjid61i849qic[3] = "+\077";
const uint8_t gm_sjm2vqdj9hddi[51] = "unexpected character after wildcard in version req";
const uint8_t gm_sjmmigkb19htg[4] = "Big";
const uint8_t gm_sjojf6rrbl49u[6] = "case ";
const uint8_t gm_sjqmjo9ak50j8[5] = "rp{}";
const uint8_t gm_sjrn9tflr05vm[13] = "Sha256Blocks";
const uint8_t gm_sk1r7pi2u5lgg[7] = "#tied(";
const uint8_t gm_sk31jlojfl0rr[8] = "element";
const uint8_t gm_sk754mj3p1el6[2] = "[";
const uint8_t gm_sk88tp2337lf6[13] = "VolatileLoad";
const uint8_t gm_ska87i9f7924f[8] = "int32_t";
const uint8_t gm_skefd3dps40es[40] = "an inclusive range needs an upper bound";
const uint8_t gm_skeo8nnnc4o7f[40] = "`sha256` of dependency `{}` needs `url`";
const uint8_t gm_skg4icucm86t1[14] = "begin_objects";
const uint8_t gm_skgcaidqnnhjr[11] = "bitreverse";
const uint8_t gm_skj7cpsc7j6g9[5] = "rotl";
const uint8_t gm_skn7gps778eo2[3] = "-E";
const uint8_t gm_sko48juemga53[34] = "struct __attribute__((packed)) {}";
const uint8_t gm_sko6jp7sp8n3u[31] = "`--seed` needs a number, not `";
const uint8_t gm_skpna6jsqumoc[9] = "operator";
const uint8_t gm_sks5shc2qs9ve[49] = "(({})(((unsigned __int128){}ULL << 64) | {}ULL))";
const uint8_t gm_skvch52visg8i[13] = "this handler";
const uint8_t gm_sl1a3p7pocs82[15] = ", (uintptr_t)(";
const uint8_t gm_sl21v08egpmih[119] = "{}: the dependency `{}` adds C code to the program (`{}` in its [build]), which gamma.toml does not allow\012  = note: {}";
const uint8_t gm_sl2sr5fl46c73[48] = "fmt: buffer too small for the formatted integer";
const uint8_t gm_sl66hhhp1j2a6[14] = " has no tag `";
const uint8_t gm_slahfmk66v1v4[15] = "--max-filesize";
const uint8_t gm_slc0d2s6km3s5[5] = "-L{}";
const uint8_t gm_slgmqgkioa4u6[3] = ": ";
const uint8_t gm_slj7i6lishtfg[47] = "a boolean constant cannot be converted to `{}`";
const uint8_t gm_sll7gknpe999d[4] = "-%=";
const uint8_t gm_slshl1j266n3l[7] = "--warn";
const uint8_t gm_slsmq9u0kk3l3[6] = "gm_f_";
const uint8_t gm_sm1kt2tr7m23b[4] = "clz";
const uint8_t gm_sm3gke457vdm3[5] = "<<%=";
const uint8_t gm_sm4ujt9jgj9au[8] = "` has `";
const uint8_t gm_sm94b3smoinpd[60] = "internal error: a reduction of a value that is not a vector";
const uint8_t gm_smdj5floh97je[10] = "{}int{}_t";
const uint8_t gm_smggdkb5phvp0[56] = "the slice method `.{}` is missing from the core library";
const uint8_t gm_smkjt85hud8qu[30] = ".c_len, 0), GM_LD(uintptr_t, ";
const uint8_t gm_smo0niiqr9onn[11] = "deprecated";
const uint8_t gm_smrahl8ppkcu9[34] = "invalid integer width in suffix `";
const uint8_t gm_smrc1u3r4i5hd[7] = "note: ";
const uint8_t gm_smsf0v36m37b1[66] = "a `when` condition may not depend on a generic parameter (\302\24716.7)";
const uint8_t gm_smu6g4sneo92j[6] = "freed";
const uint8_t gm_smumnu530ub6a[11] = "load_bytes";
const uint8_t gm_sn0ac8j2fho01[22] = "`{}` is not an effect";
const uint8_t gm_sn0d6pm4psq1h[21] = "` ends with the call";
const uint8_t gm_sn1puqmdafub0[14] = "unclosed `{}`";
const uint8_t gm_sn57k5bvqe4g3[28] = "gamma: the native back end ";
const uint8_t gm_sn6gnsehoh5ru[7] = "to_ptr";
const uint8_t gm_sn9ukk6hbsimm[3] = "d:";
const uint8_t gm_snaenr23tbgmb[23] = "_Static_assert(sizeof(";
const uint8_t gm_sncti78voitis[76] = "if ({}) gm_format_spec(&{}, {}, {}, {}); else gm_format(&{}, {}, {}, true);";
const uint8_t gm_sndecqp0v717o[11] = "{}{} :: {}";
const uint8_t gm_snhskkd5kfgfa[31] = "`{}` has no meaning on vectors";
const uint8_t gm_snie3oatf6n4v[153] = "targets 32-bit x86, whose C ABI aligns 8-byte integers and floating-point numbers in structs to 4 bytes rather than to their size, as Gamma's layouts do";
const uint8_t gm_snjfcgsh0d3ob[12] = "let-pattern";
const uint8_t gm_snk6krn32vlub[10] = "<a href=\"";
const uint8_t gm_snls9i3gr3n3f[41] = "gamma.lock does not satisfy dependency `";
const uint8_t gm_snqmbfl2fr85m[17] = "cannot convert `";
const uint8_t gm_snrrubbi4s05g[16] = "` has a field `";
const uint8_t gm_snrto1ppd4v61[13] = ", &r, 16); }";
const uint8_t gm_snud2jia3fe8d[18] = "a handler literal";
const uint8_t gm_so20alk78dkna[62] = " kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); ((";
const uint8_t gm_so25i3en68imc[27] = "(cx, a, file, line, col);\012";
const uint8_t gm_so2dhrd52m05k[49] = "` of a slice is a field, not a method: write `s.";
const uint8_t gm_sodgjk6pvm3b4[21] = "memory allocated at ";
const uint8_t gm_soe9u7fedms9p[13] = "gm_nt_finish";
const uint8_t gm_soeqlq3emh838[27] = "declare `#invalidates({})`";
const uint8_t gm_sojb2hhp0ln7r[31] = "    print(\"{}\\n\", __repl_type(";
const uint8_t gm_solmvcv01i5lk[23] = "`}` to close the block";
const uint8_t gm_solsl3u2gfc4f[7] = "a test";
const uint8_t gm_soqiclv5uheou[8] = "{}  {}\012";
const uint8_t gm_sp0ce5j43v7u2[26] = "` has a payload; write `.";
const uint8_t gm_sp1srk1sv0crk[52] = "`for` iterates over ranges of integers, not of `{}`";
const uint8_t gm_sp24uj950qpkl[16] = "variants = {}_v";
const uint8_t gm_sp46pm3sna4bl[86] = "`{}` instantiates itself with ever-larger type arguments (more than {} deep) (\302\24716.7)";
const uint8_t gm_sp796mgrgp4mj[45] = "`=` or `:` and an initializer after the type";
const uint8_t gm_spaa4sseck2fg[45] = "`; use only one of version, tag, branch, rev";
const uint8_t gm_spaflckd9bou5[29] = "`never` has no values, so `@";
const uint8_t gm_spasf3abnfbjh[8] = "general";
const uint8_t gm_spbdk1kpko0k2[141] = "static void gm_start(void) {{\012    static int started;\012    if (started) return;\012    started = 1;\012    gm_debug = {};\012    gm_init_consts();\012}}\012";
const uint8_t gm_spd3rfk05jq9n[32] = "), nb = GM_LD(uintptr_t, b.p + ";
const uint8_t gm_spducfcn5c083[69] = "`.{}` of a slice is a field, not a method: write `s.{}` without `()`";
const uint8_t gm_spervk999ikim[8] = "Aarch64";
const uint8_t gm_spfojlg262423[13] = "    {} ret;\012";
const uint8_t gm_spi47lg4tr80j[3] = "or";
const uint8_t gm_spl4qnmq2arsc[13] = "binding-stmt";
const uint8_t gm_spnr89edksdqp[4] = "), ";
const uint8_t gm_spomjclfum4pk[55] = "gm_sptr fp{} = {}; (void)gm_safe_check_r(fp{}, 4, {});";
const uint8_t gm_spr959sr1jhja[5] = ".ptr";
const uint8_t gm_spt7rbjl7ucc9[8] = "prepare";
const uint8_t gm_sq2es9bij87b7[14] = "negating `{}`";
const uint8_t gm_sq2ocipds96aa[19] = "duplicate variant ";
const uint8_t gm_sq2v6p3m3a5jn[26] = "No line contains all of: ";
const uint8_t gm_sq32stff79ol1[22] = "`, but its value is `";
const uint8_t gm_sq6e9d3107t3s[11] = "debug-info";
const uint8_t gm_sq7k03hesnac1[30] = "    static const size_t gm_fe";
const uint8_t gm_sq8839lqmgrd7[11] = ",\"offset\":";
const uint8_t gm_sq8aqd2uj6ppq[12] = "diagnostics";
const uint8_t gm_sq9qefps1uqei[10] = "{}.{}: {}";
const uint8_t gm_sqa29afvhov50[6] = "gm_fr";
const uint8_t gm_sqbbhnhgkc31j[14] = "repo_dir_name";
const uint8_t gm_sqbfqgptkutrv[57] = "`@variant_name` takes one enum value: `@variant_name(x)`";
const uint8_t gm_sqc929sfk15of[8] = "    };\012";
const uint8_t gm_sqcjuf1r2epl2[7] = " table";
const uint8_t gm_sqdprn20sgt9l[7] = "f\017\037D\000\000";
const uint8_t gm_sqflguscq1uc5[6] = "guard";
const uint8_t gm_sqg70d5uem21e[35] = "const uint8_t *a, const uint8_t *b";
const uint8_t gm_sqit0ai5v3joc[23] = "remove the parentheses";
const uint8_t gm_sqiv5mfo3419m[6] = "equal";
const uint8_t gm_sqj7amjbrd8g9[24] = "gm_safe_atomic_swap_ptr";
const uint8_t gm_sqlqubis691m5[66] = "    if (!gm_unw.kind) gm_trap(\"a fiber's function returned\", {});";
const uint8_t gm_sqm6u7rqmi1il[19] = "a `for` expression";
const uint8_t gm_sqn7kgtu67hrg[42] = "internal error: not a file-system service";
const uint8_t gm_sqt8gk1nsci25[5] = ")) {";
const uint8_t gm_sqtultomupp4c[22] = ",\"line\":{},\"message\":";
const uint8_t gm_squ4ohvqdqaap[79] = "a vector's lanes are `i8`\342\200\223`i64`, `u8`\342\200\223`u64`, `f32`, `f64` or `bool`, not `";
const uint8_t gm_sqvn1en6c2n9e[32] = "` is stored where it outlives `";
const uint8_t gm_sqvvajmjm3fif[11] = ".tmp-{}-{}";
const uint8_t gm_sr0hr1ep2j2vv[5] = "root";
const uint8_t gm_sr1771cdvnoir[23] = "compiler/eval/bytes.gm";
const uint8_t gm_sr5mkle2k9poq[28] = "rename it, for example to `";
const uint8_t gm_sr899jbhl9noj[3] = "-q";
const uint8_t gm_sradcgi5tm29m[8] = "gm_sptr";
const uint8_t gm_sranere51s6pl[29] = "gm_safe_mem_view({}, {}, {})";
const uint8_t gm_sri1d6adh4kkk[11] = "(void *){}";
const uint8_t gm_srj7urnaf6a1u[9] = "handlers";
const uint8_t gm_srjcgu24i74p9[48] = "a compile-time parameter cannot have the type `";
const uint8_t gm_srk1d80eamfhd[15] = "a variant name";
const uint8_t gm_srl1snka1o8mk[12] = "void *gm_fp";
const uint8_t gm_srp0famc1pr5q[14] = "gm_nt_check_r";
const uint8_t gm_srq25fqvivo2q[73] = "(code, env, cx, d, n);\012    if (b.data) gm_buf_free(&b);\012    return u;\012}\012";
const uint8_t gm_srq2sahpvo1os[5] = "ln{}";
const uint8_t gm_srrm1sevfig2o[3] = "_`";
const uint8_t gm_srs4r9h62u04l[13] = "add_siblings";
const uint8_t gm_sru4dh297ccek[19] = "` for its target:\012";
const uint8_t gm_ss03naco6s5l7[5] = "gm_r";
const uint8_t gm_ss11dmjnlkgft[12] = "gm_nt_bswap";
const uint8_t gm_ss4337v5p4tj3[5] = ".len";
const uint8_t gm_ss54u8us11c4v[42] = "the clause for `{}` takes {} parameter(s)";
const uint8_t gm_sse7qh4b548mt[113] = "with `#invalidates`, callers get a compile error for a pointer they keep into that memory across a call (\302\24715.7)";
const uint8_t gm_ssgn9mppmu3vl[16] = "index unchecked";
const uint8_t gm_ssgtj603shv6h[46] = "    uint64_t n = GM_LD(uintptr_t, v.p + {});\012";
const uint8_t gm_sshhi6fn3vfaa[45] = "`cache` needs a subcommand: `dir` or `clean`";
const uint8_t gm_sshi9ffc6nkc4[10] = "is unused";
const uint8_t gm_ssi4rrma2q00g[7] = "static";
const uint8_t gm_ssi8did36lp9o[12] = "place_homes";
const uint8_t gm_ssi95ri2h4d02[28] = "integer overflow in `pow` (";
const uint8_t gm_ssici0eo813ko[17] = "timed out after ";
const uint8_t gm_sslmdkmlcp6gf[3] = "$d";
const uint8_t gm_ssmr7jgj9e42t[25] = "Free Software Foundation";
const uint8_t gm_ssoik29mo3fp0[53] = "{} {}; bool {} = __builtin_{}_overflow({}, {}, &{});";
const uint8_t gm_ssr91slt3ah1c[11] = "(uint8_t)(";
const uint8_t gm_ssrimgg91ape7[48] = "((gm_sptr){{(uintptr_t)gm_g{}, gm_cap_gm_g{}}})";
const uint8_t gm_sstppps49t867[11] = "lane count";
const uint8_t gm_sstqe1228ic6k[51] = "`{}` is not a C-compatible parameter type (\302\24719.1)";
const uint8_t gm_ssvci9220kuoj[45] = "internal error: a shuffle index out of range";
const uint8_t gm_ssvcneuafnfds[8] = "changes";
const uint8_t gm_st0jtdoe1b7a6[15] = "unknown name `";
const uint8_t gm_st28rv7m1lueb[9] = "invalid ";
const uint8_t gm_st3m5iduoqh8b[5] = "deps";
const uint8_t gm_st3rnlu97af0r[63] = "`@{}` writes through the pointer, so it needs a `^T`, not `{}`";
const uint8_t gm_st4r3sao0kja5[6] = "bswap";
const uint8_t gm_st53sho4849cg[18] = "kind = GM_K_FLOAT";
const uint8_t gm_st62vtcrpam9i[17] = "the handler of `";
const uint8_t gm_st6ksn77egld4[13] = "variant_name";
const uint8_t gm_stadskj9k22h7[30] = ": an element cannot be `null`";
const uint8_t gm_staqoq6vf46ki[67] = "a type function takes no `needs`, `...` or `where` clause (\302\24716.4)";
const uint8_t gm_stcd71a4feia0[10] = "cell_addr";
const uint8_t gm_stddp43pjd9r1[51] = " a, const char *file, uint32_t line, uint32_t col)";
const uint8_t gm_stfg6elt037dh[6] = "trap ";
const uint8_t gm_stfp83525k3nr[7] = "little";
const uint8_t gm_stj45lnsahel3[30] = " __attribute__((aligned({})))";
const uint8_t gm_stj8909h3frbt[18] = "gm_safe_ffi_begin";
const uint8_t gm_stmgel74lrtrn[33] = "global variables at compile time";
const uint8_t gm_stn52kuiq0jk2[12] = "Unreachable";
const uint8_t gm_stoidbi3vfa99[30] = "cannot convert `{}` to `{}`{}";
const uint8_t gm_stqlepc346jgk[85] = " deep; does a generic function call itself with ever-larger type arguments\077 (\302\24716.7)";
const uint8_t gm_str5r68bqb4m7[56] = "taking the address of an unaddressed place in Safe mode";
const uint8_t gm_stum5f38vfqa2[15] = "content-length";
const uint8_t gm_su20i5iji4ao3[4] = "a{}";
const uint8_t gm_su3ahsl9p584f[9] = "IsFinite";
const uint8_t gm_su41v0g030vmk[95] = "`{}` is a symbol of this implementation's runtime, so it cannot name a foreign member (\302\24723.5)";
const uint8_t gm_su67mqkmjgfo0[35] = "gm_unw.kind = GM_NONE; goto {}; }}";
const uint8_t gm_suc581b27el81[166] = "gm_node {} = {{.eff = {}, .kind = GM_DECL, .clauses = {}, .env = (void *)&{}, .hctx = {}, .with_frame = &F.h, .with_label = {}, .result = {}, .fw = {}, .next = {}}};";
const uint8_t gm_sufp89bevlq87[5] = "libs";
const uint8_t gm_sug8c6iudr6on[18] = "(const uint8_t *)";
const uint8_t gm_suhlp72acbph4[43] = "a math vector has 2, 3 or 4 elements, not ";
const uint8_t gm_suia0naoru7mp[7] = "AcqRel";
const uint8_t gm_sukj4damah3dd[85] = "parameter {} is `{}` in one and `{}` in the other; only pointers convert to pointers";
const uint8_t gm_sulvvqvd5gcql[15] = "a handler of `";
const uint8_t gm_sumvvvaqn43sl[10] = ", which `";
const uint8_t gm_suptun2ij7sq8[56] = "gm_safe_atomic_store_ptr({}, {}, __ATOMIC_SEQ_CST, {});";
const uint8_t gm_sut7mhrkhqp77[56] = "a pointer offset must be a `usize` or an `isize`, not `";
const uint8_t gm_suup20cg9lo2d[8] = " = *f; ";
const uint8_t gm_suvsl6ie8luas[15] = " in the cache\012";
const uint8_t gm_sv0odl408mcff[24] = "` leaves the repository";
const uint8_t gm_sv1bu4l4kq188[8] = "fs_seek";
const uint8_t gm_sv4432h0fvte9[24] = "const gm_tmpl *{} = {};";
const uint8_t gm_sv5ocddemulil[22] = "lib/std/json/parse.gm";
const uint8_t gm_sv6dkmq38siqt[27] = "{}((double){}, (double){})";
const uint8_t gm_sv7tbc2gvmpa1[100] = "    long which = gm_test_index(argc, argv);\012    if (which < 0) return 2;\012    gm_set_args(1, argv);\012";
const uint8_t gm_sv88crr1q89vj[5] = " => ";
const uint8_t gm_sv8nahg0sbku0[73] = "a bare name binds the value as it is; `x\077` binds a present value (\302\2479.3)";
const uint8_t gm_sv8pauo1bhltl[9] = "lanes_le";
const uint8_t gm_sv9tp328880j3[8] = "riscv32";
const uint8_t gm_svdcmt7tps0ma[57] = "`--timeout` needs a positive number of seconds, not `{}`";
const uint8_t gm_sve2u8a7eapjo[18] = "typedef struct { ";
const uint8_t gm_svirf1u8t89n0[47] = "internal error: formatting would change token ";
const uint8_t gm_svl0gta90bsdr[49] = "`in` needs a range, array, slice or tuple, not `";
const uint8_t gm_svmt0iljnadus[4] = "t{}";
const uint8_t gm_svpr02j6er8vd[15] = "__builtin_fmaf";
const uint8_t gm_svsf0pu3t8u6m[7] = "write ";
const uint8_t gm_svuv1s37effsf[6] = "gm_as";
void *const gm_hd3ip07hju0a[] = {(void *)gm_dt3ip07hju0a_0, (void *)gm_dt3ip07hju0a_1, (void *)gm_dt3ip07hju0a_2, (void *)gm_dt3ip07hju0a_3, (void *)gm_dt3ip07hju0a_4, (void *)gm_dt3ip07hju0a_5};
void *const gm_hd3t1u951rul_sjsa68r[] = {(void *)gm_dt3t1u951rul_sjsa68r_0, (void *)gm_dt3t1u951rul_sjsa68r_1};
void *const gm_hl6s5gct9vkh_sso7d0d[] = {(void *)gm_f_for_body_terksaa_sso7d0d};
void *const gm_hl6srek0vftc_sso7d0d[] = {(void *)gm_f_for_body_45c7fbe_sso7d0d};
void *const gm_hl768apdfo08_sso7d0d[] = {(void *)gm_f_for_body_4kveanr_sso7d0d};
void *const gm_hl8ubgvihbvs_sso7d0d[] = {(void *)gm_f_for_body_36hlp7s_sso7d0d};
void *const gm_hlmerj10poo3_sso7d0d[] = {(void *)gm_f_for_body_7ac47cr_sso7d0d};
void *const gm_hls6rnbntl3a[] = {(void *)gm_f_for_body_1p1nv1s};
void *const gm_hltgqqtdsnos_sso7d0d[] = {(void *)gm_f_for_body_bufvhtk_sso7d0d};
