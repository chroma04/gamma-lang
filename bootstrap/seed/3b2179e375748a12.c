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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c23qivcb2qk_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3ie6k8k763_4_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c4i68jc4bv0_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c8tck9qi6pl_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cdgbrlsjvrb_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[8]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[8]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[8]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[8]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[8]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[8]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[8]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[8]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[8]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[8]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[8]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[8]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[8]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[8]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[8]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[8]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[8]; const void *f132; uint8_t f133[8]; const void *f134; uint8_t f135[8]; const void *f136; uint8_t f137[8]; const void *f138; uint8_t f139[8]; const void *f140; uint8_t f141[8]; const void *f142; uint8_t f143[8]; const void *f144; uint8_t f145[8]; const void *f146; uint8_t f147[8]; const void *f148; uint8_t f149[8]; const void *f150; uint8_t f151[8]; const void *f152; uint8_t f153[8]; const void *f154; uint8_t f155[8]; const void *f156; uint8_t f157[8]; const void *f158; uint8_t f159[8]; const void *f160; uint8_t f161[8]; const void *f162; uint8_t f163[8]; const void *f164; uint8_t f165[8]; const void *f166; uint8_t f167[8]; const void *f168; uint8_t f169[8]; const void *f170; uint8_t f171[8]; const void *f172; uint8_t f173[8]; const void *f174; uint8_t f175[8]; const void *f176; uint8_t f177[8]; const void *f178; uint8_t f179[8]; const void *f180; uint8_t f181[8]; const void *f182; uint8_t f183[8]; const void *f184; uint8_t f185[8]; const void *f186; uint8_t f187[8]; const void *f188; uint8_t f189[8]; const void *f190; uint8_t f191[8]; const void *f192; uint8_t f193[8]; const void *f194; uint8_t f195[8]; const void *f196; uint8_t f197[8]; const void *f198; uint8_t f199[8]; const void *f200; uint8_t f201[8]; const void *f202; uint8_t f203[8]; const void *f204; uint8_t f205[8]; const void *f206; uint8_t f207[8]; const void *f208; uint8_t f209[8]; const void *f210; uint8_t f211[8]; const void *f212; uint8_t f213[8]; const void *f214; uint8_t f215[8]; const void *f216; uint8_t f217[8]; const void *f218; uint8_t f219[8]; const void *f220; uint8_t f221[8]; const void *f222; uint8_t f223[8]; const void *f224; uint8_t f225[8]; const void *f226; uint8_t f227[8]; const void *f228; uint8_t f229[8]; const void *f230; uint8_t f231[8]; const void *f232; uint8_t f233[8]; const void *f234; uint8_t f235[8]; const void *f236; uint8_t f237[8]; const void *f238; uint8_t f239[8]; const void *f240; uint8_t f241[8]; const void *f242; uint8_t f243[8]; const void *f244; uint8_t f245[8]; const void *f246; uint8_t f247[8]; const void *f248; uint8_t f249[8]; const void *f250; uint8_t f251[8]; const void *f252; uint8_t f253[8]; const void *f254; uint8_t f255[8]; const void *f256; uint8_t f257[8]; const void *f258; uint8_t f259[8]; const void *f260; uint8_t f261[8]; const void *f262; uint8_t f263[8]; const void *f264; uint8_t f265[8]; const void *f266; uint8_t f267[8]; const void *f268; uint8_t f269[8]; const void *f270; uint8_t f271[8]; const void *f272; uint8_t f273[8]; const void *f274; uint8_t f275[8]; const void *f276; uint8_t f277[8]; const void *f278; uint8_t f279[8]; const void *f280; uint8_t f281[8]; const void *f282; uint8_t f283[8]; const void *f284; uint8_t f285[8]; const void *f286; uint8_t f287[8]; const void *f288; uint8_t f289[8]; const void *f290; uint8_t f291[8]; const void *f292; uint8_t f293[8]; const void *f294; uint8_t f295[8]; const void *f296; uint8_t f297[8]; const void *f298; uint8_t f299[8]; const void *f300; uint8_t f301[8]; const void *f302; uint8_t f303[8]; const void *f304; uint8_t f305[8]; const void *f306; uint8_t f307[8]; const void *f308; uint8_t f309[8]; const void *f310; uint8_t f311[8]; const void *f312; uint8_t f313[8]; const void *f314; uint8_t f315[8]; const void *f316; uint8_t f317[8]; const void *f318; uint8_t f319[8]; const void *f320; uint8_t f321[8]; const void *f322; uint8_t f323[8]; const void *f324; uint8_t f325[8]; const void *f326; uint8_t f327[8]; const void *f328; uint8_t f329[8]; const void *f330; uint8_t f331[8]; const void *f332; uint8_t f333[8]; const void *f334; uint8_t f335[8]; const void *f336; uint8_t f337[8]; const void *f338; uint8_t f339[8]; const void *f340; uint8_t f341[8]; const void *f342; uint8_t f343[8]; const void *f344; uint8_t f345[8]; const void *f346; uint8_t f347[8]; const void *f348; uint8_t f349[8]; const void *f350; uint8_t f351[8]; const void *f352; uint8_t f353[8]; const void *f354; uint8_t f355[8]; const void *f356; uint8_t f357[8]; const void *f358; uint8_t f359[8]; const void *f360; uint8_t f361[8]; const void *f362; uint8_t f363[8]; const void *f364; uint8_t f365[8]; const void *f366; uint8_t f367[8]; const void *f368; uint8_t f369[8]; const void *f370; uint8_t f371[8]; const void *f372; uint8_t f373[8]; const void *f374; uint8_t f375[8]; const void *f376; uint8_t f377[8]; const void *f378; uint8_t f379[8]; const void *f380; uint8_t f381[8]; const void *f382; uint8_t f383[8]; const void *f384; uint8_t f385[8]; const void *f386; uint8_t f387[8]; const void *f388; uint8_t f389[8]; const void *f390; uint8_t f391[8]; const void *f392; uint8_t f393[8]; const void *f394; uint8_t f395[8]; const void *f396; uint8_t f397[8]; const void *f398; uint8_t f399[8]; const void *f400; uint8_t f401[8]; const void *f402; uint8_t f403[8]; const void *f404; uint8_t f405[8]; const void *f406; uint8_t f407[8]; const void *f408; uint8_t f409[8]; const void *f410; uint8_t f411[8]; const void *f412; uint8_t f413[8]; const void *f414; uint8_t f415[8]; const void *f416; uint8_t f417[8]; const void *f418; uint8_t f419[8]; const void *f420; uint8_t f421[8]; const void *f422; uint8_t f423[8]; const void *f424; uint8_t f425[8]; const void *f426; uint8_t f427[8]; const void *f428; uint8_t f429[8]; const void *f430; uint8_t f431[8]; const void *f432; uint8_t f433[8]; const void *f434; uint8_t f435[8]; const void *f436; uint8_t f437[8]; const void *f438; uint8_t f439[8]; const void *f440; uint8_t f441[8]; const void *f442; uint8_t f443[8]; const void *f444; uint8_t f445[8]; const void *f446; uint8_t f447[8]; const void *f448; uint8_t f449[8]; const void *f450; uint8_t f451[8]; const void *f452; uint8_t f453[8]; const void *f454; uint8_t f455[8]; const void *f456; uint8_t f457[8]; const void *f458; uint8_t f459[8]; const void *f460; uint8_t f461[8]; const void *f462; uint8_t f463[8]; const void *f464; uint8_t f465[8]; const void *f466; uint8_t f467[8]; const void *f468; uint8_t f469[8]; const void *f470; uint8_t f471[8]; const void *f472; uint8_t f473[8]; const void *f474; uint8_t f475[8]; const void *f476; uint8_t f477[8]; const void *f478; uint8_t f479[8]; const void *f480; uint8_t f481[8]; const void *f482; uint8_t f483[8]; const void *f484; uint8_t f485[8]; const void *f486; uint8_t f487[8]; const void *f488; uint8_t f489[8]; const void *f490; uint8_t f491[8]; const void *f492; uint8_t f493[8]; const void *f494; uint8_t f495[8]; const void *f496; uint8_t f497[8]; const void *f498; uint8_t f499[8]; const void *f500; uint8_t f501[8]; const void *f502; uint8_t f503[8]; const void *f504; uint8_t f505[8]; const void *f506; uint8_t f507[8]; const void *f508; uint8_t f509[8]; const void *f510; uint8_t f511[8]; const void *f512; uint8_t f513[8]; const void *f514; uint8_t f515[8]; const void *f516; uint8_t f517[8]; const void *f518; uint8_t f519[8]; const void *f520; uint8_t f521[8]; const void *f522; uint8_t f523[8]; const void *f524; uint8_t f525[8]; const void *f526; uint8_t f527[8]; const void *f528; uint8_t f529[8]; const void *f530; uint8_t f531[8]; const void *f532; uint8_t f533[8]; const void *f534; uint8_t f535[8]; const void *f536; uint8_t f537[8]; const void *f538; uint8_t f539[8]; const void *f540; uint8_t f541[8]; const void *f542; uint8_t f543[8]; const void *f544; uint8_t f545[8]; const void *f546; uint8_t f547[8]; const void *f548; uint8_t f549[8]; const void *f550; uint8_t f551[8]; const void *f552; uint8_t f553[8]; const void *f554; uint8_t f555[8]; const void *f556; uint8_t f557[8]; const void *f558; uint8_t f559[8]; const void *f560; uint8_t f561[8]; const void *f562; uint8_t f563[8]; const void *f564; uint8_t f565[8]; const void *f566; uint8_t f567[8]; const void *f568; uint8_t f569[8]; const void *f570; uint8_t f571[8]; const void *f572; uint8_t f573[8]; const void *f574; uint8_t f575[8]; const void *f576; uint8_t f577[8]; const void *f578; uint8_t f579[8]; const void *f580; uint8_t f581[8]; const void *f582; uint8_t f583[8]; const void *f584; uint8_t f585[8]; const void *f586; uint8_t f587[8]; const void *f588; uint8_t f589[8]; const void *f590; uint8_t f591[8]; const void *f592; uint8_t f593[8]; const void *f594; uint8_t f595[8]; const void *f596; uint8_t f597[8]; const void *f598; uint8_t f599[8]; const void *f600; uint8_t f601[8]; const void *f602; uint8_t f603[8]; const void *f604; uint8_t f605[8]; const void *f606; uint8_t f607[8]; const void *f608; uint8_t f609[8]; const void *f610; uint8_t f611[8]; const void *f612; uint8_t f613[8]; const void *f614; uint8_t f615[8]; const void *f616; uint8_t f617[8]; const void *f618; uint8_t f619[8]; const void *f620; uint8_t f621[8]; const void *f622; uint8_t f623[8]; const void *f624; uint8_t f625[8]; const void *f626; uint8_t f627[8]; const void *f628; uint8_t f629[8]; const void *f630; uint8_t f631[8]; const void *f632; uint8_t f633[8]; const void *f634; uint8_t f635[8]; const void *f636; uint8_t f637[8]; const void *f638; uint8_t f639[8]; const void *f640; uint8_t f641[8]; const void *f642; uint8_t f643[8]; const void *f644; uint8_t f645[8]; const void *f646; uint8_t f647[8]; const void *f648; uint8_t f649[8]; const void *f650; uint8_t f651[8]; const void *f652; uint8_t f653[8]; const void *f654; uint8_t f655[8]; const void *f656; uint8_t f657[8]; const void *f658; uint8_t f659[8]; const void *f660; uint8_t f661[8]; const void *f662; uint8_t f663[8]; const void *f664; uint8_t f665[8]; const void *f666; uint8_t f667[8]; const void *f668; uint8_t f669[8]; const void *f670; uint8_t f671[8]; const void *f672; uint8_t f673[8]; const void *f674; uint8_t f675[8]; const void *f676; uint8_t f677[8]; const void *f678; uint8_t f679[8]; const void *f680; uint8_t f681[8]; const void *f682; uint8_t f683[8]; const void *f684; uint8_t f685[8]; const void *f686; uint8_t f687[8]; const void *f688; uint8_t f689[8]; const void *f690; uint8_t f691[8]; const void *f692; uint8_t f693[8]; const void *f694; uint8_t f695[8]; const void *f696; uint8_t f697[8]; const void *f698; uint8_t f699[8]; const void *f700; uint8_t f701[8]; const void *f702; uint8_t f703[8]; const void *f704; uint8_t f705[8]; const void *f706; uint8_t f707[8]; const void *f708; uint8_t f709[8]; const void *f710; uint8_t f711[8]; const void *f712; uint8_t f713[8]; const void *f714; uint8_t f715[8]; const void *f716; uint8_t f717[8]; const void *f718; uint8_t f719[8]; const void *f720; uint8_t f721[8]; const void *f722; uint8_t f723[8]; const void *f724; uint8_t f725[8]; const void *f726; uint8_t f727[8]; const void *f728; uint8_t f729[8]; const void *f730; uint8_t f731[8]; const void *f732; uint8_t f733[8]; const void *f734; uint8_t f735[8]; const void *f736; uint8_t f737[8]; const void *f738; uint8_t f739[8]; const void *f740; uint8_t f741[8]; const void *f742; uint8_t f743[8]; const void *f744; uint8_t f745[8]; const void *f746; uint8_t f747[8]; const void *f748; uint8_t f749[8]; const void *f750; uint8_t f751[8]; const void *f752; uint8_t f753[8]; const void *f754; uint8_t f755[8]; const void *f756; uint8_t f757[8]; const void *f758; uint8_t f759[8]; const void *f760; uint8_t f761[8]; const void *f762; uint8_t f763[8]; const void *f764; uint8_t f765[8]; const void *f766; uint8_t f767[8]; const void *f768; uint8_t f769[8]; const void *f770; uint8_t f771[8]; const void *f772; uint8_t f773[8]; const void *f774; uint8_t f775[8]; const void *f776; uint8_t f777[8]; const void *f778; uint8_t f779[8]; const void *f780; uint8_t f781[8]; const void *f782; uint8_t f783[8]; const void *f784; uint8_t f785[8]; const void *f786; uint8_t f787[8]; const void *f788; uint8_t f789[8]; const void *f790; uint8_t f791[8]; const void *f792; uint8_t f793[8]; const void *f794; uint8_t f795[8]; const void *f796; uint8_t f797[8]; const void *f798; uint8_t f799[8]; const void *f800; uint8_t f801[8]; const void *f802; uint8_t f803[8]; const void *f804; uint8_t f805[8]; const void *f806; uint8_t f807[8]; const void *f808; uint8_t f809[8]; const void *f810; uint8_t f811[8]; const void *f812; uint8_t f813[8]; const void *f814; uint8_t f815[8]; const void *f816; uint8_t f817[8]; const void *f818; uint8_t f819[8]; const void *f820; uint8_t f821[8]; const void *f822; uint8_t f823[8]; const void *f824; uint8_t f825[8]; const void *f826; uint8_t f827[8]; const void *f828; uint8_t f829[8]; const void *f830; uint8_t f831[8]; const void *f832; uint8_t f833[8]; const void *f834; uint8_t f835[8]; const void *f836; uint8_t f837[8]; const void *f838; uint8_t f839[8]; const void *f840; uint8_t f841[8]; const void *f842; uint8_t f843[8]; const void *f844; uint8_t f845[8]; const void *f846; uint8_t f847[8]; const void *f848; uint8_t f849[8]; const void *f850; uint8_t f851[8]; const void *f852; uint8_t f853[8]; const void *f854; uint8_t f855[8]; const void *f856; uint8_t f857[8]; const void *f858; uint8_t f859[8]; const void *f860; uint8_t f861[8]; const void *f862; uint8_t f863[8]; const void *f864; uint8_t f865[8]; const void *f866; uint8_t f867[8]; const void *f868; uint8_t f869[8]; const void *f870; uint8_t f871[8]; const void *f872; uint8_t f873[8]; const void *f874; uint8_t f875[8]; const void *f876; uint8_t f877[8]; const void *f878; uint8_t f879[8]; const void *f880; uint8_t f881[8]; const void *f882; uint8_t f883[8]; const void *f884; uint8_t f885[8]; const void *f886; uint8_t f887[8]; const void *f888; uint8_t f889[8]; const void *f890; uint8_t f891[8]; const void *f892; uint8_t f893[8]; const void *f894; uint8_t f895[8]; const void *f896; uint8_t f897[8]; const void *f898; uint8_t f899[8]; const void *f900; uint8_t f901[8]; const void *f902; uint8_t f903[8]; const void *f904; uint8_t f905[8]; const void *f906; uint8_t f907[8]; const void *f908; uint8_t f909[8]; const void *f910; uint8_t f911[8]; const void *f912; uint8_t f913[8]; const void *f914; uint8_t f915[8]; const void *f916; uint8_t f917[8]; const void *f918; uint8_t f919[8]; const void *f920; uint8_t f921[8]; const void *f922; uint8_t f923[8]; const void *f924; uint8_t f925[8]; const void *f926; uint8_t f927[8]; const void *f928; uint8_t f929[8]; const void *f930; uint8_t f931[8]; const void *f932; uint8_t f933[8]; const void *f934; uint8_t f935[8]; const void *f936; uint8_t f937[8]; const void *f938; uint8_t f939[8]; const void *f940; uint8_t f941[8]; const void *f942; uint8_t f943[8]; const void *f944; uint8_t f945[8]; const void *f946; uint8_t f947[8]; const void *f948; uint8_t f949[8]; const void *f950; uint8_t f951[8]; const void *f952; uint8_t f953[8]; const void *f954; uint8_t f955[8]; const void *f956; uint8_t f957[8]; const void *f958; uint8_t f959[8]; const void *f960; uint8_t f961[8]; const void *f962; uint8_t f963[8]; const void *f964; uint8_t f965[8]; const void *f966; uint8_t f967[8]; const void *f968; uint8_t f969[8]; const void *f970; uint8_t f971[8]; const void *f972; uint8_t f973[8]; const void *f974; uint8_t f975[8]; const void *f976; uint8_t f977[8]; const void *f978; uint8_t f979[8]; const void *f980; uint8_t f981[8]; const void *f982; uint8_t f983[8]; const void *f984; uint8_t f985[8]; const void *f986; uint8_t f987[8]; const void *f988; uint8_t f989[8]; const void *f990; uint8_t f991[8]; const void *f992; uint8_t f993[8]; const void *f994; uint8_t f995[8]; const void *f996; uint8_t f997[8]; const void *f998; uint8_t f999[8]; const void *f1000; uint8_t f1001[8]; const void *f1002; uint8_t f1003[8]; const void *f1004; uint8_t f1005[8]; const void *f1006; uint8_t f1007[8]; const void *f1008; uint8_t f1009[8]; const void *f1010; uint8_t f1011[8]; const void *f1012; uint8_t f1013[8]; const void *f1014; uint8_t f1015[8]; const void *f1016; uint8_t f1017[8]; const void *f1018; uint8_t f1019[8]; const void *f1020; uint8_t f1021[8]; const void *f1022; uint8_t f1023[8]; const void *f1024; uint8_t f1025[8]; const void *f1026; uint8_t f1027[8]; const void *f1028; uint8_t f1029[8]; const void *f1030; uint8_t f1031[8]; const void *f1032; uint8_t f1033[8]; const void *f1034; uint8_t f1035[8]; const void *f1036; uint8_t f1037[8]; const void *f1038; uint8_t f1039[8]; const void *f1040; uint8_t f1041[8]; const void *f1042; uint8_t f1043[8]; const void *f1044; uint8_t f1045[8]; const void *f1046; uint8_t f1047[8]; const void *f1048; uint8_t f1049[8]; const void *f1050; uint8_t f1051[8]; const void *f1052; uint8_t f1053[8]; const void *f1054; uint8_t f1055[8]; const void *f1056; uint8_t f1057[8]; const void *f1058; uint8_t f1059[8]; const void *f1060; uint8_t f1061[8]; const void *f1062; uint8_t f1063[8]; const void *f1064; uint8_t f1065[8]; const void *f1066; uint8_t f1067[8]; const void *f1068; uint8_t f1069[8]; const void *f1070; uint8_t f1071[8]; const void *f1072; uint8_t f1073[8]; const void *f1074; uint8_t f1075[8]; const void *f1076; uint8_t f1077[8]; const void *f1078; uint8_t f1079[8]; const void *f1080; uint8_t f1081[8]; const void *f1082; uint8_t f1083[8]; const void *f1084; uint8_t f1085[8]; const void *f1086; uint8_t f1087[8]; const void *f1088; uint8_t f1089[8]; const void *f1090; uint8_t f1091[8]; const void *f1092; uint8_t f1093[8]; const void *f1094; uint8_t f1095[8]; const void *f1096; uint8_t f1097[8]; const void *f1098; uint8_t f1099[8]; const void *f1100; uint8_t f1101[8]; const void *f1102; uint8_t f1103[8]; const void *f1104; uint8_t f1105[8]; const void *f1106; uint8_t f1107[8]; const void *f1108; uint8_t f1109[8]; const void *f1110; uint8_t f1111[8]; const void *f1112; uint8_t f1113[8]; const void *f1114; uint8_t f1115[8]; const void *f1116; uint8_t f1117[8]; const void *f1118; uint8_t f1119[8]; const void *f1120; uint8_t f1121[8]; const void *f1122; uint8_t f1123[8]; const void *f1124; uint8_t f1125[8]; const void *f1126; uint8_t f1127[8]; const void *f1128; uint8_t f1129[8]; const void *f1130; uint8_t f1131[8]; const void *f1132; uint8_t f1133[8]; const void *f1134; uint8_t f1135[8]; const void *f1136; uint8_t f1137[8]; const void *f1138; uint8_t f1139[8]; const void *f1140; uint8_t f1141[8]; const void *f1142; uint8_t f1143[8]; const void *f1144; uint8_t f1145[8]; const void *f1146; uint8_t f1147[8]; const void *f1148; uint8_t f1149[8]; const void *f1150; uint8_t f1151[8]; const void *f1152; uint8_t f1153[8]; const void *f1154; uint8_t f1155[8]; const void *f1156; uint8_t f1157[8]; const void *f1158; uint8_t f1159[8]; const void *f1160; uint8_t f1161[8]; const void *f1162; uint8_t f1163[8]; const void *f1164; uint8_t f1165[8]; const void *f1166; uint8_t f1167[8]; const void *f1168; uint8_t f1169[8]; const void *f1170; uint8_t f1171[8]; const void *f1172; uint8_t f1173[8]; const void *f1174; uint8_t f1175[8]; const void *f1176; uint8_t f1177[8]; const void *f1178; uint8_t f1179[8]; const void *f1180; uint8_t f1181[8]; const void *f1182; uint8_t f1183[8]; const void *f1184; uint8_t f1185[8]; const void *f1186; uint8_t f1187[8]; const void *f1188; uint8_t f1189[8]; const void *f1190; uint8_t f1191[8]; const void *f1192; uint8_t f1193[8]; const void *f1194; uint8_t f1195[8]; const void *f1196; uint8_t f1197[8]; const void *f1198; uint8_t f1199[8]; const void *f1200; uint8_t f1201[8]; const void *f1202; uint8_t f1203[8]; const void *f1204; uint8_t f1205[8]; const void *f1206; uint8_t f1207[8]; const void *f1208; uint8_t f1209[8]; const void *f1210; uint8_t f1211[8]; const void *f1212; uint8_t f1213[8]; const void *f1214; uint8_t f1215[8]; const void *f1216; uint8_t f1217[8]; const void *f1218; uint8_t f1219[8]; const void *f1220; uint8_t f1221[8]; const void *f1222; uint8_t f1223[8]; const void *f1224; uint8_t f1225[8]; const void *f1226; uint8_t f1227[8]; const void *f1228; uint8_t f1229[8]; const void *f1230; uint8_t f1231[8]; const void *f1232; uint8_t f1233[8]; const void *f1234; uint8_t f1235[8]; const void *f1236; uint8_t f1237[8]; const void *f1238; uint8_t f1239[8]; const void *f1240; uint8_t f1241[8]; const void *f1242; uint8_t f1243[8]; const void *f1244; uint8_t f1245[8]; const void *f1246; uint8_t f1247[8]; const void *f1248; uint8_t f1249[8]; const void *f1250; uint8_t f1251[8]; const void *f1252; uint8_t f1253[8]; const void *f1254; uint8_t f1255[8]; const void *f1256; uint8_t f1257[8]; const void *f1258; uint8_t f1259[8]; const void *f1260; uint8_t f1261[8]; const void *f1262; uint8_t f1263[8]; const void *f1264; uint8_t f1265[8]; const void *f1266; uint8_t f1267[8]; const void *f1268; uint8_t f1269[8]; const void *f1270; uint8_t f1271[8]; const void *f1272; uint8_t f1273[8]; const void *f1274; uint8_t f1275[8]; const void *f1276; uint8_t f1277[8]; const void *f1278; uint8_t f1279[8]; const void *f1280; uint8_t f1281[8]; const void *f1282; uint8_t f1283[8]; const void *f1284; uint8_t f1285[8]; const void *f1286; uint8_t f1287[8]; const void *f1288; uint8_t f1289[8]; const void *f1290; uint8_t f1291[8]; const void *f1292; uint8_t f1293[8]; const void *f1294; uint8_t f1295[8]; const void *f1296; uint8_t f1297[8]; const void *f1298; uint8_t f1299[8]; const void *f1300; uint8_t f1301[8]; const void *f1302; uint8_t f1303[8]; const void *f1304; uint8_t f1305[8]; const void *f1306; uint8_t f1307[8]; const void *f1308; uint8_t f1309[8]; const void *f1310; uint8_t f1311[8]; const void *f1312; uint8_t f1313[8]; const void *f1314; uint8_t f1315[8]; const void *f1316; uint8_t f1317[8]; const void *f1318; uint8_t f1319[8]; const void *f1320; uint8_t f1321[8]; const void *f1322; uint8_t f1323[8]; const void *f1324; uint8_t f1325[8]; const void *f1326; uint8_t f1327[8]; const void *f1328; uint8_t f1329[8]; const void *f1330; uint8_t f1331[8]; const void *f1332; uint8_t f1333[8]; const void *f1334; uint8_t f1335[8]; const void *f1336; uint8_t f1337[8]; const void *f1338; uint8_t f1339[8]; const void *f1340; uint8_t f1341[8]; const void *f1342; uint8_t f1343[8]; const void *f1344; uint8_t f1345[8]; const void *f1346; uint8_t f1347[8]; const void *f1348; uint8_t f1349[8]; const void *f1350; uint8_t f1351[8]; const void *f1352; uint8_t f1353[8]; const void *f1354; uint8_t f1355[8]; const void *f1356; uint8_t f1357[8]; const void *f1358; uint8_t f1359[8]; const void *f1360; uint8_t f1361[8]; const void *f1362; uint8_t f1363[8]; const void *f1364; uint8_t f1365[8]; const void *f1366; uint8_t f1367[8]; const void *f1368; uint8_t f1369[8]; const void *f1370; uint8_t f1371[8]; const void *f1372; uint8_t f1373[8]; const void *f1374; uint8_t f1375[8]; const void *f1376; uint8_t f1377[8]; const void *f1378; uint8_t f1379[8]; const void *f1380; uint8_t f1381[8]; const void *f1382; uint8_t f1383[8]; const void *f1384; uint8_t f1385[8]; const void *f1386; uint8_t f1387[8]; const void *f1388; uint8_t f1389[8]; const void *f1390; uint8_t f1391[8]; const void *f1392; uint8_t f1393[8]; const void *f1394; uint8_t f1395[8]; const void *f1396; uint8_t f1397[8]; const void *f1398; uint8_t f1399[8]; const void *f1400; uint8_t f1401[8]; const void *f1402; uint8_t f1403[8]; const void *f1404; uint8_t f1405[8]; } gm_ckfvqo3m07j_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; } gm_cq1lnrajb0n_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_crqb3tjd618_t;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0gn7sac5pt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1ci04hg3pd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3iblj1j3pp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3tfcaaorbh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4tv9qk28p1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5kh34nepbc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7a8icolhat_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7k2t6l8t96_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k86ot34s4ra_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9k1lj74uf9_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kb2msneonpt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdgvmeh732b_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keg1hjvn27h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf24ji180ne_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khf6c84743d_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kl5b02juaoa_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kljriag4lkq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km3nbdal43j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ko83jl9mb83_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpkad8jkh61_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpktp37j0o0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpo0mkmmll8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpqgfae5odv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqod1brhgue_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqte6cf091c_t;
typedef struct { const void *f0; uint8_t f1[16]; } gm_kr85ffi32os_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksdcjqjfqsj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktbnd3fuoao_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ku7kdr432ql_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kubuaggm5n7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kuj56setf23_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kupau0vprg2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvs8m9lco89_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; int32_t v1; } f1; } gm_tsoiri44d0i6q;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tsoiri44d0i6q v1; } f1; } gm_tlmjd3nndlf3r;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_tsoiri44d0i6q f0; uint8_t f1; uint8_t pe[3]; } gm_tqnlpelep1582;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsoiri44d0i6q) == 8 && _Alignof(gm_tsoiri44d0i6q) == 4 && offsetof(gm_tsoiri44d0i6q, f0) == 0 && offsetof(gm_tsoiri44d0i6q, f1) == 4, "layout of `ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; } gm_t6ok5tvcjc200;
typedef struct { gm_tftksr4op114e f0; uint8_t f1; uint8_t pe[7]; } gm_tbqli5v4up09m;
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_th2lqbo77pvsc f3; } gm_tl5cuhjfnc4cr;
_Static_assert(sizeof(gm_tlmjd3nndlf3r) == 12 && _Alignof(gm_tlmjd3nndlf3r) == 4 && offsetof(gm_tlmjd3nndlf3r, f0) == 0 && offsetof(gm_tlmjd3nndlf3r, f1) == 4, "layout of `IoError!ExitStatus`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tqnlpelep1582) == 12 && _Alignof(gm_tqnlpelep1582) == 4 && offsetof(gm_tqnlpelep1582, f0) == 0 && offsetof(gm_tqnlpelep1582, f1) == 8, "layout of `?ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tqnlpelep1582 v1; } f1; } gm_tr6norheal11n;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
typedef struct { uint32_t f0; uint32_t f1; gm_toceffb697p0u f2; } gm_tu6ladb6432hk;
_Static_assert(sizeof(gm_t6ok5tvcjc200) == 40 && _Alignof(gm_t6ok5tvcjc200) == 8 && offsetof(gm_t6ok5tvcjc200, f0) == 0 && offsetof(gm_t6ok5tvcjc200, f1) == 16, "layout of `Key`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_t6ok5tvcjc200 f1; } gm_t8scu1osgcra5;
_Static_assert(sizeof(gm_tbqli5v4up09m) == 48 && _Alignof(gm_tbqli5v4up09m) == 8 && offsetof(gm_tbqli5v4up09m, f0) == 0 && offsetof(gm_tbqli5v4up09m, f1) == 40, "layout of `?(label: string, url: string, next: usize)`");
typedef struct { gm_tl5cuhjfnc4cr f0; gm_tl874t2atnlh3 f1; uint32_t f2; uint32_t f3; uint8_t pe[4]; } gm_tfgiovingnnea;
_Static_assert(sizeof(gm_tl5cuhjfnc4cr) == 64 && _Alignof(gm_tl5cuhjfnc4cr) == 8 && offsetof(gm_tl5cuhjfnc4cr, f0) == 0 && offsetof(gm_tl5cuhjfnc4cr, f1) == 16 && offsetof(gm_tl5cuhjfnc4cr, f2) == 24 && offsetof(gm_tl5cuhjfnc4cr, f3) == 40, "layout of `Item`");
_Static_assert(sizeof(gm_tr6norheal11n) == 16 && _Alignof(gm_tr6norheal11n) == 4 && offsetof(gm_tr6norheal11n, f0) == 0 && offsetof(gm_tr6norheal11n, f1) == 4, "layout of `IoError!?ExitStatus`");
_Static_assert(sizeof(gm_tu6ladb6432hk) == 24 && _Alignof(gm_tu6ladb6432hk) == 4 && offsetof(gm_tu6ladb6432hk, f0) == 0 && offsetof(gm_tu6ladb6432hk, f1) == 4 && offsetof(gm_tu6ladb6432hk, f2) == 8, "layout of `Narrowest`");
_Static_assert(sizeof(gm_t8scu1osgcra5) == 56 && _Alignof(gm_t8scu1osgcra5) == 8 && offsetof(gm_t8scu1osgcra5, f0) == 0 && offsetof(gm_t8scu1osgcra5, f1) == 16, "layout of `Slot(Span, Hover)`");
_Static_assert(sizeof(gm_tfgiovingnnea) == 88 && _Alignof(gm_tfgiovingnnea) == 8 && offsetof(gm_tfgiovingnnea, f0) == 0 && offsetof(gm_tfgiovingnnea, f1) == 64 && offsetof(gm_tfgiovingnnea, f2) == 76 && offsetof(gm_tfgiovingnnea, f3) == 80, "layout of `LocalScope`");
struct gm_fr_declared_at_31b77n7 {
    gm_frame h;
    gm_tu6ladb6432hk l3; /* n */
    gm_closure l4; /* consider */
    gm_tfgiovingnnea l10; /* sc */
    gm_toceffb697p0u ret;
    gm_b0_1 w2;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_4n63vlt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_5cjd9cq {
    gm_frame h;
    gm_t8scu1osgcra5 l0; /* <item> */
    gm_t8scu1osgcra5 l1; /* kv */
    gm_b0_1 ret;
};
struct gm_fr_for_body_nn16jt1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_link_ihkl4vd {
    gm_frame h;
    gm_tbqli5v4up09m ret;
    gm_b0_1 w0;
};
struct gm_fr_member_names_17el54k {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
    gm_b0_1 w0;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
gm_t3mf58gv9kf3n gm_dt3vv13rje3f_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3vv13rje3f_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_t62ebbi2i5rkd gm_dt48fi57divu_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, const void * a2);
gm_thf5kr0is9u9i gm_dt48fi57divu_1(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_b0_1 gm_dt48fi57divu_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
void gm_dt48fi57divu_3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_tlmjd3nndlf3r gm_dt48fi57divu_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_tr6norheal11n gm_dt48fi57divu_5(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_ttln0d0hd70en gm_dt48fi57divu_6(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1jubeck(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4n63vlt(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4t65pq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cjd9cq(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bqaplsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_kocuepv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_pu3gp6f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_space_2e014ui(uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
extern const uint8_t gm_c00a8blamb0[7] __attribute__((aligned(1)));
extern const uint8_t gm_c010t14t24f[17] __attribute__((aligned(1)));
extern const uint8_t gm_c01294bi8m3[18] __attribute__((aligned(1)));
extern const uint8_t gm_c01gaoqh55o[11] __attribute__((aligned(1)));
extern const uint8_t gm_c02nsirf6no[16] __attribute__((aligned(1)));
extern const uint8_t gm_c08nj74isec[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0ddi5g0pl4[10] __attribute__((aligned(1)));
extern const uint8_t gm_c0fmsmsmlcj[6] __attribute__((aligned(1)));
extern const uint8_t gm_c0hanc97390[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0je7j0h71o[23] __attribute__((aligned(1)));
extern const uint8_t gm_c0mhpnd4096[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0nlmt7bcdk[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0o23vmanv5[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0o2jo1m96h[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0o97h4hho8[17] __attribute__((aligned(1)));
extern const uint8_t gm_c0pdvs4l5uo[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0qflv4jmne[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0rll553bd6[20] __attribute__((aligned(1)));
extern const uint8_t gm_c0ts7tflhuk[6] __attribute__((aligned(1)));
extern const uint8_t gm_c118f96i9gs[19] __attribute__((aligned(1)));
extern const uint8_t gm_c11rbgf33oe[17] __attribute__((aligned(1)));
extern const uint8_t gm_c19iqgl1kki[8] __attribute__((aligned(1)));
extern const uint8_t gm_c19kgiegr89[15] __attribute__((aligned(1)));
extern const uint8_t gm_c1dkvv49br2[20] __attribute__((aligned(1)));
extern const uint8_t gm_c1epc887t3g[14] __attribute__((aligned(1)));
extern const uint8_t gm_c1f0ktidbfo[14] __attribute__((aligned(1)));
extern const uint8_t gm_c1hrtm4f1jg[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1l457tltj2[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1l95kkmcok[14] __attribute__((aligned(1)));
extern const uint8_t gm_c1lbb4196og[18] __attribute__((aligned(1)));
extern const uint8_t gm_c1m49utf476[4] __attribute__((aligned(1)));
extern const uint8_t gm_c1q41poamjt[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1takashe80[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1too17li92[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1vgho7ro6a[18] __attribute__((aligned(1)));
extern const uint8_t gm_c214tpqcg1j[24] __attribute__((aligned(1)));
extern const uint8_t gm_c21ctqdsbeq[14] __attribute__((aligned(1)));
extern const uint8_t gm_c23m621m94o[8] __attribute__((aligned(1)));
extern const gm_c23qivcb2qk_t gm_c23qivcb2qk[1] __attribute__((aligned(8)));
extern const uint8_t gm_c23ubrpmonq[5] __attribute__((aligned(1)));
extern const uint8_t gm_c247cv1ndv3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c24itomk3n9[13] __attribute__((aligned(1)));
extern const uint8_t gm_c26r0ehtagm[7] __attribute__((aligned(1)));
extern const uint8_t gm_c27li5svuge[12] __attribute__((aligned(1)));
extern const uint8_t gm_c2a3558lfve[18] __attribute__((aligned(1)));
extern const uint8_t gm_c2bfvdl6qld[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2d4ndbjgps[12] __attribute__((aligned(1)));
extern const uint8_t gm_c2egljd9dm3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2ggh9lhb2g[16] __attribute__((aligned(1)));
extern const uint8_t gm_c2idhp480u5[24] __attribute__((aligned(1)));
extern const uint8_t gm_c2m8q0r7mt4[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2n2mlukm1i[22] __attribute__((aligned(1)));
extern const uint8_t gm_c2q42k8cm58[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2q7tqdkj1b[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2r0tn86jm1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2rgfa28ui3[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2sr4uoe243[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2t7r5i5au6[6] __attribute__((aligned(1)));
extern const uint8_t gm_c2trmq1b5s4[10] __attribute__((aligned(1)));
extern const uint8_t gm_c316d910rvf[13] __attribute__((aligned(1)));
extern const uint8_t gm_c31tednt8hd[9] __attribute__((aligned(1)));
extern const uint8_t gm_c33ebkphpmv[24] __attribute__((aligned(1)));
extern const uint8_t gm_c36ihkcguof[10] __attribute__((aligned(1)));
extern const uint8_t gm_c36slnr6ple[15] __attribute__((aligned(1)));
extern const uint8_t gm_c38364s6apt[17] __attribute__((aligned(1)));
extern const uint8_t gm_c38t245tvct[4] __attribute__((aligned(1)));
extern const uint8_t gm_c39jf5m1abr[18] __attribute__((aligned(1)));
extern const uint8_t gm_c3ag9479d9n[23] __attribute__((aligned(1)));
extern const uint8_t gm_c3ainqjenmj[14] __attribute__((aligned(1)));
extern const uint8_t gm_c3b3l64v0eo[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3b66huh167[150] __attribute__((aligned(1)));
extern const uint8_t gm_c3ca1pc4tbv[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3cs1v8d695[18] __attribute__((aligned(1)));
extern const uint8_t gm_c3dk5up6qur[10] __attribute__((aligned(1)));
extern const uint8_t gm_c3drlshk5rc[15] __attribute__((aligned(1)));
extern const uint8_t gm_c3dvm7tt4f4[73] __attribute__((aligned(1)));
extern const uint8_t gm_c3ekurcro80[12] __attribute__((aligned(1)));
extern const uint8_t gm_c3fv8i3rcgk[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3gn4jgf8uc[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3h1kkjmu5v[10] __attribute__((aligned(1)));
extern const gm_c3ie6k8k763_4_t gm_c3ie6k8k763_4[1] __attribute__((aligned(8)));
extern const uint8_t gm_c3l2f88nu83[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3lbtkhgu9b[18] __attribute__((aligned(1)));
extern const uint8_t gm_c3nj06dcc71[19] __attribute__((aligned(1)));
extern const uint8_t gm_c3ntgbjqdhj[12] __attribute__((aligned(1)));
extern const uint8_t gm_c3omfqd1kq3[7] __attribute__((aligned(1)));
extern const uint8_t gm_c3pju9q9lgj[9] __attribute__((aligned(1)));
extern const uint8_t gm_c3rccbsbpqo[16] __attribute__((aligned(1)));
extern const uint8_t gm_c3tda66lp1g[14] __attribute__((aligned(1)));
extern const uint8_t gm_c3uvqrpi0r4[1] __attribute__((aligned(1)));
extern const uint8_t gm_c3vbd98g87n[11] __attribute__((aligned(1)));
extern const uint8_t gm_c40pf0fqr69[6] __attribute__((aligned(1)));
extern const uint8_t gm_c44vpl2eshr[21] __attribute__((aligned(1)));
extern const uint8_t gm_c46pkcjofv1[14] __attribute__((aligned(1)));
extern const uint8_t gm_c47l2qpded8[10] __attribute__((aligned(1)));
extern const uint8_t gm_c49k8nf35br[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4d8h2b82ul[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4dsu78uv4s[2] __attribute__((aligned(1)));
extern const uint8_t gm_c4fa4646s1t[7] __attribute__((aligned(1)));
extern const uint8_t gm_c4h83dtiv0q[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4hehfl7hgn[13] __attribute__((aligned(1)));
extern const gm_c4i68jc4bv0_t gm_c4i68jc4bv0[1] __attribute__((aligned(8)));
extern const uint8_t gm_c4l4tqvests[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4mbvod65k7[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4n5abdhdfm[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4oh7e1m47g[15] __attribute__((aligned(1)));
extern const uint8_t gm_c4oqdlpr0fi[17] __attribute__((aligned(1)));
extern const uint8_t gm_c4ostgccbmq[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4p2ptsmdc2[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4p5f35fp7m[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4sjpr49o4p[9] __attribute__((aligned(1)));
extern const uint8_t gm_c4tcbe9jban[8] __attribute__((aligned(1)));
extern const uint8_t gm_c4vc67f8s42[23] __attribute__((aligned(1)));
extern const uint8_t gm_c50ub8ggd90[11] __attribute__((aligned(1)));
extern const uint8_t gm_c51pcr09i1u[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5213rq2lqr[14] __attribute__((aligned(1)));
extern const uint8_t gm_c529l81rqfb[12] __attribute__((aligned(1)));
extern const uint8_t gm_c532i2qj49b[17] __attribute__((aligned(1)));
extern const uint8_t gm_c5412p6ojr1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c54rrtrba0i[10] __attribute__((aligned(1)));
extern const uint8_t gm_c5666olbhu1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c56aucdvsfl[2] __attribute__((aligned(1)));
extern const uint8_t gm_c56c7p6ctjo[12] __attribute__((aligned(1)));
extern const uint8_t gm_c56selsi0qu[13] __attribute__((aligned(1)));
extern const uint8_t gm_c570bgj31s2[2] __attribute__((aligned(1)));
extern const uint8_t gm_c57ng152nvu[10] __attribute__((aligned(1)));
extern const uint8_t gm_c59h4efnuab[15] __attribute__((aligned(1)));
extern const uint8_t gm_c59i30fhdc2[8] __attribute__((aligned(1)));
extern const uint8_t gm_c5c8st5d5hn[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5da3u8o8le[8] __attribute__((aligned(1)));
extern const uint8_t gm_c5ddeciv675[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5dlo0d32aa[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5ehgcl5vds[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5gkjm6q9lt[18] __attribute__((aligned(1)));
extern const uint8_t gm_c5gtp3kq0ok[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5iaghtnr5e[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5ilplv4a0u[16] __attribute__((aligned(1)));
extern const uint8_t gm_c5j2c66qu9e[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5l43506bj1[16] __attribute__((aligned(1)));
extern const uint8_t gm_c5mb92i5apa[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5ohderdh1j[8] __attribute__((aligned(1)));
extern const uint8_t gm_c5oo86p2v46[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5tgbrj8hds[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5uc9q8kcdk[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5v868sj1i8[10] __attribute__((aligned(1)));
extern const uint8_t gm_c5vlmlnthab[17] __attribute__((aligned(1)));
extern const uint8_t gm_c5vq2qb1aae[11] __attribute__((aligned(1)));
extern const uint8_t gm_c62sev3r509[1] __attribute__((aligned(1)));
extern const uint8_t gm_c62vr6k5kdo[11] __attribute__((aligned(1)));
extern const uint8_t gm_c67ajea2tgg[16] __attribute__((aligned(1)));
extern const uint8_t gm_c67otvpcf53[13] __attribute__((aligned(1)));
extern const uint8_t gm_c685d27tn1b[17] __attribute__((aligned(1)));
extern const uint8_t gm_c68irsk04ae[13] __attribute__((aligned(1)));
extern const uint8_t gm_c68khi799u0[18] __attribute__((aligned(1)));
extern const uint8_t gm_c69khji5tbg[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6a6lemm507[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6afq0o24q9[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6bb3egr3r5[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6c03jkdsr7[17] __attribute__((aligned(1)));
extern const uint8_t gm_c6djs8p00ld[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6g1mnqos4u[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6ggm2f8q54[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6hi29pptkf[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6jfcfqfgk6[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6lbmr3n42d[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6lot4mg1b6[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6lsn1tveft[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6n61r2qptc[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6o42htcqds[17] __attribute__((aligned(1)));
extern const uint8_t gm_c6oi57e8m2u[1] __attribute__((aligned(1)));
extern const uint8_t gm_c6qigh0sfdu[20] __attribute__((aligned(1)));
extern const uint8_t gm_c6qsa3g94fj[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6rhvvvl6gk[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6ruh7hosfs[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6tree4ndtq[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6u2sqpstrr[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6urv25bcat[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6vt1eiun0b[12] __attribute__((aligned(1)));
extern const uint8_t gm_c7167246mac[5] __attribute__((aligned(1)));
extern const uint8_t gm_c71kolrbm15[21] __attribute__((aligned(1)));
extern const uint8_t gm_c72rfh7n5e4[13] __attribute__((aligned(1)));
extern const uint8_t gm_c73nfhljl7i[11] __attribute__((aligned(1)));
extern const uint8_t gm_c73qmb2av7u[15] __attribute__((aligned(1)));
extern const uint8_t gm_c74e91pked3[12] __attribute__((aligned(1)));
extern const uint8_t gm_c76orec6ach[12] __attribute__((aligned(1)));
extern const uint8_t gm_c76quc0kh65[9] __attribute__((aligned(1)));
extern const uint8_t gm_c77kvmfnbcs[12] __attribute__((aligned(1)));
extern const uint8_t gm_c7819e3q58l[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7a47asc85t[10] __attribute__((aligned(1)));
extern const uint8_t gm_c7c1qq1av6h[16] __attribute__((aligned(1)));
extern const uint8_t gm_c7c79b023ph[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7dsof1p73d[20] __attribute__((aligned(1)));
extern const uint8_t gm_c7fdlite7fa[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7gbd176fal[14] __attribute__((aligned(1)));
extern const uint8_t gm_c7k2o7e3uv7[3] __attribute__((aligned(1)));
extern const uint8_t gm_c7krhje9438[21] __attribute__((aligned(1)));
extern const uint8_t gm_c7mi5hq858k[11] __attribute__((aligned(1)));
extern const uint8_t gm_c7mipt6om3j[14] __attribute__((aligned(1)));
extern const uint8_t gm_c7odinffad0[15] __attribute__((aligned(1)));
extern const uint8_t gm_c7rk3hjaohl[10] __attribute__((aligned(1)));
extern const uint8_t gm_c7rq3rui6bn[15] __attribute__((aligned(1)));
extern const uint8_t gm_c7s7ihkh2sc[14] __attribute__((aligned(1)));
extern const uint8_t gm_c7t98pmqev9[13] __attribute__((aligned(1)));
extern const uint8_t gm_c80uq9p7h68[21] __attribute__((aligned(1)));
extern const uint8_t gm_c80uuh31brb[8] __attribute__((aligned(1)));
extern const uint8_t gm_c80vmag7l8u[9] __attribute__((aligned(1)));
extern const uint8_t gm_c822q9jok97[11] __attribute__((aligned(1)));
extern const uint8_t gm_c85q73mq49r[7] __attribute__((aligned(1)));
extern const uint8_t gm_c87t31li0j9[17] __attribute__((aligned(1)));
extern const uint8_t gm_c8843867g3h[15] __attribute__((aligned(1)));
extern const uint8_t gm_c8agociusog[16] __attribute__((aligned(1)));
extern const uint8_t gm_c8anr3qu9ks[42] __attribute__((aligned(1)));
extern const uint8_t gm_c8c9mkfb6kh[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8eeuhjs5cm[17] __attribute__((aligned(1)));
extern const uint8_t gm_c8f8cfi7kos[16] __attribute__((aligned(1)));
extern const uint8_t gm_c8fvd3tv1fs[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8g25ougq82[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8h2j76ib2q[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8ki2tjrrgn[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8lries3c2a[1523] __attribute__((aligned(1)));
extern const uint8_t gm_c8n2snqh7oa[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8q3u6laa0v[15] __attribute__((aligned(1)));
extern const uint8_t gm_c8q3ufmgi1g[9] __attribute__((aligned(1)));
extern const uint8_t gm_c8src9a6h03[15] __attribute__((aligned(1)));
extern const gm_c8tck9qi6pl_t gm_c8tck9qi6pl[1] __attribute__((aligned(8)));
extern const uint8_t gm_c9095c4ki15[13] __attribute__((aligned(1)));
extern const uint8_t gm_c90nlp6169j[1] __attribute__((aligned(1)));
extern const uint8_t gm_c92jm9f2sd4[8] __attribute__((aligned(1)));
extern const uint8_t gm_c93ej5uj8iv[23] __attribute__((aligned(1)));
extern const uint8_t gm_c93hndr3lm9[19] __attribute__((aligned(1)));
extern const uint8_t gm_c94hplnact9[10] __attribute__((aligned(1)));
extern const uint8_t gm_c94kuj84e8v[11] __attribute__((aligned(1)));
extern const uint8_t gm_c95j94987jh[13] __attribute__((aligned(1)));
extern const uint8_t gm_c95ouchelvf[14] __attribute__((aligned(1)));
extern const uint8_t gm_c99s63cmo2h[11] __attribute__((aligned(1)));
extern const uint8_t gm_c99virc36br[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9ca6n98r8v[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9cjsplcmht[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9dc3qjas9o[14] __attribute__((aligned(1)));
extern const uint8_t gm_c9ev6kdepto[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9fg76qu23u[11] __attribute__((aligned(1)));
extern const uint8_t gm_c9gh87nt0vm[6] __attribute__((aligned(1)));
extern const uint8_t gm_c9h4ma03bqb[7] __attribute__((aligned(1)));
extern const uint8_t gm_c9jc18grrgf[6] __attribute__((aligned(1)));
extern const uint8_t gm_c9q8ttc5mna[22] __attribute__((aligned(1)));
extern const uint8_t gm_c9roadi5s37[18] __attribute__((aligned(1)));
extern const uint8_t gm_c9sava4p9nk[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9smt58mcql[5] __attribute__((aligned(1)));
extern const uint8_t gm_c9u9j58cjg2[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9v02slbeen[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9vrhgiqp2q[14] __attribute__((aligned(1)));
extern const uint8_t gm_c9vtlq5nq7n[17] __attribute__((aligned(1)));
extern const uint8_t gm_ca00lbkq8a6[39] __attribute__((aligned(1)));
extern const uint8_t gm_ca20oine29q[15] __attribute__((aligned(1)));
extern const uint8_t gm_ca5hg9un8dg[11] __attribute__((aligned(1)));
extern const uint8_t gm_ca5hq7kj40a[13] __attribute__((aligned(1)));
extern const uint8_t gm_ca6vkq8794v[14] __attribute__((aligned(1)));
extern const uint8_t gm_ca72kkkhsd1[61] __attribute__((aligned(1)));
extern const uint8_t gm_ca88ugosa2n[12] __attribute__((aligned(1)));
extern const uint8_t gm_ca9bcg6961o[16] __attribute__((aligned(16)));
extern const uint8_t gm_ca9q9j15j0a[13] __attribute__((aligned(1)));
extern const uint8_t gm_ca9rshkcbaf[17] __attribute__((aligned(1)));
extern const uint8_t gm_caahfgdch1d[14] __attribute__((aligned(1)));
extern const uint8_t gm_cac969a2r7a[9] __attribute__((aligned(1)));
extern const uint8_t gm_cada944hsg8[22] __attribute__((aligned(1)));
extern const uint8_t gm_cadd3g30kfq[7] __attribute__((aligned(1)));
extern const uint8_t gm_caefpmpmgmm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cag3sdv82dh[12] __attribute__((aligned(1)));
extern const uint8_t gm_cai8do5nnos[12] __attribute__((aligned(1)));
extern const uint8_t gm_cajk3s3mi9b[16] __attribute__((aligned(1)));
extern const uint8_t gm_cakltu0lsek[21] __attribute__((aligned(1)));
extern const uint8_t gm_calr4n8rba7[16] __attribute__((aligned(1)));
extern const uint8_t gm_cam8uu0f2q1[21] __attribute__((aligned(1)));
extern const uint8_t gm_camecpif0d4[10] __attribute__((aligned(1)));
extern const uint8_t gm_can6n7m9ha1[20] __attribute__((aligned(1)));
extern const uint8_t gm_caon1pv8a1b[7] __attribute__((aligned(1)));
extern const uint8_t gm_cap4f9ct4qi[16] __attribute__((aligned(1)));
extern const uint8_t gm_capkbpuc2s9[13] __attribute__((aligned(1)));
extern const uint8_t gm_carb0565if5[13] __attribute__((aligned(1)));
extern const uint8_t gm_carcsp4r6p4[18] __attribute__((aligned(1)));
extern const uint8_t gm_casj8gs3seh[12] __attribute__((aligned(1)));
extern const uint8_t gm_cathcun9ose[9] __attribute__((aligned(1)));
extern const uint8_t gm_catmsfmll4e[13] __attribute__((aligned(1)));
extern const uint8_t gm_cau90knh246[12] __attribute__((aligned(1)));
extern const uint8_t gm_caubdu4i5t4[11] __attribute__((aligned(1)));
extern const uint8_t gm_cb6kl20ga9m[15] __attribute__((aligned(1)));
extern const uint8_t gm_cbd4ft7knaf[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbfgd8gq72d[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbfjmqap4gq[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbh36bgfnar[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbhjt2ahfk9[12] __attribute__((aligned(1)));
extern const uint8_t gm_cbjgoep279q[12] __attribute__((aligned(1)));
extern const uint8_t gm_cbkg1oq7b4o[24] __attribute__((aligned(1)));
extern const uint8_t gm_cbmt55lnm7v[22] __attribute__((aligned(1)));
extern const uint8_t gm_cbmtc80mjf6[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbndmmsnkgh[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbph08khm40[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbpnb80vvaq[20] __attribute__((aligned(1)));
extern const uint8_t gm_cbra4jcgpgo[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbsonm6fi5k[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbt4cum8ogi[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbt7geuvcis[3] __attribute__((aligned(1)));
extern const uint8_t gm_cbtj5j70otp[11] __attribute__((aligned(1)));
extern const uint8_t gm_cburnd2a4ro[12] __attribute__((aligned(1)));
extern const uint8_t gm_cbv02qcis58[10] __attribute__((aligned(1)));
extern const uint8_t gm_cc0dlqg8k94[10] __attribute__((aligned(1)));
extern const uint8_t gm_cc1iltmfemi[15] __attribute__((aligned(1)));
extern const uint8_t gm_cc3jurcbm0e[22] __attribute__((aligned(1)));
extern const uint8_t gm_cc4op582unb[15] __attribute__((aligned(1)));
extern const uint8_t gm_cc689p8vi5a[17] __attribute__((aligned(1)));
extern const uint8_t gm_cc7ltkgnetv[11] __attribute__((aligned(1)));
extern const uint8_t gm_cc8hcbtr944[12] __attribute__((aligned(1)));
extern const uint8_t gm_cccmkhmlels[9] __attribute__((aligned(1)));
extern const uint8_t gm_ccdl21t965b[16] __attribute__((aligned(1)));
extern const uint8_t gm_ccdv6d4b72v[22] __attribute__((aligned(1)));
extern const uint8_t gm_ccea1cu3evr[8] __attribute__((aligned(1)));
extern const uint8_t gm_ccet15eruv9[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccgku84rt4a[6] __attribute__((aligned(1)));
extern const uint8_t gm_cch8089nqrk[9] __attribute__((aligned(1)));
extern const uint8_t gm_ccifdahc2t8[12] __attribute__((aligned(1)));
extern const uint8_t gm_ccjcvpnmd3h[15] __attribute__((aligned(1)));
extern const uint8_t gm_cco09somcsn[11] __attribute__((aligned(1)));
extern const uint8_t gm_ccoig855u6k[12] __attribute__((aligned(1)));
extern const uint8_t gm_ccq9j9bc9vq[12] __attribute__((aligned(1)));
extern const uint8_t gm_ccvd6nn89vj[7] __attribute__((aligned(1)));
extern const uint8_t gm_ccvv8ldejmt[11] __attribute__((aligned(1)));
extern const uint8_t gm_cd0ooam1481[16] __attribute__((aligned(1)));
extern const uint8_t gm_cd12bm8ugbu[13] __attribute__((aligned(1)));
extern const uint8_t gm_cd1b3a15hr3[8] __attribute__((aligned(1)));
extern const uint8_t gm_cd2sjgica1b[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd36v3hiaml[7] __attribute__((aligned(1)));
extern const uint8_t gm_cd3pr91v86j[20] __attribute__((aligned(1)));
extern const uint8_t gm_cd4ia57jnps[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd4r2pn6h58[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd52rud9bb3[18] __attribute__((aligned(1)));
extern const uint8_t gm_cd85grtbm3j[14] __attribute__((aligned(1)));
extern const uint8_t gm_cd9jlt4lbo4[22] __attribute__((aligned(1)));
extern const uint8_t gm_cdclotvf5uo[14] __attribute__((aligned(1)));
extern const uint8_t gm_cddttd9did1[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdedq8vcjl7[7] __attribute__((aligned(1)));
extern const uint8_t gm_cdfei2gf9ft[9] __attribute__((aligned(1)));
extern const gm_cdgbrlsjvrb_t gm_cdgbrlsjvrb[1] __attribute__((aligned(8)));
extern const uint8_t gm_cdh6spsokkg[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdid4acqdo8[10] __attribute__((aligned(1)));
extern const uint8_t gm_cdj0unvh1bb[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdj6gl8a3dh[22] __attribute__((aligned(1)));
extern const uint8_t gm_cdk2l260p1q[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdmjoiku6kf[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdogos0tdvd[20] __attribute__((aligned(1)));
extern const uint8_t gm_cdq4077g2jv[18] __attribute__((aligned(1)));
extern const uint8_t gm_cdv8dgptf9p[12] __attribute__((aligned(1)));
extern const uint8_t gm_cdverrur9p8[13] __attribute__((aligned(1)));
extern const uint8_t gm_ce0fdpv8u5n[14] __attribute__((aligned(1)));
extern const uint8_t gm_ce2okrphmeg[13] __attribute__((aligned(1)));
extern const uint8_t gm_ce8j7k5qeii[15] __attribute__((aligned(1)));
extern const uint8_t gm_ce9ti5sap45[12] __attribute__((aligned(1)));
extern const uint8_t gm_cea6ppkme5l[15] __attribute__((aligned(1)));
extern const uint8_t gm_cean3bi9rdh[14] __attribute__((aligned(1)));
extern const uint8_t gm_ced26tlh2d3[12] __attribute__((aligned(1)));
extern const uint8_t gm_cege1ubo1vc[9] __attribute__((aligned(1)));
extern const uint8_t gm_ceh9f3gl1tg[10] __attribute__((aligned(1)));
extern const uint8_t gm_cehlvei7v8n[11] __attribute__((aligned(1)));
extern const uint8_t gm_cei468u5amr[11] __attribute__((aligned(1)));
extern const uint8_t gm_ceim74j0q1v[12] __attribute__((aligned(1)));
extern const uint8_t gm_cejrd7nu75t[67] __attribute__((aligned(1)));
extern const uint8_t gm_celck9r0l4s[9] __attribute__((aligned(1)));
extern const uint8_t gm_celsg2idnv3[15] __attribute__((aligned(1)));
extern const uint8_t gm_cenhqa15os4[15] __attribute__((aligned(1)));
extern const uint8_t gm_cermksdj4jf[14] __attribute__((aligned(1)));
extern const uint8_t gm_cerrri6f2lo[14] __attribute__((aligned(1)));
extern const uint8_t gm_cesm14gq4bu[7] __attribute__((aligned(1)));
extern const uint8_t gm_ceuforcgppl[10] __attribute__((aligned(1)));
extern const uint8_t gm_cevrricth6f[12] __attribute__((aligned(1)));
extern const uint8_t gm_cf3cgsll1q5[19] __attribute__((aligned(1)));
extern const uint8_t gm_cf3ra0e1625[10] __attribute__((aligned(1)));
extern const uint8_t gm_cf3s11a39du[10] __attribute__((aligned(1)));
extern const uint8_t gm_cf43he6s9c4[3] __attribute__((aligned(1)));
extern const uint8_t gm_cf476595fq7[8] __attribute__((aligned(1)));
extern const uint8_t gm_cf5cqgo8lpm[17] __attribute__((aligned(1)));
extern const uint8_t gm_cf6f75ea3k4[11] __attribute__((aligned(1)));
extern const uint8_t gm_cf7jbph8h06[13] __attribute__((aligned(1)));
extern const uint8_t gm_cf8rlg1sffj[14] __attribute__((aligned(1)));
extern const uint8_t gm_cf963n3et3b[12] __attribute__((aligned(1)));
extern const uint8_t gm_cf9o2sjs7nu[11] __attribute__((aligned(1)));
extern const uint8_t gm_cfa76gofdfm[20] __attribute__((aligned(1)));
extern const uint8_t gm_cfcdd2dpdv5[10] __attribute__((aligned(1)));
extern const uint8_t gm_cfflhsldei7[20] __attribute__((aligned(1)));
extern const uint8_t gm_cffvn27h3lg[16] __attribute__((aligned(1)));
extern const uint8_t gm_cfj2cvp0vvo[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfjps1i0pnl[6] __attribute__((aligned(1)));
extern const uint8_t gm_cfkdv4opd7v[12] __attribute__((aligned(1)));
extern const uint8_t gm_cfo4boe4fnj[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfp9mo6drjd[9] __attribute__((aligned(1)));
extern const uint8_t gm_cfqgthsghmv[10] __attribute__((aligned(1)));
extern const uint8_t gm_cfr4cv5hq4p[13] __attribute__((aligned(1)));
extern const uint8_t gm_cfsauf9t7k5[10] __attribute__((aligned(1)));
extern const uint8_t gm_cftccdhogk8[11] __attribute__((aligned(1)));
extern const uint8_t gm_cg06759nc5d[11] __attribute__((aligned(1)));
extern const uint8_t gm_cg0lhv0lo6t[10] __attribute__((aligned(1)));
extern const uint8_t gm_cg1ccptes4s[14] __attribute__((aligned(1)));
extern const uint8_t gm_cg3fqh0m5gc[10] __attribute__((aligned(1)));
extern const uint8_t gm_cg85un4er8h[9] __attribute__((aligned(1)));
extern const uint8_t gm_cg961ecpekg[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgdeo6d598g[18] __attribute__((aligned(1)));
extern const uint8_t gm_cgg416tgmls[10] __attribute__((aligned(1)));
extern const uint8_t gm_cghf5jshf9b[16] __attribute__((aligned(1)));
extern const uint8_t gm_cgi09ah2lpi[16] __attribute__((aligned(1)));
extern const uint8_t gm_cgitgsnqrjd[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgjqq4pvlse[9] __attribute__((aligned(1)));
extern const uint8_t gm_cgk2iceckd6[6] __attribute__((aligned(1)));
extern const uint8_t gm_cgmthqm4k28[4] __attribute__((aligned(1)));
extern const uint8_t gm_cgngsslplaf[13] __attribute__((aligned(1)));
extern const uint8_t gm_cgohejn0ts3[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgp6t23spcq[7] __attribute__((aligned(1)));
extern const uint8_t gm_cgq5acta3cn[7] __attribute__((aligned(1)));
extern const uint8_t gm_cgqilme3lfd[16] __attribute__((aligned(1)));
extern const uint8_t gm_cgr575a6n02[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgtp1rnh19l[7] __attribute__((aligned(1)));
extern const uint8_t gm_cgvd9dclgt2[14] __attribute__((aligned(1)));
extern const uint8_t gm_ch037afqg9e[8] __attribute__((aligned(1)));
extern const uint8_t gm_ch2s32ta74n[12] __attribute__((aligned(1)));
extern const uint8_t gm_ch2tv6khdi5[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch3r5v4a7rq[14] __attribute__((aligned(1)));
extern const uint8_t gm_ch79ufn7ic1[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch7uchkhoea[14] __attribute__((aligned(1)));
extern const uint8_t gm_chabhl0om3s[20] __attribute__((aligned(1)));
extern const uint8_t gm_chajopia355[18] __attribute__((aligned(1)));
extern const uint8_t gm_chb4pt14lo6[15] __attribute__((aligned(1)));
extern const uint8_t gm_chcoqf48huj[1] __attribute__((aligned(1)));
extern const uint8_t gm_chdh1lijjjk[10] __attribute__((aligned(1)));
extern const uint8_t gm_cheq46upqe5[15] __attribute__((aligned(1)));
extern const uint8_t gm_chha0770svm[17] __attribute__((aligned(1)));
extern const uint8_t gm_chhkgqan6t7[12] __attribute__((aligned(1)));
extern const uint8_t gm_chjtn114psk[16] __attribute__((aligned(1)));
extern const uint8_t gm_chk3efrbh24[14] __attribute__((aligned(1)));
extern const uint8_t gm_chlumic9hlb[15] __attribute__((aligned(1)));
extern const uint8_t gm_chm7lo6b629[11] __attribute__((aligned(1)));
extern const uint8_t gm_cho6ejl6tqn[22] __attribute__((aligned(1)));
extern const uint8_t gm_chomfaepalv[9] __attribute__((aligned(1)));
extern const uint8_t gm_chonsqr4pev[18] __attribute__((aligned(1)));
extern const uint8_t gm_chpr2ket4m3[12] __attribute__((aligned(1)));
extern const uint8_t gm_chqeivd79nn[7] __attribute__((aligned(1)));
extern const uint8_t gm_chs8g9dltmm[12] __attribute__((aligned(1)));
extern const uint8_t gm_chsleolm0d9[15] __attribute__((aligned(1)));
extern const uint8_t gm_chte96lluql[7] __attribute__((aligned(1)));
extern const uint8_t gm_chtvo36v3s2[12] __attribute__((aligned(1)));
extern const uint8_t gm_chv15e68ber[13] __attribute__((aligned(1)));
extern const uint8_t gm_chvcqtskbjs[15] __attribute__((aligned(1)));
extern const uint8_t gm_chvjmfm3iid[11] __attribute__((aligned(1)));
extern const uint8_t gm_chvsqra7fuf[19] __attribute__((aligned(1)));
extern const uint8_t gm_chvvcj7hrn4[20] __attribute__((aligned(1)));
extern const uint8_t gm_chvvo2jbclb[15] __attribute__((aligned(1)));
extern const uint8_t gm_ci0m8pkfv0i[5] __attribute__((aligned(1)));
extern const uint8_t gm_ci1tbf4mqte[17] __attribute__((aligned(1)));
extern const uint8_t gm_ci2q1n4vjkr[18] __attribute__((aligned(1)));
extern const uint8_t gm_ci5dfpamvrk[5] __attribute__((aligned(1)));
extern const uint8_t gm_ci5ih9imad3[13] __attribute__((aligned(1)));
extern const uint8_t gm_ci7l5qvf9jm[9] __attribute__((aligned(1)));
extern const uint8_t gm_ci7smde2j2g[18] __attribute__((aligned(1)));
extern const uint8_t gm_cibj24dglm2[5] __attribute__((aligned(1)));
extern const uint8_t gm_cickc92n19b[15] __attribute__((aligned(1)));
extern const uint8_t gm_cidnm84ug7d[8] __attribute__((aligned(1)));
extern const uint8_t gm_cie17hi13a7[4] __attribute__((aligned(1)));
extern const uint8_t gm_ciel6i9i2bh[8] __attribute__((aligned(1)));
extern const uint8_t gm_cif8584u5ji[17] __attribute__((aligned(1)));
extern const uint8_t gm_cifsca3jl1p[13] __attribute__((aligned(1)));
extern const uint8_t gm_cigp0jprljt[16] __attribute__((aligned(1)));
extern const uint8_t gm_cih80n9cnp6[12] __attribute__((aligned(1)));
extern const uint8_t gm_cihuefdrj5t[14] __attribute__((aligned(1)));
extern const uint8_t gm_cilk3mneeq4[14] __attribute__((aligned(1)));
extern const uint8_t gm_cinevnpr3dq[13] __attribute__((aligned(1)));
extern const uint8_t gm_cipv60gsurt[10] __attribute__((aligned(1)));
extern const uint8_t gm_ciqn7ufpaql[12] __attribute__((aligned(1)));
extern const uint8_t gm_cir6vfjt2vb[15] __attribute__((aligned(1)));
extern const uint8_t gm_ciu45kni1pf[15] __attribute__((aligned(1)));
extern const uint8_t gm_cj2fjrqtt2d[18] __attribute__((aligned(1)));
extern const uint8_t gm_cj5g6mvddqu[16] __attribute__((aligned(1)));
extern const uint8_t gm_cj5pv013bpf[7] __attribute__((aligned(1)));
extern const uint8_t gm_cj95f2ogavl[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj9u7mka3ki[13] __attribute__((aligned(1)));
extern const uint8_t gm_cja4mt9jles[17] __attribute__((aligned(1)));
extern const uint8_t gm_cjb7lp8gtq5[6] __attribute__((aligned(1)));
extern const uint8_t gm_cjbgkiat475[11] __attribute__((aligned(1)));
extern const uint8_t gm_cjcccc291m9[11] __attribute__((aligned(1)));
extern const uint8_t gm_cjepp7s1ddq[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjfbihfba63[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjfsrmb8vv8[24] __attribute__((aligned(1)));
extern const uint8_t gm_cjgbo7pf7l2[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjj0aquhl79[10] __attribute__((aligned(1)));
extern const uint8_t gm_cjn1aaeqc06[7] __attribute__((aligned(1)));
extern const uint8_t gm_cjohcd31avk[90] __attribute__((aligned(1)));
extern const uint8_t gm_cjph43shmcu[18] __attribute__((aligned(1)));
extern const uint8_t gm_cjqm8p7a9ed[16] __attribute__((aligned(1)));
extern const uint8_t gm_ck08ah4v6p4[16] __attribute__((aligned(1)));
extern const uint8_t gm_ck26cld2a0p[15] __attribute__((aligned(1)));
extern const uint8_t gm_ck2g8949psr[9] __attribute__((aligned(1)));
extern const uint8_t gm_ck65j1jct3m[13] __attribute__((aligned(1)));
extern const uint8_t gm_ck7v81j6tat[15] __attribute__((aligned(1)));
extern const uint8_t gm_ckah6uk6dho[15] __attribute__((aligned(1)));
extern const gm_ckfvqo3m07j_t gm_ckfvqo3m07j[1] __attribute__((aligned(8)));
extern const uint8_t gm_ckgnp0bjbq2[19] __attribute__((aligned(1)));
extern const uint8_t gm_ckjf1nt83eq[15] __attribute__((aligned(1)));
extern const uint8_t gm_cknark21q5r[14] __attribute__((aligned(1)));
extern const uint8_t gm_cko5s5kbqu9[12] __attribute__((aligned(1)));
extern const uint8_t gm_ckouco586cc[14] __attribute__((aligned(1)));
extern const uint8_t gm_cktqqpmdn2s[9] __attribute__((aligned(1)));
extern const uint8_t gm_cktt0alse92[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckuj86ffv9d[13] __attribute__((aligned(1)));
extern const uint8_t gm_cl3p8kgjqv6[17] __attribute__((aligned(1)));
extern const uint8_t gm_cl3ts01hlur[13] __attribute__((aligned(1)));
extern const uint8_t gm_cl840ri8kjk[18] __attribute__((aligned(1)));
extern const uint8_t gm_cl9q3f7aq9l[14] __attribute__((aligned(1)));
extern const uint8_t gm_clbd0pj3ije[14] __attribute__((aligned(1)));
extern const uint8_t gm_clc27e4bq6n[12] __attribute__((aligned(1)));
extern const uint8_t gm_clet1lkkat5[17] __attribute__((aligned(1)));
extern const uint8_t gm_clhmokfc9ti[12] __attribute__((aligned(1)));
extern const uint8_t gm_clhor75lv3k[11] __attribute__((aligned(1)));
extern const uint8_t gm_clhvjmk6d85[14] __attribute__((aligned(1)));
extern const uint8_t gm_cli8of4ncm6[20] __attribute__((aligned(1)));
extern const uint8_t gm_cljqoacb7bf[10] __attribute__((aligned(1)));
extern const uint8_t gm_cll2dh87ktt[14] __attribute__((aligned(1)));
extern const uint8_t gm_clmtae80r8q[10] __attribute__((aligned(1)));
extern const uint8_t gm_cln48a3oluf[9] __attribute__((aligned(1)));
extern const uint8_t gm_clor2slrtet[11] __attribute__((aligned(1)));
extern const uint8_t gm_clrcqb15819[14] __attribute__((aligned(1)));
extern const uint8_t gm_clrm53haecu[13] __attribute__((aligned(1)));
extern const uint8_t gm_clsh76t6bo9[9] __attribute__((aligned(1)));
extern const uint8_t gm_clvdmrkpm51[11] __attribute__((aligned(1)));
extern const uint8_t gm_clvv31aj7md[18] __attribute__((aligned(1)));
extern const uint8_t gm_cm0j6t4jl0d[13] __attribute__((aligned(1)));
extern const uint8_t gm_cm24oivps3l[12] __attribute__((aligned(1)));
extern const uint8_t gm_cm25l2aacg5[12] __attribute__((aligned(1)));
extern const uint8_t gm_cm2uhqvlhro[19] __attribute__((aligned(1)));
extern const uint8_t gm_cm6tglrjc82[21] __attribute__((aligned(1)));
extern const uint8_t gm_cman9fsl472[14] __attribute__((aligned(1)));
extern const uint8_t gm_cmfqg33q084[11] __attribute__((aligned(1)));
extern const uint8_t gm_cmi57r0send[77] __attribute__((aligned(1)));
extern const uint8_t gm_cmj4te5hjvj[13] __attribute__((aligned(1)));
extern const uint8_t gm_cmkmcolvam5[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmlebej92ku[18] __attribute__((aligned(1)));
extern const uint8_t gm_cmot1l6hubj[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmpiulpvhp4[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmrfq817msv[19] __attribute__((aligned(1)));
extern const uint8_t gm_cmtghg3p0tb[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmtmlt088hg[16] __attribute__((aligned(1)));
extern const uint8_t gm_cn1t5riok43[10] __attribute__((aligned(1)));
extern const uint8_t gm_cn272phb9hm[17] __attribute__((aligned(1)));
extern const uint8_t gm_cn2gab3o6um[14] __attribute__((aligned(1)));
extern const uint8_t gm_cn2ii429ii4[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn2rda1ckd7[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn39aftubvb[14] __attribute__((aligned(1)));
extern const uint8_t gm_cn3m4checgk[18] __attribute__((aligned(1)));
extern const uint8_t gm_cn3osbnip2c[11] __attribute__((aligned(1)));
extern const uint8_t gm_cn45ln193e9[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn628oc7aoh[16] __attribute__((aligned(1)));
extern const uint8_t gm_cn70ctm390k[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn8uabhb7a9[23] __attribute__((aligned(1)));
extern const uint8_t gm_cn95gmhnbif[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn9fr6i9ump[10] __attribute__((aligned(1)));
extern const uint8_t gm_cncltdnrnld[8] __attribute__((aligned(1)));
extern const uint8_t gm_cne4qobdkk6[11] __attribute__((aligned(1)));
extern const uint8_t gm_cng3lt9bf9u[13] __attribute__((aligned(1)));
extern const uint8_t gm_cnhfsmfl13l[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnhhlkblj91[10] __attribute__((aligned(1)));
extern const uint8_t gm_cnlpu4psig9[14] __attribute__((aligned(1)));
extern const uint8_t gm_cnm1ug9pejq[7] __attribute__((aligned(1)));
extern const uint8_t gm_cnmmbketou1[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnndpq19cjm[10] __attribute__((aligned(1)));
extern const uint8_t gm_cnnno75lrhj[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnoktsakc6b[15] __attribute__((aligned(1)));
extern const uint8_t gm_cnp4ifehbgh[13] __attribute__((aligned(1)));
extern const uint8_t gm_cnringectn0[12] __attribute__((aligned(1)));
extern const uint8_t gm_cns7qffialb[14] __attribute__((aligned(1)));
extern const uint8_t gm_co0cbjfonfv[16] __attribute__((aligned(1)));
extern const uint8_t gm_co1touf6pvm[16] __attribute__((aligned(1)));
extern const uint8_t gm_co2h1ltlkqg[7] __attribute__((aligned(1)));
extern const uint8_t gm_co2lra7vulr[14] __attribute__((aligned(1)));
extern const uint8_t gm_co3alo3qvgf[15] __attribute__((aligned(1)));
extern const uint8_t gm_co4evu8as9k[15] __attribute__((aligned(1)));
extern const uint8_t gm_co6n7msb4g1[21] __attribute__((aligned(1)));
extern const uint8_t gm_co7i3rf4i67[14] __attribute__((aligned(1)));
extern const uint8_t gm_co7q2loskcl[17] __attribute__((aligned(1)));
extern const uint8_t gm_co91a1lg0ad[18] __attribute__((aligned(1)));
extern const uint8_t gm_co95a56cjdj[18] __attribute__((aligned(1)));
extern const uint8_t gm_cofbl9q2ue4[12] __attribute__((aligned(1)));
extern const uint8_t gm_cogcpohoor8[12] __attribute__((aligned(1)));
extern const uint8_t gm_cogshg9sb21[16] __attribute__((aligned(1)));
extern const uint8_t gm_cohiehljma6[16] __attribute__((aligned(1)));
extern const uint8_t gm_coj187khbu5[14] __attribute__((aligned(1)));
extern const uint8_t gm_cojm1vgob08[9] __attribute__((aligned(1)));
extern const uint8_t gm_con1jeeire9[18] __attribute__((aligned(1)));
extern const uint8_t gm_cop6k1giopr[15] __attribute__((aligned(1)));
extern const uint8_t gm_copmjmj8vpd[17] __attribute__((aligned(1)));
extern const uint8_t gm_coq7h3ujiak[7] __attribute__((aligned(1)));
extern const uint8_t gm_cotu7er5dhe[5] __attribute__((aligned(1)));
extern const uint8_t gm_cou05aglohc[23] __attribute__((aligned(1)));
extern const uint8_t gm_cou7r3820fq[8] __attribute__((aligned(1)));
extern const uint8_t gm_cp060cssbnf[12] __attribute__((aligned(1)));
extern const uint8_t gm_cp1dmehdtaj[12] __attribute__((aligned(1)));
extern const uint8_t gm_cp1oa1pobus[15] __attribute__((aligned(1)));
extern const uint8_t gm_cp266kbnvsf[9] __attribute__((aligned(1)));
extern const uint8_t gm_cp8396oggrg[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpaem8dtcoi[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpcptcfv352[8] __attribute__((aligned(1)));
extern const uint8_t gm_cpd1659g7v0[25] __attribute__((aligned(1)));
extern const uint8_t gm_cpdgpp3t6k9[8] __attribute__((aligned(1)));
extern const uint8_t gm_cpf61jac4qd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpgc22glj36[16] __attribute__((aligned(1)));
extern const uint8_t gm_cpgu9hj38k0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpmmcnjkqj3[4] __attribute__((aligned(1)));
extern const uint8_t gm_cpn5c1um6gc[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpq1nr110g3[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpsv485lc7v[14] __attribute__((aligned(1)));
extern const uint8_t gm_cptrt2j3dt2[7] __attribute__((aligned(1)));
extern const uint8_t gm_cpv27et0jgg[15] __attribute__((aligned(1)));
extern const uint8_t gm_cpv8q3cvu2p[12] __attribute__((aligned(1)));
extern const gm_cq1lnrajb0n_t gm_cq1lnrajb0n[1] __attribute__((aligned(8)));
extern const uint8_t gm_cq51u91psft[18] __attribute__((aligned(1)));
extern const uint8_t gm_cq62gq2r61u[15] __attribute__((aligned(1)));
extern const uint8_t gm_cq65bpponuf[15] __attribute__((aligned(1)));
extern const uint8_t gm_cq6dcqhohsu[5] __attribute__((aligned(1)));
extern const uint8_t gm_cqa2rv7n0qs[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqbek55cllf[10] __attribute__((aligned(1)));
extern const uint8_t gm_cqbudh2ptk5[9] __attribute__((aligned(1)));
extern const uint8_t gm_cqdi2a3hgin[16] __attribute__((aligned(1)));
extern const uint8_t gm_cqdsm96fqcg[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqedcc1mk23[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqfs8kit56o[7] __attribute__((aligned(1)));
extern const uint8_t gm_cqhg57kpvb6[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqjqklhkumj[18] __attribute__((aligned(1)));
extern const uint8_t gm_cqkanjom3vt[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqke6seeb9c[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqlq1ch69k9[7] __attribute__((aligned(1)));
extern const uint8_t gm_cqnhs2dhso0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqnmvk2cf4v[17] __attribute__((aligned(1)));
extern const uint8_t gm_cqns7sfhc3m[24] __attribute__((aligned(1)));
extern const uint8_t gm_cqprlc7933k[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqq2n3h8a83[19] __attribute__((aligned(1)));
extern const uint8_t gm_cqq41rfnu45[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqqk9kt7ok7[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqr6ubb00in[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqtinfgp910[13] __attribute__((aligned(1)));
extern const uint8_t gm_cquh14scu4k[9] __attribute__((aligned(1)));
extern const uint8_t gm_cquofh9gv7c[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqup8s7mmp3[10] __attribute__((aligned(1)));
extern const uint8_t gm_cqut8mgmf1n[17] __attribute__((aligned(1)));
extern const uint8_t gm_cqvq3lrkq1h[16] __attribute__((aligned(1)));
extern const uint8_t gm_cr07ni2frod[15] __attribute__((aligned(1)));
extern const uint8_t gm_cr3ib1pptua[12] __attribute__((aligned(1)));
extern const uint8_t gm_cr3lg56capm[16] __attribute__((aligned(1)));
extern const uint8_t gm_cr424mijfmn[8] __attribute__((aligned(1)));
extern const uint8_t gm_cr7f7r7qv7f[13] __attribute__((aligned(1)));
extern const uint8_t gm_cr913cake0u[15] __attribute__((aligned(1)));
extern const uint8_t gm_crb2a1magl6[10] __attribute__((aligned(1)));
extern const uint8_t gm_crc4lb9aal1[10] __attribute__((aligned(1)));
extern const uint8_t gm_crcgnu65ial[12] __attribute__((aligned(1)));
extern const uint8_t gm_crdutjkl85f[15] __attribute__((aligned(1)));
extern const uint8_t gm_crfebs6qrtr[11] __attribute__((aligned(1)));
extern const uint8_t gm_crfgij2mbkh[15] __attribute__((aligned(1)));
extern const uint8_t gm_crgae5fpah2[20] __attribute__((aligned(1)));
extern const uint8_t gm_crisf10uaru[4] __attribute__((aligned(1)));
extern const uint8_t gm_crkc0uae5js[16] __attribute__((aligned(1)));
extern const uint8_t gm_crml3lc93qp[9] __attribute__((aligned(1)));
extern const uint8_t gm_crnlbju9ivm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cro12otqfgk[12] __attribute__((aligned(1)));
extern const uint8_t gm_cro47dfv1s6[10] __attribute__((aligned(1)));
extern const gm_crqb3tjd618_t gm_crqb3tjd618[1] __attribute__((aligned(8)));
extern const uint8_t gm_crqn2hqum7t[8] __attribute__((aligned(1)));
extern const uint8_t gm_crrmco3tihr[8] __attribute__((aligned(1)));
extern const uint8_t gm_crvlpdiqjph[15] __attribute__((aligned(1)));
extern const uint8_t gm_cs0pe761s8s[12] __attribute__((aligned(1)));
extern const uint8_t gm_cs23nd4e46u[15] __attribute__((aligned(1)));
extern const uint8_t gm_cs2cvct5uet[14] __attribute__((aligned(1)));
extern const uint8_t gm_cs2vgeefngo[18] __attribute__((aligned(1)));
extern const uint8_t gm_cs62pvh522b[17] __attribute__((aligned(1)));
extern const uint8_t gm_cs6s7v639a0[14] __attribute__((aligned(1)));
extern const uint8_t gm_cs9aj092vql[7] __attribute__((aligned(1)));
extern const uint8_t gm_csbba7bag34[10] __attribute__((aligned(1)));
extern const uint8_t gm_csd3ps100do[21] __attribute__((aligned(1)));
extern const uint8_t gm_csfnukl66ru[10] __attribute__((aligned(1)));
extern const uint8_t gm_csh3nevh410[12] __attribute__((aligned(1)));
extern const uint8_t gm_cshp2ninktm[12] __attribute__((aligned(1)));
extern const uint8_t gm_csiv066n72o[12] __attribute__((aligned(1)));
extern const uint8_t gm_csk3bbmompp[17] __attribute__((aligned(1)));
extern const uint8_t gm_csm0vinaqbu[20] __attribute__((aligned(1)));
extern const uint8_t gm_csn2p6fhfp8[10] __attribute__((aligned(1)));
extern const uint8_t gm_csn4i4plhpp[13] __attribute__((aligned(1)));
extern const uint8_t gm_csntm2nble1[16] __attribute__((aligned(1)));
extern const uint8_t gm_csombk2s3b3[14] __attribute__((aligned(1)));
extern const uint8_t gm_csov9o3trgf[10] __attribute__((aligned(1)));
extern const uint8_t gm_csqft97s62s[11] __attribute__((aligned(1)));
extern const uint8_t gm_csr2183pnuk[13] __attribute__((aligned(1)));
extern const uint8_t gm_csrojomgnd9[16] __attribute__((aligned(1)));
extern const uint8_t gm_ct0eddedmbb[10] __attribute__((aligned(1)));
extern const uint8_t gm_ct1f6lcqdii[1] __attribute__((aligned(1)));
extern const uint8_t gm_ct1o6625t5m[6] __attribute__((aligned(1)));
extern const uint8_t gm_ct1qg73uin5[14] __attribute__((aligned(1)));
extern const uint8_t gm_ct2lajqjpjs[3] __attribute__((aligned(1)));
extern const uint8_t gm_ct2lqj0i8jn[112] __attribute__((aligned(1)));
extern const uint8_t gm_ct2qpf08s2e[7] __attribute__((aligned(1)));
extern const uint8_t gm_ct3on2l7i38[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct41jj7gk4g[11] __attribute__((aligned(1)));
extern const uint8_t gm_ct6am82hebl[16] __attribute__((aligned(1)));
extern const uint8_t gm_ct6jf10h35k[7] __attribute__((aligned(1)));
extern const uint8_t gm_ct6jsvcv284[16] __attribute__((aligned(1)));
extern const uint8_t gm_ct794a6ef0g[17] __attribute__((aligned(1)));
extern const uint8_t gm_ct7usa9urcc[15] __attribute__((aligned(1)));
extern const uint8_t gm_ct83omg0g7h[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct9vvt9oja7[9] __attribute__((aligned(1)));
extern const uint8_t gm_cta94eldhtr[24] __attribute__((aligned(1)));
extern const uint8_t gm_ctcdgslgumr[23] __attribute__((aligned(1)));
extern const uint8_t gm_ctdq3hor9l0[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctg7g2n68md[12] __attribute__((aligned(1)));
extern const uint8_t gm_cthjhcehb2p[13] __attribute__((aligned(1)));
extern const uint8_t gm_cthranpgifc[17] __attribute__((aligned(1)));
extern const uint8_t gm_ctj1hnov34f[11] __attribute__((aligned(1)));
extern const uint8_t gm_ctju58ku3ii[13] __attribute__((aligned(1)));
extern const uint8_t gm_ctkqof2te5d[18] __attribute__((aligned(1)));
extern const uint8_t gm_ctmi68o75hk[26] __attribute__((aligned(1)));
extern const uint8_t gm_ctn4tma3bl7[6] __attribute__((aligned(1)));
extern const uint8_t gm_ctnj115r4jp[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctnmpp4ogi4[3] __attribute__((aligned(1)));
extern const uint8_t gm_ctns1givtam[10] __attribute__((aligned(1)));
extern const uint8_t gm_ctqkr9mtaiq[11] __attribute__((aligned(1)));
extern const uint8_t gm_ctqojfo7tnc[13] __attribute__((aligned(1)));
extern const uint8_t gm_ctqvmqummpu[167] __attribute__((aligned(1)));
extern const uint8_t gm_ctra10i5avi[21] __attribute__((aligned(1)));
extern const uint8_t gm_ctt06pmhrej[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctub3224vk0[18] __attribute__((aligned(1)));
extern const uint8_t gm_cu213jmfpqn[13] __attribute__((aligned(1)));
extern const uint8_t gm_cu273dqj6od[17] __attribute__((aligned(1)));
extern const uint8_t gm_cu7be0uq9rg[17] __attribute__((aligned(1)));
extern const uint8_t gm_cu7gvpvejkj[15] __attribute__((aligned(1)));
extern const uint8_t gm_cu89i7dppn1[16] __attribute__((aligned(1)));
extern const uint8_t gm_cuai2u7ortc[19] __attribute__((aligned(1)));
extern const uint8_t gm_cubag6f94i3[14] __attribute__((aligned(1)));
extern const uint8_t gm_cubtphp3pfs[14] __attribute__((aligned(1)));
extern const uint8_t gm_cuc4nda5ras[14] __attribute__((aligned(1)));
extern const uint8_t gm_cuefkg7q250[20] __attribute__((aligned(1)));
extern const uint8_t gm_cuhq1607h6k[8] __attribute__((aligned(1)));
extern const uint8_t gm_cujfg422jn8[15] __attribute__((aligned(1)));
extern const uint8_t gm_cuk7s23am23[4] __attribute__((aligned(1)));
extern const uint8_t gm_cunfmu6n26a[19] __attribute__((aligned(1)));
extern const uint8_t gm_cuni1h6ldi5[12] __attribute__((aligned(1)));
extern const uint8_t gm_cuooja89pgd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cupa6c45942[19] __attribute__((aligned(1)));
extern const uint8_t gm_curkurnbk5d[14] __attribute__((aligned(1)));
extern const uint8_t gm_cusus037nj0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cutqqbo7hh7[5] __attribute__((aligned(1)));
extern const uint8_t gm_cuu3hl655e5[13] __attribute__((aligned(1)));
extern const uint8_t gm_cuuab1rhoba[9] __attribute__((aligned(1)));
extern const uint8_t gm_cuv6p68plgi[7] __attribute__((aligned(1)));
extern const uint8_t gm_cv07oj84h51[17] __attribute__((aligned(1)));
extern const uint8_t gm_cv0jrdf89cs[12] __attribute__((aligned(1)));
extern const uint8_t gm_cv1svsri6i5[7] __attribute__((aligned(1)));
extern const uint8_t gm_cv2erglbkbo[21] __attribute__((aligned(1)));
extern const uint8_t gm_cv2l311mdfs[13] __attribute__((aligned(1)));
extern const uint8_t gm_cv2mgovg0nv[11] __attribute__((aligned(1)));
extern const uint8_t gm_cv4uou2k7mr[18] __attribute__((aligned(1)));
extern const uint8_t gm_cv6967b591e[9] __attribute__((aligned(1)));
extern const uint8_t gm_cv74hut9bbc[9] __attribute__((aligned(1)));
extern const uint8_t gm_cv7oc9cjep0[19] __attribute__((aligned(1)));
extern const uint8_t gm_cv7qb6ojs8u[15] __attribute__((aligned(1)));
extern const uint8_t gm_cv84gnve51f[13] __attribute__((aligned(1)));
extern const uint8_t gm_cv9tu098eh9[12] __attribute__((aligned(1)));
extern const uint8_t gm_cvaongd3r16[21] __attribute__((aligned(1)));
extern const uint8_t gm_cvb9dcg0bop[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvbf9fc7i82[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvdfrgo1fs4[11] __attribute__((aligned(1)));
extern const uint8_t gm_cve3ciq86a8[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvisg4bnu9a[15] __attribute__((aligned(1)));
extern const uint8_t gm_cvkpbequ0oq[8] __attribute__((aligned(1)));
extern const uint8_t gm_cvlofh4n4fn[23] __attribute__((aligned(1)));
extern const uint8_t gm_cvm8996eie1[25] __attribute__((aligned(1)));
extern const uint8_t gm_cvmb9q9bd7u[19] __attribute__((aligned(1)));
extern const uint8_t gm_cvq6rkdn9rh[15] __attribute__((aligned(1)));
extern const uint8_t gm_cvq8l11lkba[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvr41mdgo08[21] __attribute__((aligned(1)));
extern const uint8_t gm_cvrheor6ftu[5] __attribute__((aligned(1)));
extern const uint8_t gm_cvrhs6ec0l0[12] __attribute__((aligned(1)));
extern const uint8_t gm_cvrr5rqb7pt[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvtfea3ob31[16] __attribute__((aligned(1)));
extern void *const gm_hd3vv13rje3f[];
extern void *const gm_hd48fi57divu[];
extern void *const gm_hl3eohg13ts7_sso7d0d[];
extern void *const gm_hl4b7beg3i9i[];
extern void *const gm_hl7d1ngb2j81_sso7d0d[];
extern void *const gm_hlbghss76p66_sso7d0d[];
extern void *const gm_hlfemik8j1mt[];
extern void *const gm_hlinnrcqopuj[];
extern void *const gm_hlpehub50ivd[];
extern void *const gm_hlps9tihqmhg[];
extern const gm_k0gn7sac5pt_t gm_k0gn7sac5pt[1] __attribute__((aligned(8)));
extern const gm_k1ci04hg3pd_t gm_k1ci04hg3pd[1] __attribute__((aligned(8)));
extern const gm_k3iblj1j3pp_t gm_k3iblj1j3pp[1] __attribute__((aligned(8)));
extern const gm_k3tfcaaorbh_t gm_k3tfcaaorbh[1] __attribute__((aligned(8)));
extern const gm_k4tv9qk28p1_t gm_k4tv9qk28p1[1] __attribute__((aligned(8)));
extern const gm_k5kh34nepbc_t gm_k5kh34nepbc[1] __attribute__((aligned(8)));
extern const gm_k7a8icolhat_t gm_k7a8icolhat[1] __attribute__((aligned(8)));
extern const gm_k7k2t6l8t96_t gm_k7k2t6l8t96[1] __attribute__((aligned(8)));
extern const gm_k86ot34s4ra_t gm_k86ot34s4ra[1] __attribute__((aligned(8)));
extern const gm_k9k1lj74uf9_t gm_k9k1lj74uf9[1] __attribute__((aligned(8)));
extern const gm_kb2msneonpt_t gm_kb2msneonpt[1] __attribute__((aligned(8)));
extern const gm_kdgvmeh732b_t gm_kdgvmeh732b[1] __attribute__((aligned(8)));
extern const gm_keg1hjvn27h_t gm_keg1hjvn27h[1] __attribute__((aligned(8)));
extern const gm_kf24ji180ne_t gm_kf24ji180ne[1] __attribute__((aligned(8)));
extern const gm_khf6c84743d_t gm_khf6c84743d[1] __attribute__((aligned(8)));
extern const gm_kl5b02juaoa_t gm_kl5b02juaoa[1] __attribute__((aligned(8)));
extern const gm_kljriag4lkq_t gm_kljriag4lkq[1] __attribute__((aligned(8)));
extern const gm_km3nbdal43j_t gm_km3nbdal43j[1] __attribute__((aligned(8)));
extern const gm_ko83jl9mb83_t gm_ko83jl9mb83[1] __attribute__((aligned(8)));
extern const gm_kpkad8jkh61_t gm_kpkad8jkh61[1] __attribute__((aligned(8)));
extern const gm_kpktp37j0o0_t gm_kpktp37j0o0[1] __attribute__((aligned(8)));
extern const gm_kpo0mkmmll8_t gm_kpo0mkmmll8[1] __attribute__((aligned(8)));
extern const gm_kpqgfae5odv_t gm_kpqgfae5odv[1] __attribute__((aligned(8)));
extern const gm_kqod1brhgue_t gm_kqod1brhgue[1] __attribute__((aligned(8)));
extern const gm_kqte6cf091c_t gm_kqte6cf091c[1] __attribute__((aligned(8)));
extern const gm_kr85ffi32os_t gm_kr85ffi32os[1] __attribute__((aligned(8)));
extern const gm_ksdcjqjfqsj_t gm_ksdcjqjfqsj[1] __attribute__((aligned(8)));
extern const gm_ktbnd3fuoao_t gm_ktbnd3fuoao[1] __attribute__((aligned(8)));
extern const gm_ku7kdr432ql_t gm_ku7kdr432ql[1] __attribute__((aligned(8)));
extern const gm_kubuaggm5n7_t gm_kubuaggm5n7[1] __attribute__((aligned(8)));
extern const gm_kuj56setf23_t gm_kuj56setf23[1] __attribute__((aligned(8)));
extern const gm_kupau0vprg2_t gm_kupau0vprg2[1] __attribute__((aligned(8)));
extern const gm_kvs8m9lco89_t gm_kvs8m9lco89[1] __attribute__((aligned(8)));
extern const uint8_t gm_s00odc15r3q8f[16];
extern const uint8_t gm_s039kgqbmm0mv[10];
extern const uint8_t gm_s03ba7ttd9lk4[52];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s041tbii048j3[8];
extern const uint8_t gm_s06sbklusedgl[5];
extern const uint8_t gm_s08sdh8q6l3vj[49];
extern const uint8_t gm_s0c0b0t3frgo8[11];
extern const uint8_t gm_s0eemp7of8buc[3];
extern const uint8_t gm_s0eqrtq5mqb3a[16];
extern const uint8_t gm_s0ffe093dar6e[19];
extern const uint8_t gm_s0fgdcd1ggor2[18];
extern const uint8_t gm_s0iid7nkkvf30[55];
extern const uint8_t gm_s0jho24omhfui[7];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0mchol17raon[21];
extern const uint8_t gm_s0mpcnom7nq2p[47];
extern const uint8_t gm_s0mppcr6a4lgb[9];
extern const uint8_t gm_s0nf1rg04f3m5[4];
extern const uint8_t gm_s0r9vb1qh90ue[116];
extern const uint8_t gm_s0sg56e5fp4di[12];
extern const uint8_t gm_s10qn2lc8ck56[78];
extern const uint8_t gm_s174sqhpcliev[43];
extern const uint8_t gm_s19m2tlro6kap[45];
extern const uint8_t gm_s1a1820qk5dro[23];
extern const uint8_t gm_s1alpdaq78k1g[5];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1bf3a5i0lcmm[21];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1btmm2esmgsd[27];
extern const uint8_t gm_s1dmrsprfdp53[8];
extern const uint8_t gm_s1em47ck0102g[9];
extern const uint8_t gm_s1gm12po6spua[18];
extern const uint8_t gm_s1lomal6al3te[71];
extern const uint8_t gm_s1mh1dhprjqfo[19];
extern const uint8_t gm_s1qrqfh656g4q[6];
extern const uint8_t gm_s1sspofc2u3bb[37];
extern const uint8_t gm_s1tfd03l0gv6e[14];
extern const uint8_t gm_s1u0m6lm5u1su[7];
extern const uint8_t gm_s20tdu9mtc6fi[8];
extern const uint8_t gm_s227chtk543nk[56];
extern const uint8_t gm_s22cd6dihn1b9[11];
extern const uint8_t gm_s289ga0mk9fi6[20];
extern const uint8_t gm_s2buj1uhvd9a3[12];
extern const uint8_t gm_s2c267emk2nni[6];
extern const uint8_t gm_s2c5ns5u9qs90[35];
extern const uint8_t gm_s2cartb32o2of[10];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2dr5fk8djior[58];
extern const uint8_t gm_s2gc3ifijtskd[70];
extern const uint8_t gm_s2gpk5q7mg4o8[5];
extern const uint8_t gm_s2h8cr50573go[8];
extern const uint8_t gm_s2hgdf6b9d53s[5];
extern const uint8_t gm_s2igul7hf09t2[55];
extern const uint8_t gm_s2j5j1obh5p7l[6];
extern const uint8_t gm_s2jd4r04un9mn[52];
extern const uint8_t gm_s2k0lgorflgl4[11];
extern const uint8_t gm_s2k10bppjct5i[11];
extern const uint8_t gm_s2micd2hub1nf[26];
extern const uint8_t gm_s2mvbldeg43ph[9];
extern const uint8_t gm_s2n0v309tod60[70];
extern const uint8_t gm_s2n3d0ogcjggg[14];
extern const uint8_t gm_s2p0dacnmvuhi[7];
extern const uint8_t gm_s2qp8mqi0c2le[48];
extern const uint8_t gm_s2r7keqsravo0[6];
extern const uint8_t gm_s2slsngun3s7t[12];
extern const uint8_t gm_s2ttad1cg71bm[18];
extern const uint8_t gm_s2u46tincrqmv[25];
extern const uint8_t gm_s2umangg4hn1g[15];
extern const uint8_t gm_s30cnsbbn0c4o[4];
extern const uint8_t gm_s3123vvv2kgff[20];
extern const uint8_t gm_s31holt846m75[10];
extern const uint8_t gm_s34inbtnmc7ap[16];
extern const uint8_t gm_s352761194jbs[9];
extern const uint8_t gm_s35hbb2rhhdvv[33];
extern const uint8_t gm_s35ivqmhul4pa[9];
extern const uint8_t gm_s36fvj1m1sub4[3];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3dmlbstkrcdn[5];
extern const uint8_t gm_s3dov523r8ujn[53];
extern const uint8_t gm_s3e0g1895m0j9[2];
extern const uint8_t gm_s3emon0a31046[81];
extern const uint8_t gm_s3ergh2il1tjf[43];
extern const uint8_t gm_s3hersi16nhbp[34];
extern const uint8_t gm_s3i3n5bvpvmmi[16];
extern const uint8_t gm_s3i4u8njbi6bh[5];
extern const uint8_t gm_s3ijb9gbhdbib[27];
extern const uint8_t gm_s3j69epdb3egk[26];
extern const uint8_t gm_s3jjagsr07dhv[41];
extern const uint8_t gm_s3kb1co7e63ka[37];
extern const uint8_t gm_s3klpr9p78hh4[24];
extern const uint8_t gm_s3lq4s2q8ds4c[32];
extern const uint8_t gm_s3m769if3iik9[32];
extern const uint8_t gm_s3o37fp7c0sqt[15];
extern const uint8_t gm_s3o8dsbklmfsh[10];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p7j3gd0dpvd[56];
extern const uint8_t gm_s3s4n6ehcrs2b[17];
extern const uint8_t gm_s3tacjdl2ciei[13];
extern const uint8_t gm_s41047ga9d9tq[26];
extern const uint8_t gm_s416f45d95c6h[14];
extern const uint8_t gm_s41bap0m04tt9[12];
extern const uint8_t gm_s42aeamnkrchf[31];
extern const uint8_t gm_s43ls0s4m665j[57];
extern const uint8_t gm_s43sk7g92lovh[13];
extern const uint8_t gm_s45i8231l5fma[10];
extern const uint8_t gm_s465vmg9c4jq6[14];
extern const uint8_t gm_s46hd12jj0ijn[17];
extern const uint8_t gm_s46khuklhbvqd[21];
extern const uint8_t gm_s48c4rl32odjq[7];
extern const uint8_t gm_s495moo6tjeh0[20];
extern const uint8_t gm_s4a6o0t8isvlm[17];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4b7rupj9231c[111];
extern const uint8_t gm_s4div03f0lvce[12];
extern const uint8_t gm_s4er1ce378ur3[19];
extern const uint8_t gm_s4fmgp9ttvr01[21];
extern const uint8_t gm_s4ft5s33591qg[7];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4hr461ckcq5t[9];
extern const uint8_t gm_s4jglh3q4fib8[12];
extern const uint8_t gm_s4l676io35g5u[12];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4oloc6hggc50[92];
extern const uint8_t gm_s4t89div5i959[80];
extern const uint8_t gm_s4t8kk8uuclvr[27];
extern const uint8_t gm_s4vqnsfknimfg[28];
extern const uint8_t gm_s52ul4dg63jhe[11];
extern const uint8_t gm_s56n05s0kn0p9[27];
extern const uint8_t gm_s585om8jb9mop[25];
extern const uint8_t gm_s59324ebn9ll6[43];
extern const uint8_t gm_s5974q1kmorlc[52];
extern const uint8_t gm_s59st1i1tm2m1[9];
extern const uint8_t gm_s5cfou479ljhn[29];
extern const uint8_t gm_s5d58k7uql7sf[72];
extern const uint8_t gm_s5ecjs0hs1bpf[20];
extern const uint8_t gm_s5g1e6qrps9q6[19];
extern const uint8_t gm_s5irlrsnb30cc[24];
extern const uint8_t gm_s5j8t1cg2erp9[8];
extern const uint8_t gm_s5l2i6ke0df90[21];
extern const uint8_t gm_s5l9pthekhea6[8];
extern const uint8_t gm_s5m9qimbv7e8k[3];
extern const uint8_t gm_s5nt88lj0viqk[4];
extern const uint8_t gm_s5pm13tivcrur[15];
extern const uint8_t gm_s5rb1e1n8ivr7[48];
extern const uint8_t gm_s60bni5maq4df[12];
extern const uint8_t gm_s611oo9f4c9f4[63];
extern const uint8_t gm_s62t7qmf3ajh5[69];
extern const uint8_t gm_s63qpv8hba1m1[20];
extern const uint8_t gm_s63sdk1k9i999[49];
extern const uint8_t gm_s65ftmvtj458k[11];
extern const uint8_t gm_s66tm1dhbrd58[5];
extern const uint8_t gm_s6akg46qmuksa[48];
extern const uint8_t gm_s6d57grm686e3[27];
extern const uint8_t gm_s6e8s18mgu3dj[19];
extern const uint8_t gm_s6f83og3gefc1[8];
extern const uint8_t gm_s6gdvd9iv385v[6];
extern const uint8_t gm_s6hgf366ivqrg[34];
extern const uint8_t gm_s6i25barjtv55[64];
extern const uint8_t gm_s6kq1mi4s1g58[3];
extern const uint8_t gm_s6mvc5jp4o5mi[30];
extern const uint8_t gm_s6ommaq7bo382[4];
extern const uint8_t gm_s6p5i58jsib94[8];
extern const uint8_t gm_s6p6u3ogotq4f[50];
extern const uint8_t gm_s6pceda0js0g8[6];
extern const uint8_t gm_s6peoato8pau5[13];
extern const uint8_t gm_s6pilvbjelm5p[4];
extern const uint8_t gm_s6pninsjpn7qe[5];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6tjae9vapiku[109];
extern const uint8_t gm_s6unagr666v56[22];
extern const uint8_t gm_s6vl5jv0tf2n4[8];
extern const uint8_t gm_s709tdhiijp4r[78];
extern const uint8_t gm_s72c6fd4d79tp[13];
extern const uint8_t gm_s75snq6p722c8[19];
extern const uint8_t gm_s76i8mdsri6em[70];
extern const uint8_t gm_s77b0n1rvjquu[62];
extern const uint8_t gm_s782upvbe60fj[42];
extern const uint8_t gm_s786i8duem00q[27];
extern const uint8_t gm_s78m6s8sukfpa[13];
extern const uint8_t gm_s797e8kr2a9qh[14];
extern const uint8_t gm_s79m5echv69dr[14];
extern const uint8_t gm_s7atel6mqeteo[30];
extern const uint8_t gm_s7c2mvkr8kl49[35];
extern const uint8_t gm_s7cgs2v5oap5i[11];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7cu46p71mpq7[19];
extern const uint8_t gm_s7cvig9qav6l5[3];
extern const uint8_t gm_s7hkl5mqa15gm[5];
extern const uint8_t gm_s7i2mni64durc[18];
extern const uint8_t gm_s7mqv7hf4fso0[27];
extern const uint8_t gm_s7nt72u848oha[28];
extern const uint8_t gm_s7pbrplgjr4cq[11];
extern const uint8_t gm_s7vusn2lig3dp[65];
extern const uint8_t gm_s802sbfa6mtsg[27];
extern const uint8_t gm_s84smn81idetm[11];
extern const uint8_t gm_s85hqf14lbkns[8];
extern const uint8_t gm_s85m9c4pt0ikp[6];
extern const uint8_t gm_s87e746eia9j4[6];
extern const uint8_t gm_s88lqrfvhc8i3[46];
extern const uint8_t gm_s8abg3vemofr6[4];
extern const uint8_t gm_s8aj3oag1l1u0[14];
extern const uint8_t gm_s8b49h6svih4r[82];
extern const uint8_t gm_s8c8rk8g529qc[32];
extern const uint8_t gm_s8ckgohq4msba[19];
extern const uint8_t gm_s8cr606ter6p9[39];
extern const uint8_t gm_s8dbdqj1sqibj[3];
extern const uint8_t gm_s8gaig0cs2uce[19];
extern const uint8_t gm_s8i44sm1b77f2[121];
extern const uint8_t gm_s8kqvufq85h9e[77];
extern const uint8_t gm_s8m45dpj5ugr4[6];
extern const uint8_t gm_s8njmmuc1nmrr[6];
extern const uint8_t gm_s8nqtbn86t1qf[16];
extern const uint8_t gm_s8ps5ka0vnf6d[42];
extern const uint8_t gm_s8qkarceaerkr[22];
extern const uint8_t gm_s8qvuobg6jcbo[13];
extern const uint8_t gm_s8rsp9val5ful[5];
extern const uint8_t gm_s8ukphi4920cc[11];
extern const uint8_t gm_s92hgp9htn7k0[21];
extern const uint8_t gm_s930a5k4dd69o[10];
extern const uint8_t gm_s93ft79mfnlvp[10];
extern const uint8_t gm_s973ial1tqnsl[8];
extern const uint8_t gm_s99ra887gkc8u[39];
extern const uint8_t gm_s9a0n41a8i82u[4];
extern const uint8_t gm_s9c940lbo8hk3[53];
extern const uint8_t gm_s9eiod3sq367m[7];
extern const uint8_t gm_s9go9vvkpcjpd[48];
extern const uint8_t gm_s9grefqkso86a[3];
extern const uint8_t gm_s9loa14tklecu[3];
extern const uint8_t gm_s9na1al6msa27[27];
extern const uint8_t gm_s9oo6ammv0sch[17];
extern const uint8_t gm_s9p37ubghllhn[64];
extern const uint8_t gm_s9sm10qpnukk7[43];
extern const uint8_t gm_s9vag5co36u2r[18];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa08ng4iak8eo[20];
extern const uint8_t gm_sa1pcp92k3aj3[7];
extern const uint8_t gm_sa39b9bt4jpna[36];
extern const uint8_t gm_sa669t7kcvnjd[13];
extern const uint8_t gm_sa7ftmqbpnt8o[28];
extern const uint8_t gm_sa8mbp35lh2ts[84];
extern const uint8_t gm_sa9mckopi2o5a[86];
extern const uint8_t gm_sabg8jacekhg6[96];
extern const uint8_t gm_saccghshg4m96[45];
extern const uint8_t gm_sacgk36da7umf[74];
extern const uint8_t gm_sacu50km66bn7[4];
extern const uint8_t gm_saefgd8cv1aea[20];
extern const uint8_t gm_sahim4484f9l7[3];
extern const uint8_t gm_sajpbdgkjnse7[8];
extern const uint8_t gm_sal1kdi1rij5t[10];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saoa4m7dh2vl3[55];
extern const uint8_t gm_sapu6l8enc7d7[7];
extern const uint8_t gm_sauknalgur9no[11];
extern const uint8_t gm_sav0q47tkm7j2[20];
extern const uint8_t gm_savlppb39i8g6[6];
extern const uint8_t gm_sb1nc8gh4as5h[15];
extern const uint8_t gm_sb2nfo787ropg[6];
extern const uint8_t gm_sb398tg9q30m5[6];
extern const uint8_t gm_sb3c9ehk423nf[6];
extern const uint8_t gm_sb3o3ij0n2htb[5];
extern const uint8_t gm_sb455a3lakuom[60];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_sb8ag7vcv52jt[5];
extern const uint8_t gm_sb8c0irhu65ra[140];
extern const uint8_t gm_sb9ccvcdlp6nm[25];
extern const uint8_t gm_sba10rrt65cq4[7];
extern const uint8_t gm_sbe7f0bkvca75[43];
extern const uint8_t gm_sbec11r2rv4ti[23];
extern const uint8_t gm_sbg7brok07hu6[26];
extern const uint8_t gm_sbiv3c5qa6ipi[6];
extern const uint8_t gm_sbkmg1rlq4fa7[27];
extern const uint8_t gm_sbknonn2vn95b[22];
extern const uint8_t gm_sbm4560lv1lt5[25];
extern const uint8_t gm_sbolq9au959ov[24];
extern const uint8_t gm_sbr5hoe82skjn[44];
extern const uint8_t gm_sbr6d06ao5ra7[16];
extern const uint8_t gm_sbu4asq8trfta[26];
extern const uint8_t gm_sbu703qe4navl[5];
extern const uint8_t gm_sbvdvkd7bikd7[25];
extern const uint8_t gm_sbvet41ukod2k[16];
extern const uint8_t gm_sc0brfbvonphe[64];
extern const uint8_t gm_sc0mj6111f7cc[10];
extern const uint8_t gm_sc4daeflaltnv[3];
extern const uint8_t gm_sc4r4l9k6f577[3];
extern const uint8_t gm_sc5ekkhtqttfb[4];
extern const uint8_t gm_sc7jgo9oqhoja[21];
extern const uint8_t gm_sc7nhpcejp1mj[21];
extern const uint8_t gm_sc9p2e0c29ni7[29];
extern const uint8_t gm_scak4selic6pl[21];
extern const uint8_t gm_scbrbhepkh2rj[25];
extern const uint8_t gm_scd1bb5dijnis[15];
extern const uint8_t gm_sce17b5bgr106[38];
extern const uint8_t gm_scf54410fgl4j[39];
extern const uint8_t gm_scfdk5i1nqc6a[30];
extern const uint8_t gm_scfgh3fkfcf0s[14];
extern const uint8_t gm_scifaj4dn1ok5[6];
extern const uint8_t gm_scj9op1emegq8[13];
extern const uint8_t gm_sckm9p8c3os6b[12];
extern const uint8_t gm_scm3afv9qr78v[5];
extern const uint8_t gm_scmcg8350emvu[19];
extern const uint8_t gm_scn0a8pnba0ho[41];
extern const uint8_t gm_scn0pl9eq3k2k[24];
extern const uint8_t gm_scne9acm49p4h[11];
extern const uint8_t gm_scommn379heqq[14];
extern const uint8_t gm_scotq6054g01h[6];
extern const uint8_t gm_scq06n33arhgv[5];
extern const uint8_t gm_scq0i5n3f7it5[41];
extern const uint8_t gm_sct928cj9v78e[137];
extern const uint8_t gm_scvsibgrrt3sc[13];
extern const uint8_t gm_sd323o3qr3mfd[64];
extern const uint8_t gm_sd4acv3sskto5[26];
extern const uint8_t gm_sd4sd2h1n94bh[7];
extern const uint8_t gm_sd667aplubiqu[34];
extern const uint8_t gm_sd6j4u6df2sf6[13];
extern const uint8_t gm_sd6vqnf9glo8m[51];
extern const uint8_t gm_sd8o4m7695hpq[38];
extern const uint8_t gm_sd96cluvcn3lj[33];
extern const uint8_t gm_sd99er7oafmtu[17];
extern const uint8_t gm_sd9o9rh5qe8e7[11];
extern const uint8_t gm_sd9seio28rbeg[43];
extern const uint8_t gm_sda3e1h0cqfji[23];
extern const uint8_t gm_sdarhudj711nk[17];
extern const uint8_t gm_sdb0r861se9vc[6];
extern const uint8_t gm_sdbih7ptecvdq[39];
extern const uint8_t gm_sddcsk7a68f79[25];
extern const uint8_t gm_sdes3rh8ctb7v[21];
extern const uint8_t gm_sdfl2t7s13ucr[12];
extern const uint8_t gm_sdg1ovmjdibb5[6];
extern const uint8_t gm_sdh3pk0b3jsnu[67];
extern const uint8_t gm_sdi58fds59v3t[30];
extern const uint8_t gm_sdinre9qvo2vq[28];
extern const uint8_t gm_sdjk9c005ec9t[13];
extern const uint8_t gm_sdkht7hv4j4q6[32];
extern const uint8_t gm_sdmfehs5a8919[19];
extern const uint8_t gm_sdo8qcbf74mp0[7];
extern const uint8_t gm_sdo9t6m49dsco[5];
extern const uint8_t gm_sdogehgrilpeb[3];
extern const uint8_t gm_sdoqunj2i7u4o[21];
extern const uint8_t gm_sdpf7uf4ias00[24];
extern const uint8_t gm_sdqssko83l66b[28];
extern const uint8_t gm_sdtu8c7ni8ljf[20];
extern const uint8_t gm_sdvtt0l0jh9bp[10];
extern const uint8_t gm_se08n5d1gngu7[5];
extern const uint8_t gm_se0psjrtkn8ee[11];
extern const uint8_t gm_se25mtccq2mtg[42];
extern const uint8_t gm_se4r520bkfair[18];
extern const uint8_t gm_se5tulnsn3o9s[10];
extern const uint8_t gm_se64as7gfqfsc[36];
extern const uint8_t gm_se8ggmq7h9bin[35];
extern const uint8_t gm_seak3hcpfjfp2[70];
extern const uint8_t gm_seb4744hqkrro[13];
extern const uint8_t gm_sebnh3ba276b8[17];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_seeo26ergtcha[5];
extern const uint8_t gm_sefk7cselekki[3];
extern const uint8_t gm_seflbetisd1ui[3];
extern const uint8_t gm_seg7e1ca8e64l[5];
extern const uint8_t gm_segch6a5dme9u[5];
extern const uint8_t gm_segf4vgfc9qjh[78];
extern const uint8_t gm_segg9fp6ae3nr[25];
extern const uint8_t gm_segr993uh2crm[11];
extern const uint8_t gm_seh85cpcgte1u[57];
extern const uint8_t gm_seimuk2ck2a6g[38];
extern const uint8_t gm_sek5urp41gn7l[48];
extern const uint8_t gm_selnb2co583fc[6];
extern const uint8_t gm_semf7otcecc6i[5];
extern const uint8_t gm_senhrlorjabcl[3];
extern const uint8_t gm_seohfka1b0c2g[47];
extern const uint8_t gm_seojbs1tqr33k[46];
extern const uint8_t gm_seuspfuai7d1p[62];
extern const uint8_t gm_seuvbccnpe8q7[9];
extern const uint8_t gm_sev4jhp8o91jv[35];
extern const uint8_t gm_sevf8q26aov70[6];
extern const uint8_t gm_sf2lr85hprd3e[40];
extern const uint8_t gm_sf3f9da3960bu[6];
extern const uint8_t gm_sf46mekb18qm8[14];
extern const uint8_t gm_sf70uj74f828j[30];
extern const uint8_t gm_sf9ilivr4c86m[4];
extern const uint8_t gm_sf9jbfdavngmr[79];
extern const uint8_t gm_sfau4tfjh7ajf[15];
extern const uint8_t gm_sfc071avthns7[21];
extern const uint8_t gm_sfcm41q17pr37[46];
extern const uint8_t gm_sfdsiumhroipd[33];
extern const uint8_t gm_sffd375a90o1u[3];
extern const uint8_t gm_sffd7ppku35fr[10];
extern const uint8_t gm_sfg1v6bqcbbav[10];
extern const uint8_t gm_sfl0m0vifcu3m[82];
extern const uint8_t gm_sfll40jgr4opl[4];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmb8jkfrpmiv[8];
extern const uint8_t gm_sfq1ftd0939vg[7];
extern const uint8_t gm_sfq3o7cad07rv[14];
extern const uint8_t gm_sfvlma33khle8[11];
extern const uint8_t gm_sfvsgjcg86bbl[45];
extern const uint8_t gm_sg0ns322676oc[26];
extern const uint8_t gm_sg1pc6fb3gsqc[26];
extern const uint8_t gm_sg39dr0kaebm0[10];
extern const uint8_t gm_sg3dnv3iaqhkk[8];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg6b42o7q3v50[64];
extern const uint8_t gm_sg82mujgottmf[25];
extern const uint8_t gm_sg9102k54psou[16];
extern const uint8_t gm_sg91clgj6l88m[6];
extern const uint8_t gm_sg92g0je3abps[14];
extern const uint8_t gm_sg93rj30beob9[29];
extern const uint8_t gm_sgb0oed9c3voo[5];
extern const uint8_t gm_sgbc4ttaujtih[40];
extern const uint8_t gm_sgcku4bq4407l[19];
extern const uint8_t gm_sgd12614fmk3j[34];
extern const uint8_t gm_sge7ihldgqi49[20];
extern const uint8_t gm_sge9mrih5euc5[13];
extern const uint8_t gm_sgekdmqbrecpp[9];
extern const uint8_t gm_sgf1euukkdve3[14];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sggu41bl4dhcs[5];
extern const uint8_t gm_sgh9nkjgl73of[27];
extern const uint8_t gm_sgiadc3jhhq91[23];
extern const uint8_t gm_sgjp5nurn7jdm[8];
extern const uint8_t gm_sgmhc3klfmn46[5];
extern const uint8_t gm_sgmjl48sjjf69[22];
extern const uint8_t gm_sgmt0q35kl6hc[5];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgp5gt1voa0tq[12];
extern const uint8_t gm_sgpbh21omcikf[41];
extern const uint8_t gm_sgqm14lko9hkq[75];
extern const uint8_t gm_sgqs124m28gfg[7];
extern const uint8_t gm_sgrkf3bk77nul[17];
extern const uint8_t gm_sgtmc08t3k49t[42];
extern const uint8_t gm_sgukm1evmrjal[4];
extern const uint8_t gm_sgur19lpnttci[7];
extern const uint8_t gm_sh0adpq1lnkpj[40];
extern const uint8_t gm_sh0is7j09prt2[23];
extern const uint8_t gm_sh11qqm8nqu68[8];
extern const uint8_t gm_sh1mtg7vgtsom[11];
extern const uint8_t gm_sh2bu6u8oapg5[73];
extern const uint8_t gm_sh40na9qbga3l[2];
extern const uint8_t gm_sh43rpq1oqm5d[6];
extern const uint8_t gm_sh5f7b7njpj3l[6];
extern const uint8_t gm_sh60ig4u675k6[74];
extern const uint8_t gm_sh89s9kbi478a[10];
extern const uint8_t gm_sh9sks72142ms[17];
extern const uint8_t gm_sha303gigke52[10];
extern const uint8_t gm_shb921rk4rkpo[5];
extern const uint8_t gm_sheqb7b5r1kps[28];
extern const uint8_t gm_shesnhdok5fgk[55];
extern const uint8_t gm_shf0g22rjm3o7[5];
extern const uint8_t gm_shfuf0tdpqgc0[320];
extern const uint8_t gm_shhn92c601tgo[29];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shiou53sllrls[29];
extern const uint8_t gm_shl9ceh0q5tpe[6];
extern const uint8_t gm_shn8mjp9kc2n2[9];
extern const uint8_t gm_shncvaenjonsu[41];
extern const uint8_t gm_shnkfdgrsoopu[4];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_shpgcu8us1vm6[11];
extern const uint8_t gm_shpjiqltl04un[33];
extern const uint8_t gm_shqo0ddctipkm[128];
extern const uint8_t gm_shroj9d6fajb6[4];
extern const uint8_t gm_shror0skne60i[45];
extern const uint8_t gm_shv3ttlq9l359[15];
extern const uint8_t gm_shv5ofgc65v68[3];
extern const uint8_t gm_si6sr5gqkcui7[6];
extern const uint8_t gm_si864rafo584f[17];
extern const uint8_t gm_si8jv2q8d22kl[10];
extern const uint8_t gm_si8mfk78m2qdp[31];
extern const uint8_t gm_siabpto2siqmj[7];
extern const uint8_t gm_siags7ugvj6rh[12];
extern const uint8_t gm_sicq0s9qknrke[25];
extern const uint8_t gm_sidiiakhbvqqi[9];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_sigjilgl161c6[5];
extern const uint8_t gm_sigq4ahgd0l2a[64];
extern const uint8_t gm_sigup1gvr7a13[5];
extern const uint8_t gm_sih32op8ijrr6[18];
extern const uint8_t gm_siihmb4jo3dsn[125];
extern const uint8_t gm_siji3oo7ud53t[10];
extern const uint8_t gm_sijp8lh2g2ld5[34];
extern const uint8_t gm_sijpms9e3mhjg[14];
extern const uint8_t gm_sinascreuruqm[31];
extern const uint8_t gm_sinmpfqtbo9in[5];
extern const uint8_t gm_sispshg9ka3u6[9];
extern const uint8_t gm_siuacbf0blrje[9];
extern const uint8_t gm_siv8n5ojlp0dd[18];
extern const uint8_t gm_sivm2ee5886a0[8];
extern const uint8_t gm_sj2b1u1jl8sml[25];
extern const uint8_t gm_sj3latd2s2af2[5];
extern const uint8_t gm_sj49v74ko3ghf[15];
extern const uint8_t gm_sj56dkk1peu3m[54];
extern const uint8_t gm_sj5j224m4ulf9[3];
extern const uint8_t gm_sj681o4p659jv[4];
extern const uint8_t gm_sj9krj49k3580[10];
extern const uint8_t gm_sj9kuut55po7f[46];
extern const uint8_t gm_sjbjet56e96co[17];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdrosvte680q[12];
extern const uint8_t gm_sjfdnh735o7f8[5];
extern const uint8_t gm_sjg4ie5b5ufsm[8];
extern const uint8_t gm_sjgrq0dv175qo[30];
extern const uint8_t gm_sjiao13m1cclm[24];
extern const uint8_t gm_sjkj5g78lejrj[4];
extern const uint8_t gm_sjlktf1otofg9[10];
extern const uint8_t gm_sjm54r6h90i7e[63];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjojf6rrbl49u[6];
extern const uint8_t gm_sjssolp3qfpqg[7];
extern const uint8_t gm_sjtp8ip8t28uh[7];
extern const uint8_t gm_sk2dpusgkm375[22];
extern const uint8_t gm_sk3i3et1jqa7c[12];
extern const uint8_t gm_sk531tvbsm11t[44];
extern const uint8_t gm_sk721elh8ouv2[11];
extern const uint8_t gm_sk7ci1bi2fpqu[13];
extern const uint8_t gm_sk8hn2ar9njah[15];
extern const uint8_t gm_sk8r2qbdun3l0[35];
extern const uint8_t gm_sk9408n06fmt5[19];
extern const uint8_t gm_sk9at358cmauo[27];
extern const uint8_t gm_ska15gu934h1b[17];
extern const uint8_t gm_skb7ep63k2hrh[10];
extern const uint8_t gm_skbd3tdpfkbk5[24];
extern const uint8_t gm_skdgk7g9hikg0[25];
extern const uint8_t gm_skedh3k15mgd3[18];
extern const uint8_t gm_skf7p5rvjvl7f[27];
extern const uint8_t gm_skff6pclobvnu[40];
extern const uint8_t gm_skictdhaf7k5v[6];
extern const uint8_t gm_skitebsmtce1i[34];
extern const uint8_t gm_skk0hh6be703h[20];
extern const uint8_t gm_skm5ng1ir37l8[8];
extern const uint8_t gm_skmai4uvseje8[24];
extern const uint8_t gm_skmfilbqoc8lo[87];
extern const uint8_t gm_sknmobmi72noh[8];
extern const uint8_t gm_skpk7m7mpsr06[6];
extern const uint8_t gm_skvak5nkmd757[5];
extern const uint8_t gm_skvko85ql2e6c[62];
extern const uint8_t gm_sl18ijvhkhm7m[8];
extern const uint8_t gm_sl2gfi3ik4b1u[11];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl4gq9e3k2i6t[19];
extern const uint8_t gm_sl58ekc3js5bs[30];
extern const uint8_t gm_sl7d2lejmssn6[35];
extern const uint8_t gm_sl84tf4h2e7v7[29];
extern const uint8_t gm_sl8duchojv887[24];
extern const uint8_t gm_sla366gd7nphd[58];
extern const uint8_t gm_sla3unrbmgc0v[6];
extern const uint8_t gm_slacfld1shfsa[8];
extern const uint8_t gm_slb6cj7ndgvdm[6];
extern const uint8_t gm_slcgg5l8i9236[50];
extern const uint8_t gm_slfinpjh0406b[47];
extern const uint8_t gm_slfnv05vuf0b8[22];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slhllpfip1vpg[3];
extern const uint8_t gm_sli291jkgotin[31];
extern const uint8_t gm_sljdfefkkeqgn[90];
extern const uint8_t gm_sllcm1pqagh28[6];
extern const uint8_t gm_sln8fsf91t26l[12];
extern const uint8_t gm_slof5tl7m8grj[4];
extern const uint8_t gm_slogre7vmagad[35];
extern const uint8_t gm_slolcr6ikvg33[7];
extern const uint8_t gm_slpqve1dqssq0[8];
extern const uint8_t gm_slq8b0dsnkd8e[14];
extern const uint8_t gm_slr4hrkmmmk3q[7];
extern const uint8_t gm_slsa15rinti36[12];
extern const uint8_t gm_slsbknfpio6sr[9];
extern const uint8_t gm_slthebkc9alsc[16];
extern const uint8_t gm_slu92ianijdhp[7];
extern const uint8_t gm_sm3pe8sptk65k[24];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_sm7p819bg8637[13];
extern const uint8_t gm_sm9hf3bpi6vju[8];
extern const uint8_t gm_smbjf525bk9a0[20];
extern const uint8_t gm_smcv6j7b18cjr[17];
extern const uint8_t gm_smeedfgq03cpi[3];
extern const uint8_t gm_smegqdtqvvvs6[9];
extern const uint8_t gm_smfn4746f1kl7[10];
extern const uint8_t gm_smgvt83efirng[53];
extern const uint8_t gm_smh4q1ndijmcf[39];
extern const uint8_t gm_smiavg3q7ucd9[8];
extern const uint8_t gm_smlifs2umbvsq[8];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smop6ueqrddak[77];
extern const uint8_t gm_smp6ue9h98hbc[31];
extern const uint8_t gm_smpb7l3te3i8n[52];
extern const uint8_t gm_smr5ddngcjuao[19];
extern const uint8_t gm_smrla0cd2esrp[14];
extern const uint8_t gm_sn1m0t4k3vpa5[5];
extern const uint8_t gm_sn1r957vteiku[8];
extern const uint8_t gm_sn2qlgie5sklu[45];
extern const uint8_t gm_sn4e8vibva5m7[45];
extern const uint8_t gm_sn4ua1mltfudn[13];
extern const uint8_t gm_sn57vus2u1uf7[4];
extern const uint8_t gm_sn5pv7k63ni4c[11];
extern const uint8_t gm_sn5rcg6kpf9gq[36];
extern const uint8_t gm_sn8rsfehl79d6[52];
extern const uint8_t gm_sn9fg2capllh2[79];
extern const uint8_t gm_snauhge6bheis[14];
extern const uint8_t gm_sngn7trhgdnc2[43];
extern const uint8_t gm_sngug8co99ok1[26];
extern const uint8_t gm_snh2jpqenu534[17];
extern const uint8_t gm_snhr0nlm0epj5[60];
extern const uint8_t gm_snja7imrvdfb7[11];
extern const uint8_t gm_snjonc4tmu56e[21];
extern const uint8_t gm_snl0g0eaf7ift[8];
extern const uint8_t gm_snls9i3gr3n3f[41];
extern const uint8_t gm_snmuekvmng8q6[4];
extern const uint8_t gm_sno069vrt5g9q[4];
extern const uint8_t gm_snq4uaiieftl8[6];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_sns2lv549pkqt[53];
extern const uint8_t gm_snsu3jrv1dbtj[32];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snurnbocs9786[49];
extern const uint8_t gm_snvncjka7ph6m[7];
extern const uint8_t gm_so4bvja70211d[63];
extern const uint8_t gm_so4jgosh73gc1[23];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so6kuvn2nvuue[4];
extern const uint8_t gm_so78814tnt5g5[2];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_so9fl7jecsmrb[27];
extern const uint8_t gm_soa9mnl4ahjud[8];
extern const uint8_t gm_soakgb2h3g40i[4];
extern const uint8_t gm_sod98slk3vnra[20];
extern const uint8_t gm_soekcc5voj24d[18];
extern const uint8_t gm_sof77pc3u6m60[25];
extern const uint8_t gm_sog4l3h5q9oa6[84];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_soj8art8cj0h6[25];
extern const uint8_t gm_sojjfobemrapa[48];
extern const uint8_t gm_sokiqvrhumq2m[26];
extern const uint8_t gm_sokol7c4qt12p[6];
extern const uint8_t gm_solbcai20h8gs[7];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somb5c8vs83de[35];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_soohe0i8iafj3[20];
extern const uint8_t gm_soqhrfmr1feii[7];
extern const uint8_t gm_sotb03b2eqtp5[20];
extern const uint8_t gm_soulf4opjqcvv[10];
extern const uint8_t gm_sovg8lhrcqaa0[34];
extern const uint8_t gm_sovtt6julbcd8[12];
extern const uint8_t gm_sovv48653dnju[40];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp1cnbsshsv9k[18];
extern const uint8_t gm_sp2a19d61vbe0[4];
extern const uint8_t gm_sp30r3m0bk0fe[58];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp39731r4i1pk[10];
extern const uint8_t gm_sp3k6emq42nh4[10];
extern const uint8_t gm_sp3rdossibc7f[4];
extern const uint8_t gm_sp4c3k23klmlh[17];
extern const uint8_t gm_sp5lcvg691256[89];
extern const uint8_t gm_sp6v7m39nim1k[5];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp8o48ld4n4jq[24];
extern const uint8_t gm_sp8ppesjprts0[67];
extern const uint8_t gm_sp929adkqo1cd[93];
extern const uint8_t gm_spak5smc8j24b[14];
extern const uint8_t gm_spbqvmg1179vc[24];
extern const uint8_t gm_spe8t3e79vnal[7];
extern const uint8_t gm_spevct0q3cjgb[5];
extern const uint8_t gm_spf3a0kmdpgm5[6];
extern const uint8_t gm_spffvcegd6os6[6];
extern const uint8_t gm_spgdn9lqvbb1r[28];
extern const uint8_t gm_spgg3ntgofsmk[47];
extern const uint8_t gm_sphmte453j9c2[12];
extern const uint8_t gm_spiov306ab2eh[10];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spki3o9t7n682[4];
extern const uint8_t gm_spmlh93537vbl[26];
extern const uint8_t gm_spmv5l6cklh5d[18];
extern const uint8_t gm_spn4jhv77b56t[23];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spp1c7975jken[5];
extern const uint8_t gm_sppn2t3g9eo6g[24];
extern const uint8_t gm_sppohbjp90mol[3];
extern const uint8_t gm_spu2f0on5ea6g[70];
extern const uint8_t gm_spv9savsu9h0b[4];
extern const uint8_t gm_sq02q1bjdgrej[123];
extern const uint8_t gm_sq12h87ngj5nl[9];
extern const uint8_t gm_sq5khm5l62ens[37];
extern const uint8_t gm_sq68mfjf87n5h[16];
extern const uint8_t gm_sq7hosdc1dcud[25];
extern const uint8_t gm_sq8if5trt5uq0[23];
extern const uint8_t gm_sq94kuvk30n36[6];
extern const uint8_t gm_sqahda31evi4f[9];
extern const uint8_t gm_sqas1r3k72n65[51];
extern const uint8_t gm_sqci13ris3rb0[16];
extern const uint8_t gm_sqcvjnsub5bfs[53];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqg5j5mj6tkb3[77];
extern const uint8_t gm_sqhj00be09q5v[9];
extern const uint8_t gm_sqirjnd2segia[40];
extern const uint8_t gm_sqkcsn1qihjbl[41];
extern const uint8_t gm_sqks3pnobj8kr[36];
extern const uint8_t gm_sqldj8dr0j7rf[12];
extern const uint8_t gm_sqslcbfraugjg[8];
extern const uint8_t gm_sqtc9fffut4s2[13];
extern const uint8_t gm_sqtouugmg03b1[5];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr0ifp0tsc2o8[82];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr2kfei26cj64[18];
extern const uint8_t gm_sr2qa646easkn[56];
extern const uint8_t gm_sr3d1fuhp5k5v[47];
extern const uint8_t gm_sr4magk9naq4q[23];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr56mr8nmdqbt[5];
extern const uint8_t gm_sr60aeh9mn0b7[36];
extern const uint8_t gm_sr8de1o4do8v1[11];
extern const uint8_t gm_srbq5qj276c59[30];
extern const char gm_src2955num0q9tm[];
extern const char gm_src2u46tincrqmv[];
extern const char gm_src4fmgp9ttvr01[];
extern const char gm_src67rm113kplqs[];
extern const char gm_src6hq50r4rk7e6[];
extern const char gm_src8pvk8vd1qnr1[];
extern const char gm_src94heo671ss5e[];
extern const char gm_srcdl8tumkl2cie[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfde9lsgge1ld[];
extern const char gm_srcgc0h5so8ul3j[];
extern const char gm_srcj26l5irr2klh[];
extern const char gm_srck9pqpjjfjkmq[];
extern const char gm_srckfibkpt681aa[];
extern const char gm_srcn13n69hd0cht[];
extern const char gm_srcns60k96jj1mt[];
extern const char gm_srco24pprak16p4[];
extern const char gm_srco4ljquuk5d87[];
extern const char gm_srcpibhp7f8lnbf[];
extern const char gm_srcrchqfd7obmqe[];
extern const char gm_srcsk3h2du2ldnc[];
extern const uint8_t gm_srcsoo8lineh7[3];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_srefpimq1sas7[4];
extern const uint8_t gm_srk5ceapd1q08[35];
extern const uint8_t gm_srk8hgivpmv60[18];
extern const uint8_t gm_srkue5qoqvtpg[41];
extern const uint8_t gm_srn7ap14vl6bv[18];
extern const uint8_t gm_srnejjd9belbk[18];
extern const uint8_t gm_srni26bloa03c[12];
extern const uint8_t gm_srol0ktjpbtfv[58];
extern const uint8_t gm_srpjndhgomg6j[40];
extern const uint8_t gm_srq3d3uf3ufcd[16];
extern const uint8_t gm_srs4ljjaijhd2[24];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srvjd672a5cf5[12];
extern const uint8_t gm_ss3lpq4se4ir5[5];
extern const uint8_t gm_ss4e1np28qvnl[11];
extern const uint8_t gm_ss6cscjfm4jfc[11];
extern const uint8_t gm_ss77f3h3rt6l8[30];
extern const uint8_t gm_ss7fs3kpfok5g[10];
extern const uint8_t gm_ss7pu45qp7oic[6];
extern const uint8_t gm_ss7qhfi2s00na[11];
extern const uint8_t gm_ss8fufid8t1o1[32];
extern const uint8_t gm_ss8mnjves3ogt[12];
extern const uint8_t gm_ss8q42tvppqf5[79];
extern const uint8_t gm_ss8v6rf5v54r7[9];
extern const uint8_t gm_ssbpo4qatmvlq[7];
extern const uint8_t gm_ssd6k1tnvttos[15];
extern const uint8_t gm_ssd7h3tuipgq5[55];
extern const uint8_t gm_sse9uo3ffn4rj[167];
extern const uint8_t gm_sshj97ls6n4f3[18];
extern const uint8_t gm_ssittsnqegtmd[16];
extern const uint8_t gm_sskd2e48pqlgu[13];
extern const uint8_t gm_ssmuvuejgvj6b[27];
extern const uint8_t gm_ssor6j0m3frue[14];
extern const uint8_t gm_ssp6molhm7a6p[38];
extern const uint8_t gm_ssqifgr2icd6s[3];
extern const uint8_t gm_ssqnq2c6rlomr[60];
extern const uint8_t gm_ssru90kh143sf[57];
extern const uint8_t gm_st52k2850n5r5[5];
extern const uint8_t gm_st5nnur2j246q[36];
extern const uint8_t gm_st8ki5f85lc2j[13];
extern const uint8_t gm_st9n2vprlv3c1[22];
extern const uint8_t gm_sta33ql7gg6dk[46];
extern const uint8_t gm_staavgn0someg[56];
extern const uint8_t gm_stb45mimrpgat[22];
extern const uint8_t gm_stbt78k7uqc0m[24];
extern const uint8_t gm_stc3e0j0moc2h[5];
extern const uint8_t gm_stdh0kbfgj33k[9];
extern const uint8_t gm_stidgejoe9ul2[11];
extern const uint8_t gm_stj03kcg480o9[89];
extern const uint8_t gm_stk3086jlthon[31];
extern const uint8_t gm_stkadnepftc1c[35];
extern const uint8_t gm_stl5olh2jfr0d[40];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_sto6ssj6r66e3[30];
extern const uint8_t gm_stq0db711o573[15];
extern const uint8_t gm_str5hsguai1r7[34];
extern const uint8_t gm_strsld72u30ds[9];
extern const uint8_t gm_sttv1q0kesvuc[13];
extern const uint8_t gm_su0agms0tqg5k[15];
extern const uint8_t gm_su13ngtdjura3[15];
extern const uint8_t gm_su1oqg46rlg2d[10];
extern const uint8_t gm_su2eceicte7s7[6];
extern const uint8_t gm_su4chn7b84g90[14];
extern const uint8_t gm_su5mku12ctc3k[92];
extern const uint8_t gm_su7ofilkdis5t[12];
extern const uint8_t gm_su823o267lacu[103];
extern const uint8_t gm_su8dibgnmpcpa[42];
extern const uint8_t gm_su9t2v4p35eij[8];
extern const uint8_t gm_sua01pcqp9hid[29];
extern const uint8_t gm_suaek0bfou9a6[14];
extern const uint8_t gm_suctpm7bivu2g[48];
extern const uint8_t gm_sud3q9fhrtrgs[116];
extern const uint8_t gm_sudnegb3umvac[12];
extern const uint8_t gm_sudt5i80tm2k2[121];
extern const uint8_t gm_sue26fe85rntf[5];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_sueub9r3m6fh4[39];
extern const uint8_t gm_sufil5dud65av[62];
extern const uint8_t gm_suio2i7004ufh[8];
extern const uint8_t gm_sujipgkhb2fih[8];
extern const uint8_t gm_sulfrs2bmdlu2[6];
extern const uint8_t gm_sumukbecpe78i[25];
extern const uint8_t gm_suno9ilftpfht[12];
extern const uint8_t gm_suor7sr2pkoei[12];
extern const uint8_t gm_supf808555d3d[13];
extern const uint8_t gm_sus38q16nfojv[7];
extern const uint8_t gm_sut5kfu0n4de9[5];
extern const uint8_t gm_sv10m8g115ng3[59];
extern const uint8_t gm_sv3d9namfmaua[9];
extern const uint8_t gm_sv61f25m0b9gs[4];
extern const uint8_t gm_sv6lfh4csoea3[17];
extern const uint8_t gm_sv89ta651gq7u[20];
extern const uint8_t gm_svaet5ugb1fj3[22];
extern const uint8_t gm_svdi2pk0uienp[45];
extern const uint8_t gm_svegu6hi5aibp[40];
extern const uint8_t gm_svghvlr5om8a6[29];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_svjma6m3jtkda[144];
extern const uint8_t gm_svkdb6kaja59r[7];
extern const uint8_t gm_svl5ddjf64ul7[18];
extern const uint8_t gm_svm40kab1ldov[13];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svo5cmtmvr0t5[11];
extern const uint8_t gm_svqq3k9j6h1lu[8];
extern const uint8_t gm_svsegvhrrmf7h[18];
extern const uint8_t gm_svthrqc59hf0v[21];
extern const uint8_t gm_svu1o794sairm[19];
extern const uint8_t gm_svv7om4nubgua[22];
extern const uint8_t gm_svv9dg17rf923[20];
extern const uint8_t gm_svvr1nk7igqfd[7];
extern const gm_tmpl gm_tpl00rv7vuig9ur;
extern const uint32_t gm_tpl00rv7vuig9ur_i[];
extern const gm_tmpl_piece gm_tpl00rv7vuig9ur_p[];
extern const gm_spec *const gm_tpl00rv7vuig9ur_s[];
extern const gm_spec *const gm_tpl028d8ncdt3eq_s[];
extern const gm_tmpl gm_tpl05osb04qe3ad;
extern const uint32_t gm_tpl05osb04qe3ad_i[];
extern const gm_tmpl_piece gm_tpl05osb04qe3ad_p[];
extern const gm_spec *const gm_tpl05osb04qe3ad_s[];
extern const gm_tmpl gm_tpl086m1ajg247c;
extern const uint32_t gm_tpl086m1ajg247c_i[];
extern const gm_tmpl_piece gm_tpl086m1ajg247c_p[];
extern const gm_spec *const gm_tpl086m1ajg247c_s[];
extern const gm_tmpl gm_tpl0c6dqa77t4d7;
extern const uint32_t gm_tpl0c6dqa77t4d7_i[];
extern const gm_tmpl_piece gm_tpl0c6dqa77t4d7_p[];
extern const gm_spec *const gm_tpl0c6dqa77t4d7_s[];
extern const gm_tmpl_piece gm_tpl0c7sat2t7j6v_p[];
extern const gm_tmpl_piece gm_tpl0e2i60vm7gtr_p[];
extern const uint32_t gm_tpl0e9lsd9cbqaf_i[];
extern const gm_spec *const gm_tpl0elencma14kh_s[];
extern const gm_tmpl_piece gm_tpl0emlhhlpmv0s_p[];
extern const gm_spec *const gm_tpl0emlhhlpmv0s_s[];
extern const uint32_t gm_tpl0epjr4745p10_i[];
extern const gm_spec *const gm_tpl0eumfheo3vtt_s[];
extern const gm_tmpl gm_tpl0fpifsdum8e8;
extern const uint32_t gm_tpl0fpifsdum8e8_i[];
extern const gm_tmpl_piece gm_tpl0fpifsdum8e8_p[];
extern const gm_spec *const gm_tpl0fpifsdum8e8_s[];
extern const uint32_t gm_tpl0i3m534oiqrt_i[];
extern const uint32_t gm_tpl0i84pimg5s48_i[];
extern const gm_tmpl gm_tpl0lggla435q5r;
extern const uint32_t gm_tpl0lggla435q5r_i[];
extern const gm_tmpl_piece gm_tpl0lggla435q5r_p[];
extern const gm_spec *const gm_tpl0lggla435q5r_s[];
extern const gm_tmpl gm_tpl0o80ilivc5vg;
extern const uint32_t gm_tpl0o80ilivc5vg_i[];
extern const gm_tmpl_piece gm_tpl0o80ilivc5vg_p[];
extern const gm_spec *const gm_tpl0o80ilivc5vg_s[];
extern const uint32_t gm_tpl0oli8trq10sp_i[];
extern const gm_spec *const gm_tpl0p9msdiklpek_s[];
extern const gm_tmpl gm_tpl0rcpsn4p91ap;
extern const uint32_t gm_tpl0rcpsn4p91ap_i[];
extern const gm_tmpl_piece gm_tpl0rcpsn4p91ap_p[];
extern const gm_spec *const gm_tpl0rcpsn4p91ap_s[];
extern const uint32_t gm_tpl0rhldcdavmcg_i[];
extern const uint32_t gm_tpl0s5pedus6lo1_i[];
extern const gm_tmpl_piece gm_tpl0vock46lp3ec_p[];
extern const gm_tmpl gm_tpl15v8rvh46nek;
extern const uint32_t gm_tpl15v8rvh46nek_i[];
extern const gm_tmpl_piece gm_tpl15v8rvh46nek_p[];
extern const gm_spec *const gm_tpl15v8rvh46nek_s[];
extern const gm_spec *const gm_tpl1bno78mc58dl_s[];
extern const gm_spec *const gm_tpl1c419vqpem2n_s[];
extern const gm_spec *const gm_tpl1esj64hm706h_s[];
extern const gm_spec *const gm_tpl1f7c1o805fpf_s[];
extern const gm_tmpl gm_tpl1jgkoe8u9299;
extern const uint32_t gm_tpl1jgkoe8u9299_i[];
extern const gm_tmpl_piece gm_tpl1jgkoe8u9299_p[];
extern const gm_spec *const gm_tpl1jgkoe8u9299_s[];
extern const uint32_t gm_tpl1o8uodh0pvjc_i[];
extern const uint32_t gm_tpl1q6o13b940dg_i[];
extern const gm_tmpl gm_tpl1qq6rf1tb5ds;
extern const uint32_t gm_tpl1qq6rf1tb5ds_i[];
extern const gm_tmpl_piece gm_tpl1qq6rf1tb5ds_p[];
extern const gm_spec *const gm_tpl1qq6rf1tb5ds_s[];
extern const gm_tmpl_piece gm_tpl1sdu3l536hkg_p[];
extern const uint32_t gm_tpl1trglbf33oss_i[];
extern const uint32_t gm_tpl1u8koiam5nmo_i[];
extern const gm_spec *const gm_tpl1u8koiam5nmo_s[];
extern const gm_spec *const gm_tpl20a4acojo21c_s[];
extern const gm_tmpl gm_tpl23mh8eh9cef6;
extern const uint32_t gm_tpl23mh8eh9cef6_i[];
extern const gm_tmpl_piece gm_tpl23mh8eh9cef6_p[];
extern const gm_spec *const gm_tpl23mh8eh9cef6_s[];
extern const gm_tmpl_piece gm_tpl29spsi1atllj_p[];
extern const uint32_t gm_tpl2arnv1ofugei_i[];
extern const gm_tmpl gm_tpl2cu8a737thpj;
extern const uint32_t gm_tpl2cu8a737thpj_i[];
extern const gm_tmpl_piece gm_tpl2cu8a737thpj_p[];
extern const gm_spec *const gm_tpl2cu8a737thpj_s[];
extern const gm_tmpl gm_tpl2elhnsa5eket;
extern const uint32_t gm_tpl2elhnsa5eket_i[];
extern const gm_tmpl_piece gm_tpl2elhnsa5eket_p[];
extern const gm_spec *const gm_tpl2elhnsa5eket_s[];
extern const uint32_t gm_tpl2fb8qlpeqlet_i[];
extern const gm_tmpl gm_tpl2gebin91ghlu;
extern const uint32_t gm_tpl2gebin91ghlu_i[];
extern const gm_tmpl_piece gm_tpl2gebin91ghlu_p[];
extern const gm_spec *const gm_tpl2gebin91ghlu_s[];
extern const uint32_t gm_tpl2jsq89buriv9_i[];
extern const gm_tmpl gm_tpl2lqr5lnbpsvm;
extern const uint32_t gm_tpl2lqr5lnbpsvm_i[];
extern const gm_tmpl_piece gm_tpl2lqr5lnbpsvm_p[];
extern const gm_spec *const gm_tpl2lqr5lnbpsvm_s[];
extern const gm_tmpl gm_tpl2od99j0nh2ah;
extern const uint32_t gm_tpl2od99j0nh2ah_i[];
extern const gm_tmpl_piece gm_tpl2od99j0nh2ah_p[];
extern const gm_spec *const gm_tpl2od99j0nh2ah_s[];
extern const gm_tmpl gm_tpl2re1r0fre48m;
extern const uint32_t gm_tpl2re1r0fre48m_i[];
extern const gm_tmpl_piece gm_tpl2re1r0fre48m_p[];
extern const gm_spec *const gm_tpl2re1r0fre48m_s[];
extern const gm_tmpl gm_tpl2t32b8pbge3k;
extern const uint32_t gm_tpl2t32b8pbge3k_i[];
extern const gm_tmpl_piece gm_tpl2t32b8pbge3k_p[];
extern const gm_spec *const gm_tpl2t32b8pbge3k_s[];
extern const uint32_t gm_tpl30bsqpfobjg8_i[];
extern const gm_tmpl_piece gm_tpl33cj32n4e96e_p[];
extern const gm_spec *const gm_tpl344kemfor61g_s[];
extern const gm_tmpl_piece gm_tpl34lim186g0fm_p[];
extern const gm_spec *const gm_tpl352s0p85j412_s[];
extern const gm_tmpl gm_tpl386j11hdkrib;
extern const uint32_t gm_tpl386j11hdkrib_i[];
extern const gm_tmpl_piece gm_tpl386j11hdkrib_p[];
extern const gm_spec *const gm_tpl386j11hdkrib_s[];
extern const gm_spec *const gm_tpl3dk57j0u1551_s[];
extern const gm_spec *const gm_tpl3melp777ubs8_s[];
extern const gm_spec *const gm_tpl3ssq6hkk3qrj_s[];
extern const uint32_t gm_tpl3tcah2c39gjk_i[];
extern const uint32_t gm_tpl3vt9nasckl6p_i[];
extern const gm_tmpl gm_tpl409di1gnsfit;
extern const uint32_t gm_tpl409di1gnsfit_i[];
extern const gm_tmpl_piece gm_tpl409di1gnsfit_p[];
extern const gm_spec *const gm_tpl409di1gnsfit_s[];
extern const gm_spec *const gm_tpl40m4ah8dc3ae_s[];
extern const gm_spec *const gm_tpl44lhnt293q4f_s[];
extern const gm_spec *const gm_tpl45q9srugpqts_s[];
extern const gm_tmpl gm_tpl46u099ch4aa2;
extern const uint32_t gm_tpl46u099ch4aa2_i[];
extern const gm_tmpl_piece gm_tpl46u099ch4aa2_p[];
extern const gm_spec *const gm_tpl46u099ch4aa2_s[];
extern const uint32_t gm_tpl4agmckd5aebn_i[];
extern const uint32_t gm_tpl4egrmgrt7crq_i[];
extern const gm_tmpl gm_tpl4fsqp48pmnd1;
extern const uint32_t gm_tpl4fsqp48pmnd1_i[];
extern const gm_tmpl_piece gm_tpl4fsqp48pmnd1_p[];
extern const gm_spec *const gm_tpl4fsqp48pmnd1_s[];
extern const gm_tmpl_piece gm_tpl4g6bpqlb10dt_p[];
extern const uint32_t gm_tpl4isjs1bg9fhg_i[];
extern const gm_tmpl_piece gm_tpl4kmab8oiki17_p[];
extern const gm_tmpl_piece gm_tpl4mhnbmvg0r80_p[];
extern const gm_spec *const gm_tpl4n3cnfr6vo96_s[];
extern const gm_tmpl_piece gm_tpl4upfck3qu2er_p[];
extern const gm_tmpl gm_tpl51u3ki3ilqou;
extern const uint32_t gm_tpl51u3ki3ilqou_i[];
extern const gm_tmpl_piece gm_tpl51u3ki3ilqou_p[];
extern const gm_spec *const gm_tpl51u3ki3ilqou_s[];
extern const gm_tmpl gm_tpl53ihvkdedd31;
extern const uint32_t gm_tpl53ihvkdedd31_i[];
extern const gm_tmpl_piece gm_tpl53ihvkdedd31_p[];
extern const gm_spec *const gm_tpl53ihvkdedd31_s[];
extern const uint32_t gm_tpl54tnh29jjfju_i[];
extern const gm_spec *const gm_tpl54tnh29jjfju_s[];
extern const uint32_t gm_tpl56mvlv70ecs8_i[];
extern const gm_tmpl gm_tpl59iq1fkasntv;
extern const uint32_t gm_tpl59iq1fkasntv_i[];
extern const gm_tmpl_piece gm_tpl59iq1fkasntv_p[];
extern const gm_spec *const gm_tpl59iq1fkasntv_s[];
extern const gm_spec *const gm_tpl5a2cf520ffq7_s[];
extern const gm_spec *const gm_tpl5a82k57h7h7l_s[];
extern const gm_tmpl_piece gm_tpl5a8og2hcltt3_p[];
extern const gm_tmpl_piece gm_tpl5cbugllfe764_p[];
extern const gm_spec *const gm_tpl5gsbuafad9iq_s[];
extern const uint32_t gm_tpl5ib07ttm8l1f_i[];
extern const gm_spec *const gm_tpl5kgb1tfsut02_s[];
extern const uint32_t gm_tpl5ldtdub2029b_i[];
extern const gm_tmpl gm_tpl5pb2b05oa5sq;
extern const uint32_t gm_tpl5pb2b05oa5sq_i[];
extern const gm_tmpl_piece gm_tpl5pb2b05oa5sq_p[];
extern const gm_spec *const gm_tpl5pb2b05oa5sq_s[];
extern const uint32_t gm_tpl5prdhjdrg194_i[];
extern const uint32_t gm_tpl5r25bpo8hobt_i[];
extern const uint32_t gm_tpl5s6q12qjusi2_i[];
extern const gm_tmpl_piece gm_tpl5svfna5ij5ui_p[];
extern const gm_spec *const gm_tpl5u1243j7rbdp_s[];
extern const gm_tmpl_piece gm_tpl5vfcnh2qs08h_p[];
extern const gm_tmpl gm_tpl60bi48lvp2qn;
extern const uint32_t gm_tpl60bi48lvp2qn_i[];
extern const gm_tmpl_piece gm_tpl60bi48lvp2qn_p[];
extern const gm_spec *const gm_tpl60bi48lvp2qn_s[];
extern const gm_tmpl gm_tpl60na9lt7qpkj;
extern const uint32_t gm_tpl60na9lt7qpkj_i[];
extern const gm_tmpl_piece gm_tpl60na9lt7qpkj_p[];
extern const gm_spec *const gm_tpl60na9lt7qpkj_s[];
extern const gm_spec *const gm_tpl6186pbdul6ge_s[];
extern const gm_tmpl_piece gm_tpl63iuq3je4sbr_p[];
extern const gm_tmpl_piece gm_tpl642cf7k81lop_p[];
extern const uint32_t gm_tpl64ltc7suc5qg_i[];
extern const gm_tmpl_piece gm_tpl64qrh372lslh_p[];
extern const gm_spec *const gm_tpl65jqebqot15g_s[];
extern const gm_spec *const gm_tpl68ptcev1olm6_s[];
extern const gm_tmpl_piece gm_tpl69qlgb4nvkqp_p[];
extern const gm_tmpl gm_tpl6aun18n95934;
extern const uint32_t gm_tpl6aun18n95934_i[];
extern const gm_tmpl_piece gm_tpl6aun18n95934_p[];
extern const gm_spec *const gm_tpl6aun18n95934_s[];
extern const gm_tmpl_piece gm_tpl6boglt2rkmh4_p[];
extern const uint32_t gm_tpl6f612gert49l_i[];
extern const gm_tmpl gm_tpl6fm59pne5ng7;
extern const uint32_t gm_tpl6fm59pne5ng7_i[];
extern const gm_tmpl_piece gm_tpl6fm59pne5ng7_p[];
extern const gm_spec *const gm_tpl6fm59pne5ng7_s[];
extern const gm_tmpl gm_tpl6hqg4qptvadc;
extern const uint32_t gm_tpl6hqg4qptvadc_i[];
extern const gm_tmpl_piece gm_tpl6hqg4qptvadc_p[];
extern const gm_spec *const gm_tpl6hqg4qptvadc_s[];
extern const uint32_t gm_tpl6itong91gv3f_i[];
extern const gm_spec *const gm_tpl6itong91gv3f_s[];
extern const uint32_t gm_tpl6lgf07g31gim_i[];
extern const gm_tmpl_piece gm_tpl6lpvgmmqlalm_p[];
extern const gm_spec *const gm_tpl6q4b2p6tude6_s[];
extern const gm_spec *const gm_tpl6r9reg6pnruq_s[];
extern const uint32_t gm_tpl6rgl0akrj87c_i[];
extern const uint32_t gm_tpl6tnfk0d9dl8e_i[];
extern const gm_spec *const gm_tpl6tu8f1h1mg85_s[];
extern const gm_tmpl gm_tpl6ue06erksjt1;
extern const uint32_t gm_tpl6ue06erksjt1_i[];
extern const gm_tmpl_piece gm_tpl6ue06erksjt1_p[];
extern const gm_spec *const gm_tpl6ue06erksjt1_s[];
extern const gm_tmpl gm_tpl7077ik6tacjs;
extern const uint32_t gm_tpl7077ik6tacjs_i[];
extern const gm_tmpl_piece gm_tpl7077ik6tacjs_p[];
extern const gm_spec *const gm_tpl7077ik6tacjs_s[];
extern const gm_tmpl gm_tpl70tkged35ahl;
extern const uint32_t gm_tpl70tkged35ahl_i[];
extern const gm_tmpl_piece gm_tpl70tkged35ahl_p[];
extern const gm_spec *const gm_tpl70tkged35ahl_s[];
extern const gm_spec *const gm_tpl72mtfkpkabvi_s[];
extern const uint32_t gm_tpl78lk9ugsmc0b_i[];
extern const gm_tmpl_piece gm_tpl78lk9ugsmc0b_p[];
extern const gm_tmpl gm_tpl7b1ibjg22p4i;
extern const uint32_t gm_tpl7b1ibjg22p4i_i[];
extern const gm_tmpl_piece gm_tpl7b1ibjg22p4i_p[];
extern const gm_spec *const gm_tpl7b1ibjg22p4i_s[];
extern const gm_tmpl gm_tpl7b2kb2ainpff;
extern const uint32_t gm_tpl7b2kb2ainpff_i[];
extern const gm_tmpl_piece gm_tpl7b2kb2ainpff_p[];
extern const gm_spec *const gm_tpl7b2kb2ainpff_s[];
extern const gm_tmpl_piece gm_tpl7cjap0b34jjm_p[];
extern const gm_tmpl gm_tpl7e5tr64a0u6e;
extern const uint32_t gm_tpl7e5tr64a0u6e_i[];
extern const gm_tmpl_piece gm_tpl7e5tr64a0u6e_p[];
extern const gm_spec *const gm_tpl7e5tr64a0u6e_s[];
extern const gm_tmpl_piece gm_tpl7eehu7c1eqka_p[];
extern const gm_tmpl_piece gm_tpl7f353bgqsspm_p[];
extern const uint32_t gm_tpl7ilj5n9objtq_i[];
extern const gm_tmpl gm_tpl7jcipkfrf2s5;
extern const uint32_t gm_tpl7jcipkfrf2s5_i[];
extern const gm_tmpl_piece gm_tpl7jcipkfrf2s5_p[];
extern const gm_spec *const gm_tpl7jcipkfrf2s5_s[];
extern const gm_tmpl gm_tpl7jm92eald8b2;
extern const uint32_t gm_tpl7jm92eald8b2_i[];
extern const gm_tmpl_piece gm_tpl7jm92eald8b2_p[];
extern const gm_spec *const gm_tpl7jm92eald8b2_s[];
extern const uint32_t gm_tpl7kdhh1egc9gc_i[];
extern const uint32_t gm_tpl7meurf74nbc1_i[];
extern const gm_tmpl_piece gm_tpl7net9ifts13e_p[];
extern const uint32_t gm_tpl7oj2vfshts60_i[];
extern const uint32_t gm_tpl7pm1mtuteh6j_i[];
extern const gm_tmpl gm_tpl7r2hapk3cdfk;
extern const uint32_t gm_tpl7r2hapk3cdfk_i[];
extern const gm_tmpl_piece gm_tpl7r2hapk3cdfk_p[];
extern const gm_spec *const gm_tpl7r2hapk3cdfk_s[];
extern const gm_tmpl_piece gm_tpl7t589bv3t4us_p[];
extern const gm_tmpl gm_tpl80avf3gokjno;
extern const uint32_t gm_tpl80avf3gokjno_i[];
extern const gm_tmpl_piece gm_tpl80avf3gokjno_p[];
extern const gm_spec *const gm_tpl80avf3gokjno_s[];
extern const uint32_t gm_tpl82jcbmk7trf0_i[];
extern const uint32_t gm_tpl83sl0ca60bu9_i[];
extern const gm_spec *const gm_tpl84s3o9ou695u_s[];
extern const gm_tmpl gm_tpl8d08a3q8htau;
extern const uint32_t gm_tpl8d08a3q8htau_i[];
extern const gm_tmpl_piece gm_tpl8d08a3q8htau_p[];
extern const gm_spec *const gm_tpl8d08a3q8htau_s[];
extern const gm_tmpl gm_tpl8f1efhudc5d4;
extern const uint32_t gm_tpl8f1efhudc5d4_i[];
extern const gm_tmpl_piece gm_tpl8f1efhudc5d4_p[];
extern const gm_spec *const gm_tpl8f1efhudc5d4_s[];
extern const gm_spec *const gm_tpl8gj5o7rmo2fl_s[];
extern const gm_spec *const gm_tpl8qng452btr2a_s[];
extern const gm_tmpl gm_tpl8ssnfo686ogd;
extern const uint32_t gm_tpl8ssnfo686ogd_i[];
extern const gm_tmpl_piece gm_tpl8ssnfo686ogd_p[];
extern const gm_spec *const gm_tpl8ssnfo686ogd_s[];
extern const gm_spec *const gm_tpl8un0qv11eeom_s[];
extern const uint32_t gm_tpl90il9jd672g8_i[];
extern const gm_spec *const gm_tpl91b7sjgnmine_s[];
extern const gm_tmpl_piece gm_tpl94ei7rae9si2_p[];
extern const gm_tmpl gm_tpl99gkjqjgohl8;
extern const uint32_t gm_tpl99gkjqjgohl8_i[];
extern const gm_tmpl_piece gm_tpl99gkjqjgohl8_p[];
extern const gm_spec *const gm_tpl99gkjqjgohl8_s[];
extern const gm_tmpl_piece gm_tpl9cnobsjbh0r2_p[];
extern const gm_tmpl_piece gm_tpl9e18q8to9md2_p[];
extern const gm_tmpl gm_tpl9iaqf5bbsv8o;
extern const uint32_t gm_tpl9iaqf5bbsv8o_i[];
extern const gm_tmpl_piece gm_tpl9iaqf5bbsv8o_p[];
extern const gm_spec *const gm_tpl9iaqf5bbsv8o_s[];
extern const gm_tmpl gm_tpl9ibjmfjq0iar;
extern const uint32_t gm_tpl9ibjmfjq0iar_i[];
extern const gm_tmpl_piece gm_tpl9ibjmfjq0iar_p[];
extern const gm_spec *const gm_tpl9ibjmfjq0iar_s[];
extern const gm_spec *const gm_tpl9jpnn57fadge_s[];
extern const gm_tmpl gm_tpl9jrfnomsrfk1;
extern const uint32_t gm_tpl9jrfnomsrfk1_i[];
extern const gm_tmpl_piece gm_tpl9jrfnomsrfk1_p[];
extern const gm_spec *const gm_tpl9jrfnomsrfk1_s[];
extern const gm_tmpl gm_tpl9kqhb5r0uube;
extern const uint32_t gm_tpl9kqhb5r0uube_i[];
extern const gm_tmpl_piece gm_tpl9kqhb5r0uube_p[];
extern const gm_spec *const gm_tpl9kqhb5r0uube_s[];
extern const gm_tmpl gm_tpl9kt3nn7p3a92;
extern const uint32_t gm_tpl9kt3nn7p3a92_i[];
extern const gm_tmpl_piece gm_tpl9kt3nn7p3a92_p[];
extern const gm_spec *const gm_tpl9kt3nn7p3a92_s[];
extern const gm_spec *const gm_tpl9qc0voknsp7g_s[];
extern const gm_spec *const gm_tpl9qg0hlqqke7e_s[];
extern const gm_spec *const gm_tpl9ufa4j1b7kal_s[];
extern const gm_tmpl_piece gm_tpl9uslg4i3oo2s_p[];
extern const gm_tmpl_piece gm_tpl9v7lb7n4a602_p[];
extern const gm_spec *const gm_tpla0a5a633lqve_s[];
extern const gm_tmpl gm_tpla1fscog446dv;
extern const uint32_t gm_tpla1fscog446dv_i[];
extern const gm_tmpl_piece gm_tpla1fscog446dv_p[];
extern const gm_spec *const gm_tpla1fscog446dv_s[];
extern const uint32_t gm_tpla1i8rr6vfju7_i[];
extern const gm_tmpl gm_tpla4jdv6pnguh4;
extern const uint32_t gm_tpla4jdv6pnguh4_i[];
extern const gm_tmpl_piece gm_tpla4jdv6pnguh4_p[];
extern const gm_spec *const gm_tpla4jdv6pnguh4_s[];
extern const gm_spec *const gm_tpla6b7o385jo3o_s[];
extern const uint32_t gm_tpla6iguqiv4jat_i[];
extern const gm_tmpl gm_tplaahjt316h1v3;
extern const uint32_t gm_tplaahjt316h1v3_i[];
extern const gm_tmpl_piece gm_tplaahjt316h1v3_p[];
extern const gm_spec *const gm_tplaahjt316h1v3_s[];
extern const gm_tmpl_piece gm_tplae28pp9b49u1_p[];
extern const gm_spec *const gm_tplahe2bplk207i_s[];
extern const gm_tmpl_piece gm_tplaka4u9f9dfvk_p[];
extern const gm_spec *const gm_tplaljstchd88ft_s[];
extern const gm_spec *const gm_tplanhmvcr622qo_s[];
extern const gm_tmpl_piece gm_tplaoelja80vfud_p[];
extern const gm_spec *const gm_tplb1gestv9ofck_s[];
extern const gm_tmpl_piece gm_tplb2ihdc8dbskd_p[];
extern const gm_spec *const gm_tplb5ldvki5nntc_s[];
extern const uint32_t gm_tplb899rpghqa93_i[];
extern const gm_tmpl_piece gm_tplb899rpghqa93_p[];
extern const gm_tmpl gm_tplb8kabsvo7ffq;
extern const uint32_t gm_tplb8kabsvo7ffq_i[];
extern const gm_tmpl_piece gm_tplb8kabsvo7ffq_p[];
extern const gm_spec *const gm_tplb8kabsvo7ffq_s[];
extern const gm_tmpl gm_tplbbopfj3f21eb;
extern const uint32_t gm_tplbbopfj3f21eb_i[];
extern const gm_tmpl_piece gm_tplbbopfj3f21eb_p[];
extern const gm_spec *const gm_tplbbopfj3f21eb_s[];
extern const gm_tmpl_piece gm_tplbds9vab28sq8_p[];
extern const gm_spec *const gm_tplbfelm46ug3ld_s[];
extern const uint32_t gm_tplbh7305mc9stu_i[];
extern const gm_tmpl_piece gm_tplblrluopde8aq_p[];
extern const gm_tmpl gm_tplbmcpcu1c6osb;
extern const uint32_t gm_tplbmcpcu1c6osb_i[];
extern const gm_tmpl_piece gm_tplbmcpcu1c6osb_p[];
extern const gm_spec *const gm_tplbmcpcu1c6osb_s[];
extern const gm_tmpl gm_tplbo11j4rgqkb3;
extern const uint32_t gm_tplbo11j4rgqkb3_i[];
extern const gm_tmpl_piece gm_tplbo11j4rgqkb3_p[];
extern const gm_spec *const gm_tplbo11j4rgqkb3_s[];
extern const gm_tmpl_piece gm_tplbuqsocd18odl_p[];
extern const gm_tmpl_piece gm_tplc1tlvqjnir84_p[];
extern const gm_spec *const gm_tplc3kt858jk6jp_s[];
extern const uint32_t gm_tplc65rc46hqohp_i[];
extern const gm_spec *const gm_tplc70rik6173ge_s[];
extern const gm_spec *const gm_tplc8kkdoja48ii_s[];
extern const gm_tmpl_piece gm_tplc8t6jcht87o4_p[];
extern const gm_spec *const gm_tplc8t6jcht87o4_s[];
extern const gm_tmpl gm_tplc9tp23qd34hn;
extern const uint32_t gm_tplc9tp23qd34hn_i[];
extern const gm_tmpl_piece gm_tplc9tp23qd34hn_p[];
extern const gm_spec *const gm_tplc9tp23qd34hn_s[];
extern const uint32_t gm_tplcb1495nujsb7_i[];
extern const gm_tmpl_piece gm_tplcbc0rm8gc6d9_p[];
extern const gm_tmpl gm_tplceemmmm7iuq6;
extern const uint32_t gm_tplceemmmm7iuq6_i[];
extern const gm_tmpl_piece gm_tplceemmmm7iuq6_p[];
extern const gm_spec *const gm_tplceemmmm7iuq6_s[];
extern const gm_tmpl gm_tplceihv99elj2t;
extern const uint32_t gm_tplceihv99elj2t_i[];
extern const gm_tmpl_piece gm_tplceihv99elj2t_p[];
extern const gm_spec *const gm_tplceihv99elj2t_s[];
extern const uint32_t gm_tplcjeg5mjcrb8d_i[];
extern const uint32_t gm_tplckqdtjm5kt6s_i[];
extern const gm_tmpl_piece gm_tplcpp8u5i709mj_p[];
extern const gm_tmpl_piece gm_tplcqfaq9vjn7hh_p[];
extern const gm_spec *const gm_tplcqfaq9vjn7hh_s[];
extern const gm_tmpl_piece gm_tplcs33nfcb37s3_p[];
extern const gm_spec *const gm_tpld1hhk0kef14l_s[];
extern const uint32_t gm_tpld2oe6ri57dvm_i[];
extern const uint32_t gm_tpld5inhq0v5s9r_i[];
extern const gm_tmpl gm_tpldbdicaqsk0c8;
extern const uint32_t gm_tpldbdicaqsk0c8_i[];
extern const gm_tmpl_piece gm_tpldbdicaqsk0c8_p[];
extern const gm_spec *const gm_tpldbdicaqsk0c8_s[];
extern const gm_tmpl gm_tplde4760b0jcjn;
extern const uint32_t gm_tplde4760b0jcjn_i[];
extern const gm_tmpl_piece gm_tplde4760b0jcjn_p[];
extern const gm_spec *const gm_tplde4760b0jcjn_s[];
extern const gm_spec *const gm_tpldf3kp1n96ota_s[];
extern const uint32_t gm_tpldg1m204qb08c_i[];
extern const gm_spec *const gm_tpldg1m204qb08c_s[];
extern const gm_spec *const gm_tpldiue2fuur0b4_s[];
extern const gm_tmpl gm_tpldiv6dh0or1km;
extern const uint32_t gm_tpldiv6dh0or1km_i[];
extern const gm_tmpl_piece gm_tpldiv6dh0or1km_p[];
extern const gm_spec *const gm_tpldiv6dh0or1km_s[];
extern const gm_tmpl gm_tpldm28gt81dafq;
extern const uint32_t gm_tpldm28gt81dafq_i[];
extern const gm_tmpl_piece gm_tpldm28gt81dafq_p[];
extern const gm_spec *const gm_tpldm28gt81dafq_s[];
extern const gm_tmpl gm_tpldqjt9kdk4ntt;
extern const uint32_t gm_tpldqjt9kdk4ntt_i[];
extern const gm_tmpl_piece gm_tpldqjt9kdk4ntt_p[];
extern const gm_spec *const gm_tpldqjt9kdk4ntt_s[];
extern const gm_spec *const gm_tpldqr3c69jgnqi_s[];
extern const uint32_t gm_tpldqrk6ll2jb23_i[];
extern const gm_spec *const gm_tpldqrk6ll2jb23_s[];
extern const gm_tmpl_piece gm_tpldrfjfgoqe179_p[];
extern const uint32_t gm_tpldsg332pn89g6_i[];
extern const gm_tmpl gm_tpldu1003b7br77;
extern const uint32_t gm_tpldu1003b7br77_i[];
extern const gm_tmpl_piece gm_tpldu1003b7br77_p[];
extern const gm_spec *const gm_tpldu1003b7br77_s[];
extern const gm_tmpl_piece gm_tplduutdqd8m5r5_p[];
extern const uint32_t gm_tple031upaoq7p6_i[];
extern const gm_tmpl gm_tple4tgekhme8ch;
extern const uint32_t gm_tple4tgekhme8ch_i[];
extern const gm_tmpl_piece gm_tple4tgekhme8ch_p[];
extern const gm_spec *const gm_tple4tgekhme8ch_s[];
extern const gm_tmpl gm_tple6e96jcr39fk;
extern const uint32_t gm_tple6e96jcr39fk_i[];
extern const gm_tmpl_piece gm_tple6e96jcr39fk_p[];
extern const gm_spec *const gm_tple6e96jcr39fk_s[];
extern const gm_tmpl gm_tple83f280583pu;
extern const uint32_t gm_tple83f280583pu_i[];
extern const gm_tmpl_piece gm_tple83f280583pu_p[];
extern const gm_spec *const gm_tple83f280583pu_s[];
extern const gm_tmpl gm_tplearne4k3u61l;
extern const uint32_t gm_tplearne4k3u61l_i[];
extern const gm_tmpl_piece gm_tplearne4k3u61l_p[];
extern const gm_spec *const gm_tplearne4k3u61l_s[];
extern const gm_tmpl gm_tpleb7ph7fjnlbm;
extern const uint32_t gm_tpleb7ph7fjnlbm_i[];
extern const gm_tmpl_piece gm_tpleb7ph7fjnlbm_p[];
extern const gm_spec *const gm_tpleb7ph7fjnlbm_s[];
extern const gm_spec *const gm_tpled61een8fpfm_s[];
extern const uint32_t gm_tplee1qkrn1cq16_i[];
extern const uint32_t gm_tplehc5f52ftol1_i[];
extern const uint32_t gm_tplehdlhcjrkpdu_i[];
extern const uint32_t gm_tplei9v853i04sp_i[];
extern const uint32_t gm_tpleiji4s5drk3o_i[];
extern const uint32_t gm_tplej21mtlj140h_i[];
extern const gm_spec *const gm_tplep4rfqi7to9g_s[];
extern const gm_tmpl_piece gm_tples1m1m9iv6b0_p[];
extern const gm_tmpl_piece gm_tpleth0e0pd50mr_p[];
extern const gm_spec *const gm_tplf0dvnr2mq4ft_s[];
extern const gm_tmpl_piece gm_tplf6hbp7abojsd_p[];
extern const gm_tmpl_piece gm_tplfc7pk3lpk6ih_p[];
extern const gm_tmpl gm_tplfdsuiujvavc8;
extern const uint32_t gm_tplfdsuiujvavc8_i[];
extern const gm_tmpl_piece gm_tplfdsuiujvavc8_p[];
extern const gm_spec *const gm_tplfdsuiujvavc8_s[];
extern const gm_tmpl_piece gm_tplfpi7koctqa7b_p[];
extern const gm_tmpl_piece gm_tplfsrd1mgov7nd_p[];
extern const gm_spec *const gm_tplftg0h8omro11_s[];
extern const gm_tmpl gm_tplfv85d3oogq60;
extern const uint32_t gm_tplfv85d3oogq60_i[];
extern const gm_tmpl_piece gm_tplfv85d3oogq60_p[];
extern const gm_spec *const gm_tplfv85d3oogq60_s[];
extern const gm_spec *const gm_tplfvnhs8b2ssfd_s[];
extern const gm_tmpl gm_tplg0lh6vujmm6o;
extern const uint32_t gm_tplg0lh6vujmm6o_i[];
extern const gm_tmpl_piece gm_tplg0lh6vujmm6o_p[];
extern const gm_spec *const gm_tplg0lh6vujmm6o_s[];
extern const gm_tmpl_piece gm_tplg2qlrjk1sunc_p[];
extern const uint32_t gm_tplg4866gcgr837_i[];
extern const gm_tmpl gm_tplg575kk57c4i8;
extern const uint32_t gm_tplg575kk57c4i8_i[];
extern const gm_tmpl_piece gm_tplg575kk57c4i8_p[];
extern const gm_spec *const gm_tplg575kk57c4i8_s[];
extern const gm_tmpl_piece gm_tplg91jq41nbbkt_p[];
extern const uint32_t gm_tplggnuionimjk9_i[];
extern const gm_spec *const gm_tplgism5t1v67p6_s[];
extern const gm_tmpl gm_tplgm3gpate6ntg;
extern const uint32_t gm_tplgm3gpate6ntg_i[];
extern const gm_tmpl_piece gm_tplgm3gpate6ntg_p[];
extern const gm_spec *const gm_tplgm3gpate6ntg_s[];
extern const gm_spec *const gm_tplgnbsn2vgdohk_s[];
extern const gm_spec *const gm_tplgniq1bprrgpo_s[];
extern const uint32_t gm_tplgr5ke8m2gifs_i[];
extern const uint32_t gm_tplgv981r1ornoo_i[];
extern const uint32_t gm_tplgvu725182gad_i[];
extern const gm_tmpl gm_tplh0kdp5708tgq;
extern const uint32_t gm_tplh0kdp5708tgq_i[];
extern const gm_tmpl_piece gm_tplh0kdp5708tgq_p[];
extern const gm_spec *const gm_tplh0kdp5708tgq_s[];
extern const uint32_t gm_tplh1blptpemhkl_i[];
extern const uint32_t gm_tplh78gsuiavvas_i[];
extern const gm_tmpl gm_tplhakpdnmel75a;
extern const uint32_t gm_tplhakpdnmel75a_i[];
extern const gm_tmpl_piece gm_tplhakpdnmel75a_p[];
extern const gm_spec *const gm_tplhakpdnmel75a_s[];
extern const gm_tmpl_piece gm_tplhatoh83mi4is_p[];
extern const gm_tmpl_piece gm_tplhdl77lh496h8_p[];
extern const uint32_t gm_tplhdrbi5vdvbe6_i[];
extern const gm_tmpl_piece gm_tplhiqpct20jd67_p[];
extern const gm_spec *const gm_tplhonv8g349dv9_s[];
extern const uint32_t gm_tplhr6emralh8q6_i[];
extern const uint32_t gm_tplhsjoaouq0t9r_i[];
extern const gm_tmpl gm_tplht122d0ji4km;
extern const uint32_t gm_tplht122d0ji4km_i[];
extern const gm_tmpl_piece gm_tplht122d0ji4km_p[];
extern const gm_spec *const gm_tplht122d0ji4km_s[];
extern const gm_tmpl gm_tpli2vu74n9ss6f;
extern const uint32_t gm_tpli2vu74n9ss6f_i[];
extern const gm_tmpl_piece gm_tpli2vu74n9ss6f_p[];
extern const gm_spec *const gm_tpli2vu74n9ss6f_s[];
extern const gm_spec *const gm_tpli3i5m2srtl1a_s[];
extern const uint32_t gm_tpli7hldrrhg7sr_i[];
extern const gm_spec *const gm_tpli8aunvo88ks7_s[];
extern const uint32_t gm_tpli8blk453jgvg_i[];
extern const gm_tmpl_piece gm_tpli8blk453jgvg_p[];
extern const gm_spec *const gm_tpli8blk453jgvg_s[];
extern const gm_tmpl_piece gm_tpli9mr2dqh2vqo_p[];
extern const gm_tmpl_piece gm_tplibfhnj0illo7_p[];
extern const uint32_t gm_tplic8gc0qdtld4_i[];
extern const gm_tmpl_piece gm_tplicmhpq9e6sbc_p[];
extern const gm_tmpl_piece gm_tplidb7upjrao3q_p[];
extern const gm_tmpl_piece gm_tplidl0tsmrpak6_p[];
extern const gm_tmpl_piece gm_tplilne6f8eq90i_p[];
extern const gm_tmpl_piece gm_tpliq8p2spcvq06_p[];
extern const gm_spec *const gm_tpliq8p2spcvq06_s[];
extern const uint32_t gm_tpliqi7pna59a9o_i[];
extern const gm_tmpl gm_tplirssmhh6k0ov;
extern const uint32_t gm_tplirssmhh6k0ov_i[];
extern const gm_tmpl_piece gm_tplirssmhh6k0ov_p[];
extern const gm_spec *const gm_tplirssmhh6k0ov_s[];
extern const gm_tmpl gm_tplit8jkrg5bt3p;
extern const uint32_t gm_tplit8jkrg5bt3p_i[];
extern const gm_tmpl_piece gm_tplit8jkrg5bt3p_p[];
extern const gm_spec *const gm_tplit8jkrg5bt3p_s[];
extern const gm_spec *const gm_tpliufjdlri3svp_s[];
extern const gm_spec *const gm_tplj0vaqlfn7orc_s[];
extern const uint32_t gm_tplj3bqjm2hv786_i[];
extern const gm_tmpl_piece gm_tplj6imuu9dopvn_p[];
extern const gm_tmpl gm_tpljepepmhj12uk;
extern const uint32_t gm_tpljepepmhj12uk_i[];
extern const gm_tmpl_piece gm_tpljepepmhj12uk_p[];
extern const gm_spec *const gm_tpljepepmhj12uk_s[];
extern const gm_tmpl gm_tpljf9iocqf0fr6;
extern const uint32_t gm_tpljf9iocqf0fr6_i[];
extern const gm_tmpl_piece gm_tpljf9iocqf0fr6_p[];
extern const gm_spec *const gm_tpljf9iocqf0fr6_s[];
extern const gm_tmpl gm_tpljhar6jmbtsst;
extern const uint32_t gm_tpljhar6jmbtsst_i[];
extern const gm_tmpl_piece gm_tpljhar6jmbtsst_p[];
extern const gm_spec *const gm_tpljhar6jmbtsst_s[];
extern const gm_tmpl_piece gm_tpljkecvj49gp71_p[];
extern const uint32_t gm_tpljm6mn1j3nrs6_i[];
extern const gm_tmpl_piece gm_tpljnlsd7076tqd_p[];
extern const uint32_t gm_tpljp2husef3b2l_i[];
extern const uint32_t gm_tpljq1be78i0ptp_i[];
extern const uint32_t gm_tpljqhtbatb6393_i[];
extern const uint32_t gm_tpljrnhpq6u2o61_i[];
extern const gm_spec *const gm_tpljt2av4h7c132_s[];
extern const uint32_t gm_tpljubfenqh4454_i[];
extern const gm_spec *const gm_tpljveu49ijrgsk_s[];
extern const gm_tmpl gm_tplk13976gpibvh;
extern const uint32_t gm_tplk13976gpibvh_i[];
extern const gm_tmpl_piece gm_tplk13976gpibvh_p[];
extern const gm_spec *const gm_tplk13976gpibvh_s[];
extern const gm_spec *const gm_tplk1a5101vtct2_s[];
extern const gm_tmpl gm_tplk1bfcgi2onam;
extern const uint32_t gm_tplk1bfcgi2onam_i[];
extern const gm_tmpl_piece gm_tplk1bfcgi2onam_p[];
extern const gm_spec *const gm_tplk1bfcgi2onam_s[];
extern const uint32_t gm_tplk1botso018is_i[];
extern const gm_spec *const gm_tplk1dctbs79mmk_s[];
extern const gm_tmpl_piece gm_tplk34ojqiaho84_p[];
extern const uint32_t gm_tplk66j4h09rih6_i[];
extern const uint32_t gm_tplk7f3hoqrengc_i[];
extern const gm_tmpl gm_tplkinjhvj7vqlj;
extern const uint32_t gm_tplkinjhvj7vqlj_i[];
extern const gm_tmpl_piece gm_tplkinjhvj7vqlj_p[];
extern const gm_spec *const gm_tplkinjhvj7vqlj_s[];
extern const gm_spec *const gm_tplkj8cf8psv8p6_s[];
extern const gm_spec *const gm_tplkjh7li83dd9g_s[];
extern const gm_tmpl_piece gm_tplkk98947i5b3i_p[];
extern const gm_spec *const gm_tplkkvn546crm4n_s[];
extern const gm_tmpl gm_tplkpmnsso79v4r;
extern const uint32_t gm_tplkpmnsso79v4r_i[];
extern const gm_tmpl_piece gm_tplkpmnsso79v4r_p[];
extern const gm_spec *const gm_tplkpmnsso79v4r_s[];
extern const gm_spec *const gm_tplkpqhnfan9vel_s[];
extern const gm_tmpl gm_tplktj7cco9lq40;
extern const uint32_t gm_tplktj7cco9lq40_i[];
extern const gm_tmpl_piece gm_tplktj7cco9lq40_p[];
extern const gm_spec *const gm_tplktj7cco9lq40_s[];
extern const gm_spec *const gm_tplkucr7969socr_s[];
extern const uint32_t gm_tpll0miub09aaq7_i[];
extern const gm_tmpl gm_tpll408251sp58f;
extern const uint32_t gm_tpll408251sp58f_i[];
extern const gm_tmpl_piece gm_tpll408251sp58f_p[];
extern const gm_spec *const gm_tpll408251sp58f_s[];
extern const gm_tmpl_piece gm_tpll598l7v772rm_p[];
extern const gm_spec *const gm_tpll738pfnpjq8c_s[];
extern const gm_spec *const gm_tpllaqikqjbb69k_s[];
extern const gm_spec *const gm_tpllcp48j1qim70_s[];
extern const uint32_t gm_tpllcp8fo2sqc1r_i[];
extern const gm_tmpl gm_tplld9ec28u7qtd;
extern const uint32_t gm_tplld9ec28u7qtd_i[];
extern const gm_tmpl_piece gm_tplld9ec28u7qtd_p[];
extern const gm_spec *const gm_tplld9ec28u7qtd_s[];
extern const gm_spec *const gm_tpllfgb42aufjqd_s[];
extern const gm_tmpl_piece gm_tpllg6ik7v6st8g_p[];
extern const uint32_t gm_tpllhk8pmjfso1j_i[];
extern const gm_tmpl_piece gm_tplli6rlvq5vnvb_p[];
extern const gm_tmpl_piece gm_tpllihoeldkkkhv_p[];
extern const uint32_t gm_tpllir4kiseuk2b_i[];
extern const gm_tmpl_piece gm_tplljgqo309tg8i_p[];
extern const gm_tmpl gm_tpllktp07diubcq;
extern const uint32_t gm_tpllktp07diubcq_i[];
extern const gm_tmpl_piece gm_tpllktp07diubcq_p[];
extern const gm_spec *const gm_tpllktp07diubcq_s[];
extern const uint32_t gm_tplllolcurrktr6_i[];
extern const gm_tmpl gm_tpllovel7a2ips1;
extern const uint32_t gm_tpllovel7a2ips1_i[];
extern const gm_tmpl_piece gm_tpllovel7a2ips1_p[];
extern const gm_spec *const gm_tpllovel7a2ips1_s[];
extern const gm_spec *const gm_tpllp752obmvr55_s[];
extern const gm_spec *const gm_tpllpopiint29pt_s[];
extern const uint32_t gm_tpllqboe50ngs7g_i[];
extern const gm_spec *const gm_tplm01msh3jahhc_s[];
extern const gm_tmpl_piece gm_tplm0hmbm6de8ke_p[];
extern const gm_spec *const gm_tplm0hmbm6de8ke_s[];
extern const gm_tmpl gm_tplm16s64mnihe4;
extern const uint32_t gm_tplm16s64mnihe4_i[];
extern const gm_tmpl_piece gm_tplm16s64mnihe4_p[];
extern const gm_spec *const gm_tplm16s64mnihe4_s[];
extern const uint32_t gm_tplm3r2aiholmt8_i[];
extern const gm_tmpl_piece gm_tplm3s512rbjb67_p[];
extern const gm_tmpl gm_tplm511o9lpn0tb;
extern const uint32_t gm_tplm511o9lpn0tb_i[];
extern const gm_tmpl_piece gm_tplm511o9lpn0tb_p[];
extern const gm_spec *const gm_tplm511o9lpn0tb_s[];
extern const gm_tmpl gm_tplm6g8a9odsasi;
extern const uint32_t gm_tplm6g8a9odsasi_i[];
extern const gm_tmpl_piece gm_tplm6g8a9odsasi_p[];
extern const gm_spec *const gm_tplm6g8a9odsasi_s[];
extern const gm_tmpl_piece gm_tplmf8455dp92a3_p[];
extern const gm_tmpl gm_tplmgfdkn914lr7;
extern const uint32_t gm_tplmgfdkn914lr7_i[];
extern const gm_tmpl_piece gm_tplmgfdkn914lr7_p[];
extern const gm_spec *const gm_tplmgfdkn914lr7_s[];
extern const gm_tmpl gm_tplmkb4jrr2jqel;
extern const uint32_t gm_tplmkb4jrr2jqel_i[];
extern const gm_tmpl_piece gm_tplmkb4jrr2jqel_p[];
extern const gm_spec *const gm_tplmkb4jrr2jqel_s[];
extern const uint32_t gm_tplmkgblgbo7imb_i[];
extern const uint32_t gm_tplmnat7396cfm2_i[];
extern const gm_tmpl_piece gm_tplmpc7ghuokash_p[];
extern const gm_spec *const gm_tplmpc7ghuokash_s[];
extern const gm_tmpl gm_tplmrpf5m9qkka0;
extern const uint32_t gm_tplmrpf5m9qkka0_i[];
extern const gm_tmpl_piece gm_tplmrpf5m9qkka0_p[];
extern const gm_spec *const gm_tplmrpf5m9qkka0_s[];
extern const gm_tmpl gm_tplmurfi7rvdamc;
extern const uint32_t gm_tplmurfi7rvdamc_i[];
extern const gm_tmpl_piece gm_tplmurfi7rvdamc_p[];
extern const gm_spec *const gm_tplmurfi7rvdamc_s[];
extern const gm_spec *const gm_tpln1ol2o7bp7d9_s[];
extern const gm_tmpl_piece gm_tpln2bfb96sbsnj_p[];
extern const gm_tmpl_piece gm_tpln2i759e19cgt_p[];
extern const uint32_t gm_tpln2j7s58m8uan_i[];
extern const gm_tmpl_piece gm_tpln3oiikkmeckc_p[];
extern const gm_spec *const gm_tpln4hlddpv31vi_s[];
extern const gm_tmpl gm_tpln7ptjfs3pum5;
extern const uint32_t gm_tpln7ptjfs3pum5_i[];
extern const gm_tmpl_piece gm_tpln7ptjfs3pum5_p[];
extern const gm_spec *const gm_tpln7ptjfs3pum5_s[];
extern const gm_tmpl gm_tpln94s9is0j4f3;
extern const uint32_t gm_tpln94s9is0j4f3_i[];
extern const gm_tmpl_piece gm_tpln94s9is0j4f3_p[];
extern const gm_spec *const gm_tpln94s9is0j4f3_s[];
extern const uint32_t gm_tplncqge1lihp58_i[];
extern const gm_tmpl_piece gm_tplncscrjg4euhr_p[];
extern const gm_spec *const gm_tplncscrjg4euhr_s[];
extern const gm_tmpl gm_tplnd5opdv87prb;
extern const uint32_t gm_tplnd5opdv87prb_i[];
extern const gm_tmpl_piece gm_tplnd5opdv87prb_p[];
extern const gm_spec *const gm_tplnd5opdv87prb_s[];
extern const gm_tmpl_piece gm_tplneoolql7n1n7_p[];
extern const uint32_t gm_tplng9oodjda6bg_i[];
extern const uint32_t gm_tplngsd5kcuu6fv_i[];
extern const gm_tmpl_piece gm_tplnhago9qukj35_p[];
extern const gm_tmpl gm_tplnj647l00ku7g;
extern const uint32_t gm_tplnj647l00ku7g_i[];
extern const gm_tmpl_piece gm_tplnj647l00ku7g_p[];
extern const gm_spec *const gm_tplnj647l00ku7g_s[];
extern const gm_spec *const gm_tplnj652dueebni_s[];
extern const gm_spec *const gm_tplnodn319tb55r_s[];
extern const gm_tmpl gm_tplnt454lmhb7iv;
extern const uint32_t gm_tplnt454lmhb7iv_i[];
extern const gm_tmpl_piece gm_tplnt454lmhb7iv_p[];
extern const gm_spec *const gm_tplnt454lmhb7iv_s[];
extern const gm_tmpl_piece gm_tplntk567ck43t8_p[];
extern const uint32_t gm_tplnv6l3ecgreid_i[];
extern const uint32_t gm_tplo12k9ajl5nes_i[];
extern const gm_spec *const gm_tplo203818ggfa8_s[];
extern const gm_spec *const gm_tplo86vjskljqn2_s[];
extern const gm_spec *const gm_tplo9jqsuhc8mto_s[];
extern const gm_tmpl_piece gm_tploc41q7b5gurn_p[];
extern const gm_spec *const gm_tploc8iqi9f2el1_s[];
extern const uint32_t gm_tplog5nd1gr7f5k_i[];
extern const gm_spec *const gm_tplokoueqaolfmt_s[];
extern const gm_spec *const gm_tplolsc5tfmth66_s[];
extern const gm_spec *const gm_tplopbg40ai4id4_s[];
extern const gm_spec *const gm_tplos5garngkrde_s[];
extern const gm_spec *const gm_tplos649kqnf7fi_s[];
extern const uint32_t gm_tplotas2madniqp_i[];
extern const gm_spec *const gm_tplotost4gd8bha_s[];
extern const gm_tmpl_piece gm_tplovk3lcsolbm9_p[];
extern const gm_tmpl gm_tplp4f8nloo6fdo;
extern const uint32_t gm_tplp4f8nloo6fdo_i[];
extern const gm_tmpl_piece gm_tplp4f8nloo6fdo_p[];
extern const gm_spec *const gm_tplp4f8nloo6fdo_s[];
extern const gm_tmpl gm_tplp5mnidu5m01d;
extern const uint32_t gm_tplp5mnidu5m01d_i[];
extern const gm_tmpl_piece gm_tplp5mnidu5m01d_p[];
extern const gm_spec *const gm_tplp5mnidu5m01d_s[];
extern const uint32_t gm_tplp5vf6lb9j092_i[];
extern const gm_tmpl_piece gm_tplp7faum694g3u_p[];
extern const gm_tmpl gm_tplp81h2rbu9gd2;
extern const uint32_t gm_tplp81h2rbu9gd2_i[];
extern const gm_tmpl_piece gm_tplp81h2rbu9gd2_p[];
extern const gm_spec *const gm_tplp81h2rbu9gd2_s[];
extern const uint32_t gm_tplp8bm1idobgcj_i[];
extern const gm_tmpl gm_tplpaq33rl4cnb8;
extern const uint32_t gm_tplpaq33rl4cnb8_i[];
extern const gm_tmpl_piece gm_tplpaq33rl4cnb8_p[];
extern const gm_spec *const gm_tplpaq33rl4cnb8_s[];
extern const gm_tmpl gm_tplpcjaq35mrruk;
extern const uint32_t gm_tplpcjaq35mrruk_i[];
extern const gm_tmpl_piece gm_tplpcjaq35mrruk_p[];
extern const gm_spec *const gm_tplpcjaq35mrruk_s[];
extern const gm_tmpl_piece gm_tplpdnopu1p8235_p[];
extern const gm_tmpl_piece gm_tplpe5hifub5ms7_p[];
extern const gm_spec *const gm_tplpfv6kueslks8_s[];
extern const gm_tmpl gm_tplphhek0ftk4l3;
extern const uint32_t gm_tplphhek0ftk4l3_i[];
extern const gm_tmpl_piece gm_tplphhek0ftk4l3_p[];
extern const gm_spec *const gm_tplphhek0ftk4l3_s[];
extern const gm_tmpl_piece gm_tplpilpt4lu4sgv_p[];
extern const gm_tmpl gm_tplpntcuu1r3a58;
extern const uint32_t gm_tplpntcuu1r3a58_i[];
extern const gm_tmpl_piece gm_tplpntcuu1r3a58_p[];
extern const gm_spec *const gm_tplpntcuu1r3a58_s[];
extern const uint32_t gm_tplpog54do9oh2a_i[];
extern const uint32_t gm_tplpvmvg9ce66cu_i[];
extern const uint32_t gm_tplq12pt4e53uj3_i[];
extern const gm_tmpl gm_tplq5eond7ctc71;
extern const uint32_t gm_tplq5eond7ctc71_i[];
extern const gm_tmpl_piece gm_tplq5eond7ctc71_p[];
extern const gm_spec *const gm_tplq5eond7ctc71_s[];
extern const uint32_t gm_tplq73iq4gr17op_i[];
extern const uint32_t gm_tplq85e99v067d0_i[];
extern const uint32_t gm_tplq8t63lu2docj_i[];
extern const gm_tmpl_piece gm_tplqde06emotdbi_p[];
extern const gm_tmpl_piece gm_tplqf2cda88og0i_p[];
extern const gm_spec *const gm_tplqfd6psgbs9nh_s[];
extern const gm_tmpl gm_tplqfu63ajpo70a;
extern const uint32_t gm_tplqfu63ajpo70a_i[];
extern const gm_tmpl_piece gm_tplqfu63ajpo70a_p[];
extern const gm_spec *const gm_tplqfu63ajpo70a_s[];
extern const gm_tmpl_piece gm_tplqg96fkttb2pf_p[];
extern const gm_tmpl gm_tplqhkq3ve0gjdj;
extern const uint32_t gm_tplqhkq3ve0gjdj_i[];
extern const gm_tmpl_piece gm_tplqhkq3ve0gjdj_p[];
extern const gm_spec *const gm_tplqhkq3ve0gjdj_s[];
extern const uint32_t gm_tplqipe054or34v_i[];
extern const gm_tmpl gm_tplqnml5avaeikk;
extern const uint32_t gm_tplqnml5avaeikk_i[];
extern const gm_tmpl_piece gm_tplqnml5avaeikk_p[];
extern const gm_spec *const gm_tplqnml5avaeikk_s[];
extern const uint32_t gm_tplqp3jlt332oq5_i[];
extern const gm_tmpl gm_tplqqp2n2j62fgo;
extern const uint32_t gm_tplqqp2n2j62fgo_i[];
extern const gm_tmpl_piece gm_tplqqp2n2j62fgo_p[];
extern const gm_spec *const gm_tplqqp2n2j62fgo_s[];
extern const uint32_t gm_tplr2tuff1mvdst_i[];
extern const gm_spec *const gm_tplr42r2lp0p4d1_s[];
extern const gm_spec *const gm_tplr658bpp0dnar_s[];
extern const uint32_t gm_tplr7712ujh33fl_i[];
extern const gm_tmpl_piece gm_tplr9kq0pku58q3_p[];
extern const gm_tmpl_piece gm_tplr9mrmvfj4528_p[];
extern const uint32_t gm_tplrevi9h2gqsrg_i[];
extern const uint32_t gm_tplrfab517u4o97_i[];
extern const gm_tmpl gm_tplrfnb607u5hvd;
extern const uint32_t gm_tplrfnb607u5hvd_i[];
extern const gm_tmpl_piece gm_tplrfnb607u5hvd_p[];
extern const gm_spec *const gm_tplrfnb607u5hvd_s[];
extern const gm_spec *const gm_tplrgrenp48d2mr_s[];
extern const uint32_t gm_tplrh70572i8ko0_i[];
extern const gm_tmpl gm_tplrkvt0j8tqlqg;
extern const uint32_t gm_tplrkvt0j8tqlqg_i[];
extern const gm_tmpl_piece gm_tplrkvt0j8tqlqg_p[];
extern const gm_spec *const gm_tplrkvt0j8tqlqg_s[];
extern const gm_spec *const gm_tplrodjuj3fgmsa_s[];
extern const gm_spec *const gm_tplrp27aeu2njq5_s[];
extern const gm_tmpl gm_tplruf3ms5lqgst;
extern const uint32_t gm_tplruf3ms5lqgst_i[];
extern const gm_tmpl_piece gm_tplruf3ms5lqgst_p[];
extern const gm_spec *const gm_tplruf3ms5lqgst_s[];
extern const gm_spec *const gm_tplrvl1hqu8hbkh_s[];
extern const gm_spec *const gm_tpls19nuda8st36_s[];
extern const gm_tmpl gm_tpls2ou5a11vcn7;
extern const uint32_t gm_tpls2ou5a11vcn7_i[];
extern const gm_tmpl_piece gm_tpls2ou5a11vcn7_p[];
extern const gm_spec *const gm_tpls2ou5a11vcn7_s[];
extern const gm_tmpl_piece gm_tpls3bkia55iqee_p[];
extern const gm_spec *const gm_tpls6cg1uub8gfo_s[];
extern const uint32_t gm_tpls6f1h1hgtqgb_i[];
extern const gm_tmpl gm_tpls80s4u4ujepk;
extern const uint32_t gm_tpls80s4u4ujepk_i[];
extern const gm_tmpl_piece gm_tpls80s4u4ujepk_p[];
extern const gm_spec *const gm_tpls80s4u4ujepk_s[];
extern const gm_spec *const gm_tpls8octb03drbp_s[];
extern const uint32_t gm_tpls8vhh9grl4kc_i[];
extern const uint32_t gm_tpls92cg1g1s0vs_i[];
extern const gm_tmpl gm_tplsbregmem9vqn;
extern const uint32_t gm_tplsbregmem9vqn_i[];
extern const gm_tmpl_piece gm_tplsbregmem9vqn_p[];
extern const gm_spec *const gm_tplsbregmem9vqn_s[];
extern const gm_tmpl gm_tplsc9pqkp31v7e;
extern const uint32_t gm_tplsc9pqkp31v7e_i[];
extern const gm_tmpl_piece gm_tplsc9pqkp31v7e_p[];
extern const gm_spec *const gm_tplsc9pqkp31v7e_s[];
extern const gm_tmpl gm_tplsdokr8v76bhc;
extern const uint32_t gm_tplsdokr8v76bhc_i[];
extern const gm_tmpl_piece gm_tplsdokr8v76bhc_p[];
extern const gm_spec *const gm_tplsdokr8v76bhc_s[];
extern const gm_spec *const gm_tplsgm949s33v8m_s[];
extern const gm_tmpl_piece gm_tplsgvij0kno35k_p[];
extern const gm_spec *const gm_tplsgvij0kno35k_s[];
extern const gm_tmpl_piece gm_tplsh3mbm625h0g_p[];
extern const gm_tmpl_piece gm_tplsiiifs0eedvi_p[];
extern const gm_spec *const gm_tplsj9mr6c7bq9f_s[];
extern const gm_tmpl gm_tplsjufktgf4o1v;
extern const uint32_t gm_tplsjufktgf4o1v_i[];
extern const gm_tmpl_piece gm_tplsjufktgf4o1v_p[];
extern const gm_spec *const gm_tplsjufktgf4o1v_s[];
extern const gm_tmpl gm_tplsk61arhvk7g4;
extern const uint32_t gm_tplsk61arhvk7g4_i[];
extern const gm_tmpl_piece gm_tplsk61arhvk7g4_p[];
extern const gm_spec *const gm_tplsk61arhvk7g4_s[];
extern const uint32_t gm_tplsk8in0nloalf_i[];
extern const gm_spec *const gm_tplsm5f7cplsvdp_s[];
extern const uint32_t gm_tplsprcf029gsqc_i[];
extern const uint32_t gm_tplss5b4q9est2j_i[];
extern const gm_tmpl gm_tplstvathjp5opl;
extern const uint32_t gm_tplstvathjp5opl_i[];
extern const gm_tmpl_piece gm_tplstvathjp5opl_p[];
extern const gm_spec *const gm_tplstvathjp5opl_s[];
extern const uint32_t gm_tplsvom444tkjq2_i[];
extern const uint32_t gm_tplt0qsjg06adbb_i[];
extern const gm_spec *const gm_tplt0qsjg06adbb_s[];
extern const gm_spec *const gm_tplt320ru9bfpdd_s[];
extern const uint32_t gm_tplt392n8hqfhn9_i[];
extern const uint32_t gm_tplt524tdio8698_i[];
extern const uint32_t gm_tplt56hco5v1mvf_i[];
extern const gm_spec *const gm_tplt5hu85fc8epn_s[];
extern const uint32_t gm_tplt5ks894658kl_i[];
extern const uint32_t gm_tplt71r3qrvms75_i[];
extern const gm_tmpl gm_tplt7ak7qgojf4s;
extern const uint32_t gm_tplt7ak7qgojf4s_i[];
extern const gm_tmpl_piece gm_tplt7ak7qgojf4s_p[];
extern const gm_spec *const gm_tplt7ak7qgojf4s_s[];
extern const gm_tmpl gm_tplt8hcvvk31bg7;
extern const uint32_t gm_tplt8hcvvk31bg7_i[];
extern const gm_tmpl_piece gm_tplt8hcvvk31bg7_p[];
extern const gm_spec *const gm_tplt8hcvvk31bg7_s[];
extern const uint32_t gm_tplt9o3qfo5dqct_i[];
extern const uint32_t gm_tpltdh9l4qjtpek_i[];
extern const gm_spec *const gm_tpltdoamgi2k9f9_s[];
extern const gm_tmpl_piece gm_tpltng0q64u6p80_p[];
extern const uint32_t gm_tpltnu092iqmfdd_i[];
extern const uint32_t gm_tplto3kksb9sot8_i[];
extern const uint32_t gm_tplttoavo0o7ugf_i[];
extern const gm_spec *const gm_tplttoavo0o7ugf_s[];
extern const gm_tmpl gm_tplu03n8r1ga123;
extern const uint32_t gm_tplu03n8r1ga123_i[];
extern const gm_tmpl_piece gm_tplu03n8r1ga123_p[];
extern const gm_spec *const gm_tplu03n8r1ga123_s[];
extern const gm_spec *const gm_tplu0h8mqm004jg_s[];
extern const gm_tmpl_piece gm_tplu58b6rd4mq28_p[];
extern const gm_spec *const gm_tplu65jn8nvmavg_s[];
extern const gm_tmpl_piece gm_tplu7gkm8brh8s9_p[];
extern const gm_tmpl gm_tplu9j09sf50vch;
extern const uint32_t gm_tplu9j09sf50vch_i[];
extern const gm_tmpl_piece gm_tplu9j09sf50vch_p[];
extern const gm_spec *const gm_tplu9j09sf50vch_s[];
extern const gm_spec *const gm_tplubod389iot6h_s[];
extern const gm_tmpl_piece gm_tpluc8r0n3peqad_p[];
extern const uint32_t gm_tplucd2r10hh63v_i[];
extern const gm_spec *const gm_tpludt9aee4n14r_s[];
extern const gm_tmpl_piece gm_tplue01enectvb0_p[];
extern const gm_spec *const gm_tplue2kdcikgcof_s[];
extern const gm_spec *const gm_tplui5jhtbi10vv_s[];
extern const gm_spec *const gm_tplujib2v17rmil_s[];
extern const gm_tmpl gm_tplukjghf5ng2te;
extern const uint32_t gm_tplukjghf5ng2te_i[];
extern const gm_tmpl_piece gm_tplukjghf5ng2te_p[];
extern const gm_spec *const gm_tplukjghf5ng2te_s[];
extern const gm_tmpl gm_tpluldhqdblqoav;
extern const uint32_t gm_tpluldhqdblqoav_i[];
extern const gm_tmpl_piece gm_tpluldhqdblqoav_p[];
extern const gm_spec *const gm_tpluldhqdblqoav_s[];
extern const gm_spec *const gm_tplurkkmrij8g4f_s[];
extern const gm_spec *const gm_tplurleasos6378_s[];
extern const gm_tmpl_piece gm_tplv1cj36rb6m0h_p[];
extern const uint32_t gm_tplv1i7e9gejv6a_i[];
extern const gm_spec *const gm_tplv23k7silrvnp_s[];
extern const gm_spec *const gm_tplv5b4msneucvg_s[];
extern const gm_tmpl_piece gm_tplv8s8fgl2lggu_p[];
extern const gm_tmpl_piece gm_tplv8tr74mkc11s_p[];
extern const uint32_t gm_tplvajlmotjd2qr_i[];
extern const uint32_t gm_tplvc9hnrt45n6d_i[];
extern const uint32_t gm_tplver5rcnpckae_i[];
extern const gm_tmpl gm_tplvf2bf6hftf4i;
extern const uint32_t gm_tplvf2bf6hftf4i_i[];
extern const gm_tmpl_piece gm_tplvf2bf6hftf4i_p[];
extern const gm_spec *const gm_tplvf2bf6hftf4i_s[];
extern const uint32_t gm_tplvj9n0kinsqlj_i[];
extern const uint32_t gm_tplvm3qupt9dved_i[];
extern const gm_tmpl gm_tplvm7e7lfhcheu;
extern const uint32_t gm_tplvm7e7lfhcheu_i[];
extern const gm_tmpl_piece gm_tplvm7e7lfhcheu_p[];
extern const gm_spec *const gm_tplvm7e7lfhcheu_s[];
extern const gm_tmpl gm_tplvonunpuh0kn8;
extern const uint32_t gm_tplvonunpuh0kn8_i[];
extern const gm_tmpl_piece gm_tplvonunpuh0kn8_p[];
extern const gm_spec *const gm_tplvonunpuh0kn8_s[];
extern const gm_spec *const gm_tplvpehcchgo971_s[];
extern const gm_spec *const gm_tplvpjd91cp2l7g_s[];
extern const uint32_t gm_tplvps26ts7s25j_i[];
extern const uint32_t gm_tplvqa6aqf5q6ij_i[];
extern const gm_tmpl_piece gm_tplvqa6aqf5q6ij_p[];
extern const gm_spec *const gm_tplvqtc1muq8317_s[];
extern const gm_spec *const gm_tplvv610d042tt6_s[];
extern const gm_tmpl gm_tplvvra4j0j9pnt;
extern const uint32_t gm_tplvvra4j0j9pnt_i[];
extern const gm_tmpl_piece gm_tplvvra4j0j9pnt_p[];
extern const gm_spec *const gm_tplvvra4j0j9pnt_s[];
extern const gm_type gm_ty9oqmmiu8qc;
extern const gm_variant gm_tylv5i3f25jk_v[];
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4n63vlt(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_for_body_4n63vlt F;
    uint32_t gm_l0; /* <item> */
    uint32_t gm_l1; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint32_t t4 = gm_l0;
            gm_l1 = t4;
            uint32_t t5 = gm_l1;
            uint8_t t6 = gm_f_is_space_2e014ui(t5);
            if (t6) {
                gm_tbqli5v4up09m t7;
                memset(&t7, 0, sizeof t7);
                uint8_t t8 = 0;
                ((struct gm_fr_link_ihkl4vd *)((&F.h)->up))->ret = t7;
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t8;
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 460, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cjd9cq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_5cjd9cq F;
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            memmove(((uint8_t *)&F.l1), ((uint8_t *)&F.l0), 56);
            gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_declared_at_31b77n7 *)((&F.h)->up))->l4));
            gm_tl874t2atnlh3 t5 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l1));
            gm_closure t6 = t4;
            gm_node *ccx7 = t6.cx;
            void * t8 = t6.code;
            gm_b0_1 t9;
            if (GM_PTR_TAGGED(t8)) {
                ((void (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t8))(GM_CONV(gm_cseahvg8v7p0vs, t5));
            } else {
                t9 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t8)(t6.env, ccx7, NULL, t5);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srck9pqpjjfjkmq, 229, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_nn16jt1 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* k */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_member_names_17el54k *)((&F.h)->up))->l1);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 467, 5);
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
const char gm_src2955num0q9tm[] = "compiler/check/optionals.gm";
const char gm_src2u46tincrqmv[] = "compiler/lsp/analysis.gm";
const char gm_src4fmgp9ttvr01[] = "compiler/lir/safe.gm";
const char gm_src67rm113kplqs[] = "compiler/pkg/select.gm";
const char gm_src6hq50r4rk7e6[] = "compiler/interp/frames.gm";
const char gm_src94heo671ss5e[] = "compiler/ide/items.gm";
const char gm_srcdl8tumkl2cie[] = "compiler/native/dump.gm";
const char gm_srcfde9lsgge1ld[] = "compiler/interp/format.gm";
const char gm_srcgc0h5so8ul3j[] = "compiler/interp/vm.gm";
const char gm_srcj26l5irr2klh[] = "compiler/native/spec.gm";
const char gm_srcn13n69hd0cht[] = "compiler/lsp/refs.gm";
const char gm_srcns60k96jj1mt[] = "compiler/interp/vector.gm";
const char gm_srco24pprak16p4[] = "compiler/driver/options.gm";
const char gm_srco4ljquuk5d87[] = "compiler/check/dump.gm";
const char gm_srcpibhp7f8lnbf[] = "compiler/native/layout.gm";
const char gm_srcrchqfd7obmqe[] = "compiler/fmt/chars.gm";
const char gm_srcsk3h2du2ldnc[] = "compiler/check/pattern.gm";
const char gm_srcuiab49hlgv7g[] = "compiler/parse/parser.gm";
const gm_c23qivcb2qk_t gm_c23qivcb2qk[1] __attribute__((aligned(8))) = {{(const void *)(gm_c4d8h2b82ul), {13,0,0,0,0,0,0,0}}};
const gm_c3ie6k8k763_4_t gm_c3ie6k8k763_4[1] __attribute__((aligned(8))) = {{(const void *)(gm_c6oi57e8m2u), {0,0,0,0,0,0,0,0}}};
const gm_c4i68jc4bv0_t gm_c4i68jc4bv0[1] __attribute__((aligned(8))) = {{(const void *)(gm_cibj24dglm2), {5,0,0,0,0,0,0,0}}};
const gm_c8tck9qi6pl_t gm_c8tck9qi6pl[1] __attribute__((aligned(8))) = {{(const void *)(gm_c90nlp6169j), {1,0,0,0,0,0,0,0}}};
const gm_cdgbrlsjvrb_t gm_cdgbrlsjvrb[1] __attribute__((aligned(8))) = {{(const void *)(gm_ctmi68o75hk), {26,0,0,0,0,0,0,0}}};
const gm_ckfvqo3m07j_t gm_ckfvqo3m07j[1] __attribute__((aligned(8))) = {{(const void *)(gm_cdclotvf5uo), {14,0,0,0,0,0,0,0}, (const void *)(gm_cko5s5kbqu9), {12,0,0,0,0,0,0,0}, (const void *)(gm_cgi09ah2lpi), {16,0,0,0,0,0,0,0}, (const void *)(gm_cap4f9ct4qi), {16,0,0,0,0,0,0,0}, (const void *)(gm_ce8j7k5qeii), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9sava4p9nk), {17,0,0,0,0,0,0,0}, (const void *)(gm_cgtp1rnh19l), {7,0,0,0,0,0,0,0}, (const void *)(gm_cv7oc9cjep0), {19,0,0,0,0,0,0,0}, (const void *)(gm_cs2vgeefngo), {18,0,0,0,0,0,0,0}, (const void *)(gm_cqq2n3h8a83), {19,0,0,0,0,0,0,0}, (const void *)(gm_cj5g6mvddqu), {16,0,0,0,0,0,0,0}, (const void *)(gm_c2idhp480u5), {24,0,0,0,0,0,0,0}, (const void *)(gm_c214tpqcg1j), {24,0,0,0,0,0,0,0}, (const void *)(gm_c93ej5uj8iv), {23,0,0,0,0,0,0,0}, (const void *)(gm_cvlofh4n4fn), {23,0,0,0,0,0,0,0}, (const void *)(gm_chte96lluql), {7,0,0,0,0,0,0,0}, (const void *)(gm_cftccdhogk8), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4p2ptsmdc2), {12,0,0,0,0,0,0,0}, (const void *)(gm_cqr6ubb00in), {12,0,0,0,0,0,0,0}, (const void *)(gm_cag3sdv82dh), {12,0,0,0,0,0,0,0}, (const void *)(gm_ch2s32ta74n), {12,0,0,0,0,0,0,0}, (const void *)(gm_crqn2hqum7t), {8,0,0,0,0,0,0,0}, (const void *)(gm_c80vmag7l8u), {9,0,0,0,0,0,0,0}, (const void *)(gm_chsleolm0d9), {15,0,0,0,0,0,0,0}, (const void *)(gm_ckjf1nt83eq), {15,0,0,0,0,0,0,0}, (const void *)(gm_cn39aftubvb), {14,0,0,0,0,0,0,0}, (const void *)(gm_ce9ti5sap45), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjfbihfba63), {12,0,0,0,0,0,0,0}, (const void *)(gm_cq6dcqhohsu), {5,0,0,0,0,0,0,0}, (const void *)(gm_cuuab1rhoba), {9,0,0,0,0,0,0,0}, (const void *)(gm_c40pf0fqr69), {6,0,0,0,0,0,0,0}, (const void *)(gm_c316d910rvf), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct41jj7gk4g), {11,0,0,0,0,0,0,0}, (const void *)(gm_c94kuj84e8v), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4sjpr49o4p), {9,0,0,0,0,0,0,0}, (const void *)(gm_cf8rlg1sffj), {14,0,0,0,0,0,0,0}, (const void *)(gm_cfjps1i0pnl), {6,0,0,0,0,0,0,0}, (const void *)(gm_crml3lc93qp), {9,0,0,0,0,0,0,0}, (const void *)(gm_c68irsk04ae), {13,0,0,0,0,0,0,0}, (const void *)(gm_crcgnu65ial), {12,0,0,0,0,0,0,0}, (const void *)(gm_c3vbd98g87n), {11,0,0,0,0,0,0,0}, (const void *)(gm_ci7l5qvf9jm), {9,0,0,0,0,0,0,0}, (const void *)(gm_c2q42k8cm58), {10,0,0,0,0,0,0,0}, (const void *)(gm_ca88ugosa2n), {12,0,0,0,0,0,0,0}, (const void *)(gm_csfnukl66ru), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8843867g3h), {15,0,0,0,0,0,0,0}, (const void *)(gm_c6u2sqpstrr), {12,0,0,0,0,0,0,0}, (const void *)(gm_cc0dlqg8k94), {10,0,0,0,0,0,0,0}, (const void *)(gm_cjepp7s1ddq), {12,0,0,0,0,0,0,0}, (const void *)(gm_cqup8s7mmp3), {10,0,0,0,0,0,0,0}, (const void *)(gm_c4l4tqvests), {14,0,0,0,0,0,0,0}, (const void *)(gm_cccmkhmlels), {9,0,0,0,0,0,0,0}, (const void *)(gm_crb2a1magl6), {10,0,0,0,0,0,0,0}, (const void *)(gm_capkbpuc2s9), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct83omg0g7h), {12,0,0,0,0,0,0,0}, (const void *)(gm_cdj0unvh1bb), {15,0,0,0,0,0,0,0}, (const void *)(gm_cd0ooam1481), {16,0,0,0,0,0,0,0}, (const void *)(gm_ch2tv6khdi5), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6ruh7hosfs), {12,0,0,0,0,0,0,0}, (const void *)(gm_c72rfh7n5e4), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6o42htcqds), {17,0,0,0,0,0,0,0}, (const void *)(gm_cv74hut9bbc), {9,0,0,0,0,0,0,0}, (const void *)(gm_c36ihkcguof), {10,0,0,0,0,0,0,0}, (const void *)(gm_csn4i4plhpp), {13,0,0,0,0,0,0,0}, (const void *)(gm_csov9o3trgf), {10,0,0,0,0,0,0,0}, (const void *)(gm_cgg416tgmls), {10,0,0,0,0,0,0,0}, (const void *)(gm_cp266kbnvsf), {9,0,0,0,0,0,0,0}, (const void *)(gm_cbhjt2ahfk9), {12,0,0,0,0,0,0,0}, (const void *)(gm_cvrheor6ftu), {5,0,0,0,0,0,0,0}, (const void *)(gm_ccgku84rt4a), {6,0,0,0,0,0,0,0}, (const void *)(gm_cr7f7r7qv7f), {13,0,0,0,0,0,0,0}, (const void *)(gm_cogcpohoor8), {12,0,0,0,0,0,0,0}, (const void *)(gm_c5tgbrj8hds), {11,0,0,0,0,0,0,0}, (const void *)(gm_c0nlmt7bcdk), {9,0,0,0,0,0,0,0}, (const void *)(gm_chvjmfm3iid), {11,0,0,0,0,0,0,0}, (const void *)(gm_cac969a2r7a), {9,0,0,0,0,0,0,0}, (const void *)(gm_chb4pt14lo6), {15,0,0,0,0,0,0,0}, (const void *)(gm_c4oqdlpr0fi), {17,0,0,0,0,0,0,0}, (const void *)(gm_csbba7bag34), {10,0,0,0,0,0,0,0}, (const void *)(gm_c5ilplv4a0u), {16,0,0,0,0,0,0,0}, (const void *)(gm_ccoig855u6k), {12,0,0,0,0,0,0,0}, (const void *)(gm_c36slnr6ple), {15,0,0,0,0,0,0,0}, (const void *)(gm_c01gaoqh55o), {11,0,0,0,0,0,0,0}, (const void *)(gm_clvdmrkpm51), {11,0,0,0,0,0,0,0}, (const void *)(gm_ceh9f3gl1tg), {10,0,0,0,0,0,0,0}, (const void *)(gm_c7rk3hjaohl), {10,0,0,0,0,0,0,0}, (const void *)(gm_ct3on2l7i38), {12,0,0,0,0,0,0,0}, (const void *)(gm_clsh76t6bo9), {9,0,0,0,0,0,0,0}, (const void *)(gm_cman9fsl472), {14,0,0,0,0,0,0,0}, (const void *)(gm_ceuforcgppl), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbph08khm40), {11,0,0,0,0,0,0,0}, (const void *)(gm_carb0565if5), {13,0,0,0,0,0,0,0}, (const void *)(gm_cehlvei7v8n), {11,0,0,0,0,0,0,0}, (const void *)(gm_cofbl9q2ue4), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjj0aquhl79), {10,0,0,0,0,0,0,0}, (const void *)(gm_cu7gvpvejkj), {15,0,0,0,0,0,0,0}, (const void *)(gm_csiv066n72o), {12,0,0,0,0,0,0,0}, (const void *)(gm_cs6s7v639a0), {14,0,0,0,0,0,0,0}, (const void *)(gm_cu213jmfpqn), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6a6lemm507), {10,0,0,0,0,0,0,0}, (const void *)(gm_ctju58ku3ii), {13,0,0,0,0,0,0,0}, (const void *)(gm_c8h2j76ib2q), {7,0,0,0,0,0,0,0}, (const void *)(gm_ct0eddedmbb), {10,0,0,0,0,0,0,0}, (const void *)(gm_cai8do5nnos), {12,0,0,0,0,0,0,0}, (const void *)(gm_cujfg422jn8), {15,0,0,0,0,0,0,0}, (const void *)(gm_csr2183pnuk), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3b3l64v0eo), {13,0,0,0,0,0,0,0}, (const void *)(gm_cljqoacb7bf), {10,0,0,0,0,0,0,0}, (const void *)(gm_cn95gmhnbif), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5iaghtnr5e), {12,0,0,0,0,0,0,0}, (const void *)(gm_cro47dfv1s6), {10,0,0,0,0,0,0,0}, (const void *)(gm_cp1oa1pobus), {15,0,0,0,0,0,0,0}, (const void *)(gm_c2egljd9dm3), {13,0,0,0,0,0,0,0}, (const void *)(gm_c85q73mq49r), {7,0,0,0,0,0,0,0}, (const void *)(gm_cpf61jac4qd), {13,0,0,0,0,0,0,0}, (const void *)(gm_cilk3mneeq4), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctj1hnov34f), {11,0,0,0,0,0,0,0}, (const void *)(gm_cevrricth6f), {12,0,0,0,0,0,0,0}, (const void *)(gm_cou7r3820fq), {8,0,0,0,0,0,0,0}, (const void *)(gm_ccea1cu3evr), {8,0,0,0,0,0,0,0}, (const void *)(gm_cquh14scu4k), {9,0,0,0,0,0,0,0}, (const void *)(gm_ct1o6625t5m), {6,0,0,0,0,0,0,0}, (const void *)(gm_cipv60gsurt), {10,0,0,0,0,0,0,0}, (const void *)(gm_cptrt2j3dt2), {7,0,0,0,0,0,0,0}, (const void *)(gm_c2trmq1b5s4), {10,0,0,0,0,0,0,0}, (const void *)(gm_c50ub8ggd90), {11,0,0,0,0,0,0,0}, (const void *)(gm_caubdu4i5t4), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbv02qcis58), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3ekurcro80), {12,0,0,0,0,0,0,0}, (const void *)(gm_cffvn27h3lg), {16,0,0,0,0,0,0,0}, (const void *)(gm_cpv27et0jgg), {15,0,0,0,0,0,0,0}, (const void *)(gm_clhor75lv3k), {11,0,0,0,0,0,0,0}, (const void *)(gm_crnlbju9ivm), {15,0,0,0,0,0,0,0}, (const void *)(gm_cidnm84ug7d), {8,0,0,0,0,0,0,0}, (const void *)(gm_c822q9jok97), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4oh7e1m47g), {15,0,0,0,0,0,0,0}, (const void *)(gm_c67otvpcf53), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnlpu4psig9), {14,0,0,0,0,0,0,0}, (const void *)(gm_chk3efrbh24), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5c8st5d5hn), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1hrtm4f1jg), {13,0,0,0,0,0,0,0}, (const void *)(gm_cm25l2aacg5), {12,0,0,0,0,0,0,0}, (const void *)(gm_chajopia355), {18,0,0,0,0,0,0,0}, (const void *)(gm_c5ehgcl5vds), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3cs1v8d695), {18,0,0,0,0,0,0,0}, (const void *)(gm_cq65bpponuf), {15,0,0,0,0,0,0,0}, (const void *)(gm_c56selsi0qu), {13,0,0,0,0,0,0,0}, (const void *)(gm_cdq4077g2jv), {18,0,0,0,0,0,0,0}, (const void *)(gm_c8ki2tjrrgn), {14,0,0,0,0,0,0,0}, (const void *)(gm_ca20oine29q), {15,0,0,0,0,0,0,0}, (const void *)(gm_c92jm9f2sd4), {8,0,0,0,0,0,0,0}, (const void *)(gm_cgohejn0ts3), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd36v3hiaml), {7,0,0,0,0,0,0,0}, (const void *)(gm_cd12bm8ugbu), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct7usa9urcc), {15,0,0,0,0,0,0,0}, (const void *)(gm_cknark21q5r), {14,0,0,0,0,0,0,0}, (const void *)(gm_c59i30fhdc2), {8,0,0,0,0,0,0,0}, (const void *)(gm_cg85un4er8h), {9,0,0,0,0,0,0,0}, (const void *)(gm_c4hehfl7hgn), {13,0,0,0,0,0,0,0}, (const void *)(gm_cpv8q3cvu2p), {12,0,0,0,0,0,0,0}, (const void *)(gm_c38364s6apt), {17,0,0,0,0,0,0,0}, (const void *)(gm_cfqgthsghmv), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbh36bgfnar), {10,0,0,0,0,0,0,0}, (const void *)(gm_cg3fqh0m5gc), {10,0,0,0,0,0,0,0}, (const void *)(gm_cln48a3oluf), {9,0,0,0,0,0,0,0}, (const void *)(gm_chs8g9dltmm), {12,0,0,0,0,0,0,0}, (const void *)(gm_c5j2c66qu9e), {11,0,0,0,0,0,0,0}, (const void *)(gm_cdfei2gf9ft), {9,0,0,0,0,0,0,0}, (const void *)(gm_curkurnbk5d), {14,0,0,0,0,0,0,0}, (const void *)(gm_c4ostgccbmq), {14,0,0,0,0,0,0,0}, (const void *)(gm_ciel6i9i2bh), {8,0,0,0,0,0,0,0}, (const void *)(gm_c87t31li0j9), {17,0,0,0,0,0,0,0}, (const void *)(gm_cqut8mgmf1n), {17,0,0,0,0,0,0,0}, (const void *)(gm_cusus037nj0), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3drlshk5rc), {15,0,0,0,0,0,0,0}, (const void *)(gm_c99s63cmo2h), {11,0,0,0,0,0,0,0}, (const void *)(gm_ctnj115r4jp), {15,0,0,0,0,0,0,0}, (const void *)(gm_ck2g8949psr), {9,0,0,0,0,0,0,0}, (const void *)(gm_clor2slrtet), {11,0,0,0,0,0,0,0}, (const void *)(gm_caahfgdch1d), {14,0,0,0,0,0,0,0}, (const void *)(gm_cn628oc7aoh), {16,0,0,0,0,0,0,0}, (const void *)(gm_cpq1nr110g3), {10,0,0,0,0,0,0,0}, (const void *)(gm_c5dlo0d32aa), {14,0,0,0,0,0,0,0}, (const void *)(gm_c8c9mkfb6kh), {10,0,0,0,0,0,0,0}, (const void *)(gm_c7odinffad0), {15,0,0,0,0,0,0,0}, (const void *)(gm_cr3ib1pptua), {12,0,0,0,0,0,0,0}, (const void *)(gm_co0cbjfonfv), {16,0,0,0,0,0,0,0}, (const void *)(gm_chpr2ket4m3), {12,0,0,0,0,0,0,0}, (const void *)(gm_c1takashe80), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbd4ft7knaf), {14,0,0,0,0,0,0,0}, (const void *)(gm_c1lbb4196og), {18,0,0,0,0,0,0,0}, (const void *)(gm_c94hplnact9), {10,0,0,0,0,0,0,0}, (const void *)(gm_c5gtp3kq0ok), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbra4jcgpgo), {10,0,0,0,0,0,0,0}, (const void *)(gm_cihuefdrj5t), {14,0,0,0,0,0,0,0}, (const void *)(gm_cf6f75ea3k4), {11,0,0,0,0,0,0,0}, (const void *)(gm_cncltdnrnld), {8,0,0,0,0,0,0,0}, (const void *)(gm_clrm53haecu), {13,0,0,0,0,0,0,0}, (const void *)(gm_cn2rda1ckd7), {13,0,0,0,0,0,0,0}, (const void *)(gm_chomfaepalv), {9,0,0,0,0,0,0,0}, (const void *)(gm_cf3ra0e1625), {10,0,0,0,0,0,0,0}, (const void *)(gm_cqedcc1mk23), {11,0,0,0,0,0,0,0}, (const void *)(gm_cm24oivps3l), {12,0,0,0,0,0,0,0}, (const void *)(gm_c3h1kkjmu5v), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0hanc97390), {9,0,0,0,0,0,0,0}, (const void *)(gm_cn9fr6i9ump), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0o2jo1m96h), {9,0,0,0,0,0,0,0}, (const void *)(gm_c4tcbe9jban), {8,0,0,0,0,0,0,0}, (const void *)(gm_cng3lt9bf9u), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnringectn0), {12,0,0,0,0,0,0,0}, (const void *)(gm_cp1dmehdtaj), {12,0,0,0,0,0,0,0}, (const void *)(gm_ce2okrphmeg), {13,0,0,0,0,0,0,0}, (const void *)(gm_cvisg4bnu9a), {15,0,0,0,0,0,0,0}, (const void *)(gm_c51pcr09i1u), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct2qpf08s2e), {7,0,0,0,0,0,0,0}, (const void *)(gm_c0ts7tflhuk), {6,0,0,0,0,0,0,0}, (const void *)(gm_cqbek55cllf), {10,0,0,0,0,0,0,0}, (const void *)(gm_c6lsn1tveft), {11,0,0,0,0,0,0,0}, (const void *)(gm_cdk2l260p1q), {11,0,0,0,0,0,0,0}, (const void *)(gm_c80uuh31brb), {8,0,0,0,0,0,0,0}, (const void *)(gm_cnm1ug9pejq), {7,0,0,0,0,0,0,0}, (const void *)(gm_c5ohderdh1j), {8,0,0,0,0,0,0,0}, (const void *)(gm_cl3p8kgjqv6), {17,0,0,0,0,0,0,0}, (const void *)(gm_c6urv25bcat), {11,0,0,0,0,0,0,0}, (const void *)(gm_cg961ecpekg), {12,0,0,0,0,0,0,0}, (const void *)(gm_ctt06pmhrej), {12,0,0,0,0,0,0,0}, (const void *)(gm_cshp2ninktm), {12,0,0,0,0,0,0,0}, (const void *)(gm_c46pkcjofv1), {14,0,0,0,0,0,0,0}, (const void *)(gm_cih80n9cnp6), {12,0,0,0,0,0,0,0}, (const void *)(gm_cr424mijfmn), {8,0,0,0,0,0,0,0}, (const void *)(gm_c4p5f35fp7m), {12,0,0,0,0,0,0,0}, (const void *)(gm_cd1b3a15hr3), {8,0,0,0,0,0,0,0}, (const void *)(gm_ccet15eruv9), {13,0,0,0,0,0,0,0}, (const void *)(gm_chtvo36v3s2), {12,0,0,0,0,0,0,0}, (const void *)(gm_cfo4boe4fnj), {14,0,0,0,0,0,0,0}, (const void *)(gm_cf963n3et3b), {12,0,0,0,0,0,0,0}, (const void *)(gm_ca5hg9un8dg), {11,0,0,0,0,0,0,0}, (const void *)(gm_cfr4cv5hq4p), {13,0,0,0,0,0,0,0}, (const void *)(gm_cn272phb9hm), {17,0,0,0,0,0,0,0}, (const void *)(gm_cc7ltkgnetv), {11,0,0,0,0,0,0,0}, (const void *)(gm_c2rgfa28ui3), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjbgkiat475), {11,0,0,0,0,0,0,0}, (const void *)(gm_c118f96i9gs), {19,0,0,0,0,0,0,0}, (const void *)(gm_ciu45kni1pf), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9ev6kdepto), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqlq1ch69k9), {7,0,0,0,0,0,0,0}, (const void *)(gm_cc1iltmfemi), {15,0,0,0,0,0,0,0}, (const void *)(gm_cgjqq4pvlse), {9,0,0,0,0,0,0,0}, (const void *)(gm_ccifdahc2t8), {12,0,0,0,0,0,0,0}, (const void *)(gm_c57ng152nvu), {10,0,0,0,0,0,0,0}, (const void *)(gm_cmfqg33q084), {11,0,0,0,0,0,0,0}, (const void *)(gm_chdh1lijjjk), {10,0,0,0,0,0,0,0}, (const void *)(gm_c6lot4mg1b6), {14,0,0,0,0,0,0,0}, (const void *)(gm_cktt0alse92), {13,0,0,0,0,0,0,0}, (const void *)(gm_c95j94987jh), {13,0,0,0,0,0,0,0}, (const void *)(gm_cc8hcbtr944), {12,0,0,0,0,0,0,0}, (const void *)(gm_cro12otqfgk), {12,0,0,0,0,0,0,0}, (const void *)(gm_cn2ii429ii4), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0o23vmanv5), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9ca6n98r8v), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfkdv4opd7v), {12,0,0,0,0,0,0,0}, (const void *)(gm_c7c79b023ph), {18,0,0,0,0,0,0,0}, (const void *)(gm_cif8584u5ji), {17,0,0,0,0,0,0,0}, (const void *)(gm_c3rccbsbpqo), {16,0,0,0,0,0,0,0}, (const void *)(gm_cg0lhv0lo6t), {10,0,0,0,0,0,0,0}, (const void *)(gm_camecpif0d4), {10,0,0,0,0,0,0,0}, (const void *)(gm_cqjqklhkumj), {18,0,0,0,0,0,0,0}, (const void *)(gm_cnndpq19cjm), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0ddi5g0pl4), {10,0,0,0,0,0,0,0}, (const void *)(gm_cqdsm96fqcg), {14,0,0,0,0,0,0,0}, (const void *)(gm_clmtae80r8q), {10,0,0,0,0,0,0,0}, (const void *)(gm_cn1t5riok43), {10,0,0,0,0,0,0,0}, (const void *)(gm_c9fg76qu23u), {11,0,0,0,0,0,0,0}, (const void *)(gm_c3pju9q9lgj), {9,0,0,0,0,0,0,0}, (const void *)(gm_cqhg57kpvb6), {15,0,0,0,0,0,0,0}, (const void *)(gm_cthjhcehb2p), {13,0,0,0,0,0,0,0}, (const void *)(gm_c2sr4uoe243), {13,0,0,0,0,0,0,0}, (const void *)(gm_ca5hq7kj40a), {13,0,0,0,0,0,0,0}, (const void *)(gm_cktqqpmdn2s), {9,0,0,0,0,0,0,0}, (const void *)(gm_cdh6spsokkg), {13,0,0,0,0,0,0,0}, (const void *)(gm_ciqn7ufpaql), {12,0,0,0,0,0,0,0}, (const void *)(gm_cp8396oggrg), {10,0,0,0,0,0,0,0}, (const void *)(gm_cd4ia57jnps), {15,0,0,0,0,0,0,0}, (const void *)(gm_cege1ubo1vc), {9,0,0,0,0,0,0,0}, (const void *)(gm_cfsauf9t7k5), {10,0,0,0,0,0,0,0}, (const void *)(gm_cdid4acqdo8), {10,0,0,0,0,0,0,0}, (const void *)(gm_cv2mgovg0nv), {11,0,0,0,0,0,0,0}, (const void *)(gm_c6qsa3g94fj), {11,0,0,0,0,0,0,0}, (const void *)(gm_crdutjkl85f), {15,0,0,0,0,0,0,0}, (const void *)(gm_c2d4ndbjgps), {12,0,0,0,0,0,0,0}, (const void *)(gm_chm7lo6b629), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5213rq2lqr), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5v868sj1i8), {10,0,0,0,0,0,0,0}, (const void *)(gm_cv84gnve51f), {13,0,0,0,0,0,0,0}, (const void *)(gm_cm2uhqvlhro), {19,0,0,0,0,0,0,0}, (const void *)(gm_clc27e4bq6n), {12,0,0,0,0,0,0,0}, (const void *)(gm_c73nfhljl7i), {11,0,0,0,0,0,0,0}, (const void *)(gm_c1epc887t3g), {14,0,0,0,0,0,0,0}, (const void *)(gm_c54rrtrba0i), {10,0,0,0,0,0,0,0}, (const void *)(gm_c2bfvdl6qld), {10,0,0,0,0,0,0,0}, (const void *)(gm_cvrr5rqb7pt), {11,0,0,0,0,0,0,0}, (const void *)(gm_c2t7r5i5au6), {6,0,0,0,0,0,0,0}, (const void *)(gm_cpn5c1um6gc), {12,0,0,0,0,0,0,0}, (const void *)(gm_cp060cssbnf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cvmb9q9bd7u), {19,0,0,0,0,0,0,0}, (const void *)(gm_c93hndr3lm9), {19,0,0,0,0,0,0,0}, (const void *)(gm_c3ainqjenmj), {14,0,0,0,0,0,0,0}, (const void *)(gm_cadd3g30kfq), {7,0,0,0,0,0,0,0}, (const void *)(gm_cuni1h6ldi5), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4fa4646s1t), {7,0,0,0,0,0,0,0}, (const void *)(gm_c6djs8p00ld), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbtj5j70otp), {11,0,0,0,0,0,0,0}, (const void *)(gm_c8g25ougq82), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqbudh2ptk5), {9,0,0,0,0,0,0,0}, (const void *)(gm_co2lra7vulr), {14,0,0,0,0,0,0,0}, (const void *)(gm_cv1svsri6i5), {7,0,0,0,0,0,0,0}, (const void *)(gm_chjtn114psk), {16,0,0,0,0,0,0,0}, (const void *)(gm_c5ddeciv675), {11,0,0,0,0,0,0,0}, (const void *)(gm_c1l457tltj2), {12,0,0,0,0,0,0,0}, (const void *)(gm_c7mipt6om3j), {14,0,0,0,0,0,0,0}, (const void *)(gm_cvdfrgo1fs4), {11,0,0,0,0,0,0,0}, (const void *)(gm_cquofh9gv7c), {12,0,0,0,0,0,0,0}, (const void *)(gm_crkc0uae5js), {16,0,0,0,0,0,0,0}, (const void *)(gm_c6ggm2f8q54), {16,0,0,0,0,0,0,0}, (const void *)(gm_casj8gs3seh), {12,0,0,0,0,0,0,0}, (const void *)(gm_cigp0jprljt), {16,0,0,0,0,0,0,0}, (const void *)(gm_cinevnpr3dq), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6lbmr3n42d), {16,0,0,0,0,0,0,0}, (const void *)(gm_c23m621m94o), {8,0,0,0,0,0,0,0}, (const void *)(gm_cgvd9dclgt2), {14,0,0,0,0,0,0,0}, (const void *)(gm_chhkgqan6t7), {12,0,0,0,0,0,0,0}, (const void *)(gm_crc4lb9aal1), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbt4cum8ogi), {10,0,0,0,0,0,0,0}, (const void *)(gm_ct9vvt9oja7), {9,0,0,0,0,0,0,0}, (const void *)(gm_c9gh87nt0vm), {6,0,0,0,0,0,0,0}, (const void *)(gm_c8q3u6laa0v), {15,0,0,0,0,0,0,0}, (const void *)(gm_catmsfmll4e), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnhhlkblj91), {10,0,0,0,0,0,0,0}, (const void *)(gm_c5412p6ojr1), {10,0,0,0,0,0,0,0}, (const void *)(gm_c7gbd176fal), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6c03jkdsr7), {17,0,0,0,0,0,0,0}, (const void *)(gm_c2r0tn86jm1), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3ca1pc4tbv), {13,0,0,0,0,0,0,0}, (const void *)(gm_cv6967b591e), {9,0,0,0,0,0,0,0}, (const void *)(gm_cmtghg3p0tb), {12,0,0,0,0,0,0,0}, (const void *)(gm_cnp4ifehbgh), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbpnb80vvaq), {20,0,0,0,0,0,0,0}, (const void *)(gm_cqqk9kt7ok7), {11,0,0,0,0,0,0,0}, (const void *)(gm_co91a1lg0ad), {18,0,0,0,0,0,0,0}, (const void *)(gm_cvaongd3r16), {21,0,0,0,0,0,0,0}, (const void *)(gm_c68khi799u0), {18,0,0,0,0,0,0,0}, (const void *)(gm_c5vlmlnthab), {17,0,0,0,0,0,0,0}, (const void *)(gm_cc689p8vi5a), {17,0,0,0,0,0,0,0}, (const void *)(gm_c3ag9479d9n), {23,0,0,0,0,0,0,0}, (const void *)(gm_c33ebkphpmv), {24,0,0,0,0,0,0,0}, (const void *)(gm_cc3jurcbm0e), {22,0,0,0,0,0,0,0}, (const void *)(gm_cdj6gl8a3dh), {22,0,0,0,0,0,0,0}, (const void *)(gm_cn8uabhb7a9), {23,0,0,0,0,0,0,0}, (const void *)(gm_cfa76gofdfm), {20,0,0,0,0,0,0,0}, (const void *)(gm_cjfsrmb8vv8), {24,0,0,0,0,0,0,0}, (const void *)(gm_cou05aglohc), {23,0,0,0,0,0,0,0}, (const void *)(gm_c6rhvvvl6gk), {16,0,0,0,0,0,0,0}, (const void *)(gm_c8f8cfi7kos), {16,0,0,0,0,0,0,0}, (const void *)(gm_cv7qb6ojs8u), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbfgd8gq72d), {17,0,0,0,0,0,0,0}, (const void *)(gm_cpgu9hj38k0), {13,0,0,0,0,0,0,0}, (const void *)(gm_c2a3558lfve), {18,0,0,0,0,0,0,0}, (const void *)(gm_ch79ufn7ic1), {13,0,0,0,0,0,0,0}, (const void *)(gm_cc4op582unb), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9vtlq5nq7n), {17,0,0,0,0,0,0,0}, (const void *)(gm_c1dkvv49br2), {20,0,0,0,0,0,0,0}, (const void *)(gm_cfflhsldei7), {20,0,0,0,0,0,0,0}, (const void *)(gm_co6n7msb4g1), {21,0,0,0,0,0,0,0}, (const void *)(gm_chvvcj7hrn4), {20,0,0,0,0,0,0,0}, (const void *)(gm_cada944hsg8), {22,0,0,0,0,0,0,0}, (const void *)(gm_c80uq9p7h68), {21,0,0,0,0,0,0,0}, (const void *)(gm_cv2erglbkbo), {21,0,0,0,0,0,0,0}, (const void *)(gm_cd3pr91v86j), {20,0,0,0,0,0,0,0}, (const void *)(gm_c19kgiegr89), {15,0,0,0,0,0,0,0}, (const void *)(gm_con1jeeire9), {18,0,0,0,0,0,0,0}, (const void *)(gm_cqvq3lrkq1h), {16,0,0,0,0,0,0,0}, (const void *)(gm_c9u9j58cjg2), {17,0,0,0,0,0,0,0}, (const void *)(gm_celsg2idnv3), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0je7j0h71o), {23,0,0,0,0,0,0,0}, (const void *)(gm_cickc92n19b), {15,0,0,0,0,0,0,0}, (const void *)(gm_ca6vkq8794v), {14,0,0,0,0,0,0,0}, (const void *)(gm_cf5cqgo8lpm), {17,0,0,0,0,0,0,0}, (const void *)(gm_clet1lkkat5), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmtmlt088hg), {16,0,0,0,0,0,0,0}, (const void *)(gm_c5l43506bj1), {16,0,0,0,0,0,0,0}, (const void *)(gm_copmjmj8vpd), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmlebej92ku), {18,0,0,0,0,0,0,0}, (const void *)(gm_ck65j1jct3m), {13,0,0,0,0,0,0,0}, (const void *)(gm_cj9u7mka3ki), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3tda66lp1g), {14,0,0,0,0,0,0,0}, (const void *)(gm_cam8uu0f2q1), {21,0,0,0,0,0,0,0}, (const void *)(gm_co95a56cjdj), {18,0,0,0,0,0,0,0}, (const void *)(gm_c532i2qj49b), {17,0,0,0,0,0,0,0}, (const void *)(gm_cdmjoiku6kf), {15,0,0,0,0,0,0,0}, (const void *)(gm_cvq8l11lkba), {16,0,0,0,0,0,0,0}, (const void *)(gm_ca9rshkcbaf), {17,0,0,0,0,0,0,0}, (const void *)(gm_cr913cake0u), {15,0,0,0,0,0,0,0}, (const void *)(gm_cq51u91psft), {18,0,0,0,0,0,0,0}, (const void *)(gm_co1touf6pvm), {16,0,0,0,0,0,0,0}, (const void *)(gm_c7fdlite7fa), {18,0,0,0,0,0,0,0}, (const void *)(gm_ccdl21t965b), {16,0,0,0,0,0,0,0}, (const void *)(gm_crgae5fpah2), {20,0,0,0,0,0,0,0}, (const void *)(gm_co3alo3qvgf), {15,0,0,0,0,0,0,0}, (const void *)(gm_cnmmbketou1), {17,0,0,0,0,0,0,0}, (const void *)(gm_cbmt55lnm7v), {22,0,0,0,0,0,0,0}, (const void *)(gm_c7dsof1p73d), {20,0,0,0,0,0,0,0}, (const void *)(gm_c685d27tn1b), {17,0,0,0,0,0,0,0}, (const void *)(gm_cau90knh246), {12,0,0,0,0,0,0,0}, (const void *)(gm_csrojomgnd9), {16,0,0,0,0,0,0,0}, (const void *)(gm_ctub3224vk0), {18,0,0,0,0,0,0,0}, (const void *)(gm_cbkg1oq7b4o), {24,0,0,0,0,0,0,0}, (const void *)(gm_cs2cvct5uet), {14,0,0,0,0,0,0,0}, (const void *)(gm_chha0770svm), {17,0,0,0,0,0,0,0}, (const void *)(gm_cv4uou2k7mr), {18,0,0,0,0,0,0,0}, (const void *)(gm_c8eeuhjs5cm), {17,0,0,0,0,0,0,0}, (const void *)(gm_c11rbgf33oe), {17,0,0,0,0,0,0,0}, (const void *)(gm_c7krhje9438), {21,0,0,0,0,0,0,0}, (const void *)(gm_cd9jlt4lbo4), {22,0,0,0,0,0,0,0}, (const void *)(gm_ctkqof2te5d), {18,0,0,0,0,0,0,0}, (const void *)(gm_c6g1mnqos4u), {12,0,0,0,0,0,0,0}, (const void *)(gm_chvcqtskbjs), {15,0,0,0,0,0,0,0}, (const void *)(gm_ccdv6d4b72v), {22,0,0,0,0,0,0,0}, (const void *)(gm_chabhl0om3s), {20,0,0,0,0,0,0,0}, (const void *)(gm_cd52rud9bb3), {18,0,0,0,0,0,0,0}, (const void *)(gm_cv0jrdf89cs), {12,0,0,0,0,0,0,0}, (const void *)(gm_cj2fjrqtt2d), {18,0,0,0,0,0,0,0}, (const void *)(gm_c6vt1eiun0b), {12,0,0,0,0,0,0,0}, (const void *)(gm_cuooja89pgd), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqprlc7933k), {12,0,0,0,0,0,0,0}, (const void *)(gm_carcsp4r6p4), {18,0,0,0,0,0,0,0}, (const void *)(gm_csntm2nble1), {16,0,0,0,0,0,0,0}, (const void *)(gm_cmot1l6hubj), {15,0,0,0,0,0,0,0}, (const void *)(gm_cf3cgsll1q5), {19,0,0,0,0,0,0,0}, (const void *)(gm_cnnno75lrhj), {17,0,0,0,0,0,0,0}, (const void *)(gm_ci5ih9imad3), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfcdd2dpdv5), {10,0,0,0,0,0,0,0}, (const void *)(gm_cghf5jshf9b), {16,0,0,0,0,0,0,0}, (const void *)(gm_cnoktsakc6b), {15,0,0,0,0,0,0,0}, (const void *)(gm_cerrri6f2lo), {14,0,0,0,0,0,0,0}, (const void *)(gm_csk3bbmompp), {17,0,0,0,0,0,0,0}, (const void *)(gm_ci1tbf4mqte), {17,0,0,0,0,0,0,0}, (const void *)(gm_cheq46upqe5), {15,0,0,0,0,0,0,0}, (const void *)(gm_c02nsirf6no), {16,0,0,0,0,0,0,0}, (const void *)(gm_cvrhs6ec0l0), {12,0,0,0,0,0,0,0}, (const void *)(gm_cq62gq2r61u), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbfjmqap4gq), {14,0,0,0,0,0,0,0}, (const void *)(gm_c7s7ihkh2sc), {14,0,0,0,0,0,0,0}, (const void *)(gm_c77kvmfnbcs), {12,0,0,0,0,0,0,0}, (const void *)(gm_cg1ccptes4s), {14,0,0,0,0,0,0,0}, (const void *)(gm_crvlpdiqjph), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9095c4ki15), {13,0,0,0,0,0,0,0}, (const void *)(gm_cvbf9fc7i82), {11,0,0,0,0,0,0,0}, (const void *)(gm_cv9tu098eh9), {12,0,0,0,0,0,0,0}, (const void *)(gm_cb6kl20ga9m), {15,0,0,0,0,0,0,0}, (const void *)(gm_ck26cld2a0p), {15,0,0,0,0,0,0,0}, (const void *)(gm_ct6jsvcv284), {16,0,0,0,0,0,0,0}, (const void *)(gm_c2m8q0r7mt4), {15,0,0,0,0,0,0,0}, (const void *)(gm_c3lbtkhgu9b), {18,0,0,0,0,0,0,0}, (const void *)(gm_ci2q1n4vjkr), {18,0,0,0,0,0,0,0}, (const void *)(gm_cu7be0uq9rg), {17,0,0,0,0,0,0,0}, (const void *)(gm_cogshg9sb21), {16,0,0,0,0,0,0,0}, (const void *)(gm_cir6vfjt2vb), {15,0,0,0,0,0,0,0}, (const void *)(gm_c5oo86p2v46), {15,0,0,0,0,0,0,0}, (const void *)(gm_ctcdgslgumr), {23,0,0,0,0,0,0,0}, (const void *)(gm_caefpmpmgmm), {15,0,0,0,0,0,0,0}, (const void *)(gm_cvtfea3ob31), {16,0,0,0,0,0,0,0}, (const void *)(gm_co4evu8as9k), {15,0,0,0,0,0,0,0}, (const void *)(gm_cqke6seeb9c), {14,0,0,0,0,0,0,0}, (const void *)(gm_cr07ni2frod), {15,0,0,0,0,0,0,0}, (const void *)(gm_cdv8dgptf9p), {12,0,0,0,0,0,0,0}, (const void *)(gm_cmrfq817msv), {19,0,0,0,0,0,0,0}, (const void *)(gm_c3ntgbjqdhj), {12,0,0,0,0,0,0,0}, (const void *)(gm_cn45ln193e9), {13,0,0,0,0,0,0,0}, (const void *)(gm_ceim74j0q1v), {12,0,0,0,0,0,0,0}, (const void *)(gm_c71kolrbm15), {21,0,0,0,0,0,0,0}, (const void *)(gm_clrcqb15819), {14,0,0,0,0,0,0,0}, (const void *)(gm_ci7smde2j2g), {18,0,0,0,0,0,0,0}, (const void *)(gm_cho6ejl6tqn), {22,0,0,0,0,0,0,0}, (const void *)(gm_cja4mt9jles), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5gkjm6q9lt), {18,0,0,0,0,0,0,0}, (const void *)(gm_cu273dqj6od), {17,0,0,0,0,0,0,0}, (const void *)(gm_c3nj06dcc71), {19,0,0,0,0,0,0,0}, (const void *)(gm_cuai2u7ortc), {19,0,0,0,0,0,0,0}, (const void *)(gm_cupa6c45942), {19,0,0,0,0,0,0,0}, (const void *)(gm_cqnmvk2cf4v), {17,0,0,0,0,0,0,0}, (const void *)(gm_cpgc22glj36), {16,0,0,0,0,0,0,0}, (const void *)(gm_chvsqra7fuf), {19,0,0,0,0,0,0,0}, (const void *)(gm_cgitgsnqrjd), {17,0,0,0,0,0,0,0}, (const void *)(gm_c59h4efnuab), {15,0,0,0,0,0,0,0}, (const void *)(gm_cqtinfgp910), {13,0,0,0,0,0,0,0}, (const void *)(gm_c39jf5m1abr), {18,0,0,0,0,0,0,0}, (const void *)(gm_cubtphp3pfs), {14,0,0,0,0,0,0,0}, (const void *)(gm_cli8of4ncm6), {20,0,0,0,0,0,0,0}, (const void *)(gm_clvv31aj7md), {18,0,0,0,0,0,0,0}, (const void *)(gm_cu89i7dppn1), {16,0,0,0,0,0,0,0}, (const void *)(gm_cea6ppkme5l), {15,0,0,0,0,0,0,0}, (const void *)(gm_calr4n8rba7), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0rll553bd6), {20,0,0,0,0,0,0,0}, (const void *)(gm_can6n7m9ha1), {20,0,0,0,0,0,0,0}, (const void *)(gm_cs23nd4e46u), {15,0,0,0,0,0,0,0}, (const void *)(gm_c56c7p6ctjo), {12,0,0,0,0,0,0,0}, (const void *)(gm_c73qmb2av7u), {15,0,0,0,0,0,0,0}, (const void *)(gm_ckah6uk6dho), {15,0,0,0,0,0,0,0}, (const void *)(gm_cs62pvh522b), {17,0,0,0,0,0,0,0}, (const void *)(gm_ck08ah4v6p4), {16,0,0,0,0,0,0,0}, (const void *)(gm_c69khji5tbg), {16,0,0,0,0,0,0,0}, (const void *)(gm_ct6am82hebl), {16,0,0,0,0,0,0,0}, (const void *)(gm_c9vrhgiqp2q), {14,0,0,0,0,0,0,0}, (const void *)(gm_cv2l311mdfs), {13,0,0,0,0,0,0,0}, (const void *)(gm_c01294bi8m3), {18,0,0,0,0,0,0,0}, (const void *)(gm_c9q8ttc5mna), {22,0,0,0,0,0,0,0}, (const void *)(gm_cdogos0tdvd), {20,0,0,0,0,0,0,0}, (const void *)(gm_ckgnp0bjbq2), {19,0,0,0,0,0,0,0}, (const void *)(gm_c44vpl2eshr), {21,0,0,0,0,0,0,0}, (const void *)(gm_cuefkg7q250), {20,0,0,0,0,0,0,0}, (const void *)(gm_cburnd2a4ro), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4vc67f8s42), {23,0,0,0,0,0,0,0}, (const void *)(gm_cvr41mdgo08), {21,0,0,0,0,0,0,0}, (const void *)(gm_c6qigh0sfdu), {20,0,0,0,0,0,0,0}, (const void *)(gm_cqns7sfhc3m), {24,0,0,0,0,0,0,0}, (const void *)(gm_c2n2mlukm1i), {22,0,0,0,0,0,0,0}, (const void *)(gm_cm6tglrjc82), {21,0,0,0,0,0,0,0}, (const void *)(gm_cmpiulpvhp4), {15,0,0,0,0,0,0,0}, (const void *)(gm_cgngsslplaf), {13,0,0,0,0,0,0,0}, (const void *)(gm_chv15e68ber), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqnhs2dhso0), {13,0,0,0,0,0,0,0}, (const void *)(gm_cl3ts01hlur), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4n5abdhdfm), {10,0,0,0,0,0,0,0}, (const void *)(gm_cubag6f94i3), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd2sjgica1b), {15,0,0,0,0,0,0,0}, (const void *)(gm_cl9q3f7aq9l), {14,0,0,0,0,0,0,0}, (const void *)(gm_chvvo2jbclb), {15,0,0,0,0,0,0,0}, (const void *)(gm_cns7qffialb), {14,0,0,0,0,0,0,0}, (const void *)(gm_ci5dfpamvrk), {5,0,0,0,0,0,0,0}, (const void *)(gm_cf3s11a39du), {10,0,0,0,0,0,0,0}, (const void *)(gm_chlumic9hlb), {15,0,0,0,0,0,0,0}, (const void *)(gm_cvq6rkdn9rh), {15,0,0,0,0,0,0,0}, (const void *)(gm_chonsqr4pev), {18,0,0,0,0,0,0,0}, (const void *)(gm_ch3r5v4a7rq), {14,0,0,0,0,0,0,0}, (const void *)(gm_c00a8blamb0), {7,0,0,0,0,0,0,0}, (const void *)(gm_crfebs6qrtr), {11,0,0,0,0,0,0,0}, (const void *)(gm_cgqilme3lfd), {16,0,0,0,0,0,0,0}, (const void *)(gm_c1l95kkmcok), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjqm8p7a9ed), {16,0,0,0,0,0,0,0}, (const void *)(gm_cqkanjom3vt), {11,0,0,0,0,0,0,0}, (const void *)(gm_cajk3s3mi9b), {16,0,0,0,0,0,0,0}, (const void *)(gm_cjcccc291m9), {11,0,0,0,0,0,0,0}, (const void *)(gm_cs9aj092vql), {7,0,0,0,0,0,0,0}, (const void *)(gm_c3l2f88nu83), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6hi29pptkf), {11,0,0,0,0,0,0,0}, (const void *)(gm_cohiehljma6), {16,0,0,0,0,0,0,0}, (const void *)(gm_cddttd9did1), {11,0,0,0,0,0,0,0}, (const void *)(gm_c19iqgl1kki), {8,0,0,0,0,0,0,0}, (const void *)(gm_cean3bi9rdh), {14,0,0,0,0,0,0,0}, (const void *)(gm_coj187khbu5), {14,0,0,0,0,0,0,0}, (const void *)(gm_cn2gab3o6um), {14,0,0,0,0,0,0,0}, (const void *)(gm_csh3nevh410), {12,0,0,0,0,0,0,0}, (const void *)(gm_c9cjsplcmht), {13,0,0,0,0,0,0,0}, (const void *)(gm_clhmokfc9ti), {12,0,0,0,0,0,0,0}, (const void *)(gm_ct1qg73uin5), {14,0,0,0,0,0,0,0}, (const void *)(gm_cmj4te5hjvj), {13,0,0,0,0,0,0,0}, (const void *)(gm_c24itomk3n9), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqq41rfnu45), {13,0,0,0,0,0,0,0}, (const void *)(gm_c67ajea2tgg), {16,0,0,0,0,0,0,0}, (const void *)(gm_c5uc9q8kcdk), {12,0,0,0,0,0,0,0}, (const void *)(gm_ckouco586cc), {14,0,0,0,0,0,0,0}, (const void *)(gm_cvb9dcg0bop), {13,0,0,0,0,0,0,0}, (const void *)(gm_cve3ciq86a8), {13,0,0,0,0,0,0,0}, (const void *)(gm_cuu3hl655e5), {13,0,0,0,0,0,0,0}, (const void *)(gm_cn3m4checgk), {18,0,0,0,0,0,0,0}, (const void *)(gm_cbjgoep279q), {12,0,0,0,0,0,0,0}, (const void *)(gm_ck7v81j6tat), {15,0,0,0,0,0,0,0}, (const void *)(gm_c2ggh9lhb2g), {16,0,0,0,0,0,0,0}, (const void *)(gm_cf7jbph8h06), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5vq2qb1aae), {11,0,0,0,0,0,0,0}, (const void *)(gm_cfp9mo6drjd), {9,0,0,0,0,0,0,0}, (const void *)(gm_cj5pv013bpf), {7,0,0,0,0,0,0,0}, (const void *)(gm_cgr575a6n02), {12,0,0,0,0,0,0,0}, (const void *)(gm_cn3osbnip2c), {11,0,0,0,0,0,0,0}, (const void *)(gm_c21ctqdsbeq), {14,0,0,0,0,0,0,0}, (const void *)(gm_c4h83dtiv0q), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbmtc80mjf6), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctqojfo7tnc), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3fv8i3rcgk), {13,0,0,0,0,0,0,0}, (const void *)(gm_co2h1ltlkqg), {7,0,0,0,0,0,0,0}, (const void *)(gm_ctqkr9mtaiq), {11,0,0,0,0,0,0,0}, (const void *)(gm_ccvv8ldejmt), {11,0,0,0,0,0,0,0}, (const void *)(gm_c0mhpnd4096), {13,0,0,0,0,0,0,0}, (const void *)(gm_coq7h3ujiak), {7,0,0,0,0,0,0,0}, (const void *)(gm_cf476595fq7), {8,0,0,0,0,0,0,0}, (const void *)(gm_csombk2s3b3), {14,0,0,0,0,0,0,0}, (const void *)(gm_cthranpgifc), {17,0,0,0,0,0,0,0}, (const void *)(gm_ctg7g2n68md), {12,0,0,0,0,0,0,0}, (const void *)(gm_c31tednt8hd), {9,0,0,0,0,0,0,0}, (const void *)(gm_celck9r0l4s), {9,0,0,0,0,0,0,0}, (const void *)(gm_c529l81rqfb), {12,0,0,0,0,0,0,0}, (const void *)(gm_cll2dh87ktt), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5da3u8o8le), {8,0,0,0,0,0,0,0}, (const void *)(gm_c2q7tqdkj1b), {11,0,0,0,0,0,0,0}, (const void *)(gm_cd85grtbm3j), {14,0,0,0,0,0,0,0}, (const void *)(gm_cei468u5amr), {11,0,0,0,0,0,0,0}, (const void *)(gm_cmkmcolvam5), {12,0,0,0,0,0,0,0}, (const void *)(gm_crrmco3tihr), {8,0,0,0,0,0,0,0}, (const void *)(gm_c4mbvod65k7), {12,0,0,0,0,0,0,0}, (const void *)(gm_cnhfsmfl13l), {12,0,0,0,0,0,0,0}, (const void *)(gm_c7t98pmqev9), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5mb92i5apa), {12,0,0,0,0,0,0,0}, (const void *)(gm_c3gn4jgf8uc), {13,0,0,0,0,0,0,0}, (const void *)(gm_cojm1vgob08), {9,0,0,0,0,0,0,0}, (const void *)(gm_c0qflv4jmne), {14,0,0,0,0,0,0,0}, (const void *)(gm_c8agociusog), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0pdvs4l5uo), {14,0,0,0,0,0,0,0}, (const void *)(gm_c1f0ktidbfo), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctdq3hor9l0), {15,0,0,0,0,0,0,0}, (const void *)(gm_crfgij2mbkh), {15,0,0,0,0,0,0,0}, (const void *)(gm_cakltu0lsek), {21,0,0,0,0,0,0,0}, (const void *)(gm_cenhqa15os4), {15,0,0,0,0,0,0,0}, (const void *)(gm_clbd0pj3ije), {14,0,0,0,0,0,0,0}, (const void *)(gm_ccjcvpnmd3h), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbndmmsnkgh), {10,0,0,0,0,0,0,0}, (const void *)(gm_c7a47asc85t), {10,0,0,0,0,0,0,0}, (const void *)(gm_cvkpbequ0oq), {8,0,0,0,0,0,0,0}, (const void *)(gm_c1too17li92), {7,0,0,0,0,0,0,0}, (const void *)(gm_cm0j6t4jl0d), {13,0,0,0,0,0,0,0}, (const void *)(gm_caon1pv8a1b), {7,0,0,0,0,0,0,0}, (const void *)(gm_c247cv1ndv3), {13,0,0,0,0,0,0,0}, (const void *)(gm_cv07oj84h51), {17,0,0,0,0,0,0,0}, (const void *)(gm_c7819e3q58l), {13,0,0,0,0,0,0,0}, (const void *)(gm_cifsca3jl1p), {13,0,0,0,0,0,0,0}, (const void *)(gm_cjph43shmcu), {18,0,0,0,0,0,0,0}, (const void *)(gm_cco09somcsn), {11,0,0,0,0,0,0,0}, (const void *)(gm_c9v02slbeen), {13,0,0,0,0,0,0,0}, (const void *)(gm_ckuj86ffv9d), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9dc3qjas9o), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjn1aaeqc06), {7,0,0,0,0,0,0,0}, (const void *)(gm_cne4qobdkk6), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5666olbhu1), {10,0,0,0,0,0,0,0}, (const void *)(gm_ct6jf10h35k), {7,0,0,0,0,0,0,0}, (const void *)(gm_cjb7lp8gtq5), {6,0,0,0,0,0,0,0}, (const void *)(gm_cathcun9ose), {9,0,0,0,0,0,0,0}, (const void *)(gm_c7mi5hq858k), {11,0,0,0,0,0,0,0}, (const void *)(gm_ch7uchkhoea), {14,0,0,0,0,0,0,0}, (const void *)(gm_cuhq1607h6k), {8,0,0,0,0,0,0,0}, (const void *)(gm_cqfs8kit56o), {7,0,0,0,0,0,0,0}, (const void *)(gm_c6bb3egr3r5), {7,0,0,0,0,0,0,0}, (const void *)(gm_cgp6t23spcq), {7,0,0,0,0,0,0,0}, (const void *)(gm_c47l2qpded8), {10,0,0,0,0,0,0,0}, (const void *)(gm_c6afq0o24q9), {6,0,0,0,0,0,0,0}, (const void *)(gm_clhvjmk6d85), {14,0,0,0,0,0,0,0}, (const void *)(gm_cf9o2sjs7nu), {11,0,0,0,0,0,0,0}, (const void *)(gm_csqft97s62s), {11,0,0,0,0,0,0,0}, (const void *)(gm_cg06759nc5d), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbsonm6fi5k), {13,0,0,0,0,0,0,0}, (const void *)(gm_ca9q9j15j0a), {13,0,0,0,0,0,0,0}, (const void *)(gm_cunfmu6n26a), {19,0,0,0,0,0,0,0}, (const void *)(gm_c6jfcfqfgk6), {14,0,0,0,0,0,0,0}, (const void *)(gm_c7c1qq1av6h), {16,0,0,0,0,0,0,0}, (const void *)(gm_cs0pe761s8s), {12,0,0,0,0,0,0,0}, (const void *)(gm_co7q2loskcl), {17,0,0,0,0,0,0,0}, (const void *)(gm_cop6k1giopr), {15,0,0,0,0,0,0,0}, (const void *)(gm_c8fvd3tv1fs), {14,0,0,0,0,0,0,0}, (const void *)(gm_cdedq8vcjl7), {7,0,0,0,0,0,0,0}, (const void *)(gm_c3omfqd1kq3), {7,0,0,0,0,0,0,0}, (const void *)(gm_cuc4nda5ras), {14,0,0,0,0,0,0,0}, (const void *)(gm_c3dk5up6qur), {10,0,0,0,0,0,0,0}, (const void *)(gm_cuv6p68plgi), {7,0,0,0,0,0,0,0}, (const void *)(gm_c95ouchelvf), {14,0,0,0,0,0,0,0}, (const void *)(gm_c62vr6k5kdo), {11,0,0,0,0,0,0,0}, (const void *)(gm_c010t14t24f), {17,0,0,0,0,0,0,0}, (const void *)(gm_ctns1givtam), {10,0,0,0,0,0,0,0}, (const void *)(gm_c27li5svuge), {12,0,0,0,0,0,0,0}, (const void *)(gm_cj95f2ogavl), {12,0,0,0,0,0,0,0}, (const void *)(gm_c49k8nf35br), {10,0,0,0,0,0,0,0}, (const void *)(gm_csn2p6fhfp8), {10,0,0,0,0,0,0,0}, (const void *)(gm_c9h4ma03bqb), {7,0,0,0,0,0,0,0}, (const void *)(gm_cgdeo6d598g), {18,0,0,0,0,0,0,0}, (const void *)(gm_csm0vinaqbu), {20,0,0,0,0,0,0,0}, (const void *)(gm_ce0fdpv8u5n), {14,0,0,0,0,0,0,0}, (const void *)(gm_cdverrur9p8), {13,0,0,0,0,0,0,0}, (const void *)(gm_c8src9a6h03), {15,0,0,0,0,0,0,0}, (const void *)(gm_c7rq3rui6bn), {15,0,0,0,0,0,0,0}, (const void *)(gm_ct794a6ef0g), {17,0,0,0,0,0,0,0}, (const void *)(gm_c74e91pked3), {12,0,0,0,0,0,0,0}, (const void *)(gm_c1vgho7ro6a), {18,0,0,0,0,0,0,0}, (const void *)(gm_c0o97h4hho8), {17,0,0,0,0,0,0,0}, (const void *)(gm_c99virc36br), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9roadi5s37), {18,0,0,0,0,0,0,0}, (const void *)(gm_ccq9j9bc9vq), {12,0,0,0,0,0,0,0}, (const void *)(gm_cermksdj4jf), {14,0,0,0,0,0,0,0}, (const void *)(gm_cqa2rv7n0qs), {11,0,0,0,0,0,0,0}, (const void *)(gm_cpsv485lc7v), {14,0,0,0,0,0,0,0}, (const void *)(gm_cr3lg56capm), {16,0,0,0,0,0,0,0}, (const void *)(gm_cn70ctm390k), {13,0,0,0,0,0,0,0}, (const void *)(gm_cd4r2pn6h58), {15,0,0,0,0,0,0,0}, (const void *)(gm_co7i3rf4i67), {14,0,0,0,0,0,0,0}, (const void *)(gm_ced26tlh2d3), {12,0,0,0,0,0,0,0}, (const void *)(gm_cl840ri8kjk), {18,0,0,0,0,0,0,0}, (const void *)(gm_c6n61r2qptc), {14,0,0,0,0,0,0,0}}};
const gm_cq1lnrajb0n_t gm_cq1lnrajb0n[1] __attribute__((aligned(8))) = {{(const void *)(gm_cpcptcfv352), {8,0,0,0,0,0,0,0}, (const void *)(gm_cie17hi13a7), {4,0,0,0,0,0,0,0}, (const void *)(gm_cgmthqm4k28), {4,0,0,0,0,0,0,0}, (const void *)(gm_c6tree4ndtq), {7,0,0,0,0,0,0,0}, (const void *)(gm_c23ubrpmonq), {5,0,0,0,0,0,0,0}, (const void *)(gm_cbt7geuvcis), {3,0,0,0,0,0,0,0}, (const void *)(gm_ct2lajqjpjs), {3,0,0,0,0,0,0,0}, (const void *)(gm_ci0m8pkfv0i), {5,0,0,0,0,0,0,0}, (const void *)(gm_cf43he6s9c4), {3,0,0,0,0,0,0,0}, (const void *)(gm_c56aucdvsfl), {2,0,0,0,0,0,0,0}, (const void *)(gm_cutqqbo7hh7), {5,0,0,0,0,0,0,0}, (const void *)(gm_cjgbo7pf7l2), {12,0,0,0,0,0,0,0}, (const void *)(gm_cpmmcnjkqj3), {4,0,0,0,0,0,0,0}}};
const gm_crqb3tjd618_t gm_crqb3tjd618[1] __attribute__((aligned(8))) = {{(const void *)(gm_c8lries3c2a), {243,5,0,0,0,0,0,0}}};
const gm_k0gn7sac5pt_t gm_k0gn7sac5pt[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,232,0,0,0,86,0,0,0}, (const void *)(gm_sn4ua1mltfudn), {12,0,0,0,0,0,0,0}}};
const gm_k1ci04hg3pd_t gm_k1ci04hg3pd[1] __attribute__((aligned(8))) = {{(const void *)(gm_slfnv05vuf0b8), {21,0,0,0,0,0,0,0,49,1,0,0,11,0,0,0}, (const void *)(gm_srnejjd9belbk), {17,0,0,0,0,0,0,0}}};
const gm_k3iblj1j3pp_t gm_k3iblj1j3pp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbu4asq8trfta), {25,0,0,0,0,0,0,0,246,0,0,0,11,0,0,0}, (const void *)(gm_ss8mnjves3ogt), {11,0,0,0,0,0,0,0}}};
const gm_k3tfcaaorbh_t gm_k3tfcaaorbh[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,218,0,0,0,30,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_k4tv9qk28p1_t gm_k4tv9qk28p1[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,139,0,0,0,5,0,0,0}, (const void *)(gm_sjlktf1otofg9), {9,0,0,0,0,0,0,0}}};
const gm_k5kh34nepbc_t gm_k5kh34nepbc[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,252,0,0,0,24,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_k7a8icolhat_t gm_k7a8icolhat[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6unagr666v56), {21,0,0,0,0,0,0,0,52,2,0,0,18,0,0,0}, (const void *)(gm_s4jglh3q4fib8), {11,0,0,0,0,0,0,0}}};
const gm_k7k2t6l8t96_t gm_k7k2t6l8t96[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2u46tincrqmv), {24,0,0,0,0,0,0,0,69,0,0,0,11,0,0,0}, (const void *)(gm_scvsibgrrt3sc), {12,0,0,0,0,0,0,0}}};
const gm_k86ot34s4ra_t gm_k86ot34s4ra[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,93,0,0,0,39,0,0,0}, (const void *)(gm_sbr6d06ao5ra7), {15,0,0,0,0,0,0,0}}};
const gm_k9k1lj74uf9_t gm_k9k1lj74uf9[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbolq9au959ov), {23,0,0,0,0,0,0,0,10,1,0,0,16,0,0,0}, (const void *)(gm_sl18ijvhkhm7m), {7,0,0,0,0,0,0,0}}};
const gm_kb2msneonpt_t gm_kb2msneonpt[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4fmgp9ttvr01), {20,0,0,0,0,0,0,0,82,1,0,0,12,0,0,0}, (const void *)(gm_sv6lfh4csoea3), {16,0,0,0,0,0,0,0}}};
const gm_kdgvmeh732b_t gm_kdgvmeh732b[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,186,1,0,0,96,0,0,0}, (const void *)(gm_sinmpfqtbo9in), {4,0,0,0,0,0,0,0}}};
const gm_keg1hjvn27h_t gm_keg1hjvn27h[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbg7brok07hu6), {25,0,0,0,0,0,0,0,87,0,0,0,14,0,0,0}, (const void *)(gm_sijpms9e3mhjg), {13,0,0,0,0,0,0,0}}};
const gm_kf24ji180ne_t gm_kf24ji180ne[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbu4asq8trfta), {25,0,0,0,0,0,0,0,194,0,0,0,16,0,0,0}, (const void *)(gm_srvjd672a5cf5), {11,0,0,0,0,0,0,0}}};
const gm_khf6c84743d_t gm_khf6c84743d[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,152,1,0,0,16,0,0,0}, (const void *)(gm_seuvbccnpe8q7), {8,0,0,0,0,0,0,0}}};
const gm_kl5b02juaoa_t gm_kl5b02juaoa[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,5,1,0,0,69,0,0,0}, (const void *)(gm_s3123vvv2kgff), {19,0,0,0,0,0,0,0}}};
const gm_kljriag4lkq_t gm_kljriag4lkq[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,159,1,0,0,30,0,0,0}, (const void *)(gm_sm7p819bg8637), {12,0,0,0,0,0,0,0}}};
const gm_km3nbdal43j_t gm_km3nbdal43j[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,70,7,0,0,15,0,0,0}, (const void *)(gm_sispshg9ka3u6), {8,0,0,0,0,0,0,0}}};
const gm_ko83jl9mb83_t gm_ko83jl9mb83[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7hosdc1dcud), {24,0,0,0,0,0,0,0,238,1,0,0,27,0,0,0}, (const void *)(gm_sbu703qe4navl), {4,0,0,0,0,0,0,0}}};
const gm_kpkad8jkh61_t gm_kpkad8jkh61[1] __attribute__((aligned(8))) = {{(const void *)(gm_sicq0s9qknrke), {24,0,0,0,0,0,0,0,247,0,0,0,19,0,0,0}, (const void *)(gm_sr249jcbafdbm), {7,0,0,0,0,0,0,0}}};
const gm_kpktp37j0o0_t gm_kpktp37j0o0[1] __attribute__((aligned(8))) = {{(const void *)(gm_s5cfou479ljhn), {28,0,0,0,0,0,0,0,47,0,0,0,5,0,0,0}, (const void *)(gm_scj9op1emegq8), {12,0,0,0,0,0,0,0}}};
const gm_kpo0mkmmll8_t gm_kpo0mkmmll8[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,84,1,0,0,21,0,0,0}, (const void *)(gm_skvak5nkmd757), {4,0,0,0,0,0,0,0}}};
const gm_kpqgfae5odv_t gm_kpqgfae5odv[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,139,1,0,0,9,0,0,0}, (const void *)(gm_sfmb8jkfrpmiv), {7,0,0,0,0,0,0,0}}};
const gm_kqod1brhgue_t gm_kqod1brhgue[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,229,0,0,0,15,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_kqte6cf091c_t gm_kqte6cf091c[1] __attribute__((aligned(8))) = {{(const void *)(gm_s786i8duem00q), {26,0,0,0,0,0,0,0,46,1,0,0,75,0,0,0}, (const void *)(gm_sg9102k54psou), {15,0,0,0,0,0,0,0}}};
const gm_kr85ffi32os_t gm_kr85ffi32os[1] __attribute__((aligned(8))) = {{(const void *)(gm_so78814tnt5g5), {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}}};
const gm_ksdcjqjfqsj_t gm_ksdcjqjfqsj[1] __attribute__((aligned(8))) = {{(const void *)(gm_sg82mujgottmf), {24,0,0,0,0,0,0,0,109,0,0,0,10,0,0,0}, (const void *)(gm_sh89s9kbi478a), {9,0,0,0,0,0,0,0}}};
const gm_ktbnd3fuoao_t gm_ktbnd3fuoao[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,77,0,0,0,21,0,0,0}, (const void *)(gm_sbiv3c5qa6ipi), {5,0,0,0,0,0,0,0}}};
const gm_ku7kdr432ql_t gm_ku7kdr432ql[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2u46tincrqmv), {24,0,0,0,0,0,0,0,60,0,0,0,22,0,0,0}, (const void *)(gm_s797e8kr2a9qh), {13,0,0,0,0,0,0,0}}};
const gm_kubuaggm5n7_t gm_kubuaggm5n7[1] __attribute__((aligned(8))) = {{(const void *)(gm_sppn2t3g9eo6g), {23,0,0,0,0,0,0,0,99,0,0,0,33,0,0,0}, (const void *)(gm_se0psjrtkn8ee), {10,0,0,0,0,0,0,0}}};
const gm_kuj56setf23_t gm_kuj56setf23[1] __attribute__((aligned(8))) = {{(const void *)(gm_skdgk7g9hikg0), {24,0,0,0,0,0,0,0,11,1,0,0,87,0,0,0}, (const void *)(gm_s2buj1uhvd9a3), {11,0,0,0,0,0,0,0}}};
const gm_kupau0vprg2_t gm_kupau0vprg2[1] __attribute__((aligned(8))) = {{(const void *)(gm_sr4magk9naq4q), {22,0,0,0,0,0,0,0,229,0,0,0,44,0,0,0}, (const void *)(gm_spki3o9t7n682), {3,0,0,0,0,0,0,0}}};
const gm_kvs8m9lco89_t gm_kvs8m9lco89[1] __attribute__((aligned(8))) = {{(const void *)(gm_sngug8co99ok1), {25,0,0,0,0,0,0,0,228,2,0,0,32,0,0,0}, (const void *)(gm_sgp5gt1voa0tq), {11,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl028d8ncdt3eq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0elencma14kh_s[] = {NULL};
const gm_spec *const gm_tpl0emlhhlpmv0s_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0eumfheo3vtt_s[] = {NULL};
const gm_spec *const gm_tpl0p9msdiklpek_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1bno78mc58dl_s[] = {NULL};
const gm_spec *const gm_tpl1c419vqpem2n_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1esj64hm706h_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1f7c1o805fpf_s[] = {NULL};
const gm_spec *const gm_tpl1u8koiam5nmo_s[] = {NULL};
const gm_spec *const gm_tpl20a4acojo21c_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl344kemfor61g_s[] = {NULL};
const gm_spec *const gm_tpl352s0p85j412_s[] = {NULL};
const gm_spec *const gm_tpl3dk57j0u1551_s[] = {NULL};
const gm_spec *const gm_tpl3melp777ubs8_s[] = {NULL};
const gm_spec *const gm_tpl3ssq6hkk3qrj_s[] = {NULL};
const gm_spec *const gm_tpl40m4ah8dc3ae_s[] = {NULL};
const gm_spec *const gm_tpl44lhnt293q4f_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl45q9srugpqts_s[] = {NULL};
const gm_spec *const gm_tpl4n3cnfr6vo96_s[] = {NULL};
const gm_spec *const gm_tpl54tnh29jjfju_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5a2cf520ffq7_s[] = {NULL};
const gm_spec *const gm_tpl5a82k57h7h7l_s[] = {NULL};
const gm_spec *const gm_tpl5gsbuafad9iq_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl5kgb1tfsut02_s[] = {NULL};
const gm_spec *const gm_tpl5u1243j7rbdp_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl60bi48lvp2qn_s[] = {NULL};
const gm_spec *const gm_tpl6186pbdul6ge_s[] = {NULL, NULL};
const gm_spec *const gm_tpl65jqebqot15g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl68ptcev1olm6_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6itong91gv3f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6q4b2p6tude6_s[] = {NULL};
const gm_spec *const gm_tpl6r9reg6pnruq_s[] = {NULL};
const gm_spec *const gm_tpl6tu8f1h1mg85_s[] = {NULL};
const gm_spec *const gm_tpl72mtfkpkabvi_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl7jm92eald8b2_s[] = {NULL, NULL};
const gm_spec *const gm_tpl84s3o9ou695u_s[] = {NULL};
const gm_spec *const gm_tpl8gj5o7rmo2fl_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl8qng452btr2a_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8un0qv11eeom_s[] = {NULL};
const gm_spec *const gm_tpl91b7sjgnmine_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl99gkjqjgohl8_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl9jpnn57fadge_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9kqhb5r0uube_s[] = {NULL};
const gm_spec *const gm_tpl9qc0voknsp7g_s[] = {NULL};
const gm_spec *const gm_tpl9qg0hlqqke7e_s[] = {NULL};
const gm_spec *const gm_tpl9ufa4j1b7kal_s[] = {NULL, NULL};
const gm_spec *const gm_tpla0a5a633lqve_s[] = {NULL};
const gm_spec *const gm_tpla1fscog446dv_s[] = {NULL};
const gm_spec *const gm_tpla6b7o385jo3o_s[] = {NULL};
const gm_spec *const gm_tplahe2bplk207i_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplaljstchd88ft_s[] = {NULL, NULL};
const gm_spec *const gm_tplanhmvcr622qo_s[] = {NULL};
const gm_spec *const gm_tplb1gestv9ofck_s[] = {NULL, NULL};
const gm_spec *const gm_tplb5ldvki5nntc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbfelm46ug3ld_s[] = {NULL};
const gm_spec *const gm_tplc3kt858jk6jp_s[] = {NULL, NULL};
const gm_spec *const gm_tplc70rik6173ge_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplc8kkdoja48ii_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplc8t6jcht87o4_s[] = {NULL, NULL};
const gm_spec *const gm_tplcqfaq9vjn7hh_s[] = {NULL, NULL};
const gm_spec *const gm_tpld1hhk0kef14l_s[] = {NULL};
const gm_spec *const gm_tpldf3kp1n96ota_s[] = {NULL};
const gm_spec *const gm_tpldg1m204qb08c_s[] = {NULL, NULL};
const gm_spec *const gm_tpldiue2fuur0b4_s[] = {NULL, NULL};
const gm_spec *const gm_tpldqr3c69jgnqi_s[] = {NULL};
const gm_spec *const gm_tpldqrk6ll2jb23_s[] = {NULL};
const gm_spec *const gm_tpled61een8fpfm_s[] = {NULL};
const gm_spec *const gm_tplep4rfqi7to9g_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplf0dvnr2mq4ft_s[] = {NULL, NULL};
const gm_spec *const gm_tplftg0h8omro11_s[] = {NULL};
const gm_spec *const gm_tplfvnhs8b2ssfd_s[] = {NULL, NULL};
const gm_spec *const gm_tplgism5t1v67p6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplgm3gpate6ntg_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplgnbsn2vgdohk_s[] = {NULL};
const gm_spec *const gm_tplgniq1bprrgpo_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhonv8g349dv9_s[] = {NULL};
const gm_spec *const gm_tpli3i5m2srtl1a_s[] = {NULL};
const gm_spec *const gm_tpli8aunvo88ks7_s[] = {NULL};
const gm_spec *const gm_tpli8blk453jgvg_s[] = {NULL};
const gm_spec *const gm_tpliq8p2spcvq06_s[] = {NULL, NULL};
const gm_spec *const gm_tpliufjdlri3svp_s[] = {NULL, NULL};
const gm_spec *const gm_tplj0vaqlfn7orc_s[] = {NULL, NULL};
const gm_spec *const gm_tpljt2av4h7c132_s[] = {NULL};
const gm_spec *const gm_tpljveu49ijrgsk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplk1a5101vtct2_s[] = {NULL, NULL};
const gm_spec *const gm_tplk1dctbs79mmk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkj8cf8psv8p6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkjh7li83dd9g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkkvn546crm4n_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplkpqhnfan9vel_s[] = {NULL};
const gm_spec *const gm_tplkucr7969socr_s[] = {NULL};
const gm_spec *const gm_tpll738pfnpjq8c_s[] = {NULL};
const gm_spec *const gm_tpllaqikqjbb69k_s[] = {NULL};
const gm_spec *const gm_tpllcp48j1qim70_s[] = {NULL};
const gm_spec *const gm_tpllfgb42aufjqd_s[] = {NULL};
const gm_spec *const gm_tpllp752obmvr55_s[] = {NULL};
const gm_spec *const gm_tpllpopiint29pt_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplm01msh3jahhc_s[] = {NULL};
const gm_spec *const gm_tplm0hmbm6de8ke_s[] = {NULL, NULL};
const gm_spec *const gm_tplmpc7ghuokash_s[] = {NULL, NULL};
const gm_spec *const gm_tpln1ol2o7bp7d9_s[] = {NULL, NULL};
const gm_spec *const gm_tpln4hlddpv31vi_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpln94s9is0j4f3_s[] = {NULL, NULL};
const gm_spec *const gm_tplncscrjg4euhr_s[] = {NULL, NULL};
const gm_spec *const gm_tplnj652dueebni_s[] = {NULL, NULL};
const gm_spec *const gm_tplnodn319tb55r_s[] = {NULL};
const gm_spec *const gm_tplnt454lmhb7iv_s[] = {NULL};
const gm_spec *const gm_tplo203818ggfa8_s[] = {NULL};
const gm_spec *const gm_tplo86vjskljqn2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplo9jqsuhc8mto_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tploc8iqi9f2el1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplokoueqaolfmt_s[] = {NULL};
const gm_spec *const gm_tplolsc5tfmth66_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplopbg40ai4id4_s[] = {NULL};
const gm_spec *const gm_tplos5garngkrde_s[] = {NULL, NULL};
const gm_spec *const gm_tplos649kqnf7fi_s[] = {NULL, NULL};
const gm_spec *const gm_tplotost4gd8bha_s[] = {NULL, NULL};
const gm_spec *const gm_tplpfv6kueslks8_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplqfd6psgbs9nh_s[] = {NULL};
const gm_spec *const gm_tplr42r2lp0p4d1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplr658bpp0dnar_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplrfnb607u5hvd_s[] = {NULL, NULL};
const gm_spec *const gm_tplrgrenp48d2mr_s[] = {NULL};
const gm_spec *const gm_tplrodjuj3fgmsa_s[] = {NULL, NULL};
const gm_spec *const gm_tplrp27aeu2njq5_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrvl1hqu8hbkh_s[] = {NULL, NULL};
const gm_spec *const gm_tpls19nuda8st36_s[] = {NULL};
const gm_spec *const gm_tpls6cg1uub8gfo_s[] = {NULL};
const gm_spec *const gm_tpls8octb03drbp_s[] = {NULL};
const gm_spec *const gm_tplsgm949s33v8m_s[] = {NULL};
const gm_spec *const gm_tplsgvij0kno35k_s[] = {NULL, NULL};
const gm_spec *const gm_tplsj9mr6c7bq9f_s[] = {NULL, NULL};
const gm_spec *const gm_tplsm5f7cplsvdp_s[] = {NULL, NULL};
const gm_spec *const gm_tplt0qsjg06adbb_s[] = {NULL, NULL};
const gm_spec *const gm_tplt320ru9bfpdd_s[] = {NULL};
const gm_spec *const gm_tplt5hu85fc8epn_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpltdoamgi2k9f9_s[] = {NULL, NULL};
const gm_spec *const gm_tplttoavo0o7ugf_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplu0h8mqm004jg_s[] = {NULL};
const gm_spec *const gm_tplu65jn8nvmavg_s[] = {NULL};
const gm_spec *const gm_tplubod389iot6h_s[] = {NULL};
const gm_spec *const gm_tpludt9aee4n14r_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplue2kdcikgcof_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplui5jhtbi10vv_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplujib2v17rmil_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplurkkmrij8g4f_s[] = {NULL, NULL};
const gm_spec *const gm_tplurleasos6378_s[] = {NULL};
const gm_spec *const gm_tplv23k7silrvnp_s[] = {NULL};
const gm_spec *const gm_tplv5b4msneucvg_s[] = {NULL};
const gm_spec *const gm_tplvpehcchgo971_s[] = {NULL};
const gm_spec *const gm_tplvpjd91cp2l7g_s[] = {NULL, NULL};
const gm_spec *const gm_tplvqtc1muq8317_s[] = {NULL, NULL};
const gm_spec *const gm_tplvv610d042tt6_s[] = {NULL, NULL, NULL};
const gm_tmpl gm_tpl00rv7vuig9ur = {1u, gm_tpl00rv7vuig9ur_p, gm_tpl00rv7vuig9ur_i, gm_tpl00rv7vuig9ur_s};
const gm_tmpl gm_tpl05osb04qe3ad = {1u, gm_tpl05osb04qe3ad_p, gm_tpl05osb04qe3ad_i, gm_tpl05osb04qe3ad_s};
const gm_tmpl gm_tpl086m1ajg247c = {3u, gm_tpl086m1ajg247c_p, gm_tpl086m1ajg247c_i, gm_tpl086m1ajg247c_s};
const gm_tmpl gm_tpl0c6dqa77t4d7 = {2u, gm_tpl0c6dqa77t4d7_p, gm_tpl0c6dqa77t4d7_i, gm_tpl0c6dqa77t4d7_s};
const gm_tmpl gm_tpl0fpifsdum8e8 = {2u, gm_tpl0fpifsdum8e8_p, gm_tpl0fpifsdum8e8_i, gm_tpl0fpifsdum8e8_s};
const gm_tmpl gm_tpl0lggla435q5r = {1u, gm_tpl0lggla435q5r_p, gm_tpl0lggla435q5r_i, gm_tpl0lggla435q5r_s};
const gm_tmpl gm_tpl0o80ilivc5vg = {2u, gm_tpl0o80ilivc5vg_p, gm_tpl0o80ilivc5vg_i, gm_tpl0o80ilivc5vg_s};
const gm_tmpl gm_tpl0rcpsn4p91ap = {1u, gm_tpl0rcpsn4p91ap_p, gm_tpl0rcpsn4p91ap_i, gm_tpl0rcpsn4p91ap_s};
const gm_tmpl gm_tpl15v8rvh46nek = {1u, gm_tpl15v8rvh46nek_p, gm_tpl15v8rvh46nek_i, gm_tpl15v8rvh46nek_s};
const gm_tmpl gm_tpl1jgkoe8u9299 = {6u, gm_tpl1jgkoe8u9299_p, gm_tpl1jgkoe8u9299_i, gm_tpl1jgkoe8u9299_s};
const gm_tmpl gm_tpl1qq6rf1tb5ds = {1u, gm_tpl1qq6rf1tb5ds_p, gm_tpl1qq6rf1tb5ds_i, gm_tpl1qq6rf1tb5ds_s};
const gm_tmpl gm_tpl23mh8eh9cef6 = {3u, gm_tpl23mh8eh9cef6_p, gm_tpl23mh8eh9cef6_i, gm_tpl23mh8eh9cef6_s};
const gm_tmpl gm_tpl2cu8a737thpj = {3u, gm_tpl2cu8a737thpj_p, gm_tpl2cu8a737thpj_i, gm_tpl2cu8a737thpj_s};
const gm_tmpl gm_tpl2elhnsa5eket = {1u, gm_tpl2elhnsa5eket_p, gm_tpl2elhnsa5eket_i, gm_tpl2elhnsa5eket_s};
const gm_tmpl gm_tpl2gebin91ghlu = {2u, gm_tpl2gebin91ghlu_p, gm_tpl2gebin91ghlu_i, gm_tpl2gebin91ghlu_s};
const gm_tmpl gm_tpl2lqr5lnbpsvm = {3u, gm_tpl2lqr5lnbpsvm_p, gm_tpl2lqr5lnbpsvm_i, gm_tpl2lqr5lnbpsvm_s};
const gm_tmpl gm_tpl2od99j0nh2ah = {1u, gm_tpl2od99j0nh2ah_p, gm_tpl2od99j0nh2ah_i, gm_tpl2od99j0nh2ah_s};
const gm_tmpl gm_tpl2re1r0fre48m = {1u, gm_tpl2re1r0fre48m_p, gm_tpl2re1r0fre48m_i, gm_tpl2re1r0fre48m_s};
const gm_tmpl gm_tpl2t32b8pbge3k = {2u, gm_tpl2t32b8pbge3k_p, gm_tpl2t32b8pbge3k_i, gm_tpl2t32b8pbge3k_s};
const gm_tmpl gm_tpl386j11hdkrib = {3u, gm_tpl386j11hdkrib_p, gm_tpl386j11hdkrib_i, gm_tpl386j11hdkrib_s};
const gm_tmpl gm_tpl409di1gnsfit = {2u, gm_tpl409di1gnsfit_p, gm_tpl409di1gnsfit_i, gm_tpl409di1gnsfit_s};
const gm_tmpl gm_tpl46u099ch4aa2 = {1u, gm_tpl46u099ch4aa2_p, gm_tpl46u099ch4aa2_i, gm_tpl46u099ch4aa2_s};
const gm_tmpl gm_tpl4fsqp48pmnd1 = {1u, gm_tpl4fsqp48pmnd1_p, gm_tpl4fsqp48pmnd1_i, gm_tpl4fsqp48pmnd1_s};
const gm_tmpl gm_tpl51u3ki3ilqou = {5u, gm_tpl51u3ki3ilqou_p, gm_tpl51u3ki3ilqou_i, gm_tpl51u3ki3ilqou_s};
const gm_tmpl gm_tpl53ihvkdedd31 = {1u, gm_tpl53ihvkdedd31_p, gm_tpl53ihvkdedd31_i, gm_tpl53ihvkdedd31_s};
const gm_tmpl gm_tpl59iq1fkasntv = {8u, gm_tpl59iq1fkasntv_p, gm_tpl59iq1fkasntv_i, gm_tpl59iq1fkasntv_s};
const gm_tmpl gm_tpl5pb2b05oa5sq = {1u, gm_tpl5pb2b05oa5sq_p, gm_tpl5pb2b05oa5sq_i, gm_tpl5pb2b05oa5sq_s};
const gm_tmpl gm_tpl60bi48lvp2qn = {1u, gm_tpl60bi48lvp2qn_p, gm_tpl60bi48lvp2qn_i, gm_tpl60bi48lvp2qn_s};
const gm_tmpl gm_tpl60na9lt7qpkj = {2u, gm_tpl60na9lt7qpkj_p, gm_tpl60na9lt7qpkj_i, gm_tpl60na9lt7qpkj_s};
const gm_tmpl gm_tpl6aun18n95934 = {3u, gm_tpl6aun18n95934_p, gm_tpl6aun18n95934_i, gm_tpl6aun18n95934_s};
const gm_tmpl gm_tpl6fm59pne5ng7 = {1u, gm_tpl6fm59pne5ng7_p, gm_tpl6fm59pne5ng7_i, gm_tpl6fm59pne5ng7_s};
const gm_tmpl gm_tpl6hqg4qptvadc = {1u, gm_tpl6hqg4qptvadc_p, gm_tpl6hqg4qptvadc_i, gm_tpl6hqg4qptvadc_s};
const gm_tmpl gm_tpl6ue06erksjt1 = {6u, gm_tpl6ue06erksjt1_p, gm_tpl6ue06erksjt1_i, gm_tpl6ue06erksjt1_s};
const gm_tmpl gm_tpl7077ik6tacjs = {1u, gm_tpl7077ik6tacjs_p, gm_tpl7077ik6tacjs_i, gm_tpl7077ik6tacjs_s};
const gm_tmpl gm_tpl70tkged35ahl = {2u, gm_tpl70tkged35ahl_p, gm_tpl70tkged35ahl_i, gm_tpl70tkged35ahl_s};
const gm_tmpl gm_tpl7b1ibjg22p4i = {1u, gm_tpl7b1ibjg22p4i_p, gm_tpl7b1ibjg22p4i_i, gm_tpl7b1ibjg22p4i_s};
const gm_tmpl gm_tpl7b2kb2ainpff = {6u, gm_tpl7b2kb2ainpff_p, gm_tpl7b2kb2ainpff_i, gm_tpl7b2kb2ainpff_s};
const gm_tmpl gm_tpl7e5tr64a0u6e = {1u, gm_tpl7e5tr64a0u6e_p, gm_tpl7e5tr64a0u6e_i, gm_tpl7e5tr64a0u6e_s};
const gm_tmpl gm_tpl7jcipkfrf2s5 = {1u, gm_tpl7jcipkfrf2s5_p, gm_tpl7jcipkfrf2s5_i, gm_tpl7jcipkfrf2s5_s};
const gm_tmpl gm_tpl7jm92eald8b2 = {2u, gm_tpl7jm92eald8b2_p, gm_tpl7jm92eald8b2_i, gm_tpl7jm92eald8b2_s};
const gm_tmpl gm_tpl7r2hapk3cdfk = {3u, gm_tpl7r2hapk3cdfk_p, gm_tpl7r2hapk3cdfk_i, gm_tpl7r2hapk3cdfk_s};
const gm_tmpl gm_tpl80avf3gokjno = {3u, gm_tpl80avf3gokjno_p, gm_tpl80avf3gokjno_i, gm_tpl80avf3gokjno_s};
const gm_tmpl gm_tpl8d08a3q8htau = {2u, gm_tpl8d08a3q8htau_p, gm_tpl8d08a3q8htau_i, gm_tpl8d08a3q8htau_s};
const gm_tmpl gm_tpl8f1efhudc5d4 = {1u, gm_tpl8f1efhudc5d4_p, gm_tpl8f1efhudc5d4_i, gm_tpl8f1efhudc5d4_s};
const gm_tmpl gm_tpl8ssnfo686ogd = {3u, gm_tpl8ssnfo686ogd_p, gm_tpl8ssnfo686ogd_i, gm_tpl8ssnfo686ogd_s};
const gm_tmpl gm_tpl99gkjqjgohl8 = {3u, gm_tpl99gkjqjgohl8_p, gm_tpl99gkjqjgohl8_i, gm_tpl99gkjqjgohl8_s};
const gm_tmpl gm_tpl9iaqf5bbsv8o = {1u, gm_tpl9iaqf5bbsv8o_p, gm_tpl9iaqf5bbsv8o_i, gm_tpl9iaqf5bbsv8o_s};
const gm_tmpl gm_tpl9ibjmfjq0iar = {1u, gm_tpl9ibjmfjq0iar_p, gm_tpl9ibjmfjq0iar_i, gm_tpl9ibjmfjq0iar_s};
const gm_tmpl gm_tpl9jrfnomsrfk1 = {2u, gm_tpl9jrfnomsrfk1_p, gm_tpl9jrfnomsrfk1_i, gm_tpl9jrfnomsrfk1_s};
const gm_tmpl gm_tpl9kqhb5r0uube = {1u, gm_tpl9kqhb5r0uube_p, gm_tpl9kqhb5r0uube_i, gm_tpl9kqhb5r0uube_s};
const gm_tmpl gm_tpl9kt3nn7p3a92 = {1u, gm_tpl9kt3nn7p3a92_p, gm_tpl9kt3nn7p3a92_i, gm_tpl9kt3nn7p3a92_s};
const gm_tmpl gm_tpla1fscog446dv = {1u, gm_tpla1fscog446dv_p, gm_tpla1fscog446dv_i, gm_tpla1fscog446dv_s};
const gm_tmpl gm_tpla4jdv6pnguh4 = {1u, gm_tpla4jdv6pnguh4_p, gm_tpla4jdv6pnguh4_i, gm_tpla4jdv6pnguh4_s};
const gm_tmpl gm_tplaahjt316h1v3 = {1u, gm_tplaahjt316h1v3_p, gm_tplaahjt316h1v3_i, gm_tplaahjt316h1v3_s};
const gm_tmpl gm_tplb8kabsvo7ffq = {1u, gm_tplb8kabsvo7ffq_p, gm_tplb8kabsvo7ffq_i, gm_tplb8kabsvo7ffq_s};
const gm_tmpl gm_tplbbopfj3f21eb = {1u, gm_tplbbopfj3f21eb_p, gm_tplbbopfj3f21eb_i, gm_tplbbopfj3f21eb_s};
const gm_tmpl gm_tplbmcpcu1c6osb = {6u, gm_tplbmcpcu1c6osb_p, gm_tplbmcpcu1c6osb_i, gm_tplbmcpcu1c6osb_s};
const gm_tmpl gm_tplbo11j4rgqkb3 = {1u, gm_tplbo11j4rgqkb3_p, gm_tplbo11j4rgqkb3_i, gm_tplbo11j4rgqkb3_s};
const gm_tmpl gm_tplc9tp23qd34hn = {1u, gm_tplc9tp23qd34hn_p, gm_tplc9tp23qd34hn_i, gm_tplc9tp23qd34hn_s};
const gm_tmpl gm_tplceemmmm7iuq6 = {2u, gm_tplceemmmm7iuq6_p, gm_tplceemmmm7iuq6_i, gm_tplceemmmm7iuq6_s};
const gm_tmpl gm_tplceihv99elj2t = {2u, gm_tplceihv99elj2t_p, gm_tplceihv99elj2t_i, gm_tplceihv99elj2t_s};
const gm_tmpl gm_tpldbdicaqsk0c8 = {2u, gm_tpldbdicaqsk0c8_p, gm_tpldbdicaqsk0c8_i, gm_tpldbdicaqsk0c8_s};
const gm_tmpl gm_tplde4760b0jcjn = {2u, gm_tplde4760b0jcjn_p, gm_tplde4760b0jcjn_i, gm_tplde4760b0jcjn_s};
const gm_tmpl gm_tpldiv6dh0or1km = {4u, gm_tpldiv6dh0or1km_p, gm_tpldiv6dh0or1km_i, gm_tpldiv6dh0or1km_s};
const gm_tmpl gm_tpldm28gt81dafq = {1u, gm_tpldm28gt81dafq_p, gm_tpldm28gt81dafq_i, gm_tpldm28gt81dafq_s};
const gm_tmpl gm_tpldqjt9kdk4ntt = {1u, gm_tpldqjt9kdk4ntt_p, gm_tpldqjt9kdk4ntt_i, gm_tpldqjt9kdk4ntt_s};
const gm_tmpl gm_tpldu1003b7br77 = {3u, gm_tpldu1003b7br77_p, gm_tpldu1003b7br77_i, gm_tpldu1003b7br77_s};
const gm_tmpl gm_tple4tgekhme8ch = {1u, gm_tple4tgekhme8ch_p, gm_tple4tgekhme8ch_i, gm_tple4tgekhme8ch_s};
const gm_tmpl gm_tple6e96jcr39fk = {2u, gm_tple6e96jcr39fk_p, gm_tple6e96jcr39fk_i, gm_tple6e96jcr39fk_s};
const gm_tmpl gm_tple83f280583pu = {5u, gm_tple83f280583pu_p, gm_tple83f280583pu_i, gm_tple83f280583pu_s};
const gm_tmpl gm_tplearne4k3u61l = {2u, gm_tplearne4k3u61l_p, gm_tplearne4k3u61l_i, gm_tplearne4k3u61l_s};
const gm_tmpl gm_tpleb7ph7fjnlbm = {2u, gm_tpleb7ph7fjnlbm_p, gm_tpleb7ph7fjnlbm_i, gm_tpleb7ph7fjnlbm_s};
const gm_tmpl gm_tplfdsuiujvavc8 = {3u, gm_tplfdsuiujvavc8_p, gm_tplfdsuiujvavc8_i, gm_tplfdsuiujvavc8_s};
const gm_tmpl gm_tplfv85d3oogq60 = {1u, gm_tplfv85d3oogq60_p, gm_tplfv85d3oogq60_i, gm_tplfv85d3oogq60_s};
const gm_tmpl gm_tplg0lh6vujmm6o = {1u, gm_tplg0lh6vujmm6o_p, gm_tplg0lh6vujmm6o_i, gm_tplg0lh6vujmm6o_s};
const gm_tmpl gm_tplg575kk57c4i8 = {2u, gm_tplg575kk57c4i8_p, gm_tplg575kk57c4i8_i, gm_tplg575kk57c4i8_s};
const gm_tmpl gm_tplgm3gpate6ntg = {3u, gm_tplgm3gpate6ntg_p, gm_tplgm3gpate6ntg_i, gm_tplgm3gpate6ntg_s};
const gm_tmpl gm_tplh0kdp5708tgq = {1u, gm_tplh0kdp5708tgq_p, gm_tplh0kdp5708tgq_i, gm_tplh0kdp5708tgq_s};
const gm_tmpl gm_tplhakpdnmel75a = {1u, gm_tplhakpdnmel75a_p, gm_tplhakpdnmel75a_i, gm_tplhakpdnmel75a_s};
const gm_tmpl gm_tplht122d0ji4km = {2u, gm_tplht122d0ji4km_p, gm_tplht122d0ji4km_i, gm_tplht122d0ji4km_s};
const gm_tmpl gm_tpli2vu74n9ss6f = {1u, gm_tpli2vu74n9ss6f_p, gm_tpli2vu74n9ss6f_i, gm_tpli2vu74n9ss6f_s};
const gm_tmpl gm_tplirssmhh6k0ov = {3u, gm_tplirssmhh6k0ov_p, gm_tplirssmhh6k0ov_i, gm_tplirssmhh6k0ov_s};
const gm_tmpl gm_tplit8jkrg5bt3p = {1u, gm_tplit8jkrg5bt3p_p, gm_tplit8jkrg5bt3p_i, gm_tplit8jkrg5bt3p_s};
const gm_tmpl gm_tpljepepmhj12uk = {1u, gm_tpljepepmhj12uk_p, gm_tpljepepmhj12uk_i, gm_tpljepepmhj12uk_s};
const gm_tmpl gm_tpljf9iocqf0fr6 = {1u, gm_tpljf9iocqf0fr6_p, gm_tpljf9iocqf0fr6_i, gm_tpljf9iocqf0fr6_s};
const gm_tmpl gm_tpljhar6jmbtsst = {1u, gm_tpljhar6jmbtsst_p, gm_tpljhar6jmbtsst_i, gm_tpljhar6jmbtsst_s};
const gm_tmpl gm_tplk13976gpibvh = {1u, gm_tplk13976gpibvh_p, gm_tplk13976gpibvh_i, gm_tplk13976gpibvh_s};
const gm_tmpl gm_tplk1bfcgi2onam = {1u, gm_tplk1bfcgi2onam_p, gm_tplk1bfcgi2onam_i, gm_tplk1bfcgi2onam_s};
const gm_tmpl gm_tplkinjhvj7vqlj = {1u, gm_tplkinjhvj7vqlj_p, gm_tplkinjhvj7vqlj_i, gm_tplkinjhvj7vqlj_s};
const gm_tmpl gm_tplkpmnsso79v4r = {1u, gm_tplkpmnsso79v4r_p, gm_tplkpmnsso79v4r_i, gm_tplkpmnsso79v4r_s};
const gm_tmpl gm_tplktj7cco9lq40 = {2u, gm_tplktj7cco9lq40_p, gm_tplktj7cco9lq40_i, gm_tplktj7cco9lq40_s};
const gm_tmpl gm_tpll408251sp58f = {1u, gm_tpll408251sp58f_p, gm_tpll408251sp58f_i, gm_tpll408251sp58f_s};
const gm_tmpl gm_tplld9ec28u7qtd = {5u, gm_tplld9ec28u7qtd_p, gm_tplld9ec28u7qtd_i, gm_tplld9ec28u7qtd_s};
const gm_tmpl gm_tpllktp07diubcq = {2u, gm_tpllktp07diubcq_p, gm_tpllktp07diubcq_i, gm_tpllktp07diubcq_s};
const gm_tmpl gm_tpllovel7a2ips1 = {2u, gm_tpllovel7a2ips1_p, gm_tpllovel7a2ips1_i, gm_tpllovel7a2ips1_s};
const gm_tmpl gm_tplm16s64mnihe4 = {1u, gm_tplm16s64mnihe4_p, gm_tplm16s64mnihe4_i, gm_tplm16s64mnihe4_s};
const gm_tmpl gm_tplm511o9lpn0tb = {4u, gm_tplm511o9lpn0tb_p, gm_tplm511o9lpn0tb_i, gm_tplm511o9lpn0tb_s};
const gm_tmpl gm_tplm6g8a9odsasi = {1u, gm_tplm6g8a9odsasi_p, gm_tplm6g8a9odsasi_i, gm_tplm6g8a9odsasi_s};
const gm_tmpl gm_tplmgfdkn914lr7 = {4u, gm_tplmgfdkn914lr7_p, gm_tplmgfdkn914lr7_i, gm_tplmgfdkn914lr7_s};
const gm_tmpl gm_tplmkb4jrr2jqel = {1u, gm_tplmkb4jrr2jqel_p, gm_tplmkb4jrr2jqel_i, gm_tplmkb4jrr2jqel_s};
const gm_tmpl gm_tplmrpf5m9qkka0 = {2u, gm_tplmrpf5m9qkka0_p, gm_tplmrpf5m9qkka0_i, gm_tplmrpf5m9qkka0_s};
const gm_tmpl gm_tplmurfi7rvdamc = {1u, gm_tplmurfi7rvdamc_p, gm_tplmurfi7rvdamc_i, gm_tplmurfi7rvdamc_s};
const gm_tmpl gm_tpln7ptjfs3pum5 = {1u, gm_tpln7ptjfs3pum5_p, gm_tpln7ptjfs3pum5_i, gm_tpln7ptjfs3pum5_s};
const gm_tmpl gm_tpln94s9is0j4f3 = {2u, gm_tpln94s9is0j4f3_p, gm_tpln94s9is0j4f3_i, gm_tpln94s9is0j4f3_s};
const gm_tmpl gm_tplnd5opdv87prb = {1u, gm_tplnd5opdv87prb_p, gm_tplnd5opdv87prb_i, gm_tplnd5opdv87prb_s};
const gm_tmpl gm_tplnj647l00ku7g = {3u, gm_tplnj647l00ku7g_p, gm_tplnj647l00ku7g_i, gm_tplnj647l00ku7g_s};
const gm_tmpl gm_tplnt454lmhb7iv = {1u, gm_tplnt454lmhb7iv_p, gm_tplnt454lmhb7iv_i, gm_tplnt454lmhb7iv_s};
const gm_tmpl gm_tplp4f8nloo6fdo = {1u, gm_tplp4f8nloo6fdo_p, gm_tplp4f8nloo6fdo_i, gm_tplp4f8nloo6fdo_s};
const gm_tmpl gm_tplp5mnidu5m01d = {1u, gm_tplp5mnidu5m01d_p, gm_tplp5mnidu5m01d_i, gm_tplp5mnidu5m01d_s};
const gm_tmpl gm_tplp81h2rbu9gd2 = {1u, gm_tplp81h2rbu9gd2_p, gm_tplp81h2rbu9gd2_i, gm_tplp81h2rbu9gd2_s};
const gm_tmpl gm_tplpaq33rl4cnb8 = {2u, gm_tplpaq33rl4cnb8_p, gm_tplpaq33rl4cnb8_i, gm_tplpaq33rl4cnb8_s};
const gm_tmpl gm_tplpcjaq35mrruk = {3u, gm_tplpcjaq35mrruk_p, gm_tplpcjaq35mrruk_i, gm_tplpcjaq35mrruk_s};
const gm_tmpl gm_tplphhek0ftk4l3 = {1u, gm_tplphhek0ftk4l3_p, gm_tplphhek0ftk4l3_i, gm_tplphhek0ftk4l3_s};
const gm_tmpl gm_tplpntcuu1r3a58 = {8u, gm_tplpntcuu1r3a58_p, gm_tplpntcuu1r3a58_i, gm_tplpntcuu1r3a58_s};
const gm_tmpl gm_tplq5eond7ctc71 = {1u, gm_tplq5eond7ctc71_p, gm_tplq5eond7ctc71_i, gm_tplq5eond7ctc71_s};
const gm_tmpl gm_tplqfu63ajpo70a = {1u, gm_tplqfu63ajpo70a_p, gm_tplqfu63ajpo70a_i, gm_tplqfu63ajpo70a_s};
const gm_tmpl gm_tplqhkq3ve0gjdj = {3u, gm_tplqhkq3ve0gjdj_p, gm_tplqhkq3ve0gjdj_i, gm_tplqhkq3ve0gjdj_s};
const gm_tmpl gm_tplqnml5avaeikk = {1u, gm_tplqnml5avaeikk_p, gm_tplqnml5avaeikk_i, gm_tplqnml5avaeikk_s};
const gm_tmpl gm_tplqqp2n2j62fgo = {2u, gm_tplqqp2n2j62fgo_p, gm_tplqqp2n2j62fgo_i, gm_tplqqp2n2j62fgo_s};
const gm_tmpl gm_tplrfnb607u5hvd = {2u, gm_tplrfnb607u5hvd_p, gm_tplrfnb607u5hvd_i, gm_tplrfnb607u5hvd_s};
const gm_tmpl gm_tplrkvt0j8tqlqg = {1u, gm_tplrkvt0j8tqlqg_p, gm_tplrkvt0j8tqlqg_i, gm_tplrkvt0j8tqlqg_s};
const gm_tmpl gm_tplruf3ms5lqgst = {1u, gm_tplruf3ms5lqgst_p, gm_tplruf3ms5lqgst_i, gm_tplruf3ms5lqgst_s};
const gm_tmpl gm_tpls2ou5a11vcn7 = {2u, gm_tpls2ou5a11vcn7_p, gm_tpls2ou5a11vcn7_i, gm_tpls2ou5a11vcn7_s};
const gm_tmpl gm_tpls80s4u4ujepk = {7u, gm_tpls80s4u4ujepk_p, gm_tpls80s4u4ujepk_i, gm_tpls80s4u4ujepk_s};
const gm_tmpl gm_tplsbregmem9vqn = {5u, gm_tplsbregmem9vqn_p, gm_tplsbregmem9vqn_i, gm_tplsbregmem9vqn_s};
const gm_tmpl gm_tplsc9pqkp31v7e = {1u, gm_tplsc9pqkp31v7e_p, gm_tplsc9pqkp31v7e_i, gm_tplsc9pqkp31v7e_s};
const gm_tmpl gm_tplsdokr8v76bhc = {1u, gm_tplsdokr8v76bhc_p, gm_tplsdokr8v76bhc_i, gm_tplsdokr8v76bhc_s};
const gm_tmpl gm_tplsjufktgf4o1v = {1u, gm_tplsjufktgf4o1v_p, gm_tplsjufktgf4o1v_i, gm_tplsjufktgf4o1v_s};
const gm_tmpl gm_tplsk61arhvk7g4 = {2u, gm_tplsk61arhvk7g4_p, gm_tplsk61arhvk7g4_i, gm_tplsk61arhvk7g4_s};
const gm_tmpl gm_tplstvathjp5opl = {4u, gm_tplstvathjp5opl_p, gm_tplstvathjp5opl_i, gm_tplstvathjp5opl_s};
const gm_tmpl gm_tplt7ak7qgojf4s = {1u, gm_tplt7ak7qgojf4s_p, gm_tplt7ak7qgojf4s_i, gm_tplt7ak7qgojf4s_s};
const gm_tmpl gm_tplt8hcvvk31bg7 = {1u, gm_tplt8hcvvk31bg7_p, gm_tplt8hcvvk31bg7_i, gm_tplt8hcvvk31bg7_s};
const gm_tmpl gm_tplu03n8r1ga123 = {1u, gm_tplu03n8r1ga123_p, gm_tplu03n8r1ga123_i, gm_tplu03n8r1ga123_s};
const gm_tmpl gm_tplu9j09sf50vch = {4u, gm_tplu9j09sf50vch_p, gm_tplu9j09sf50vch_i, gm_tplu9j09sf50vch_s};
const gm_tmpl gm_tplukjghf5ng2te = {2u, gm_tplukjghf5ng2te_p, gm_tplukjghf5ng2te_i, gm_tplukjghf5ng2te_s};
const gm_tmpl gm_tpluldhqdblqoav = {1u, gm_tpluldhqdblqoav_p, gm_tpluldhqdblqoav_i, gm_tpluldhqdblqoav_s};
const gm_tmpl gm_tplvf2bf6hftf4i = {2u, gm_tplvf2bf6hftf4i_p, gm_tplvf2bf6hftf4i_i, gm_tplvf2bf6hftf4i_s};
const gm_tmpl gm_tplvm7e7lfhcheu = {2u, gm_tplvm7e7lfhcheu_p, gm_tplvm7e7lfhcheu_i, gm_tplvm7e7lfhcheu_s};
const gm_tmpl gm_tplvonunpuh0kn8 = {1u, gm_tplvonunpuh0kn8_p, gm_tplvonunpuh0kn8_i, gm_tplvonunpuh0kn8_s};
const gm_tmpl gm_tplvvra4j0j9pnt = {1u, gm_tplvvra4j0j9pnt_p, gm_tplvvra4j0j9pnt_i, gm_tplvvra4j0j9pnt_s};
const gm_tmpl_piece gm_tpl0c7sat2t7j6v_p[] = {{gm_s1mh1dhprjqfo, 18}, {gm_smp6ue9h98hbc, 30}};
const gm_tmpl_piece gm_tpl0e2i60vm7gtr_p[] = {{gm_sao4mumvadoct, 3}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl0emlhhlpmv0s_p[] = {{gm_snls9i3gr3n3f, 40}, {gm_s8abg3vemofr6, 3}, {gm_sp8ppesjprts0, 66}};
const gm_tmpl_piece gm_tpl0vock46lp3ec_p[] = {{gm_s0mpcnom7nq2p, 46}, {gm_skitebsmtce1i, 33}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tpl1sdu3l536hkg_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_st52k2850n5r5, 4}, {gm_so9fl7jecsmrb, 26}, {gm_sp2a19d61vbe0, 3}, {gm_sgukm1evmrjal, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl29spsi1atllj_p[] = {{gm_sevf8q26aov70, 5}, {gm_s39mljh669qgl, 1}, {gm_s39mljh669qgl, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl33cj32n4e96e_p[] = {{gm_snmuekvmng8q6, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl34lim186g0fm_p[] = {{gm_s2mvbldeg43ph, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4g6bpqlb10dt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s85m9c4pt0ikp, 5}};
const gm_tmpl_piece gm_tpl4kmab8oiki17_p[] = {{gm_s4t8kk8uuclvr, 26}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpl4mhnbmvg0r80_p[] = {{gm_sk2dpusgkm375, 21}, {gm_smbjf525bk9a0, 19}};
const gm_tmpl_piece gm_tpl4upfck3qu2er_p[] = {{gm_sr2kfei26cj64, 17}, {gm_s0m0qaokk51g0, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5a8og2hcltt3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sf3f9da3960bu, 5}, {gm_sp02qqgucmpt7, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5cbugllfe764_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5svfna5ij5ui_p[] = {{gm_shv3ttlq9l359, 14}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_scm3afv9qr78v, 4}};
const gm_tmpl_piece gm_tpl5vfcnh2qs08h_p[] = {{gm_strsld72u30ds, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl63iuq3je4sbr_p[] = {{gm_se4r520bkfair, 17}, {gm_sd6vqnf9glo8m, 50}};
const gm_tmpl_piece gm_tpl642cf7k81lop_p[] = {{gm_seflbetisd1ui, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl64qrh372lslh_p[] = {{gm_sudnegb3umvac, 11}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sq12h87ngj5nl, 8}};
const gm_tmpl_piece gm_tpl69qlgb4nvkqp_p[] = {{gm_sj9krj49k3580, 9}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6boglt2rkmh4_p[] = {{gm_slfinpjh0406b, 46}, {gm_scd1bb5dijnis, 14}};
const gm_tmpl_piece gm_tpl6lpvgmmqlalm_p[] = {{gm_s5pm13tivcrur, 14}, {gm_sh60ig4u675k6, 73}};
const gm_tmpl_piece gm_tpl7077ik6tacjs_p[] = {{gm_sf70uj74f828j, 29}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl78lk9ugsmc0b_p[] = {{gm_secrjke11f3ph, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7cjap0b34jjm_p[] = {{gm_s19m2tlro6kap, 44}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl7eehu7c1eqka_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sd323o3qr3mfd, 63}};
const gm_tmpl_piece gm_tpl7f353bgqsspm_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sg1pc6fb3gsqc, 25}, {gm_sev4jhp8o91jv, 34}};
const gm_tmpl_piece gm_tpl7net9ifts13e_p[] = {{gm_sc0mj6111f7cc, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7t589bv3t4us_p[] = {{gm_so78814tnt5g5, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl94ei7rae9si2_p[] = {{gm_sb1nc8gh4as5h, 14}, {gm_s585om8jb9mop, 24}};
const gm_tmpl_piece gm_tpl9cnobsjbh0r2_p[] = {{gm_s3p0rbs9hc3lg, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl9e18q8to9md2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sjfdnh735o7f8, 4}, {gm_sk9at358cmauo, 26}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl9uslg4i3oo2s_p[] = {{gm_s8ps5ka0vnf6d, 41}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9v7lb7n4a602_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s7hkl5mqa15gm, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplaahjt316h1v3_p[] = {{gm_s9oo6ammv0sch, 16}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplae28pp9b49u1_p[] = {{gm_sjgrq0dv175qo, 29}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tplaka4u9f9dfvk_p[] = {{gm_sla366gd7nphd, 57}, {gm_s9p37ubghllhn, 63}};
const gm_tmpl_piece gm_tplaoelja80vfud_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_svnpflkpvd513, 4}, {gm_sigup1gvr7a13, 4}, {gm_skpk7m7mpsr06, 5}, {gm_se64as7gfqfsc, 35}, {gm_scq06n33arhgv, 4}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplb2ihdc8dbskd_p[] = {{gm_s5d58k7uql7sf, 71}, {gm_sp7cdd0n91vli, 7}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplb899rpghqa93_p[] = {{gm_sdes3rh8ctb7v, 20}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbds9vab28sq8_p[] = {{gm_s7cgs2v5oap5i, 10}, {gm_ska15gu934h1b, 16}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplblrluopde8aq_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_somhu4vltiil1, 3}, {gm_shi7nidbc64qf, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplbuqsocd18odl_p[] = {{gm_s2umangg4hn1g, 14}, {gm_s782upvbe60fj, 41}};
const gm_tmpl_piece gm_tplc1tlvqjnir84_p[] = {{gm_s174sqhpcliev, 42}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplc8t6jcht87o4_p[] = {{gm_s1a1820qk5dro, 22}, {gm_sg5gdnrith2i6, 2}, {gm_spiov306ab2eh, 9}};
const gm_tmpl_piece gm_tplcbc0rm8gc6d9_p[] = {{gm_sr56mr8nmdqbt, 4}, {gm_ssqnq2c6rlomr, 59}};
const gm_tmpl_piece gm_tplcpp8u5i709mj_p[] = {{gm_s00odc15r3q8f, 15}, {gm_s2p0dacnmvuhi, 6}, {gm_s41bap0m04tt9, 11}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplcqfaq9vjn7hh_p[] = {{gm_sqkcsn1qihjbl, 40}, {gm_s6mvc5jp4o5mi, 29}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplcs33nfcb37s3_p[] = {{gm_s4er1ce378ur3, 18}, {gm_sm3pe8sptk65k, 23}, {gm_smfn4746f1kl7, 9}};
const gm_tmpl_piece gm_tpldrfjfgoqe179_p[] = {{gm_s495moo6tjeh0, 19}, {gm_slogre7vmagad, 34}};
const gm_tmpl_piece gm_tplduutdqd8m5r5_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s4oloc6hggc50, 91}};
const gm_tmpl_piece gm_tples1m1m9iv6b0_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_sdo9t6m49dsco, 4}, {gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_si6sr5gqkcui7, 5}};
const gm_tmpl_piece gm_tpleth0e0pd50mr_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplf6hbp7abojsd_p[] = {{gm_s4oil3epcv041, 2}, {gm_s8qkarceaerkr, 21}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfc7pk3lpk6ih_p[] = {{gm_skk0hh6be703h, 19}, {gm_smlifs2umbvsq, 7}, {gm_s8c8rk8g529qc, 31}};
const gm_tmpl_piece gm_tplfdsuiujvavc8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3emon0a31046, 80}, {gm_slgmqgkioa4u6, 2}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfpi7koctqa7b_p[] = {{gm_stbt78k7uqc0m, 23}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplfsrd1mgov7nd_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sha303gigke52, 9}, {gm_ss8v6rf5v54r7, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplg2qlrjk1sunc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sovv48653dnju, 39}};
const gm_tmpl_piece gm_tplg91jq41nbbkt_p[] = {{gm_spmv5l6cklh5d, 17}, {gm_snvncjka7ph6m, 6}, {gm_sdo8qcbf74mp0, 6}};
const gm_tmpl_piece gm_tplhatoh83mi4is_p[] = {{gm_sta33ql7gg6dk, 45}, {gm_skvko85ql2e6c, 61}};
const gm_tmpl_piece gm_tplhdl77lh496h8_p[] = {{gm_sfq1ftd0939vg, 6}, {gm_semf7otcecc6i, 4}};
const gm_tmpl_piece gm_tplhiqpct20jd67_p[] = {{gm_sb54ui2amic32, 1}, {gm_sb54ui2amic32, 1}};
const gm_tmpl_piece gm_tpli8blk453jgvg_p[] = {{gm_seohfka1b0c2g, 46}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpli9mr2dqh2vqo_p[] = {{gm_spffvcegd6os6, 5}, {gm_shesnhdok5fgk, 54}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplibfhnj0illo7_p[] = {{gm_sto6ssj6r66e3, 29}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplicmhpq9e6sbc_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_sgrkf3bk77nul, 16}};
const gm_tmpl_piece gm_tplidb7upjrao3q_p[] = {{gm_s6e8s18mgu3dj, 18}, {gm_sdi58fds59v3t, 29}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplidl0tsmrpak6_p[] = {{gm_suio2i7004ufh, 7}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplilne6f8eq90i_p[] = {{gm_sdpf7uf4ias00, 23}, {gm_s3m769if3iik9, 31}};
const gm_tmpl_piece gm_tpliq8p2spcvq06_p[] = {{gm_spp1c7975jken, 4}, {gm_sfll40jgr4opl, 3}, {gm_sivm2ee5886a0, 7}};
const gm_tmpl_piece gm_tplj6imuu9dopvn_p[] = {{gm_sc7nhpcejp1mj, 20}, {gm_selnb2co583fc, 5}, {gm_st52k2850n5r5, 4}, {gm_sigup1gvr7a13, 4}, {gm_sgfqei77bsia8, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpljkecvj49gp71_p[] = {{gm_supf808555d3d, 12}, {gm_s39mljh669qgl, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpljnlsd7076tqd_p[] = {{gm_s2j5j1obh5p7l, 5}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplk34ojqiaho84_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkk98947i5b3i_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srefpimq1sas7, 3}, {gm_s9a0n41a8i82u, 3}};
const gm_tmpl_piece gm_tpll598l7v772rm_p[] = {{gm_stmsadvf54k73, 2}, {gm_sn8rsfehl79d6, 51}, {gm_s60bni5maq4df, 11}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tpllg6ik7v6st8g_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_shqo0ddctipkm, 127}};
const gm_tmpl_piece gm_tplli6rlvq5vnvb_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_sgmhc3klfmn46, 4}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpllihoeldkkkhv_p[] = {{gm_scmcg8350emvu, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplljgqo309tg8i_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_svkdb6kaja59r, 6}, {gm_so514oj5nbhcu, 1}, {gm_s8dbdqj1sqibj, 2}};
const gm_tmpl_piece gm_tpllktp07diubcq_p[] = {{gm_spv9savsu9h0b, 3}, {gm_s039kgqbmm0mv, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplm0hmbm6de8ke_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sg1pc6fb3gsqc, 25}, {gm_sdkht7hv4j4q6, 31}};
const gm_tmpl_piece gm_tplm3s512rbjb67_p[] = {{gm_sacgk36da7umf, 73}};
const gm_tmpl_piece gm_tplmf8455dp92a3_p[] = {{gm_seak3hcpfjfp2, 69}, {gm_sh9sks72142ms, 16}};
const gm_tmpl_piece gm_tplmpc7ghuokash_p[] = {{gm_sg5gdnrith2i6, 2}, {gm_sao4mumvadoct, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmurfi7rvdamc_p[] = {{gm_som0q53jqvjh3, 4}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpln2bfb96sbsnj_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sgur19lpnttci, 6}};
const gm_tmpl_piece gm_tpln2i759e19cgt_p[] = {{gm_s5l2i6ke0df90, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpln3oiikkmeckc_p[] = {{gm_sh40na9qbga3l, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sjcm18p35o9rq, 3}, {gm_s2cuflhqkkuaq, 1}};
const gm_tmpl_piece gm_tplncscrjg4euhr_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_sahim4484f9l7, 2}};
const gm_tmpl_piece gm_tplneoolql7n1n7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s4ft5s33591qg, 6}, {gm_stc3e0j0moc2h, 4}, {gm_sb398tg9q30m5, 5}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplnhago9qukj35_p[] = {{gm_s79m5echv69dr, 13}, {gm_shnkfdgrsoopu, 3}, {gm_sheqb7b5r1kps, 27}, {gm_s35ivqmhul4pa, 8}, {gm_s3dmlbstkrcdn, 4}};
const gm_tmpl_piece gm_tplnt454lmhb7iv_p[] = {{gm_shpjiqltl04un, 32}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplntk567ck43t8_p[] = {{gm_sm55k23067j17, 15}, {gm_sr2qa646easkn, 55}};
const gm_tmpl_piece gm_tploc41q7b5gurn_p[] = {{gm_som0q53jqvjh3, 4}, {gm_slhllpfip1vpg, 2}, {gm_s8m45dpj5ugr4, 5}, {gm_sqtouugmg03b1, 4}};
const gm_tmpl_piece gm_tplovk3lcsolbm9_p[] = {{gm_sefk7cselekki, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplp7faum694g3u_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_sjcm18p35o9rq, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplpdnopu1p8235_p[] = {{gm_sb2nfo787ropg, 5}, {gm_sq68mfjf87n5h, 15}, {gm_sbvet41ukod2k, 15}, {gm_sqslcbfraugjg, 7}, {gm_sfg1v6bqcbbav, 9}};
const gm_tmpl_piece gm_tplpe5hifub5ms7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_soqhrfmr1feii, 6}, {gm_s93ft79mfnlvp, 9}, {gm_s1tfd03l0gv6e, 13}};
const gm_tmpl_piece gm_tplphhek0ftk4l3_p[] = {{gm_sabg8jacekhg6, 95}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplpilpt4lu4sgv_p[] = {{gm_s75snq6p722c8, 18}, {gm_sgqm14lko9hkq, 74}, {gm_svo5cmtmvr0t5, 10}};
const gm_tmpl_piece gm_tplqde06emotdbi_p[] = {{gm_sjojf6rrbl49u, 5}, {gm_sacu50km66bn7, 3}};
const gm_tmpl_piece gm_tplqf2cda88og0i_p[] = {{gm_sdjk9c005ec9t, 12}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqg96fkttb2pf_p[] = {{gm_sl8duchojv887, 23}, {gm_shiou53sllrls, 28}};
const gm_tmpl_piece gm_tplr9kq0pku58q3_p[] = {{gm_s03c24qg7i06q, 12}, {gm_s78m6s8sukfpa, 12}, {gm_sp7cdd0n91vli, 7}, {gm_sgcku4bq4407l, 18}};
const gm_tmpl_piece gm_tplr9mrmvfj4528_p[] = {{gm_sfq3o7cad07rv, 13}, {gm_s84smn81idetm, 10}};
const gm_tmpl_piece gm_tpls3bkia55iqee_p[] = {{gm_s36fvj1m1sub4, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsgvij0kno35k_p[] = {{gm_sgjp5nurn7jdm, 7}, {gm_sokol7c4qt12p, 5}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplsh3mbm625h0g_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s7c2mvkr8kl49, 34}, {gm_s0r9vb1qh90ue, 115}};
const gm_tmpl_piece gm_tplsiiifs0eedvi_p[] = {{gm_scotq6054g01h, 5}, {gm_soekcc5voj24d, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpltng0q64u6p80_p[] = {{gm_slq8b0dsnkd8e, 13}, {gm_snjonc4tmu56e, 20}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplu58b6rd4mq28_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svhavo13qha5k, 3}, {gm_ssbpo4qatmvlq, 6}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplu7gkm8brh8s9_p[] = {{gm_srni26bloa03c, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpluc8r0n3peqad_p[] = {{gm_sdbih7ptecvdq, 38}, {gm_sg5gdnrith2i6, 2}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplue01enectvb0_p[] = {{gm_senhrlorjabcl, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplv1cj36rb6m0h_p[] = {{gm_s4t89div5i959, 79}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplv8s8fgl2lggu_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ssd7h3tuipgq5, 54}};
const gm_tmpl_piece gm_tplv8tr74mkc11s_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smeedfgq03cpi, 2}};
const gm_tmpl_piece gm_tplvqa6aqf5q6ij_p[] = {{gm_s43sk7g92lovh, 12}, {gm_sfm9elkq6bn2e, 1}};
const gm_type gm_ty9oqmmiu8qc = {.size = 2, .align = 2, .kind = GM_K_INT, .bits = 16, .is_signed = false};
const gm_type gm_ty9oqmmiu8qc;
const gm_variant gm_tylv5i3f25jk_v[] = {{"Neg", 0, NULL}, {"BitNot", 1, NULL}, {"Not", 2, NULL}};
const uint32_t gm_tpl0e9lsd9cbqaf_i[] = {0u, 1u};
const uint32_t gm_tpl0epjr4745p10_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl0i3m534oiqrt_i[] = {0u, 1u};
const uint32_t gm_tpl0i84pimg5s48_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tpl0oli8trq10sp_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0rhldcdavmcg_i[] = {0u, 1u};
const uint32_t gm_tpl0s5pedus6lo1_i[] = {0u, 1u};
const uint32_t gm_tpl1o8uodh0pvjc_i[] = {0u, 1u};
const uint32_t gm_tpl1q6o13b940dg_i[] = {0u};
const uint32_t gm_tpl1trglbf33oss_i[] = {0u};
const uint32_t gm_tpl1u8koiam5nmo_i[] = {0u};
const uint32_t gm_tpl2arnv1ofugei_i[] = {0u};
const uint32_t gm_tpl2fb8qlpeqlet_i[] = {0u, 1u};
const uint32_t gm_tpl2jsq89buriv9_i[] = {0u};
const uint32_t gm_tpl30bsqpfobjg8_i[] = {0u};
const uint32_t gm_tpl3tcah2c39gjk_i[] = {0u};
const uint32_t gm_tpl3vt9nasckl6p_i[] = {0u, 1u};
const uint32_t gm_tpl4agmckd5aebn_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl4egrmgrt7crq_i[] = {0u, 1u};
const uint32_t gm_tpl4isjs1bg9fhg_i[] = {0u};
const uint32_t gm_tpl54tnh29jjfju_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl56mvlv70ecs8_i[] = {0u};
const uint32_t gm_tpl5ib07ttm8l1f_i[] = {0u};
const uint32_t gm_tpl5ldtdub2029b_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5prdhjdrg194_i[] = {0u, 1u};
const uint32_t gm_tpl5r25bpo8hobt_i[] = {0u, 1u};
const uint32_t gm_tpl5s6q12qjusi2_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl64ltc7suc5qg_i[] = {0u, 1u};
const uint32_t gm_tpl6f612gert49l_i[] = {0u};
const uint32_t gm_tpl6itong91gv3f_i[] = {0u, 1u};
const uint32_t gm_tpl6lgf07g31gim_i[] = {0u, 1u};
const uint32_t gm_tpl6rgl0akrj87c_i[] = {0u};
const uint32_t gm_tpl6tnfk0d9dl8e_i[] = {0u};
const uint32_t gm_tpl78lk9ugsmc0b_i[] = {0u};
const uint32_t gm_tpl7ilj5n9objtq_i[] = {0u};
const uint32_t gm_tpl7kdhh1egc9gc_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl7meurf74nbc1_i[] = {0u};
const uint32_t gm_tpl7oj2vfshts60_i[] = {0u};
const uint32_t gm_tpl7pm1mtuteh6j_i[] = {0u};
const uint32_t gm_tpl82jcbmk7trf0_i[] = {0u};
const uint32_t gm_tpl83sl0ca60bu9_i[] = {0u, 1u};
const uint32_t gm_tpl8ssnfo686ogd_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl90il9jd672g8_i[] = {0u};
const uint32_t gm_tpla1fscog446dv_i[] = {0u};
const uint32_t gm_tpla1i8rr6vfju7_i[] = {0u};
const uint32_t gm_tpla6iguqiv4jat_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplaahjt316h1v3_i[] = {0u};
const uint32_t gm_tplb899rpghqa93_i[] = {0u, 1u};
const uint32_t gm_tplbh7305mc9stu_i[] = {0u, 1u};
const uint32_t gm_tplc65rc46hqohp_i[] = {0u};
const uint32_t gm_tplcb1495nujsb7_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplcjeg5mjcrb8d_i[] = {0u};
const uint32_t gm_tplckqdtjm5kt6s_i[] = {0u};
const uint32_t gm_tpld2oe6ri57dvm_i[] = {0u};
const uint32_t gm_tpld5inhq0v5s9r_i[] = {0u, 1u};
const uint32_t gm_tpldg1m204qb08c_i[] = {0u, 1u};
const uint32_t gm_tpldqrk6ll2jb23_i[] = {0u};
const uint32_t gm_tpldsg332pn89g6_i[] = {0u};
const uint32_t gm_tple031upaoq7p6_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplearne4k3u61l_i[] = {0u, 1u};
const uint32_t gm_tplee1qkrn1cq16_i[] = {0u, 1u};
const uint32_t gm_tplehc5f52ftol1_i[] = {0u, 1u};
const uint32_t gm_tplehdlhcjrkpdu_i[] = {0u, 1u};
const uint32_t gm_tplei9v853i04sp_i[] = {0u, 1u};
const uint32_t gm_tpleiji4s5drk3o_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplej21mtlj140h_i[] = {0u, 1u};
const uint32_t gm_tplg4866gcgr837_i[] = {0u};
const uint32_t gm_tplggnuionimjk9_i[] = {0u, 1u};
const uint32_t gm_tplgr5ke8m2gifs_i[] = {0u, 1u, 2u};
const uint32_t gm_tplgv981r1ornoo_i[] = {0u};
const uint32_t gm_tplgvu725182gad_i[] = {0u, 1u, 2u};
const uint32_t gm_tplh1blptpemhkl_i[] = {0u};
const uint32_t gm_tplh78gsuiavvas_i[] = {0u};
const uint32_t gm_tplhdrbi5vdvbe6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplhr6emralh8q6_i[] = {0u};
const uint32_t gm_tplhsjoaouq0t9r_i[] = {0u, 1u};
const uint32_t gm_tpli7hldrrhg7sr_i[] = {0u};
const uint32_t gm_tpli8blk453jgvg_i[] = {0u};
const uint32_t gm_tplic8gc0qdtld4_i[] = {0u};
const uint32_t gm_tpliqi7pna59a9o_i[] = {0u};
const uint32_t gm_tplit8jkrg5bt3p_i[] = {0u};
const uint32_t gm_tplj3bqjm2hv786_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpljm6mn1j3nrs6_i[] = {0u, 1u};
const uint32_t gm_tpljp2husef3b2l_i[] = {0u};
const uint32_t gm_tpljq1be78i0ptp_i[] = {0u};
const uint32_t gm_tpljqhtbatb6393_i[] = {0u, 1u};
const uint32_t gm_tpljrnhpq6u2o61_i[] = {0u, 1u};
const uint32_t gm_tpljubfenqh4454_i[] = {0u};
const uint32_t gm_tplk1botso018is_i[] = {0u};
const uint32_t gm_tplk66j4h09rih6_i[] = {0u};
const uint32_t gm_tplk7f3hoqrengc_i[] = {0u};
const uint32_t gm_tpll0miub09aaq7_i[] = {0u};
const uint32_t gm_tpllcp8fo2sqc1r_i[] = {0u, 1u};
const uint32_t gm_tpllhk8pmjfso1j_i[] = {0u, 1u, 2u};
const uint32_t gm_tpllir4kiseuk2b_i[] = {0u, 1u, 2u};
const uint32_t gm_tplllolcurrktr6_i[] = {0u};
const uint32_t gm_tpllqboe50ngs7g_i[] = {0u};
const uint32_t gm_tplm3r2aiholmt8_i[] = {0u, 1u};
const uint32_t gm_tplmkgblgbo7imb_i[] = {0u};
const uint32_t gm_tplmnat7396cfm2_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpln2j7s58m8uan_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpln7ptjfs3pum5_i[] = {0u};
const uint32_t gm_tplncqge1lihp58_i[] = {0u, 1u};
const uint32_t gm_tplng9oodjda6bg_i[] = {0u, 1u, 2u};
const uint32_t gm_tplngsd5kcuu6fv_i[] = {0u};
const uint32_t gm_tplnv6l3ecgreid_i[] = {0u, 1u};
const uint32_t gm_tplo12k9ajl5nes_i[] = {0u, 1u};
const uint32_t gm_tplog5nd1gr7f5k_i[] = {0u};
const uint32_t gm_tplotas2madniqp_i[] = {0u};
const uint32_t gm_tplp5vf6lb9j092_i[] = {0u, 1u};
const uint32_t gm_tplp8bm1idobgcj_i[] = {0u};
const uint32_t gm_tplphhek0ftk4l3_i[] = {0u};
const uint32_t gm_tplpntcuu1r3a58_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplpog54do9oh2a_i[] = {0u, 1u};
const uint32_t gm_tplpvmvg9ce66cu_i[] = {0u};
const uint32_t gm_tplq12pt4e53uj3_i[] = {0u, 1u};
const uint32_t gm_tplq73iq4gr17op_i[] = {0u};
const uint32_t gm_tplq85e99v067d0_i[] = {0u};
const uint32_t gm_tplq8t63lu2docj_i[] = {0u};
const uint32_t gm_tplqipe054or34v_i[] = {0u};
const uint32_t gm_tplqp3jlt332oq5_i[] = {0u};
const uint32_t gm_tplr2tuff1mvdst_i[] = {0u};
const uint32_t gm_tplr7712ujh33fl_i[] = {0u, 1u};
const uint32_t gm_tplrevi9h2gqsrg_i[] = {0u};
const uint32_t gm_tplrfab517u4o97_i[] = {0u};
const uint32_t gm_tplrh70572i8ko0_i[] = {0u};
const uint32_t gm_tpls6f1h1hgtqgb_i[] = {0u};
const uint32_t gm_tpls8vhh9grl4kc_i[] = {0u, 1u};
const uint32_t gm_tpls92cg1g1s0vs_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplsk8in0nloalf_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplsprcf029gsqc_i[] = {0u, 1u};
const uint32_t gm_tplss5b4q9est2j_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplsvom444tkjq2_i[] = {0u, 1u};
const uint32_t gm_tplt0qsjg06adbb_i[] = {0u, 1u};
const uint32_t gm_tplt392n8hqfhn9_i[] = {0u};
const uint32_t gm_tplt524tdio8698_i[] = {0u};
const uint32_t gm_tplt56hco5v1mvf_i[] = {0u};
const uint32_t gm_tplt5ks894658kl_i[] = {0u};
const uint32_t gm_tplt71r3qrvms75_i[] = {0u, 1u};
const uint32_t gm_tplt8hcvvk31bg7_i[] = {0u};
const uint32_t gm_tplt9o3qfo5dqct_i[] = {0u};
const uint32_t gm_tpltdh9l4qjtpek_i[] = {0u};
const uint32_t gm_tpltnu092iqmfdd_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tplto3kksb9sot8_i[] = {0u};
const uint32_t gm_tplttoavo0o7ugf_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplucd2r10hh63v_i[] = {0u, 1u};
const uint32_t gm_tpluldhqdblqoav_i[] = {0u};
const uint32_t gm_tplv1i7e9gejv6a_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplvajlmotjd2qr_i[] = {0u, 1u};
const uint32_t gm_tplvc9hnrt45n6d_i[] = {0u, 1u};
const uint32_t gm_tplver5rcnpckae_i[] = {0u};
const uint32_t gm_tplvj9n0kinsqlj_i[] = {0u};
const uint32_t gm_tplvm3qupt9dved_i[] = {0u};
const uint32_t gm_tplvps26ts7s25j_i[] = {0u};
const uint32_t gm_tplvqa6aqf5q6ij_i[] = {0u};
const uint8_t gm_c08nj74isec[14] __attribute__((aligned(1))) = {71,73,84,95,73,78,68,69,88,95,70,73,76,69};
const uint8_t gm_c0fmsmsmlcj[6] __attribute__((aligned(1))) = {109,101,109,99,109,112};
const uint8_t gm_c0o2jo1m96h[9] __attribute__((aligned(1))) = {103,109,95,104,98,108,111,99,107};
const uint8_t gm_c1m49utf476[4] __attribute__((aligned(1))) = {99,97,115,101};
const uint8_t gm_c1q41poamjt[7] __attribute__((aligned(1))) = {105,105,105,105,105,105,58};
const uint8_t gm_c26r0ehtagm[7] __attribute__((aligned(1))) = {105,105,105,105,105,105,58};
const uint8_t gm_c38t245tvct[4] __attribute__((aligned(1))) = {116,101,115,116};
const uint8_t gm_c3b66huh167[150] __attribute__((aligned(1))) = {97,100,100,32,100,101,98,117,103,32,105,110,102,111,114,109,97,116,105,111,110,32,116,104,97,116,32,109,97,112,115,32,116,104,101,32,101,120,101,99,117,116,97,98,108,101,32,98,97,99,107,32,116,111,32,116,104,101,10,71,97,109,109,97,32,115,111,117,114,99,101,32,40,98,117,105,108,100,32,97,108,115,111,32,119,114,105,116,101,115,32,116,104,101,32,108,108,100,98,32,102,111,114,109,97,116,116,101,114,115,44,32,103,97,109,109,97,95,108,108,100,98,46,112,121,44,10,110,101,120,116,32,116,111,32,116,104,101,32,101,120,101,99,117,116,97,98,108,101,41};
const uint8_t gm_c3dvm7tt4f4[73] __attribute__((aligned(1))) = {97,32,112,111,105,110,116,101,114,32,105,110,116,111,32,97,32,108,105,115,116,39,115,32,105,116,101,109,115,44,32,117,115,101,100,32,97,102,116,101,114,32,97,32,99,97,108,108,32,116,104,97,116,32,109,97,121,32,104,97,118,101,32,109,111,118,101,100,32,116,104,101,109};
const uint8_t gm_c3uvqrpi0r4[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c49k8nf35br[10] __attribute__((aligned(1))) = {103,109,95,119,115,97,95,101,114,114};
const uint8_t gm_c4dsu78uv4s[2] __attribute__((aligned(1))) = {108,58};
const uint8_t gm_c4vc67f8s42[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,105,101,119,95,108,111,97,100,95,98,121,116,101,115};
const uint8_t gm_c529l81rqfb[12] __attribute__((aligned(1))) = {103,109,95,115,117,115,112,95,108,105,110,107};
const uint8_t gm_c570bgj31s2[2] __attribute__((aligned(1))) = {45,111};
const uint8_t gm_c5da3u8o8le[8] __attribute__((aligned(1))) = {103,109,95,115,118,105,101,119};
const uint8_t gm_c62sev3r509[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c67otvpcf53[13] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,99,111,110,116};
const uint8_t gm_c685d27tn1b[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,114,97,109,101,95,99,97,112};
const uint8_t gm_c6g1mnqos4u[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,105,100,120,115};
const uint8_t gm_c6urv25bcat[11] __attribute__((aligned(1))) = {103,109,95,108,111,97,100,95,112,116,114};
const uint8_t gm_c7167246mac[5] __attribute__((aligned(1))) = {67,104,105,108,100};
const uint8_t gm_c73qmb2av7u[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,111,95,99,95,102,110};
const uint8_t gm_c74e91pked3[12] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,102,114,101,101};
const uint8_t gm_c76orec6ach[12] __attribute__((aligned(1))) = {109,105,115,115,105,110,103,45,116,105,101,100};
const uint8_t gm_c76quc0kh65[9] __attribute__((aligned(1))) = {70,117,110,99,116,105,111,110,115};
const uint8_t gm_c7k2o7e3uv7[3] __attribute__((aligned(1))) = {105,110,116};
const uint8_t gm_c7krhje9438[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116,95,101,110,100};
const uint8_t gm_c8anr3qu9ks[42] __attribute__((aligned(1))) = {97,115,121,110,99,32,99,111,114,111,117,116,105,110,101,32,102,105,98,101,114,32,99,111,110,116,105,110,117,97,116,105,111,110,32,115,117,115,112,101,110,100};
const uint8_t gm_c8lries3c2a[1523] __attribute__((aligned(1))) = {112,97,99,107,97,103,101,32,99,111,109,109,97,110,100,115,58,10,32,32,110,101,119,32,32,32,32,32,99,114,101,97,116,101,32,97,32,112,97,99,107,97,103,101,32,105,110,32,97,32,110,101,119,32,100,105,114,101,99,116,111,114,121,58,32,103,97,109,109,97,32,110,101,119,32,60,100,105,114,62,32,91,45,45,110,97,109,101,61,60,110,97,109,101,62,93,32,91,45,45,118,99,115,61,110,111,110,101,93,10,32,32,105,110,105,116,32,32,32,32,99,114,101,97,116,101,32,97,32,112,97,99,107,97,103,101,32,105,110,32,97,110,32,101,120,105,115,116,105,110,103,32,100,105,114,101,99,116,111,114,121,58,32,103,97,109,109,97,32,105,110,105,116,32,91,100,105,114,93,32,91,45,45,110,97,109,101,61,60,110,97,109,101,62,93,32,91,45,45,118,99,115,61,110,111,110,101,93,10,32,32,102,101,116,99,104,32,32,32,114,101,115,111,108,118,101,32,97,110,100,32,100,111,119,110,108,111,97,100,32,116,104,101,32,103,105,116,32,97,110,100,32,97,114,99,104,105,118,101,32,100,101,112,101,110,100,101,110,99,105,101,115,44,32,97,110,100,32,119,114,105,116,101,32,103,97,109,109,97,46,108,111,99,107,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,102,101,116,99,104,32,91,45,45,100,105,114,32,60,100,105,114,62,93,32,91,45,45,111,102,102,108,105,110,101,93,32,91,45,45,108,111,99,107,101,100,93,10,32,32,117,112,100,97,116,101,32,32,109,111,118,101,32,103,105,116,32,100,101,112,101,110,100,101,110,99,105,101,115,32,116,111,32,116,104,101,32,110,101,119,101,115,116,32,114,101,118,105,115,105,111,110,115,32,116,104,101,105,114,32,114,101,113,117,105,114,101,109,101,110,116,115,32,97,108,108,111,119,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,117,112,100,97,116,101,32,91,110,97,109,101,46,46,46,93,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,97,100,100,32,32,32,32,32,97,100,100,32,97,32,100,101,112,101,110,100,101,110,99,121,32,116,111,32,103,97,109,109,97,46,116,111,109,108,32,97,110,100,32,102,101,116,99,104,32,105,116,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,97,100,100,32,60,110,97,109,101,62,32,45,45,112,97,116,104,32,60,100,105,114,62,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,97,100,100,32,60,110,97,109,101,62,32,45,45,103,105,116,32,60,117,114,108,62,32,91,45,45,116,97,103,32,60,116,97,103,62,32,124,32,45,45,98,114,97,110,99,104,32,60,98,114,97,110,99,104,62,32,124,32,45,45,114,101,118,32,60,114,101,118,62,32,124,32,45,45,118,101,114,115,105,111,110,32,60,114,101,113,62,93,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,91,45,45,115,117,98,100,105,114,32,60,112,97,116,104,62,93,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,97,100,100,32,60,110,97,109,101,62,32,45,45,117,114,108,32,60,117,114,108,46,116,97,114,46,103,122,62,32,91,45,45,115,104,97,50,53,54,32,60,104,101,120,62,93,32,91,45,45,115,117,98,100,105,114,32,60,112,97,116,104,62,93,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,32,32,32,32,32,32,32,32,45,45,102,111,114,101,105,103,110,32,108,101,116,115,32,116,104,101,32,112,97,99,107,97,103,101,32,114,117,110,32,67,32,99,111,100,101,32,97,110,100,32,117,115,101,32,96,83,121,115,96,32,40,96,102,111,114,101,105,103,110,32,61,32,116,114,117,101,96,41,10,32,32,114,101,109,111,118,101,32,32,114,101,109,111,118,101,32,97,32,100,101,112,101,110,100,101,110,99,121,58,32,103,97,109,109,97,32,114,101,109,111,118,101,32,60,110,97,109,101,62,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,99,97,99,104,101,32,32,32,116,104,101,32,99,97,99,104,101,32,111,102,32,102,101,116,99,104,101,100,32,112,97,99,107,97,103,101,115,32,97,110,100,32,110,97,116,105,118,101,32,98,117,105,108,100,115,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,99,97,99,104,101,32,100,105,114,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,112,114,105,110,116,32,116,104,101,32,99,97,99,104,101,32,100,105,114,101,99,116,111,114,121,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,99,97,99,104,101,32,99,108,101,97,110,32,91,45,45,111,108,100,101,114,45,116,104,97,110,61,60,100,97,121,115,62,93,32,91,45,45,97,108,108,93,32,91,45,45,100,114,121,45,114,117,110,93,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,114,101,109,111,118,101,32,112,97,99,107,97,103,101,32,99,104,101,99,107,111,117,116,115,32,97,110,100,32,98,117,105,108,100,115,32,117,110,117,115,101,100,32,102,111,114,32,60,100,97,121,115,62,32,40,100,101,102,97,117,108,116,32,51,48,41,44,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,97,110,100,32,109,105,114,114,111,114,115,32,110,111,32,99,104,101,99,107,111,117,116,32,110,101,101,100,115,59,32,45,45,97,108,108,32,114,101,109,111,118,101,115,32,101,118,101,114,121,116,104,105,110,103,10,10,98,117,105,108,100,32,115,101,116,116,105,110,103,115,32,40,96,91,98,117,105,108,100,93,96,44,32,96,91,112,114,111,102,105,108,101,46,60,110,97,109,101,62,93,96,41,32,97,114,101,32,100,101,115,99,114,105,98,101,100,32,105,110,32,100,111,99,115,47,103,117,105,100,101,47,49,53,45,112,97,99,107,97,103,101,115,46,109,100,59,10,96,45,45,112,114,111,102,105,108,101,61,60,110,97,109,101,62,96,32,115,101,108,101,99,116,115,32,97,32,112,114,111,102,105,108,101,32,105,110,32,99,104,101,99,107,44,32,114,117,110,44,32,98,117,105,108,100,44,32,116,101,115,116,32,97,110,100,32,98,101,110,99,104,46,10};
const uint8_t gm_c8n2snqh7oa[7] __attribute__((aligned(1))) = {45,102,119,114,97,112,118};
const uint8_t gm_c8q3ufmgi1g[9] __attribute__((aligned(1))) = {86,97,114,105,97,98,108,101,115};
const uint8_t gm_c9095c4ki15[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,111,119,110,101,114};
const uint8_t gm_c90nlp6169j[1] __attribute__((aligned(1))) = {58};
const uint8_t gm_c95j94987jh[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,99,104,101,99,107,95,119};
const uint8_t gm_c9gh87nt0vm[6] __attribute__((aligned(1))) = {103,109,95,114,111,112};
const uint8_t gm_c9jc18grrgf[6] __attribute__((aligned(1))) = {108,105,105,105,105,58};
const uint8_t gm_c9smt58mcql[5] __attribute__((aligned(1))) = {98,114,101,97,107};
const uint8_t gm_c9v02slbeen[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,115,104,105,102,116};
const uint8_t gm_ca00lbkq8a6[39] __attribute__((aligned(1))) = {115,116,111,112,32,97,102,116,101,114,32,119,114,105,116,105,110,103,32,116,104,101,32,67,32,102,105,108,101,32,40,60,101,120,101,62,46,99,41};
const uint8_t gm_ca5hg9un8dg[11] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,105,110,105,116};
const uint8_t gm_ca5hq7kj40a[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,111,98,106,101,99,116,115};
const uint8_t gm_ca72kkkhsd1[61] __attribute__((aligned(1))) = {96,88,32,58,58,32,117,51,50,40,53,41,96,44,32,119,104,111,115,101,32,116,121,112,101,32,97,110,32,97,110,110,111,116,97,116,105,111,110,32,99,104,111,111,115,101,115,58,32,96,88,58,32,117,51,50,32,58,32,53,96};
const uint8_t gm_ca9bcg6961o[16] __attribute__((aligned(16))) = {34,34,34,34,34,34,34,34,34,34,34,34,34,34,34,34};
const uint8_t gm_cajk3s3mi9b[16] __attribute__((aligned(1))) = {103,109,95,115,104,97,50,53,54,95,114,111,117,110,100,115};
const uint8_t gm_calr4n8rba7[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,108,115,95,99,97,112,115};
const uint8_t gm_cbhjt2ahfk9[12] __attribute__((aligned(1))) = {103,109,95,99,104,105,108,100,95,101,110,118};
const uint8_t gm_cccmkhmlels[9] __attribute__((aligned(1))) = {103,109,95,99,104,95,109,105,120};
const uint8_t gm_cch8089nqrk[9] __attribute__((aligned(1))) = {112,97,114,116,105,116,105,111,110};
const uint8_t gm_ccvd6nn89vj[7] __attribute__((aligned(1))) = {45,45,114,117,108,101,115};
const uint8_t gm_cejrd7nu75t[67] __attribute__((aligned(1))) = {97,110,32,96,105,102,96,32,111,114,32,96,119,104,105,108,101,96,32,119,104,111,115,101,32,99,111,110,100,105,116,105,111,110,32,105,115,32,116,104,101,32,108,105,116,101,114,97,108,32,96,116,114,117,101,96,32,111,114,32,96,102,97,108,115,101,96};
const uint8_t gm_cesm14gq4bu[7] __attribute__((aligned(1))) = {97,108,105,103,110,111,102};
const uint8_t gm_cf5cqgo8lpm[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,108,101,97,114,95,97,117,120};
const uint8_t gm_cfcdd2dpdv5[10] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,101};
const uint8_t gm_cfj2cvp0vvo[14] __attribute__((aligned(1))) = {45,102,116,114,101,101,45,98,105,116,45,99,99,112};
const uint8_t gm_cg1ccptes4s[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,111,114,112,104,97,110};
const uint8_t gm_cgg416tgmls[10] __attribute__((aligned(1))) = {103,109,95,99,104,95,119,111,114,100};
const uint8_t gm_cgk2iceckd6[6] __attribute__((aligned(1))) = {115,116,114,108,101,110};
const uint8_t gm_cgq5acta3cn[7] __attribute__((aligned(1))) = {105,105,105,105,105,58,105};
const uint8_t gm_ch037afqg9e[8] __attribute__((aligned(1))) = {114,101,103,105,115,116,101,114};
const uint8_t gm_chb4pt14lo6[15] __attribute__((aligned(1))) = {103,109,95,99,108,95,102,111,114,107,95,108,111,99,107};
const uint8_t gm_chcoqf48huj[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_chqeivd79nn[7] __attribute__((aligned(1))) = {118,101,114,115,105,111,110};
const uint8_t gm_ci5dfpamvrk[5] __attribute__((aligned(1))) = {103,109,95,115,98};
const uint8_t gm_ciu45kni1pf[15] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,115,104,117,116,100,111,119,110};
const uint8_t gm_cja4mt9jles[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,97,99,107,95,112,111,112};
const uint8_t gm_cjbgkiat475[11] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,115,101,110,100};
const uint8_t gm_cjohcd31avk[90] __attribute__((aligned(1))) = {97,32,96,112,117,98,96,32,102,117,110,99,116,105,111,110,32,119,104,111,115,101,32,98,111,100,121,32,109,97,121,32,102,114,101,101,32,111,114,32,109,111,118,101,32,119,104,97,116,32,97,32,112,97,114,97,109,101,116,101,114,32,111,119,110,115,44,32,119,105,116,104,111,117,116,32,96,35,105,110,118,97,108,105,100,97,116,101,115,96};
const uint8_t gm_clrcqb15819[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,108,111,119,95,114};
const uint8_t gm_cmi57r0send[77] __attribute__((aligned(1))) = {112,97,114,101,110,116,104,101,115,101,115,32,97,114,111,117,110,100,32,97,32,119,104,111,108,101,32,99,111,110,100,105,116,105,111,110,44,32,105,110,105,116,105,97,108,105,122,101,114,44,32,97,115,115,105,103,110,101,100,32,111,114,32,114,101,116,117,114,110,101,100,32,118,97,108,117,101};
const uint8_t gm_cnnno75lrhj[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,108,111,99,97,108,95,101,110,100};
const uint8_t gm_cnoktsakc6b[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,101,109,109,111,118,101};
const uint8_t gm_cnp4ifehbgh[13] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,101,120,112,111,114,116};
const uint8_t gm_cnringectn0[12] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,98,97,99,107};
const uint8_t gm_co3alo3qvgf[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,116,111,112};
const uint8_t gm_cotu7er5dhe[5] __attribute__((aligned(1))) = {32,32,97,116,32};
const uint8_t gm_cpaem8dtcoi[10] __attribute__((aligned(1))) = {115,105,103,110,101,100,32,105,110,116};
const uint8_t gm_cpd1659g7v0[25] __attribute__((aligned(1))) = {112,111,105,110,116,101,114,32,114,101,102,101,114,101,110,99,101,32,97,100,100,114,101,115,115};
const uint8_t gm_cpdgpp3t6k9[8] __attribute__((aligned(1))) = {105,105,105,105,105,105,105,58};
const uint8_t gm_cpgc22glj36[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,111,114,101,95,115,98};
const uint8_t gm_cqdi2a3hgin[16] __attribute__((aligned(1))) = {117,110,117,115,101,100,45,112,97,114,97,109,101,116,101,114};
const uint8_t gm_crfebs6qrtr[11] __attribute__((aligned(1))) = {103,109,95,115,101,116,95,97,114,103,115};
const uint8_t gm_crisf10uaru[4] __attribute__((aligned(1))) = {46,98,115,115};
const uint8_t gm_crrmco3tihr[8] __attribute__((aligned(1))) = {103,109,95,116,97,98,108,101};
const uint8_t gm_csd3ps100do[21] __attribute__((aligned(1))) = {115,116,97,108,101,45,101,108,101,109,101,110,116,45,112,111,105,110,116,101,114};
const uint8_t gm_csk3bbmompp[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,111,114,101,95,105,100,120,115};
const uint8_t gm_ct1f6lcqdii[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_ct2lqj0i8jn[112] __attribute__((aligned(1))) = {97,32,108,111,99,97,108,32,104,111,108,100,105,110,103,32,97,32,99,111,112,121,32,111,102,32,97,32,108,105,115,116,44,32,109,97,112,32,111,114,32,111,116,104,101,114,32,118,97,108,117,101,32,119,105,116,104,32,97,32,114,101,115,105,122,97,98,108,101,32,98,117,102,102,101,114,44,32,99,104,97,110,103,101,100,32,97,115,32,105,102,32,105,116,32,119,101,114,101,32,116,104,101,32,111,114,105,103,105,110,97,108};
const uint8_t gm_cta94eldhtr[24] __attribute__((aligned(1))) = {109,97,120,45,119,97,115,109,45,115,116,97,99,107,61,50,54,56,52,51,53,52,53,54};
const uint8_t gm_ctn4tma3bl7[6] __attribute__((aligned(1))) = {95,95,68,65,84,65};
const uint8_t gm_ctnmpp4ogi4[3] __attribute__((aligned(1))) = {63,65,67};
const uint8_t gm_ctqvmqummpu[167] __attribute__((aligned(1))) = {110,111,116,101,32,101,97,99,104,32,98,111,117,110,100,115,32,111,114,32,115,108,105,99,105,110,103,32,99,104,101,99,107,32,111,102,32,116,104,101,32,112,97,99,107,97,103,101,32,116,104,97,116,32,115,116,97,121,115,32,105,110,32,97,10,108,111,111,112,32,40,68,101,98,117,103,32,97,110,100,32,67,104,101,99,107,101,100,32,98,117,105,108,100,115,32,112,101,114,102,111,114,109,32,105,116,32,111,110,32,101,118,101,114,121,32,105,116,101,114,97,116,105,111,110,41,44,32,97,110,100,10,104,111,119,32,109,97,110,121,32,99,104,101,99,107,115,32,99,111,109,112,97,114,105,115,111,110,115,32,114,101,109,111,118,101,100};
const uint8_t gm_ctra10i5avi[21] __attribute__((aligned(1))) = {112,114,105,110,116,32,116,104,101,32,115,121,110,116,97,120,32,116,114,101,101};
const uint8_t gm_cuk7s23am23[4] __attribute__((aligned(1))) = {116,121,112,101};
const uint8_t gm_cuu3hl655e5[13] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,111,110,99,101};
const uint8_t gm_cv84gnve51f[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,101,120,116,95,102,110};
const uint8_t gm_cvm8996eie1[25] __attribute__((aligned(1))) = {110,101,101,100,108,101,115,115,45,113,117,97,108,105,102,105,101,100,45,109,101,109,98,101,114};
const uint8_t gm_cvrr5rqb7pt[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,119,114,111,116,101};
const uint8_t gm_s03ba7ttd9lk4[52] = "` is reserved for the builtin of that name (\302\2477.10)";
const uint8_t gm_s041tbii048j3[8] = "newName";
const uint8_t gm_s06sbklusedgl[5] = " \077 (";
const uint8_t gm_s08sdh8q6l3vj[49] = "` is an effect set, not a single effect (\302\24716.6)";
const uint8_t gm_s0c0b0t3frgo8[11] = "` (\302\24715.7)";
const uint8_t gm_s0eemp7of8buc[3] = "->";
const uint8_t gm_s0eqrtq5mqb3a[16] = "ArrayPtrToSlice";
const uint8_t gm_s0ffe093dar6e[19] = "cannot complement ";
const uint8_t gm_s0fgdcd1ggor2[18] = "    {} r = {}();\012";
const uint8_t gm_s0iid7nkkvf30[55] = "error: input is not valid UTF-8; the line was ignored\012";
const uint8_t gm_s0jho24omhfui[7] = "branch";
const uint8_t gm_s0m0qaokk51g0[4] = " + ";
const uint8_t gm_s0mchol17raon[21] = "needless-unit-return";
const uint8_t gm_s0mppcr6a4lgb[9] = "{:.1} {}";
const uint8_t gm_s0nf1rg04f3m5[4] = "all";
const uint8_t gm_s0sg56e5fp4di[12] = "(*({} *){})";
const uint8_t gm_s10qn2lc8ck56[78] = "` refers to itself, so it needs a declared return type: write `-> R` (\302\24711.1)";
const uint8_t gm_s1alpdaq78k1g[5] = "seen";
const uint8_t gm_s1asl1e1tvb0k[2] = ")";
const uint8_t gm_s1bf3a5i0lcmm[21] = "Library/Caches/gamma";
const uint8_t gm_s1btmm2esmgsd[27] = "`{}` has no variant `{}`{}";
const uint8_t gm_s1dmrsprfdp53[8] = "{} = {}";
const uint8_t gm_s1em47ck0102g[9] = "smallest";
const uint8_t gm_s1gm12po6spua[18] = "; gm_unw.frame = ";
const uint8_t gm_s1lomal6al3te[71] = "if ({} == {} && {} == ({})-1) gm_trap(\"integer overflow in `{}`\", {});";
const uint8_t gm_s1qrqfh656g4q[6] = "Alloc";
const uint8_t gm_s1sspofc2u3bb[37] = "`.cross` needs three elements, and `";
const uint8_t gm_s1u0m6lm5u1su[7] = ".ptr, ";
const uint8_t gm_s20tdu9mtc6fi[8] = " = {0};";
const uint8_t gm_s227chtk543nk[56] = "`.{}` needs an enum type, but the expected type is `{}`";
const uint8_t gm_s22cd6dihn1b9[11] = "({} && {})";
const uint8_t gm_s289ga0mk9fi6[20] = "install decls {} {}";
const uint8_t gm_s2c267emk2nni[6] = ".data";
const uint8_t gm_s2c5ns5u9qs90[35] = "` contains the second-class type `";
const uint8_t gm_s2cartb32o2of[10] = ") { gm_gi";
const uint8_t gm_s2dr5fk8djior[58] = "(cx, a, file, line, col);\012    return gm_unw.kind != 0;\012}\012";
const uint8_t gm_s2gc3ifijtskd[70] = "    for (uint64_t i = 0; i < {}; i++) if (!{}({}, {})) return false;\012";
const uint8_t gm_s2gpk5q7mg4o8[5] = "swap";
const uint8_t gm_s2h8cr50573go[8] = "PtrDiff";
const uint8_t gm_s2hgdf6b9d53s[5] = "Some";
const uint8_t gm_s2igul7hf09t2[55] = ": its error type `{}` does not convert to `{}` (\302\2476.5)";
const uint8_t gm_s2jd4r04un9mn[52] = "`.trunc` rounds float lanes; the integer lanes of `";
const uint8_t gm_s2k0lgorflgl4[11] = "{}({}[{}])";
const uint8_t gm_s2k10bppjct5i[11] = ".ptr != 0)";
const uint8_t gm_s2micd2hub1nf[26] = "F.h.up = (gm_frame *)env;";
const uint8_t gm_s2n0v309tod60[70] = "`--tag`, `--branch`, `--rev`, `--version` and `--subdir` need `--git`";
const uint8_t gm_s2n3d0ogcjggg[14] = "     Created ";
const uint8_t gm_s2qp8mqi0c2le[48] = "internal error: a vector access of a non-vector";
const uint8_t gm_s2r7keqsravo0[6] = "print";
const uint8_t gm_s2slsngun3s7t[12] = "GM_FFI_NONE";
const uint8_t gm_s2ttad1cg71bm[18] = "`}` to close the ";
const uint8_t gm_s30cnsbbn0c4o[4] = "vcs";
const uint8_t gm_s31holt846m75[10] = "gm_resume";
const uint8_t gm_s34inbtnmc7ap[16] = "gm_safe_memmove";
const uint8_t gm_s352761194jbs[9] = "--worker";
const uint8_t gm_s35hbb2rhhdvv[33] = "to close the attribute arguments";
const uint8_t gm_s3dov523r8ujn[53] = "static const gm_tmpl {} = {{0u, {}_p, NULL, NULL}};\012";
const uint8_t gm_s3e0g1895m0j9[2] = "B";
const uint8_t gm_s3ergh2il1tjf[43] = "from_tag of a value that is not an integer";
const uint8_t gm_s3hersi16nhbp[34] = "uninitialized values of this type";
const uint8_t gm_s3i3n5bvpvmmi[16] = "the initializer";
const uint8_t gm_s3i4u8njbi6bh[5] = " [0]";
const uint8_t gm_s3ijb9gbhdbib[27] = "`in` is not defined for {}";
const uint8_t gm_s3j69epdb3egk[26] = ", cx->env, cx->hctx, cx{}";
const uint8_t gm_s3jjagsr07dhv[41] = "the escape is not a Unicode scalar value";
const uint8_t gm_s3kb1co7e63ka[37] = "expected a value, found the effect `";
const uint8_t gm_s3klpr9p78hh4[24] = "a place of unknown type";
const uint8_t gm_s3lq4s2q8ds4c[32] = "{ gm_buf mb = {0}; size_t ml = ";
const uint8_t gm_s3o37fp7c0sqt[15] = "GM_INT_TO_PTR(";
const uint8_t gm_s3o8dsbklmfsh[10] = "workspace";
const uint8_t gm_s3p0rbs9hc3lg[2] = " ";
const uint8_t gm_s3p7j3gd0dpvd[56] = "a `using` field must have a struct or slice type, not `";
const uint8_t gm_s3s4n6ehcrs2b[17] = "builtin function";
const uint8_t gm_s3tacjdl2ciei[13] = "((uintptr_t)";
const uint8_t gm_s41047ga9d9tq[26] = " {\012    gm_frame_overflow(";
const uint8_t gm_s416f45d95c6h[14] = "gm_safe_to_c(";
const uint8_t gm_s42aeamnkrchf[31] = "the calling conventions differ";
const uint8_t gm_s43ls0s4m665j[57] = "attribute `#callconv` does not apply to a foreign member";
const uint8_t gm_s45i8231l5fma[10] = "fields = ";
const uint8_t gm_s465vmg9c4jq6[14] = " not applied\012";
const uint8_t gm_s46hd12jj0ijn[17] = "uint8_t f{}[{}];";
const uint8_t gm_s46khuklhbvqd[21] = "cannot create {}: {}";
const uint8_t gm_s48c4rl32odjq[7] = ".tvars";
const uint8_t gm_s4a6o0t8isvlm[17] = "((uint8_t *)gm_g";
const uint8_t gm_s4b7rupj9231c[111] = "`{}` is an untagged `union`: it has no tag, so it cannot be matched; read one of its fields instead (\302\2475.11.1)";
const uint8_t gm_s4div03f0lvce[12] = "F.w{} = {};";
const uint8_t gm_s4ft5s33591qg[7] = " |= ((";
const uint8_t gm_s4hr461ckcq5t[9] = "{} (run)";
const uint8_t gm_s4l676io35g5u[12] = "((void (*)(";
const uint8_t gm_s4vqnsfknimfg[28] = "`pub` cannot be applied to ";
const uint8_t gm_s52ul4dg63jhe[11] = " < 0) == (";
const uint8_t gm_s56n05s0kn0p9[27] = "cannot read GAMMA_RUNNER: ";
const uint8_t gm_s59324ebn9ll6[43] = "expected a value, found the generic type `";
const uint8_t gm_s5974q1kmorlc[52] = "`.{}` is not supported on this target (x86-64 only)";
const uint8_t gm_s59st1i1tm2m1[9] = "`~` on `";
const uint8_t gm_s5ecjs0hs1bpf[20] = "[All modules]({})\012\012";
const uint8_t gm_s5g1e6qrps9q6[19] = "definitionProvider";
const uint8_t gm_s5irlrsnb30cc[24] = "no gamma.toml found in ";
const uint8_t gm_s5j8t1cg2erp9[8] = " needs ";
const uint8_t gm_s5l9pthekhea6[8] = "gm_cr{}";
const uint8_t gm_s5m9qimbv7e8k[3] = " }";
const uint8_t gm_s5nt88lj0viqk[4] = "b{}";
const uint8_t gm_s5pm13tivcrur[15] = "this performs ";
const uint8_t gm_s5rb1e1n8ivr7[48] = "the import path `{}` leaves the package (\302\2473.2)";
const uint8_t gm_s611oo9f4c9f4[63] = "`#tied` names the parameter the result points into: `#tied(l)`";
const uint8_t gm_s62t7qmf3ajh5[69] = "package `{}`: `subdir` must be a relative path inside the repository";
const uint8_t gm_s63qpv8hba1m1[20] = "memcpy({}, {}, {});";
const uint8_t gm_s63sdk1k9i999[49] = "` cannot be applied to this declaration (\302\24720.2)";
const uint8_t gm_s65ftmvtj458k[11] = "{}{}\012{}\012{}";
const uint8_t gm_s66tm1dhbrd58[5] = "std/";
const uint8_t gm_s6akg46qmuksa[48] = "; if (ml != 0) (void)gm_safe_check_r(mp_s, ml, ";
const uint8_t gm_s6d57grm686e3[27] = "compiler/check/template.gm";
const uint8_t gm_s6f83og3gefc1[8] = "->fmt[k";
const uint8_t gm_s6gdvd9iv385v[6] = "{} = ";
const uint8_t gm_s6hgf366ivqrg[34] = "duplicate tuple element name `{}`";
const uint8_t gm_s6i25barjtv55[64] = "the slice starts at {} and ends at {}, before its start (\302\2477.9)";
const uint8_t gm_s6kq1mi4s1g58[3] = ":\077";
const uint8_t gm_s6ommaq7bo382[4] = "MAX";
const uint8_t gm_s6p5i58jsib94[8] = "{:016x}";
const uint8_t gm_s6p6u3ogotq4f[50] = "` in the other; only pointers convert to pointers";
const uint8_t gm_s6pceda0js0g8[6] = "</p>\012";
const uint8_t gm_s6peoato8pau5[13] = "((uint8_t *)";
const uint8_t gm_s6pilvbjelm5p[4] = "str";
const uint8_t gm_s6pninsjpn7qe[5] = ", 0)";
const uint8_t gm_s6tjae9vapiku[109] = "`try` does not convert between optionals and results; give the absent value an error: `try (x or !.Missing)`";
const uint8_t gm_s6vl5jv0tf2n4[8] = "\012note: ";
const uint8_t gm_s709tdhiijp4r[78] = "`&` needs a place (a variable, `p^`, field or element), not a temporary value";
const uint8_t gm_s72c6fd4d79tp[13] = " *)gm_out = ";
const uint8_t gm_s76i8mdsri6em[70] = "invalid free of {:#x}: not the start of a live heap block of {} bytes";
const uint8_t gm_s77b0n1rvjquu[62] = "`---` requires a plain-data type, but `{}` is not (\302\2474.4){}{}";
const uint8_t gm_s786i8duem00q[27] = "compiler/check/matching.gm";
const uint8_t gm_s7atel6mqeteo[30] = "` does not apply to a `union`";
const uint8_t gm_s7c2mvkr8kl49[35] = "` is not available on vectors of `";
const uint8_t gm_s7cgs2v5oap5i[11] = "int64_t ts";
const uint8_t gm_s7cu46p71mpq7[19] = "gm_safe_check_out(";
const uint8_t gm_s7cvig9qav6l5[3] = "0b";
const uint8_t gm_s7i2mni64durc[18] = "the target of `&`";
const uint8_t gm_s7mqv7hf4fso0[27] = "     Nothing to create in ";
const uint8_t gm_s7nt72u848oha[28] = "compiler/check/construct.gm";
const uint8_t gm_s7pbrplgjr4cq[11] = " of type `";
const uint8_t gm_s7vusn2lig3dp[65] = "`{}` is an operation of `{}`; call it as `{}{}.{}(\342\200\246)` (\302\24712.1)";
const uint8_t gm_s802sbfa6mtsg[27] = "missing element {} of `{}`";
const uint8_t gm_s85hqf14lbkns[8] = "AbsDiff";
const uint8_t gm_s87e746eia9j4[6] = " > 0)";
const uint8_t gm_s88lqrfvhc8i3[46] = "internal error in the Gamma language server: ";
const uint8_t gm_s8aj3oag1l1u0[14] = "optional-type";
const uint8_t gm_s8b49h6svih4r[82] = "(\342\200\246)` is an iterator, not a value: it cannot be passed for a parameter of type `";
const uint8_t gm_s8c8rk8g529qc[32] = ";\012    gm_sview va = a, vb = b;\012";
const uint8_t gm_s8ckgohq4msba[19] = "{} was called here";
const uint8_t gm_s8cr606ter6p9[39] = "this `{}` does not match the open `{}`";
const uint8_t gm_s8gaig0cs2uce[19] = "dependency cycle: ";
const uint8_t gm_s8i44sm1b77f2[121] = "this program switches fibers, which on WASI needs Binaryen's `wasm-opt` (https://github.com/WebAssembly/binaryen), but `";
const uint8_t gm_s8kqvufq85h9e[77] = "a named struct does not become an anonymous one; spread it: `(..x)` (\302\2475.10)";
const uint8_t gm_s8m45dpj5ugr4[6] = "; /* ";
const uint8_t gm_s8njmmuc1nmrr[6] = ") => ";
const uint8_t gm_s8nqtbn86t1qf[16] = "(const void *)&";
const uint8_t gm_s8qvuobg6jcbo[13] = "((void *){})";
const uint8_t gm_s8rsp9val5ful[5] = "gm_s";
const uint8_t gm_s8ukphi4920cc[11] = "archive = ";
const uint8_t gm_s92hgp9htn7k0[21] = "gm_fret:\012    return ";
const uint8_t gm_s930a5k4dd69o[10] = "truncated";
const uint8_t gm_s973ial1tqnsl[8] = "))); };";
const uint8_t gm_s99ra887gkc8u[39] = "parameter `{}` is given more than once";
const uint8_t gm_s9c940lbo8hk3[53] = ", sp, sn, file, line, col);\012    } else {\012        (((";
const uint8_t gm_s9eiod3sq367m[7] = "utf-16";
const uint8_t gm_s9go9vvkpcjpd[48] = "size_t argn; const void *argp = gm_args(&argn);";
const uint8_t gm_s9grefqkso86a[3] = "pn";
const uint8_t gm_s9loa14tklecu[3] = "md";
const uint8_t gm_s9na1al6msa27[27] = "std/big: base out of range";
const uint8_t gm_s9sm10qpnukk7[43] = "allocation alignment is not a power of two";
const uint8_t gm_s9vag5co36u2r[18] = "`{}` clause in {}";
const uint8_t gm_sa08ng4iak8eo[20] = "gm_safe_int_to_ptr(";
const uint8_t gm_sa1pcp92k3aj3[7] = "GetPtr";
const uint8_t gm_sa39b9bt4jpna[36] = "the `Yield` effect is not available";
const uint8_t gm_sa669t7kcvnjd[13] = "crc32_blocks";
const uint8_t gm_sa7ftmqbpnt8o[28] = "compiler/cgen/lirc_split.gm";
const uint8_t gm_sa8mbp35lh2ts[84] = "gm_bt B = {{ gm_bt_top \077 gm_bt_top->prev : NULL, {}, NULL, 0, 0 }}; gm_bt_top = &B;";
const uint8_t gm_sa9mckopi2o5a[86] = "a `ctl` clause cannot `continue`: end it with `resume`, `break` or an exit (\302\24712.7.1)";
const uint8_t gm_saccghshg4m96[45] = "` is freed again after it was freed (\302\24715.6)";
const uint8_t gm_saefgd8cv1aea[20] = " && !gm_unw.kind) {";
const uint8_t gm_sajpbdgkjnse7[8] = "main.gm";
const uint8_t gm_sal1kdi1rij5t[10] = "fs_rename";
const uint8_t gm_saoa4m7dh2vl3[55] = "a character literal must contain exactly one character";
const uint8_t gm_sapu6l8enc7d7[7] = "</dd>\012";
const uint8_t gm_sauknalgur9no[11] = "({} == {})";
const uint8_t gm_sav0q47tkm7j2[20] = "` (known profiles: ";
const uint8_t gm_savlppb39i8g6[6] = "</th>";
const uint8_t gm_sb1nc8gh4as5h[15] = "the directory ";
const uint8_t gm_sb3c9ehk423nf[6] = "Debug";
const uint8_t gm_sb3o3ij0n2htb[5] = "F.{}";
const uint8_t gm_sb455a3lakuom[60] = "`not` cannot be an operand here; parenthesize it: `(not x)`";
const uint8_t gm_sb8ag7vcv52jt[5] = "gm_k";
const uint8_t gm_sb8c0irhu65ra[140] = "a block body's last expression is not its value: write `return \342\200\246`, or `=> \342\200\246` for a body that is one expression (this function returns `";
const uint8_t gm_sba10rrt65cq4[7] = "reloc.";
const uint8_t gm_sbe7f0bkvca75[43] = "a compile-time function value of this type";
const uint8_t gm_sbec11r2rv4ti[23] = "flag_offset = GM_NICHE";
const uint8_t gm_sbkmg1rlq4fa7[27] = "; choose one with `--name`";
const uint8_t gm_sbknonn2vn95b[22] = "b{} ends wrong at v{}";
const uint8_t gm_sbm4560lv1lt5[25] = "expected `bool`, found `";
const uint8_t gm_sbr5hoe82skjn[44] = "native: a value of another type is expected";
const uint8_t gm_sbvdvkd7bikd7[25] = ", (void *){}, {}, NULL{}";
const uint8_t gm_sc0brfbvonphe[64] = "a function pointer performs only the effects in its type, and `";
const uint8_t gm_sc4daeflaltnv[3] = "- ";
const uint8_t gm_sc4r4l9k6f577[3] = "ev";
const uint8_t gm_sc5ekkhtqttfb[4] = "_ =";
const uint8_t gm_sc7jgo9oqhoja[21] = "memmove({}, {}, {});";
const uint8_t gm_sc9p2e0c29ni7[29] = "__asm__ volatile (\"\" : \"+r\"(";
const uint8_t gm_scak4selic6pl[21] = "invalid template: {}";
const uint8_t gm_scbrbhepkh2rj[25] = "        gm_buf_push(&b, ";
const uint8_t gm_sce17b5bgr106[38] = ", 0, (gm_sptr){(uintptr_t)msg, cm});\012";
const uint8_t gm_scf54410fgl4j[39] = "cannot run `curl` (is it installed\077): ";
const uint8_t gm_scfdk5i1nqc6a[30] = "unknown escape sequence `\\{}`";
const uint8_t gm_scfgh3fkfcf0s[14] = "lay_out_frame";
const uint8_t gm_scifaj4dn1ok5[6] = "title";
const uint8_t gm_sckm9p8c3os6b[12] = "optimize_fn";
const uint8_t gm_scn0a8pnba0ho[41] = "`{}` cannot take a receiver of type `{}`";
const uint8_t gm_scn0pl9eq3k2k[24] = "ratio: division by zero";
const uint8_t gm_scne9acm49p4h[11] = "1 value is";
const uint8_t gm_scommn379heqq[14] = "{}^{{commit}}";
const uint8_t gm_scq0i5n3f7it5[41] = "{} has no branch `{}` (required by `{}`)";
const uint8_t gm_sct928cj9v78e[137] = "` cannot be passed to a variadic parameter: use a C-compatible scalar of at least C `int` width or `f64`, converting explicitly (\302\24719.2)";
const uint8_t gm_sd4acv3sskto5[26] = "`foreign` of dependency `";
const uint8_t gm_sd4sd2h1n94bh[7] = ".index";
const uint8_t gm_sd667aplubiqu[34] = "    h = gm_mix_bytes(h, {}, {});\012";
const uint8_t gm_sd6j4u6df2sf6[13] = ".c\012/.gamma/\012";
const uint8_t gm_sd8o4m7695hpq[38] = "internal error: not a network service";
const uint8_t gm_sd96cluvcn3lj[33] = "    if (((uint8_t *)&r)[{}]) {{\012";
const uint8_t gm_sd99er7oafmtu[17] = " is out of range";
const uint8_t gm_sd9o9rh5qe8e7[11] = "fs_symlink";
const uint8_t gm_sd9seio28rbeg[43] = "(intptr_t)({}.ptr - {}.ptr) / (intptr_t){}";
const uint8_t gm_sda3e1h0cqfji[23] = "#if defined(__SSSE3__)";
const uint8_t gm_sdarhudj711nk[17] = "this dereference";
const uint8_t gm_sdb0r861se9vc[6] = ".p + ";
const uint8_t gm_sddcsk7a68f79[25] = "#define GM_SAFE_STATICS ";
const uint8_t gm_sdfl2t7s13ucr[12] = "continue {}";
const uint8_t gm_sdg1ovmjdibb5[6] = ":quit";
const uint8_t gm_sdh3pk0b3jsnu[67] = "`, which might be the same effect for some type arguments (\302\24716.6)";
const uint8_t gm_sdinre9qvo2vq[28] = "cannot convert `{}` to `{}`";
const uint8_t gm_sdmfehs5a8919[19] = "memset({}, 0, {});";
const uint8_t gm_sdogehgrilpeb[3] = "ul";
const uint8_t gm_sdoqunj2i7u4o[21] = "compiler/lir/scan.gm";
const uint8_t gm_sdqssko83l66b[28] = "GM_API int gm_checks = {};\012";
const uint8_t gm_sdtu8c7ni8ljf[20] = "{}{}, &{}, {}, {});";
const uint8_t gm_sdvtt0l0jh9bp[10] = "timed out";
const uint8_t gm_se08n5d1gngu7[5] = "` = ";
const uint8_t gm_se25mtccq2mtg[42] = "({} & (((unsigned __int128)1 << {}) - 1))";
const uint8_t gm_se5tulnsn3o9s[10] = "handlers ";
const uint8_t gm_se8ggmq7h9bin[35] = "` lives until the end of its scope";
const uint8_t gm_seb4744hqkrro[13] = "switch_table";
const uint8_t gm_sebnh3ba276b8[17] = "` is not (\302\2474.4)";
const uint8_t gm_seeo26ergtcha[5] = "Ceil";
const uint8_t gm_seg7e1ca8e64l[5] = "}`: ";
const uint8_t gm_segch6a5dme9u[5] = "-inf";
const uint8_t gm_segf4vgfc9qjh[78] = "    gm_safe_val_store_ptr(m.b, m.c, {}, 0, (gm_sptr){{(uintptr_t)msg, cm}});\012";
const uint8_t gm_segg9fp6ae3nr[25] = "expected `=` after a key";
const uint8_t gm_segr993uh2crm[11] = "FsCloseDir";
const uint8_t gm_seh85cpcgte1u[57] = "a shift amount must have an unsigned integer type, not `";
const uint8_t gm_seimuk2ck2a6g[38] = " = gm_fiber_new(inst->fw, (uint8_t *)";
const uint8_t gm_sek5urp41gn7l[48] = "a `with \342\200\246 on` body reading an outer temporary";
const uint8_t gm_seojbs1tqr33k[46] = "radix prefixes must be lowercase; write `0{}`";
const uint8_t gm_seuspfuai7d1p[62] = "` in its [build]), which gamma.toml does not allow\012  = note: ";
const uint8_t gm_sf2lr85hprd3e[40] = "the value of this expression (of type `";
const uint8_t gm_sf46mekb18qm8[14] = "gm_fret:\012    ";
const uint8_t gm_sf9ilivr4c86m[4] = "rev";
const uint8_t gm_sf9jbfdavngmr[79] = "`{}` may be used after a call of `{}` freed or moved the memory it points into";
const uint8_t gm_sfau4tfjh7ajf[15] = "gm_with_clause";
const uint8_t gm_sfc071avthns7[21] = "`{}` is deprecated{}";
const uint8_t gm_sfcm41q17pr37[46] = "error: the input ends where more is expected\012";
const uint8_t gm_sfdsiumhroipd[33] = "gm_safe_heap_part{}_end({}, {});";
const uint8_t gm_sffd375a90o1u[3] = "-f";
const uint8_t gm_sffd7ppku35fr[10] = "--missing";
const uint8_t gm_sfl0m0vifcu3m[82] = "the template numbers its values, so this spread must be a tuple of them, not `{}`";
const uint8_t gm_sfvlma33khle8[11] = "` (\302\2477.10)";
const uint8_t gm_sfvsgjcg86bbl[45] = "a function type cannot have a rest parameter";
const uint8_t gm_sg0ns322676oc[26] = "compiler/load/manifest.gm";
const uint8_t gm_sg39dr0kaebm0[10] = "branch={}";
const uint8_t gm_sg3dnv3iaqhkk[8] = " pieces";
const uint8_t gm_sg6b42o7q3v50[64] = "the result of this constant expression is too large (more than ";
const uint8_t gm_sg91clgj6l88m[6] = "curl:";
const uint8_t gm_sg92g0je3abps[14] = "` is an array";
const uint8_t gm_sg93rj30beob9[29] = "a handler is declared for `^";
const uint8_t gm_sgb0oed9c3voo[5] = "make";
const uint8_t gm_sgbc4ttaujtih[40] = "    gm_safe_init_aux_table(gm_ad, {});\012";
const uint8_t gm_sgd12614fmk3j[34] = "an enum's tag is the conversion `";
const uint8_t gm_sge7ihldgqi49[20] = "min/max/clamp on {}";
const uint8_t gm_sge9mrih5euc5[13] = "the import `";
const uint8_t gm_sgekdmqbrecpp[9] = "{}({}){}";
const uint8_t gm_sgf1euukkdve3[14] = "many-ptr-type";
const uint8_t gm_sggu41bl4dhcs[5] = "grow";
const uint8_t gm_sgh9nkjgl73of[27] = "textDocument/prepareRename";
const uint8_t gm_sgiadc3jhhq91[23] = ",\"line\":{},\"offset\":{}";
const uint8_t gm_sgmjl48sjjf69[22] = "((uint8_t *)&{} + {})";
const uint8_t gm_sgmt0q35kl6hc[5] = "ret ";
const uint8_t gm_sgpbh21omcikf[41] = "    uint64_t n = GM_LD(uintptr_t, v.p + ";
const uint8_t gm_sgqs124m28gfg[7] = "Socket";
const uint8_t gm_sgtmc08t3k49t[42] = "\012\012| Module | Description |\012| --- | --- |\012";
const uint8_t gm_sh0adpq1lnkpj[40] = "`{}({})` is not a lossless conversion{}";
const uint8_t gm_sh0is7j09prt2[23] = "to close the subscript";
const uint8_t gm_sh11qqm8nqu68[8] = "CstrLen";
const uint8_t gm_sh1mtg7vgtsom[11] = "uintptr_t ";
const uint8_t gm_sh2bu6u8oapg5[73] = "`{}` is not a first-class type, so it cannot be a type argument (\302\24716.1)";
const uint8_t gm_sh43rpq1oqm5d[6] = "gm_xa";
const uint8_t gm_sh5f7b7njpj3l[6] = "apple";
const uint8_t gm_shb921rk4rkpo[5] = "<td>";
const uint8_t gm_shf0g22rjm3o7[5] = "line";
const uint8_t gm_shfuf0tdpqgc0[320] = "GM_NOINLINE {} {{\012    gm_node *pn = gm_find(cx, {});\012    if (!pn) gm_trap(\"no handler installed for effect `{}`\", file, line, col);\012    if (pn->kind == GM_NATIVE) {{\012        {}(GM_LD(void *, &a), GM_LD(uintptr_t, (uint8_t *)&a + {}));\012    }} else {{\012        ((({})pn->clauses[{}]))(pn->env, pn->hctx, pn, a);\012    }}\012}}\012";
const uint8_t gm_shhn92c601tgo[29] = "((((unsigned __int128)GM_LD(";
const uint8_t gm_shl9ceh0q5tpe[6] = "debug";
const uint8_t gm_shn8mjp9kc2n2[9] = "uint64_t";
const uint8_t gm_shncvaenjonsu[41] = "an alignment must be an integer constant";
const uint8_t gm_shntnl6m6g3am[27] = "compiler/interp/threads.gm";
const uint8_t gm_shpgcu8us1vm6[11] = "uint32_t j";
const uint8_t gm_shroj9d6fajb6[4] = "+{}";
const uint8_t gm_shror0skne60i[45] = "`{}` is declared twice in this foreign block";
const uint8_t gm_shv5ofgc65v68[3] = "[[";
const uint8_t gm_si864rafo584f[17] = "first freed here";
const uint8_t gm_si8jv2q8d22kl[10] = "proc_kill";
const uint8_t gm_si8mfk78m2qdp[31] = "if (gm_safe_ptr_tagged({})) {{";
const uint8_t gm_siabpto2siqmj[7] = "err = ";
const uint8_t gm_siags7ugvj6rh[12] = "wanted_bits";
const uint8_t gm_sicq0s9qknrke[25] = "compiler/eval/builtin.gm";
const uint8_t gm_sidiiakhbvqqi[9] = "`; not `";
const uint8_t gm_sig8ahbvm8eb8[10] = "{} {} yet";
const uint8_t gm_sigjilgl161c6[5] = "cn{}";
const uint8_t gm_sigq4ahgd0l2a[64] = "this call is not an iterator: its effects include no `Yield(T)`";
const uint8_t gm_sih32op8ijrr6[18] = "GAMMA_NATIVE_DUMP";
const uint8_t gm_siihmb4jo3dsn[125] = "    gm_buf b = {0};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *fd;\012    size_t fn = gm_format_view(&b, sb, d, v, &fd);\012";
const uint8_t gm_siji3oo7ud53t[10] = "void *env";
const uint8_t gm_sijp8lh2g2ld5[34] = "calls to foreign functions (`{}`)";
const uint8_t gm_sinascreuruqm[31] = "    if (n != GM_LD(uintptr_t, ";
const uint8_t gm_siuacbf0blrje[9] = "label {}";
const uint8_t gm_siv8n5ojlp0dd[18] = "triggerCharacters";
const uint8_t gm_sj2b1u1jl8sml[25] = "gm_safe_frame_cap *gm_bm";
const uint8_t gm_sj3latd2s2af2[5] = "_t;\012";
const uint8_t gm_sj49v74ko3ghf[15] = "net_local_port";
const uint8_t gm_sj56dkk1peu3m[54] = "unknown `cache` subcommand `{}`: use `dir` or `clean`";
const uint8_t gm_sj5j224m4ulf9[3] = "%=";
const uint8_t gm_sj681o4p659jv[4] = "{}|";
const uint8_t gm_sj9kuut55po7f[46] = "expected a continuation `cont(R)`, found `{}`";
const uint8_t gm_sjbjet56e96co[17] = "note: `main` in ";
const uint8_t gm_sjdrosvte680q[12] = "ProcCloseIn";
const uint8_t gm_sjg4ie5b5ufsm[8] = "{}..={}";
const uint8_t gm_sjiao13m1cclm[24] = "the second-class type `";
const uint8_t gm_sjkj5g78lejrj[4] = "int";
const uint8_t gm_sjm54r6h90i7e[63] = "`; the constraints are Eq, Ord, Num, Int, Neg, Float and Plain";
const uint8_t gm_sjssolp3qfpqg[7] = "stored";
const uint8_t gm_sjtp8ip8t28uh[7] = "({}){}";
const uint8_t gm_sk3i3et1jqa7c[12] = "gm_with_end";
const uint8_t gm_sk531tvbsm11t[44] = "`is` compares a type only with another type";
const uint8_t gm_sk721elh8ouv2[11] = "FsTruncate";
const uint8_t gm_sk7ci1bi2fpqu[13] = "{ uint8_t a[";
const uint8_t gm_sk8hn2ar9njah[15] = "_Bool present;";
const uint8_t gm_sk8r2qbdun3l0[35] = "the {} has no parameter named `{}`";
const uint8_t gm_sk9408n06fmt5[19] = "` (\302\2476.5); `.wrap(";
const uint8_t gm_skb7ep63k2hrh[10] = "dv_forget";
const uint8_t gm_skbd3tdpfkbk5[24] = "invalid format spec `{:";
const uint8_t gm_skedh3k15mgd3[18] = "` this performs; ";
const uint8_t gm_skf7p5rvjvl7f[27] = "` would name both (\302\2477.10)";
const uint8_t gm_skff6pclobvnu[40] = "a compile-time value of this float type";
const uint8_t gm_skictdhaf7k5v[6] = ", r, ";
const uint8_t gm_skk0hh6be703h[20] = "    uintptr_t na = ";
const uint8_t gm_skm5ng1ir37l8[8] = "Removed";
const uint8_t gm_skmai4uvseje8[24] = "empty character literal";
const uint8_t gm_skmfilbqoc8lo[87] = "`{}` uses local variables of the enclosing function, so it cannot call itself (\302\24711.8)";
const uint8_t gm_sknmobmi72noh[8] = "sizeof(";
const uint8_t gm_sl2gfi3ik4b1u[11] = "\")\012#undef ";
const uint8_t gm_sl4gq9e3k2i6t[19] = "window/showMessage";
const uint8_t gm_sl58ekc3js5bs[30] = "invalid version requirement `";
const uint8_t gm_sl7d2lejmssn6[35] = "native: not an operation of x86-64";
const uint8_t gm_sl84tf4h2e7v7[29] = "(({})code)(env, cx, NULL, a)";
const uint8_t gm_sla3unrbmgc0v[6] = "evn{}";
const uint8_t gm_slacfld1shfsa[8] = "lay_out";
const uint8_t gm_slb6cj7ndgvdm[6] = "allow";
const uint8_t gm_slcgg5l8i9236[50] = "((((unsigned __int128)GM_LD({}, {})) >> {}) & {})";
const uint8_t gm_sli291jkgotin[31] = " entries, which is not allowed";
const uint8_t gm_sljdfefkkeqgn[90] = "`@copy_elems` takes a slice and a slice of the same element type: `@copy_elems(dst, src)`";
const uint8_t gm_sllcm1pqagh28[6] = "defer";
const uint8_t gm_sln8fsf91t26l[12] = ", NULL, 0})";
const uint8_t gm_slof5tl7m8grj[4] = "c{}";
const uint8_t gm_slolcr6ikvg33[7] = "rawptr";
const uint8_t gm_slpqve1dqssq0[8] = "GM_TLS ";
const uint8_t gm_slr4hrkmmmk3q[7] = "no-arm";
const uint8_t gm_slsa15rinti36[12] = "alloc_frame";
const uint8_t gm_slsbknfpio6sr[9] = "Some({})";
const uint8_t gm_slthebkc9alsc[16] = "GM_SAFE_POLL();";
const uint8_t gm_sm9hf3bpi6vju[8] = "reached";
const uint8_t gm_smcv6j7b18cjr[17] = "gamma: <stdin>: ";
const uint8_t gm_smegqdtqvvvs6[9] = "<stdin>\012";
const uint8_t gm_smgvt83efirng[53] = "if ({} >= {}) gm_trap_shift((uint64_t){}, \"{}\", {});";
const uint8_t gm_smh4q1ndijmcf[39] = "nothing after it in its block names it";
const uint8_t gm_smiavg3q7ucd9[8] = "gm_hval";
const uint8_t gm_smop6ueqrddak[77] = "memset(&{}, 0, sizeof {}); memcpy(&{}, {}, sizeof {} < {} \077 sizeof {} : {});";
const uint8_t gm_smpb7l3te3i8n[52] = "`@stack_size` needs the name of a function (\302\24714.8)";
const uint8_t gm_smr5ddngcjuao[19] = "if (gm_unw.kind) {";
const uint8_t gm_smrla0cd2esrp[14] = "write `{}.{}`";
const uint8_t gm_sn1m0t4k3vpa5[5] = " fix";
const uint8_t gm_sn1r957vteiku[8] = "dv_scan";
const uint8_t gm_sn2qlgie5sklu[45] = "if (gm_unw.frame == &F.h && gm_unw.label == ";
const uint8_t gm_sn4e8vibva5m7[45] = "`break` and `continue` must be inside a loop";
const uint8_t gm_sn57vus2u1uf7[4] = "gm.";
const uint8_t gm_sn5pv7k63ni4c[11] = "` is empty";
const uint8_t gm_sn5rcg6kpf9gq[36] = "`@{}` takes {} positional arguments";
const uint8_t gm_sn9fg2capllh2[79] = "static bool {}(void *code, void *env, gm_node *cx, const void *d, uintptr_t n)";
const uint8_t gm_snauhge6bheis[14] = "--speed-limit";
const uint8_t gm_sngn7trhgdnc2[43] = "`{}` is indexed by `{}` values, not `{}`{}";
const uint8_t gm_snh2jpqenu534[17] = "memmove(&F.ret, ";
const uint8_t gm_snhr0nlm0epj5[60] = "`{}` is permitted only in the body of a `ctl` clause (\302\24714)";
const uint8_t gm_snja7imrvdfb7[11] = "\\u{{{:x}}}";
const uint8_t gm_snl0g0eaf7ift[8] = "sparc64";
const uint8_t gm_sno069vrt5g9q[4] = " } ";
const uint8_t gm_snq4uaiieftl8[6] = "BitOr";
const uint8_t gm_sns2lv549pkqt[53] = "--format=%(refname)%09%(objectname)%09%(*objectname)";
const uint8_t gm_snsu3jrv1dbtj[32] = "` is the name of a builtin type";
const uint8_t gm_snurnbocs9786[49] = "static __attribute__((aligned(4))) {}{}{} {}({})";
const uint8_t gm_so4bvja70211d[63] = "`in` compares with `is`, which is not defined for `{}` (\302\2477.6)";
const uint8_t gm_so4jgosh73gc1[23] = "gm_safe_heap_parts_end";
const uint8_t gm_so6kuvn2nvuue[4] = "lex";
const uint8_t gm_soakgb2h3g40i[4] = "'''";
const uint8_t gm_sod98slk3vnra[20] = "compiler/tir/tir.gm";
const uint8_t gm_sof77pc3u6m60[25] = " __attribute__((aligned(";
const uint8_t gm_sog4l3h5q9oa6[84] = "the left side of an assignment must be a place (a variable, `p^`, field or element)";
const uint8_t gm_soj8art8cj0h6[25] = "*(volatile {} *){} = {};";
const uint8_t gm_sojjfobemrapa[48] = "`{}` is a `{}`, which holds no pointer (\302\24715.7)";
const uint8_t gm_sokiqvrhumq2m[26] = "compiler/native/object.gm";
const uint8_t gm_solbcai20h8gs[7] = "table ";
const uint8_t gm_somb5c8vs83de[35] = "a number cannot have leading zeros";
const uint8_t gm_soohe0i8iafj3[20] = "unknown option `{}`";
const uint8_t gm_sotb03b2eqtp5[20] = "collapsible-else-if";
const uint8_t gm_soulf4opjqcvv[10] = "tag of {}";
const uint8_t gm_sovg8lhrcqaa0[34] = "`--jobs` needs a number, not `{}`";
const uint8_t gm_sovtt6julbcd8[12] = "`--profile=";
const uint8_t gm_sp1cnbsshsv9k[18] = "` has no method `";
const uint8_t gm_sp30r3m0bk0fe[58] = "the {} `{}` overflows or divides by zero with {} (\302\24716.5)";
const uint8_t gm_sp39731r4i1pk[10] = "rev-parse";
const uint8_t gm_sp3k6emq42nh4[10] = "` (\302\2477.6)";
const uint8_t gm_sp3rdossibc7f[4] = "<<\077";
const uint8_t gm_sp4c3k23klmlh[17] = "pointer_question";
const uint8_t gm_sp5lcvg691256[89] = "the result could be called without a handler for `{}`; a cast keeps every effect (\302\2476.6)";
const uint8_t gm_sp6v7m39nim1k[5] = " | (";
const uint8_t gm_sp8o48ld4n4jq[24] = "compiler/parse/types.gm";
const uint8_t gm_sp929adkqo1cd[93] = "effect parameters are types or effect sets: `effect(T: type)`, `effect(E: effects)` (\302\24712.1)";
const uint8_t gm_spak5smc8j24b[14] = "{}(*({} *){})";
const uint8_t gm_spbqvmg1179vc[24] = "cannot {} `{}` and `{}`";
const uint8_t gm_spe8t3e79vnal[7] = "export";
const uint8_t gm_spevct0q3cjgb[5] = "fill";
const uint8_t gm_spf3a0kmdpgm5[6] = "{}#{}";
const uint8_t gm_spgdn9lqvbb1r[28] = "compiler/cgen/safe_views.gm";
const uint8_t gm_spgg3ntgofsmk[47] = ";\012    gm_safe_leave(gm_en);\012    return gm_cr;\012";
const uint8_t gm_sphmte453j9c2[12] = " = handler ";
const uint8_t gm_spmlh93537vbl[26] = "compiler/parse/pattern.gm";
const uint8_t gm_spmv5l6cklh5d[18] = "the template has ";
const uint8_t gm_spn4jhv77b56t[23] = "\012pub endian :: Endian.";
const uint8_t gm_sppohbjp90mol[3] = "-C";
const uint8_t gm_spu2f0on5ea6g[70] = "    {}.c[{}] = gm_safe_from_c(GM_LD(void *, {}.b + {}), {}, {}).cap;\012";
const uint8_t gm_spv9savsu9h0b[4] = "fn ";
const uint8_t gm_sq02q1bjdgrej[123] = ". The server restarted; please report this, with the file that caused it, at https://github.com/chroma04/gamma-lang/issues";
const uint8_t gm_sq5khm5l62ens[37] = "call through a null function pointer";
const uint8_t gm_sq8if5trt5uq0[23] = "(void *)sp{}.ptr, sn{}";
const uint8_t gm_sq94kuvk30n36[6] = "gm_ga";
const uint8_t gm_sqahda31evi4f[9] = " (int)((";
const uint8_t gm_sqas1r3k72n65[51] = "gm_fret:\012    {}return;\012gm_fprop:\012    {}return;\012}}\012";
const uint8_t gm_sqci13ris3rb0[16] = "prepare_codegen";
const uint8_t gm_sqcvjnsub5bfs[53] = "invalid template (in an instantiation used here): {}";
const uint8_t gm_sqg5j5mj6tkb3[77] = "an `if` that gives a value of one expression per branch is written with `=>`";
const uint8_t gm_sqhj00be09q5v[9] = " #packed";
const uint8_t gm_sqirjnd2segia[40] = "array elements are written positionally";
const uint8_t gm_sqks3pnobj8kr[36] = "invalid tag value S({}) for enum {}";
const uint8_t gm_sqldj8dr0j7rf[12] = "#line {} {}";
const uint8_t gm_sqtc9fffut4s2[13] = "const void *";
const uint8_t gm_sr0ifp0tsc2o8[82] = "`; use `.trunc`, `.round`, `.floor`, `.ceil`, `.checked` or `.sat` for an integer";
const uint8_t gm_sr2kfei26cj64[18] = "GM_LD(uintptr_t, ";
const uint8_t gm_sr3d1fuhp5k5v[47] = "    static const gm_safe_aux_desc gm_ad[] = {\012";
const uint8_t gm_sr60aeh9mn0b7[36] = "gm_safe_int_to_ptr((uintptr_t)({}))";
const uint8_t gm_sr8de1o4do8v1[11] = "atomic_xor";
const uint8_t gm_srbq5qj276c59[30] = "invalid `url` of dependency `";
const uint8_t gm_srcsoo8lineh7[3] = "&=";
const uint8_t gm_srk5ceapd1q08[35] = "`, which holds no pointer (\302\24715.7)";
const uint8_t gm_srk8hgivpmv60[18] = "__atomic_store_n(";
const uint8_t gm_srkue5qoqvtpg[41] = "the name of the test as a string literal";
const uint8_t gm_srn7ap14vl6bv[18] = "gm_safe_local_end";
const uint8_t gm_srol0ktjpbtfv[58] = "cannot be checked against `{}`: unknown architecture `{}`";
const uint8_t gm_srpjndhgomg6j[40] = "`fill` is missing from the core library";
const uint8_t gm_srq3d3uf3ufcd[16] = "InstanceDefault";
const uint8_t gm_srs4ljjaijhd2[24] = " lanes with a slice of ";
const uint8_t gm_ss3lpq4se4ir5[5] = "{} *";
const uint8_t gm_ss4e1np28qvnl[11] = " addressed";
const uint8_t gm_ss6cscjfm4jfc[11] = "--location";
const uint8_t gm_ss77f3h3rt6l8[30] = ": return GM_RUN_MAIN(gm_entry";
const uint8_t gm_ss7fs3kpfok5g[10] = "dv_assign";
const uint8_t gm_ss7pu45qp7oic[6] = "<iter";
const uint8_t gm_ss7qhfi2s00na[11] = "<for body>";
const uint8_t gm_ss8fufid8t1o1[32] = "array length {} is out of range";
const uint8_t gm_ss8q42tvppqf5[79] = "invalid integer width in suffix `{}`: widths are 1 to 128 with no leading zero";
const uint8_t gm_ssbpo4qatmvlq[7] = ")0 - (";
const uint8_t gm_ssd6k1tnvttos[15] = "intrinsic @{}\012";
const uint8_t gm_sse9uo3ffn4rj[167] = "static GM_TLS uint8_t gm_gi{};\012static void gm_ginit{}(void);\012static inline uint8_t *gm_ga{}(void) {{ if (!gm_gi{}) {{ gm_gi{} = 1; gm_ginit{}(); }} return gm_g{}; }}\012";
const uint8_t gm_sshj97ls6n4f3[18] = "unmatched closing";
const uint8_t gm_ssittsnqegtmd[16] = "the result of `";
const uint8_t gm_sskd2e48pqlgu[13] = "gm_fiber_new";
const uint8_t gm_ssmuvuejgvj6b[27] = "` needs a mutable receiver";
const uint8_t gm_ssor6j0m3frue[14] = "(uintptr_t){}";
const uint8_t gm_ssp6molhm7a6p[38] = "after the effects of a `with` handler";
const uint8_t gm_ssqifgr2icd6s[3] = " *";
const uint8_t gm_ssru90kh143sf[57] = "gm_safe_val_load_sb({}, {}, {}, {}, {}.b, {}.c, {}, {});";
const uint8_t gm_st5nnur2j246q[36] = ", line);\012    GM_ST(uint32_t, loc + ";
const uint8_t gm_st8ki5f85lc2j[13] = "StaticAssert";
const uint8_t gm_st9n2vprlv3c1[22] = "`is` on `#soa` slices";
const uint8_t gm_staavgn0someg[56] = "expected a handler, but no handler is declared for `{}`";
const uint8_t gm_stb45mimrpgat[22] = "install handler {} {}";
const uint8_t gm_stdh0kbfgj33k[9] = "` with `";
const uint8_t gm_stidgejoe9ul2[11] = "FsReadLink";
const uint8_t gm_stj03kcg480o9[89] = "(uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *){} + {})) << {}";
const uint8_t gm_stk3086jlthon[31] = "((gm_sview){{{}.b, {}.c, {}}})";
const uint8_t gm_stkadnepftc1c[35] = "native: not a relocation of Mach-O";
const uint8_t gm_stl5olh2jfr0d[40] = "; an array is not a slice: pass `a[..]`";
const uint8_t gm_stq0db711o573[15] = "</blockquote>\012";
const uint8_t gm_str5hsguai1r7[34] = "align_offset needs a power of two";
const uint8_t gm_sttv1q0kesvuc[13] = "gm_nt_export";
const uint8_t gm_su0agms0tqg5k[15] = "{}call {} ({})";
const uint8_t gm_su13ngtdjura3[15] = "(void *)&F.w{}";
const uint8_t gm_su1oqg46rlg2d[10] = "this copy";
const uint8_t gm_su2eceicte7s7[6] = " gm_l";
const uint8_t gm_su4chn7b84g90[14] = "escaped_slots";
const uint8_t gm_su5mku12ctc3k[92] = "this compile-time evaluation calls `{}`, which depends on it; the cycle cannot be evaluated";
const uint8_t gm_su7ofilkdis5t[12] = "{} = F.w{};";
const uint8_t gm_su823o267lacu[103] = ") is no longer available in the repository (a tag moved or history was rewritten\077); run `gamma update ";
const uint8_t gm_su8dibgnmpcpa[42] = "effects without a handler at compile time";
const uint8_t gm_su9t2v4p35eij[8] = "gm_trap";
const uint8_t gm_sua01pcqp9hid[29] = ") : (size_t)__builtin_clzll(";
const uint8_t gm_suaek0bfou9a6[14] = "GM_ROUNDEVEN(";
const uint8_t gm_suctpm7bivu2g[48] = "`@bswap` needs an integer of whole bytes, not `";
const uint8_t gm_sud3q9fhrtrgs[116] = "    gm_sview vb = gm_safe_mem_view(gm_safe_val_load_ptr(b.p, b.c, b.c_len, 0), gm_safe_bytes(nb, {}), NULL, 0, 0);\012";
const uint8_t gm_sudt5i80tm2k2[121] = "both sides of `and` must fail the same way: `{}` and `{}` are error types neither of which lifts into the other (\302\24710.6)";
const uint8_t gm_sue26fe85rntf[5] = "note";
const uint8_t gm_sueub9r3m6fh4[39] = "(gm_node *cx, gm_sptr d, uintptr_t n, ";
const uint8_t gm_sufil5dud65av[62] = "if (!{}) gm_trap(\"no handler installed for effect `{}`\", {});";
const uint8_t gm_sujipgkhb2fih[8] = "`, but ";
const uint8_t gm_sulfrs2bmdlu2[6] = "Child";
const uint8_t gm_sumukbecpe78i[25] = "gm_safe_cstr_len({}, {})";
const uint8_t gm_suno9ilftpfht[12] = "net_connect";
const uint8_t gm_suor7sr2pkoei[12] = "__typeof__(";
const uint8_t gm_sus38q16nfojv[7] = "soa {}";
const uint8_t gm_sut5kfu0n4de9[5] = " {} ";
const uint8_t gm_sv10m8g115ng3[59] = "` is a variable, so its value is not known at compile time";
const uint8_t gm_sv3d9namfmaua[9] = "{} *ptr;";
const uint8_t gm_sv61f25m0b9gs[4] = "lib";
const uint8_t gm_sv89ta651gq7u[20] = "#define F (*gm_Fp)\012";
const uint8_t gm_svaet5ugb1fj3[22] = "0x7fffffffffffffffull";
const uint8_t gm_svdi2pk0uienp[45] = "a tuple pattern needs a tuple, but this is `";
const uint8_t gm_svegu6hi5aibp[40] = "`---` requires a plain-data type, but `";
const uint8_t gm_svghvlr5om8a6[29] = "memcpy(&{}, a{}, sizeof {});";
const uint8_t gm_svjma6m3jtkda[144] = "`.{}` rounds a float; an integer converts with `.to(T)`, which traps if the value does not fit, or `.wrap(T)`, which keeps the low bits (\302\2476.6)";
const uint8_t gm_svl5ddjf64ul7[18] = "(); } return gm_g";
const uint8_t gm_svm40kab1ldov[13] = "GM_FFI_SIZE(";
const uint8_t gm_svo5cmtmvr0t5[11] = "` (\302\24711.2)";
const uint8_t gm_svqq3k9j6h1lu[8] = "LaneMax";
const uint8_t gm_svsegvhrrmf7h[18] = "cannot use {}: {}";
const uint8_t gm_svthrqc59hf0v[21] = "function returning `";
const uint8_t gm_svu1o794sairm[19] = ", gm_safe_bytes(sn";
const uint8_t gm_svv7om4nubgua[22] = ": \342\200\246)`, or filled: `";
const uint8_t gm_svv9dg17rf923[20] = " = gm_mul_ovf_i128(";
const uint8_t gm_svvr1nk7igqfd[7] = ").ptr)";
void *const gm_hd3vv13rje3f[] = {(void *)gm_dt3vv13rje3f_0, (void *)gm_dt3vv13rje3f_1};
void *const gm_hd48fi57divu[] = {(void *)gm_dt48fi57divu_0, (void *)gm_dt48fi57divu_1, (void *)gm_dt48fi57divu_2, (void *)gm_dt48fi57divu_3, (void *)gm_dt48fi57divu_4, (void *)gm_dt48fi57divu_5, (void *)gm_dt48fi57divu_6};
void *const gm_hl3eohg13ts7_sso7d0d[] = {(void *)gm_f_for_body_bqaplsh_sso7d0d};
void *const gm_hl4b7beg3i9i[] = {(void *)gm_f_for_body_pu3gp6f};
void *const gm_hl7d1ngb2j81_sso7d0d[] = {(void *)gm_f_for_body_4t65pq2_sso7d0d};
void *const gm_hlbghss76p66_sso7d0d[] = {(void *)gm_f_for_body_nn16jt1_sso7d0d};
void *const gm_hlfemik8j1mt[] = {(void *)gm_f_for_body_1jubeck};
void *const gm_hlinnrcqopuj[] = {(void *)gm_f_for_body_kocuepv};
void *const gm_hlpehub50ivd[] = {(void *)gm_f_for_body_4n63vlt};
void *const gm_hlps9tihqmhg[] = {(void *)gm_f_for_body_5cjd9cq};
