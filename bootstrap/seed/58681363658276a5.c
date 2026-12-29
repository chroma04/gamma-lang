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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cb1h8mol9po_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cc9imq1spis_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_ccad5sps5if_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_ccmgjp6th6r_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; } gm_cfiqcgtjhen_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_chb68ggkfpc_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; } gm_cibcef4h37n_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cjdu4hivd9h_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cokm16n19qb_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; } gm_cvlkvlhfunj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k031v9njpim_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0kae0be6jj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1doup7enuq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k241gida5ts_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3tk35cb5co_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4933b0isai_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k560o79oev2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8pbg2ekhie_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9ejei69efl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka5a39i6fh5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kabmfeaip4o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc9q2mqq4r9_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcf4v49fnk7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf33u0v0m25_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfja0m90lj4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfn1dbkkth6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khrsvrpqlfg_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ki1rrjbgsve_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkek1qulo0s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kl28i34olnu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kljsjmkahn1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kn6n0jo9sqm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kndq4l9r553_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kns6ji4kqa7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ko41ald85n9_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq5t0d5jg61_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq7ipettf1u_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqft7lsucsl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqj1m8ubh8t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks902lbhi7t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv3q76qochj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv7u7rjdj9d_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvirgislfke_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_b16_8 v1; } f1; } gm_t5o0tpv5jka2l;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t5o0tpv5jka2l) == 40 && _Alignof(gm_t5o0tpv5jka2l) == 8 && offsetof(gm_t5o0tpv5jka2l, f0) == 0 && offsetof(gm_t5o0tpv5jka2l, f1) == 8, "layout of `Unsup!string`");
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
struct gm_fr_line_l6u87p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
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
gm_t3mf58gv9kf3n gm_dtjacf2443bu_sjsa68r_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtjacf2443bu_sjsa68r_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_3fakkhl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_45c7fbe(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6ngvuvq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_d6q592e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_gcnvm2l(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_p188o2j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_piee3rm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vlsplip(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
extern const uint8_t gm_c040dhjtnqe[3] __attribute__((aligned(1)));
extern const uint8_t gm_c118f96i9gs[19] __attribute__((aligned(1)));
extern const uint8_t gm_c15htbe5al4[7] __attribute__((aligned(1)));
extern const uint8_t gm_c19g30clc28[5] __attribute__((aligned(1)));
extern const uint8_t gm_c1a7su7cl2q[797] __attribute__((aligned(1)));
extern const uint8_t gm_c1agavde478[5] __attribute__((aligned(1)));
extern const uint8_t gm_c1cb3lujqna[1222] __attribute__((aligned(1)));
extern const uint8_t gm_c2elhq7l2vf[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2lt8b4esfv[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2mocn1cpdr[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2t7r5i5au6[6] __attribute__((aligned(1)));
extern const uint8_t gm_c35cj6dafmd[4] __attribute__((aligned(1)));
extern const uint8_t gm_c36i5rc178k[4] __attribute__((aligned(1)));
extern const uint8_t gm_c36ihkcguof[10] __attribute__((aligned(1)));
extern const uint8_t gm_c37f79jqcno[3] __attribute__((aligned(1)));
extern const uint8_t gm_c3i8biff6gm[11] __attribute__((aligned(1)));
extern const uint8_t gm_c3ki7bqn6sb[21] __attribute__((aligned(1)));
extern const uint8_t gm_c3rtut78srm[6] __attribute__((aligned(1)));
extern const uint8_t gm_c46pkcjofv1[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4b5gel6971[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4mbvod65k7[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4tcbe9jban[8] __attribute__((aligned(1)));
extern const uint8_t gm_c59g5te78bs[8] __attribute__((aligned(1)));
extern const uint8_t gm_c5ddeciv675[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5dlo0d32aa[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5hm1q1bhjb[3] __attribute__((aligned(1)));
extern const uint8_t gm_c5l43506bj1[16] __attribute__((aligned(1)));
extern const uint8_t gm_c5v868sj1i8[10] __attribute__((aligned(1)));
extern const uint8_t gm_c64s6sb4sn9[4] __attribute__((aligned(1)));
extern const uint8_t gm_c6ggm2f8q54[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6ju8nvrgpr[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6k5gehn8jo[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7167246mac[5] __attribute__((aligned(1)));
extern const uint8_t gm_c79qbqmpu02[32] __attribute__((aligned(1)));
extern const uint8_t gm_c7de3eptq2i[7] __attribute__((aligned(1)));
extern const uint8_t gm_c7rk3hjaohl[10] __attribute__((aligned(1)));
extern const uint8_t gm_c866866ffqn[5] __attribute__((aligned(1)));
extern const uint8_t gm_c88l47b7c4j[5] __attribute__((aligned(1)));
extern const uint8_t gm_c88tia8v7a9[8] __attribute__((aligned(1)));
extern const uint8_t gm_c94f17fblj5[1] __attribute__((aligned(1)));
extern const uint8_t gm_c97f5362n6p[8] __attribute__((aligned(1)));
extern const uint8_t gm_c9ae5jeh9nj[38] __attribute__((aligned(1)));
extern const uint8_t gm_c9n447mn3q9[5] __attribute__((aligned(1)));
extern const uint8_t gm_c9rkig62cpc[30] __attribute__((aligned(1)));
extern const uint8_t gm_ca9rshkcbaf[17] __attribute__((aligned(1)));
extern const uint8_t gm_caahfgdch1d[14] __attribute__((aligned(1)));
extern const uint8_t gm_caamgsjq7i6[8] __attribute__((aligned(1)));
extern const uint8_t gm_cab7j216uqg[12] __attribute__((aligned(1)));
extern const uint8_t gm_cactna7apch[35] __attribute__((aligned(1)));
extern const uint8_t gm_cai8do5nnos[12] __attribute__((aligned(1)));
extern const uint8_t gm_carcsp4r6p4[18] __attribute__((aligned(1)));
extern const uint8_t gm_cathcun9ose[9] __attribute__((aligned(1)));
extern const gm_cb1h8mol9po_t gm_cb1h8mol9po[1] __attribute__((aligned(8)));
extern const uint8_t gm_cb4pf8mh5iq[1] __attribute__((aligned(8)));
extern const uint8_t gm_cbci9h62d87[8] __attribute__((aligned(1)));
extern const uint8_t gm_cbdr4br0jt6[1] __attribute__((aligned(1)));
extern const uint8_t gm_cbqocsf2pnm[107] __attribute__((aligned(1)));
extern const uint8_t gm_cbsonm6fi5k[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbu17hrrfed[2] __attribute__((aligned(1)));
extern const uint8_t gm_cc689p8vi5a[17] __attribute__((aligned(1)));
extern const uint8_t gm_cc6fpo8p7e9[2] __attribute__((aligned(1)));
extern const gm_cc9imq1spis_t gm_cc9imq1spis[1] __attribute__((aligned(8)));
extern const gm_ccad5sps5if_t gm_ccad5sps5if[1] __attribute__((aligned(8)));
extern const uint8_t gm_ccg97qeapi6[3] __attribute__((aligned(1)));
extern const gm_ccmgjp6th6r_t gm_ccmgjp6th6r[1] __attribute__((aligned(8)));
extern const uint8_t gm_ccvv8ldejmt[11] __attribute__((aligned(1)));
extern const uint8_t gm_cd1ptb89qfb[5] __attribute__((aligned(1)));
extern const uint8_t gm_cd6tl8qscvm[3] __attribute__((aligned(1)));
extern const uint8_t gm_cdfei2gf9ft[9] __attribute__((aligned(1)));
extern const uint8_t gm_cdg6iib59cd[2] __attribute__((aligned(1)));
extern const uint8_t gm_cdhp3orov5g[5] __attribute__((aligned(1)));
extern const uint8_t gm_cdj0unvh1bb[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdk2l260p1q[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdq4077g2jv[18] __attribute__((aligned(1)));
extern const uint8_t gm_cengcve4em1[1] __attribute__((aligned(8)));
extern const uint8_t gm_cf3s11a39du[10] __attribute__((aligned(1)));
extern const uint8_t gm_cf5nhunqlle[6] __attribute__((aligned(1)));
extern const uint8_t gm_cffqe7h3kdi[5] __attribute__((aligned(1)));
extern const gm_cfiqcgtjhen_t gm_cfiqcgtjhen[1] __attribute__((aligned(8)));
extern const uint8_t gm_cfkvti2s7oq[12] __attribute__((aligned(1)));
extern const uint8_t gm_cflf9dvklnj[4] __attribute__((aligned(1)));
extern const uint8_t gm_cfr4cv5hq4p[13] __attribute__((aligned(1)));
extern const uint8_t gm_cfrmv39c8o8[5] __attribute__((aligned(1)));
extern const uint8_t gm_cg0lhv0lo6t[10] __attribute__((aligned(1)));
extern const uint8_t gm_cg3fqh0m5gc[10] __attribute__((aligned(1)));
extern const uint8_t gm_cgmt38nbmrp[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgnn9n3q0cc[4] __attribute__((aligned(1)));
extern const uint8_t gm_cgnr7qvm21f[2] __attribute__((aligned(1)));
extern const uint8_t gm_ch57q7ijotu[9] __attribute__((aligned(1)));
extern const uint8_t gm_ch6j88vtkil[2] __attribute__((aligned(1)));
extern const gm_chb68ggkfpc_t gm_chb68ggkfpc[1] __attribute__((aligned(8)));
extern const uint8_t gm_chtvo36v3s2[12] __attribute__((aligned(1)));
extern const uint8_t gm_ci0uc4kk6nj[5] __attribute__((aligned(1)));
extern const uint8_t gm_ci55cfu45il[1] __attribute__((aligned(8)));
extern const uint8_t gm_cib7tkhkuf6[3] __attribute__((aligned(1)));
extern const gm_cibcef4h37n_t gm_cibcef4h37n[1] __attribute__((aligned(8)));
extern const uint8_t gm_ciel6i9i2bh[8] __attribute__((aligned(1)));
extern const uint8_t gm_cih80n9cnp6[12] __attribute__((aligned(1)));
extern const uint8_t gm_cipv60gsurt[10] __attribute__((aligned(1)));
extern const uint8_t gm_cj6hocvs91c[5] __attribute__((aligned(1)));
extern const gm_cjdu4hivd9h_t gm_cjdu4hivd9h[1] __attribute__((aligned(8)));
extern const uint8_t gm_cjfbihfba63[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjn1aaeqc06[7] __attribute__((aligned(1)));
extern const uint8_t gm_cjnbk2fbr2e[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjph43shmcu[18] __attribute__((aligned(1)));
extern const uint8_t gm_cjrrgd4q017[3] __attribute__((aligned(1)));
extern const uint8_t gm_ck07ic6qkdb[3] __attribute__((aligned(1)));
extern const uint8_t gm_ck19roh26aa[13] __attribute__((aligned(1)));
extern const uint8_t gm_ck2frdf39i7[5] __attribute__((aligned(1)));
extern const uint8_t gm_ck9pjahg9ap[3] __attribute__((aligned(1)));
extern const uint8_t gm_ckefg6mu4eh[3] __attribute__((aligned(1)));
extern const uint8_t gm_ckifm27qmcp[8] __attribute__((aligned(1)));
extern const uint8_t gm_cl9v6pug2jq[5] __attribute__((aligned(1)));
extern const uint8_t gm_clcdiaiqroa[36] __attribute__((aligned(1)));
extern const uint8_t gm_clrm53haecu[13] __attribute__((aligned(1)));
extern const uint8_t gm_clsh76t6bo9[9] __attribute__((aligned(1)));
extern const uint8_t gm_cm2uhqvlhro[19] __attribute__((aligned(1)));
extern const uint8_t gm_cm7k8v105sj[1] __attribute__((aligned(4)));
extern const uint8_t gm_cm8gajkonri[6] __attribute__((aligned(1)));
extern const uint8_t gm_cm8kbsuigmj[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmdcrpgn3bo[6] __attribute__((aligned(1)));
extern const uint8_t gm_cmrfq817msv[19] __attribute__((aligned(1)));
extern const uint8_t gm_cmumimn4u17[6] __attribute__((aligned(1)));
extern const uint8_t gm_cn2rda1ckd7[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn5o9db14pq[11] __attribute__((aligned(1)));
extern const uint8_t gm_cn95gmhnbif[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn9fr6i9ump[10] __attribute__((aligned(1)));
extern const uint8_t gm_cnbt0kfagfe[2] __attribute__((aligned(1)));
extern const uint8_t gm_co8dhcsf0bg[4] __attribute__((aligned(1)));
extern const uint8_t gm_co987o3ird4[8] __attribute__((aligned(1)));
extern const uint8_t gm_coch9gnvmep[11] __attribute__((aligned(1)));
extern const uint8_t gm_cogdbob2e97[5] __attribute__((aligned(1)));
extern const gm_cokm16n19qb_t gm_cokm16n19qb[1] __attribute__((aligned(8)));
extern const uint8_t gm_cpgkkof10tf[8] __attribute__((aligned(1)));
extern const uint8_t gm_cpsv485lc7v[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqb1jv05g6h[6] __attribute__((aligned(1)));
extern const uint8_t gm_cqmh9ctmru3[8] __attribute__((aligned(1)));
extern const uint8_t gm_cr046dlv3ko[4] __attribute__((aligned(1)));
extern const uint8_t gm_cr195q364q9[5] __attribute__((aligned(1)));
extern const uint8_t gm_cr70jibs5dt[11] __attribute__((aligned(1)));
extern const uint8_t gm_crbh1vua48e[3] __attribute__((aligned(1)));
extern const uint8_t gm_crg7gav7pqq[16] __attribute__((aligned(1)));
extern const uint8_t gm_crkc0uae5js[16] __attribute__((aligned(1)));
extern const uint8_t gm_crml3lc93qp[9] __attribute__((aligned(1)));
extern const uint8_t gm_crvlpdiqjph[15] __attribute__((aligned(1)));
extern const uint8_t gm_cs6o4p24v48[5] __attribute__((aligned(1)));
extern const uint8_t gm_cssmqkkvhqk[3] __attribute__((aligned(1)));
extern const uint8_t gm_ctl0ioljsaq[2] __attribute__((aligned(1)));
extern const uint8_t gm_cto2efpgimf[7] __attribute__((aligned(1)));
extern const uint8_t gm_ctpvvbv72j0[5] __attribute__((aligned(1)));
extern const uint8_t gm_ctr1s8fvopi[58] __attribute__((aligned(1)));
extern const uint8_t gm_ctvq6khj005[11] __attribute__((aligned(1)));
extern const uint8_t gm_cu4sm80ack3[1] __attribute__((aligned(1)));
extern const uint8_t gm_cujfg422jn8[15] __attribute__((aligned(1)));
extern const uint8_t gm_cuncmusjbv3[10] __attribute__((aligned(1)));
extern const uint8_t gm_cuokidpd7vd[5] __attribute__((aligned(1)));
extern const uint8_t gm_cuooja89pgd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cv4uou2k7mr[18] __attribute__((aligned(1)));
extern const uint8_t gm_cv7qb6ojs8u[15] __attribute__((aligned(1)));
extern const uint8_t gm_cv88avb349r[4] __attribute__((aligned(1)));
extern const uint8_t gm_cvdcuck4f17[7] __attribute__((aligned(1)));
extern const gm_cvlkvlhfunj_t gm_cvlkvlhfunj[1] __attribute__((aligned(8)));
extern void *const gm_hdjacf2443bu_sjsa68r[];
extern void *const gm_hl0rv6t1kjg3[];
extern void *const gm_hl16h25b5i0s[];
extern void *const gm_hl3ah26t1c6s[];
extern void *const gm_hl461s7lla90[];
extern void *const gm_hl5d2pdimfj1[];
extern void *const gm_hl6srek0vftc[];
extern void *const gm_hl9njjuoe6v6[];
extern void *const gm_hln4hkm5bfv5_sso7d0d[];
extern const gm_k031v9njpim_t gm_k031v9njpim[1] __attribute__((aligned(8)));
extern const gm_k0kae0be6jj_t gm_k0kae0be6jj[1] __attribute__((aligned(8)));
extern const gm_k1doup7enuq_t gm_k1doup7enuq[1] __attribute__((aligned(8)));
extern const gm_k241gida5ts_t gm_k241gida5ts[1] __attribute__((aligned(8)));
extern const gm_k3tk35cb5co_t gm_k3tk35cb5co[1] __attribute__((aligned(8)));
extern const gm_k4933b0isai_t gm_k4933b0isai[1] __attribute__((aligned(8)));
extern const gm_k560o79oev2_t gm_k560o79oev2[1] __attribute__((aligned(8)));
extern const gm_k8pbg2ekhie_t gm_k8pbg2ekhie[1] __attribute__((aligned(8)));
extern const gm_k9ejei69efl_t gm_k9ejei69efl[1] __attribute__((aligned(8)));
extern const gm_ka5a39i6fh5_t gm_ka5a39i6fh5[1] __attribute__((aligned(8)));
extern const gm_kabmfeaip4o_t gm_kabmfeaip4o[1] __attribute__((aligned(8)));
extern const gm_kc9q2mqq4r9_t gm_kc9q2mqq4r9[1] __attribute__((aligned(8)));
extern const gm_kcf4v49fnk7_t gm_kcf4v49fnk7[1] __attribute__((aligned(8)));
extern const gm_kf33u0v0m25_t gm_kf33u0v0m25[1] __attribute__((aligned(8)));
extern const gm_kfja0m90lj4_t gm_kfja0m90lj4[1] __attribute__((aligned(8)));
extern const gm_kfn1dbkkth6_t gm_kfn1dbkkth6[1] __attribute__((aligned(8)));
extern const gm_khrsvrpqlfg_t gm_khrsvrpqlfg[1] __attribute__((aligned(8)));
extern const gm_ki1rrjbgsve_t gm_ki1rrjbgsve[1] __attribute__((aligned(8)));
extern const gm_kkek1qulo0s_t gm_kkek1qulo0s[1] __attribute__((aligned(8)));
extern const gm_kl28i34olnu_t gm_kl28i34olnu[1] __attribute__((aligned(8)));
extern const gm_kljsjmkahn1_t gm_kljsjmkahn1[1] __attribute__((aligned(8)));
extern const gm_kn6n0jo9sqm_t gm_kn6n0jo9sqm[1] __attribute__((aligned(8)));
extern const gm_kndq4l9r553_t gm_kndq4l9r553[1] __attribute__((aligned(8)));
extern const gm_kns6ji4kqa7_t gm_kns6ji4kqa7[1] __attribute__((aligned(8)));
extern const gm_ko41ald85n9_t gm_ko41ald85n9[1] __attribute__((aligned(8)));
extern const gm_kq5t0d5jg61_t gm_kq5t0d5jg61[1] __attribute__((aligned(8)));
extern const gm_kq7ipettf1u_t gm_kq7ipettf1u[1] __attribute__((aligned(8)));
extern const gm_kqft7lsucsl_t gm_kqft7lsucsl[1] __attribute__((aligned(8)));
extern const gm_kqj1m8ubh8t_t gm_kqj1m8ubh8t[1] __attribute__((aligned(8)));
extern const gm_ks902lbhi7t_t gm_ks902lbhi7t[1] __attribute__((aligned(8)));
extern const gm_kv3q76qochj_t gm_kv3q76qochj[1] __attribute__((aligned(8)));
extern const gm_kv7u7rjdj9d_t gm_kv7u7rjdj9d[1] __attribute__((aligned(8)));
extern const gm_kvirgislfke_t gm_kvirgislfke[1] __attribute__((aligned(8)));
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s03itq0fotubb[14];
extern const uint8_t gm_s064htvgs8b59[69];
extern const uint8_t gm_s069kf53uhd4o[45];
extern const uint8_t gm_s07kn8g6i6s3s[27];
extern const uint8_t gm_s08fuan8vv08d[10];
extern const uint8_t gm_s0egga7ba3f9g[61];
extern const uint8_t gm_s0eqj4lpigq5t[7];
extern const uint8_t gm_s0flic1r29j4i[14];
extern const uint8_t gm_s0hpps7km4n5p[9];
extern const uint8_t gm_s0iioal6odpu7[11];
extern const uint8_t gm_s0k8sea1jhldg[21];
extern const uint8_t gm_s0kbj4moi16fu[16];
extern const uint8_t gm_s0kc1hjsjf2hu[11];
extern const uint8_t gm_s0l81imssm78p[7];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m44b6hv2j67[10];
extern const uint8_t gm_s0m9d22aen6f8[2];
extern const uint8_t gm_s0r850bpi2rnm[14];
extern const uint8_t gm_s0rf6vfaape8f[69];
extern const uint8_t gm_s0s4ef50964r9[3];
extern const uint8_t gm_s0sgp82v8se7l[11];
extern const uint8_t gm_s0sjsinrrbrll[14];
extern const uint8_t gm_s0ucactj6hj0a[4];
extern const uint8_t gm_s0uum3co6vapt[23];
extern const uint8_t gm_s107olobe2ou0[28];
extern const uint8_t gm_s129bqtq598qj[54];
extern const uint8_t gm_s12b39d0rgdtc[56];
extern const uint8_t gm_s12khqa42i680[29];
extern const uint8_t gm_s15g40fmv51gv[59];
extern const uint8_t gm_s17uhrtdo7u30[2];
extern const uint8_t gm_s18jt5n9gcaba[21];
extern const uint8_t gm_s1a1820qk5dro[23];
extern const uint8_t gm_s1alpdaq78k1g[5];
extern const uint8_t gm_s1amcoqteaeio[38];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1d673tn03i3r[5];
extern const uint8_t gm_s1djo7fpeeqnt[11];
extern const uint8_t gm_s1e7k26kdaoj3[31];
extern const uint8_t gm_s1ev691fob1jc[35];
extern const uint8_t gm_s1h9rpfuhvh29[60];
extern const uint8_t gm_s1hqit71cp587[9];
extern const uint8_t gm_s1mud7cvvuuon[4];
extern const uint8_t gm_s1n20vngt0mkv[3];
extern const uint8_t gm_s1qg2o3u87i5l[32];
extern const uint8_t gm_s1rpc945q7l9o[15];
extern const uint8_t gm_s1t9ao79ferut[22];
extern const uint8_t gm_s1utcdes4r8ku[7];
extern const uint8_t gm_s1vidbqnhgsdd[31];
extern const uint8_t gm_s205esok2u8pk[4];
extern const uint8_t gm_s209nrdd09rdp[4];
extern const uint8_t gm_s21284p79u3jq[14];
extern const uint8_t gm_s21p9lk1fekhr[73];
extern const uint8_t gm_s22mk3qhbqci2[11];
extern const uint8_t gm_s234c3ipgrtdk[23];
extern const uint8_t gm_s23s60tf3fq5h[34];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s25tpihkedo40[12];
extern const uint8_t gm_s26cjdp185rsj[16];
extern const uint8_t gm_s279prgpe3e6k[74];
extern const uint8_t gm_s28ijm46j20ds[8];
extern const uint8_t gm_s29cvp3di8ou1[4];
extern const uint8_t gm_s2bomb7n83hrh[14];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2d9sjnr88ud8[16];
extern const uint8_t gm_s2dtfgg301ms9[24];
extern const uint8_t gm_s2ea46cnsj1sj[20];
extern const uint8_t gm_s2fp7iapio2lo[11];
extern const uint8_t gm_s2jd4r04un9mn[52];
extern const uint8_t gm_s2k1l0sh4mlmv[10];
extern const uint8_t gm_s2lp50v0ld3h3[12];
extern const uint8_t gm_s2lqviqhbluef[5];
extern const uint8_t gm_s2m3pa8n4g75s[10];
extern const uint8_t gm_s2musup6a9mqi[6];
extern const uint8_t gm_s2ndavmvvcoki[8];
extern const uint8_t gm_s2ne1bsose7md[36];
extern const uint8_t gm_s2ot4uojp2s87[7];
extern const uint8_t gm_s2ph2ad6lffbq[17];
extern const uint8_t gm_s2q18esn6v4q4[17];
extern const uint8_t gm_s2rbapbbig1pe[19];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s2uimijqjekbd[67];
extern const uint8_t gm_s2uqljf8sumcn[11];
extern const uint8_t gm_s2v0mmbl3fojp[55];
extern const uint8_t gm_s31ag3l5et116[14];
extern const uint8_t gm_s31g9ftlb6lgj[11];
extern const uint8_t gm_s32blj9c3tc60[11];
extern const uint8_t gm_s33h2lce46bnm[9];
extern const uint8_t gm_s35qfb045sqkh[59];
extern const uint8_t gm_s37bjoti5ap1o[56];
extern const uint8_t gm_s38r7nm91r4l0[12];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s3b32la11650d[51];
extern const uint8_t gm_s3bddqij01brp[83];
extern const uint8_t gm_s3bif01ngrukj[3];
extern const uint8_t gm_s3bli9pbcj81a[12];
extern const uint8_t gm_s3brf0f9sa1j7[26];
extern const uint8_t gm_s3bt85rmvur4m[16];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3horpa2mrqbe[18];
extern const uint8_t gm_s3hqs40g2kokp[9];
extern const uint8_t gm_s3inajboct11s[8];
extern const uint8_t gm_s3ks2qlmjeh74[11];
extern const uint8_t gm_s3mvfcnrk9f21[48];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3qd7ldqb9526[29];
extern const uint8_t gm_s3qnfqte7c8r2[35];
extern const uint8_t gm_s3s3f51deldvl[16];
extern const uint8_t gm_s3s76fqo1a9jk[24];
extern const uint8_t gm_s3t3r41giacns[14];
extern const uint8_t gm_s3thrieq7sddl[23];
extern const uint8_t gm_s3tr540lff6s6[11];
extern const uint8_t gm_s3udkpu8iv0h2[75];
extern const uint8_t gm_s418vrbemh247[49];
extern const uint8_t gm_s41sdeqq056ae[9];
extern const uint8_t gm_s4238sojpefbb[11];
extern const uint8_t gm_s42bvs5l5hcla[4];
extern const uint8_t gm_s43jqu37ghtoq[19];
extern const uint8_t gm_s43sk7g92lovh[13];
extern const uint8_t gm_s45ldp85kgo52[69];
extern const uint8_t gm_s4873mb1qbjh2[5];
extern const uint8_t gm_s489g6hodd4uq[44];
extern const uint8_t gm_s48ashbog6rv5[2];
extern const uint8_t gm_s48iukd74s6c6[22];
extern const uint8_t gm_s48ncm4g2ta6d[21];
extern const uint8_t gm_s4a4j4epvkeso[11];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4bcn9pd0h83n[48];
extern const uint8_t gm_s4bdmssec9aiu[4];
extern const uint8_t gm_s4cm3nbv0nhtk[21];
extern const uint8_t gm_s4d81vdcmt94n[14];
extern const uint8_t gm_s4gh6uvc8i8um[24];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4kh79b1n92pm[10];
extern const uint8_t gm_s4lkolk8o9s40[26];
extern const uint8_t gm_s4lt93qhapike[4];
extern const uint8_t gm_s4m36jv5rcfat[13];
extern const uint8_t gm_s4niue72anpss[37];
extern const uint8_t gm_s4nk259sisvmu[96];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4otfbu8ml1qq[7];
extern const uint8_t gm_s4p5imo39raaq[40];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s4rr6a2j9pjhb[35];
extern const uint8_t gm_s4uditudns916[3];
extern const uint8_t gm_s4voqjf3cfb19[96];
extern const uint8_t gm_s504uhu5un9s8[18];
extern const uint8_t gm_s520nu4qcaerc[6];
extern const uint8_t gm_s52jn4s18md6n[16];
extern const uint8_t gm_s542rn9shphg8[16];
extern const uint8_t gm_s565fgm0tsngr[15];
extern const uint8_t gm_s56sui597ikgs[12];
extern const uint8_t gm_s57s2ms1r2hop[24];
extern const uint8_t gm_s58677q369vuo[50];
extern const uint8_t gm_s58rgrgmho9sa[68];
extern const uint8_t gm_s5d61505iu9ig[12];
extern const uint8_t gm_s5ed1f66u9mdp[28];
extern const uint8_t gm_s5h56l0rhp6cl[6];
extern const uint8_t gm_s5i5916q14n4u[11];
extern const uint8_t gm_s5k56vqvt8t7d[12];
extern const uint8_t gm_s5lk0utb9h01t[3];
extern const uint8_t gm_s5m5tvcmsg89d[9];
extern const uint8_t gm_s5mu2shl2bmft[14];
extern const uint8_t gm_s5om28rj8ddf9[28];
extern const uint8_t gm_s5oredgotak9m[58];
extern const uint8_t gm_s5pq4t98troao[34];
extern const uint8_t gm_s5s1m7053mh3n[8];
extern const uint8_t gm_s5sdmhb4570qm[20];
extern const uint8_t gm_s5t5jm6ask6ip[15];
extern const uint8_t gm_s5tee1epg2e5a[24];
extern const uint8_t gm_s601j8au4fcin[6];
extern const uint8_t gm_s615gqen9ca7q[16];
extern const uint8_t gm_s658vrmfgnecg[28];
extern const uint8_t gm_s65pat8dude50[6];
extern const uint8_t gm_s68voc4rs92m2[15];
extern const uint8_t gm_s6cchf3tcs9e4[21];
extern const uint8_t gm_s6crgcpmbnbjd[11];
extern const uint8_t gm_s6f0l2e1iha9i[8];
extern const uint8_t gm_s6gnskloov1dv[15];
extern const uint8_t gm_s6groq37ram3h[6];
extern const uint8_t gm_s6i2cgc2057sp[5];
extern const uint8_t gm_s6ibuqseh9tt7[152];
extern const uint8_t gm_s6ipt60dh9o1j[11];
extern const uint8_t gm_s6lcmor84nt1l[4];
extern const uint8_t gm_s6lddausbiitu[9];
extern const uint8_t gm_s6m85k2msftg6[19];
extern const uint8_t gm_s6mdrbgb4t376[12];
extern const uint8_t gm_s6ocl6n3lno8m[8];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s7278rr8ss873[19];
extern const uint8_t gm_s72c6fd4d79tp[13];
extern const uint8_t gm_s7356otkneuq6[101];
extern const uint8_t gm_s7c8ep4trp7bk[7];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7cn098jq5gvg[9];
extern const uint8_t gm_s7dkth8ij4dnh[19];
extern const uint8_t gm_s7dobq9tho3k8[96];
extern const uint8_t gm_s7f5nb5ejt9b5[8];
extern const uint8_t gm_s7ifmhl5viqvs[10];
extern const uint8_t gm_s7l364ovtqdus[5];
extern const uint8_t gm_s7ni4ei2275l9[13];
extern const uint8_t gm_s7spn02nsqs4u[18];
extern const uint8_t gm_s7svim2n95chf[25];
extern const uint8_t gm_s7u3qhd03rfo3[17];
extern const uint8_t gm_s7vt7hgga3uq7[7];
extern const uint8_t gm_s805anh9k3rr5[7];
extern const uint8_t gm_s80ddhqa1o9i9[7];
extern const uint8_t gm_s80tqs0e3u7de[11];
extern const uint8_t gm_s81f5igr577he[14];
extern const uint8_t gm_s81g3tb5e4vc1[3];
extern const uint8_t gm_s84lh6to0er2m[19];
extern const uint8_t gm_s85kbq4rs5fa7[83];
extern const uint8_t gm_s86fb5obo4kb8[154];
extern const uint8_t gm_s885vckaljhqv[3];
extern const uint8_t gm_s88gcihrgf5os[8];
extern const uint8_t gm_s8a33u6s5sjkv[20];
extern const uint8_t gm_s8abg3vemofr6[4];
extern const uint8_t gm_s8afn1h3asffl[32];
extern const uint8_t gm_s8bgt7glif1c9[34];
extern const uint8_t gm_s8bhtqu29n7b4[39];
extern const uint8_t gm_s8de5r2vp8807[20];
extern const uint8_t gm_s8ea9885mu6jv[28];
extern const uint8_t gm_s8ei36h3rj566[14];
extern const uint8_t gm_s8gaig0cs2uce[19];
extern const uint8_t gm_s8i44sm1b77f2[121];
extern const uint8_t gm_s8krlr0c92m1s[15];
extern const uint8_t gm_s8m8lg034q48k[23];
extern const uint8_t gm_s8o1jnchmsg7i[7];
extern const uint8_t gm_s8oq9c4aac3sc[52];
extern const uint8_t gm_s8tfl6snglqci[19];
extern const uint8_t gm_s8tkcvj979r0i[12];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s929lennfd3g6[5];
extern const uint8_t gm_s92bsau1tocac[12];
extern const uint8_t gm_s92hgp9htn7k0[21];
extern const uint8_t gm_s9a28ms15lm3j[7];
extern const uint8_t gm_s9a5gv32d16bc[88];
extern const uint8_t gm_s9ab1ohnfcjkc[6];
extern const uint8_t gm_s9abd2e9it4et[67];
extern const uint8_t gm_s9b7nekk74u38[3];
extern const uint8_t gm_s9caepulv0516[9];
extern const uint8_t gm_s9k5efk65sblm[12];
extern const uint8_t gm_s9kh4fss59pii[11];
extern const uint8_t gm_s9md3pg6vlt5h[3];
extern const uint8_t gm_s9mgt1mkhtf42[6];
extern const uint8_t gm_s9vatvuvh26vj[32];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa0e1uvamqopv[28];
extern const uint8_t gm_sa16a135q4am6[13];
extern const uint8_t gm_sa23gppmgki7j[11];
extern const uint8_t gm_sa2h9vonan0ma[4];
extern const uint8_t gm_sa5v7oq7un6c6[84];
extern const uint8_t gm_sa66bmdtvuttp[34];
extern const uint8_t gm_sa7tr9aaspmun[5];
extern const uint8_t gm_sa8gjfvck9d40[30];
extern const uint8_t gm_sa9dtqeprt7kf[75];
extern const uint8_t gm_sa9ktp2t0q9rs[34];
extern const uint8_t gm_sabc7m3rug04j[3];
extern const uint8_t gm_sac01n562d8ve[59];
extern const uint8_t gm_sacp1c443ht6i[39];
extern const uint8_t gm_sadscuj628cl7[8];
extern const uint8_t gm_saempncqkf91r[3];
extern const uint8_t gm_saernrvgg12g8[38];
extern const uint8_t gm_sahim4484f9l7[3];
extern const uint8_t gm_saimr6ebj0d4t[12];
extern const uint8_t gm_sakmuvnjjp217[10];
extern const uint8_t gm_salbpgh5m2h5m[15];
extern const uint8_t gm_san7he7q20qtj[7];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sap9oatgj29c2[13];
extern const uint8_t gm_sarrh8sv3tpht[32];
extern const uint8_t gm_sas87vff32eaf[43];
extern const uint8_t gm_sat2dkjf2ekde[12];
extern const uint8_t gm_satkhe9qra7p5[13];
extern const uint8_t gm_savg92sdg6694[35];
extern const uint8_t gm_sb0fu128u868p[27];
extern const uint8_t gm_sb36bkunl16pp[22];
extern const uint8_t gm_sb4m5qm2daehm[22];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_sb6c4qgs6rpfi[8];
extern const uint8_t gm_sb9fu6ufbt9g1[17];
extern const uint8_t gm_sbabluaguu2bc[51];
extern const uint8_t gm_sbapuchngtvak[28];
extern const uint8_t gm_sbd6ket0ql5ab[9];
extern const uint8_t gm_sbe9uv194cpmc[16];
extern const uint8_t gm_sbf97lnc5053k[10];
extern const uint8_t gm_sbgl5dgur8udg[7];
extern const uint8_t gm_sbgqae2tm3q08[39];
extern const uint8_t gm_sbim95dtkmqmv[49];
extern const uint8_t gm_sbk48vc8h32c1[9];
extern const uint8_t gm_sbmip2b8id5kt[4];
extern const uint8_t gm_sbn0999b7p1ph[83];
extern const uint8_t gm_sbogjvj4tk89h[37];
extern const uint8_t gm_sc06resjcdhg4[19];
extern const uint8_t gm_sc12loraoaq3m[7];
extern const uint8_t gm_sc2tqolbo0u3i[32];
extern const uint8_t gm_sc3bqijmg4vn7[14];
extern const uint8_t gm_sc3p6dp1skc87[8];
extern const uint8_t gm_sc5aaou69jljp[10];
extern const uint8_t gm_sc71n5mgucblh[50];
extern const uint8_t gm_sc9goq69s6n9d[37];
extern const uint8_t gm_scb853lmgr58k[6];
extern const uint8_t gm_scbh32nemcals[39];
extern const uint8_t gm_scbrbhepkh2rj[25];
extern const uint8_t gm_scd25kom6sdt8[34];
extern const uint8_t gm_sce79e7st00ad[4];
extern const uint8_t gm_scfppf8naer38[21];
extern const uint8_t gm_sch7ep6ht4utr[58];
extern const uint8_t gm_schn9bp2k5kqo[47];
extern const uint8_t gm_scj8qp34gs3m8[58];
extern const uint8_t gm_scm3afv9qr78v[5];
extern const uint8_t gm_scmp8kk3f4q6t[46];
extern const uint8_t gm_scogrgnqo3tpu[22];
extern const uint8_t gm_scs1evojsik8q[4];
extern const uint8_t gm_scsl23nf1o7fu[13];
extern const uint8_t gm_sct0vr0h329vl[43];
extern const uint8_t gm_sct928cj9v78e[137];
extern const uint8_t gm_scuk06k7bptec[12];
extern const uint8_t gm_scuuurra3objj[133];
extern const uint8_t gm_scvhpklutvpjg[4];
extern const uint8_t gm_sd28nb0n7lqmc[13];
extern const uint8_t gm_sd323o3qr3mfd[64];
extern const uint8_t gm_sd4sd2h1n94bh[7];
extern const uint8_t gm_sd5g4r2t5gcbk[25];
extern const uint8_t gm_sd97d6kmlmb3h[30];
extern const uint8_t gm_sda1bf43v6985[10];
extern const uint8_t gm_sdad15q200tmk[4];
extern const uint8_t gm_sdbocdqbukr6k[77];
extern const uint8_t gm_sddghgsivu6pc[17];
extern const uint8_t gm_sddnsndqgnosl[31];
extern const uint8_t gm_sdgdb59na1854[23];
extern const uint8_t gm_sdgiuincq4rs9[34];
extern const uint8_t gm_sdhlphf1ucpbo[18];
extern const uint8_t gm_sdjk9c005ec9t[13];
extern const uint8_t gm_sdl8tumkl2cie[24];
extern const uint8_t gm_sdle7podd8151[45];
extern const uint8_t gm_sdmsp4uj7a7m6[18];
extern const uint8_t gm_sdmtl8vq6k6qg[13];
extern const uint8_t gm_sdod3eg1hkfc3[8];
extern const uint8_t gm_sdq66cp51pg1r[11];
extern const uint8_t gm_sdq6l7oddjqfe[12];
extern const uint8_t gm_sdriahok6illd[12];
extern const uint8_t gm_sds1asc07m30k[16];
extern const uint8_t gm_sdsrtcf8ng48d[6];
extern const uint8_t gm_sdt9q53qgnu87[7];
extern const uint8_t gm_sdtdaesvk7dfl[8];
extern const uint8_t gm_sdtjbut83s1a1[21];
extern const uint8_t gm_sdtthp48kia81[5];
extern const uint8_t gm_sdv6tt97thssp[22];
extern const uint8_t gm_se0f2jka437t4[2];
extern const uint8_t gm_se0kk0u6b53ko[6];
extern const uint8_t gm_se43ddanqan26[38];
extern const uint8_t gm_se7gs48u9l3d7[10];
extern const uint8_t gm_sea3fo99uorj3[15];
extern const uint8_t gm_seb2o268bfiia[11];
extern const uint8_t gm_seccpktgmrevt[2];
extern const uint8_t gm_sech7am46drki[16];
extern const uint8_t gm_sed64s2n0ri16[52];
extern const uint8_t gm_see8vnu57d7bv[62];
extern const uint8_t gm_seg5mo9lt1vgq[11];
extern const uint8_t gm_seidpmiq51gtp[60];
extern const uint8_t gm_sekmbu83qkg9c[44];
extern const uint8_t gm_selnb2co583fc[6];
extern const uint8_t gm_seqct31gk1mcv[7];
extern const uint8_t gm_serd0h8povggs[12];
extern const uint8_t gm_sf1hl3n20st3g[37];
extern const uint8_t gm_sf1qp7r4ktsd1[11];
extern const uint8_t gm_sf42bd5sk6816[26];
extern const uint8_t gm_sf4838dfeuobc[14];
extern const uint8_t gm_sf76hs71uqrav[11];
extern const uint8_t gm_sf8fqqp3uol4k[5];
extern const uint8_t gm_sfauuilfpmnhr[9];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfde9lsgge1ld[26];
extern const uint8_t gm_sffaaft3ajevm[14];
extern const uint8_t gm_sffbik0ast0lg[53];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_sfjgnqafq5h3o[12];
extern const uint8_t gm_sfkmkcagsnqnb[7];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmiq36kj1enk[10];
extern const uint8_t gm_sfmon6121k3h6[13];
extern const uint8_t gm_sfn9k9vgl9ged[28];
extern const uint8_t gm_sfpdckbabsquc[18];
extern const uint8_t gm_sfr07t5ejnq1o[13];
extern const uint8_t gm_sfrdbcc53tuv9[18];
extern const uint8_t gm_sfs2er8pil2af[11];
extern const uint8_t gm_sftkp1r7uetfv[10];
extern const uint8_t gm_sftsgqmuh85ap[54];
extern const uint8_t gm_sfuh3dki1la7r[32];
extern const uint8_t gm_sg344a2p7u6i6[6];
extern const uint8_t gm_sg3tbh7ao0hd4[14];
extern const uint8_t gm_sg46oe1nh64ub[9];
extern const uint8_t gm_sg4kirhst3a6p[15];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg7i6m1frjk5n[63];
extern const uint8_t gm_sg8a1r64kvpgo[3];
extern const uint8_t gm_sg8ojjtakanaa[5];
extern const uint8_t gm_sg90up8jjg51i[15];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgc7crh43q9tj[6];
extern const uint8_t gm_sgcuckp03jlhp[23];
extern const uint8_t gm_sgdhopeojn2e4[50];
extern const uint8_t gm_sghautilepqio[13];
extern const uint8_t gm_sgks95jf6fs73[21];
extern const uint8_t gm_sgls2f653rbea[17];
extern const uint8_t gm_sgme8q1t414rd[19];
extern const uint8_t gm_sgmhc3klfmn46[5];
extern const uint8_t gm_sgminksoshi0o[5];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgpdmvc9s0d2p[3];
extern const uint8_t gm_sgpn27p7jhj9p[12];
extern const uint8_t gm_sgpp0p44ddknc[76];
extern const uint8_t gm_sgss6c25d4d3i[18];
extern const uint8_t gm_sgtas2136hsl5[36];
extern const uint8_t gm_sgtmc08t3k49t[42];
extern const uint8_t gm_sgtriqnjufjbf[10];
extern const uint8_t gm_sgug8jg088d4p[29];
extern const uint8_t gm_sguqrpr7akp41[28];
extern const uint8_t gm_sgvhjfacilshn[9];
extern const uint8_t gm_sh00ruc3m501e[42];
extern const uint8_t gm_sh01rb1u2jpfs[19];
extern const uint8_t gm_sh09ul4fvjk00[36];
extern const uint8_t gm_sh0fsro8kchj4[52];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh3f6cabpefdd[30];
extern const uint8_t gm_sh40na9qbga3l[2];
extern const uint8_t gm_sh4tv9otnj248[38];
extern const uint8_t gm_sh60fnu12bsq9[24];
extern const uint8_t gm_sh80f3uu4sbhj[21];
extern const uint8_t gm_shaig3doj1bg7[5];
extern const uint8_t gm_shb5dhf7pftn9[17];
extern const uint8_t gm_shcu73rsj445k[13];
extern const uint8_t gm_shfae2hkjlb47[15];
extern const uint8_t gm_shgnbj7sh9gfu[11];
extern const uint8_t gm_shhr567jcclrl[10];
extern const uint8_t gm_shr2dul5unlgn[16];
extern const uint8_t gm_shrkv4i47o0j1[22];
extern const uint8_t gm_shsv7bl83q04d[9];
extern const uint8_t gm_shtrdthev5fjn[14];
extern const uint8_t gm_shv6bje346670[30];
extern const uint8_t gm_shvaf7mhj71uv[13];
extern const uint8_t gm_si3qm04ntebij[6];
extern const uint8_t gm_si416c0mdacrd[5];
extern const uint8_t gm_si4j8sh2qika1[3];
extern const uint8_t gm_si57nml2olpcu[109];
extern const uint8_t gm_si6sj8l0mvqv6[10];
extern const uint8_t gm_si9au686nglna[8];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sicq0s9qknrke[25];
extern const uint8_t gm_sidiiakhbvqqi[9];
extern const uint8_t gm_sie9phnhh4ub6[11];
extern const uint8_t gm_sifqqc9n3eem2[6];
extern const uint8_t gm_sihr7qmh227og[26];
extern const uint8_t gm_siic7p394dov6[13];
extern const uint8_t gm_sij6bc8bh95o1[59];
extern const uint8_t gm_sinmpfqtbo9in[5];
extern const uint8_t gm_sipl3sadnsplu[8];
extern const uint8_t gm_siqqbpd696p8o[10];
extern const uint8_t gm_sit8u7uppaik9[7];
extern const uint8_t gm_sitcmrrnvoedc[55];
extern const uint8_t gm_sitdk9ha0of5a[27];
extern const uint8_t gm_sive7ce5krqer[18];
extern const uint8_t gm_sj2if4k4r1jer[8];
extern const uint8_t gm_sj3m78jf2dftr[24];
extern const uint8_t gm_sj4n6nvsgq2jn[43];
extern const uint8_t gm_sj4nhb5mobdan[37];
extern const uint8_t gm_sj5ha5gvjvdal[27];
extern const uint8_t gm_sj7ekh5fmerq5[11];
extern const uint8_t gm_sj7kfef17i9q2[9];
extern const uint8_t gm_sjaeqf6f3s51a[45];
extern const uint8_t gm_sjb8gf8n3vsft[42];
extern const uint8_t gm_sjc9ao9066c7n[33];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdmecn43mg7g[5];
extern const uint8_t gm_sjdpong463aqo[80];
extern const uint8_t gm_sje5ju3g50khr[13];
extern const uint8_t gm_sjef1iqti8f5h[5];
extern const uint8_t gm_sjef42qppvao3[5];
extern const uint8_t gm_sjetu5176c70q[213];
extern const uint8_t gm_sjf1ubv0c0jn1[38];
extern const uint8_t gm_sjf6sle93kf3b[18];
extern const uint8_t gm_sjfcbh429vmot[9];
extern const uint8_t gm_sjfpr08jc3ep1[23];
extern const uint8_t gm_sjfrmur8rvp24[34];
extern const uint8_t gm_sjj9tpks5ph4n[9];
extern const uint8_t gm_sjjeprblom9gj[22];
extern const uint8_t gm_sjjig60ja37ka[3];
extern const uint8_t gm_sjl4446pn0dup[3];
extern const uint8_t gm_sjl5suq6gkeii[7];
extern const uint8_t gm_sjm2j40p6489d[9];
extern const uint8_t gm_sjmqausipumva[26];
extern const uint8_t gm_sk0g3po7mv29v[12];
extern const uint8_t gm_sk1d0v1onojc1[8];
extern const uint8_t gm_sk1gl0oknml68[18];
extern const uint8_t gm_sk1r7pi2u5lgg[7];
extern const uint8_t gm_sk4cv563hhed7[2];
extern const uint8_t gm_sk4ngmln4b1g3[21];
extern const uint8_t gm_sk4o1ubsubhl4[56];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk8csn7us23m3[9];
extern const uint8_t gm_sk8it0s509dbd[38];
extern const uint8_t gm_sk9dt92p27k0o[53];
extern const uint8_t gm_skbsro97j503c[7];
extern const uint8_t gm_skdpq4t6o94o2[25];
extern const uint8_t gm_ske208t9o48ss[74];
extern const uint8_t gm_ske39klqfe71k[82];
extern const uint8_t gm_ske6qr3raj7r9[24];
extern const uint8_t gm_skf0mm42l0tsk[17];
extern const uint8_t gm_skitebsmtce1i[34];
extern const uint8_t gm_skkag3ue0m9in[24];
extern const uint8_t gm_skki6c17jgbtj[30];
extern const uint8_t gm_skmq6kit541c7[6];
extern const uint8_t gm_sknmobmi72noh[8];
extern const uint8_t gm_sko695loms78h[8];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_skou19srual26[10];
extern const uint8_t gm_skqas99ada0fa[26];
extern const uint8_t gm_sks4g7rc6a1af[16];
extern const uint8_t gm_sl0kpeuro9al4[23];
extern const uint8_t gm_sl2gfi3ik4b1u[11];
extern const uint8_t gm_sl325guoc37g3[23];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl6fvbluu7spr[26];
extern const uint8_t gm_sl6qoco6ng65l[71];
extern const uint8_t gm_sl7o6c7t5bm7m[13];
extern const uint8_t gm_sl7pe4skltkbu[9];
extern const uint8_t gm_sl8duchojv887[24];
extern const uint8_t gm_sla6dgu7p35mv[31];
extern const uint8_t gm_slb3ondne09t1[28];
extern const uint8_t gm_slc3rjglch387[50];
extern const uint8_t gm_sldd44oagbb0a[10];
extern const uint8_t gm_sldehiepn7rta[6];
extern const uint8_t gm_slesu34uaqc84[37];
extern const uint8_t gm_slfk6iuc3d2pa[14];
extern const uint8_t gm_slfnv05vuf0b8[22];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slh1s5ob3tkc3[68];
extern const uint8_t gm_slh8704bfprt7[7];
extern const uint8_t gm_slhn8pdajq30h[65];
extern const uint8_t gm_sljor9gn53lam[13];
extern const uint8_t gm_slk5snj328gko[45];
extern const uint8_t gm_slm25hfg2udo4[8];
extern const uint8_t gm_slmeqnp27emg7[9];
extern const uint8_t gm_slndbheqo8rt3[16];
extern const uint8_t gm_slni8vfv3lequ[22];
extern const uint8_t gm_slnqcu8l15gll[12];
extern const uint8_t gm_sloe55935mobb[8];
extern const uint8_t gm_slpl0dlmfo4jt[6];
extern const uint8_t gm_slqq08j0fro21[31];
extern const uint8_t gm_slrfv83pestqp[31];
extern const uint8_t gm_sltjg0sbhbo73[13];
extern const uint8_t gm_sluddd1oa2j8v[54];
extern const uint8_t gm_sm12od3qhf29o[23];
extern const uint8_t gm_sm2svh9erg1jf[8];
extern const uint8_t gm_sm3dios51ece1[10];
extern const uint8_t gm_sm3pe8sptk65k[24];
extern const uint8_t gm_sm7ivhk4rlbu3[29];
extern const uint8_t gm_sm7oa350rtqnm[12];
extern const uint8_t gm_sm8lk58tvpvg6[25];
extern const uint8_t gm_sm8obe455p2d9[3];
extern const uint8_t gm_sm9e81djuncnu[4];
extern const uint8_t gm_smap40unho18s[19];
extern const uint8_t gm_smbbaf3n1gml2[8];
extern const uint8_t gm_smbkn5defd9ht[48];
extern const uint8_t gm_smdet9tftopqs[14];
extern const uint8_t gm_smfcg1br7cqb0[5];
extern const uint8_t gm_smht77h52se0q[45];
extern const uint8_t gm_smhvmmegaur89[7];
extern const uint8_t gm_smkijcjdhajsg[5];
extern const uint8_t gm_smo8ffg4jq2d6[45];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smorejbk97kqm[65];
extern const uint8_t gm_smovt8m5cpa13[7];
extern const uint8_t gm_smq782v21t8v5[9];
extern const uint8_t gm_smrmke0a8tkf0[120];
extern const uint8_t gm_smsr74eoevopl[72];
extern const uint8_t gm_smtsfm57mr30u[24];
extern const uint8_t gm_smuec3qfsdh82[10];
extern const uint8_t gm_sn1seggk13bop[4];
extern const uint8_t gm_sn6a9hn5o9dif[45];
extern const uint8_t gm_snatliogg065v[6];
extern const uint8_t gm_snbce61m5odio[53];
extern const uint8_t gm_snbque26o7lbi[7];
extern const uint8_t gm_snd30h4tliigb[12];
extern const uint8_t gm_sni6hcs91b3qh[13];
extern const uint8_t gm_snikqaq1mfe0u[29];
extern const uint8_t gm_snil57vrv77lr[12];
extern const uint8_t gm_sniofsn8cqk74[10];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snnagva49avpd[8];
extern const uint8_t gm_sno4prhi3j67n[52];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snupav63sairp[12];
extern const uint8_t gm_snvisme5hp379[7];
extern const uint8_t gm_snvn3bog96650[22];
extern const uint8_t gm_snvncjka7ph6m[7];
extern const uint8_t gm_so0m8vf92uemo[66];
extern const uint8_t gm_so2hmicihnte8[25];
extern const uint8_t gm_so3hnoui8sg80[12];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so5q4maooc958[35];
extern const uint8_t gm_so7oqi7vob9ku[17];
extern const uint8_t gm_so9058pu6kgi6[43];
extern const uint8_t gm_so97uarpe8rtg[9];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_soagla4mogslf[8];
extern const uint8_t gm_sobcm12sogdng[5];
extern const uint8_t gm_sockrjemj2if8[61];
extern const uint8_t gm_sod98slk3vnra[20];
extern const uint8_t gm_soduqpin16t7d[6];
extern const uint8_t gm_sof8fp7utfghv[85];
extern const uint8_t gm_sofgn7ilt7vsg[17];
extern const uint8_t gm_sogkbe8nre26a[17];
extern const uint8_t gm_sohcj0rggg07e[51];
extern const uint8_t gm_soih9c32vea8r[6];
extern const uint8_t gm_soj5b6opbh60v[10];
extern const uint8_t gm_sojrsac6g2l0o[3];
extern const uint8_t gm_sokol7c4qt12p[6];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_son0j0k0t10ro[8];
extern const uint8_t gm_sonht3t87vai7[9];
extern const uint8_t gm_soofuqhnovv5o[5];
extern const uint8_t gm_sopjc7gjg0pgu[32];
extern const uint8_t gm_soq0ecbboa994[21];
extern const uint8_t gm_soq23gh29j9aj[62];
extern const uint8_t gm_soqhm2vmt2g9o[21];
extern const uint8_t gm_soqr0md31pcm7[38];
extern const uint8_t gm_sos7rilr21per[7];
extern const uint8_t gm_sosa5l0k6d34c[15];
extern const uint8_t gm_sosrg8fhr95t2[38];
extern const uint8_t gm_souosds7adra9[36];
extern const uint8_t gm_sp0bci8i8o3nt[3];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp1cp5r33mer0[14];
extern const uint8_t gm_sp20qfi70dn0k[33];
extern const uint8_t gm_sp31upgdgohve[61];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp55ov14fpupk[28];
extern const uint8_t gm_sp5mk8jqu8dn0[70];
extern const uint8_t gm_sp6oikjubf9mg[7];
extern const uint8_t gm_sp6s13hdc6c0b[4];
extern const uint8_t gm_sp7351fukevmv[29];
extern const uint8_t gm_sp7me12frc01v[22];
extern const uint8_t gm_sp89n0q56psee[36];
extern const uint8_t gm_spa1rds0jje3m[66];
extern const uint8_t gm_spbhhmdbp335u[4];
extern const uint8_t gm_spcl9lgniu1he[18];
extern const uint8_t gm_spdm0kqdda6co[25];
extern const uint8_t gm_spfleivdeduud[4];
extern const uint8_t gm_spg4d1df6jnji[7];
extern const uint8_t gm_spgd6qbgum6c8[25];
extern const uint8_t gm_spgf846a0vg5g[21];
extern const uint8_t gm_spgsforhruitc[30];
extern const uint8_t gm_spi8n2atkg603[17];
extern const uint8_t gm_spica4gaklfma[27];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_splq0kkmd3hj2[31];
extern const uint8_t gm_spm2jl95nufmm[51];
extern const uint8_t gm_spm7tm8a050b3[7];
extern const uint8_t gm_spmlh93537vbl[26];
extern const uint8_t gm_spmv5l6cklh5d[18];
extern const uint8_t gm_spnad0ot4gagr[10];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spot2fttpejmn[17];
extern const uint8_t gm_spr274eleu2lj[4];
extern const uint8_t gm_spr959sr1jhja[5];
extern const uint8_t gm_spskhsf5tnedj[10];
extern const uint8_t gm_spspe7tb8bsr3[8];
extern const uint8_t gm_sptdha4k0lqe6[55];
extern const uint8_t gm_sq1mn6f7h111r[3];
extern const uint8_t gm_sq2lnuj9fmtak[18];
extern const uint8_t gm_sq32stff79ol1[22];
extern const uint8_t gm_sq6v0u0m2nfv8[23];
extern const uint8_t gm_sq76oorqdc8ip[20];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq800qhfmpfk7[39];
extern const uint8_t gm_sq9i3vfk7nqs8[10];
extern const uint8_t gm_sq9ir3ha51jdh[24];
extern const uint8_t gm_sqa0b48i8mvk7[6];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqebj59le8thb[9];
extern const uint8_t gm_sqf5m57l1ua5d[27];
extern const uint8_t gm_sqff0ip0bl7lp[15];
extern const uint8_t gm_sqfsba89a30n8[26];
extern const uint8_t gm_sqgpum1ivl6m3[30];
extern const uint8_t gm_sqjlosotosjfp[18];
extern const uint8_t gm_sqjomq37io03j[151];
extern const uint8_t gm_sql1qe620spbq[23];
extern const uint8_t gm_sqlpqagi4dpk1[38];
extern const uint8_t gm_sqmifqg6egoj0[41];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqpev88g6capg[9];
extern const uint8_t gm_sqtabum90d47u[10];
extern const uint8_t gm_sqtdrs7a8a9fj[5];
extern const uint8_t gm_squ601q9vv2so[33];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sqvn1en6c2n9e[32];
extern const uint8_t gm_sr0eglvffdcak[8];
extern const uint8_t gm_sr0sh5asl4po7[22];
extern const uint8_t gm_sr1l176jjo6jp[5];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr3arqfjtko1m[16];
extern const uint8_t gm_sr3lr7c9psgf2[12];
extern const uint8_t gm_sr4magk9naq4q[23];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr5cp3nm5h6c0[10];
extern const uint8_t gm_sr5dv5eplgm5r[13];
extern const uint8_t gm_sr5mr0r3jci3n[12];
extern const uint8_t gm_sr7ga013iei9a[4];
extern const uint8_t gm_sr7v35jj0uv3i[38];
extern const uint8_t gm_sr9i7j9bpmaec[11];
extern const uint8_t gm_srb0ps8mir4li[9];
extern const uint8_t gm_src5778gpfoh9[9];
extern const char gm_src6k7baekl09de[];
extern const char gm_srcb5hu9mujsjvv[];
extern const char gm_srcd5arorrf8jkg[];
extern const char gm_srcejinh96g1530[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcg82mujgottmf[];
extern const char gm_srcgr7vbgb5cqmg[];
extern const char gm_srclfnv05vuf0b8[];
extern const char gm_srclv3pj5es0f8o[];
extern const char gm_srcm0juv8ecdls4[];
extern const char gm_srcn3jjc71a2bv3[];
extern const char gm_srcoimgd0jo62fr[];
extern const char gm_srcqr4ch56kv6bv[];
extern const char gm_srcr6p6tgqvi6bu[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcsloagb2nrd8g[];
extern const char gm_srcuvj7t66sp6i8[];
extern const char gm_srcve55csuni8r2[];
extern const uint8_t gm_srd2ukct5o1qh[6];
extern const uint8_t gm_srfobl8913gvl[3];
extern const uint8_t gm_srh29phg8b30r[4];
extern const uint8_t gm_srjh1vh9n4las[87];
extern const uint8_t gm_srm32inqe4h6s[10];
extern const uint8_t gm_srn86a84qh2td[55];
extern const uint8_t gm_srne5d503fcjg[5];
extern const uint8_t gm_srof610t1er1p[26];
extern const uint8_t gm_sropo1941pvlt[16];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_srs84t3n56p1c[8];
extern const uint8_t gm_sru5s20jprgc9[12];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srundlmqvm06p[60];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_ss0g40l133d39[13];
extern const uint8_t gm_ss17pl6c176vq[21];
extern const uint8_t gm_ss3tu1f38tkcj[6];
extern const uint8_t gm_ss8448efddk3m[32];
extern const uint8_t gm_ss8vfi8kj31rc[6];
extern const uint8_t gm_ss9vejkjk46sd[55];
extern const uint8_t gm_ssbg0bg772d67[5];
extern const uint8_t gm_ssf1r8m922l8a[16];
extern const uint8_t gm_ssg5cub3gqpc7[13];
extern const uint8_t gm_sshcu4jcjqdor[20];
extern const uint8_t gm_ssi40jo2ghpq5[24];
extern const uint8_t gm_ssiki4r0169jb[33];
extern const uint8_t gm_ssjbg3vbpsevf[26];
extern const uint8_t gm_ssjosr2mioid4[12];
extern const uint8_t gm_ssjpne8pvea7e[23];
extern const uint8_t gm_ssnbfdfepobre[6];
extern const uint8_t gm_ssnsddtjt3gpa[35];
extern const uint8_t gm_sso3tuh819o23[9];
extern const uint8_t gm_ssq1no648r8mj[63];
extern const uint8_t gm_ssr91slt3ah1c[11];
extern const uint8_t gm_ssuuud2f0uns5[9];
extern const uint8_t gm_ssv4b4nk9mo97[70];
extern const uint8_t gm_ssv5povjldd7c[3];
extern const uint8_t gm_ssvbolqr7ffp2[40];
extern const uint8_t gm_st0caaee167rh[24];
extern const uint8_t gm_st0gojv6qbcuo[32];
extern const uint8_t gm_st141qqeoblhf[42];
extern const uint8_t gm_st2dnokm1h0jd[5];
extern const uint8_t gm_st2tqp657i86j[8];
extern const uint8_t gm_st4c97p4hek1p[27];
extern const uint8_t gm_st863l6q1ue0t[22];
extern const uint8_t gm_st88sqv2u9dqh[8];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_st984in2akmmc[43];
extern const uint8_t gm_st9bd6l6qk9pk[33];
extern const uint8_t gm_st9g0aublffth[18];
extern const uint8_t gm_sta9bvnin7dlr[36];
extern const uint8_t gm_stadskj9k22h7[30];
extern const uint8_t gm_stbuagagnsakl[37];
extern const uint8_t gm_std7upetcqgjg[41];
extern const uint8_t gm_stdehenbgfc4h[13];
extern const uint8_t gm_stdn30j733cgu[9];
extern const uint8_t gm_stehckgkel3je[59];
extern const uint8_t gm_stfg6elt037dh[6];
extern const uint8_t gm_sthdvlm5ppio1[73];
extern const uint8_t gm_stivl0smu8eq0[9];
extern const uint8_t gm_stklgu6kchs7r[49];
extern const uint8_t gm_stl47boisb31o[11];
extern const uint8_t gm_stm8v8ngvll3q[16];
extern const uint8_t gm_stnlf4pvbut1c[3];
extern const uint8_t gm_stntm4cqqrhf7[7];
extern const uint8_t gm_stomoc12qhmk1[14];
extern const uint8_t gm_stpkldc5dmf71[33];
extern const uint8_t gm_str717877u0ac[70];
extern const uint8_t gm_strgd2gv69pbj[18];
extern const uint8_t gm_su2nh9k6p349e[7];
extern const uint8_t gm_su2u36h2h63ig[12];
extern const uint8_t gm_su42nkrseeged[18];
extern const uint8_t gm_su4aje74nkg3o[51];
extern const uint8_t gm_su4j8ek23cevi[51];
extern const uint8_t gm_su6il7ugmnq2g[48];
extern const uint8_t gm_su6oav9vpqcnu[17];
extern const uint8_t gm_sub8b9nf0ms2i[104];
extern const uint8_t gm_sub9rknupld7d[52];
extern const uint8_t gm_suchjkpnapepi[5];
extern const uint8_t gm_sucsarpa3psmp[55];
extern const uint8_t gm_sud6d85d454o1[42];
extern const uint8_t gm_sue9kqmk98bh9[34];
extern const uint8_t gm_sueo2nge7h013[14];
extern const uint8_t gm_suhjpsuq2s02n[8];
extern const uint8_t gm_sujfl2e5uresm[16];
extern const uint8_t gm_sukutl224cgkm[8];
extern const uint8_t gm_sum9vj65rg4jb[4];
extern const uint8_t gm_sumto7rdk1m48[8];
extern const uint8_t gm_suoh6347gsbtl[35];
extern const uint8_t gm_sup9af88eqfm1[25];
extern const uint8_t gm_suro6ues1f2m7[47];
extern const uint8_t gm_suv2tallru6a1[2];
extern const uint8_t gm_suvdbfrf7ic6c[10];
extern const uint8_t gm_sv0pi8lprf2k8[55];
extern const uint8_t gm_sv19dj08f7d6b[45];
extern const uint8_t gm_sv37f1q5tdoos[19];
extern const uint8_t gm_sv6h8nbmp8kl9[10];
extern const uint8_t gm_sv732pptj1lih[10];
extern const uint8_t gm_sv8kut1k0k2r1[18];
extern const uint8_t gm_svae827kgd09h[54];
extern const uint8_t gm_svbe9btc37i4e[13];
extern const uint8_t gm_sveguffvp7vd6[15];
extern const uint8_t gm_svgcbjjsthgn8[10];
extern const uint8_t gm_svgqk0opgf2oj[60];
extern const uint8_t gm_svgsom6hbqtcn[40];
extern const uint8_t gm_svhh21g5q0quu[25];
extern const uint8_t gm_svibd635thud3[12];
extern const uint8_t gm_svksed7nkdegg[25];
extern const uint8_t gm_svlu840bnmh08[10];
extern const uint8_t gm_svm0rfaqk3b2q[4];
extern const uint8_t gm_svn0tfk5ehe5n[48];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svo0v47tsnb8b[14];
extern const uint8_t gm_svqbt6tnehohi[14];
extern const uint8_t gm_svqdrhms9i231[7];
extern const uint8_t gm_svsbh0404ivr6[6];
extern const uint8_t gm_svsm5u96riots[18];
extern const uint8_t gm_svsrf8f1ffs0s[7];
extern const uint8_t gm_svu1o794sairm[19];
extern const gm_tmpl_piece gm_tpl00b67aeoiuop_p[];
extern const gm_tmpl_piece gm_tpl02lckpq8ae01_p[];
extern const gm_spec *const gm_tpl09r2acmjpthi_s[];
extern const uint32_t gm_tpl0aluqdlmv333_i[];
extern const uint32_t gm_tpl0c6dqa77t4d7_i[];
extern const gm_tmpl gm_tpl0eln6evo1vf9;
extern const uint32_t gm_tpl0eln6evo1vf9_i[];
extern const gm_tmpl_piece gm_tpl0eln6evo1vf9_p[];
extern const gm_spec *const gm_tpl0eln6evo1vf9_s[];
extern const gm_spec *const gm_tpl0f11vet24cfp_s[];
extern const uint32_t gm_tpl0hj8n522c0jr_i[];
extern const gm_spec *const gm_tpl0hj8n522c0jr_s[];
extern const gm_spec *const gm_tpl0hnhi2vu03lm_s[];
extern const gm_tmpl gm_tpl0lbbjeb2vhti;
extern const uint32_t gm_tpl0lbbjeb2vhti_i[];
extern const gm_tmpl_piece gm_tpl0lbbjeb2vhti_p[];
extern const gm_spec *const gm_tpl0lbbjeb2vhti_s[];
extern const gm_tmpl_piece gm_tpl0ouup31b2m3a_p[];
extern const uint32_t gm_tpl0pva6pvhuq6i_i[];
extern const gm_tmpl_piece gm_tpl0scna75sco5f_p[];
extern const gm_tmpl gm_tpl0stjtt2gdn50;
extern const uint32_t gm_tpl0stjtt2gdn50_i[];
extern const gm_tmpl_piece gm_tpl0stjtt2gdn50_p[];
extern const gm_spec *const gm_tpl0stjtt2gdn50_s[];
extern const gm_tmpl gm_tpl0tr163o4bba1;
extern const uint32_t gm_tpl0tr163o4bba1_i[];
extern const gm_tmpl_piece gm_tpl0tr163o4bba1_p[];
extern const gm_spec *const gm_tpl0tr163o4bba1_s[];
extern const uint32_t gm_tpl0v2pofusugn6_i[];
extern const gm_spec *const gm_tpl128vde47jcsu_s[];
extern const uint32_t gm_tpl13c887f2o944_i[];
extern const gm_tmpl_piece gm_tpl16elqfq3d1nr_p[];
extern const gm_tmpl gm_tpl17v0tkf1pke1;
extern const uint32_t gm_tpl17v0tkf1pke1_i[];
extern const gm_tmpl_piece gm_tpl17v0tkf1pke1_p[];
extern const gm_spec *const gm_tpl17v0tkf1pke1_s[];
extern const uint32_t gm_tpl18roma1gvhpk_i[];
extern const gm_tmpl gm_tpl19m2mv1u5l7n;
extern const uint32_t gm_tpl19m2mv1u5l7n_i[];
extern const gm_tmpl_piece gm_tpl19m2mv1u5l7n_p[];
extern const gm_spec *const gm_tpl19m2mv1u5l7n_s[];
extern const gm_tmpl gm_tpl1b6i0i4ofgst;
extern const uint32_t gm_tpl1b6i0i4ofgst_i[];
extern const gm_tmpl_piece gm_tpl1b6i0i4ofgst_p[];
extern const gm_spec *const gm_tpl1b6i0i4ofgst_s[];
extern const gm_tmpl_piece gm_tpl1c419vqpem2n_p[];
extern const gm_spec *const gm_tpl1g7tc1f10noh_s[];
extern const gm_tmpl gm_tpl1iblbr9u646o;
extern const uint32_t gm_tpl1iblbr9u646o_i[];
extern const gm_tmpl_piece gm_tpl1iblbr9u646o_p[];
extern const gm_spec *const gm_tpl1iblbr9u646o_s[];
extern const uint32_t gm_tpl1ige45obm306_i[];
extern const gm_tmpl_piece gm_tpl1in0d1s2ofai_p[];
extern const uint32_t gm_tpl1jgkoe8u9299_i[];
extern const gm_tmpl gm_tpl1jgrbdjt2sm3;
extern const uint32_t gm_tpl1jgrbdjt2sm3_i[];
extern const gm_tmpl_piece gm_tpl1jgrbdjt2sm3_p[];
extern const gm_spec *const gm_tpl1jgrbdjt2sm3_s[];
extern const gm_spec *const gm_tpl1lj3ah7qeq42_s[];
extern const uint32_t gm_tpl1o2hk14gjjj0_i[];
extern const gm_spec *const gm_tpl1oodsdaf08oj_s[];
extern const gm_spec *const gm_tpl1rfj3tqlepqo_s[];
extern const uint32_t gm_tpl1sdu3l536hkg_i[];
extern const gm_tmpl gm_tpl1u3j3qlmtjj2;
extern const uint32_t gm_tpl1u3j3qlmtjj2_i[];
extern const gm_tmpl_piece gm_tpl1u3j3qlmtjj2_p[];
extern const gm_spec *const gm_tpl1u3j3qlmtjj2_s[];
extern const uint32_t gm_tpl1uf3f46uq3oj_i[];
extern const gm_tmpl_piece gm_tpl20lquokhrvrc_p[];
extern const gm_tmpl gm_tpl265m7jpg5oed;
extern const uint32_t gm_tpl265m7jpg5oed_i[];
extern const gm_tmpl_piece gm_tpl265m7jpg5oed_p[];
extern const gm_spec *const gm_tpl265m7jpg5oed_s[];
extern const gm_tmpl_piece gm_tpl2aofg9dsfuds_p[];
extern const gm_spec *const gm_tpl2btkd0vtln0o_s[];
extern const gm_tmpl gm_tpl2cg0ghfdkfbm;
extern const uint32_t gm_tpl2cg0ghfdkfbm_i[];
extern const gm_tmpl_piece gm_tpl2cg0ghfdkfbm_p[];
extern const gm_spec *const gm_tpl2cg0ghfdkfbm_s[];
extern const gm_spec *const gm_tpl2d7ij9b2sa2u_s[];
extern const uint32_t gm_tpl2gebin91ghlu_i[];
extern const gm_spec *const gm_tpl2kgmgv2ueqo4_s[];
extern const gm_tmpl gm_tpl2n21e2pibb33;
extern const uint32_t gm_tpl2n21e2pibb33_i[];
extern const gm_tmpl_piece gm_tpl2n21e2pibb33_p[];
extern const gm_spec *const gm_tpl2n21e2pibb33_s[];
extern const gm_tmpl_piece gm_tpl2od99j0nh2ah_p[];
extern const gm_spec *const gm_tpl2utldc2k4g4b_s[];
extern const uint32_t gm_tpl313mu5t4735i_i[];
extern const gm_tmpl_piece gm_tpl313mu5t4735i_p[];
extern const gm_tmpl gm_tpl328oas8hh4jg;
extern const uint32_t gm_tpl328oas8hh4jg_i[];
extern const gm_tmpl_piece gm_tpl328oas8hh4jg_p[];
extern const gm_spec *const gm_tpl328oas8hh4jg_s[];
extern const gm_tmpl_piece gm_tpl32o7ct8vibbi_p[];
extern const gm_spec *const gm_tpl33em4maossan_s[];
extern const gm_spec *const gm_tpl37uc86rluksa_s[];
extern const gm_spec *const gm_tpl3b00264af9oi_s[];
extern const gm_tmpl gm_tpl3bdcsso3qmi0;
extern const uint32_t gm_tpl3bdcsso3qmi0_i[];
extern const gm_tmpl_piece gm_tpl3bdcsso3qmi0_p[];
extern const gm_spec *const gm_tpl3bdcsso3qmi0_s[];
extern const gm_tmpl_piece gm_tpl3lpe5kp3g9ir_p[];
extern const gm_tmpl_piece gm_tpl3m6tjsa4flq8_p[];
extern const gm_tmpl gm_tpl3mo5h6o03fol;
extern const uint32_t gm_tpl3mo5h6o03fol_i[];
extern const gm_tmpl_piece gm_tpl3mo5h6o03fol_p[];
extern const gm_spec *const gm_tpl3mo5h6o03fol_s[];
extern const uint32_t gm_tpl3n4tjpl0d8tk_i[];
extern const uint32_t gm_tpl3pvc6fn0aqps_i[];
extern const gm_tmpl_piece gm_tpl3q3m44l3pqqn_p[];
extern const gm_spec *const gm_tpl3sg21sl0o56d_s[];
extern const uint32_t gm_tpl3skngiao4gkl_i[];
extern const uint32_t gm_tpl3sv6aqbksrr5_i[];
extern const gm_tmpl gm_tpl3t5edr01qp5c;
extern const uint32_t gm_tpl3t5edr01qp5c_i[];
extern const gm_tmpl_piece gm_tpl3t5edr01qp5c_p[];
extern const gm_spec *const gm_tpl3t5edr01qp5c_s[];
extern const gm_tmpl_piece gm_tpl409di1gnsfit_p[];
extern const uint32_t gm_tpl40ginmgcje1r_i[];
extern const gm_tmpl_piece gm_tpl43ga74tkr85q_p[];
extern const gm_spec *const gm_tpl4476c5bksft1_s[];
extern const gm_tmpl_piece gm_tpl44b660pgg1c8_p[];
extern const gm_tmpl gm_tpl44lhnt293q4f;
extern const uint32_t gm_tpl44lhnt293q4f_i[];
extern const gm_tmpl_piece gm_tpl44lhnt293q4f_p[];
extern const gm_spec *const gm_tpl44lhnt293q4f_s[];
extern const gm_tmpl gm_tpl45q9srugpqts;
extern const uint32_t gm_tpl45q9srugpqts_i[];
extern const gm_tmpl_piece gm_tpl45q9srugpqts_p[];
extern const gm_spec *const gm_tpl45q9srugpqts_s[];
extern const gm_spec *const gm_tpl460itqvve0p4_s[];
extern const gm_tmpl_piece gm_tpl4dkmnviaa508_p[];
extern const gm_tmpl gm_tpl4dq73nmettt5;
extern const uint32_t gm_tpl4dq73nmettt5_i[];
extern const gm_tmpl_piece gm_tpl4dq73nmettt5_p[];
extern const gm_spec *const gm_tpl4dq73nmettt5_s[];
extern const gm_tmpl gm_tpl4e4n6ul1t53g;
extern const uint32_t gm_tpl4e4n6ul1t53g_i[];
extern const gm_tmpl_piece gm_tpl4e4n6ul1t53g_p[];
extern const gm_spec *const gm_tpl4e4n6ul1t53g_s[];
extern const uint32_t gm_tpl4esqdh06rpvt_i[];
extern const gm_tmpl gm_tpl4gs3p00joms4;
extern const uint32_t gm_tpl4gs3p00joms4_i[];
extern const gm_tmpl_piece gm_tpl4gs3p00joms4_p[];
extern const gm_spec *const gm_tpl4gs3p00joms4_s[];
extern const gm_tmpl_piece gm_tpl4n3cnfr6vo96_p[];
extern const gm_tmpl_piece gm_tpl4phv0vr9as7f_p[];
extern const gm_tmpl gm_tpl4r3nb3bvll23;
extern const uint32_t gm_tpl4r3nb3bvll23_i[];
extern const gm_tmpl_piece gm_tpl4r3nb3bvll23_p[];
extern const gm_spec *const gm_tpl4r3nb3bvll23_s[];
extern const uint32_t gm_tpl4s7g8d4v4djl_i[];
extern const gm_spec *const gm_tpl4s7g8d4v4djl_s[];
extern const gm_tmpl_piece gm_tpl4sdckuvlf4dl_p[];
extern const gm_tmpl_piece gm_tpl51qtie2a1sci_p[];
extern const uint32_t gm_tpl51u3ki3ilqou_i[];
extern const gm_spec *const gm_tpl52abrhccsn8n_s[];
extern const uint32_t gm_tpl52cv2e94esne_i[];
extern const uint32_t gm_tpl55mhnmub0ffl_i[];
extern const uint32_t gm_tpl5677p7i476ao_i[];
extern const uint32_t gm_tpl56vmcuv96cg9_i[];
extern const gm_spec *const gm_tpl57akedje4fqc_s[];
extern const gm_tmpl_piece gm_tpl5bktimg3r1ni_p[];
extern const gm_tmpl gm_tpl5cnv021ebod7;
extern const uint32_t gm_tpl5cnv021ebod7_i[];
extern const gm_tmpl_piece gm_tpl5cnv021ebod7_p[];
extern const gm_spec *const gm_tpl5cnv021ebod7_s[];
extern const uint32_t gm_tpl5fhcgp5i42cd_i[];
extern const uint32_t gm_tpl5gsbuafad9iq_i[];
extern const uint32_t gm_tpl5gt902348obb_i[];
extern const gm_spec *const gm_tpl5i8vi7ph4hfi_s[];
extern const gm_spec *const gm_tpl5ldtdub2029b_s[];
extern const gm_tmpl gm_tpl5lj49m6u83tb;
extern const uint32_t gm_tpl5lj49m6u83tb_i[];
extern const gm_tmpl_piece gm_tpl5lj49m6u83tb_p[];
extern const gm_spec *const gm_tpl5lj49m6u83tb_s[];
extern const gm_tmpl_piece gm_tpl5m2t8us2v800_p[];
extern const uint32_t gm_tpl5n5ddjmjlhjb_i[];
extern const gm_spec *const gm_tpl5ncc9ksm4v9s_s[];
extern const gm_spec *const gm_tpl5pb2b05oa5sq_s[];
extern const gm_tmpl_piece gm_tpl5q9oi9aqgs43_p[];
extern const gm_spec *const gm_tpl5rd4283boomi_s[];
extern const uint32_t gm_tpl5uko75p49g56_i[];
extern const gm_tmpl_piece gm_tpl5utcgga3g5km_p[];
extern const gm_spec *const gm_tpl5vfcnh2qs08h_s[];
extern const gm_tmpl_piece gm_tpl60i3afd6fgrq_p[];
extern const uint32_t gm_tpl6104ee3qfshr_i[];
extern const gm_tmpl gm_tpl61n2hscg0et2;
extern const uint32_t gm_tpl61n2hscg0et2_i[];
extern const gm_tmpl_piece gm_tpl61n2hscg0et2_p[];
extern const gm_spec *const gm_tpl61n2hscg0et2_s[];
extern const gm_tmpl gm_tpl64ltc7suc5qg;
extern const uint32_t gm_tpl64ltc7suc5qg_i[];
extern const gm_tmpl_piece gm_tpl64ltc7suc5qg_p[];
extern const gm_spec *const gm_tpl64ltc7suc5qg_s[];
extern const gm_tmpl gm_tpl65jqebqot15g;
extern const uint32_t gm_tpl65jqebqot15g_i[];
extern const gm_tmpl_piece gm_tpl65jqebqot15g_p[];
extern const gm_spec *const gm_tpl65jqebqot15g_s[];
extern const uint32_t gm_tpl65tpfh2uj3bg_i[];
extern const gm_tmpl gm_tpl679meuua0qeo;
extern const uint32_t gm_tpl679meuua0qeo_i[];
extern const gm_tmpl_piece gm_tpl679meuua0qeo_p[];
extern const gm_spec *const gm_tpl679meuua0qeo_s[];
extern const gm_tmpl_piece gm_tpl68oh02lfq7s5_p[];
extern const uint32_t gm_tpl68ptcev1olm6_i[];
extern const uint32_t gm_tpl6aun18n95934_i[];
extern const gm_tmpl_piece gm_tpl6bbk9j7tkvf7_p[];
extern const gm_tmpl_piece gm_tpl6cs6ch4uvrua_p[];
extern const gm_tmpl gm_tpl6e64glr8mpiv;
extern const uint32_t gm_tpl6e64glr8mpiv_i[];
extern const gm_tmpl_piece gm_tpl6e64glr8mpiv_p[];
extern const gm_spec *const gm_tpl6e64glr8mpiv_s[];
extern const gm_tmpl gm_tpl6f612gert49l;
extern const uint32_t gm_tpl6f612gert49l_i[];
extern const gm_tmpl_piece gm_tpl6f612gert49l_p[];
extern const gm_spec *const gm_tpl6f612gert49l_s[];
extern const uint32_t gm_tpl6fas3mugop2g_i[];
extern const gm_spec *const gm_tpl6fas3mugop2g_s[];
extern const uint32_t gm_tpl6hqg4qptvadc_i[];
extern const gm_tmpl_piece gm_tpl6hqg4qptvadc_p[];
extern const gm_tmpl gm_tpl6ih523lg42o0;
extern const uint32_t gm_tpl6ih523lg42o0_i[];
extern const gm_tmpl_piece gm_tpl6ih523lg42o0_p[];
extern const gm_spec *const gm_tpl6ih523lg42o0_s[];
extern const gm_tmpl_piece gm_tpl6ilgcn878l74_p[];
extern const gm_tmpl_piece gm_tpl6itong91gv3f_p[];
extern const uint32_t gm_tpl6m8ee83kb2vt_i[];
extern const gm_spec *const gm_tpl6ou7bec1fkae_s[];
extern const uint32_t gm_tpl6pt2e51nqbtc_i[];
extern const gm_spec *const gm_tpl6puhq0j0f4ro_s[];
extern const gm_tmpl_piece gm_tpl6sma3t7grktc_p[];
extern const gm_spec *const gm_tpl6tnfk0d9dl8e_s[];
extern const gm_tmpl gm_tpl6vfpiq020ehi;
extern const uint32_t gm_tpl6vfpiq020ehi_i[];
extern const gm_tmpl_piece gm_tpl6vfpiq020ehi_p[];
extern const gm_spec *const gm_tpl6vfpiq020ehi_s[];
extern const gm_spec *const gm_tpl7077ik6tacjs_s[];
extern const gm_tmpl gm_tpl729pobd112ab;
extern const uint32_t gm_tpl729pobd112ab_i[];
extern const gm_tmpl_piece gm_tpl729pobd112ab_p[];
extern const gm_spec *const gm_tpl729pobd112ab_s[];
extern const uint32_t gm_tpl74dmth5ruhtv_i[];
extern const gm_tmpl gm_tpl75d11no80fsi;
extern const uint32_t gm_tpl75d11no80fsi_i[];
extern const gm_tmpl_piece gm_tpl75d11no80fsi_p[];
extern const gm_spec *const gm_tpl75d11no80fsi_s[];
extern const gm_tmpl_piece gm_tpl77gpruiccsl2_p[];
extern const gm_tmpl_piece gm_tpl77hog51tnj6o_p[];
extern const gm_tmpl gm_tpl79dl5q8ggblg;
extern const uint32_t gm_tpl79dl5q8ggblg_i[];
extern const gm_tmpl_piece gm_tpl79dl5q8ggblg_p[];
extern const gm_spec *const gm_tpl79dl5q8ggblg_s[];
extern const uint32_t gm_tpl79nismitt9uh_i[];
extern const gm_tmpl_piece gm_tpl7cdu91hhs7rd_p[];
extern const uint32_t gm_tpl7eehu7c1eqka_i[];
extern const gm_tmpl gm_tpl7eeir95ujdvn;
extern const uint32_t gm_tpl7eeir95ujdvn_i[];
extern const gm_tmpl_piece gm_tpl7eeir95ujdvn_p[];
extern const gm_spec *const gm_tpl7eeir95ujdvn_s[];
extern const gm_spec *const gm_tpl7kp6007qjdtb_s[];
extern const uint32_t gm_tpl7m8md9j81p2p_i[];
extern const gm_tmpl_piece gm_tpl7pm1mtuteh6j_p[];
extern const gm_spec *const gm_tpl7q3877j711qc_s[];
extern const uint32_t gm_tpl7umtk166uvmr_i[];
extern const uint32_t gm_tpl80jqm34ojjrn_i[];
extern const gm_spec *const gm_tpl80jqm34ojjrn_s[];
extern const gm_tmpl gm_tpl82jcbmk7trf0;
extern const uint32_t gm_tpl82jcbmk7trf0_i[];
extern const gm_tmpl_piece gm_tpl82jcbmk7trf0_p[];
extern const gm_spec *const gm_tpl82jcbmk7trf0_s[];
extern const gm_spec *const gm_tpl83cs07slead4_s[];
extern const gm_tmpl gm_tpl84h7350ko1q9;
extern const uint32_t gm_tpl84h7350ko1q9_i[];
extern const gm_tmpl_piece gm_tpl84h7350ko1q9_p[];
extern const gm_spec *const gm_tpl84h7350ko1q9_s[];
extern const gm_tmpl_piece gm_tpl84s3o9ou695u_p[];
extern const gm_tmpl_piece gm_tpl8ae67mo1s6nt_p[];
extern const gm_spec *const gm_tpl8bar0du85qu4_s[];
extern const gm_tmpl_piece gm_tpl8c0nr5c8mas7_p[];
extern const uint32_t gm_tpl8f1efhudc5d4_i[];
extern const gm_spec *const gm_tpl8f1efhudc5d4_s[];
extern const gm_spec *const gm_tpl8in37qe3omcj_s[];
extern const gm_tmpl gm_tpl8iuhrj726dhf;
extern const uint32_t gm_tpl8iuhrj726dhf_i[];
extern const gm_tmpl_piece gm_tpl8iuhrj726dhf_p[];
extern const gm_spec *const gm_tpl8iuhrj726dhf_s[];
extern const gm_tmpl_piece gm_tpl8mdj3nc4lpjv_p[];
extern const gm_tmpl_piece gm_tpl8nvimfep33sn_p[];
extern const gm_spec *const gm_tpl8nvimfep33sn_s[];
extern const gm_spec *const gm_tpl8s6ujt4ukpnr_s[];
extern const gm_tmpl gm_tpl9225uv77leci;
extern const uint32_t gm_tpl9225uv77leci_i[];
extern const gm_tmpl_piece gm_tpl9225uv77leci_p[];
extern const gm_spec *const gm_tpl9225uv77leci_s[];
extern const uint32_t gm_tpl941gb7vu8kgv_i[];
extern const gm_tmpl gm_tpl98etevndg0cj;
extern const uint32_t gm_tpl98etevndg0cj_i[];
extern const gm_tmpl_piece gm_tpl98etevndg0cj_p[];
extern const gm_spec *const gm_tpl98etevndg0cj_s[];
extern const uint32_t gm_tpl9crsc58mdf1n_i[];
extern const gm_spec *const gm_tpl9crsc58mdf1n_s[];
extern const gm_tmpl gm_tpl9d5e93nnc8t1;
extern const uint32_t gm_tpl9d5e93nnc8t1_i[];
extern const gm_tmpl_piece gm_tpl9d5e93nnc8t1_p[];
extern const gm_spec *const gm_tpl9d5e93nnc8t1_s[];
extern const gm_tmpl gm_tpl9d622ubds6jn;
extern const uint32_t gm_tpl9d622ubds6jn_i[];
extern const gm_tmpl_piece gm_tpl9d622ubds6jn_p[];
extern const gm_spec *const gm_tpl9d622ubds6jn_s[];
extern const gm_spec *const gm_tpl9ft3vu1e30uh_s[];
extern const gm_tmpl gm_tpl9fvss98clvrp;
extern const uint32_t gm_tpl9fvss98clvrp_i[];
extern const gm_tmpl_piece gm_tpl9fvss98clvrp_p[];
extern const gm_spec *const gm_tpl9fvss98clvrp_s[];
extern const gm_spec *const gm_tpl9j6430b38k4f_s[];
extern const gm_spec *const gm_tpl9j9ok1j4nn18_s[];
extern const gm_tmpl_piece gm_tpl9qg0hlqqke7e_p[];
extern const uint32_t gm_tpl9red218f96cc_i[];
extern const gm_tmpl gm_tpl9rm8d4b25q2c;
extern const uint32_t gm_tpl9rm8d4b25q2c_i[];
extern const gm_tmpl_piece gm_tpl9rm8d4b25q2c_p[];
extern const gm_spec *const gm_tpl9rm8d4b25q2c_s[];
extern const gm_tmpl_piece gm_tpl9rp34se77v4o_p[];
extern const uint32_t gm_tpl9ufa4j1b7kal_i[];
extern const gm_tmpl gm_tpl9v7lb7n4a602;
extern const uint32_t gm_tpl9v7lb7n4a602_i[];
extern const gm_tmpl_piece gm_tpl9v7lb7n4a602_p[];
extern const gm_spec *const gm_tpl9v7lb7n4a602_s[];
extern const gm_tmpl_piece gm_tpla0ldfomuin4r_p[];
extern const gm_tmpl_piece gm_tpla15qb3qedeuc_p[];
extern const uint32_t gm_tpla4cngvjmhtfi_i[];
extern const uint32_t gm_tpla4jdv6pnguh4_i[];
extern const gm_spec *const gm_tpla4jdv6pnguh4_s[];
extern const gm_tmpl_piece gm_tpla67mmq1id2h3_p[];
extern const uint32_t gm_tpla6sajpp07b9l_i[];
extern const gm_spec *const gm_tpla6sajpp07b9l_s[];
extern const uint32_t gm_tpla843kfhqtvit_i[];
extern const gm_tmpl gm_tplacb81m1n6g9e;
extern const uint32_t gm_tplacb81m1n6g9e_i[];
extern const gm_tmpl_piece gm_tplacb81m1n6g9e_p[];
extern const gm_spec *const gm_tplacb81m1n6g9e_s[];
extern const gm_tmpl gm_tplae28pp9b49u1;
extern const uint32_t gm_tplae28pp9b49u1_i[];
extern const gm_tmpl_piece gm_tplae28pp9b49u1_p[];
extern const gm_spec *const gm_tplae28pp9b49u1_s[];
extern const gm_tmpl gm_tplaggdk85jgg2m;
extern const uint32_t gm_tplaggdk85jgg2m_i[];
extern const gm_tmpl_piece gm_tplaggdk85jgg2m_p[];
extern const gm_spec *const gm_tplaggdk85jgg2m_s[];
extern const uint32_t gm_tplak3m2u7csc51_i[];
extern const gm_tmpl gm_tplak7vr9q0b05e;
extern const uint32_t gm_tplak7vr9q0b05e_i[];
extern const gm_tmpl_piece gm_tplak7vr9q0b05e_p[];
extern const gm_spec *const gm_tplak7vr9q0b05e_s[];
extern const uint32_t gm_tplaka4u9f9dfvk_i[];
extern const gm_tmpl_piece gm_tplalu8vhij0mma_p[];
extern const gm_tmpl_piece gm_tplanqv6irfvtut_p[];
extern const uint32_t gm_tplao1juqpqjfv9_i[];
extern const gm_spec *const gm_tplao1juqpqjfv9_s[];
extern const gm_tmpl gm_tplaoelja80vfud;
extern const uint32_t gm_tplaoelja80vfud_i[];
extern const gm_tmpl_piece gm_tplaoelja80vfud_p[];
extern const gm_spec *const gm_tplaoelja80vfud_s[];
extern const gm_tmpl gm_tplaqje7ooa5hcl;
extern const uint32_t gm_tplaqje7ooa5hcl_i[];
extern const gm_tmpl_piece gm_tplaqje7ooa5hcl_p[];
extern const gm_spec *const gm_tplaqje7ooa5hcl_s[];
extern const gm_spec *const gm_tplar04pgor24ut_s[];
extern const gm_tmpl_piece gm_tplauovau02a1mp_p[];
extern const uint32_t gm_tplb2s3lfi50rhi_i[];
extern const gm_tmpl gm_tplb5ldvki5nntc;
extern const uint32_t gm_tplb5ldvki5nntc_i[];
extern const gm_tmpl_piece gm_tplb5ldvki5nntc_p[];
extern const gm_spec *const gm_tplb5ldvki5nntc_s[];
extern const gm_tmpl gm_tplb86t2p96msdt;
extern const uint32_t gm_tplb86t2p96msdt_i[];
extern const gm_tmpl_piece gm_tplb86t2p96msdt_p[];
extern const gm_spec *const gm_tplb86t2p96msdt_s[];
extern const gm_tmpl gm_tplb9surs05k5po;
extern const uint32_t gm_tplb9surs05k5po_i[];
extern const gm_tmpl_piece gm_tplb9surs05k5po_p[];
extern const gm_spec *const gm_tplb9surs05k5po_s[];
extern const gm_tmpl_piece gm_tplba0kefu5gu2c_p[];
extern const gm_spec *const gm_tplbaonrrpbr1uh_s[];
extern const uint32_t gm_tplbaqni0b3abqt_i[];
extern const gm_spec *const gm_tplbckmr0j4aknj_s[];
extern const uint32_t gm_tplbeuo81m3df3c_i[];
extern const gm_tmpl_piece gm_tplbfelm46ug3ld_p[];
extern const uint32_t gm_tplbk128im3qlnl_i[];
extern const gm_spec *const gm_tplbk128im3qlnl_s[];
extern const gm_spec *const gm_tplbo9m7g1k1pso_s[];
extern const gm_tmpl gm_tplbppmjhpd8ol0;
extern const uint32_t gm_tplbppmjhpd8ol0_i[];
extern const gm_tmpl_piece gm_tplbppmjhpd8ol0_p[];
extern const gm_spec *const gm_tplbppmjhpd8ol0_s[];
extern const gm_tmpl_piece gm_tplbulo51k20om4_p[];
extern const gm_tmpl_piece gm_tplc2ekf83ggtj3_p[];
extern const uint32_t gm_tplc2ir650ohv3d_i[];
extern const uint32_t gm_tplc602b53sq3fq_i[];
extern const gm_spec *const gm_tplc6hhdd7vcmvk_s[];
extern const gm_tmpl gm_tplc9nrcb798jhl;
extern const uint32_t gm_tplc9nrcb798jhl_i[];
extern const gm_tmpl_piece gm_tplc9nrcb798jhl_p[];
extern const gm_spec *const gm_tplc9nrcb798jhl_s[];
extern const uint32_t gm_tplc9tp23qd34hn_i[];
extern const gm_tmpl_piece gm_tplcaav01djo2md_p[];
extern const gm_tmpl gm_tplcb5rgmp3lpr2;
extern const uint32_t gm_tplcb5rgmp3lpr2_i[];
extern const gm_tmpl_piece gm_tplcb5rgmp3lpr2_p[];
extern const gm_spec *const gm_tplcb5rgmp3lpr2_s[];
extern const gm_spec *const gm_tplccs2j0kgin1q_s[];
extern const gm_tmpl gm_tplcd4gbvjrie6h;
extern const uint32_t gm_tplcd4gbvjrie6h_i[];
extern const gm_tmpl_piece gm_tplcd4gbvjrie6h_p[];
extern const gm_spec *const gm_tplcd4gbvjrie6h_s[];
extern const gm_tmpl gm_tplcds5gqa95rss;
extern const uint32_t gm_tplcds5gqa95rss_i[];
extern const gm_tmpl_piece gm_tplcds5gqa95rss_p[];
extern const gm_spec *const gm_tplcds5gqa95rss_s[];
extern const gm_tmpl_piece gm_tplceemmmm7iuq6_p[];
extern const uint32_t gm_tplcfgu8t9fq299_i[];
extern const gm_tmpl_piece gm_tplcktokqd7n6fo_p[];
extern const gm_spec *const gm_tplcl8es85s6qrs_s[];
extern const gm_spec *const gm_tplcne9d7171tqp_s[];
extern const gm_tmpl gm_tplcnvlhj00qs0h;
extern const uint32_t gm_tplcnvlhj00qs0h_i[];
extern const gm_tmpl_piece gm_tplcnvlhj00qs0h_p[];
extern const gm_spec *const gm_tplcnvlhj00qs0h_s[];
extern const gm_tmpl gm_tplcoet0p57pg4s;
extern const uint32_t gm_tplcoet0p57pg4s_i[];
extern const gm_tmpl_piece gm_tplcoet0p57pg4s_p[];
extern const gm_spec *const gm_tplcoet0p57pg4s_s[];
extern const gm_tmpl_piece gm_tplcouqld11oeil_p[];
extern const gm_tmpl_piece gm_tplcssa18c20t1h_p[];
extern const uint32_t gm_tplctspgtksm35f_i[];
extern const gm_spec *const gm_tplctspgtksm35f_s[];
extern const gm_spec *const gm_tplcudcaj1iluqd_s[];
extern const gm_tmpl gm_tpld3o5iqghffqq;
extern const uint32_t gm_tpld3o5iqghffqq_i[];
extern const gm_tmpl_piece gm_tpld3o5iqghffqq_p[];
extern const gm_spec *const gm_tpld3o5iqghffqq_s[];
extern const gm_tmpl gm_tpld611fjclu2tb;
extern const uint32_t gm_tpld611fjclu2tb_i[];
extern const gm_tmpl_piece gm_tpld611fjclu2tb_p[];
extern const gm_spec *const gm_tpld611fjclu2tb_s[];
extern const uint32_t gm_tpld6misug1qmlv_i[];
extern const gm_tmpl_piece gm_tpld7c5g4bvnev2_p[];
extern const gm_spec *const gm_tpldff5gvnhne6f_s[];
extern const gm_spec *const gm_tpldhlg8liga08k_s[];
extern const uint32_t gm_tpldnca4vvdfaim_i[];
extern const gm_tmpl_piece gm_tpldp3bk13rlc44_p[];
extern const gm_spec *const gm_tpldqconulnsb88_s[];
extern const uint32_t gm_tpldqr3c69jgnqi_i[];
extern const gm_tmpl_piece gm_tpldrcjvgmk3ig3_p[];
extern const gm_tmpl_piece gm_tpldsui47p71ms3_p[];
extern const gm_spec *const gm_tpldsui47p71ms3_s[];
extern const gm_spec *const gm_tpldueenbh2sgd4_s[];
extern const gm_spec *const gm_tpldvbj2judb6g5_s[];
extern const uint32_t gm_tpldvhfe50cnb69_i[];
extern const gm_tmpl_piece gm_tple0332mlih7si_p[];
extern const gm_tmpl_piece gm_tple41tg2t64d1i_p[];
extern const gm_tmpl gm_tple4r1aumd134l;
extern const uint32_t gm_tple4r1aumd134l_i[];
extern const gm_tmpl_piece gm_tple4r1aumd134l_p[];
extern const gm_spec *const gm_tple4r1aumd134l_s[];
extern const gm_spec *const gm_tple75bobdc6q0g_s[];
extern const uint32_t gm_tple7l1inipu3bb_i[];
extern const gm_spec *const gm_tple7l1inipu3bb_s[];
extern const uint32_t gm_tplemb9urr8jmq6_i[];
extern const gm_tmpl gm_tplenn999tbc1l8;
extern const uint32_t gm_tplenn999tbc1l8_i[];
extern const gm_tmpl_piece gm_tplenn999tbc1l8_p[];
extern const gm_spec *const gm_tplenn999tbc1l8_s[];
extern const gm_tmpl gm_tplenpf051q0m4n;
extern const uint32_t gm_tplenpf051q0m4n_i[];
extern const gm_tmpl_piece gm_tplenpf051q0m4n_p[];
extern const gm_spec *const gm_tplenpf051q0m4n_s[];
extern const uint32_t gm_tpleok4l3joh2vo_i[];
extern const uint32_t gm_tplep4rfqi7to9g_i[];
extern const gm_tmpl_piece gm_tplevafblg3gmq9_p[];
extern const gm_tmpl_piece gm_tplf1r4lr6ofdql_p[];
extern const gm_tmpl gm_tplf3en286s8fa5;
extern const uint32_t gm_tplf3en286s8fa5_i[];
extern const gm_tmpl_piece gm_tplf3en286s8fa5_p[];
extern const gm_spec *const gm_tplf3en286s8fa5_s[];
extern const gm_spec *const gm_tplf47ic67et8nk_s[];
extern const gm_spec *const gm_tplf48rihumtlpr_s[];
extern const gm_tmpl_piece gm_tplf96v1giopohr_p[];
extern const uint32_t gm_tplfcj32ttpsd6a_i[];
extern const uint32_t gm_tplfdsuiujvavc8_i[];
extern const gm_tmpl gm_tplfe53mjoakni4;
extern const uint32_t gm_tplfe53mjoakni4_i[];
extern const gm_tmpl_piece gm_tplfe53mjoakni4_p[];
extern const gm_spec *const gm_tplfe53mjoakni4_s[];
extern const gm_tmpl gm_tplff85tslj1ph5;
extern const uint32_t gm_tplff85tslj1ph5_i[];
extern const gm_tmpl_piece gm_tplff85tslj1ph5_p[];
extern const gm_spec *const gm_tplff85tslj1ph5_s[];
extern const uint32_t gm_tplfg7j0v7js1f7_i[];
extern const uint32_t gm_tplfgpjeqkl6ivg_i[];
extern const uint32_t gm_tplfjua3t6jsoe6_i[];
extern const gm_spec *const gm_tplfmqnc0q3nc41_s[];
extern const uint32_t gm_tplfnm34ailh6k9_i[];
extern const gm_tmpl gm_tplfqr816g9de0k;
extern const uint32_t gm_tplfqr816g9de0k_i[];
extern const gm_tmpl_piece gm_tplfqr816g9de0k_p[];
extern const gm_spec *const gm_tplfqr816g9de0k_s[];
extern const gm_tmpl gm_tplfvnhs8b2ssfd;
extern const uint32_t gm_tplfvnhs8b2ssfd_i[];
extern const gm_tmpl_piece gm_tplfvnhs8b2ssfd_p[];
extern const gm_spec *const gm_tplfvnhs8b2ssfd_s[];
extern const gm_tmpl_piece gm_tplg0lh6vujmm6o_p[];
extern const gm_tmpl_piece gm_tplg0rms0t7302m_p[];
extern const gm_tmpl gm_tplg24lfmv0pffq;
extern const uint32_t gm_tplg24lfmv0pffq_i[];
extern const gm_tmpl_piece gm_tplg24lfmv0pffq_p[];
extern const gm_spec *const gm_tplg24lfmv0pffq_s[];
extern const gm_tmpl gm_tplg7ocbg8djuig;
extern const uint32_t gm_tplg7ocbg8djuig_i[];
extern const gm_tmpl_piece gm_tplg7ocbg8djuig_p[];
extern const gm_spec *const gm_tplg7ocbg8djuig_s[];
extern const gm_spec *const gm_tplg7qqe6k170ko_s[];
extern const gm_spec *const gm_tplg7ta3eq2mntt_s[];
extern const gm_spec *const gm_tplgan4klju39em_s[];
extern const gm_tmpl_piece gm_tplgavllsav46n0_p[];
extern const gm_tmpl gm_tplge7tbn4tc243;
extern const uint32_t gm_tplge7tbn4tc243_i[];
extern const gm_tmpl_piece gm_tplge7tbn4tc243_p[];
extern const gm_spec *const gm_tplge7tbn4tc243_s[];
extern const uint32_t gm_tplggcatbkggmn2_i[];
extern const gm_tmpl gm_tplggnuionimjk9;
extern const uint32_t gm_tplggnuionimjk9_i[];
extern const gm_tmpl_piece gm_tplggnuionimjk9_p[];
extern const gm_spec *const gm_tplggnuionimjk9_s[];
extern const gm_spec *const gm_tplgi2upbkvrmlf_s[];
extern const gm_tmpl gm_tplgldsm5csp2ge;
extern const uint32_t gm_tplgldsm5csp2ge_i[];
extern const gm_tmpl_piece gm_tplgldsm5csp2ge_p[];
extern const gm_spec *const gm_tplgldsm5csp2ge_s[];
extern const uint32_t gm_tplgnbsn2vgdohk_i[];
extern const uint32_t gm_tplgnobkmf75b9i_i[];
extern const gm_spec *const gm_tplgp3qh1m090bm_s[];
extern const gm_spec *const gm_tplgqr018o660ue_s[];
extern const gm_tmpl gm_tplgrl6a3b983mi;
extern const uint32_t gm_tplgrl6a3b983mi_i[];
extern const gm_tmpl_piece gm_tplgrl6a3b983mi_p[];
extern const gm_spec *const gm_tplgrl6a3b983mi_s[];
extern const gm_tmpl_piece gm_tplgt8u7d5aku5b_p[];
extern const uint32_t gm_tplgursfbit7uc3_i[];
extern const gm_spec *const gm_tplgvqtt867s0f6_s[];
extern const gm_tmpl_piece gm_tplh0qrll9idrlf_p[];
extern const gm_spec *const gm_tplh7231rl9trm2_s[];
extern const gm_tmpl_piece gm_tplhakpdnmel75a_p[];
extern const gm_spec *const gm_tplhc78l95r8lfq_s[];
extern const gm_tmpl_piece gm_tplhde3h0j19bik_p[];
extern const uint32_t gm_tplhgdgs8lv4h7d_i[];
extern const uint32_t gm_tplhghj93ore8u2_i[];
extern const gm_tmpl_piece gm_tplhl4q6p2b5f92_p[];
extern const gm_spec *const gm_tplhn9hprqs819d_s[];
extern const gm_tmpl gm_tplhojm4dgu514i;
extern const uint32_t gm_tplhojm4dgu514i_i[];
extern const gm_tmpl_piece gm_tplhojm4dgu514i_p[];
extern const gm_spec *const gm_tplhojm4dgu514i_s[];
extern const uint32_t gm_tplhpkbpbdl6lee_i[];
extern const gm_tmpl_piece gm_tplhpkbpbdl6lee_p[];
extern const uint32_t gm_tplhr052mejl71h_i[];
extern const gm_tmpl_piece gm_tplhrqv5p3pfbh5_p[];
extern const gm_tmpl_piece gm_tplhs7ofk4c8qgg_p[];
extern const gm_tmpl gm_tplhtkhdjclkudk;
extern const uint32_t gm_tplhtkhdjclkudk_i[];
extern const gm_tmpl_piece gm_tplhtkhdjclkudk_p[];
extern const gm_spec *const gm_tplhtkhdjclkudk_s[];
extern const gm_tmpl_piece gm_tplhu7i2tvvfh15_p[];
extern const gm_tmpl gm_tpli2ivqo4qj5ok;
extern const uint32_t gm_tpli2ivqo4qj5ok_i[];
extern const gm_tmpl_piece gm_tpli2ivqo4qj5ok_p[];
extern const gm_spec *const gm_tpli2ivqo4qj5ok_s[];
extern const gm_tmpl gm_tplibsdn3f4sfh0;
extern const uint32_t gm_tplibsdn3f4sfh0_i[];
extern const gm_tmpl_piece gm_tplibsdn3f4sfh0_p[];
extern const gm_spec *const gm_tplibsdn3f4sfh0_s[];
extern const gm_spec *const gm_tplidb7upjrao3q_s[];
extern const gm_spec *const gm_tplidl0tsmrpak6_s[];
extern const gm_spec *const gm_tplif9lfomksqi9_s[];
extern const gm_tmpl_piece gm_tplj0t0s73b2v4j_p[];
extern const uint32_t gm_tplj4gqj9p0fguq_i[];
extern const gm_spec *const gm_tplj59nljfnis09_s[];
extern const uint32_t gm_tplj6m5ttjte39q_i[];
extern const uint32_t gm_tplj972sj9sp61d_i[];
extern const gm_tmpl gm_tpljbuiab632ij7;
extern const uint32_t gm_tpljbuiab632ij7_i[];
extern const gm_tmpl_piece gm_tpljbuiab632ij7_p[];
extern const gm_spec *const gm_tpljbuiab632ij7_s[];
extern const gm_tmpl_piece gm_tpljcgfng3gohsk_p[];
extern const gm_spec *const gm_tpljcgfng3gohsk_s[];
extern const gm_spec *const gm_tpljcso3h5g4o29_s[];
extern const uint32_t gm_tpljf9iocqf0fr6_i[];
extern const uint32_t gm_tpljg9idve5dgca_i[];
extern const gm_tmpl_piece gm_tpljkde9cibn2er_p[];
extern const gm_tmpl gm_tpljkecvj49gp71;
extern const uint32_t gm_tpljkecvj49gp71_i[];
extern const gm_tmpl_piece gm_tpljkecvj49gp71_p[];
extern const gm_spec *const gm_tpljkecvj49gp71_s[];
extern const uint32_t gm_tpljolucd3polp5_i[];
extern const uint32_t gm_tpljp04bm7luf3o_i[];
extern const gm_tmpl_piece gm_tpljp04bm7luf3o_p[];
extern const gm_tmpl gm_tpljtaapes6rh2u;
extern const uint32_t gm_tpljtaapes6rh2u_i[];
extern const gm_tmpl_piece gm_tpljtaapes6rh2u_p[];
extern const gm_spec *const gm_tpljtaapes6rh2u_s[];
extern const gm_tmpl gm_tpljtd2ora02kne;
extern const uint32_t gm_tpljtd2ora02kne_i[];
extern const gm_tmpl_piece gm_tpljtd2ora02kne_p[];
extern const gm_spec *const gm_tpljtd2ora02kne_s[];
extern const gm_spec *const gm_tpljtosegjj37da_s[];
extern const gm_spec *const gm_tplk1keglepka61_s[];
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const uint32_t gm_tplk34ojqiaho84_i[];
extern const gm_tmpl_piece gm_tplk34ojqiaho84_p[];
extern const gm_spec *const gm_tplk34ojqiaho84_s[];
extern const gm_tmpl gm_tplk7f3hoqrengc;
extern const uint32_t gm_tplk7f3hoqrengc_i[];
extern const gm_tmpl_piece gm_tplk7f3hoqrengc_p[];
extern const gm_spec *const gm_tplk7f3hoqrengc_s[];
extern const gm_tmpl gm_tplk7hjamhd5jcl;
extern const uint32_t gm_tplk7hjamhd5jcl_i[];
extern const gm_tmpl_piece gm_tplk7hjamhd5jcl_p[];
extern const gm_spec *const gm_tplk7hjamhd5jcl_s[];
extern const gm_spec *const gm_tplk9e7d0kkflr5_s[];
extern const gm_tmpl gm_tplka8uag807gql;
extern const uint32_t gm_tplka8uag807gql_i[];
extern const gm_tmpl_piece gm_tplka8uag807gql_p[];
extern const gm_spec *const gm_tplka8uag807gql_s[];
extern const gm_tmpl_piece gm_tplkd4irlmplk3e_p[];
extern const gm_tmpl gm_tplkjh7li83dd9g;
extern const uint32_t gm_tplkjh7li83dd9g_i[];
extern const gm_tmpl_piece gm_tplkjh7li83dd9g_p[];
extern const gm_spec *const gm_tplkjh7li83dd9g_s[];
extern const uint32_t gm_tplkpmnsso79v4r_i[];
extern const uint32_t gm_tplkpqhnfan9vel_i[];
extern const gm_tmpl gm_tplkqb8bq1vg3ka;
extern const uint32_t gm_tplkqb8bq1vg3ka_i[];
extern const gm_tmpl_piece gm_tplkqb8bq1vg3ka_p[];
extern const gm_spec *const gm_tplkqb8bq1vg3ka_s[];
extern const gm_tmpl gm_tplkrvsk434n0j1;
extern const uint32_t gm_tplkrvsk434n0j1_i[];
extern const gm_tmpl_piece gm_tplkrvsk434n0j1_p[];
extern const gm_spec *const gm_tplkrvsk434n0j1_s[];
extern const gm_spec *const gm_tplkun0h8smcrq9_s[];
extern const gm_spec *const gm_tpll598l7v772rm_s[];
extern const gm_tmpl_piece gm_tpll6ilme09pr0p_p[];
extern const gm_tmpl gm_tpllaurt6qemv8q;
extern const uint32_t gm_tpllaurt6qemv8q_i[];
extern const gm_tmpl_piece gm_tpllaurt6qemv8q_p[];
extern const gm_spec *const gm_tpllaurt6qemv8q_s[];
extern const gm_tmpl_piece gm_tpllbu1ke0v3v7a_p[];
extern const uint32_t gm_tpllc6r78fq9cl8_i[];
extern const gm_tmpl gm_tpllcp8fo2sqc1r;
extern const uint32_t gm_tpllcp8fo2sqc1r_i[];
extern const gm_tmpl_piece gm_tpllcp8fo2sqc1r_p[];
extern const gm_spec *const gm_tpllcp8fo2sqc1r_s[];
extern const gm_spec *const gm_tpllihoeldkkkhv_s[];
extern const gm_spec *const gm_tpllinpkb0ktkcf_s[];
extern const gm_tmpl_piece gm_tpllktsmjqc70bb_p[];
extern const uint32_t gm_tpllm484u6fuiq3_i[];
extern const uint32_t gm_tplls606vhvqojp_i[];
extern const gm_spec *const gm_tplls606vhvqojp_s[];
extern const gm_tmpl_piece gm_tpllsaus03ne167_p[];
extern const uint32_t gm_tplm16s64mnihe4_i[];
extern const uint32_t gm_tplm26197gg11b1_i[];
extern const gm_tmpl gm_tplm3a458dq976v;
extern const uint32_t gm_tplm3a458dq976v_i[];
extern const gm_tmpl_piece gm_tplm3a458dq976v_p[];
extern const gm_spec *const gm_tplm3a458dq976v_s[];
extern const gm_spec *const gm_tplm3r2aiholmt8_s[];
extern const gm_spec *const gm_tplm7tetbq1snr9_s[];
extern const gm_spec *const gm_tplmdrqv39apuot_s[];
extern const uint32_t gm_tplmebto0o1gmln_i[];
extern const gm_tmpl gm_tplmekan10d5buf;
extern const uint32_t gm_tplmekan10d5buf_i[];
extern const gm_tmpl_piece gm_tplmekan10d5buf_p[];
extern const gm_spec *const gm_tplmekan10d5buf_s[];
extern const gm_tmpl_piece gm_tplmiqlr2bu75gm_p[];
extern const gm_tmpl_piece gm_tplmj3d4h2pi7q3_p[];
extern const gm_spec *const gm_tplmm8hld32929h_s[];
extern const gm_spec *const gm_tplmo7la5fccbum_s[];
extern const gm_spec *const gm_tplmrpf5m9qkka0_s[];
extern const uint32_t gm_tpln1v8trj6qtuv_i[];
extern const uint32_t gm_tpln3iqs8rl9pjm_i[];
extern const gm_spec *const gm_tpln3pn1n1dh0up_s[];
extern const uint32_t gm_tpln4k7ltoriuv9_i[];
extern const gm_spec *const gm_tpln4k7ltoriuv9_s[];
extern const gm_spec *const gm_tpln5ioe1q518f0_s[];
extern const gm_spec *const gm_tpln8gtl1e9t7j8_s[];
extern const uint32_t gm_tpln94s9is0j4f3_i[];
extern const uint32_t gm_tplnd5opdv87prb_i[];
extern const uint32_t gm_tplng1u8s5kl5ir_i[];
extern const gm_tmpl_piece gm_tplnh359qrng71h_p[];
extern const uint32_t gm_tplnhago9qukj35_i[];
extern const gm_tmpl_piece gm_tplnj647l00ku7g_p[];
extern const gm_spec *const gm_tplnj647l00ku7g_s[];
extern const gm_tmpl_piece gm_tplnj652dueebni_p[];
extern const uint32_t gm_tplnjctn3dh4uh8_i[];
extern const gm_tmpl_piece gm_tplnm352386bmep_p[];
extern const gm_tmpl gm_tplnmufhmou1ie5;
extern const uint32_t gm_tplnmufhmou1ie5_i[];
extern const gm_tmpl_piece gm_tplnmufhmou1ie5_p[];
extern const gm_spec *const gm_tplnmufhmou1ie5_s[];
extern const gm_tmpl gm_tplnndmi09f8nur;
extern const uint32_t gm_tplnndmi09f8nur_i[];
extern const gm_tmpl_piece gm_tplnndmi09f8nur_p[];
extern const gm_spec *const gm_tplnndmi09f8nur_s[];
extern const gm_tmpl_piece gm_tplnqsd884dfb2a_p[];
extern const uint32_t gm_tplnr2qhie4t5ta_i[];
extern const gm_tmpl_piece gm_tplnr3ridveqobn_p[];
extern const gm_spec *const gm_tplntci9ovg2hdj_s[];
extern const gm_spec *const gm_tplntk567ck43t8_s[];
extern const gm_tmpl_piece gm_tplnutbsbls06ko_p[];
extern const uint32_t gm_tplo08f1kg3k97n_i[];
extern const gm_tmpl_piece gm_tplo0mu7g2i23e8_p[];
extern const gm_tmpl gm_tplo12j44trajdm;
extern const uint32_t gm_tplo12j44trajdm_i[];
extern const gm_tmpl_piece gm_tplo12j44trajdm_p[];
extern const gm_spec *const gm_tplo12j44trajdm_s[];
extern const gm_spec *const gm_tplo12k9ajl5nes_s[];
extern const uint32_t gm_tploa995k06npbj_i[];
extern const gm_tmpl_piece gm_tploc8iqi9f2el1_p[];
extern const gm_tmpl gm_tplodlbfsp8tfu3;
extern const uint32_t gm_tplodlbfsp8tfu3_i[];
extern const gm_tmpl_piece gm_tplodlbfsp8tfu3_p[];
extern const gm_spec *const gm_tplodlbfsp8tfu3_s[];
extern const uint32_t gm_tplof36cm9vqs8e_i[];
extern const gm_spec *const gm_tploi209478dqb1_s[];
extern const gm_tmpl_piece gm_tploj8vgi84m11i_p[];
extern const uint32_t gm_tplolonhuuitsj2_i[];
extern const gm_tmpl_piece gm_tplomf18g3j9if3_p[];
extern const uint32_t gm_tplopbg40ai4id4_i[];
extern const gm_tmpl gm_tplos5garngkrde;
extern const uint32_t gm_tplos5garngkrde_i[];
extern const gm_tmpl_piece gm_tplos5garngkrde_p[];
extern const gm_spec *const gm_tplos5garngkrde_s[];
extern const gm_tmpl gm_tplot35igvpc5og;
extern const uint32_t gm_tplot35igvpc5og_i[];
extern const gm_tmpl_piece gm_tplot35igvpc5og_p[];
extern const gm_spec *const gm_tplot35igvpc5og_s[];
extern const gm_spec *const gm_tploui9f30uh460_s[];
extern const gm_tmpl gm_tplp3856qa72vhf;
extern const uint32_t gm_tplp3856qa72vhf_i[];
extern const gm_tmpl_piece gm_tplp3856qa72vhf_p[];
extern const gm_spec *const gm_tplp3856qa72vhf_s[];
extern const uint32_t gm_tplp3ak0q2gramc_i[];
extern const gm_spec *const gm_tplp5vf6lb9j092_s[];
extern const gm_tmpl_piece gm_tplp6jg18c6b0t9_p[];
extern const gm_tmpl_piece gm_tplp81h2rbu9gd2_p[];
extern const gm_spec *const gm_tplpa402pkgji4o_s[];
extern const gm_tmpl_piece gm_tplpcjaq35mrruk_p[];
extern const gm_spec *const gm_tplpe5hifub5ms7_s[];
extern const uint32_t gm_tplpf3jtoa0oclt_i[];
extern const gm_tmpl_piece gm_tplpf7ckn15kjth_p[];
extern const uint32_t gm_tplpisv4chqaruo_i[];
extern const gm_tmpl gm_tplpl5slbegbu93;
extern const uint32_t gm_tplpl5slbegbu93_i[];
extern const gm_tmpl_piece gm_tplpl5slbegbu93_p[];
extern const gm_spec *const gm_tplpl5slbegbu93_s[];
extern const gm_spec *const gm_tplpntcuu1r3a58_s[];
extern const gm_tmpl_piece gm_tplprl3f63vi5u6_p[];
extern const gm_tmpl gm_tplpsmnsqmt7n3e;
extern const uint32_t gm_tplpsmnsqmt7n3e_i[];
extern const gm_tmpl_piece gm_tplpsmnsqmt7n3e_p[];
extern const gm_spec *const gm_tplpsmnsqmt7n3e_s[];
extern const uint32_t gm_tplq0gioeoiukeh_i[];
extern const gm_tmpl_piece gm_tplq0stkp3a31gd_p[];
extern const uint32_t gm_tplq2jm9n7vekeo_i[];
extern const gm_tmpl_piece gm_tplqbtvqd3a4g25_p[];
extern const uint32_t gm_tplqd1jqet3gtu1_i[];
extern const uint32_t gm_tplqd2g84l5ne39_i[];
extern const gm_spec *const gm_tplqde06emotdbi_s[];
extern const gm_spec *const gm_tplqf2cda88og0i_s[];
extern const gm_tmpl gm_tplqg96fkttb2pf;
extern const uint32_t gm_tplqg96fkttb2pf_i[];
extern const gm_tmpl_piece gm_tplqg96fkttb2pf_p[];
extern const gm_spec *const gm_tplqg96fkttb2pf_s[];
extern const gm_tmpl gm_tplqn8qbim70q76;
extern const uint32_t gm_tplqn8qbim70q76_i[];
extern const gm_tmpl_piece gm_tplqn8qbim70q76_p[];
extern const gm_spec *const gm_tplqn8qbim70q76_s[];
extern const gm_tmpl gm_tplqnau1elkkogs;
extern const uint32_t gm_tplqnau1elkkogs_i[];
extern const gm_tmpl_piece gm_tplqnau1elkkogs_p[];
extern const gm_spec *const gm_tplqnau1elkkogs_s[];
extern const gm_tmpl gm_tplqrq50fficqgg;
extern const uint32_t gm_tplqrq50fficqgg_i[];
extern const gm_tmpl_piece gm_tplqrq50fficqgg_p[];
extern const gm_spec *const gm_tplqrq50fficqgg_s[];
extern const gm_tmpl_piece gm_tplqug1td3hpetg_p[];
extern const uint32_t gm_tplr42r2lp0p4d1_i[];
extern const gm_tmpl gm_tplr56bnbeufpod;
extern const uint32_t gm_tplr56bnbeufpod_i[];
extern const gm_tmpl_piece gm_tplr56bnbeufpod_p[];
extern const gm_spec *const gm_tplr56bnbeufpod_s[];
extern const gm_tmpl gm_tplr5guiqmg1mn9;
extern const uint32_t gm_tplr5guiqmg1mn9_i[];
extern const gm_tmpl_piece gm_tplr5guiqmg1mn9_p[];
extern const gm_spec *const gm_tplr5guiqmg1mn9_s[];
extern const uint32_t gm_tplr869c1s382eh_i[];
extern const gm_tmpl_piece gm_tplr869c1s382eh_p[];
extern const uint32_t gm_tplr87ajinlifq9_i[];
extern const uint32_t gm_tplrd5hip684e7e_i[];
extern const gm_tmpl_piece gm_tplrd8stfk49gik_p[];
extern const gm_tmpl gm_tplrevi9h2gqsrg;
extern const uint32_t gm_tplrevi9h2gqsrg_i[];
extern const gm_tmpl_piece gm_tplrevi9h2gqsrg_p[];
extern const gm_spec *const gm_tplrevi9h2gqsrg_s[];
extern const uint32_t gm_tplrgc9dqk5ofi0_i[];
extern const gm_tmpl gm_tplrgtnfea81qcj;
extern const uint32_t gm_tplrgtnfea81qcj_i[];
extern const gm_tmpl_piece gm_tplrgtnfea81qcj_p[];
extern const gm_spec *const gm_tplrgtnfea81qcj_s[];
extern const gm_spec *const gm_tplrh70572i8ko0_s[];
extern const gm_tmpl_piece gm_tplrhbup8oj2moh_p[];
extern const gm_tmpl gm_tplrlqq48dtu7p5;
extern const uint32_t gm_tplrlqq48dtu7p5_i[];
extern const gm_tmpl_piece gm_tplrlqq48dtu7p5_p[];
extern const gm_spec *const gm_tplrlqq48dtu7p5_s[];
extern const gm_tmpl gm_tplrodjuj3fgmsa;
extern const uint32_t gm_tplrodjuj3fgmsa_i[];
extern const gm_tmpl_piece gm_tplrodjuj3fgmsa_p[];
extern const gm_spec *const gm_tplrodjuj3fgmsa_s[];
extern const gm_tmpl_piece gm_tplrpouqnnj8vo1_p[];
extern const gm_tmpl_piece gm_tplrq1qj3euarkk_p[];
extern const gm_tmpl gm_tplrsdjn4cifhr9;
extern const uint32_t gm_tplrsdjn4cifhr9_i[];
extern const gm_tmpl_piece gm_tplrsdjn4cifhr9_p[];
extern const gm_spec *const gm_tplrsdjn4cifhr9_s[];
extern const gm_tmpl_piece gm_tplrspdrqd1dpc8_p[];
extern const gm_tmpl_piece gm_tpls4ecclriepmb_p[];
extern const gm_tmpl_piece gm_tpls6f1h1hgtqgb_p[];
extern const gm_tmpl_piece gm_tpls7559askt562_p[];
extern const gm_tmpl gm_tpls77qni9k09vc;
extern const uint32_t gm_tpls77qni9k09vc_i[];
extern const gm_tmpl_piece gm_tpls77qni9k09vc_p[];
extern const gm_spec *const gm_tpls77qni9k09vc_s[];
extern const gm_tmpl_piece gm_tpls7kn7htisa6n_p[];
extern const gm_tmpl_piece gm_tpls8abg4ls1vh6_p[];
extern const gm_tmpl_piece gm_tpls8octb03drbp_p[];
extern const gm_spec *const gm_tpls8vhh9grl4kc_s[];
extern const uint32_t gm_tplsb0p88vlp4a0_i[];
extern const gm_tmpl_piece gm_tplsbqgr9k4itq0_p[];
extern const uint32_t gm_tplscq8dbtjfamh_i[];
extern const uint32_t gm_tplsdokr8v76bhc_i[];
extern const gm_tmpl gm_tplseoa473k1gbu;
extern const uint32_t gm_tplseoa473k1gbu_i[];
extern const gm_tmpl_piece gm_tplseoa473k1gbu_p[];
extern const gm_spec *const gm_tplseoa473k1gbu_s[];
extern const gm_spec *const gm_tplsf1c5t6qt3u3_s[];
extern const gm_spec *const gm_tplsf6r3t44km8l_s[];
extern const gm_tmpl_piece gm_tplsfkokuc5r1td_p[];
extern const uint32_t gm_tplsg1jhb9vp948_i[];
extern const gm_spec *const gm_tplsgoark2bt8qs_s[];
extern const gm_tmpl gm_tplshk2l4vr6fa3;
extern const uint32_t gm_tplshk2l4vr6fa3_i[];
extern const gm_tmpl_piece gm_tplshk2l4vr6fa3_p[];
extern const gm_spec *const gm_tplshk2l4vr6fa3_s[];
extern const gm_tmpl_piece gm_tplsium7cte609m_p[];
extern const gm_tmpl gm_tplsk9b8o9jgshf;
extern const uint32_t gm_tplsk9b8o9jgshf_i[];
extern const gm_tmpl_piece gm_tplsk9b8o9jgshf_p[];
extern const gm_spec *const gm_tplsk9b8o9jgshf_s[];
extern const uint32_t gm_tplsnrba0kus10a_i[];
extern const gm_spec *const gm_tplso3hs27fd4l4_s[];
extern const uint32_t gm_tplso4fjesdi372_i[];
extern const gm_tmpl gm_tplsrms2036pbmr;
extern const uint32_t gm_tplsrms2036pbmr_i[];
extern const gm_tmpl_piece gm_tplsrms2036pbmr_p[];
extern const gm_spec *const gm_tplsrms2036pbmr_s[];
extern const gm_spec *const gm_tplsrr2cfplv9ff_s[];
extern const gm_spec *const gm_tplss5b4q9est2j_s[];
extern const gm_spec *const gm_tplt1lu36t604pk_s[];
extern const gm_spec *const gm_tplt2f11tnnmi9m_s[];
extern const uint32_t gm_tplt3knh0ehirt7_i[];
extern const gm_tmpl_piece gm_tplt3knh0ehirt7_p[];
extern const uint32_t gm_tplt8ovlno67b55_i[];
extern const uint32_t gm_tplt9d80smn1kum_i[];
extern const gm_spec *const gm_tpltbjeg9j1cop1_s[];
extern const gm_tmpl gm_tpltc341vi3mg7c;
extern const uint32_t gm_tpltc341vi3mg7c_i[];
extern const gm_tmpl_piece gm_tpltc341vi3mg7c_p[];
extern const gm_spec *const gm_tpltc341vi3mg7c_s[];
extern const gm_tmpl gm_tpltd6qpgnq21q3;
extern const uint32_t gm_tpltd6qpgnq21q3_i[];
extern const gm_tmpl_piece gm_tpltd6qpgnq21q3_p[];
extern const gm_spec *const gm_tpltd6qpgnq21q3_s[];
extern const uint32_t gm_tpltdbm1hrk9ig9_i[];
extern const gm_spec *const gm_tpltdbm1hrk9ig9_s[];
extern const gm_tmpl_piece gm_tpltdh9l4qjtpek_p[];
extern const uint32_t gm_tpltf48r6d8b3mv_i[];
extern const uint32_t gm_tpltng0q64u6p80_i[];
extern const gm_tmpl_piece gm_tplto3kksb9sot8_p[];
extern const gm_spec *const gm_tplts0sr46c58jl_s[];
extern const gm_tmpl_piece gm_tplts1d4nefj5gf_p[];
extern const gm_tmpl gm_tplttoavo0o7ugf;
extern const uint32_t gm_tplttoavo0o7ugf_i[];
extern const gm_tmpl_piece gm_tplttoavo0o7ugf_p[];
extern const gm_spec *const gm_tplttoavo0o7ugf_s[];
extern const gm_tmpl_piece gm_tplu3gnb6pu4f3h_p[];
extern const gm_spec *const gm_tplu3gnb6pu4f3h_s[];
extern const gm_spec *const gm_tplu49icuspir05_s[];
extern const gm_tmpl gm_tplu58b6rd4mq28;
extern const uint32_t gm_tplu58b6rd4mq28_i[];
extern const gm_tmpl_piece gm_tplu58b6rd4mq28_p[];
extern const gm_spec *const gm_tplu58b6rd4mq28_s[];
extern const uint32_t gm_tplu5a7am6918r4_i[];
extern const uint32_t gm_tplu9uohqqitldd_i[];
extern const gm_spec *const gm_tpluc8r0n3peqad_s[];
extern const gm_tmpl gm_tpluc9sbr66n218;
extern const uint32_t gm_tpluc9sbr66n218_i[];
extern const gm_tmpl_piece gm_tpluc9sbr66n218_p[];
extern const gm_spec *const gm_tpluc9sbr66n218_s[];
extern const gm_tmpl gm_tplucd2r10hh63v;
extern const uint32_t gm_tplucd2r10hh63v_i[];
extern const gm_tmpl_piece gm_tplucd2r10hh63v_p[];
extern const gm_spec *const gm_tplucd2r10hh63v_s[];
extern const gm_tmpl_piece gm_tpluf8termqcruk_p[];
extern const gm_tmpl_piece gm_tplufdr5r98ll05_p[];
extern const gm_tmpl_piece gm_tplugm36655v1ns_p[];
extern const gm_tmpl gm_tplugrpoiqe5r59;
extern const uint32_t gm_tplugrpoiqe5r59_i[];
extern const gm_tmpl_piece gm_tplugrpoiqe5r59_p[];
extern const gm_spec *const gm_tplugrpoiqe5r59_s[];
extern const gm_tmpl gm_tpluhfd3hvppdji;
extern const uint32_t gm_tpluhfd3hvppdji_i[];
extern const gm_tmpl_piece gm_tpluhfd3hvppdji_p[];
extern const gm_spec *const gm_tpluhfd3hvppdji_s[];
extern const gm_tmpl gm_tplujib2v17rmil;
extern const uint32_t gm_tplujib2v17rmil_i[];
extern const gm_tmpl_piece gm_tplujib2v17rmil_p[];
extern const gm_spec *const gm_tplujib2v17rmil_s[];
extern const uint32_t gm_tplulq1qidn3nog_i[];
extern const gm_spec *const gm_tplum1i7fq87rvg_s[];
extern const gm_tmpl gm_tplun02iesa1r5k;
extern const uint32_t gm_tplun02iesa1r5k_i[];
extern const gm_tmpl_piece gm_tplun02iesa1r5k_p[];
extern const gm_spec *const gm_tplun02iesa1r5k_s[];
extern const gm_tmpl gm_tpluoji9akrnj9c;
extern const uint32_t gm_tpluoji9akrnj9c_i[];
extern const gm_tmpl_piece gm_tpluoji9akrnj9c_p[];
extern const gm_spec *const gm_tpluoji9akrnj9c_s[];
extern const gm_tmpl_piece gm_tpluuj281d42vhc_p[];
extern const uint32_t gm_tplv0flrfdqimb1_i[];
extern const uint32_t gm_tplv1cj36rb6m0h_i[];
extern const gm_tmpl gm_tplv2usruqglqv9;
extern const uint32_t gm_tplv2usruqglqv9_i[];
extern const gm_tmpl_piece gm_tplv2usruqglqv9_p[];
extern const gm_spec *const gm_tplv2usruqglqv9_s[];
extern const gm_tmpl gm_tplvajlmotjd2qr;
extern const uint32_t gm_tplvajlmotjd2qr_i[];
extern const gm_tmpl_piece gm_tplvajlmotjd2qr_p[];
extern const gm_spec *const gm_tplvajlmotjd2qr_s[];
extern const gm_tmpl gm_tplvdft4iatcp17;
extern const uint32_t gm_tplvdft4iatcp17_i[];
extern const gm_tmpl_piece gm_tplvdft4iatcp17_p[];
extern const gm_spec *const gm_tplvdft4iatcp17_s[];
extern const uint32_t gm_tplvfsvhglok6jj_i[];
extern const gm_spec *const gm_tplvfsvhglok6jj_s[];
extern const gm_tmpl gm_tplvftnuchaenfj;
extern const uint32_t gm_tplvftnuchaenfj_i[];
extern const gm_tmpl_piece gm_tplvftnuchaenfj_p[];
extern const gm_spec *const gm_tplvftnuchaenfj_s[];
extern const gm_tmpl gm_tplviqo6u6r0sr3;
extern const uint32_t gm_tplviqo6u6r0sr3_i[];
extern const gm_tmpl_piece gm_tplviqo6u6r0sr3_p[];
extern const gm_spec *const gm_tplviqo6u6r0sr3_s[];
extern const gm_tmpl gm_tplvj2lddfm3egc;
extern const uint32_t gm_tplvj2lddfm3egc_i[];
extern const gm_tmpl_piece gm_tplvj2lddfm3egc_p[];
extern const gm_spec *const gm_tplvj2lddfm3egc_s[];
extern const gm_tmpl_piece gm_tplvklr3jhlo8m3_p[];
extern const gm_tmpl gm_tplvkvnlb2orh55;
extern const uint32_t gm_tplvkvnlb2orh55_i[];
extern const gm_tmpl_piece gm_tplvkvnlb2orh55_p[];
extern const gm_spec *const gm_tplvkvnlb2orh55_s[];
extern const uint32_t gm_tplvm52cg2hs7v4_i[];
extern const gm_tmpl_piece gm_tplvm52cg2hs7v4_p[];
extern const uint32_t gm_tplvn75kjrvm9sc_i[];
extern const uint32_t gm_tplvoc1m9eei9ar_i[];
extern const gm_tmpl gm_tplvpjd91cp2l7g;
extern const uint32_t gm_tplvpjd91cp2l7g_i[];
extern const gm_tmpl_piece gm_tplvpjd91cp2l7g_p[];
extern const gm_spec *const gm_tplvpjd91cp2l7g_s[];
extern const gm_tmpl_piece gm_tplvqtc1muq8317_p[];
extern const gm_spec *const gm_tplvtbp1lqj0h61_s[];
extern const uint32_t gm_tplvttcl46jpcs3_i[];
extern const uint32_t gm_tplvvra4j0j9pnt_i[];
extern const gm_tmpl_piece gm_tplvvtt1jk959m0_p[];
extern const gm_variant gm_tyehhdtpeti1_v[];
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_45c7fbe(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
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
                gm_b0_1 t11 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t9, t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
    gm_b0_1 t3 = gm_f_indent_line_b3mckqa((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 128);
    gm_b16_8 t6 = gm_l1;
    gm_b0_1 t7 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 128);
    gm_b0_1 t10 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t9, ((uint8_t)10ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
const char gm_src6k7baekl09de[] = "compiler/native/asm.gm";
const char gm_srcb5hu9mujsjvv[] = "compiler/check/ops.gm";
const char gm_srcd5arorrf8jkg[] = "compiler/cgen/gen.gm";
const char gm_srcejinh96g1530[] = "compiler/lsp/transport.gm";
const char gm_srcg82mujgottmf[] = "compiler/check/assign.gm";
const char gm_srcgr7vbgb5cqmg[] = "compiler/testing/coverage.gm";
const char gm_srclfnv05vuf0b8[] = "compiler/check/seq.gm";
const char gm_srclv3pj5es0f8o[] = "compiler/bigint/bigint.gm";
const char gm_srcm0juv8ecdls4[] = "compiler/ide/info.gm";
const char gm_srcn3jjc71a2bv3[] = "compiler/interp/sys.gm";
const char gm_srcoimgd0jo62fr[] = "compiler/check/iterators.gm";
const char gm_srcqr4ch56kv6bv[] = "compiler/driver/native.gm";
const char gm_srcr6p6tgqvi6bu[] = "compiler/load/native.gm";
const char gm_srcsloagb2nrd8g[] = "compiler/check/escape.gm";
const char gm_srcve55csuni8r2[] = "compiler/pkg/checkout.gm";
const gm_cb1h8mol9po_t gm_cb1h8mol9po[1] __attribute__((aligned(8))) = {{(const void *)(gm_c7de3eptq2i), {7,0,0,0,0,0,0,0}}};
const gm_cc9imq1spis_t gm_cc9imq1spis[1] __attribute__((aligned(8))) = {{(const void *)(gm_c79qbqmpu02), {32,0,0,0,0,0,0,0}}};
const gm_ccad5sps5if_t gm_ccad5sps5if[1] __attribute__((aligned(8))) = {{(const void *)(gm_c1a7su7cl2q), {29,3,0,0,0,0,0,0}}};
const gm_ccmgjp6th6r_t gm_ccmgjp6th6r[1] __attribute__((aligned(8))) = {{(const void *)(gm_cgmt38nbmrp), {17,0,0,0,0,0,0,0}}};
const gm_cfiqcgtjhen_t gm_cfiqcgtjhen[1] __attribute__((aligned(8))) = {{(const void *)(gm_c2elhq7l2vf), {4,0,0,0,0,0,0,0}, (const void *)(gm_c37f79jqcno), {3,0,0,0,0,0,0,0}, (const void *)(gm_c3i8biff6gm), {11,0,0,0,0,0,0,0}, (const void *)(gm_cpgkkof10tf), {8,0,0,0,0,0,0,0}, (const void *)(gm_cjnbk2fbr2e), {8,0,0,0,0,0,0,0}, (const void *)(gm_cbci9h62d87), {8,0,0,0,0,0,0,0}, (const void *)(gm_co987o3ird4), {8,0,0,0,0,0,0,0}, (const void *)(gm_cm8gajkonri), {6,0,0,0,0,0,0,0}, (const void *)(gm_ckifm27qmcp), {8,0,0,0,0,0,0,0}, (const void *)(gm_cqmh9ctmru3), {8,0,0,0,0,0,0,0}, (const void *)(gm_c7167246mac), {5,0,0,0,0,0,0,0}, (const void *)(gm_cogdbob2e97), {5,0,0,0,0,0,0,0}, (const void *)(gm_cmumimn4u17), {6,0,0,0,0,0,0,0}, (const void *)(gm_cfkvti2s7oq), {12,0,0,0,0,0,0,0}, (const void *)(gm_ci0uc4kk6nj), {5,0,0,0,0,0,0,0}, (const void *)(gm_cuncmusjbv3), {10,0,0,0,0,0,0,0}, (const void *)(gm_c866866ffqn), {5,0,0,0,0,0,0,0}, (const void *)(gm_cd1ptb89qfb), {5,0,0,0,0,0,0,0}, (const void *)(gm_c35cj6dafmd), {4,0,0,0,0,0,0,0}, (const void *)(gm_cfrmv39c8o8), {5,0,0,0,0,0,0,0}, (const void *)(gm_cuokidpd7vd), {5,0,0,0,0,0,0,0}, (const void *)(gm_cdg6iib59cd), {2,0,0,0,0,0,0,0}, (const void *)(gm_cnbt0kfagfe), {2,0,0,0,0,0,0,0}, (const void *)(gm_ch6j88vtkil), {2,0,0,0,0,0,0,0}, (const void *)(gm_c2mocn1cpdr), {4,0,0,0,0,0,0,0}, (const void *)(gm_c5hm1q1bhjb), {3,0,0,0,0,0,0,0}}};
const gm_chb68ggkfpc_t gm_chb68ggkfpc[1] __attribute__((aligned(8))) = {{(const void *)(gm_cu4sm80ack3), {0,0,0,0,0,0,0,0}}};
const gm_cibcef4h37n_t gm_cibcef4h37n[1] __attribute__((aligned(8))) = {{(const void *)(gm_ch57q7ijotu), {9,0,0,0,0,0,0,0}, (const void *)(gm_co8dhcsf0bg), {4,0,0,0,0,0,0,0}, (const void *)(gm_cl9v6pug2jq), {5,0,0,0,0,0,0,0}, (const void *)(gm_cn5o9db14pq), {11,0,0,0,0,0,0,0}, (const void *)(gm_c15htbe5al4), {7,0,0,0,0,0,0,0}, (const void *)(gm_caamgsjq7i6), {8,0,0,0,0,0,0,0}}};
const gm_cjdu4hivd9h_t gm_cjdu4hivd9h[1] __attribute__((aligned(8))) = {{(const void *)(gm_cm7k8v105sj), {0,0,0,0,0,0,0,0}}};
const gm_cokm16n19qb_t gm_cokm16n19qb[1] __attribute__((aligned(8))) = {{(const void *)(gm_ci55cfu45il), {0,0,0,0,0,0,0,0}}};
const gm_cvlkvlhfunj_t gm_cvlkvlhfunj[1] __attribute__((aligned(8))) = {{(const void *)(gm_cgnr7qvm21f), {2,0,0,0,0,0,0,0}, (const void *)(gm_crbh1vua48e), {3,0,0,0,0,0,0,0}, (const void *)(gm_cjrrgd4q017), {3,0,0,0,0,0,0,0}, (const void *)(gm_ccg97qeapi6), {3,0,0,0,0,0,0,0}, (const void *)(gm_cffqe7h3kdi), {5,0,0,0,0,0,0,0}, (const void *)(gm_cc6fpo8p7e9), {2,0,0,0,0,0,0,0}, (const void *)(gm_c040dhjtnqe), {3,0,0,0,0,0,0,0}, (const void *)(gm_cib7tkhkuf6), {3,0,0,0,0,0,0,0}, (const void *)(gm_cssmqkkvhqk), {3,0,0,0,0,0,0,0}, (const void *)(gm_cs6o4p24v48), {5,0,0,0,0,0,0,0}, (const void *)(gm_ckefg6mu4eh), {3,0,0,0,0,0,0,0}, (const void *)(gm_cd6tl8qscvm), {3,0,0,0,0,0,0,0}, (const void *)(gm_ck9pjahg9ap), {3,0,0,0,0,0,0,0}, (const void *)(gm_cflf9dvklnj), {4,0,0,0,0,0,0,0}, (const void *)(gm_c3rtut78srm), {6,0,0,0,0,0,0,0}, (const void *)(gm_c36i5rc178k), {4,0,0,0,0,0,0,0}, (const void *)(gm_cv88avb349r), {4,0,0,0,0,0,0,0}, (const void *)(gm_c2lt8b4esfv), {4,0,0,0,0,0,0,0}}};
const gm_k031v9njpim_t gm_k031v9njpim[1] __attribute__((aligned(8))) = {{(const void *)(gm_skqas99ada0fa), {25,0,0,0,0,0,0,0,73,1,0,0,12,0,0,0}, (const void *)(gm_se7gs48u9l3d7), {9,0,0,0,0,0,0,0}}};
const gm_k0kae0be6jj_t gm_k0kae0be6jj[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3s76fqo1a9jk), {23,0,0,0,0,0,0,0,57,0,0,0,11,0,0,0}, (const void *)(gm_sk0g3po7mv29v), {11,0,0,0,0,0,0,0}}};
const gm_k1doup7enuq_t gm_k1doup7enuq[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,222,0,0,0,30,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_k241gida5ts_t gm_k241gida5ts[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssjpne8pvea7e), {22,0,0,0,0,0,0,0,175,4,0,0,13,0,0,0}, (const void *)(gm_svibd635thud3), {11,0,0,0,0,0,0,0}}};
const gm_k3tk35cb5co_t gm_k3tk35cb5co[1] __attribute__((aligned(8))) = {{(const void *)(gm_sod98slk3vnra), {19,0,0,0,0,0,0,0,128,2,0,0,81,0,0,0}, (const void *)(gm_sg8a1r64kvpgo), {2,0,0,0,0,0,0,0}}};
const gm_k4933b0isai_t gm_k4933b0isai[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,150,0,0,0,49,0,0,0}, (const void *)(gm_s3tr540lff6s6), {10,0,0,0,0,0,0,0}}};
const gm_k560o79oev2_t gm_k560o79oev2[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,20,4,0,0,14,0,0,0}, (const void *)(gm_slh8704bfprt7), {6,0,0,0,0,0,0,0}}};
const gm_k8pbg2ekhie_t gm_k8pbg2ekhie[1] __attribute__((aligned(8))) = {{(const void *)(gm_svksed7nkdegg), {24,0,0,0,0,0,0,0,131,0,0,0,25,0,0,0}, (const void *)(gm_sv732pptj1lih), {9,0,0,0,0,0,0,0}}};
const gm_k9ejei69efl_t gm_k9ejei69efl[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7svim2n95chf), {24,0,0,0,0,0,0,0,52,0,0,0,14,0,0,0}, (const void *)(gm_s92bsau1tocac), {11,0,0,0,0,0,0,0}}};
const gm_ka5a39i6fh5_t gm_ka5a39i6fh5[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,144,0,0,0,96,0,0,0}, (const void *)(gm_sinmpfqtbo9in), {4,0,0,0,0,0,0,0}}};
const gm_kabmfeaip4o_t gm_kabmfeaip4o[1] __attribute__((aligned(8))) = {{(const void *)(gm_st8vis9r8b4d9), {30,0,0,0,0,0,0,0,175,0,0,0,84,0,0,0}, (const void *)(gm_seg5mo9lt1vgq), {10,0,0,0,0,0,0,0}}};
const gm_kc9q2mqq4r9_t gm_kc9q2mqq4r9[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfde9lsgge1ld), {25,0,0,0,0,0,0,0,184,1,0,0,13,0,0,0}, (const void *)(gm_sg90up8jjg51i), {14,0,0,0,0,0,0,0}}};
const gm_kcf4v49fnk7_t gm_kcf4v49fnk7[1] __attribute__((aligned(8))) = {{(const void *)(gm_sr4magk9naq4q), {22,0,0,0,0,0,0,0,45,1,0,0,5,0,0,0}, (const void *)(gm_sos7rilr21per), {6,0,0,0,0,0,0,0}}};
const gm_kf33u0v0m25_t gm_kf33u0v0m25[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,11,1,0,0,130,0,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_kfja0m90lj4_t gm_kfja0m90lj4[1] __attribute__((aligned(8))) = {{(const void *)(gm_st4c97p4hek1p), {26,0,0,0,0,0,0,0,149,0,0,0,18,0,0,0}, (const void *)(gm_s0kbj4moi16fu), {15,0,0,0,0,0,0,0}}};
const gm_kfn1dbkkth6_t gm_kfn1dbkkth6[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,163,0,0,0,13,0,0,0}, (const void *)(gm_sifqqc9n3eem2), {5,0,0,0,0,0,0,0}}};
const gm_khrsvrpqlfg_t gm_khrsvrpqlfg[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8m8lg034q48k), {22,0,0,0,0,0,0,0,137,0,0,0,23,0,0,0}, (const void *)(gm_sgls2f653rbea), {16,0,0,0,0,0,0,0}}};
const gm_ki1rrjbgsve_t gm_ki1rrjbgsve[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkag3ue0m9in), {23,0,0,0,0,0,0,0,89,0,0,0,14,0,0,0}, (const void *)(gm_s5i5916q14n4u), {10,0,0,0,0,0,0,0}}};
const gm_kkek1qulo0s_t gm_kkek1qulo0s[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,50,1,0,0,25,0,0,0}, (const void *)(gm_sfjgnqafq5h3o), {11,0,0,0,0,0,0,0}}};
const gm_kl28i34olnu_t gm_kl28i34olnu[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,47,3,0,0,36,0,0,0}, (const void *)(gm_siqqbpd696p8o), {9,0,0,0,0,0,0,0}}};
const gm_kljsjmkahn1_t gm_kljsjmkahn1[1] __attribute__((aligned(8))) = {{(const void *)(gm_sicq0s9qknrke), {24,0,0,0,0,0,0,0,225,0,0,0,19,0,0,0}, (const void *)(gm_sr249jcbafdbm), {7,0,0,0,0,0,0,0}}};
const gm_kn6n0jo9sqm_t gm_kn6n0jo9sqm[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,233,0,0,0,18,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_kndq4l9r553_t gm_kndq4l9r553[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,19,4,0,0,15,0,0,0}, (const void *)(gm_slh8704bfprt7), {6,0,0,0,0,0,0,0}}};
const gm_kns6ji4kqa7_t gm_kns6ji4kqa7[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssjpne8pvea7e), {22,0,0,0,0,0,0,0,89,0,0,0,16,0,0,0}, (const void *)(gm_sffaaft3ajevm), {13,0,0,0,0,0,0,0}}};
const gm_ko41ald85n9_t gm_ko41ald85n9[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,35,0,0,0,11,0,0,0}, (const void *)(gm_sgc0gatbmtea3), {12,0,0,0,0,0,0,0}}};
const gm_kq5t0d5jg61_t gm_kq5t0d5jg61[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,53,1,0,0,36,0,0,0}, (const void *)(gm_scsl23nf1o7fu), {12,0,0,0,0,0,0,0}}};
const gm_kq7ipettf1u_t gm_kq7ipettf1u[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,179,1,0,0,11,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_kqft7lsucsl_t gm_kqft7lsucsl[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,143,0,0,0,13,0,0,0}, (const void *)(gm_s9kh4fss59pii), {10,0,0,0,0,0,0,0}}};
const gm_kqj1m8ubh8t_t gm_kqj1m8ubh8t[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb4m5qm2daehm), {21,0,0,0,0,0,0,0,35,0,0,0,28,0,0,0}, (const void *)(gm_s2k1l0sh4mlmv), {9,0,0,0,0,0,0,0}}};
const gm_ks902lbhi7t_t gm_ks902lbhi7t[1] __attribute__((aligned(8))) = {{(const void *)(gm_spmlh93537vbl), {25,0,0,0,0,0,0,0,39,0,0,0,27,0,0,0}, (const void *)(gm_s7dkth8ij4dnh), {18,0,0,0,0,0,0,0}}};
const gm_kv3q76qochj_t gm_kv3q76qochj[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,9,1,0,0,68,0,0,0}, (const void *)(gm_s1alpdaq78k1g), {4,0,0,0,0,0,0,0}}};
const gm_kv7u7rjdj9d_t gm_kv7u7rjdj9d[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh60fnu12bsq9), {23,0,0,0,0,0,0,0,83,1,0,0,16,0,0,0}, (const void *)(gm_sje5ju3g50khr), {12,0,0,0,0,0,0,0}}};
const gm_kvirgislfke_t gm_kvirgislfke[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,151,1,0,0,49,0,0,0}, (const void *)(gm_s3s3f51deldvl), {15,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl09r2acmjpthi_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0f11vet24cfp_s[] = {NULL};
const gm_spec *const gm_tpl0hj8n522c0jr_s[] = {NULL};
const gm_spec *const gm_tpl0hnhi2vu03lm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl128vde47jcsu_s[] = {NULL};
const gm_spec *const gm_tpl1g7tc1f10noh_s[] = {&(gm_spec){32, 0, 0, 0, 1, 1, 16u, -1}};
const gm_spec *const gm_tpl1lj3ah7qeq42_s[] = {NULL};
const gm_spec *const gm_tpl1oodsdaf08oj_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1rfj3tqlepqo_s[] = {NULL};
const gm_spec *const gm_tpl2btkd0vtln0o_s[] = {NULL};
const gm_spec *const gm_tpl2cg0ghfdkfbm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl2d7ij9b2sa2u_s[] = {NULL};
const gm_spec *const gm_tpl2kgmgv2ueqo4_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2utldc2k4g4b_s[] = {NULL};
const gm_spec *const gm_tpl33em4maossan_s[] = {NULL};
const gm_spec *const gm_tpl37uc86rluksa_s[] = {NULL};
const gm_spec *const gm_tpl3b00264af9oi_s[] = {NULL};
const gm_spec *const gm_tpl3bdcsso3qmi0_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl3mo5h6o03fol_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl3sg21sl0o56d_s[] = {NULL};
const gm_spec *const gm_tpl4476c5bksft1_s[] = {NULL, NULL};
const gm_spec *const gm_tpl460itqvve0p4_s[] = {NULL};
const gm_spec *const gm_tpl4dq73nmettt5_s[] = {NULL};
const gm_spec *const gm_tpl4gs3p00joms4_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4s7g8d4v4djl_s[] = {NULL};
const gm_spec *const gm_tpl52abrhccsn8n_s[] = {NULL};
const gm_spec *const gm_tpl57akedje4fqc_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5i8vi7ph4hfi_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5ldtdub2029b_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5ncc9ksm4v9s_s[] = {NULL};
const gm_spec *const gm_tpl5pb2b05oa5sq_s[] = {NULL};
const gm_spec *const gm_tpl5rd4283boomi_s[] = {NULL};
const gm_spec *const gm_tpl5vfcnh2qs08h_s[] = {NULL};
const gm_spec *const gm_tpl6fas3mugop2g_s[] = {NULL};
const gm_spec *const gm_tpl6ou7bec1fkae_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6puhq0j0f4ro_s[] = {NULL};
const gm_spec *const gm_tpl6tnfk0d9dl8e_s[] = {NULL};
const gm_spec *const gm_tpl7077ik6tacjs_s[] = {NULL};
const gm_spec *const gm_tpl7kp6007qjdtb_s[] = {NULL};
const gm_spec *const gm_tpl7q3877j711qc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl80jqm34ojjrn_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl83cs07slead4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl8bar0du85qu4_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl8f1efhudc5d4_s[] = {NULL};
const gm_spec *const gm_tpl8in37qe3omcj_s[] = {NULL};
const gm_spec *const gm_tpl8nvimfep33sn_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8s6ujt4ukpnr_s[] = {NULL};
const gm_spec *const gm_tpl9crsc58mdf1n_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl9d5e93nnc8t1_s[] = {NULL};
const gm_spec *const gm_tpl9d622ubds6jn_s[] = {NULL};
const gm_spec *const gm_tpl9ft3vu1e30uh_s[] = {NULL};
const gm_spec *const gm_tpl9j6430b38k4f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9j9ok1j4nn18_s[] = {NULL, NULL};
const gm_spec *const gm_tpla4jdv6pnguh4_s[] = {NULL};
const gm_spec *const gm_tpla6sajpp07b9l_s[] = {NULL};
const gm_spec *const gm_tplao1juqpqjfv9_s[] = {NULL};
const gm_spec *const gm_tplar04pgor24ut_s[] = {NULL};
const gm_spec *const gm_tplbaonrrpbr1uh_s[] = {NULL};
const gm_spec *const gm_tplbckmr0j4aknj_s[] = {NULL};
const gm_spec *const gm_tplbk128im3qlnl_s[] = {NULL, NULL};
const gm_spec *const gm_tplbo9m7g1k1pso_s[] = {NULL, NULL};
const gm_spec *const gm_tplc6hhdd7vcmvk_s[] = {NULL};
const gm_spec *const gm_tplcb5rgmp3lpr2_s[] = {NULL};
const gm_spec *const gm_tplccs2j0kgin1q_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcl8es85s6qrs_s[] = {NULL};
const gm_spec *const gm_tplcne9d7171tqp_s[] = {NULL, NULL};
const gm_spec *const gm_tplctspgtksm35f_s[] = {NULL};
const gm_spec *const gm_tplcudcaj1iluqd_s[] = {NULL, NULL};
const gm_spec *const gm_tpldff5gvnhne6f_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpldhlg8liga08k_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpldqconulnsb88_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpldsui47p71ms3_s[] = {NULL};
const gm_spec *const gm_tpldueenbh2sgd4_s[] = {NULL, NULL};
const gm_spec *const gm_tpldvbj2judb6g5_s[] = {NULL};
const gm_spec *const gm_tple75bobdc6q0g_s[] = {NULL, NULL};
const gm_spec *const gm_tple7l1inipu3bb_s[] = {NULL};
const gm_spec *const gm_tplf47ic67et8nk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplf48rihumtlpr_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplfmqnc0q3nc41_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplg7qqe6k170ko_s[] = {NULL, NULL};
const gm_spec *const gm_tplg7ta3eq2mntt_s[] = {NULL, NULL};
const gm_spec *const gm_tplgan4klju39em_s[] = {NULL};
const gm_spec *const gm_tplgi2upbkvrmlf_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplgp3qh1m090bm_s[] = {NULL};
const gm_spec *const gm_tplgqr018o660ue_s[] = {NULL};
const gm_spec *const gm_tplgvqtt867s0f6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplh7231rl9trm2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhc78l95r8lfq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhn9hprqs819d_s[] = {NULL};
const gm_spec *const gm_tplidb7upjrao3q_s[] = {NULL, NULL};
const gm_spec *const gm_tplidl0tsmrpak6_s[] = {NULL};
const gm_spec *const gm_tplif9lfomksqi9_s[] = {NULL};
const gm_spec *const gm_tplj59nljfnis09_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpljcgfng3gohsk_s[] = {NULL, NULL};
const gm_spec *const gm_tpljcso3h5g4o29_s[] = {NULL};
const gm_spec *const gm_tpljkecvj49gp71_s[] = {NULL, NULL};
const gm_spec *const gm_tpljtosegjj37da_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplk1keglepka61_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplk9e7d0kkflr5_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkun0h8smcrq9_s[] = {NULL};
const gm_spec *const gm_tpll598l7v772rm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpllihoeldkkkhv_s[] = {NULL};
const gm_spec *const gm_tpllinpkb0ktkcf_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplls606vhvqojp_s[] = {NULL};
const gm_spec *const gm_tplm3r2aiholmt8_s[] = {NULL, NULL};
const gm_spec *const gm_tplm7tetbq1snr9_s[] = {NULL, NULL};
const gm_spec *const gm_tplmdrqv39apuot_s[] = {NULL};
const gm_spec *const gm_tplmm8hld32929h_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}, NULL};
const gm_spec *const gm_tplmo7la5fccbum_s[] = {NULL};
const gm_spec *const gm_tplmrpf5m9qkka0_s[] = {NULL, NULL};
const gm_spec *const gm_tpln3pn1n1dh0up_s[] = {NULL};
const gm_spec *const gm_tpln4k7ltoriuv9_s[] = {NULL, NULL};
const gm_spec *const gm_tpln5ioe1q518f0_s[] = {NULL};
const gm_spec *const gm_tpln8gtl1e9t7j8_s[] = {NULL};
const gm_spec *const gm_tplnj647l00ku7g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplntci9ovg2hdj_s[] = {NULL};
const gm_spec *const gm_tplntk567ck43t8_s[] = {NULL};
const gm_spec *const gm_tplo12k9ajl5nes_s[] = {NULL, NULL};
const gm_spec *const gm_tploi209478dqb1_s[] = {NULL};
const gm_spec *const gm_tploui9f30uh460_s[] = {NULL};
const gm_spec *const gm_tplp5vf6lb9j092_s[] = {NULL, NULL};
const gm_spec *const gm_tplpa402pkgji4o_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplpe5hifub5ms7_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplpl5slbegbu93_s[] = {NULL};
const gm_spec *const gm_tplpntcuu1r3a58_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplqde06emotdbi_s[] = {NULL};
const gm_spec *const gm_tplqf2cda88og0i_s[] = {NULL, NULL};
const gm_spec *const gm_tplqn8qbim70q76_s[] = {NULL, NULL};
const gm_spec *const gm_tplrevi9h2gqsrg_s[] = {NULL};
const gm_spec *const gm_tplrh70572i8ko0_s[] = {NULL};
const gm_spec *const gm_tpls8vhh9grl4kc_s[] = {NULL, NULL};
const gm_spec *const gm_tplsf1c5t6qt3u3_s[] = {NULL};
const gm_spec *const gm_tplsf6r3t44km8l_s[] = {NULL, NULL};
const gm_spec *const gm_tplsgoark2bt8qs_s[] = {NULL};
const gm_spec *const gm_tplshk2l4vr6fa3_s[] = {NULL, NULL};
const gm_spec *const gm_tplso3hs27fd4l4_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplsrr2cfplv9ff_s[] = {&(gm_spec){32, 0, 0, 0, 1, 2, 4u, -1}};
const gm_spec *const gm_tplss5b4q9est2j_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplt1lu36t604pk_s[] = {NULL};
const gm_spec *const gm_tplt2f11tnnmi9m_s[] = {NULL};
const gm_spec *const gm_tpltbjeg9j1cop1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpltdbm1hrk9ig9_s[] = {NULL};
const gm_spec *const gm_tplts0sr46c58jl_s[] = {NULL};
const gm_spec *const gm_tplu3gnb6pu4f3h_s[] = {NULL, NULL};
const gm_spec *const gm_tplu49icuspir05_s[] = {NULL, NULL};
const gm_spec *const gm_tpluc8r0n3peqad_s[] = {NULL, NULL};
const gm_spec *const gm_tplum1i7fq87rvg_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplvfsvhglok6jj_s[] = {NULL};
const gm_spec *const gm_tplvtbp1lqj0h61_s[] = {NULL};
const gm_tmpl gm_tpl0eln6evo1vf9 = {1u, gm_tpl0eln6evo1vf9_p, gm_tpl0eln6evo1vf9_i, gm_tpl0eln6evo1vf9_s};
const gm_tmpl gm_tpl0lbbjeb2vhti = {1u, gm_tpl0lbbjeb2vhti_p, gm_tpl0lbbjeb2vhti_i, gm_tpl0lbbjeb2vhti_s};
const gm_tmpl gm_tpl0stjtt2gdn50 = {1u, gm_tpl0stjtt2gdn50_p, gm_tpl0stjtt2gdn50_i, gm_tpl0stjtt2gdn50_s};
const gm_tmpl gm_tpl0tr163o4bba1 = {3u, gm_tpl0tr163o4bba1_p, gm_tpl0tr163o4bba1_i, gm_tpl0tr163o4bba1_s};
const gm_tmpl gm_tpl17v0tkf1pke1 = {3u, gm_tpl17v0tkf1pke1_p, gm_tpl17v0tkf1pke1_i, gm_tpl17v0tkf1pke1_s};
const gm_tmpl gm_tpl19m2mv1u5l7n = {1u, gm_tpl19m2mv1u5l7n_p, gm_tpl19m2mv1u5l7n_i, gm_tpl19m2mv1u5l7n_s};
const gm_tmpl gm_tpl1b6i0i4ofgst = {3u, gm_tpl1b6i0i4ofgst_p, gm_tpl1b6i0i4ofgst_i, gm_tpl1b6i0i4ofgst_s};
const gm_tmpl gm_tpl1iblbr9u646o = {1u, gm_tpl1iblbr9u646o_p, gm_tpl1iblbr9u646o_i, gm_tpl1iblbr9u646o_s};
const gm_tmpl gm_tpl1jgrbdjt2sm3 = {1u, gm_tpl1jgrbdjt2sm3_p, gm_tpl1jgrbdjt2sm3_i, gm_tpl1jgrbdjt2sm3_s};
const gm_tmpl gm_tpl1u3j3qlmtjj2 = {3u, gm_tpl1u3j3qlmtjj2_p, gm_tpl1u3j3qlmtjj2_i, gm_tpl1u3j3qlmtjj2_s};
const gm_tmpl gm_tpl265m7jpg5oed = {1u, gm_tpl265m7jpg5oed_p, gm_tpl265m7jpg5oed_i, gm_tpl265m7jpg5oed_s};
const gm_tmpl gm_tpl2cg0ghfdkfbm = {3u, gm_tpl2cg0ghfdkfbm_p, gm_tpl2cg0ghfdkfbm_i, gm_tpl2cg0ghfdkfbm_s};
const gm_tmpl gm_tpl2n21e2pibb33 = {2u, gm_tpl2n21e2pibb33_p, gm_tpl2n21e2pibb33_i, gm_tpl2n21e2pibb33_s};
const gm_tmpl gm_tpl328oas8hh4jg = {2u, gm_tpl328oas8hh4jg_p, gm_tpl328oas8hh4jg_i, gm_tpl328oas8hh4jg_s};
const gm_tmpl gm_tpl3bdcsso3qmi0 = {3u, gm_tpl3bdcsso3qmi0_p, gm_tpl3bdcsso3qmi0_i, gm_tpl3bdcsso3qmi0_s};
const gm_tmpl gm_tpl3mo5h6o03fol = {3u, gm_tpl3mo5h6o03fol_p, gm_tpl3mo5h6o03fol_i, gm_tpl3mo5h6o03fol_s};
const gm_tmpl gm_tpl3t5edr01qp5c = {2u, gm_tpl3t5edr01qp5c_p, gm_tpl3t5edr01qp5c_i, gm_tpl3t5edr01qp5c_s};
const gm_tmpl gm_tpl44lhnt293q4f = {6u, gm_tpl44lhnt293q4f_p, gm_tpl44lhnt293q4f_i, gm_tpl44lhnt293q4f_s};
const gm_tmpl gm_tpl45q9srugpqts = {1u, gm_tpl45q9srugpqts_p, gm_tpl45q9srugpqts_i, gm_tpl45q9srugpqts_s};
const gm_tmpl gm_tpl4dq73nmettt5 = {1u, gm_tpl4dq73nmettt5_p, gm_tpl4dq73nmettt5_i, gm_tpl4dq73nmettt5_s};
const gm_tmpl gm_tpl4e4n6ul1t53g = {3u, gm_tpl4e4n6ul1t53g_p, gm_tpl4e4n6ul1t53g_i, gm_tpl4e4n6ul1t53g_s};
const gm_tmpl gm_tpl4gs3p00joms4 = {2u, gm_tpl4gs3p00joms4_p, gm_tpl4gs3p00joms4_i, gm_tpl4gs3p00joms4_s};
const gm_tmpl gm_tpl4r3nb3bvll23 = {1u, gm_tpl4r3nb3bvll23_p, gm_tpl4r3nb3bvll23_i, gm_tpl4r3nb3bvll23_s};
const gm_tmpl gm_tpl5cnv021ebod7 = {1u, gm_tpl5cnv021ebod7_p, gm_tpl5cnv021ebod7_i, gm_tpl5cnv021ebod7_s};
const gm_tmpl gm_tpl5lj49m6u83tb = {2u, gm_tpl5lj49m6u83tb_p, gm_tpl5lj49m6u83tb_i, gm_tpl5lj49m6u83tb_s};
const gm_tmpl gm_tpl61n2hscg0et2 = {3u, gm_tpl61n2hscg0et2_p, gm_tpl61n2hscg0et2_i, gm_tpl61n2hscg0et2_s};
const gm_tmpl gm_tpl64ltc7suc5qg = {2u, gm_tpl64ltc7suc5qg_p, gm_tpl64ltc7suc5qg_i, gm_tpl64ltc7suc5qg_s};
const gm_tmpl gm_tpl65jqebqot15g = {3u, gm_tpl65jqebqot15g_p, gm_tpl65jqebqot15g_i, gm_tpl65jqebqot15g_s};
const gm_tmpl gm_tpl679meuua0qeo = {1u, gm_tpl679meuua0qeo_p, gm_tpl679meuua0qeo_i, gm_tpl679meuua0qeo_s};
const gm_tmpl gm_tpl6e64glr8mpiv = {3u, gm_tpl6e64glr8mpiv_p, gm_tpl6e64glr8mpiv_i, gm_tpl6e64glr8mpiv_s};
const gm_tmpl gm_tpl6f612gert49l = {1u, gm_tpl6f612gert49l_p, gm_tpl6f612gert49l_i, gm_tpl6f612gert49l_s};
const gm_tmpl gm_tpl6ih523lg42o0 = {2u, gm_tpl6ih523lg42o0_p, gm_tpl6ih523lg42o0_i, gm_tpl6ih523lg42o0_s};
const gm_tmpl gm_tpl6vfpiq020ehi = {2u, gm_tpl6vfpiq020ehi_p, gm_tpl6vfpiq020ehi_i, gm_tpl6vfpiq020ehi_s};
const gm_tmpl gm_tpl729pobd112ab = {5u, gm_tpl729pobd112ab_p, gm_tpl729pobd112ab_i, gm_tpl729pobd112ab_s};
const gm_tmpl gm_tpl75d11no80fsi = {2u, gm_tpl75d11no80fsi_p, gm_tpl75d11no80fsi_i, gm_tpl75d11no80fsi_s};
const gm_tmpl gm_tpl79dl5q8ggblg = {1u, gm_tpl79dl5q8ggblg_p, gm_tpl79dl5q8ggblg_i, gm_tpl79dl5q8ggblg_s};
const gm_tmpl gm_tpl7eeir95ujdvn = {1u, gm_tpl7eeir95ujdvn_p, gm_tpl7eeir95ujdvn_i, gm_tpl7eeir95ujdvn_s};
const gm_tmpl gm_tpl82jcbmk7trf0 = {1u, gm_tpl82jcbmk7trf0_p, gm_tpl82jcbmk7trf0_i, gm_tpl82jcbmk7trf0_s};
const gm_tmpl gm_tpl84h7350ko1q9 = {1u, gm_tpl84h7350ko1q9_p, gm_tpl84h7350ko1q9_i, gm_tpl84h7350ko1q9_s};
const gm_tmpl gm_tpl8iuhrj726dhf = {1u, gm_tpl8iuhrj726dhf_p, gm_tpl8iuhrj726dhf_i, gm_tpl8iuhrj726dhf_s};
const gm_tmpl gm_tpl9225uv77leci = {1u, gm_tpl9225uv77leci_p, gm_tpl9225uv77leci_i, gm_tpl9225uv77leci_s};
const gm_tmpl gm_tpl98etevndg0cj = {1u, gm_tpl98etevndg0cj_p, gm_tpl98etevndg0cj_i, gm_tpl98etevndg0cj_s};
const gm_tmpl gm_tpl9d5e93nnc8t1 = {1u, gm_tpl9d5e93nnc8t1_p, gm_tpl9d5e93nnc8t1_i, gm_tpl9d5e93nnc8t1_s};
const gm_tmpl gm_tpl9d622ubds6jn = {1u, gm_tpl9d622ubds6jn_p, gm_tpl9d622ubds6jn_i, gm_tpl9d622ubds6jn_s};
const gm_tmpl gm_tpl9fvss98clvrp = {1u, gm_tpl9fvss98clvrp_p, gm_tpl9fvss98clvrp_i, gm_tpl9fvss98clvrp_s};
const gm_tmpl gm_tpl9rm8d4b25q2c = {1u, gm_tpl9rm8d4b25q2c_p, gm_tpl9rm8d4b25q2c_i, gm_tpl9rm8d4b25q2c_s};
const gm_tmpl gm_tpl9v7lb7n4a602 = {2u, gm_tpl9v7lb7n4a602_p, gm_tpl9v7lb7n4a602_i, gm_tpl9v7lb7n4a602_s};
const gm_tmpl gm_tplacb81m1n6g9e = {2u, gm_tplacb81m1n6g9e_p, gm_tplacb81m1n6g9e_i, gm_tplacb81m1n6g9e_s};
const gm_tmpl gm_tplae28pp9b49u1 = {1u, gm_tplae28pp9b49u1_p, gm_tplae28pp9b49u1_i, gm_tplae28pp9b49u1_s};
const gm_tmpl gm_tplaggdk85jgg2m = {2u, gm_tplaggdk85jgg2m_p, gm_tplaggdk85jgg2m_i, gm_tplaggdk85jgg2m_s};
const gm_tmpl gm_tplak7vr9q0b05e = {1u, gm_tplak7vr9q0b05e_p, gm_tplak7vr9q0b05e_i, gm_tplak7vr9q0b05e_s};
const gm_tmpl gm_tplaoelja80vfud = {6u, gm_tplaoelja80vfud_p, gm_tplaoelja80vfud_i, gm_tplaoelja80vfud_s};
const gm_tmpl gm_tplaqje7ooa5hcl = {1u, gm_tplaqje7ooa5hcl_p, gm_tplaqje7ooa5hcl_i, gm_tplaqje7ooa5hcl_s};
const gm_tmpl gm_tplb5ldvki5nntc = {3u, gm_tplb5ldvki5nntc_p, gm_tplb5ldvki5nntc_i, gm_tplb5ldvki5nntc_s};
const gm_tmpl gm_tplb86t2p96msdt = {2u, gm_tplb86t2p96msdt_p, gm_tplb86t2p96msdt_i, gm_tplb86t2p96msdt_s};
const gm_tmpl gm_tplb9surs05k5po = {2u, gm_tplb9surs05k5po_p, gm_tplb9surs05k5po_i, gm_tplb9surs05k5po_s};
const gm_tmpl gm_tplbppmjhpd8ol0 = {1u, gm_tplbppmjhpd8ol0_p, gm_tplbppmjhpd8ol0_i, gm_tplbppmjhpd8ol0_s};
const gm_tmpl gm_tplc9nrcb798jhl = {3u, gm_tplc9nrcb798jhl_p, gm_tplc9nrcb798jhl_i, gm_tplc9nrcb798jhl_s};
const gm_tmpl gm_tplcb5rgmp3lpr2 = {1u, gm_tplcb5rgmp3lpr2_p, gm_tplcb5rgmp3lpr2_i, gm_tplcb5rgmp3lpr2_s};
const gm_tmpl gm_tplcd4gbvjrie6h = {1u, gm_tplcd4gbvjrie6h_p, gm_tplcd4gbvjrie6h_i, gm_tplcd4gbvjrie6h_s};
const gm_tmpl gm_tplcds5gqa95rss = {2u, gm_tplcds5gqa95rss_p, gm_tplcds5gqa95rss_i, gm_tplcds5gqa95rss_s};
const gm_tmpl gm_tplcnvlhj00qs0h = {1u, gm_tplcnvlhj00qs0h_p, gm_tplcnvlhj00qs0h_i, gm_tplcnvlhj00qs0h_s};
const gm_tmpl gm_tplcoet0p57pg4s = {5u, gm_tplcoet0p57pg4s_p, gm_tplcoet0p57pg4s_i, gm_tplcoet0p57pg4s_s};
const gm_tmpl gm_tpld3o5iqghffqq = {2u, gm_tpld3o5iqghffqq_p, gm_tpld3o5iqghffqq_i, gm_tpld3o5iqghffqq_s};
const gm_tmpl gm_tpld611fjclu2tb = {2u, gm_tpld611fjclu2tb_p, gm_tpld611fjclu2tb_i, gm_tpld611fjclu2tb_s};
const gm_tmpl gm_tple4r1aumd134l = {1u, gm_tple4r1aumd134l_p, gm_tple4r1aumd134l_i, gm_tple4r1aumd134l_s};
const gm_tmpl gm_tplenn999tbc1l8 = {3u, gm_tplenn999tbc1l8_p, gm_tplenn999tbc1l8_i, gm_tplenn999tbc1l8_s};
const gm_tmpl gm_tplenpf051q0m4n = {2u, gm_tplenpf051q0m4n_p, gm_tplenpf051q0m4n_i, gm_tplenpf051q0m4n_s};
const gm_tmpl gm_tplf3en286s8fa5 = {1u, gm_tplf3en286s8fa5_p, gm_tplf3en286s8fa5_i, gm_tplf3en286s8fa5_s};
const gm_tmpl gm_tplfe53mjoakni4 = {1u, gm_tplfe53mjoakni4_p, gm_tplfe53mjoakni4_i, gm_tplfe53mjoakni4_s};
const gm_tmpl gm_tplff85tslj1ph5 = {1u, gm_tplff85tslj1ph5_p, gm_tplff85tslj1ph5_i, gm_tplff85tslj1ph5_s};
const gm_tmpl gm_tplfqr816g9de0k = {3u, gm_tplfqr816g9de0k_p, gm_tplfqr816g9de0k_i, gm_tplfqr816g9de0k_s};
const gm_tmpl gm_tplfvnhs8b2ssfd = {2u, gm_tplfvnhs8b2ssfd_p, gm_tplfvnhs8b2ssfd_i, gm_tplfvnhs8b2ssfd_s};
const gm_tmpl gm_tplg24lfmv0pffq = {2u, gm_tplg24lfmv0pffq_p, gm_tplg24lfmv0pffq_i, gm_tplg24lfmv0pffq_s};
const gm_tmpl gm_tplg7ocbg8djuig = {1u, gm_tplg7ocbg8djuig_p, gm_tplg7ocbg8djuig_i, gm_tplg7ocbg8djuig_s};
const gm_tmpl gm_tplge7tbn4tc243 = {1u, gm_tplge7tbn4tc243_p, gm_tplge7tbn4tc243_i, gm_tplge7tbn4tc243_s};
const gm_tmpl gm_tplggnuionimjk9 = {2u, gm_tplggnuionimjk9_p, gm_tplggnuionimjk9_i, gm_tplggnuionimjk9_s};
const gm_tmpl gm_tplgldsm5csp2ge = {1u, gm_tplgldsm5csp2ge_p, gm_tplgldsm5csp2ge_i, gm_tplgldsm5csp2ge_s};
const gm_tmpl gm_tplgrl6a3b983mi = {5u, gm_tplgrl6a3b983mi_p, gm_tplgrl6a3b983mi_i, gm_tplgrl6a3b983mi_s};
const gm_tmpl gm_tplhojm4dgu514i = {5u, gm_tplhojm4dgu514i_p, gm_tplhojm4dgu514i_i, gm_tplhojm4dgu514i_s};
const gm_tmpl gm_tplhtkhdjclkudk = {2u, gm_tplhtkhdjclkudk_p, gm_tplhtkhdjclkudk_i, gm_tplhtkhdjclkudk_s};
const gm_tmpl gm_tpli2ivqo4qj5ok = {3u, gm_tpli2ivqo4qj5ok_p, gm_tpli2ivqo4qj5ok_i, gm_tpli2ivqo4qj5ok_s};
const gm_tmpl gm_tplibsdn3f4sfh0 = {1u, gm_tplibsdn3f4sfh0_p, gm_tplibsdn3f4sfh0_i, gm_tplibsdn3f4sfh0_s};
const gm_tmpl gm_tpljbuiab632ij7 = {3u, gm_tpljbuiab632ij7_p, gm_tpljbuiab632ij7_i, gm_tpljbuiab632ij7_s};
const gm_tmpl gm_tpljkecvj49gp71 = {2u, gm_tpljkecvj49gp71_p, gm_tpljkecvj49gp71_i, gm_tpljkecvj49gp71_s};
const gm_tmpl gm_tpljtaapes6rh2u = {2u, gm_tpljtaapes6rh2u_p, gm_tpljtaapes6rh2u_i, gm_tpljtaapes6rh2u_s};
const gm_tmpl gm_tpljtd2ora02kne = {2u, gm_tpljtd2ora02kne_p, gm_tpljtd2ora02kne_i, gm_tpljtd2ora02kne_s};
const gm_tmpl gm_tplk34ojqiaho84 = {1u, gm_tplk34ojqiaho84_p, gm_tplk34ojqiaho84_i, gm_tplk34ojqiaho84_s};
const gm_tmpl gm_tplk7f3hoqrengc = {1u, gm_tplk7f3hoqrengc_p, gm_tplk7f3hoqrengc_i, gm_tplk7f3hoqrengc_s};
const gm_tmpl gm_tplk7hjamhd5jcl = {3u, gm_tplk7hjamhd5jcl_p, gm_tplk7hjamhd5jcl_i, gm_tplk7hjamhd5jcl_s};
const gm_tmpl gm_tplka8uag807gql = {6u, gm_tplka8uag807gql_p, gm_tplka8uag807gql_i, gm_tplka8uag807gql_s};
const gm_tmpl gm_tplkjh7li83dd9g = {3u, gm_tplkjh7li83dd9g_p, gm_tplkjh7li83dd9g_i, gm_tplkjh7li83dd9g_s};
const gm_tmpl gm_tplkqb8bq1vg3ka = {3u, gm_tplkqb8bq1vg3ka_p, gm_tplkqb8bq1vg3ka_i, gm_tplkqb8bq1vg3ka_s};
const gm_tmpl gm_tplkrvsk434n0j1 = {2u, gm_tplkrvsk434n0j1_p, gm_tplkrvsk434n0j1_i, gm_tplkrvsk434n0j1_s};
const gm_tmpl gm_tpllaurt6qemv8q = {1u, gm_tpllaurt6qemv8q_p, gm_tpllaurt6qemv8q_i, gm_tpllaurt6qemv8q_s};
const gm_tmpl gm_tpllcp8fo2sqc1r = {2u, gm_tpllcp8fo2sqc1r_p, gm_tpllcp8fo2sqc1r_i, gm_tpllcp8fo2sqc1r_s};
const gm_tmpl gm_tplm3a458dq976v = {1u, gm_tplm3a458dq976v_p, gm_tplm3a458dq976v_i, gm_tplm3a458dq976v_s};
const gm_tmpl gm_tplmekan10d5buf = {1u, gm_tplmekan10d5buf_p, gm_tplmekan10d5buf_i, gm_tplmekan10d5buf_s};
const gm_tmpl gm_tplnmufhmou1ie5 = {1u, gm_tplnmufhmou1ie5_p, gm_tplnmufhmou1ie5_i, gm_tplnmufhmou1ie5_s};
const gm_tmpl gm_tplnndmi09f8nur = {1u, gm_tplnndmi09f8nur_p, gm_tplnndmi09f8nur_i, gm_tplnndmi09f8nur_s};
const gm_tmpl gm_tplo12j44trajdm = {1u, gm_tplo12j44trajdm_p, gm_tplo12j44trajdm_i, gm_tplo12j44trajdm_s};
const gm_tmpl gm_tplodlbfsp8tfu3 = {6u, gm_tplodlbfsp8tfu3_p, gm_tplodlbfsp8tfu3_i, gm_tplodlbfsp8tfu3_s};
const gm_tmpl gm_tplos5garngkrde = {2u, gm_tplos5garngkrde_p, gm_tplos5garngkrde_i, gm_tplos5garngkrde_s};
const gm_tmpl gm_tplot35igvpc5og = {2u, gm_tplot35igvpc5og_p, gm_tplot35igvpc5og_i, gm_tplot35igvpc5og_s};
const gm_tmpl gm_tplp3856qa72vhf = {2u, gm_tplp3856qa72vhf_p, gm_tplp3856qa72vhf_i, gm_tplp3856qa72vhf_s};
const gm_tmpl gm_tplpl5slbegbu93 = {1u, gm_tplpl5slbegbu93_p, gm_tplpl5slbegbu93_i, gm_tplpl5slbegbu93_s};
const gm_tmpl gm_tplpsmnsqmt7n3e = {1u, gm_tplpsmnsqmt7n3e_p, gm_tplpsmnsqmt7n3e_i, gm_tplpsmnsqmt7n3e_s};
const gm_tmpl gm_tplqg96fkttb2pf = {1u, gm_tplqg96fkttb2pf_p, gm_tplqg96fkttb2pf_i, gm_tplqg96fkttb2pf_s};
const gm_tmpl gm_tplqn8qbim70q76 = {2u, gm_tplqn8qbim70q76_p, gm_tplqn8qbim70q76_i, gm_tplqn8qbim70q76_s};
const gm_tmpl gm_tplqnau1elkkogs = {2u, gm_tplqnau1elkkogs_p, gm_tplqnau1elkkogs_i, gm_tplqnau1elkkogs_s};
const gm_tmpl gm_tplqrq50fficqgg = {2u, gm_tplqrq50fficqgg_p, gm_tplqrq50fficqgg_i, gm_tplqrq50fficqgg_s};
const gm_tmpl gm_tplr56bnbeufpod = {2u, gm_tplr56bnbeufpod_p, gm_tplr56bnbeufpod_i, gm_tplr56bnbeufpod_s};
const gm_tmpl gm_tplr5guiqmg1mn9 = {3u, gm_tplr5guiqmg1mn9_p, gm_tplr5guiqmg1mn9_i, gm_tplr5guiqmg1mn9_s};
const gm_tmpl gm_tplrevi9h2gqsrg = {1u, gm_tplrevi9h2gqsrg_p, gm_tplrevi9h2gqsrg_i, gm_tplrevi9h2gqsrg_s};
const gm_tmpl gm_tplrgtnfea81qcj = {6u, gm_tplrgtnfea81qcj_p, gm_tplrgtnfea81qcj_i, gm_tplrgtnfea81qcj_s};
const gm_tmpl gm_tplrlqq48dtu7p5 = {1u, gm_tplrlqq48dtu7p5_p, gm_tplrlqq48dtu7p5_i, gm_tplrlqq48dtu7p5_s};
const gm_tmpl gm_tplrodjuj3fgmsa = {2u, gm_tplrodjuj3fgmsa_p, gm_tplrodjuj3fgmsa_i, gm_tplrodjuj3fgmsa_s};
const gm_tmpl gm_tplrsdjn4cifhr9 = {1u, gm_tplrsdjn4cifhr9_p, gm_tplrsdjn4cifhr9_i, gm_tplrsdjn4cifhr9_s};
const gm_tmpl gm_tpls77qni9k09vc = {1u, gm_tpls77qni9k09vc_p, gm_tpls77qni9k09vc_i, gm_tpls77qni9k09vc_s};
const gm_tmpl gm_tplseoa473k1gbu = {1u, gm_tplseoa473k1gbu_p, gm_tplseoa473k1gbu_i, gm_tplseoa473k1gbu_s};
const gm_tmpl gm_tplshk2l4vr6fa3 = {2u, gm_tplshk2l4vr6fa3_p, gm_tplshk2l4vr6fa3_i, gm_tplshk2l4vr6fa3_s};
const gm_tmpl gm_tplsk9b8o9jgshf = {3u, gm_tplsk9b8o9jgshf_p, gm_tplsk9b8o9jgshf_i, gm_tplsk9b8o9jgshf_s};
const gm_tmpl gm_tplsrms2036pbmr = {2u, gm_tplsrms2036pbmr_p, gm_tplsrms2036pbmr_i, gm_tplsrms2036pbmr_s};
const gm_tmpl gm_tpltc341vi3mg7c = {1u, gm_tpltc341vi3mg7c_p, gm_tpltc341vi3mg7c_i, gm_tpltc341vi3mg7c_s};
const gm_tmpl gm_tpltd6qpgnq21q3 = {1u, gm_tpltd6qpgnq21q3_p, gm_tpltd6qpgnq21q3_i, gm_tpltd6qpgnq21q3_s};
const gm_tmpl gm_tplttoavo0o7ugf = {4u, gm_tplttoavo0o7ugf_p, gm_tplttoavo0o7ugf_i, gm_tplttoavo0o7ugf_s};
const gm_tmpl gm_tplu58b6rd4mq28 = {4u, gm_tplu58b6rd4mq28_p, gm_tplu58b6rd4mq28_i, gm_tplu58b6rd4mq28_s};
const gm_tmpl gm_tpluc9sbr66n218 = {3u, gm_tpluc9sbr66n218_p, gm_tpluc9sbr66n218_i, gm_tpluc9sbr66n218_s};
const gm_tmpl gm_tplucd2r10hh63v = {2u, gm_tplucd2r10hh63v_p, gm_tplucd2r10hh63v_i, gm_tplucd2r10hh63v_s};
const gm_tmpl gm_tplugrpoiqe5r59 = {1u, gm_tplugrpoiqe5r59_p, gm_tplugrpoiqe5r59_i, gm_tplugrpoiqe5r59_s};
const gm_tmpl gm_tpluhfd3hvppdji = {2u, gm_tpluhfd3hvppdji_p, gm_tpluhfd3hvppdji_i, gm_tpluhfd3hvppdji_s};
const gm_tmpl gm_tplujib2v17rmil = {3u, gm_tplujib2v17rmil_p, gm_tplujib2v17rmil_i, gm_tplujib2v17rmil_s};
const gm_tmpl gm_tplun02iesa1r5k = {1u, gm_tplun02iesa1r5k_p, gm_tplun02iesa1r5k_i, gm_tplun02iesa1r5k_s};
const gm_tmpl gm_tpluoji9akrnj9c = {3u, gm_tpluoji9akrnj9c_p, gm_tpluoji9akrnj9c_i, gm_tpluoji9akrnj9c_s};
const gm_tmpl gm_tplv2usruqglqv9 = {2u, gm_tplv2usruqglqv9_p, gm_tplv2usruqglqv9_i, gm_tplv2usruqglqv9_s};
const gm_tmpl gm_tplvajlmotjd2qr = {2u, gm_tplvajlmotjd2qr_p, gm_tplvajlmotjd2qr_i, gm_tplvajlmotjd2qr_s};
const gm_tmpl gm_tplvdft4iatcp17 = {1u, gm_tplvdft4iatcp17_p, gm_tplvdft4iatcp17_i, gm_tplvdft4iatcp17_s};
const gm_tmpl gm_tplvftnuchaenfj = {1u, gm_tplvftnuchaenfj_p, gm_tplvftnuchaenfj_i, gm_tplvftnuchaenfj_s};
const gm_tmpl gm_tplviqo6u6r0sr3 = {2u, gm_tplviqo6u6r0sr3_p, gm_tplviqo6u6r0sr3_i, gm_tplviqo6u6r0sr3_s};
const gm_tmpl gm_tplvj2lddfm3egc = {2u, gm_tplvj2lddfm3egc_p, gm_tplvj2lddfm3egc_i, gm_tplvj2lddfm3egc_s};
const gm_tmpl gm_tplvkvnlb2orh55 = {3u, gm_tplvkvnlb2orh55_p, gm_tplvkvnlb2orh55_i, gm_tplvkvnlb2orh55_s};
const gm_tmpl gm_tplvpjd91cp2l7g = {2u, gm_tplvpjd91cp2l7g_p, gm_tplvpjd91cp2l7g_i, gm_tplvpjd91cp2l7g_s};
const gm_tmpl_piece gm_tpl00b67aeoiuop_p[] = {{gm_s03c24qg7i06q, 12}, {gm_s8abg3vemofr6, 3}, {gm_s209nrdd09rdp, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl02lckpq8ae01_p[] = {{gm_siamquc19uikr, 1}, {gm_smq782v21t8v5, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0ouup31b2m3a_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_sqtdrs7a8a9fj, 4}, {gm_sjdmecn43mg7g, 4}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl0scna75sco5f_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sgc7crh43q9tj, 5}, {gm_soq0ecbboa994, 20}};
const gm_tmpl_piece gm_tpl16elqfq3d1nr_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_s52jn4s18md6n, 15}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_snkldl7hr4htt, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl1c419vqpem2n_p[] = {{gm_s4cm3nbv0nhtk, 20}, {gm_sl2gfi3ik4b1u, 10}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl1in0d1s2ofai_p[] = {{gm_s9a28ms15lm3j, 6}, {gm_s72c6fd4d79tp, 12}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl20lquokhrvrc_p[] = {{gm_snatliogg065v, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2aofg9dsfuds_p[] = {{gm_s26cjdp185rsj, 15}, {gm_s1asl1e1tvb0k, 1}, {gm_scm3afv9qr78v, 4}};
const gm_tmpl_piece gm_tpl2od99j0nh2ah_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_s4otfbu8ml1qq, 6}};
const gm_tmpl_piece gm_tpl313mu5t4735i_p[] = {{gm_sp6oikjubf9mg, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl32o7ct8vibbi_p[] = {{gm_so9fi6r28770a, 2}, {gm_spgd6qbgum6c8, 24}};
const gm_tmpl_piece gm_tpl3lpe5kp3g9ir_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_spr959sr1jhja, 4}};
const gm_tmpl_piece gm_tpl3m6tjsa4flq8_p[] = {{gm_s32blj9c3tc60, 10}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl3q3m44l3pqqn_p[] = {{gm_scd25kom6sdt8, 33}, {gm_sq32stff79ol1, 21}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl409di1gnsfit_p[] = {{gm_s65pat8dude50, 5}, {gm_svnpflkpvd513, 4}, {gm_s6mdrbgb4t376, 11}};
const gm_tmpl_piece gm_tpl43ga74tkr85q_p[] = {{gm_suro6ues1f2m7, 46}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl44b660pgg1c8_p[] = {{gm_scbrbhepkh2rj, 24}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl4dkmnviaa508_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl4n3cnfr6vo96_p[] = {{gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4phv0vr9as7f_p[] = {{gm_spfleivdeduud, 3}, {gm_sm3pe8sptk65k, 23}, {gm_s7ni4ei2275l9, 12}};
const gm_tmpl_piece gm_tpl4sdckuvlf4dl_p[] = {{gm_std7upetcqgjg, 40}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl51qtie2a1sci_p[] = {{gm_sr0eglvffdcak, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5bktimg3r1ni_p[] = {{gm_s4voqjf3cfb19, 95}, {gm_s2q18esn6v4q4, 16}};
const gm_tmpl_piece gm_tpl5m2t8us2v800_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s6cchf3tcs9e4, 20}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5q9oi9aqgs43_p[] = {{gm_s7ifmhl5viqvs, 9}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5utcgga3g5km_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smbbaf3n1gml2, 7}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl60i3afd6fgrq_p[] = {{gm_sg8ojjtakanaa, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl65jqebqot15g_p[] = {{gm_som0q53jqvjh3, 4}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl679meuua0qeo_p[] = {{gm_sjl5suq6gkeii, 6}, {gm_s2u5posfkbgnq, 1}};
const gm_tmpl_piece gm_tpl68oh02lfq7s5_p[] = {{gm_stehckgkel3je, 58}, {gm_sidiiakhbvqqi, 8}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl6bbk9j7tkvf7_p[] = {{gm_seqct31gk1mcv, 6}, {gm_st0gojv6qbcuo, 31}, {gm_svu1o794sairm, 18}, {gm_sg5gdnrith2i6, 2}, {gm_spnr89edksdqp, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl6cs6ch4uvrua_p[] = {{gm_srm32inqe4h6s, 9}, {gm_s3p0rbs9hc3lg, 1}};
const gm_tmpl_piece gm_tpl6hqg4qptvadc_p[] = {{gm_srn86a84qh2td, 54}, {gm_sr9i7j9bpmaec, 10}};
const gm_tmpl_piece gm_tpl6ilgcn878l74_p[] = {{gm_s8i44sm1b77f2, 120}, {gm_sk1gl0oknml68, 17}, {gm_su4j8ek23cevi, 50}};
const gm_tmpl_piece gm_tpl6itong91gv3f_p[] = {{gm_sljor9gn53lam, 12}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6sma3t7grktc_p[] = {{gm_slesu34uaqc84, 36}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl77gpruiccsl2_p[] = {{gm_s8a33u6s5sjkv, 19}, {gm_sddghgsivu6pc, 16}};
const gm_tmpl_piece gm_tpl77hog51tnj6o_p[] = {{gm_sg46oe1nh64ub, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7cdu91hhs7rd_p[] = {{gm_s0hpps7km4n5p, 8}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl7pm1mtuteh6j_p[] = {{gm_smbbaf3n1gml2, 7}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl84s3o9ou695u_p[] = {{gm_sjb8gf8n3vsft, 41}, {gm_sh80f3uu4sbhj, 20}};
const gm_tmpl_piece gm_tpl8ae67mo1s6nt_p[] = {{gm_srs1vrn2uaams, 1}};
const gm_tmpl_piece gm_tpl8c0nr5c8mas7_p[] = {{gm_soqhm2vmt2g9o, 20}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl8mdj3nc4lpjv_p[] = {{gm_s6gnskloov1dv, 14}, {gm_s03itq0fotubb, 13}};
const gm_tmpl_piece gm_tpl8nvimfep33sn_p[] = {{gm_spmv5l6cklh5d, 17}, {gm_snvncjka7ph6m, 6}, {gm_s8bhtqu29n7b4, 38}};
const gm_tmpl_piece gm_tpl9qg0hlqqke7e_p[] = {{gm_skolmnfc0ccbd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9rp34se77v4o_p[] = {{gm_sp1cp5r33mer0, 13}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpla0ldfomuin4r_p[] = {{gm_smdet9tftopqs, 13}, {gm_s24s9g8r9gc0v, 6}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpla15qb3qedeuc_p[] = {{gm_sks4g7rc6a1af, 15}, {gm_slm25hfg2udo4, 7}};
const gm_tmpl_piece gm_tpla67mmq1id2h3_p[] = {{gm_ss3tu1f38tkcj, 5}, {gm_s0kc1hjsjf2hu, 10}, {gm_s3p0rbs9hc3lg, 1}, {gm_sao4mumvadoct, 3}, {gm_smooaouqmm8dj, 1}, {gm_sd28nb0n7lqmc, 12}, {gm_sjcm18p35o9rq, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplalu8vhij0mma_p[] = {{gm_srof610t1er1p, 25}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tplanqv6irfvtut_p[] = {{gm_so9fi6r28770a, 2}, {gm_sq6v0u0m2nfv8, 22}, {gm_sueo2nge7h013, 13}, {gm_ss8vfi8kj31rc, 5}};
const gm_tmpl_piece gm_tplauovau02a1mp_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sbmip2b8id5kt, 3}, {gm_sa66bmdtvuttp, 33}, {gm_s9mgt1mkhtf42, 5}, {gm_spnr89edksdqp, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s7f5nb5ejt9b5, 7}};
const gm_tmpl_piece gm_tplba0kefu5gu2c_p[] = {{gm_s4a4j4epvkeso, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbfelm46ug3ld_p[] = {{gm_sa0e1uvamqopv, 27}, {gm_str717877u0ac, 69}};
const gm_tmpl_piece gm_tplbulo51k20om4_p[] = {{gm_slmeqnp27emg7, 8}, {gm_slnqcu8l15gll, 11}, {gm_sa8gjfvck9d40, 29}, {gm_sc2tqolbo0u3i, 31}, {gm_sj4nhb5mobdan, 36}, {gm_sa16a135q4am6, 12}, {gm_sl7pe4skltkbu, 8}, {gm_s31g9ftlb6lgj, 10}, {gm_saempncqkf91r, 2}};
const gm_tmpl_piece gm_tplc2ekf83ggtj3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s25tpihkedo40, 11}, {gm_si416c0mdacrd, 4}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplc9nrcb798jhl_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcaav01djo2md_p[] = {{gm_s7u3qhd03rfo3, 16}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplceemmmm7iuq6_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s33h2lce46bnm, 8}, {gm_sq9ir3ha51jdh, 23}};
const gm_tmpl_piece gm_tplcktokqd7n6fo_p[] = {{gm_sdtjbut83s1a1, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcouqld11oeil_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_san7he7q20qtj, 6}};
const gm_tmpl_piece gm_tplcssa18c20t1h_p[] = {{gm_svsm5u96riots, 17}, {gm_sqvn1en6c2n9e, 31}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpld7c5g4bvnev2_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_strgd2gv69pbj, 17}, {gm_s8abg3vemofr6, 3}, {gm_soagla4mogslf, 7}, {gm_s3e9133b3pasn, 2}, {gm_sdod3eg1hkfc3, 7}, {gm_s2ndavmvvcoki, 7}, {gm_s6crgcpmbnbjd, 10}};
const gm_tmpl_piece gm_tpldp3bk13rlc44_p[] = {{gm_sj2if4k4r1jer, 7}, {gm_snikqaq1mfe0u, 28}};
const gm_tmpl_piece gm_tpldrcjvgmk3ig3_p[] = {{gm_stfg6elt037dh, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldsui47p71ms3_p[] = {{gm_sjmqausipumva, 25}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tple0332mlih7si_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sive7ce5krqer, 17}};
const gm_tmpl_piece gm_tple41tg2t64d1i_p[] = {{gm_somhu4vltiil1, 3}, {gm_sfpdckbabsquc, 17}, {gm_sjef42qppvao3, 4}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplevafblg3gmq9_p[] = {{gm_som0q53jqvjh3, 4}, {gm_srb0ps8mir4li, 8}, {gm_s31ag3l5et116, 13}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplf1r4lr6ofdql_p[] = {{gm_s92hgp9htn7k0, 20}, {gm_st0caaee167rh, 23}, {gm_sr1l176jjo6jp, 4}};
const gm_tmpl_piece gm_tplf96v1giopohr_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_saernrvgg12g8, 37}};
const gm_tmpl_piece gm_tplg0lh6vujmm6o_p[] = {{gm_s5s1m7053mh3n, 7}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplg0rms0t7302m_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s5sdmhb4570qm, 19}};
const gm_tmpl_piece gm_tplgavllsav46n0_p[] = {{gm_s12khqa42i680, 28}, {gm_sjfrmur8rvp24, 33}};
const gm_tmpl_piece gm_tplgt8u7d5aku5b_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s9b7nekk74u38, 2}, {gm_sb54ui2amic32, 1}};
const gm_tmpl_piece gm_tplh0qrll9idrlf_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_srd2ukct5o1qh, 5}, {gm_sahim4484f9l7, 2}};
const gm_tmpl_piece gm_tplhakpdnmel75a_p[] = {{gm_sk1r7pi2u5lgg, 6}, {gm_ssv5povjldd7c, 2}};
const gm_tmpl_piece gm_tplhde3h0j19bik_p[] = {{gm_ske208t9o48ss, 73}, {gm_s0m0qaokk51g0, 3}, {gm_s0eqj4lpigq5t, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhl4q6p2b5f92_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sd4sd2h1n94bh, 6}};
const gm_tmpl_piece gm_tplhpkbpbdl6lee_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sp20qfi70dn0k, 32}};
const gm_tmpl_piece gm_tplhrqv5p3pfbh5_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s1t9ao79ferut, 21}, {gm_sbe9uv194cpmc, 15}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplhs7ofk4c8qgg_p[] = {{gm_sdgdb59na1854, 22}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplhu7i2tvvfh15_p[] = {{gm_s48iukd74s6c6, 21}, {gm_sk754mj3p1el6, 1}, {gm_s1d673tn03i3r, 4}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplj0t0s73b2v4j_p[] = {{gm_sk4o1ubsubhl4, 55}, {gm_s12b39d0rgdtc, 55}};
const gm_tmpl_piece gm_tpljcgfng3gohsk_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s3thrieq7sddl, 22}, {gm_stadskj9k22h7, 29}};
const gm_tmpl_piece gm_tpljkde9cibn2er_p[] = {{gm_sh40na9qbga3l, 1}, {gm_sg5gdnrith2i6, 2}, {gm_s2cuflhqkkuaq, 1}};
const gm_tmpl_piece gm_tpljp04bm7luf3o_p[] = {{gm_sdhlphf1ucpbo, 17}, {gm_sg5gdnrith2i6, 2}, {gm_s8tkcvj979r0i, 11}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplka8uag807gql_p[] = {{gm_s0sgp82v8se7l, 10}, {gm_sjf6sle93kf3b, 17}, {gm_shtrdthev5fjn, 13}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sokol7c4qt12p, 5}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplkd4irlmplk3e_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sq1mn6f7h111r, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpll6ilme09pr0p_p[] = {{gm_ssr91slt3ah1c, 10}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpllbu1ke0v3v7a_p[] = {{gm_soih9c32vea8r, 5}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllktsmjqc70bb_p[] = {{gm_sh4tv9otnj248, 37}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllsaus03ne167_p[] = {{gm_s418vrbemh247, 48}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplmiqlr2bu75gm_p[] = {{gm_svsbh0404ivr6, 5}, {gm_s5ed1f66u9mdp, 27}};
const gm_tmpl_piece gm_tplmj3d4h2pi7q3_p[] = {{gm_sldd44oagbb0a, 9}, {gm_s68voc4rs92m2, 14}, {gm_shcu73rsj445k, 12}, {gm_s8krlr0c92m1s, 14}, {gm_sqebj59le8thb, 8}};
const gm_tmpl_piece gm_tplnh359qrng71h_p[] = {{gm_sdq66cp51pg1r, 10}, {gm_s3e9133b3pasn, 2}, {gm_s542rn9shphg8, 15}};
const gm_tmpl_piece gm_tplnj647l00ku7g_p[] = {{gm_s4oil3epcv041, 2}, {gm_smooaouqmm8dj, 1}, {gm_spgf846a0vg5g, 20}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tplnj652dueebni_p[] = {{gm_sltjg0sbhbo73, 12}, {gm_sn6a9hn5o9dif, 44}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplnm352386bmep_p[] = {{gm_smooaouqmm8dj, 1}, {gm_srv4dcfccuset, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplnmufhmou1ie5_p[] = {{gm_s4bcn9pd0h83n, 47}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnqsd884dfb2a_p[] = {{gm_so9fi6r28770a, 2}, {gm_sm8lk58tvpvg6, 24}, {gm_s2ne1bsose7md, 35}};
const gm_tmpl_piece gm_tplnr3ridveqobn_p[] = {{gm_s9ab1ohnfcjkc, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnutbsbls06ko_p[] = {{gm_smooaouqmm8dj, 1}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplo0mu7g2i23e8_p[] = {{gm_s2jd4r04un9mn, 51}, {gm_s279prgpe3e6k, 73}};
const gm_tmpl_piece gm_tplo12j44trajdm_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sv0pi8lprf2k8, 54}};
const gm_tmpl_piece gm_tploc8iqi9f2el1_p[] = {{gm_so9fi6r28770a, 2}, {gm_sveguffvp7vd6, 14}, {gm_sr7ga013iei9a, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tploj8vgi84m11i_p[] = {{gm_sbabluaguu2bc, 50}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplomf18g3j9if3_p[] = {{gm_s2ea46cnsj1sj, 19}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplp6jg18c6b0t9_p[] = {{gm_sm2svh9erg1jf, 7}, {gm_ssiki4r0169jb, 32}, {gm_s3horpa2mrqbe, 17}, {gm_sfmon6121k3h6, 12}};
const gm_tmpl_piece gm_tplp81h2rbu9gd2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s0ucactj6hj0a, 3}};
const gm_tmpl_piece gm_tplpcjaq35mrruk_p[] = {{gm_sds1asc07m30k, 15}, {gm_scfppf8naer38, 20}, {gm_spdm0kqdda6co, 24}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpf7ckn15kjth_p[] = {{gm_sj2if4k4r1jer, 7}, {gm_s8de5r2vp8807, 19}};
const gm_tmpl_piece gm_tplprl3f63vi5u6_p[] = {{gm_sda1bf43v6985, 9}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sqjlosotosjfp, 17}};
const gm_tmpl_piece gm_tplq0stkp3a31gd_p[] = {{gm_smovt8m5cpa13, 6}, {gm_sosa5l0k6d34c, 14}, {gm_s0m0qaokk51g0, 3}, {gm_snkldl7hr4htt, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplqbtvqd3a4g25_p[] = {{gm_slni8vfv3lequ, 21}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplqug1td3hpetg_p[] = {{gm_sdriahok6illd, 11}, {gm_s7c8ep4trp7bk, 6}, {gm_s2v0mmbl3fojp, 54}};
const gm_tmpl_piece gm_tplr869c1s382eh_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_scmp8kk3f4q6t, 45}, {gm_ssf1r8m922l8a, 15}};
const gm_tmpl_piece gm_tplrd8stfk49gik_p[] = {{gm_siamquc19uikr, 1}, {gm_s4p5imo39raaq, 39}};
const gm_tmpl_piece gm_tplrhbup8oj2moh_p[] = {{gm_s3bif01ngrukj, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrpouqnnj8vo1_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}};
const gm_tmpl_piece gm_tplrq1qj3euarkk_p[] = {{gm_slc3rjglch387, 49}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplrspdrqd1dpc8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls4ecclriepmb_p[] = {{gm_s8bgt7glif1c9, 33}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls6f1h1hgtqgb_p[] = {{gm_sdmtl8vq6k6qg, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls7559askt562_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sdle7podd8151, 44}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpls7kn7htisa6n_p[] = {{gm_sh00ruc3m501e, 41}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls8abg4ls1vh6_p[] = {{gm_st863l6q1ue0t, 21}, {gm_stdn30j733cgu, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls8octb03drbp_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s0m9d22aen6f8, 1}};
const gm_tmpl_piece gm_tplsbqgr9k4itq0_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplsfkokuc5r1td_p[] = {{gm_son0j0k0t10ro, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsium7cte609m_p[] = {{gm_sknmobmi72noh, 7}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplsrms2036pbmr_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_srfobl8913gvl, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt3knh0ehirt7_p[] = {{gm_se0f2jka437t4, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpltd6qpgnq21q3_p[] = {{gm_s885vckaljhqv, 2}, {gm_sh1bhfq1aiqkg, 5}};
const gm_tmpl_piece gm_tpltdh9l4qjtpek_p[] = {{gm_ssi40jo2ghpq5, 23}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplto3kksb9sot8_p[] = {{gm_skmq6kit541c7, 5}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplts1d4nefj5gf_p[] = {{gm_spg4d1df6jnji, 6}, {gm_su42nkrseeged, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplu3gnb6pu4f3h_p[] = {{gm_s9vatvuvh26vj, 31}, {gm_sof8fp7utfghv, 84}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpluf8termqcruk_p[] = {{gm_s9md3pg6vlt5h, 2}, {gm_sgtmc08t3k49t, 41}};
const gm_tmpl_piece gm_tplufdr5r98ll05_p[] = {{gm_so3hnoui8sg80, 11}, {gm_stklgu6kchs7r, 48}, {gm_s08fuan8vv08d, 9}};
const gm_tmpl_piece gm_tplugm36655v1ns_p[] = {{gm_s8gaig0cs2uce, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpluuj281d42vhc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2dtfgg301ms9, 23}};
const gm_tmpl_piece gm_tplvklr3jhlo8m3_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sct928cj9v78e, 136}};
const gm_tmpl_piece gm_tplvm52cg2hs7v4_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_svnpflkpvd513, 4}, {gm_sosrg8fhr95t2, 37}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplvqtc1muq8317_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s45ldp85kgo52, 68}, {gm_suvdbfrf7ic6c, 9}};
const gm_tmpl_piece gm_tplvvtt1jk959m0_p[] = {{gm_svhh21g5q0quu, 24}, {gm_slpl0dlmfo4jt, 5}};
const gm_variant gm_tyehhdtpeti1_v[] = {{"Checked", 0, NULL}, {"Wrap", 1, NULL}, {"Sat", 2, NULL}, {"Opt", 3, NULL}};
const uint32_t gm_tpl0aluqdlmv333_i[] = {0u, 1u};
const uint32_t gm_tpl0c6dqa77t4d7_i[] = {0u, 1u};
const uint32_t gm_tpl0hj8n522c0jr_i[] = {0u};
const uint32_t gm_tpl0pva6pvhuq6i_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0v2pofusugn6_i[] = {0u};
const uint32_t gm_tpl13c887f2o944_i[] = {0u};
const uint32_t gm_tpl18roma1gvhpk_i[] = {0u};
const uint32_t gm_tpl1ige45obm306_i[] = {0u, 1u};
const uint32_t gm_tpl1jgkoe8u9299_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl1o2hk14gjjj0_i[] = {0u};
const uint32_t gm_tpl1sdu3l536hkg_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl1uf3f46uq3oj_i[] = {0u};
const uint32_t gm_tpl2gebin91ghlu_i[] = {0u, 1u};
const uint32_t gm_tpl313mu5t4735i_i[] = {0u};
const uint32_t gm_tpl3n4tjpl0d8tk_i[] = {0u};
const uint32_t gm_tpl3pvc6fn0aqps_i[] = {0u};
const uint32_t gm_tpl3skngiao4gkl_i[] = {0u};
const uint32_t gm_tpl3sv6aqbksrr5_i[] = {0u};
const uint32_t gm_tpl40ginmgcje1r_i[] = {0u, 1u};
const uint32_t gm_tpl4esqdh06rpvt_i[] = {0u, 1u};
const uint32_t gm_tpl4s7g8d4v4djl_i[] = {0u};
const uint32_t gm_tpl51u3ki3ilqou_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl52cv2e94esne_i[] = {0u};
const uint32_t gm_tpl55mhnmub0ffl_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5677p7i476ao_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl56vmcuv96cg9_i[] = {0u, 1u};
const uint32_t gm_tpl5cnv021ebod7_i[] = {0u};
const uint32_t gm_tpl5fhcgp5i42cd_i[] = {0u};
const uint32_t gm_tpl5gsbuafad9iq_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpl5gt902348obb_i[] = {0u};
const uint32_t gm_tpl5n5ddjmjlhjb_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl5uko75p49g56_i[] = {0u, 1u};
const uint32_t gm_tpl6104ee3qfshr_i[] = {0u};
const uint32_t gm_tpl65tpfh2uj3bg_i[] = {0u};
const uint32_t gm_tpl68ptcev1olm6_i[] = {0u, 1u};
const uint32_t gm_tpl6aun18n95934_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6fas3mugop2g_i[] = {0u};
const uint32_t gm_tpl6hqg4qptvadc_i[] = {0u};
const uint32_t gm_tpl6m8ee83kb2vt_i[] = {0u, 1u};
const uint32_t gm_tpl6pt2e51nqbtc_i[] = {0u};
const uint32_t gm_tpl74dmth5ruhtv_i[] = {0u};
const uint32_t gm_tpl79nismitt9uh_i[] = {0u, 1u};
const uint32_t gm_tpl7eehu7c1eqka_i[] = {0u};
const uint32_t gm_tpl7m8md9j81p2p_i[] = {0u};
const uint32_t gm_tpl7umtk166uvmr_i[] = {0u};
const uint32_t gm_tpl80jqm34ojjrn_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl8f1efhudc5d4_i[] = {0u};
const uint32_t gm_tpl941gb7vu8kgv_i[] = {0u, 1u};
const uint32_t gm_tpl9crsc58mdf1n_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl9red218f96cc_i[] = {0u};
const uint32_t gm_tpl9ufa4j1b7kal_i[] = {0u, 1u};
const uint32_t gm_tpla4cngvjmhtfi_i[] = {0u};
const uint32_t gm_tpla4jdv6pnguh4_i[] = {0u};
const uint32_t gm_tpla6sajpp07b9l_i[] = {0u};
const uint32_t gm_tpla843kfhqtvit_i[] = {0u, 1u};
const uint32_t gm_tplak3m2u7csc51_i[] = {0u};
const uint32_t gm_tplaka4u9f9dfvk_i[] = {0u};
const uint32_t gm_tplao1juqpqjfv9_i[] = {0u};
const uint32_t gm_tplb2s3lfi50rhi_i[] = {0u, 1u};
const uint32_t gm_tplbaqni0b3abqt_i[] = {0u, 1u};
const uint32_t gm_tplbeuo81m3df3c_i[] = {0u};
const uint32_t gm_tplbk128im3qlnl_i[] = {0u, 1u};
const uint32_t gm_tplc2ir650ohv3d_i[] = {0u};
const uint32_t gm_tplc602b53sq3fq_i[] = {0u};
const uint32_t gm_tplc9tp23qd34hn_i[] = {0u};
const uint32_t gm_tplcfgu8t9fq299_i[] = {0u, 1u};
const uint32_t gm_tplctspgtksm35f_i[] = {0u};
const uint32_t gm_tpld6misug1qmlv_i[] = {0u};
const uint32_t gm_tpldnca4vvdfaim_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpldqr3c69jgnqi_i[] = {0u};
const uint32_t gm_tpldvhfe50cnb69_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tple7l1inipu3bb_i[] = {0u};
const uint32_t gm_tplemb9urr8jmq6_i[] = {0u, 1u};
const uint32_t gm_tpleok4l3joh2vo_i[] = {0u, 1u};
const uint32_t gm_tplep4rfqi7to9g_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplfcj32ttpsd6a_i[] = {0u, 1u};
const uint32_t gm_tplfdsuiujvavc8_i[] = {0u, 1u, 2u};
const uint32_t gm_tplfg7j0v7js1f7_i[] = {0u, 1u};
const uint32_t gm_tplfgpjeqkl6ivg_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplfjua3t6jsoe6_i[] = {0u};
const uint32_t gm_tplfnm34ailh6k9_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplggcatbkggmn2_i[] = {0u};
const uint32_t gm_tplgnbsn2vgdohk_i[] = {0u};
const uint32_t gm_tplgnobkmf75b9i_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplgursfbit7uc3_i[] = {0u, 1u};
const uint32_t gm_tplhgdgs8lv4h7d_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplhghj93ore8u2_i[] = {0u};
const uint32_t gm_tplhojm4dgu514i_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplhpkbpbdl6lee_i[] = {0u};
const uint32_t gm_tplhr052mejl71h_i[] = {0u, 1u};
const uint32_t gm_tplj4gqj9p0fguq_i[] = {0u, 1u};
const uint32_t gm_tplj6m5ttjte39q_i[] = {0u, 1u};
const uint32_t gm_tplj972sj9sp61d_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpljf9iocqf0fr6_i[] = {0u};
const uint32_t gm_tpljg9idve5dgca_i[] = {0u, 1u};
const uint32_t gm_tpljolucd3polp5_i[] = {0u};
const uint32_t gm_tpljp04bm7luf3o_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplkpmnsso79v4r_i[] = {0u};
const uint32_t gm_tplkpqhnfan9vel_i[] = {0u};
const uint32_t gm_tpllc6r78fq9cl8_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpllm484u6fuiq3_i[] = {0u};
const uint32_t gm_tplls606vhvqojp_i[] = {0u};
const uint32_t gm_tplm16s64mnihe4_i[] = {0u};
const uint32_t gm_tplm26197gg11b1_i[] = {0u, 1u};
const uint32_t gm_tplmebto0o1gmln_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tpln1v8trj6qtuv_i[] = {0u, 1u};
const uint32_t gm_tpln3iqs8rl9pjm_i[] = {0u, 1u, 2u};
const uint32_t gm_tpln4k7ltoriuv9_i[] = {0u, 1u};
const uint32_t gm_tpln94s9is0j4f3_i[] = {0u, 1u};
const uint32_t gm_tplnd5opdv87prb_i[] = {0u};
const uint32_t gm_tplng1u8s5kl5ir_i[] = {0u};
const uint32_t gm_tplnhago9qukj35_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplnjctn3dh4uh8_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplnr2qhie4t5ta_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplo08f1kg3k97n_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tploa995k06npbj_i[] = {0u, 1u};
const uint32_t gm_tplof36cm9vqs8e_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplolonhuuitsj2_i[] = {0u};
const uint32_t gm_tplopbg40ai4id4_i[] = {0u};
const uint32_t gm_tplp3ak0q2gramc_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplpf3jtoa0oclt_i[] = {0u, 1u};
const uint32_t gm_tplpisv4chqaruo_i[] = {0u};
const uint32_t gm_tplq0gioeoiukeh_i[] = {0u, 1u};
const uint32_t gm_tplq2jm9n7vekeo_i[] = {0u};
const uint32_t gm_tplqd1jqet3gtu1_i[] = {0u, 1u};
const uint32_t gm_tplqd2g84l5ne39_i[] = {0u, 1u};
const uint32_t gm_tplr42r2lp0p4d1_i[] = {0u, 1u, 2u};
const uint32_t gm_tplr869c1s382eh_i[] = {0u, 1u};
const uint32_t gm_tplr87ajinlifq9_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplrd5hip684e7e_i[] = {0u};
const uint32_t gm_tplrgc9dqk5ofi0_i[] = {0u, 1u, 2u};
const uint32_t gm_tplsb0p88vlp4a0_i[] = {0u, 1u, 2u};
const uint32_t gm_tplscq8dbtjfamh_i[] = {0u};
const uint32_t gm_tplsdokr8v76bhc_i[] = {0u};
const uint32_t gm_tplsg1jhb9vp948_i[] = {0u, 1u};
const uint32_t gm_tplsnrba0kus10a_i[] = {0u, 1u, 2u};
const uint32_t gm_tplso4fjesdi372_i[] = {0u};
const uint32_t gm_tplt3knh0ehirt7_i[] = {0u};
const uint32_t gm_tplt8ovlno67b55_i[] = {0u, 1u, 2u};
const uint32_t gm_tplt9d80smn1kum_i[] = {0u};
const uint32_t gm_tpltdbm1hrk9ig9_i[] = {0u};
const uint32_t gm_tpltf48r6d8b3mv_i[] = {0u};
const uint32_t gm_tpltng0q64u6p80_i[] = {0u, 1u};
const uint32_t gm_tplu5a7am6918r4_i[] = {0u};
const uint32_t gm_tplu9uohqqitldd_i[] = {0u, 1u, 2u};
const uint32_t gm_tplulq1qidn3nog_i[] = {0u, 1u, 2u};
const uint32_t gm_tplv0flrfdqimb1_i[] = {0u};
const uint32_t gm_tplv1cj36rb6m0h_i[] = {0u};
const uint32_t gm_tplvfsvhglok6jj_i[] = {0u};
const uint32_t gm_tplvm52cg2hs7v4_i[] = {0u, 1u, 2u};
const uint32_t gm_tplvn75kjrvm9sc_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplvoc1m9eei9ar_i[] = {0u, 1u, 2u};
const uint32_t gm_tplvttcl46jpcs3_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplvvra4j0j9pnt_i[] = {0u};
const uint8_t gm_c118f96i9gs[19] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,115,101,116,95,116,105,109,101,111,117,116,115};
const uint8_t gm_c19g30clc28[5] __attribute__((aligned(1))) = {105,115,105,122,101};
const uint8_t gm_c1agavde478[5] __attribute__((aligned(1))) = {105,105,105,105,58};
const uint8_t gm_c1cb3lujqna[1222] __attribute__((aligned(1))) = {117,115,97,103,101,58,32,103,97,109,109,97,32,100,111,99,32,60,109,111,100,117,108,101,32,100,105,114,101,99,116,111,114,121,32,124,32,102,105,108,101,32,124,32,112,97,99,107,97,103,101,32,114,111,111,116,32,124,32,115,116,100,47,77,79,68,85,76,69,32,124,32,99,111,114,101,62,32,91,111,112,116,105,111,110,115,93,10,10,87,114,105,116,101,115,32,116,104,101,32,100,111,99,117,109,101,110,116,97,116,105,111,110,32,111,102,32,116,104,101,32,112,117,98,108,105,99,32,100,101,99,108,97,114,97,116,105,111,110,115,32,111,102,32,97,32,109,111,100,117,108,101,32,40,116,104,101,32,100,105,114,101,99,116,111,114,121,32,111,102,10,46,103,109,32,102,105,108,101,115,32,116,104,97,116,32,96,105,109,112,111,114,116,96,32,110,97,109,101,115,44,32,111,114,32,111,110,101,32,102,105,108,101,41,44,32,102,114,111,109,32,116,104,101,105,114,32,96,47,47,47,96,32,99,111,109,109,101,110,116,115,44,32,97,110,100,32,116,104,101,32,96,47,47,33,96,10,99,111,109,109,101,110,116,115,32,97,116,32,116,104,101,32,116,111,112,32,111,102,32,105,116,115,32,102,105,108,101,115,46,32,65,32,109,111,100,117,108,101,32,111,102,32,116,104,101,32,115,116,97,110,100,97,114,100,32,108,105,98,114,97,114,121,32,105,115,32,110,97,109,101,100,32,97,115,32,105,116,32,105,115,10,105,109,112,111,114,116,101,100,32,40,96,103,97,109,109,97,32,100,111,99,32,115,116,100,47,115,116,114,96,41,44,32,97,110,100,32,96,99,111,114,101,96,32,105,115,32,116,104,101,32,99,111,114,101,32,108,105,98,114,97,114,121,44,32,119,104,101,110,32,110,111,32,102,105,108,101,32,111,114,10,100,105,114,101,99,116,111,114,121,32,111,102,32,116,104,97,116,32,110,97,109,101,32,101,120,105,115,116,115,46,10,10,111,112,116,105,111,110,115,58,10,32,32,45,45,102,111,114,109,97,116,61,109,97,114,107,100,111,119,110,124,104,116,109,108,32,32,32,116,104,101,32,111,117,116,112,117,116,32,102,111,114,109,97,116,32,40,100,101,102,97,117,108,116,58,32,109,97,114,107,100,111,119,110,41,10,32,32,45,111,32,60,112,97,116,104,62,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,119,114,105,116,101,32,116,111,32,60,112,97,116,104,62,58,32,97,32,100,105,114,101,99,116,111,114,121,32,103,101,116,115,32,111,110,101,32,102,105,108,101,32,112,101,114,32,109,111,100,117,108,101,32,97,110,100,32,97,110,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,105,110,100,101,120,32,40,105,110,100,101,120,46,109,100,32,111,114,32,105,110,100,101,120,46,104,116,109,108,41,59,32,97,32,115,105,110,103,108,101,32,109,111,100,117,108,101,32,109,97,121,32,97,108,115,111,32,103,111,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,116,111,32,97,32,102,105,108,101,46,32,87,105,116,104,111,117,116,32,45,111,32,111,110,101,32,109,111,100,117,108,101,32,105,115,32,112,114,105,110,116,101,100,32,116,111,32,115,116,100,111,117,116,10,32,32,45,45,97,108,108,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,100,111,99,117,109,101,110,116,32,101,118,101,114,121,32,109,111,100,117,108,101,32,98,101,108,111,119,32,116,104,101,32,100,105,114,101,99,116,111,114,121,32,40,110,101,101,100,115,32,45,111,41,10,32,32,45,45,98,114,105,101,102,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,112,114,105,110,116,32,111,110,108,121,32,115,105,103,110,97,116,117,114,101,115,44,32,101,97,99,104,32,97,102,116,101,114,32,116,104,101,32,102,105,114,115,116,32,115,101,110,116,101,110,99,101,32,111,102,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,105,116,115,32,100,111,99,32,99,111,109,109,101,110,116,44,32,97,115,32,97,32,99,111,109,112,97,99,116,32,108,105,115,116,105,110,103,59,32,119,105,116,104,32,45,45,97,108,108,44,32,111,102,32,101,118,101,114,121,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,109,111,100,117,108,101,32,98,101,108,111,119,32,116,104,101,32,100,105,114,101,99,116,111,114,121,32,40,110,111,32,45,111,32,110,101,101,100,101,100,41,10,32,32,45,45,109,105,115,115,105,110,103,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,119,97,114,110,32,97,98,111,117,116,32,112,117,98,108,105,99,32,100,101,99,108,97,114,97,116,105,111,110,115,32,97,110,100,32,109,111,100,117,108,101,115,32,119,105,116,104,111,117,116,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,100,111,99,117,109,101,110,116,97,116,105,111,110,10};
const uint8_t gm_c2mocn1cpdr[4] __attribute__((aligned(1))) = {115,101,99,115};
const uint8_t gm_c2t7r5i5au6[6] __attribute__((aligned(1))) = {103,109,95,111,114,100};
const uint8_t gm_c36ihkcguof[10] __attribute__((aligned(1))) = {103,109,95,99,104,95,115,105,122,101};
const uint8_t gm_c3ki7bqn6sb[21] __attribute__((aligned(1))) = {112,114,101,102,101,114,45,116,121,112,101,100,45,99,111,110,115,116,97,110,116};
const uint8_t gm_c3rtut78srm[6] __attribute__((aligned(1))) = {115,116,114,105,110,103};
const uint8_t gm_c46pkcjofv1[14] __attribute__((aligned(1))) = {103,109,95,109,97,105,110,95,116,104,114,101,97,100};
const uint8_t gm_c4b5gel6971[12] __attribute__((aligned(1))) = {105,110,100,101,120,95,111,102,95,112,116,114};
const uint8_t gm_c4mbvod65k7[12] __attribute__((aligned(1))) = {103,109,95,116,97,98,108,101,95,97,100,100};
const uint8_t gm_c4tcbe9jban[8] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95};
const uint8_t gm_c59g5te78bs[8] __attribute__((aligned(1))) = {105,105,105,105,105,105,105,58};
const uint8_t gm_c5ddeciv675[11] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,103,101,116};
const uint8_t gm_c5dlo0d32aa[14] __attribute__((aligned(1))) = {103,109,95,102,115,95,111,112,101,110,95,100,105,114};
const uint8_t gm_c5l43506bj1[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,101,110,100,95,112,97,114,116};
const uint8_t gm_c5v868sj1i8[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,101,120,116};
const uint8_t gm_c64s6sb4sn9[4] __attribute__((aligned(1))) = {114,101,112,108};
const uint8_t gm_c6ggm2f8q54[16] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,116,114,121,95,119,97,105,116};
const uint8_t gm_c6ju8nvrgpr[11] __attribute__((aligned(1))) = {115,116,97,114,116,115,95,119,105,116,104};
const uint8_t gm_c6k5gehn8jo[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,54,52,95,105,110,116};
const uint8_t gm_c7rk3hjaohl[10] __attribute__((aligned(1))) = {103,109,95,99,108,95,108,111,99,107};
const uint8_t gm_c88l47b7c4j[5] __attribute__((aligned(1))) = {105,105,105,105,58};
const uint8_t gm_c88tia8v7a9[8] __attribute__((aligned(1))) = {45,45,102,105,108,116,101,114};
const uint8_t gm_c94f17fblj5[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c97f5362n6p[8] __attribute__((aligned(1))) = {117,110,115,105,103,110,101,100};
const uint8_t gm_c9ae5jeh9nj[38] __attribute__((aligned(1))) = {110,101,118,101,114,32,117,115,101,32,116,104,101,32,110,101,116,119,111,114,107,32,102,111,114,32,100,101,112,101,110,100,101,110,99,105,101,115};
const uint8_t gm_c9n447mn3q9[5] __attribute__((aligned(1))) = {115,104,111,114,116};
const uint8_t gm_c9rkig62cpc[30] __attribute__((aligned(1))) = {45,102,105,110,108,105,110,101,45,102,117,110,99,116,105,111,110,115,45,99,97,108,108,101,100,45,111,110,99,101};
const uint8_t gm_ca9rshkcbaf[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,102,114,97,109,101};
const uint8_t gm_caahfgdch1d[14] __attribute__((aligned(1))) = {103,109,95,102,115,95,109,97,107,101,95,100,105,114};
const uint8_t gm_cab7j216uqg[12] __attribute__((aligned(1))) = {105,110,99,108,117,100,101,45,100,105,114,115};
const uint8_t gm_cactna7apch[35] __attribute__((aligned(1))) = {99,104,101,99,107,32,98,117,105,108,100,32,114,117,110,32,116,101,115,116,32,98,101,110,99,104,32,108,105,110,116,32,102,105,120};
const uint8_t gm_cai8do5nnos[12] __attribute__((aligned(1))) = {103,109,95,99,111,110,116,95,116,97,107,101};
const uint8_t gm_carcsp4r6p4[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,108,111,97,100,95,98,121,116,101,115};
const uint8_t gm_cathcun9ose[9] __attribute__((aligned(1))) = {103,109,95,117,110,119,105,110,100};
const uint8_t gm_cb4pf8mh5iq[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_cbdr4br0jt6[1] __attribute__((aligned(1))) = {110};
const uint8_t gm_cbqocsf2pnm[107] __attribute__((aligned(1))) = {67,32,99,111,100,101,32,97,110,100,32,96,83,121,115,96,32,99,97,110,32,100,111,32,119,104,97,116,101,118,101,114,32,116,104,101,32,112,114,111,99,101,115,115,32,99,97,110,44,32,97,110,100,32,116,104,101,32,116,121,112,101,115,32,111,102,32,116,104,101,32,112,97,99,107,97,103,101,39,115,32,102,117,110,99,116,105,111,110,115,32,110,101,101,100,32,110,111,116,32,115,104,111,119,32,105,116};
const uint8_t gm_cbsonm6fi5k[13] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,100,114,105,118,101};
const uint8_t gm_cbu17hrrfed[2] __attribute__((aligned(1))) = {105,58};
const uint8_t gm_cc689p8vi5a[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,108,108,111,99,95,105,100,120};
const uint8_t gm_ccg97qeapi6[3] __attribute__((aligned(1))) = {105,54,52};
const uint8_t gm_ccvv8ldejmt[11] __attribute__((aligned(1))) = {103,109,95,115,112,101,99,95,112,97,100};
const uint8_t gm_cdfei2gf9ft[9] __attribute__((aligned(1))) = {103,109,95,102,111,114,109,97,116};
const uint8_t gm_cdhp3orov5g[5] __attribute__((aligned(1))) = {95,66,111,111,108};
const uint8_t gm_cdj0unvh1bb[15] __attribute__((aligned(1))) = {103,109,95,99,104,95,114,101,103,105,111,110,95,97,116};
const uint8_t gm_cdk2l260p1q[11] __attribute__((aligned(1))) = {103,109,95,105,115,95,98,97,116,99,104};
const uint8_t gm_cdq4077g2jv[18] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,115,108,97,98,95,117,115,101,100};
const uint8_t gm_cengcve4em1[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_cf3s11a39du[10] __attribute__((aligned(1))) = {103,109,95,115,99,114,97,116,99,104};
const uint8_t gm_cf5nhunqlle[6] __attribute__((aligned(1))) = {46,114,100,97,116,97};
const uint8_t gm_cfr4cv5hq4p[13] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,108,105,115,116,101,110};
const uint8_t gm_cg0lhv0lo6t[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,109,97,120};
const uint8_t gm_cg3fqh0m5gc[10] __attribute__((aligned(1))) = {103,109,95,102,109,116,95,115,116,114};
const uint8_t gm_cgnn9n3q0cc[4] __attribute__((aligned(1))) = {116,114,97,112};
const uint8_t gm_chtvo36v3s2[12] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,99,108,111,115,101};
const uint8_t gm_ciel6i9i2bh[8] __attribute__((aligned(1))) = {103,109,95,102,114,97,109,101};
const uint8_t gm_cih80n9cnp6[12] __attribute__((aligned(1))) = {103,109,95,109,97,107,101,95,112,105,112,101};
const uint8_t gm_cipv60gsurt[10] __attribute__((aligned(1))) = {103,109,95,100,105,114,95,112,117,116};
const uint8_t gm_cj6hocvs91c[5] __attribute__((aligned(1))) = {46,116,108,115,36};
const uint8_t gm_cjfbihfba63[12] __attribute__((aligned(1))) = {103,109,95,98,97,99,107,116,114,97,99,101};
const uint8_t gm_cjn1aaeqc06[7] __attribute__((aligned(1))) = {103,109,95,116,121,112,101};
const uint8_t gm_cjph43shmcu[18] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,109,105,115,97,108,105,103,110,101,100};
const uint8_t gm_ck07ic6qkdb[3] __attribute__((aligned(1))) = {109,105,110};
const uint8_t gm_ck19roh26aa[13] __attribute__((aligned(1))) = {98,105,110,97,114,121,95,115,101,97,114,99,104};
const uint8_t gm_ck2frdf39i7[5] __attribute__((aligned(1))) = {99,108,97,110,103};
const uint8_t gm_clcdiaiqroa[36] __attribute__((aligned(1))) = {105,110,116,101,114,102,97,99,101,32,116,114,97,105,116,32,99,111,110,115,116,114,97,105,110,116,32,112,114,101,100,105,99,97,116,101};
const uint8_t gm_clrm53haecu[13] __attribute__((aligned(1))) = {103,109,95,102,117,116,101,120,95,119,97,105,116};
const uint8_t gm_clsh76t6bo9[9] __attribute__((aligned(1))) = {103,109,95,99,108,95,109,97,112};
const uint8_t gm_cm2uhqvlhro[19] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,104,114,101,97,100,95,111,98,106,101,99,116};
const uint8_t gm_cm8kbsuigmj[7] __attribute__((aligned(1))) = {105,105,105,105,105,58,105};
const uint8_t gm_cmdcrpgn3bo[6] __attribute__((aligned(1))) = {101,120,116,101,114,110};
const uint8_t gm_cmrfq817msv[19] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,111,111,109,95,111,102,102,115,101,116};
const uint8_t gm_cn2rda1ckd7[13] __attribute__((aligned(1))) = {103,109,95,102,117,116,101,120,95,119,97,107,101};
const uint8_t gm_cn95gmhnbif[13] __attribute__((aligned(1))) = {103,109,95,99,111,118,101,114,95,112,97,116,104};
const uint8_t gm_cn9fr6i9ump[10] __attribute__((aligned(1))) = {103,109,95,104,98,95,117,115,101,100};
const uint8_t gm_coch9gnvmep[11] __attribute__((aligned(1))) = {117,112,112,101,114,95,98,111,117,110,100};
const uint8_t gm_cpsv485lc7v[14] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,109,97,108,108,111,99};
const uint8_t gm_cqb1jv05g6h[6] __attribute__((aligned(1))) = {115,116,114,117,99,116};
const uint8_t gm_cr046dlv3ko[4] __attribute__((aligned(1))) = {82,97,110,100};
const uint8_t gm_cr195q364q9[5] __attribute__((aligned(1))) = {105,105,108,105,58};
const uint8_t gm_cr70jibs5dt[11] __attribute__((aligned(1))) = {115,116,97,98,108,101,95,115,111,114,116};
const uint8_t gm_crg7gav7pqq[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,115,116,114,95,108,101,110};
const uint8_t gm_crkc0uae5js[16] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,114,101,97,100,95,111,117,116};
const uint8_t gm_crml3lc93qp[9] __attribute__((aligned(1))) = {103,109,95,99,104,95,97,100,100};
const uint8_t gm_crvlpdiqjph[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,111,114,112,104,97,110,115};
const uint8_t gm_cssmqkkvhqk[3] __attribute__((aligned(1))) = {117,54,52};
const uint8_t gm_ctl0ioljsaq[2] __attribute__((aligned(1))) = {111,102};
const uint8_t gm_cto2efpgimf[7] __attribute__((aligned(1))) = {103,109,95,116,114,97,112};
const uint8_t gm_ctpvvbv72j0[5] __attribute__((aligned(1))) = {105,105,105,105,58};
const uint8_t gm_ctr1s8fvopi[58] __attribute__((aligned(1))) = {97,32,108,111,111,112,32,111,114,32,96,119,105,116,104,96,32,108,97,98,101,108,32,116,104,97,116,32,110,111,32,96,98,114,101,97,107,96,32,111,114,32,96,99,111,110,116,105,110,117,101,96,32,110,97,109,101,115};
const uint8_t gm_ctvq6khj005[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,115,116,111,114,101};
const uint8_t gm_cujfg422jn8[15] __attribute__((aligned(1))) = {103,109,95,99,111,118,101,114,95,99,111,117,110,116,115};
const uint8_t gm_cuncmusjbv3[10] __attribute__((aligned(1))) = {69,120,105,116,83,116,97,116,117,115};
const uint8_t gm_cuooja89pgd[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,108,101,97,118,101};
const uint8_t gm_cv4uou2k7mr[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,97,108,108,111,99};
const uint8_t gm_cv7qb6ojs8u[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,117,120,95,110,101,119};
const uint8_t gm_cvdcuck4f17[7] __attribute__((aligned(1))) = {115,111,114,116,95,98,121};
const uint8_t gm_s03itq0fotubb[14] = "` has no body";
const uint8_t gm_s064htvgs8b59[69] = "internal error: pointer arithmetic by a value that is not an integer";
const uint8_t gm_s069kf53uhd4o[45] = "; a mask is tested with `.all()` or `.any()`";
const uint8_t gm_s07kn8g6i6s3s[27] = ", (uintptr_t)fn);\012        ";
const uint8_t gm_s0egga7ba3f9g[61] = "a binding condition is written with `=`: `if v\077 = e` (\302\2478.2)";
const uint8_t gm_s0flic1r29j4i[14] = "parse_fn_expr";
const uint8_t gm_s0iioal6odpu7[11] = "block : {}";
const uint8_t gm_s0k8sea1jhldg[21] = "pow by a non-integer";
const uint8_t gm_s0l81imssm78p[7] = "places";
const uint8_t gm_s0m44b6hv2j67[10] = "temp_uses";
const uint8_t gm_s0r850bpi2rnm[14] = "goto gm_fret;";
const uint8_t gm_s0rf6vfaape8f[69] = "){112,112,112,112,112,112,112,112,112,112,112,112,112,112,112,112});";
const uint8_t gm_s0s4ef50964r9[3] = "+|";
const uint8_t gm_s0sjsinrrbrll[14] = "invalid float";
const uint8_t gm_s0uum3co6vapt[23] = "`{}` has no field `{}`";
const uint8_t gm_s107olobe2ou0[28] = "#define GM_RUN_EXPORT {}\012{}";
const uint8_t gm_s129bqtq598qj[54] = "`{}` is declared by `{}`: import it and write `{}.{}`";
const uint8_t gm_s15g40fmv51gv[59] = "a pointer offset must be a `usize` or an `isize`, not `{}`";
const uint8_t gm_s17uhrtdo7u30[2] = "'";
const uint8_t gm_s18jt5n9gcaba[21] = "GAMMA_LSP_DEBUG_TRAP";
const uint8_t gm_s1a1820qk5dro[23] = "        gm_format(&b, ";
const uint8_t gm_s1amcoqteaeio[38] = "{} passed, {} failed, {} filtered out";
const uint8_t gm_s1djo7fpeeqnt[11] = "{} modules";
const uint8_t gm_s1e7k26kdaoj3[31] = "no C compiler for the target `";
const uint8_t gm_s1ev691fob1jc[35] = "(void)gm_safe_check_r({}, {}, {});";
const uint8_t gm_s1h9rpfuhvh29[60] = "a handler literal is second-class and cannot be {} (\302\24711.6)";
const uint8_t gm_s1hqit71cp587[9] = " = 0;; k";
const uint8_t gm_s1mud7cvvuuon[4] = "ctz";
const uint8_t gm_s1n20vngt0mkv[3] = "Le";
const uint8_t gm_s1qg2o3u87i5l[32] = "an array of tables holds tables";
const uint8_t gm_s1rpc945q7l9o[15] = "end_frame_slow";
const uint8_t gm_s1utcdes4r8ku[7] = ")1 << ";
const uint8_t gm_s1vidbqnhgsdd[31] = "this handler literal handles `";
const uint8_t gm_s205esok2u8pk[4] = "env";
const uint8_t gm_s21284p79u3jq[14] = "write `ok(x)`";
const uint8_t gm_s21p9lk1fekhr[73] = "`@variants({})` needs an enum without payloads, but variant `{}` has one";
const uint8_t gm_s22mk3qhbqci2[11] = "signatures";
const uint8_t gm_s23s60tf3fq5h[34] = "        gm_buf_push(&b, {}, {});\012";
const uint8_t gm_s28ijm46j20ds[8] = "SignBit";
const uint8_t gm_s29cvp3di8ou1[4] = "/..";
const uint8_t gm_s2bomb7n83hrh[14] = "const void *f";
const uint8_t gm_s2d9sjnr88ud8[16] = "->fn = (void *)";
const uint8_t gm_s2fp7iapio2lo[11] = "write `is`";
const uint8_t gm_s2k1l0sh4mlmv[10] = "soa_block";
const uint8_t gm_s2lp50v0ld3h3[12] = ") for enum ";
const uint8_t gm_s2lqviqhbluef[5] = "0xAA";
const uint8_t gm_s2m3pa8n4g75s[10] = "block @{}";
const uint8_t gm_s2musup6a9mqi[6] = "is-ok";
const uint8_t gm_s2ot4uojp2s87[7] = "int {}";
const uint8_t gm_s2ph2ad6lffbq[17] = "GM_ROUNDEVEN({})";
const uint8_t gm_s2rbapbbig1pe[19] = "(GM_LD(uintptr_t, ";
const uint8_t gm_s2uimijqjekbd[67] = "a variable whose value reaches a function that uses a new constant";
const uint8_t gm_s2uqljf8sumcn[11] = "FloatWiden";
const uint8_t gm_s35qfb045sqkh[59] = "if ((uintptr_t)({}) < {}) gm_trap_lanes(\"{}\", {}, {}, {});";
const uint8_t gm_s37bjoti5ap1o[56] = "an optional has no error value to capture; use `x or d`";
const uint8_t gm_s38r7nm91r4l0[12] = "tidy_blocks";
const uint8_t gm_s3b32la11650d[51] = "empty identifier segment in pre-release identifier";
const uint8_t gm_s3bddqij01brp[83] = "`{}` contains the second-class type `{}`, so it cannot be a type argument (\302\24716.1)";
const uint8_t gm_s3bli9pbcj81a[12] = "expect_true";
const uint8_t gm_s3brf0f9sa1j7[26] = "` is a local name where `";
const uint8_t gm_s3bt85rmvur4m[16] = "{ typedef char ";
const uint8_t gm_s3hqs40g2kokp[9] = "sign_bit";
const uint8_t gm_s3inajboct11s[8] = "defined";
const uint8_t gm_s3ks2qlmjeh74[11] = " *)gm_out)";
const uint8_t gm_s3mvfcnrk9f21[48] = "internal error: a `with \342\200\246 on` is active twice";
const uint8_t gm_s3qd7ldqb9526[29] = "Is a directory (os error 21)";
const uint8_t gm_s3qnfqte7c8r2[35] = "and a type after the variable name";
const uint8_t gm_s3t3r41giacns[14] = "GM_LD({}, {})";
const uint8_t gm_s3udkpu8iv0h2[75] = "this returns {} the {} `{}`, which dies when the function returns (\302\24715.1)";
const uint8_t gm_s41sdeqq056ae[9] = "checkout";
const uint8_t gm_s4238sojpefbb[11] = " #bits({})";
const uint8_t gm_s42bvs5l5hcla[4] = " (`";
const uint8_t gm_s43jqu37ghtoq[19] = "this error lifting";
const uint8_t gm_s43sk7g92lovh[13] = "identifier `";
const uint8_t gm_s4873mb1qbjh2[5] = ".exe";
const uint8_t gm_s489g6hodd4uq[44] = "` does not apply to a function pointer type";
const uint8_t gm_s48ashbog6rv5[2] = "\015";
const uint8_t gm_s48iukd74s6c6[22] = "static const uint8_t ";
const uint8_t gm_s48ncm4g2ta6d[21] = "the slice starts at ";
const uint8_t gm_s4bdmssec9aiu[4] = "And";
const uint8_t gm_s4d81vdcmt94n[14] = "((uint8_t *)a";
const uint8_t gm_s4gh6uvc8i8um[24] = "this placeholder needs ";
const uint8_t gm_s4kh79b1n92pm[10] = "write `=`";
const uint8_t gm_s4lkolk8o9s40[26] = "({} + (uintptr_t){} * {})";
const uint8_t gm_s4lt93qhapike[4] = "Len";
const uint8_t gm_s4m36jv5rcfat[13] = "gm_with_go(&";
const uint8_t gm_s4niue72anpss[37] = "`_` cannot name an argument (\302\24711.3)";
const uint8_t gm_s4nk259sisvmu[96] = "while (!__atomic_compare_exchange_n({}, &{}, {} {} {} \077 {} : {}, 1, {}, __ATOMIC_RELAXED)) {{}}";
const uint8_t gm_s4otfbu8ml1qq[7] = ", loc)";
const uint8_t gm_s4pru1na1k33s[3] = "{}";
const uint8_t gm_s4rr6a2j9pjhb[35] = ": use debug, checked, safe or fast";
const uint8_t gm_s4uditudns916[3] = ":h";
const uint8_t gm_s504uhu5un9s8[18] = "{}builtin {} ({})";
const uint8_t gm_s520nu4qcaerc[6] = "fiber";
const uint8_t gm_s565fgm0tsngr[15] = "__builtin_sqrt";
const uint8_t gm_s56sui597ikgs[12] = ".debug_info";
const uint8_t gm_s57s2ms1r2hop[24] = "gm_safe_atomic_load_ptr";
const uint8_t gm_s58677q369vuo[50] = "`p\077` matches a present optional, but this is `{}`";
const uint8_t gm_s58rgrgmho9sa[68] = "a `#soa` array's length is a constant, not a compile-time parameter";
const uint8_t gm_s5d61505iu9ig[12] = "(({})gm_fp)";
const uint8_t gm_s5h56l0rhp6cl[6] = "hoist";
const uint8_t gm_s5k56vqvt8t7d[12] = "--target={}";
const uint8_t gm_s5lk0utb9h01t[3] = "fb";
const uint8_t gm_s5m5tvcmsg89d[9] = "[{} *{}]";
const uint8_t gm_s5mu2shl2bmft[14] = "float literal";
const uint8_t gm_s5om28rj8ddf9[28] = "after the clause parameters";
const uint8_t gm_s5oredgotak9m[58] = "`sha256` of dependency `{}` must be 64 hexadecimal digits";
const uint8_t gm_s5pq4t98troao[34] = "unnecessary parentheses around {}";
const uint8_t gm_s5t5jm6ask6ip[15] = "{}({}, {}, {})";
const uint8_t gm_s5tee1epg2e5a[24] = "`build` must be a table";
const uint8_t gm_s601j8au4fcin[6] = "parse";
const uint8_t gm_s615gqen9ca7q[16] = "core.bare=false";
const uint8_t gm_s658vrmfgnecg[28] = "`@{}` needs a type argument";
const uint8_t gm_s6f0l2e1iha9i[8] = "fs_open";
const uint8_t gm_s6groq37ram3h[6] = "usize";
const uint8_t gm_s6i2cgc2057sp[5] = "soa ";
const uint8_t gm_s6ibuqseh9tt7[152] = "a handler literal cannot be a top-level declaration; bind it inside a function, or declare a handler for a type with `handler E for T { \342\200\246 }` (\302\24712.6)";
const uint8_t gm_s6ipt60dh9o1j[11] = "AtomicSwap";
const uint8_t gm_s6lcmor84nt1l[4] = "`_`";
const uint8_t gm_s6lddausbiitu[9] = "lanes_ne";
const uint8_t gm_s6m85k2msftg6[19] = "gm_safe_stack_push";
const uint8_t gm_s6ocl6n3lno8m[8] = "] != 0)";
const uint8_t gm_s7278rr8ss873[19] = "GAMMA_UNIT_OBJECTS";
const uint8_t gm_s7356otkneuq6[101] = "this handler needs the effect itself, so the clause can pass the operation on to the handler outside";
const uint8_t gm_s7cn098jq5gvg[9] = "--output";
const uint8_t gm_s7dobq9tho3k8[96] = "gamma.lock needs to be updated, but --locked was given; run `gamma fetch` and commit gamma.lock";
const uint8_t gm_s7l364ovtqdus[5] = "l{}\000";
const uint8_t gm_s7spn02nsqs4u[18] = "{} does not exist";
const uint8_t gm_s7vt7hgga3uq7[7] = ") & ((";
const uint8_t gm_s805anh9k3rr5[7] = ", hi: ";
const uint8_t gm_s80ddhqa1o9i9[7] = "spread";
const uint8_t gm_s80tqs0e3u7de[11] = "` (\302\24721.3)";
const uint8_t gm_s81f5igr577he[14] = "else capture ";
const uint8_t gm_s81g3tb5e4vc1[3] = "eb";
const uint8_t gm_s84lh6to0er2m[19] = "assertion failed: ";
const uint8_t gm_s85kbq4rs5fa7[83] = "this is nested more than {} levels deep, the limit of this implementation (\302\24723.5)";
const uint8_t gm_s86fb5obo4kb8[154] = "`{}` is declared inside a function and cannot refer to a type or value parameter of that function; it would be a different type in every instance (\302\2473.5)";
const uint8_t gm_s88gcihrgf5os[8] = " scale ";
const uint8_t gm_s8afn1h3asffl[32] = "this comparison at compile time";
const uint8_t gm_s8ea9885mu6jv[28] = "{}(cx->env, cx->hctx, cx{})";
const uint8_t gm_s8ei36h3rj566[14] = "</code></h1>\012";
const uint8_t gm_s8o1jnchmsg7i[7] = "#vec [";
const uint8_t gm_s8oq9c4aac3sc[52] = "a vector has a power of two lanes, at least 2, not ";
const uint8_t gm_s8tfl6snglqci[19] = " *)(((uint8_t *)&t";
const uint8_t gm_s929lennfd3g6[5] = "bool";
const uint8_t gm_s9a5gv32d16bc[88] = "`{}` is constructed by naming each variant of `{}`: `{}({}: \342\200\246)`, or filled: `{}(..x)`";
const uint8_t gm_s9abd2e9it4et[67] = "`{}` names a type; a local may not have the name of a type (\302\2474.6)";
const uint8_t gm_s9caepulv0516[9] = ",\"text\":";
const uint8_t gm_s9k5efk65sblm[12] = "(void *)&{}";
const uint8_t gm_sa0e1uvamqopv[28] = "static inline gm_sptr gm_ga";
const uint8_t gm_sa23gppmgki7j[11] = ".size = {}";
const uint8_t gm_sa2h9vonan0ma[4] = "url";
const uint8_t gm_sa5v7oq7un6c6[84] = "the archive is not a gzip-compressed tar file (only .tar.gz and .tgz are supported)";
const uint8_t gm_sa7tr9aaspmun[5] = "help";
const uint8_t gm_sa9dtqeprt7kf[75] = "` for a binary or octal literal; only decimal and hexadecimal floats exist";
const uint8_t gm_sa9ktp2t0q9rs[34] = "static {} {}({}) {{ {}{}({}); }}\012";
const uint8_t gm_sabc7m3rug04j[3] = "-\077";
const uint8_t gm_sac01n562d8ve[59] = "internal error: `{}` called with {} arguments, expected {}";
const uint8_t gm_sacp1c443ht6i[39] = "gm_with {}; memset(&{}, 0, sizeof {});";
const uint8_t gm_sadscuj628cl7[8] = "vector ";
const uint8_t gm_saimr6ebj0d4t[12] = "MemoryOrder";
const uint8_t gm_sakmuvnjjp217[10] = "FutexWait";
const uint8_t gm_salbpgh5m2h5m[15] = ".env, .hctx = ";
const uint8_t gm_sap9oatgj29c2[13] = "],\"message\":";
const uint8_t gm_sarrh8sv3tpht[32] = "    gm_with_end(&{}, true, {});";
const uint8_t gm_sas87vff32eaf[43] = "` shifts integer lanes, not the lanes of `";
const uint8_t gm_sat2dkjf2ekde[12] = "return up{}";
const uint8_t gm_satkhe9qra7p5[13] = "{} ({}*)({})";
const uint8_t gm_savg92sdg6694[35] = "static void *const {}[] = {{{}}};\012";
const uint8_t gm_sb0fu128u868p[27] = "double free of heap block ";
const uint8_t gm_sb36bkunl16pp[22] = "the archive contains ";
const uint8_t gm_sb6c4qgs6rpfi[8] = "` names";
const uint8_t gm_sb9fu6ufbt9g1[17] = "\012    gamma test ";
const uint8_t gm_sbapuchngtvak[28] = "variant `{}` has no payload";
const uint8_t gm_sbd6ket0ql5ab[9] = "<global>";
const uint8_t gm_sbf97lnc5053k[10] = "const {}\012";
const uint8_t gm_sbgl5dgur8udg[7] = "module";
const uint8_t gm_sbgqae2tm3q08[39] = "{}{}GM_RUN_EXPORT(gm_xt{}); return {};";
const uint8_t gm_sbim95dtkmqmv[49] = "`#bits` needs an unsigned integer type, not `{}`";
const uint8_t gm_sbk48vc8h32c1[9] = "--target";
const uint8_t gm_sbn0999b7p1ph[83] = "`on` gives a stack to fibers, but none of these handlers handles a `ctl` operation";
const uint8_t gm_sbogjvj4tk89h[37] = "    gm_fiber_finish(fb);\012#undef F\012}\012";
const uint8_t gm_sc06resjcdhg4[19] = "the returned value";
const uint8_t gm_sc12loraoaq3m[7] = " says ";
const uint8_t gm_sc3bqijmg4vn7[14] = "make_switches";
const uint8_t gm_sc3p6dp1skc87[8] = "{}.used";
const uint8_t gm_sc5aaou69jljp[10] = "gm_c{}_{}";
const uint8_t gm_sc71n5mgucblh[50] = "expected `]` to close the array length, found `,`";
const uint8_t gm_sc9goq69s6n9d[37] = "while (!__atomic_compare_exchange_n(";
const uint8_t gm_scb853lmgr58k[6] = "Floor";
const uint8_t gm_scbh32nemcals[39] = "atomic operations on more than 64 bits";
const uint8_t gm_sce79e7st00ad[4] = "</h";
const uint8_t gm_scfppf8naer38[21] = " has no dependency `";
const uint8_t gm_sch7ep6ht4utr[58] = "`{}` is not a target triple (such as `aarch64-linux-gnu`)";
const uint8_t gm_schn9bp2k5kqo[47] = " a;\012    GM_ST(void *, (uint8_t *)&a, (void *)(";
const uint8_t gm_scj8qp34gs3m8[58] = "a program has at most one `#trap_hook` function (\302\2473.7.1)";
const uint8_t gm_scogrgnqo3tpu[22] = "allocation alignment ";
const uint8_t gm_sct0vr0h329vl[43] = "internal error: an unknown global variable";
const uint8_t gm_scuk06k7bptec[12] = "gm_nt_marks";
const uint8_t gm_scuuurra3objj[133] = "a `break` cannot give a second-class value, which may use locals of the frames it leaves; use a function pointer `^fn(\342\200\246)` (\302\24711.6)";
const uint8_t gm_scvhpklutvpjg[4] = "not";
const uint8_t gm_sd323o3qr3mfd[64] = "` is made by slicing an array or by `.make(n)`, not constructed";
const uint8_t gm_sd5g4r2t5gcbk[25] = "`sha256` of dependency `";
const uint8_t gm_sd97d6kmlmb3h[30] = "`with \342\200\246 on` at compile time";
const uint8_t gm_sda1bf43v6985[10] = "    if (!";
const uint8_t gm_sdad15q200tmk[4] = "-dM";
const uint8_t gm_sdbocdqbukr6k[77] = "`f16` needs a C compiler with `_Float16`, which this target's compiler lacks";
const uint8_t gm_sddnsndqgnosl[31] = "` is not a valid memory order ";
const uint8_t gm_sdgiuincq4rs9[34] = "gm_format_spec(&{}, {}, {}, &{});";
const uint8_t gm_sdjk9c005ec9t[13] = "cannot read ";
const uint8_t gm_sdl8tumkl2cie[24] = "compiler/native/dump.gm";
const uint8_t gm_sdle7podd8151[45] = " an integer, float, `bool` or pointer, not `";
const uint8_t gm_sdmsp4uj7a7m6[18] = "gm_safe_stack_pop";
const uint8_t gm_sdq6l7oddjqfe[12] = "AtomicStore";
const uint8_t gm_sdsrtcf8ng48d[6] = " \342\206\222 ";
const uint8_t gm_sdt9q53qgnu87[7] = " = \342\200\246";
const uint8_t gm_sdtdaesvk7dfl[8] = "{}.{}.c";
const uint8_t gm_sdtthp48kia81[5] = "uint";
const uint8_t gm_sdv6tt97thssp[22] = "static const gm_tmpl ";
const uint8_t gm_se0kk0u6b53ko[6] = " = 1;";
const uint8_t gm_se43ddanqan26[38] = "for (size_t {} = 0; {} < {}; {}++) {{";
const uint8_t gm_sea3fo99uorj3[15] = "[0] != 0) == (";
const uint8_t gm_seb2o268bfiia[11] = "{template}";
const uint8_t gm_seccpktgmrevt[2] = "#";
const uint8_t gm_sech7am46drki[16] = "` is not a type";
const uint8_t gm_sed64s2n0ri16[52] = "this loop's value is `{}`, so `break` needs a value";
const uint8_t gm_see8vnu57d7bv[62] = "`or` needs an optional or a result on its left, but this is `";
const uint8_t gm_seidpmiq51gtp[60] = "the `{}` declaration `{}` mentions the {} type `{}` (\302\2473.3)";
const uint8_t gm_sekmbu83qkg9c[44] = "    (void)r;\012    gm_flush();\012    return 0;\012";
const uint8_t gm_selnb2co583fc[6] = ") && ";
const uint8_t gm_serd0h8povggs[12] = "</td></tr>\012";
const uint8_t gm_sf1hl3n20st3g[37] = "slices have no method `.{}` (\302\24721.3)";
const uint8_t gm_sf1qp7r4ktsd1[11] = "reduce_max";
const uint8_t gm_sf42bd5sk6816[26] = "(__builtin_convertvector(";
const uint8_t gm_sf4838dfeuobc[14] = ", subdir = {}";
const uint8_t gm_sf76hs71uqrav[11] = "vm_builtin";
const uint8_t gm_sf8fqqp3uol4k[5] = "*%{}";
const uint8_t gm_sfauuilfpmnhr[9] = "\012    ))\012";
const uint8_t gm_sfde9lsgge1ld[26] = "compiler/interp/format.gm";
const uint8_t gm_sffbik0ast0lg[53] = "targets {}-byte pointers; only 4 and 8 are supported";
const uint8_t gm_sfi2ha42r1nr2[2] = "@";
const uint8_t gm_sfkmkcagsnqnb[7] = "params";
const uint8_t gm_sfmiq36kj1enk[10] = "({} != 0)";
const uint8_t gm_sfn9k9vgl9ged[28] = "` has no variant carrying `";
const uint8_t gm_sfr07t5ejnq1o[13] = "align_offset";
const uint8_t gm_sfrdbcc53tuv9[18] = "` has lanes 0 to ";
const uint8_t gm_sfs2er8pil2af[11] = "prelude.gm";
const uint8_t gm_sftkp1r7uetfv[10] = "-lshell32";
const uint8_t gm_sftsgqmuh85ap[54] = "`#tied` needs a result that can hold a pointer, but `";
const uint8_t gm_sfuh3dki1la7r[32] = "and a type after the field name";
const uint8_t gm_sg344a2p7u6i6[6] = "</td>";
const uint8_t gm_sg3tbh7ao0hd4[14] = "pass it on: `";
const uint8_t gm_sg4kirhst3a6p[15] = "gm_trap_unwrap";
const uint8_t gm_sg7i6m1frjk5n[63] = "`#link_name` applies to a member of a `foreign` block (\302\24719.2)";
const uint8_t gm_sgcuckp03jlhp[23] = "expected a struct type";
const uint8_t gm_sgdhopeojn2e4[50] = "too many quotes at the end of a multi-line string";
const uint8_t gm_sghautilepqio[13] = "for-each-ref";
const uint8_t gm_sgks95jf6fs73[21] = "` does not satisfy `";
const uint8_t gm_sgme8q1t414rd[19] = "{}({}, {}, {}, {})";
const uint8_t gm_sgmhc3klfmn46[5] = "int ";
const uint8_t gm_sgminksoshi0o[5] = "Fill";
const uint8_t gm_sgpdmvc9s0d2p[3] = "is";
const uint8_t gm_sgpn27p7jhj9p[12] = "(uint8_t){}";
const uint8_t gm_sgpp0p44ddknc[76] = "` cannot be spread: its length depends on a compile-time parameter (\302\24711.4)";
const uint8_t gm_sgss6c25d4d3i[18] = "((uintptr_t){}{})";
const uint8_t gm_sgtas2136hsl5[36] = "`{}` is declared `#invalidates({})`";
const uint8_t gm_sgtriqnjufjbf[10] = "FsSetMode";
const uint8_t gm_sgug8jg088d4p[29] = "expected `IoError!()`, found";
const uint8_t gm_sguqrpr7akp41[28] = "type `{}` has no element {}";
const uint8_t gm_sgvhjfacilshn[9] = ", zero: ";
const uint8_t gm_sh01rb1u2jpfs[19] = "fma on a non-float";
const uint8_t gm_sh09ul4fvjk00[36] = "a package entry needs a string `{}`";
const uint8_t gm_sh0fsro8kchj4[52] = "no version tag of {} satisfies the requirements: {}";
const uint8_t gm_sh3f6cabpefdd[30] = "    ((uint8_t *)&{})[{}] = 1;";
const uint8_t gm_shaig3doj1bg7[5] = "__{}";
const uint8_t gm_shb5dhf7pftn9[17] = "import cycle: {}";
const uint8_t gm_shfae2hkjlb47[15] = "invalid mode `";
const uint8_t gm_shgnbj7sh9gfu[11] = "fc_l{}.cap";
const uint8_t gm_shhr567jcclrl[10] = "note: {}\012";
const uint8_t gm_shr2dul5unlgn[16] = "static uint8_t ";
const uint8_t gm_shrkv4i47o0j1[22] = "prefer-typed-constant";
const uint8_t gm_shsv7bl83q04d[9] = "[]const ";
const uint8_t gm_shv6bje346670[30] = "an aggregate held in a scalar";
const uint8_t gm_shvaf7mhj71uv[13] = "gm_nt_div128";
const uint8_t gm_si3qm04ntebij[6] = "Win64";
const uint8_t gm_si4j8sh2qika1[3] = "//";
const uint8_t gm_si57nml2olpcu[109] = "only a `fn` operation can have a default result; an `esc` or `ctl` operation needs a clause in every handler";
const uint8_t gm_si6sj8l0mvqv6[10] = "appendix ";
const uint8_t gm_si9au686nglna[8] = "shorten";
const uint8_t gm_sie9phnhh4ub6[11] = "{} error{}";
const uint8_t gm_sihr7qmh227og[26] = "#define GM_RUN_MAIN {}\012{}";
const uint8_t gm_siic7p394dov6[13] = "(no message)";
const uint8_t gm_sij6bc8bh95o1[59] = "internal error: a `ctl` operation of a `with` without `on`";
const uint8_t gm_sipl3sadnsplu[8] = ".ptr, &";
const uint8_t gm_sit8u7uppaik9[7] = "FsStat";
const uint8_t gm_sitcmrrnvoedc[55] = "invalid {} name `{}`: it is the name of a builtin type";
const uint8_t gm_sitdk9ha0of5a[27] = "the key is already defined";
const uint8_t gm_sive7ce5krqer[18] = " values are given";
const uint8_t gm_sj3m78jf2dftr[24] = "textDocument/references";
const uint8_t gm_sj4n6nvsgq2jn[43] = "`trap` takes one optional message argument";
const uint8_t gm_sj5ha5gvjvdal[27] = "(const uint64_t *a);\012void ";
const uint8_t gm_sj7ekh5fmerq5[11] = "gm_sptr sp";
const uint8_t gm_sjaeqf6f3s51a[45] = "`--older-than` needs a number of days, not `";
const uint8_t gm_sjc9ao9066c7n[33] = "invalid digit `{}` in {} literal";
const uint8_t gm_sjdpong463aqo[80] = ", (gm_v16u8){112,112,112,112,112,112,112,112,112,112,112,112,112,112,112,112});";
const uint8_t gm_sjef1iqti8f5h[5] = "html";
const uint8_t gm_sjetu5176c70q[213] = "GM_NOINLINE {} {{\012    {} a; memset(&a, 0, sizeof a);\012    gm_safe_val_store_ptr(a.b, a.c, {}, 0, d);\012    GM_ST(uintptr_t, a.b + {}, (uintptr_t)(n));\012    {}(cx, a, file, line, col);\012    return gm_unw.kind != 0;\012}}\012";
const uint8_t gm_sjf1ubv0c0jn1[38] = ", line);\012    GM_ST(uint32_t, loc.b + ";
const uint8_t gm_sjfcbh429vmot[9] = "NetClose";
const uint8_t gm_sjfpr08jc3ep1[23] = "return;\012gm_fprop:\012    ";
const uint8_t gm_sjj9tpks5ph4n[9] = "_i[] = {";
const uint8_t gm_sjjeprblom9gj[22] = "this handler passes `";
const uint8_t gm_sjjig60ja37ka[3] = "-%";
const uint8_t gm_sjl4446pn0dup[3] = "&F";
const uint8_t gm_sjm2j40p6489d[9] = "{} :: {}";
const uint8_t gm_sk1d0v1onojc1[8] = "fs_sync";
const uint8_t gm_sk4cv563hhed7[2] = "g";
const uint8_t gm_sk4ngmln4b1g3[21] = "`, which has no body";
const uint8_t gm_sk8csn7us23m3[9] = "fnformat";
const uint8_t gm_sk8it0s509dbd[38] = "(__builtin_convertvector({}, {}) & 1)";
const uint8_t gm_sk9dt92p27k0o[53] = "every alternative of an arm must bind the same names";
const uint8_t gm_skbsro97j503c[7] = "x86_64";
const uint8_t gm_skdpq4t6o94o2[25] = "__attribute__((ms_abi)) ";
const uint8_t gm_ske208t9o48ss[74] = "(uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)";
const uint8_t gm_ske39klqfe71k[82] = "the directory name `{}` gives the package name `{}`: {}; choose one with `--name`";
const uint8_t gm_ske6qr3raj7r9[24] = "` needs a type argument";
const uint8_t gm_skf0mm42l0tsk[17] = "inst->with_frame";
const uint8_t gm_skitebsmtce1i[34] = "` has a variant with a payload (`";
const uint8_t gm_skki6c17jgbtj[30] = "`mode` in {} must be a string";
const uint8_t gm_sko695loms78h[8] = "gm_sbv_";
const uint8_t gm_skou19srual26[10] = "--version";
const uint8_t gm_sl0kpeuro9al4[23] = "(cx->env, cx->hctx, cx";
const uint8_t gm_sl325guoc37g3[23] = " must be true or false";
const uint8_t gm_sl6fvbluu7spr[26] = "GM_LD(uintptr_t, {} + {})";
const uint8_t gm_sl6qoco6ng65l[71] = "attributes here must precede a `struct`, an array type or a `^fn` type";
const uint8_t gm_sl7o6c7t5bm7m[13] = "br-{} {} @{}";
const uint8_t gm_sl8duchojv887[24] = "native back end: block ";
const uint8_t gm_sla6dgu7p35mv[31] = "`not` takes a `bool`, not `{}`";
const uint8_t gm_slb3ondne09t1[28] = ");\012    __builtin_trap();\012}\012";
const uint8_t gm_sldehiepn7rta[6] = "{}\302\265s";
const uint8_t gm_slfk6iuc3d2pa[14] = "cannot fetch ";
const uint8_t gm_slfnv05vuf0b8[22] = "compiler/check/seq.gm";
const uint8_t gm_slh1s5ob3tkc3[68] = "{} r = __builtin_ia32_pshufb128(({}){}, s); memcpy(&{}, &r, 16); }}";
const uint8_t gm_slhn8pdajq30h[65] = "` is not a type but a generic type; apply it to its arguments: `";
const uint8_t gm_slk5snj328gko[45] = "internal error: native operation {} of `Env`";
const uint8_t gm_slndbheqo8rt3[16] = "write `{}: \342\200\246`";
const uint8_t gm_sloe55935mobb[8] = "#soa {}";
const uint8_t gm_slqq08j0fro21[31] = "checksum mismatch for package ";
const uint8_t gm_slrfv83pestqp[31] = "more than one input file given";
const uint8_t gm_sluddd1oa2j8v[54] = "destructuring needs a tuple, but this is `{}` (\302\2474.5)";
const uint8_t gm_sm12od3qhf29o[23] = "memcpy(&{}, r, {}); }}";
const uint8_t gm_sm3dios51ece1[10] = "MaskCount";
const uint8_t gm_sm7ivhk4rlbu3[29] = "    {} i{} = *({} *)&a[{}];\012";
const uint8_t gm_sm7oa350rtqnm[12] = "{}inline {}";
const uint8_t gm_sm8obe455p2d9[3] = "=>";
const uint8_t gm_sm9e81djuncnu[4] = "f32";
const uint8_t gm_smap40unho18s[19] = "static GM_LONG_FN ";
const uint8_t gm_smbkn5defd9ht[48] = "`null` matches only optionals, but this is `{}`";
const uint8_t gm_smfcg1br7cqb0[5] = "wrap";
const uint8_t gm_smht77h52se0q[45] = "    static const size_t gm_fe{}[] = {{{}}};\012";
const uint8_t gm_smhvmmegaur89[7] = "{}({})";
const uint8_t gm_smkijcjdhajsg[5] = "enum";
const uint8_t gm_smo8ffg4jq2d6[45] = " is a constant, not a compile-time parameter";
const uint8_t gm_smorejbk97kqm[65] = "`{}` is indexed by its enum, so it is sliced only whole: `a[..]`";
const uint8_t gm_smrmke0a8tkf0[120] = "unexpected character `{}` (U+{:04X}); non-ASCII characters are only allowed in comments, strings and character literals";
const uint8_t gm_smsr74eoevopl[72] = "if ((uintptr_t){} % {} != 0) gm_trap_misaligned((uintptr_t){}, {}, {});";
const uint8_t gm_smtsfm57mr30u[24] = "\012[[package]]\012name = {}\012";
const uint8_t gm_smuec3qfsdh82[10] = "ReduceMax";
const uint8_t gm_sn1seggk13bop[4] = "u))";
const uint8_t gm_snbce61m5odio[53] = "an enum's tag type must be an integer type, not `{}`";
const uint8_t gm_snbque26o7lbi[7] = "local ";
const uint8_t gm_snd30h4tliigb[12] = "0x7fffffffu";
const uint8_t gm_sni6hcs91b3qh[13] = "{}.tmp-{}.{}";
const uint8_t gm_snikqaq1mfe0u[29] = "` is supplied by two spreads";
const uint8_t gm_snil57vrv77lr[12] = "OpenOptions";
const uint8_t gm_sniofsn8cqk74[10] = ", width: ";
const uint8_t gm_snnagva49avpd[8] = "LDFLAGS";
const uint8_t gm_sno4prhi3j67n[52] = "a contract's field path goes through structs, but `";
const uint8_t gm_snupav63sairp[12] = " values are";
const uint8_t gm_snvisme5hp379[7] = "locked";
const uint8_t gm_snvn3bog96650[22] = "gm_safe_val_load_ptr(";
const uint8_t gm_so0m8vf92uemo[66] = "`@static_assert(cond, \"message\")` takes a condition and a message";
const uint8_t gm_so2hmicihnte8[25] = "if (k{} == {}->n) break;";
const uint8_t gm_so5q4maooc958[35] = "does not define __SIZEOF_POINTER__";
const uint8_t gm_so7oqi7vob9ku[17] = "</body>\012</html>\012";
const uint8_t gm_so9058pu6kgi6[43] = "the C back end cannot translate {} in `{}`";
const uint8_t gm_so97uarpe8rtg[9] = "Listener";
const uint8_t gm_sobcm12sogdng[5] = "cond";
const uint8_t gm_sockrjemj2if8[61] = ".pushsection \".debug_gdb_scripts\", \"MS\",%progbits,1\012.byte 4\012";
const uint8_t gm_soduqpin16t7d[6] = "decls";
const uint8_t gm_sofgn7ilt7vsg[17] = "GM_NOINLINE {};\012";
const uint8_t gm_sogkbe8nre26a[17] = "unknown option `";
const uint8_t gm_sohcj0rggg07e[51] = "`try` needs an optional or a result, but this is `";
const uint8_t gm_soj5b6opbh60v[10] = "    if ((";
const uint8_t gm_sojrsac6g2l0o[3] = "ss";
const uint8_t gm_sonht3t87vai7[9] = "__mips64";
const uint8_t gm_soofuqhnovv5o[5] = "warn";
const uint8_t gm_sopjc7gjg0pgu[32] = "the archive contains the path `";
const uint8_t gm_soq23gh29j9aj[62] = "slice bound {} is out of bounds: `{}` has {} elements (\302\2477.9)";
const uint8_t gm_soqr0md31pcm7[38] = "`: it is part of the standard library";
const uint8_t gm_souosds7adra9[36] = "{{ {} gm_r = F.ret; {}return {}; }}";
const uint8_t gm_sp0bci8i8o3nt[3] = "up";
const uint8_t gm_sp0l171g2m7ho[25] = "compiler/interp/fiber.gm";
const uint8_t gm_sp31upgdgohve[61] = "`x{}` unwraps {}; this is `{}`, which `x{}` unwraps (\302\24710.3)";
const uint8_t gm_sp5mk8jqu8dn0[70] = "this default depends on itself; the cycle cannot be evaluated (\302\2473.4)";
const uint8_t gm_sp6s13hdc6c0b[4] = "Raw";
const uint8_t gm_sp7351fukevmv[29] = "(uint8_t)__builtin_isinf({})";
const uint8_t gm_sp7me12frc01v[22] = "too many sub-patterns";
const uint8_t gm_sp89n0q56psee[36] = "{}{}gm_poison(&F, 0xDD, sizeof F); ";
const uint8_t gm_spa1rds0jje3m[66] = "(({})gm_safe_check_fn(code, {}ULL, NULL, 0, 0))(env, cx, NULL, a)";
const uint8_t gm_spbhhmdbp335u[4] = "; }";
const uint8_t gm_spcl9lgniu1he[18] = " cannot be hashed";
const uint8_t gm_spgsforhruitc[30] = "str: count of an empty needle";
const uint8_t gm_spi8n2atkg603[17] = "assertion failed";
const uint8_t gm_spica4gaklfma[27] = "`@{}` takes {} argument(s)";
const uint8_t gm_spit8mdn0781q[26] = "compiler/interp/interp.gm";
const uint8_t gm_splq0kkmd3hj2[31] = "`--jobs` needs a number, not `";
const uint8_t gm_spm2jl95nufmm[51] = "gm_trap(\"no match arm matched the scrutinee\", {});";
const uint8_t gm_spm7tm8a050b3[7] = "result";
const uint8_t gm_spnad0ot4gagr[10] = " (\302\24711.6)";
const uint8_t gm_spot2fttpejmn[17] = "gm_safe_sys_end(";
const uint8_t gm_spr274eleu2lj[4] = "Add";
const uint8_t gm_spskhsf5tnedj[10] = "NetAccept";
const uint8_t gm_spspe7tb8bsr3[8] = "Regular";
const uint8_t gm_sptdha4k0lqe6[55] = "; `.make_fill(n, x)` gives every element the value `x`";
const uint8_t gm_sq2lnuj9fmtak[18] = "` is used after `";
const uint8_t gm_sq76oorqdc8ip[20] = "if ({}.len != 0) {{";
const uint8_t gm_sq800qhfmpfk7[39] = ";\012    const uint8_t *pa = a, *pb = b;\012";
const uint8_t gm_sq9i3vfk7nqs8[10] = "source = ";
const uint8_t gm_sqa0b48i8mvk7[6] = "Slice";
const uint8_t gm_sqf5m57l1ua5d[27] = "the template writes value ";
const uint8_t gm_sqff0ip0bl7lp[15] = "{}.{}.tmp-{}.c";
const uint8_t gm_sqfsba89a30n8[26] = "the C compiler failed on ";
const uint8_t gm_sqgpum1ivl6m3[30] = "gm_safe_local_end(&F.fc_l{});";
const uint8_t gm_sqjomq37io03j[151] = "` is declared inside a function and cannot refer to a type or value parameter of that function; it would be a different type in every instance (\302\2473.5)";
const uint8_t gm_sql1qe620spbq[23] = "))GM_PTR_UNTAG(code))(";
const uint8_t gm_sqlpqagi4dpk1[38] = "{} has no tag `{}` (required by `{}`)";
const uint8_t gm_sqmifqg6egoj0[41] = "`{}` of dependency `{}` must be a string";
const uint8_t gm_sqpev88g6capg[9] = "variadic";
const uint8_t gm_sqtabum90d47u[10] = "return up";
const uint8_t gm_squ601q9vv2so[33] = "the {} `{}` is not written in {}";
const uint8_t gm_sr0sh5asl4po7[22] = "{} {}, {}, {} ({} {})";
const uint8_t gm_sr244s00qj01d[3] = ")`";
const uint8_t gm_sr3arqfjtko1m[16] = "{}--> {}:{}:{}\012";
const uint8_t gm_sr3lr7c9psgf2[12] = "gm_run_main";
const uint8_t gm_sr5cp3nm5h6c0[10] = "    {}{}\012";
const uint8_t gm_sr5mr0r3jci3n[12] = "thread_main";
const uint8_t gm_sr7v35jj0uv3i[38] = "every field of a `union` needs a type";
const uint8_t gm_src5778gpfoh9[9] = "HeapFree";
const uint8_t gm_srh29phg8b30r[4] = "\357\273\277";
const uint8_t gm_srjh1vh9n4las[87] = "a clause of a `fn` operation can only produce a value; it cannot `break` or `continue`";
const uint8_t gm_srne5d503fcjg[5] = "try ";
const uint8_t gm_srof610t1er1p[26] = "((gm_hval){(void *)&F.h, ";
const uint8_t gm_sropo1941pvlt[16] = "kind = GM_K_INT";
const uint8_t gm_srs84t3n56p1c[8] = "<arg{}>";
const uint8_t gm_sru5s20jprgc9[12] = "coverage-{}";
const uint8_t gm_srundlmqvm06p[60] = "internal error: a template parameter without a string value";
const uint8_t gm_ss0g40l133d39[13] = "); i++) if (";
const uint8_t gm_ss17pl6c176vq[21] = "write `try (x {} y)`";
const uint8_t gm_ss3tu1f38tkcj[6] = "bool ";
const uint8_t gm_ss8448efddk3m[32] = "((gm_hval){{(void *)&F.h, {}}})";
const uint8_t gm_ss9vejkjk46sd[55] = "`#{}` goes directly before a `struct` literal (\302\24720.2)";
const uint8_t gm_ssbg0bg772d67[5] = "char";
const uint8_t gm_ssg5cub3gqpc7[13] = "value-param ";
const uint8_t gm_sshcu4jcjqdor[20] = "missing-invalidates";
const uint8_t gm_ssjbg3vbpsevf[26] = ");\012        gm_safe_write(";
const uint8_t gm_ssjosr2mioid4[12] = "count_reads";
const uint8_t gm_ssnbfdfepobre[6] = "if {}";
const uint8_t gm_ssnsddtjt3gpa[35] = ")` would convert from its own type";
const uint8_t gm_sso3tuh819o23[9] = "fs_lstat";
const uint8_t gm_ssq1no648r8mj[63] = "}`: expected `[[fill]align][+][#][0][width][.precision][kind]`";
const uint8_t gm_ssuuud2f0uns5[9] = ", kind: ";
const uint8_t gm_ssv4b4nk9mo97[70] = "typedef struct {{ _Alignas({}) uint8_t b[{}]; uint64_t c[{}]; }} {};\012";
const uint8_t gm_ssvbolqr7ffp2[40] = "); gamma.lock was edited or the cached ";
const uint8_t gm_st141qqeoblhf[42] = "    {} loc; memset(&loc, 0, sizeof loc);\012";
const uint8_t gm_st2dnokm1h0jd[5] = "cont";
const uint8_t gm_st2tqp657i86j[8] = "box_mut";
const uint8_t gm_st88sqv2u9dqh[8] = "get_ptr";
const uint8_t gm_st984in2akmmc[43] = "`{}` cannot appear in a deferred statement";
const uint8_t gm_st9bd6l6qk9pk[33] = "    GM_ST(uint32_t, (uint8_t *)&";
const uint8_t gm_st9g0aublffth[18] = "unsigned __int128";
const uint8_t gm_sta9bvnin7dlr[36] = "defaults of fields of generic types";
const uint8_t gm_stbuagagnsakl[37] = "((((unsigned __int128)1) << {}) - 1)";
const uint8_t gm_stdehenbgfc4h[13] = "isIncomplete";
const uint8_t gm_stehckgkel3je[59] = "`v.shuffle(w, \342\200\246)` takes a `w` of the same type as `v`, `";
const uint8_t gm_sthdvlm5ppio1[73] = "; to trap when memory runs out instead, install `trapping(\342\200\246)` (\302\24715.2)";
const uint8_t gm_stivl0smu8eq0[9] = "IntWiden";
const uint8_t gm_stl47boisb31o[11] = "net_accept";
const uint8_t gm_stm8v8ngvll3q[16] = "write-deferred ";
const uint8_t gm_stnlf4pvbut1c[3] = "!=";
const uint8_t gm_stntm4cqqrhf7[7] = "_slice";
const uint8_t gm_stomoc12qhmk1[14] = ", (uintptr_t)";
const uint8_t gm_stpkldc5dmf71[33] = "cannot negate a boolean constant";
const uint8_t gm_su2nh9k6p349e[7] = ".cap})";
const uint8_t gm_su2u36h2h63ig[12] = "))) return ";
const uint8_t gm_su4aje74nkg3o[51] = "` is a reserved type name and cannot be redeclared";
const uint8_t gm_su6il7ugmnq2g[48] = "missing argument for the parameter `{}` of `{}`";
const uint8_t gm_su6oav9vpqcnu[17] = "invalid free of ";
const uint8_t gm_sub8b9nf0ms2i[104] = "`@fiber` needs a function pointer `^fn(a: A) -> never needs \342\200\246` with the C calling convention, found `";
const uint8_t gm_sub9rknupld7d[52] = "the integer {} is not exactly representable as `{}`";
const uint8_t gm_suchjkpnapepi[5] = "br @";
const uint8_t gm_sucsarpa3psmp[55] = "        gm_buf_push(&b, \"\\n\", 1);\012        gm_flush();\012";
const uint8_t gm_sud6d85d454o1[42] = "function literal parameters must be named";
const uint8_t gm_sue9kqmk98bh9[34] = "missing argument: the {} takes {}";
const uint8_t gm_suhjpsuq2s02n[8] = "memmove";
const uint8_t gm_sujfl2e5uresm[16] = "gm_nt_store_ptr";
const uint8_t gm_sukutl224cgkm[8] = "addr-of";
const uint8_t gm_sum9vj65rg4jb[4] = "fn(";
const uint8_t gm_sumto7rdk1m48[8] = "generic";
const uint8_t gm_suoh6347gsbtl[35] = "; add words to narrow the search.\012";
const uint8_t gm_sup9af88eqfm1[25] = "`subdir` of dependency `";
const uint8_t gm_suv2tallru6a1[2] = "A";
const uint8_t gm_sv19dj08f7d6b[45] = "{}({}, 0xcbf29ce484222325ULL ^ (uint64_t){})";
const uint8_t gm_sv37f1q5tdoos[19] = "this operator on `";
const uint8_t gm_sv6h8nbmp8kl9[10] = "f\017\037\204\000\000\000\000\000";
const uint8_t gm_sv8kut1k0k2r1[18] = "#invalidates({})\012";
const uint8_t gm_svae827kgd09h[54] = "a constant's type is written as an annotation: `{}{}`";
const uint8_t gm_svbe9btc37i4e[13] = "No such file";
const uint8_t gm_svgcbjjsthgn8[10] = "SpreadErr";
const uint8_t gm_svgqk0opgf2oj[60] = ") == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, \"";
const uint8_t gm_svgsom6hbqtcn[40] = "    return GM_RUN_MAIN(gm_entry0, cx);\012";
const uint8_t gm_svlu840bnmh08[10] = "GM_COVER(";
const uint8_t gm_svm0rfaqk3b2q[4] = "..=";
const uint8_t gm_svn0tfk5ehe5n[48] = "`return` is not allowed in a deferred statement";
const uint8_t gm_svo0v47tsnb8b[14] = "` needs `url`";
const uint8_t gm_svqbt6tnehohi[14] = " placeholders";
const uint8_t gm_svqdrhms9i231[7] = "effect";
const uint8_t gm_svsrf8f1ffs0s[7] = "memset";
void *const gm_hdjacf2443bu_sjsa68r[] = {(void *)gm_dtjacf2443bu_sjsa68r_0, (void *)gm_dtjacf2443bu_sjsa68r_1};
void *const gm_hl0rv6t1kjg3[] = {(void *)gm_f_for_body_piee3rm};
void *const gm_hl16h25b5i0s[] = {(void *)gm_f_for_body_3fakkhl};
void *const gm_hl3ah26t1c6s[] = {(void *)gm_f_for_body_gcnvm2l};
void *const gm_hl461s7lla90[] = {(void *)gm_f_for_body_vlsplip};
void *const gm_hl5d2pdimfj1[] = {(void *)gm_f_for_body_d6q592e};
void *const gm_hl6srek0vftc[] = {(void *)gm_f_for_body_45c7fbe};
void *const gm_hl9njjuoe6v6[] = {(void *)gm_f_for_body_6ngvuvq};
void *const gm_hln4hkm5bfv5_sso7d0d[] = {(void *)gm_f_for_body_p188o2j_sso7d0d};
