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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_b16_8 f3; } gm_t26d2uc07m5o2;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; } gm_t2p74ki8sl4an;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_tg9l3k9j9m9b9;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; gm_tl874t2atnlh3 f3; } gm_tis7ttivmj935;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tllos8achgacq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t f3; uint8_t pe[2]; } gm_tppdoi1slt2pr;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_tl874t2atnlh3 f2; gm_b16_8 f3; } gm_tt384v6n8ojib;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t pe[3]; } gm_tt7dbdq4n1egc;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_tl874t2atnlh3 f4; uint8_t f5; uint8_t pe[3]; } gm_ttdo9s41hoeoa;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t26d2uc07m5o2) == 48 && _Alignof(gm_t26d2uc07m5o2) == 8 && offsetof(gm_t26d2uc07m5o2, f0) == 0 && offsetof(gm_t26d2uc07m5o2, f1) == 16 && offsetof(gm_t26d2uc07m5o2, f2) == 28 && offsetof(gm_t26d2uc07m5o2, f3) == 32, "layout of `(name: string, span: Span, vis: Visibility, what: string)`");
_Static_assert(sizeof(gm_t2p74ki8sl4an) == 24 && _Alignof(gm_t2p74ki8sl4an) == 4 && offsetof(gm_t2p74ki8sl4an, f0) == 0 && offsetof(gm_t2p74ki8sl4an, f1) == 12, "layout of `(Span, Span)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; } gm_t6htphat2tk14;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { void * f0; uint8_t f1; uint8_t p2[7]; gm_ti1pf1a08scv7 f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_ti1pf1a08scv7 f6; gm_trqfvmjtt4sij f7; } gm_t9ao26jkthgq1;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tg9l3k9j9m9b9) == 72 && _Alignof(gm_tg9l3k9j9m9b9) == 8 && offsetof(gm_tg9l3k9j9m9b9, f0) == 0 && offsetof(gm_tg9l3k9j9m9b9, f1) == 16 && offsetof(gm_tg9l3k9j9m9b9, f2) == 32 && offsetof(gm_tg9l3k9j9m9b9, f3) == 48 && offsetof(gm_tg9l3k9j9m9b9, f4) == 64, "layout of `Dangling`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tppdoi1slt2pr v0; gm_t08olq97rscn3 v1; gm_tt384v6n8ojib v2; gm_tt7dbdq4n1egc v3; gm_toceffb697p0u v4; gm_tl874t2atnlh3 v5; gm_t26d2uc07m5o2 v6; gm_tllos8achgacq v7; gm_tis7ttivmj935 v8; gm_ttdo9s41hoeoa v9; gm_tt384v6n8ojib v10; gm_tt384v6n8ojib v11; gm_tl874t2atnlh3 v12; gm_tl874t2atnlh3 v13; gm_t2p74ki8sl4an v14; gm_t2p74ki8sl4an v15; } f1; } gm_ti4vqlmblhmla;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tis7ttivmj935) == 56 && _Alignof(gm_tis7ttivmj935) == 8 && offsetof(gm_tis7ttivmj935, f0) == 0 && offsetof(gm_tis7ttivmj935, f1) == 16 && offsetof(gm_tis7ttivmj935, f2) == 32 && offsetof(gm_tis7ttivmj935, f3) == 44, "layout of `(span: Span, name: string, local: Span, origin: Span)`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
_Static_assert(sizeof(gm_tllos8achgacq) == 64 && _Alignof(gm_tllos8achgacq) == 8 && offsetof(gm_tllos8achgacq, f0) == 0 && offsetof(gm_tllos8achgacq, f1) == 16 && offsetof(gm_tllos8achgacq, f2) == 32 && offsetof(gm_tllos8achgacq, f3) == 48, "layout of `DvError`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tppdoi1slt2pr) == 32 && _Alignof(gm_tppdoi1slt2pr) == 8 && offsetof(gm_tppdoi1slt2pr, f0) == 0 && offsetof(gm_tppdoi1slt2pr, f1) == 16 && offsetof(gm_tppdoi1slt2pr, f2) == 28 && offsetof(gm_tppdoi1slt2pr, f3) == 29, "layout of `(name: string, span: Span, param: bool, assigned: bool)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; uint32_t f2; uint32_t f3; } gm_trog4c0r80oe0;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt384v6n8ojib) == 56 && _Alignof(gm_tt384v6n8ojib) == 8 && offsetof(gm_tt384v6n8ojib, f0) == 0 && offsetof(gm_tt384v6n8ojib, f1) == 16 && offsetof(gm_tt384v6n8ojib, f2) == 28 && offsetof(gm_tt384v6n8ojib, f3) == 40, "layout of `(name: string, span: Span, item: Span, what: string)`");
_Static_assert(sizeof(gm_tt7dbdq4n1egc) == 28 && _Alignof(gm_tt7dbdq4n1egc) == 4 && offsetof(gm_tt7dbdq4n1egc, f0) == 0 && offsetof(gm_tt7dbdq4n1egc, f1) == 12 && offsetof(gm_tt7dbdq4n1egc, f2) == 24, "layout of `(span: Span, operand: Span, same: bool)`");
_Static_assert(sizeof(gm_ttdo9s41hoeoa) == 80 && _Alignof(gm_ttdo9s41hoeoa) == 8 && offsetof(gm_ttdo9s41hoeoa, f0) == 0 && offsetof(gm_ttdo9s41hoeoa, f1) == 16 && offsetof(gm_ttdo9s41hoeoa, f2) == 32 && offsetof(gm_ttdo9s41hoeoa, f3) == 48 && offsetof(gm_ttdo9s41hoeoa, f4) == 64 && offsetof(gm_ttdo9s41hoeoa, f5) == 76, "layout of `DvFinding`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { uint64_t f0; gm_tmb01slovb6mb f1; } gm_tv6kfc58ckdtk;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t6htphat2tk14) == 8 && _Alignof(gm_t6htphat2tk14) == 1 && offsetof(gm_t6htphat2tk14, f0) == 0 && offsetof(gm_t6htphat2tk14, f1) == 2 && offsetof(gm_t6htphat2tk14, f2) == 4 && offsetof(gm_t6htphat2tk14, f3) == 6, "layout of `(BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9ao26jkthgq1) == 304 && _Alignof(gm_t9ao26jkthgq1) == 8 && offsetof(gm_t9ao26jkthgq1, f0) == 0 && offsetof(gm_t9ao26jkthgq1, f1) == 8 && offsetof(gm_t9ao26jkthgq1, f2) == 16 && offsetof(gm_t9ao26jkthgq1, f3) == 80 && offsetof(gm_t9ao26jkthgq1, f4) == 120 && offsetof(gm_t9ao26jkthgq1, f5) == 160 && offsetof(gm_t9ao26jkthgq1, f6) == 200 && offsetof(gm_t9ao26jkthgq1, f7) == 264, "layout of `Checked`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(usize, ParamInfo)`");
_Static_assert(sizeof(gm_ti4vqlmblhmla) == 88 && _Alignof(gm_ti4vqlmblhmla) == 8 && offsetof(gm_ti4vqlmblhmla, f0) == 0 && offsetof(gm_ti4vqlmblhmla, f1) == 8, "layout of `Finding`");
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tcc1rq4n1avb2 f0; gm_tqetrgo0q24b5 f1; } gm_tnj5d9tbrd5hq;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trog4c0r80oe0) == 48 && _Alignof(gm_trog4c0r80oe0) == 8 && offsetof(gm_trog4c0r80oe0, f0) == 0 && offsetof(gm_trog4c0r80oe0, f1) == 16 && offsetof(gm_trog4c0r80oe0, f2) == 40 && offsetof(gm_trog4c0r80oe0, f3) == 44, "layout of `TestCase`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tv6kfc58ckdtk) == 48 && _Alignof(gm_tv6kfc58ckdtk) == 8 && offsetof(gm_tv6kfc58ckdtk, f0) == 0 && offsetof(gm_tv6kfc58ckdtk, f1) == 8, "layout of `(usize, LocalDecl)`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tnj5d9tbrd5hq) == 56 && _Alignof(gm_tnj5d9tbrd5hq) == 8 && offsetof(gm_tnj5d9tbrd5hq, f0) == 0 && offsetof(gm_tnj5d9tbrd5hq, f1) == 8, "layout of `Slot((u32, u32), Use)`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t6c63nqn0p47o v0; } f1; } gm_tpvb4j5d0u97f;
_Static_assert(sizeof(gm_tpvb4j5d0u97f) == 120 && _Alignof(gm_tpvb4j5d0u97f) == 8 && offsetof(gm_tpvb4j5d0u97f, f0) == 0 && offsetof(gm_tpvb4j5d0u97f, f1) == 8, "layout of `DeclState`");
struct gm_fr_analyze_np1m50h {
    gm_frame h;
    gm_t9ao26jkthgq1 l4; /* c */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_assigned_53ipnmg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_binds_busqeo0 {
    gm_frame h;
    void * l0; /* c */
    uint32_t l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_block_stmts_c2nnk6m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bool_lit_q44074e {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_contains_14ai471 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_pi1jlgk {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_behvl9q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gk4cjgd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gm6v230 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_i9dbui1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_kge4ibg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_otc7v7a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_d52qdr4 {
    gm_frame h;
    gm_tqetrgo0q24b5 l2; /* default */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_fiugfbe {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_eq_60fjn21 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    uint8_t ret;
};
struct gm_fr_equal_78mfdqc {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
};
struct gm_fr_file_ok_10cjeqm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_find_c753csd {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_dlnutct {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_efqiqfc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_5fco664 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_a2c3lfr {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_ejcgn1t {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_k5ap8tj {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_iegifbl {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_aogdn61 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_15 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_65 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_o40bhnh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_generic_of_1861hm9 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_ptr_1a4voen {
    gm_frame h;
    void * ret;
};
struct gm_fr_get_q3uemcr {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_rlnefnq {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_g30vsdr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_ur1blrg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_has_test_nod3mqm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hash_map_t9h7o8p {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_tvpcibu {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_is_array_p7ehais {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_check_nf6emlf {
    gm_frame h;
    void * l0; /* c */
    gm_tsth9qu1dv0g3 l4; /* callee */
    gm_tddtjfggdat0d l8; /* t */
    gm_tddtjfggdat0d l9; /* t */
    uint8_t ret;
};
struct gm_fr_is_decl_used_oldf2ja {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_used_outside_tbk81ks {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_d5vn1ip {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_qasrbu4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_a8a5e8m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_hj5j24t {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_1aqn740 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fsi5en1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_k5efes8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v9rkbv6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mutate_oi1s4vs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_needless_pub_jqsnq13 {
    gm_frame h;
    gm_tkacitepg5fk0 l11; /* a */
    gm_tv2uf4leil5hq l12; /* b */
    gm_tpvb4j5d0u97f l13; /* state */
    gm_t6c63nqn0p47o l14; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_path_eq_l3qbb7v {
    gm_frame h;
    gm_tbil905j7kv47 l20; /* x */
    gm_tbil905j7kv47 l21; /* y */
    uint8_t ret;
};
struct gm_fr_possible_dangling_addres_d403vr0 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* found */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_rqlbv1e {
    gm_frame h;
    gm_ti4vqlmblhmla l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s4q134v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_sgikgd8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_3g1tdpr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_he2q4rq {
    gm_frame h;
    gm_tqetrgo0q24b5 l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3n5udep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_p6p5ugs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vm8t3ct {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_root_oq23mha {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_run_checks_c17ks6r {
    gm_frame h;
    gm_b16_8 l1; /* scoped */
    gm_trqfvmjtt4sij l4; /* fn_decl */
    gm_t6c63nqn0p47o l10; /* v */
    gm_trqfvmjtt4sij l12; /* test_bodies */
    gm_trog4c0r80oe0 l15; /* t */
    gm_trqfvmjtt4sij l16; /* test_calls */
    gm_trqfvmjtt4sij l22; /* calls */
    gm_trqfvmjtt4sij l37; /* calls */
    gm_trog4c0r80oe0 l51; /* t */
    gm_ttdo9s41hoeoa l56; /* x */
    gm_t6c63nqn0p47o l61; /* v */
    gm_trqfvmjtt4sij l65; /* missing */
    gm_t5v0c8ia6a5mo l74; /* q */
    gm_trqfvmjtt4sij l80; /* dangling */
    gm_tg9l3k9j9m9b9 l83; /* d */
    gm_tmb01slovb6mb l89; /* l */
    gm_tv2uf4leil5hq l103; /* b */
    gm_tkacitepg5fk0 l107; /* a */
    gm_tpvb4j5d0u97f l108; /* state */
    gm_t6c63nqn0p47o l111; /* v */
    gm_trqfvmjtt4sij l123; /* kept */
    gm_ti4vqlmblhmla l126; /* f */
    gm_b0_1 ret;
};
struct gm_fr_same_value_7pehjnc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_use_of_q9agaul {
    gm_frame h;
    void * ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_visit_unu9ms6 {
    gm_frame h;
    void * l0; /* c */
    uint32_t l1; /* f */
    void * l3; /* calls */
    gm_tsth9qu1dv0g3 l9; /* callee */
    gm_t710lsrq1m8gk l23; /* x */
    gm_t710lsrq1m8gk l40; /* x */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b);
inline bool gm_eq8l669blqfv(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_analyze_np1m50h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_analyze_np1m50h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_14ai471(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_param_name_71qd3qp(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_behvl9q(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gk4cjgd(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gm6v230(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i9dbui1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kge4ibg(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_d52qdr4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_d52qdr4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_fiugfbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_fiugfbe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_file_ok_10cjeqm(void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_c753csd(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_find_dangling_j92esq2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_find_dangling_j92esq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_dlnutct(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_efqiqfc(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_5fco664(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_a2c3lfr(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ejcgn1t(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_aogdn61(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_15(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_65(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o40bhnh(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_frame_up_h0ddp1d(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_generic_of_1861hm9(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_get_ptr_1a4voen(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_rlnefnq(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_g30vsdr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_g30vsdr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ur1blrg(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ur1blrg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_has_test_nod3mqm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_tvpcibu(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_array_p7ehais(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_check_nf6emlf(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_decl_used_oldf2ja(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_used_outside_tbk81ks(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_d5vn1ip(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qasrbu4(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a8a5e8m(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hj5j24t(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_1aqn740(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1aqn740_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_k5efes8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_k5efes8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v9rkbv6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v9rkbv6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mutated_copies_vc6lpss(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mutated_copies_vc6lpss_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_path_eq_l3qbb7v(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_possible_dangling_addres_d403vr0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_possible_dangling_addres_d403vr0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_possible_dead_values_u67hk8d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_possible_dead_values_u67hk8d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sgikgd8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3g1tdpr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3g1tdpr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_he2q4rq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_he2q4rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p6p5ugs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t736djc66po0l gm_f_root_oq23mha(void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_same_value_7pehjnc(void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void * gm_f_use_of_q9agaul(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) void * gm_f_use_of_q9agaul_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1ft2nrvnhcbp[10];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_sa0amdcmvej1l[14];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sg3kpa3h16no3[7];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_skr6p9lfc5ftp[11];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_spe8t3e79vnal[7];
extern const uint8_t gm_sptnm8c6c52dr[7];
extern const uint8_t gm_sq0dqiq83b924[9];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6lm8esmv16p1[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srco9vbah234t6e[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ss6g2koqn63bf[5];
extern const uint8_t gm_svklio0qebpog[9];
extern const uint8_t gm_svqdrhms9i231[7];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b) {
    if (a[8] != b[8]) return false;
    return !a[8] || gm_eq6groq37ram(a, b);
}
inline bool gm_eq8l669blqfv(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bool_lit_q44074e F;
    void * gm_l0; /* x */
    uint8_t gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 29u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)3ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 8));
            gm_l1 = t7;
            uint8_t t8 = gm_l1;
            gm_tqs5p4n2tq19v t9;
            GM_ST(uint8_t, ((uint8_t *)&t9), t8);
            ((uint8_t *)&t9)[1] = 1;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tqs5p4n2tq19v t10;
    memset(&t10, 0, sizeof t10);
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_compare_uncu8t8 F;
    int32_t gm_l2; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l3;
    int32_t gm_l4;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t5) {
            gm_l3 = ((int32_t)-1LL);
        } else {
            gm_l3 = ((int32_t)1LL);
        }
        int32_t t6 = gm_l3;
        F.ret = t6;
        goto gm_fret;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    int32_t t11 = gm_f_mag_cmp_4n5ua3o(t8, t10);
    gm_l2 = t11;
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t12) {
        int32_t t13 = gm_l2;
        if (t13 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 175, 22);
        int32_t t14 = (int32_t)((uint32_t)0 - (uint32_t)t13);
        gm_l4 = t14;
    } else {
        int32_t t15 = gm_l2;
        gm_l4 = t15;
    }
    int32_t t16 = gm_l4;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_contains_14ai471(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_14ai471 F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t7 = gm_f_find_efqiqfc(t5, t6);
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
        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 261, 12);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_behvl9q(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_behvl9q F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gk4cjgd(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gk4cjgd F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gm6v230(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gm6v230 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i9dbui1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_i9dbui1 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_otc7v7a F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_d52qdr4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2) {
    struct gm_fr_entry_d52qdr4 F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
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
    uint64_t t7 = gm_f_key_hash_a8a5e8m(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_a2c3lfr(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 8);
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
        gm_b0_1 t29 = gm_f_grow_ur1blrg((void *)NULL, cx, NULL, t28);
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
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 237, 29);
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
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 239, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tcc1rq4n1avb2 t63 = gm_l1;
        gm_tqetrgo0q24b5 t64 = GM_LD(gm_tqetrgo0q24b5, ((uint8_t *)a2));
        gm_tnj5d9tbrd5hq t65;
        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tqetrgo0q24b5, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tnj5d9tbrd5hq, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_d52qdr4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2) {
    struct gm_fr_entry_d52qdr4 F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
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
    uint64_t t7 = gm_f_key_hash_a8a5e8m(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_a2c3lfr(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 8);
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
        gm_b0_1 t29 = gm_f_grow_ur1blrg_sso7d0d((void *)NULL, cx, NULL, t28);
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
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 237, 29);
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
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 239, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tcc1rq4n1avb2 t63 = gm_l1;
        gm_tqetrgo0q24b5 t64 = GM_LD(gm_tqetrgo0q24b5, ((uint8_t *)a2));
        gm_tnj5d9tbrd5hq t65;
        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tqetrgo0q24b5, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tnj5d9tbrd5hq, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_fiugfbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2) {
    struct gm_fr_entry_fiugfbe F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 523u);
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
    uint64_t t7 = gm_f_key_hash_a8a5e8m(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_5fco664(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 12);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 12) + 8);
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
        gm_b0_1 t29 = gm_f_grow_g30vsdr((void *)NULL, cx, NULL, t28);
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
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 237, 29);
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
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 239, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 12);
    gm_l6 = t61;
    void * t62 = gm_l6;
    gm_tcc1rq4n1avb2 t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_t736djc66po0l t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_t736djc66po0l, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_fiugfbe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2) {
    struct gm_fr_entry_fiugfbe F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 523u);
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
    uint64_t t7 = gm_f_key_hash_a8a5e8m(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_5fco664(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 12);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 12) + 8);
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
        gm_b0_1 t29 = gm_f_grow_g30vsdr_sso7d0d((void *)NULL, cx, NULL, t28);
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
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 237, 29);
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
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 239, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 12);
    gm_l6 = t61;
    void * t62 = gm_l6;
    gm_tcc1rq4n1avb2 t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_t736djc66po0l t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_t736djc66po0l, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eq_60fjn21 F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_equal_78mfdqc(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_equal_78mfdqc F;
    GM_STACK_CHECK_SHALLOW(&F, 7u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    uint8_t t3 = ((t2 == ((int32_t)0LL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_c753csd(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_c753csd F;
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
    uint64_t t11 = gm_f_key_hash_a8a5e8m(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_a2c3lfr(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_dlnutct(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_dlnutct F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_ejcgn1t(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_efqiqfc(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_efqiqfc F;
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
    uint64_t t11 = gm_f_key_hash_a8a5e8m(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_5fco664(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_5fco664(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_5fco664 F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 12);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_qasrbu4(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_a2c3lfr(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_a2c3lfr F;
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
                            uint8_t t62 = gm_f_key_eq_qasrbu4(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ejcgn1t(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_ejcgn1t F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_aogdn61(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_aogdn61 F;
    void * gm_l0; /* child */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l3));
    gm_b0_1 t6 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_15(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_15 F;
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
    uint64_t t6 = gm_f_key_hash_a8a5e8m(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_65(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_65 F;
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
    uint64_t t6 = gm_f_key_hash_a8a5e8m(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o40bhnh(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_o40bhnh F;
    void * gm_l0; /* q */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_binds_busqeo0 *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_binds_busqeo0 *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    gm_b0_1 t5 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_generic_of_1861hm9(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_generic_of_1861hm9 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tiilmfd16v3fc gm_l2; /* inst */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, (((uint8_t *)t4) + 456));
            uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 456) + 8));
            uint32_t t7 = gm_l1;
            if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srclv0dcbbfhves, 696, 16);
            uint8_t t8 = (uint8_t)((((((uint8_t *)t5) + (uintptr_t)t7 * 200) + 96))[24] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t5) + (uintptr_t)t7 * 200) + 96), 24);
            uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    uint32_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_get_ptr_1a4voen(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ptr_1a4voen F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_c753csd(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l2;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbsc23is03ttm, 215, 13);
    void * t11 = (void *)((((uint8_t *)t8) + (uintptr_t)t10 * 56) + 8);
    F.ret = t11;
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 206, 12);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_rlnefnq(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_rlnefnq F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_dlnutct(t2, t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 206, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 12));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_g30vsdr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_g30vsdr F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_15));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_g30vsdr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_g30vsdr F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_15));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ur1blrg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ur1blrg F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_65));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ur1blrg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ur1blrg F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_65));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_t9h7o8p F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_gm6v230();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_pi1jlgk(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_tvpcibu F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_gk4cjgd();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_pi1jlgk(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_decl_used_oldf2ja(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_decl_used_oldf2ja F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 3424) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 3424));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 3424) + 8));
        uint64_t t9 = gm_l1;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_src6lm8esmv16p1, 61, 85);
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t7) + (uintptr_t)t9 * 1));
        gm_l2 = t10;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_used_outside_tbk81ks(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_used_outside_tbk81ks F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 3464) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 3464));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 3464) + 8));
        uint64_t t9 = gm_l1;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_src6lm8esmv16p1, 64, 91);
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t7) + (uintptr_t)t9 * 1));
        gm_l2 = t10;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t11 = gm_l2;
    F.ret = t11;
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qasrbu4(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_qasrbu4 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 109u);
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
    gm_tcc1rq4n1avb2 t12 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_tcc1rq4n1avb2 t14 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq8l669blqfv(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a8a5e8m(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_a8a5e8m F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 129u);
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
    gm_tcc1rq4n1avb2 t12 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash8l669blqfv(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) void gm_f_list_1aqn740(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1aqn740 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_behvl9q();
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
inline __attribute__((aligned(4))) void gm_f_list_1aqn740_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1aqn740 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_behvl9q();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_epvducg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_epvducg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fsi5en1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_otc7v7a();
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
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fsi5en1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_otc7v7a();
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
inline __attribute__((aligned(4))) void gm_f_list_k5efes8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_k5efes8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kge4ibg();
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
inline __attribute__((aligned(4))) void gm_f_list_k5efes8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_k5efes8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kge4ibg();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_v9rkbv6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v9rkbv6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i9dbui1();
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
inline __attribute__((aligned(4))) void gm_f_list_v9rkbv6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v9rkbv6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i9dbui1();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_mutate_oi1s4vs F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t736djc66po0l gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            void * t6 = gm_l2;
            gm_t736djc66po0l t7 = gm_f_root_oq23mha(t4, t5, t6);
            gm_l4 = t7;
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tcc1rq4n1avb2 t9 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            void * t10 = gm_l0;
            gm_tcc1rq4n1avb2 t11 = gm_l3;
            void * t12 = gm_f_use_of_q9agaul((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (((uint8_t *)t12) + 40), ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_mutate_oi1s4vs F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t736djc66po0l gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            void * t6 = gm_l2;
            gm_t736djc66po0l t7 = gm_f_root_oq23mha(t4, t5, t6);
            gm_l4 = t7;
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tcc1rq4n1avb2 t9 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            void * t10 = gm_l0;
            gm_tcc1rq4n1avb2 t11 = gm_l3;
            void * t12 = gm_f_use_of_q9agaul_sso7d0d((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (((uint8_t *)t12) + 40), ((uint8_t)1));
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
inline __attribute__((aligned(4))) void gm_f_possible_dangling_addres_d403vr0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_possible_dangling_addres_d403vr0 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_v9rkbv6((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = gm_l0;
    uint64_t t4 = gm_l1;
    void * t5 = (void *)((uint8_t *)&F.l2);
    gm_b0_1 t6 = gm_f_find_dangling_j92esq2((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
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
inline __attribute__((aligned(4))) void gm_f_possible_dangling_addres_d403vr0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_possible_dangling_addres_d403vr0 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_v9rkbv6_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = gm_l0;
    uint64_t t4 = gm_l1;
    void * t5 = (void *)((uint8_t *)&F.l2);
    gm_b0_1 t6 = gm_f_find_dangling_j92esq2_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rqlbv1e F;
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
        gm_b16_8 t9 = gm_f_empty_slice_behvl9q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3n5udep((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rqlbv1e F;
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
        gm_b16_8 t9 = gm_f_empty_slice_behvl9q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3n5udep_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1) {
    struct gm_fr_push_s4q134v F;
    void * gm_l0; /* l */
    gm_tf5srh4mp4b3i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_otc7v7a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vm8t3ct((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tf5srh4mp4b3i t15 = gm_l1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1) {
    struct gm_fr_push_s4q134v F;
    void * gm_l0; /* l */
    gm_tf5srh4mp4b3i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_otc7v7a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vm8t3ct_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tf5srh4mp4b3i t15 = gm_l1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3g1tdpr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2) {
    struct gm_fr_put_3g1tdpr F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_fiugfbe((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3g1tdpr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2) {
    struct gm_fr_put_3g1tdpr F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_fiugfbe_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_he2q4rq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2) {
    struct gm_fr_put_he2q4rq F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        gm_tcc1rq4n1avb2 t3 = gm_l1;
        gm_tqetrgo0q24b5 t4 = GM_LD(gm_tqetrgo0q24b5, ((uint8_t *)a2));
        gm_f_entry_d52qdr4((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)a2), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_he2q4rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2) {
    struct gm_fr_put_he2q4rq F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        gm_tcc1rq4n1avb2 t3 = gm_l1;
        gm_tqetrgo0q24b5 t4 = GM_LD(gm_tqetrgo0q24b5, ((uint8_t *)a2));
        gm_f_entry_d52qdr4_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)a2), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3n5udep F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3n5udep F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vm8t3ct F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vm8t3ct F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_with_6vvt01e F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = (t2 > t3);
    if (t4) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t8 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    gm_b16_8 t10 = gm_l1;
    uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
    F.ret = t11;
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
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    return h;
}
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
__attribute__((aligned(4))) void gm_f_analyze_np1m50h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_analyze_np1m50h F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* program */
    gm_b16_8 gm_l2; /* scoped */
    uint64_t gm_l3; /* cn */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 993u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            void * t16 = gm_l0;
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t16) + 2280) + 8));
            uint8_t t18 = (t15 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 2280));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 2280) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srco9vbah234t6e, 93, 12);
                gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t20) + (uintptr_t)t22 * 88) + 72));
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                uint8_t t25 = (uint8_t)((t24 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
                if (t25) {
                    void * t27 = gm_l0;
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2280));
                    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2280) + 8));
                    uint64_t t31 = gm_l3;
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srco9vbah234t6e, 94, 38);
                    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t29) + (uintptr_t)t31 * 88) + 16));
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 2280));
                    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 2280) + 8));
                    uint64_t t36 = gm_l3;
                    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srco9vbah234t6e, 94, 57);
                    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 28));
                    void * t38 = gm_f_const_value_fr4coi4((void *)NULL, cx, NULL, t27, t32, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t39 = gm_l3;
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srco9vbah234t6e, 96, 9);
                uint64_t t42 = r40;
                gm_l3 = t42;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t43 = gm_l0;
        uint8_t t44 = gm_l1;
        gm_ti1pf1a08scv7 t45;
        gm_f_hash_map_tvpcibu((void *)&t45, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t46;
        gm_f_list_s83jn2q((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t47;
        gm_f_list_s83jn2q((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t48;
        gm_f_list_s83jn2q((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t49;
        gm_f_hash_map_t9h7o8p((void *)&t49, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t50;
        gm_f_list_1aqn740((void *)&t50, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9ao26jkthgq1 t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t51 + 0), t43);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 8), t44);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t51 + 16), t45);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 80), t46);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 120), t47);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 160), t48);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t51 + 200), t49);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 264), t50);
        F.l4 = t51;
    }
    gm_l6 = ((uint64_t)0ULL);
    void * t52 = gm_l0;
    void * t53 = GM_LD(void *, ((uint8_t *)t52));
    uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t53) + 240) + 8));
    gm_l5 = t54;
    {
        for (;;) {
            uint64_t t55 = gm_l6;
            uint64_t t56 = gm_l5;
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb4;
            }
            {
                {
                    {
                        void * t58 = (void *)(((uint8_t *)&F.l4) + 80);
                        gm_b0_1 t59 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t58, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 108, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t60 = gm_l6;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t61;
        }
    }
gm_lb4:;
    gm_l8 = ((uint64_t)0ULL);
    void * t62 = gm_l0;
    uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t62) + 456) + 8));
    gm_l7 = t63;
    {
        for (;;) {
            uint64_t t64 = gm_l8;
            uint64_t t65 = gm_l7;
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb9;
            }
            {
                {
                    {
                        void * t67 = (void *)(((uint8_t *)&F.l4) + 120);
                        gm_b0_1 t68 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t67, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t69 = (void *)(((uint8_t *)&F.l4) + 160);
                        gm_b0_1 t70 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t69, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 109, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t71 = gm_l8;
            uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t72;
        }
    }
gm_lb9:;
    void * t73 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t74 = gm_l2;
    gm_b0_1 t75 = gm_f_run_checks_c17ks6r((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, (((uint8_t *)&F.l4) + 264), 40);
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
__attribute__((aligned(4))) void gm_f_analyze_np1m50h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_analyze_np1m50h F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* program */
    gm_b16_8 gm_l2; /* scoped */
    uint64_t gm_l3; /* cn */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 993u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            void * t16 = gm_l0;
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t16) + 2280) + 8));
            uint8_t t18 = (t15 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 2280));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 2280) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srco9vbah234t6e, 93, 12);
                gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t20) + (uintptr_t)t22 * 88) + 72));
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                uint8_t t25 = (uint8_t)((t24 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
                if (t25) {
                    void * t27 = gm_l0;
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2280));
                    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2280) + 8));
                    uint64_t t31 = gm_l3;
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srco9vbah234t6e, 94, 38);
                    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t29) + (uintptr_t)t31 * 88) + 16));
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 2280));
                    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 2280) + 8));
                    uint64_t t36 = gm_l3;
                    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srco9vbah234t6e, 94, 57);
                    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 28));
                    void * t38 = gm_f_const_value_fr4coi4_sso7d0d((void *)NULL, cx, NULL, t27, t32, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t39 = gm_l3;
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srco9vbah234t6e, 96, 9);
                uint64_t t42 = r40;
                gm_l3 = t42;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t43 = gm_l0;
        uint8_t t44 = gm_l1;
        gm_ti1pf1a08scv7 t45;
        gm_f_hash_map_tvpcibu_sso7d0d((void *)&t45, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t46;
        gm_f_list_s83jn2q_sso7d0d((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t47;
        gm_f_list_s83jn2q_sso7d0d((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t48;
        gm_f_list_s83jn2q_sso7d0d((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t49;
        gm_f_hash_map_t9h7o8p_sso7d0d((void *)&t49, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t50;
        gm_f_list_1aqn740_sso7d0d((void *)&t50, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9ao26jkthgq1 t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t51 + 0), t43);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 8), t44);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t51 + 16), t45);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 80), t46);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 120), t47);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 160), t48);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t51 + 200), t49);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t51 + 264), t50);
        F.l4 = t51;
    }
    gm_l6 = ((uint64_t)0ULL);
    void * t52 = gm_l0;
    void * t53 = GM_LD(void *, ((uint8_t *)t52));
    uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t53) + 240) + 8));
    gm_l5 = t54;
    {
        for (;;) {
            uint64_t t55 = gm_l6;
            uint64_t t56 = gm_l5;
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb4;
            }
            {
                {
                    {
                        void * t58 = (void *)(((uint8_t *)&F.l4) + 80);
                        gm_b0_1 t59 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t58, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 108, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t60 = gm_l6;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t61;
        }
    }
gm_lb4:;
    gm_l8 = ((uint64_t)0ULL);
    void * t62 = gm_l0;
    uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t62) + 456) + 8));
    gm_l7 = t63;
    {
        for (;;) {
            uint64_t t64 = gm_l8;
            uint64_t t65 = gm_l7;
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb9;
            }
            {
                {
                    {
                        void * t67 = (void *)(((uint8_t *)&F.l4) + 120);
                        gm_b0_1 t68 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t67, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t69 = (void *)(((uint8_t *)&F.l4) + 160);
                        gm_b0_1 t70 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t69, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 109, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t71 = gm_l8;
            uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t72;
        }
    }
gm_lb9:;
    void * t73 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t74 = gm_l2;
    gm_b0_1 t75 = gm_f_run_checks_c17ks6r_sso7d0d((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, (((uint8_t *)&F.l4) + 264), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_assigned_53ipnmg F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    void * gm_l4; /* u */
    uint8_t gm_l5; /* seen */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tl874t2atnlh3 gm_l8; /* w */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t736djc66po0l gm_l12;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l1;
    void * t17 = gm_l2;
    gm_b0_1 t18 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l2;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)15ULL));
            if (!t21) {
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
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 472, 8);
    }
gm_lb1:;
    uint8_t t22 = gm_l10;
    if (t22) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t23 = gm_l2;
        {
            {
                uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)16ULL));
                if (!t25) {
                    goto gm_lb5;
                }
                gm_l11 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l11 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 472, 35);
        }
gm_lb4:;
        uint8_t t26 = gm_l11;
        gm_l9 = t26;
    }
    uint8_t t27 = gm_l9;
    if (t27) {
        {
            {
                void * t28 = gm_l0;
                uint32_t t29 = gm_l1;
                void * t30 = gm_l2;
                gm_t736djc66po0l t31 = gm_f_root_oq23mha(t28, t29, t30);
                gm_l12 = t31;
                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (!t32) {
                    goto gm_lb8;
                }
                gm_tcc1rq4n1avb2 t33 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l12));
                gm_l3 = t33;
                void * t34 = gm_l0;
                gm_tcc1rq4n1avb2 t35 = gm_l3;
                void * t36 = gm_f_use_of_q9agaul((void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t36;
                gm_l5 = ((uint8_t)0);
                void * t37 = gm_l4;
                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
                gm_l6 = t38;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t39 = gm_l7;
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t41 = (t39 < t40);
                        if (!t41) {
                            goto gm_lb9;
                        }
                        {
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t44 = gm_l7;
                            {
                                {
                                    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + (uintptr_t)t44 * 12));
                                    gm_l8 = t45;
                                    gm_tl874t2atnlh3 t46 = gm_l8;
                                    void * t47 = gm_l2;
                                    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
                                    uint8_t t49 = (gm_eqff85ac10o3(((uint8_t *)&t46), ((uint8_t *)&t48)));
                                    if (t49) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 476, 13);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t50 = gm_l7;
                        uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t51;
                    }
                }
gm_lb9:;
                uint8_t t52 = gm_l5;
                uint8_t t53 = (uint8_t)!t52;
                if (t53) {
                    void * t54 = gm_l4;
                    void * t55 = (void *)((uint8_t *)t54);
                    void * t56 = gm_l2;
                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                    gm_b0_1 t58 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t55, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_assigned_53ipnmg F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    void * gm_l4; /* u */
    uint8_t gm_l5; /* seen */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tl874t2atnlh3 gm_l8; /* w */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t736djc66po0l gm_l12;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l1;
    void * t17 = gm_l2;
    gm_b0_1 t18 = gm_f_mutate_oi1s4vs_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l2;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)15ULL));
            if (!t21) {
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
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 472, 8);
    }
gm_lb1:;
    uint8_t t22 = gm_l10;
    if (t22) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t23 = gm_l2;
        {
            {
                uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)16ULL));
                if (!t25) {
                    goto gm_lb5;
                }
                gm_l11 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l11 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 472, 35);
        }
gm_lb4:;
        uint8_t t26 = gm_l11;
        gm_l9 = t26;
    }
    uint8_t t27 = gm_l9;
    if (t27) {
        {
            {
                void * t28 = gm_l0;
                uint32_t t29 = gm_l1;
                void * t30 = gm_l2;
                gm_t736djc66po0l t31 = gm_f_root_oq23mha(t28, t29, t30);
                gm_l12 = t31;
                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (!t32) {
                    goto gm_lb8;
                }
                gm_tcc1rq4n1avb2 t33 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l12));
                gm_l3 = t33;
                void * t34 = gm_l0;
                gm_tcc1rq4n1avb2 t35 = gm_l3;
                void * t36 = gm_f_use_of_q9agaul_sso7d0d((void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t36;
                gm_l5 = ((uint8_t)0);
                void * t37 = gm_l4;
                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
                gm_l6 = t38;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t39 = gm_l7;
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t41 = (t39 < t40);
                        if (!t41) {
                            goto gm_lb9;
                        }
                        {
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t44 = gm_l7;
                            {
                                {
                                    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + (uintptr_t)t44 * 12));
                                    gm_l8 = t45;
                                    gm_tl874t2atnlh3 t46 = gm_l8;
                                    void * t47 = gm_l2;
                                    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
                                    uint8_t t49 = (gm_eqff85ac10o3(((uint8_t *)&t46), ((uint8_t *)&t48)));
                                    if (t49) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 476, 13);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t50 = gm_l7;
                        uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t51;
                    }
                }
gm_lb9:;
                uint8_t t52 = gm_l5;
                uint8_t t53 = (uint8_t)!t52;
                if (t53) {
                    void * t54 = gm_l4;
                    void * t55 = (void *)((uint8_t *)t54);
                    void * t56 = gm_l2;
                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                    gm_b0_1 t58 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t55, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_binds_busqeo0 F;
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t5 = gm_l2;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)t5) + 8) + 8));
            gm_l3 = t8;
            void * t9 = F.l0;
            void * t10 = (void *)(((uint8_t *)t9) + 200);
            uint32_t t11 = F.l1;
            uint32_t t12 = gm_l3;
            gm_tcc1rq4n1avb2 t13;
            GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t11);
            GM_ST(uint32_t, ((uint8_t *)&t13 + 4), t12);
            gm_b0_1 t14 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t10, t13, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t15 = gm_l2;
            gm_closure t16 = ((gm_closure){(void *)gm_f_fn_o40bhnh, (void *)&F.h, cx});
            gm_f_for_each_subpat_arlrtrm(t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 438, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_binds_busqeo0 F;
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t5 = gm_l2;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)t5) + 8) + 8));
            gm_l3 = t8;
            void * t9 = F.l0;
            void * t10 = (void *)(((uint8_t *)t9) + 200);
            uint32_t t11 = F.l1;
            uint32_t t12 = gm_l3;
            gm_tcc1rq4n1avb2 t13;
            GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t11);
            GM_ST(uint32_t, ((uint8_t *)&t13 + 4), t12);
            gm_b0_1 t14 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t10, t13, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t15 = gm_l2;
            gm_closure t16 = ((gm_closure){(void *)gm_f_fn_o40bhnh, (void *)&F.h, cx});
            gm_f_for_each_subpat_arlrtrm(t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 438, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_block_stmts_c2nnk6m F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* stmts */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_trcmmd12cefb1 gm_l5; /* st */
    uint32_t gm_l6; /* local */
    gm_b16_8 gm_l7; /* locals */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t9805qtonbsag gm_l10; /* l */
    uint32_t gm_l11; /* id */
    void * gm_l12; /* place */
    void * gm_l13; /* value */
    gm_b16_8 gm_l14; /* places */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    void * gm_l17; /* p */
    void * gm_l18; /* x */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t29 = gm_l2;
    gm_l3 = t29;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l4;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t35 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t33) + (uintptr_t)t35 * 32), 32);
                        {
                            {
                                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t38;
                                void * t39 = gm_l0;
                                void * t40 = (void *)(((uint8_t *)t39) + 200);
                                uint32_t t41 = gm_l1;
                                uint32_t t42 = gm_l6;
                                gm_tcc1rq4n1avb2 t43;
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 0), t41);
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t42);
                                gm_b0_1 t44 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t40, t43, ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)1ULL));
                                if (!t46) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l7 = t47;
                                gm_b16_8 t48 = gm_l7;
                                gm_l8 = t48;
                                gm_l9 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t49 = gm_l9;
                                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint8_t t51 = (t49 < t50);
                                        if (!t51) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t54 = gm_l9;
                                            {
                                                {
                                                    gm_t9805qtonbsag t55 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t52) + (uintptr_t)t54 * 8));
                                                    gm_l10 = t55;
                                                    {
                                                        {
                                                            uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
                                                            if (!t56) {
                                                                goto gm_lb15;
                                                            }
                                                            uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                                            gm_l11 = t57;
                                                            void * t58 = gm_l0;
                                                            void * t59 = (void *)(((uint8_t *)t58) + 200);
                                                            uint32_t t60 = gm_l1;
                                                            uint32_t t61 = gm_l11;
                                                            gm_tcc1rq4n1avb2 t62;
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 0), t60);
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 4), t61);
                                                            gm_b0_1 t63 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t59, t62, ((uint8_t)1));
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
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 450, 17);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t64 = gm_l9;
                                        uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                        gm_l9 = t65;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                                if (!t67) {
                                    goto gm_lb16;
                                }
                                void * t68 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l12 = t68;
                                void * t69 = GM_LD(void *, ((((uint8_t *)&gm_l5) + 8) + 8));
                                gm_l13 = t69;
                                void * t70 = gm_l0;
                                uint32_t t71 = gm_l1;
                                void * t72 = gm_l12;
                                gm_b0_1 t73 = gm_f_assigned_53ipnmg((void *)NULL, cx, NULL, t70, t71, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        void * t74 = gm_l0;
                                        void * t75 = gm_l12;
                                        void * t76 = gm_l13;
                                        uint8_t t77 = gm_f_same_value_7pehjnc(t74, t75, t76);
                                        if (!t77) {
                                            goto gm_lb18;
                                        }
                                        void * t78 = gm_l12;
                                        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 72));
                                        gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t81 = (!gm_eqff85ac10o3(((uint8_t *)&t79), ((uint8_t *)&t80)));
                                        if (!t81) {
                                            goto gm_lb18;
                                        }
                                        void * t82 = gm_l13;
                                        gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t82) + 72));
                                        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t85 = (!gm_eqff85ac10o3(((uint8_t *)&t83), ((uint8_t *)&t84)));
                                        if (!t85) {
                                            goto gm_lb18;
                                        }
                                        void * t86 = gm_l0;
                                        void * t87 = (void *)(((uint8_t *)t86) + 264);
                                        void * t88 = gm_l12;
                                        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 72));
                                        void * t90 = gm_l13;
                                        gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 72));
                                        gm_tl874t2atnlh3 t92 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t89), GM_CONV(gm_cseahvg8v7p0vs, t91)));
                                        gm_ti4vqlmblhmla t93;
                                        memset(&t93, 0, sizeof t93);
                                        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)5ULL));
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t93 + 8), t92);
                                        gm_b0_1 t94 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t87, &t93);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                }
gm_lb17:;
                                goto gm_lb6;
                            }
gm_lb16:;
                            {
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)3ULL));
                                if (!t96) {
                                    goto gm_lb19;
                                }
                                gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l14 = t97;
                                gm_b16_8 t98 = gm_l14;
                                gm_l15 = t98;
                                gm_l16 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t99 = gm_l16;
                                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t101 = (t99 < t100);
                                        if (!t101) {
                                            goto gm_lb20;
                                        }
                                        {
                                            void * t102 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t104 = gm_l16;
                                            {
                                                {
                                                    void * t105 = GM_LD(void *, (((uint8_t *)t102) + (uintptr_t)t104 * 8));
                                                    gm_l17 = t105;
                                                    {
                                                        {
                                                            uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                                                            if (!t106) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t107 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                            gm_l18 = t107;
                                                            void * t108 = gm_l0;
                                                            uint32_t t109 = gm_l1;
                                                            void * t110 = gm_l18;
                                                            gm_b0_1 t111 = gm_f_assigned_53ipnmg((void *)NULL, cx, NULL, t108, t109, t110);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    goto gm_lb23;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 461, 17);
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                        uint64_t t112 = gm_l16;
                                        uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                        gm_l16 = t113;
                                    }
                                }
gm_lb20:;
                                goto gm_lb6;
                            }
gm_lb19:;
                            {
                                goto gm_lb6;
                            }
gm_lb27:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 447, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 446, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t114 = gm_l4;
            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t115;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_block_stmts_c2nnk6m F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* stmts */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_trcmmd12cefb1 gm_l5; /* st */
    uint32_t gm_l6; /* local */
    gm_b16_8 gm_l7; /* locals */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t9805qtonbsag gm_l10; /* l */
    uint32_t gm_l11; /* id */
    void * gm_l12; /* place */
    void * gm_l13; /* value */
    gm_b16_8 gm_l14; /* places */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    void * gm_l17; /* p */
    void * gm_l18; /* x */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t29 = gm_l2;
    gm_l3 = t29;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l4;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t35 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t33) + (uintptr_t)t35 * 32), 32);
                        {
                            {
                                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t38;
                                void * t39 = gm_l0;
                                void * t40 = (void *)(((uint8_t *)t39) + 200);
                                uint32_t t41 = gm_l1;
                                uint32_t t42 = gm_l6;
                                gm_tcc1rq4n1avb2 t43;
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 0), t41);
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t42);
                                gm_b0_1 t44 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t40, t43, ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)1ULL));
                                if (!t46) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l7 = t47;
                                gm_b16_8 t48 = gm_l7;
                                gm_l8 = t48;
                                gm_l9 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t49 = gm_l9;
                                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint8_t t51 = (t49 < t50);
                                        if (!t51) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t54 = gm_l9;
                                            {
                                                {
                                                    gm_t9805qtonbsag t55 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t52) + (uintptr_t)t54 * 8));
                                                    gm_l10 = t55;
                                                    {
                                                        {
                                                            uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
                                                            if (!t56) {
                                                                goto gm_lb15;
                                                            }
                                                            uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                                            gm_l11 = t57;
                                                            void * t58 = gm_l0;
                                                            void * t59 = (void *)(((uint8_t *)t58) + 200);
                                                            uint32_t t60 = gm_l1;
                                                            uint32_t t61 = gm_l11;
                                                            gm_tcc1rq4n1avb2 t62;
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 0), t60);
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 4), t61);
                                                            gm_b0_1 t63 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t59, t62, ((uint8_t)1));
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
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 450, 17);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t64 = gm_l9;
                                        uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                        gm_l9 = t65;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                                if (!t67) {
                                    goto gm_lb16;
                                }
                                void * t68 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l12 = t68;
                                void * t69 = GM_LD(void *, ((((uint8_t *)&gm_l5) + 8) + 8));
                                gm_l13 = t69;
                                void * t70 = gm_l0;
                                uint32_t t71 = gm_l1;
                                void * t72 = gm_l12;
                                gm_b0_1 t73 = gm_f_assigned_53ipnmg_sso7d0d((void *)NULL, cx, NULL, t70, t71, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        void * t74 = gm_l0;
                                        void * t75 = gm_l12;
                                        void * t76 = gm_l13;
                                        uint8_t t77 = gm_f_same_value_7pehjnc(t74, t75, t76);
                                        if (!t77) {
                                            goto gm_lb18;
                                        }
                                        void * t78 = gm_l12;
                                        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 72));
                                        gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t81 = (!gm_eqff85ac10o3(((uint8_t *)&t79), ((uint8_t *)&t80)));
                                        if (!t81) {
                                            goto gm_lb18;
                                        }
                                        void * t82 = gm_l13;
                                        gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t82) + 72));
                                        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t85 = (!gm_eqff85ac10o3(((uint8_t *)&t83), ((uint8_t *)&t84)));
                                        if (!t85) {
                                            goto gm_lb18;
                                        }
                                        void * t86 = gm_l0;
                                        void * t87 = (void *)(((uint8_t *)t86) + 264);
                                        void * t88 = gm_l12;
                                        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 72));
                                        void * t90 = gm_l13;
                                        gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 72));
                                        gm_tl874t2atnlh3 t92 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t89), GM_CONV(gm_cseahvg8v7p0vs, t91)));
                                        gm_ti4vqlmblhmla t93;
                                        memset(&t93, 0, sizeof t93);
                                        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)5ULL));
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t93 + 8), t92);
                                        gm_b0_1 t94 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t87, &t93);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                }
gm_lb17:;
                                goto gm_lb6;
                            }
gm_lb16:;
                            {
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)3ULL));
                                if (!t96) {
                                    goto gm_lb19;
                                }
                                gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l14 = t97;
                                gm_b16_8 t98 = gm_l14;
                                gm_l15 = t98;
                                gm_l16 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t99 = gm_l16;
                                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t101 = (t99 < t100);
                                        if (!t101) {
                                            goto gm_lb20;
                                        }
                                        {
                                            void * t102 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t104 = gm_l16;
                                            {
                                                {
                                                    void * t105 = GM_LD(void *, (((uint8_t *)t102) + (uintptr_t)t104 * 8));
                                                    gm_l17 = t105;
                                                    {
                                                        {
                                                            uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                                                            if (!t106) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t107 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                            gm_l18 = t107;
                                                            void * t108 = gm_l0;
                                                            uint32_t t109 = gm_l1;
                                                            void * t110 = gm_l18;
                                                            gm_b0_1 t111 = gm_f_assigned_53ipnmg_sso7d0d((void *)NULL, cx, NULL, t108, t109, t110);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    goto gm_lb23;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 461, 17);
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                        uint64_t t112 = gm_l16;
                                        uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                        gm_l16 = t113;
                                    }
                                }
gm_lb20:;
                                goto gm_lb6;
                            }
gm_lb19:;
                            {
                                goto gm_lb6;
                            }
gm_lb27:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 447, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 446, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t114 = gm_l4;
            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t115;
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
extern __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_file_ok_10cjeqm(void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0) {
    struct gm_fr_file_ok_10cjeqm F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_tl874t2atnlh3 t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (!gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1) + 8));
        if (!((uint64_t)(t6) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 119, 90);
        uint32_t t7 = (uint32_t)t6;
        uint8_t t8 = (t5 < t7);
        gm_l2 = t8;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t9 = gm_l2;
    if (t9) {
        void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1) + 8));
        uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srco9vbah234t6e, 119, 113);
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1));
        gm_l1 = t13;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_aogdn61(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o40bhnh(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_test_nod3mqm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_has_test_nod3mqm F;
    gm_tnpifv20irnph gm_l0; /* set */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_tiilmfd16v3fc gm_l3; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 200u);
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
                        void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_is_check_nf6emlf *)((&F.h)->up))->l0));
                        void * t15 = GM_LD(void *, ((uint8_t *)t14));
                        void * t16 = (void *)(((uint8_t *)t15) + 8);
                        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        gm_b16_8 t18 = gm_f_effect_name_prpp0ip(t16, t17);
                        gm_b16_8 t19;
                        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_ss6g2koqn63bf));
                        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(4));
                        uint8_t t20 = (gm_eq0iqiubfm7e(((uint8_t *)&t18), ((uint8_t *)&t19)));
                        if (t20) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 411, 9);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l2;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t22;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_array_p7ehais(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_array_p7ehais F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t9, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            {
                {
                    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t12 = (uint8_t)(t11 == ((uint8_t)11ULL));
                    if (!t12) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)20ULL));
                    if (!t14) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 334, 61);
    }
gm_lb1:;
    uint8_t t15 = gm_l2;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_is_check_nf6emlf(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_check_nf6emlf F;
    void * gm_l1; /* e */
    gm_closure gm_l2; /* has_test */
    uint32_t gm_l3; /* g */
    uint32_t gm_l5; /* g */
    gm_tiilmfd16v3fc gm_l6; /* x */
    void * gm_l7; /* p */
    GM_STACK_CHECK(&F, 594u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    gm_closure t21 = ((gm_closure){(void *)gm_f_has_test_nod3mqm, (void *)&F.h, cx});
    gm_l2 = t21;
    void * t22 = gm_l1;
    {
        {
            {
                {
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)53ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)41ULL));
                    if (!t26) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)34ULL));
                    if (!t28) {
                        goto gm_lb6;
                    }
                    uint8_t t29 = GM_LD(uint8_t, (((((uint8_t *)t22) + 8) + 8) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)65ULL));
                    if (!t30) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)27ULL));
            if (!t32) {
                goto gm_lb7;
            }
            uint32_t t33 = GM_LD(uint32_t, ((((uint8_t *)t22) + 8) + 8));
            gm_l3 = t33;
            gm_closure t34 = gm_l2;
            void * t35 = F.l0;
            void * t36 = GM_LD(void *, ((uint8_t *)t35));
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 456));
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 456) + 8));
            uint32_t t39 = gm_l3;
            if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_srco9vbah234t6e, 418, 31);
            gm_tnpifv20irnph t40 = GM_LD(gm_tnpifv20irnph, ((((uint8_t *)t37) + (uintptr_t)t39 * 200) + 64));
            gm_closure t41 = t34;
            gm_node *ccx42 = t41.cx;
            void * t43 = t41.code;
            uint8_t t44;
            if (GM_PTR_TAGGED(t43)) {
                t44 = ((uint8_t (*)(gm_tnpifv20irnph))GM_PTR_UNTAG(t43))(t40);
            } else {
                t44 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tnpifv20irnph))t43)(t41.env, ccx42, NULL, t40);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t44;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)35ULL));
            if (!t46) {
                goto gm_lb8;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t22) + 8) + 8), 40);
            {
                {
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
                    if (!t48) {
                        goto gm_lb10;
                    }
                    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                    gm_l5 = t49;
                    gm_closure t50 = gm_l2;
                    void * t51 = F.l0;
                    void * t52 = GM_LD(void *, ((uint8_t *)t51));
                    void * t53 = GM_LD(void *, (((uint8_t *)t52) + 456));
                    uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 456) + 8));
                    uint32_t t55 = gm_l5;
                    if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_srco9vbah234t6e, 420, 32);
                    gm_tnpifv20irnph t56 = GM_LD(gm_tnpifv20irnph, ((((uint8_t *)t53) + (uintptr_t)t55 * 200) + 64));
                    gm_closure t57 = t50;
                    gm_node *ccx58 = t57.cx;
                    void * t59 = t57.code;
                    uint8_t t60;
                    if (GM_PTR_TAGGED(t59)) {
                        t60 = ((uint8_t (*)(gm_tnpifv20irnph))GM_PTR_UNTAG(t59))(t56);
                    } else {
                        t60 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tnpifv20irnph))t59)(t57.env, ccx58, NULL, t56);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t60;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)1ULL));
                    if (!t62) {
                        goto gm_lb11;
                    }
                    memmove(((uint8_t *)&gm_l6), (((uint8_t *)&F.l4) + 8), 24);
                    void * t63 = F.l0;
                    void * t64 = GM_LD(void *, ((uint8_t *)t63));
                    void * t65 = (void *)(((uint8_t *)t64) + 8);
                    uint32_t t66 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                    gm_b16_8 t67 = gm_f_effect_name_prpp0ip(t65, t66);
                    gm_b16_8 t68;
                    GM_ST(void *, (uint8_t *)&t68, (void *)(gm_ss6g2koqn63bf));
                    GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(4));
                    uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                    gm_l11 = t69;
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                    uint8_t t71 = (uint8_t)(t70 == ((uint8_t)2ULL));
                    if (!t71) {
                        goto gm_lb12;
                    }
                    void * t72 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                    gm_l7 = t72;
                    void * t73 = F.l0;
                    void * t74 = GM_LD(void *, ((uint8_t *)t73));
                    void * t75 = (void *)(((uint8_t *)t74) + 8);
                    void * t76 = gm_l7;
                    gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t76));
                    gm_f_kind_jcnt4hm((void *)&gm_l13, t75, GM_CONV(gm_csguankko4lmhd, t77));
                    {
                        {
                            {
                                {
                                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)16ULL));
                                    if (!t79) {
                                        goto gm_lb16;
                                    }
                                    memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l13) + 8), 48);
                                    goto gm_lb15;
                                }
gm_lb16:;
                                {
                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)15ULL));
                                    if (!t81) {
                                        goto gm_lb17;
                                    }
                                    memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l13) + 8), 48);
                                    goto gm_lb15;
                                }
gm_lb17:;
                                goto gm_lb14;
                            }
gm_lb15:;
                            gm_closure t82 = gm_l2;
                            gm_tnpifv20irnph t83 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l8) + 24));
                            gm_closure t84 = t82;
                            gm_node *ccx85 = t84.cx;
                            void * t86 = t84.code;
                            uint8_t t87;
                            if (GM_PTR_TAGGED(t86)) {
                                t87 = ((uint8_t (*)(gm_tnpifv20irnph))GM_PTR_UNTAG(t86))(t83);
                            } else {
                                t87 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tnpifv20irnph))t86)(t84.env, ccx85, NULL, t83);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l12 = t87;
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_l12 = ((uint8_t)0);
                            goto gm_lb13;
                        }
gm_lb18:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 422, 29);
                    }
gm_lb13:;
                    uint8_t t88 = gm_l12;
                    gm_l11 = t88;
                    goto gm_lb9;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 419, 29);
            }
gm_lb9:;
            uint8_t t89 = gm_l11;
            gm_l10 = t89;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 416, 5);
    }
gm_lb1:;
    uint8_t t90 = gm_l10;
    F.ret = t90;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_needless_pub_jqsnq13 F;
    void * gm_l0; /* c */
    uint64_t gm_l1; /* d */
    gm_b16_8 gm_l2; /* scoped */
    void * gm_l3; /* s */
    void * gm_l4; /* decl */
    gm_b16_8 gm_l5; /* name */
    uint8_t gm_l6; /* candidate */
    gm_tl874t2atnlh3 gm_l7; /* span */
    uint8_t gm_l8; /* file_ok */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 708u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    gm_l3 = t28;
    void * t29 = gm_l3;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 240));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 240) + 8));
    uint64_t t33 = gm_l1;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srco9vbah234t6e, 292, 14);
    void * t34 = (void *)(((uint8_t *)t31) + (uintptr_t)t33 * 216);
    gm_l4 = t34;
    void * t35 = gm_l4;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)t35));
    gm_l5 = t36;
    void * t37 = gm_l4;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
            if (!t43) {
                goto gm_lb4;
            }
            void * t44 = gm_l0;
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t44) + 8));
            gm_l6 = t45;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 294, 18);
    }
gm_lb1:;
    void * t46 = gm_l4;
    gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 16));
    gm_l7 = t47;
    gm_tl874t2atnlh3 t48 = gm_l7;
    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t50 = (!gm_eqff85ac10o3(((uint8_t *)&t48), ((uint8_t *)&t49)));
    if (t50) {
        uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 300, 57);
        uint32_t t53 = (uint32_t)t52;
        uint8_t t54 = (t51 < t53);
        gm_l16 = t54;
    } else {
        gm_l16 = ((uint8_t)0);
    }
    uint8_t t55 = gm_l16;
    if (t55) {
        void * t56 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srco9vbah234t6e, 300, 80);
        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t58 * 1));
        gm_l15 = t59;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t60 = gm_l15;
    gm_l8 = t60;
    uint8_t t61 = gm_l6;
    uint8_t t62 = (uint8_t)!t61;
    if (t62) {
        gm_l20 = ((uint8_t)1);
    } else {
        gm_b16_8 t63 = gm_l5;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(4));
        uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
        gm_l20 = t65;
    }
    uint8_t t66 = gm_l20;
    if (t66) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t67 = gm_l3;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = GM_LD(void *, (((uint8_t *)t68) + 200));
        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 200) + 8));
        void * t71 = gm_l4;
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t71) + 32));
        if ((uintptr_t)t72 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t72, t70, gm_srco9vbah234t6e, 301, 43);
        uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t69) + (uintptr_t)t72 * 192) + 120));
        gm_l19 = t73;
    }
    uint8_t t74 = gm_l19;
    if (t74) {
        gm_l18 = ((uint8_t)1);
    } else {
        uint8_t t75 = gm_l8;
        uint8_t t76 = (uint8_t)!t75;
        gm_l18 = t76;
    }
    uint8_t t77 = gm_l18;
    if (t77) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t78 = gm_l3;
        uint64_t t79 = gm_l1;
        uint8_t t80 = gm_f_is_used_outside_tbk81ks(t78, t79);
        gm_l17 = t80;
    }
    uint8_t t81 = gm_l17;
    if (t81) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t82 = gm_l4;
    gm_b16_8 t83 = GM_LD(gm_b16_8, ((((uint8_t *)t82) + 40) + 40));
    gm_l9 = t83;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t84 = gm_l10;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t86 = (t84 < t85);
            if (!t86) {
                goto gm_lb5;
            }
            {
                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t89 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t87) + (uintptr_t)t89 * 72), 72);
                        }
                        {
                            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_spe8t3e79vnal));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(6));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s1ft2nrvnhcbp));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(9));
                            gm_t6j6smj7qoctu t93;
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t91);
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t92);
                            uint8_t t94 = 0;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 0, ((uint8_t *)&t90))) t94 = 1;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 16, ((uint8_t *)&t90))) t94 = 1;
                            uint8_t t95 = (uint8_t)(t94);
                            if (t95) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 304, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t96 = gm_l10;
            uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t97;
        }
    }
gm_lb5:;
    {
        {
            {
                void * t98 = gm_l4;
                uint8_t t99 = GM_LD(uint8_t, (((((uint8_t *)t98) + 40) + 64) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                if (!t100) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&F.l12), (((((uint8_t *)t98) + 40) + 64) + 8), 64);
            }
            {
                void * t101 = gm_l3;
                uint64_t t102 = gm_l1;
                gm_f_state_a5bnsjb((void *)&F.l13, (void *)NULL, cx, NULL, t101, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                    if (!t104) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 112);
                    }
                    void * t105 = GM_LD(void *, (((uint8_t *)&F.l12) + 40));
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 8) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)35ULL));
                            if (!t107) {
                                goto gm_lb15;
                            }
                            gm_l23 = ((uint8_t)1);
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_l23 = ((uint8_t)0);
                            goto gm_lb14;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 310, 8);
                    }
gm_lb14:;
                    uint8_t t108 = gm_l23;
                    if (t108) {
                        {
                            {
                                uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)6ULL));
                                if (!t110) {
                                    goto gm_lb18;
                                }
                                gm_l24 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l24 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 311, 12);
                        }
gm_lb17:;
                        uint8_t t111 = gm_l24;
                        if (t111) {
                            gm_b16_8 t112;
                            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sq0dqiq83b924));
                            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t112);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)8ULL));
                            if (!t114) {
                                goto gm_lb21;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 313, 8);
                    }
gm_lb20:;
                    uint8_t t115 = gm_l26;
                    if (t115) {
                        gm_l25 = ((uint8_t)1);
                    } else {
                        {
                            {
                                uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t117 = (uint8_t)(t116 == ((uint8_t)9ULL));
                                if (!t117) {
                                    goto gm_lb24;
                                }
                                gm_l27 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l27 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 313, 26);
                        }
gm_lb23:;
                        uint8_t t118 = gm_l27;
                        gm_l25 = t118;
                    }
                    uint8_t t119 = gm_l25;
                    if (t119) {
                        gm_b16_8 t120;
                        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_svklio0qebpog));
                        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t120);
                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                        goto gm_fdone;
                    }
                    {
                        memset(&gm_l22, 0, sizeof gm_l22);
                    }
                    goto gm_lb12;
                }
gm_lb13:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l22 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb12:;
            {
                memmove(((uint8_t *)&gm_l21), ((uint8_t *)&gm_l22), 24);
            }
            goto gm_lb10;
        }
gm_lb11:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
        gm_l21 = GM_ZERO(gm_th2lqbo77pvsc);
    }
gm_lb10:;
    memmove(gm_out, ((uint8_t *)&gm_l21), 24);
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
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_needless_pub_jqsnq13 F;
    void * gm_l0; /* c */
    uint64_t gm_l1; /* d */
    gm_b16_8 gm_l2; /* scoped */
    void * gm_l3; /* s */
    void * gm_l4; /* decl */
    gm_b16_8 gm_l5; /* name */
    uint8_t gm_l6; /* candidate */
    gm_tl874t2atnlh3 gm_l7; /* span */
    uint8_t gm_l8; /* file_ok */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 708u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    gm_l3 = t28;
    void * t29 = gm_l3;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 240));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 240) + 8));
    uint64_t t33 = gm_l1;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srco9vbah234t6e, 292, 14);
    void * t34 = (void *)(((uint8_t *)t31) + (uintptr_t)t33 * 216);
    gm_l4 = t34;
    void * t35 = gm_l4;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)t35));
    gm_l5 = t36;
    void * t37 = gm_l4;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
            if (!t43) {
                goto gm_lb4;
            }
            void * t44 = gm_l0;
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t44) + 8));
            gm_l6 = t45;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 294, 18);
    }
gm_lb1:;
    void * t46 = gm_l4;
    gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 16));
    gm_l7 = t47;
    gm_tl874t2atnlh3 t48 = gm_l7;
    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t50 = (!gm_eqff85ac10o3(((uint8_t *)&t48), ((uint8_t *)&t49)));
    if (t50) {
        uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 300, 57);
        uint32_t t53 = (uint32_t)t52;
        uint8_t t54 = (t51 < t53);
        gm_l16 = t54;
    } else {
        gm_l16 = ((uint8_t)0);
    }
    uint8_t t55 = gm_l16;
    if (t55) {
        void * t56 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srco9vbah234t6e, 300, 80);
        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t58 * 1));
        gm_l15 = t59;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t60 = gm_l15;
    gm_l8 = t60;
    uint8_t t61 = gm_l6;
    uint8_t t62 = (uint8_t)!t61;
    if (t62) {
        gm_l20 = ((uint8_t)1);
    } else {
        gm_b16_8 t63 = gm_l5;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(4));
        uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
        gm_l20 = t65;
    }
    uint8_t t66 = gm_l20;
    if (t66) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t67 = gm_l3;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = GM_LD(void *, (((uint8_t *)t68) + 200));
        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 200) + 8));
        void * t71 = gm_l4;
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t71) + 32));
        if ((uintptr_t)t72 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t72, t70, gm_srco9vbah234t6e, 301, 43);
        uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t69) + (uintptr_t)t72 * 192) + 120));
        gm_l19 = t73;
    }
    uint8_t t74 = gm_l19;
    if (t74) {
        gm_l18 = ((uint8_t)1);
    } else {
        uint8_t t75 = gm_l8;
        uint8_t t76 = (uint8_t)!t75;
        gm_l18 = t76;
    }
    uint8_t t77 = gm_l18;
    if (t77) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t78 = gm_l3;
        uint64_t t79 = gm_l1;
        uint8_t t80 = gm_f_is_used_outside_tbk81ks(t78, t79);
        gm_l17 = t80;
    }
    uint8_t t81 = gm_l17;
    if (t81) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t82 = gm_l4;
    gm_b16_8 t83 = GM_LD(gm_b16_8, ((((uint8_t *)t82) + 40) + 40));
    gm_l9 = t83;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t84 = gm_l10;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t86 = (t84 < t85);
            if (!t86) {
                goto gm_lb5;
            }
            {
                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t89 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t87) + (uintptr_t)t89 * 72), 72);
                        }
                        {
                            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_spe8t3e79vnal));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(6));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s1ft2nrvnhcbp));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(9));
                            gm_t6j6smj7qoctu t93;
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t91);
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t92);
                            uint8_t t94 = 0;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 0, ((uint8_t *)&t90))) t94 = 1;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 16, ((uint8_t *)&t90))) t94 = 1;
                            uint8_t t95 = (uint8_t)(t94);
                            if (t95) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 304, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t96 = gm_l10;
            uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t97;
        }
    }
gm_lb5:;
    {
        {
            {
                void * t98 = gm_l4;
                uint8_t t99 = GM_LD(uint8_t, (((((uint8_t *)t98) + 40) + 64) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                if (!t100) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&F.l12), (((((uint8_t *)t98) + 40) + 64) + 8), 64);
            }
            {
                void * t101 = gm_l3;
                uint64_t t102 = gm_l1;
                gm_f_state_a5bnsjb_sso7d0d((void *)&F.l13, (void *)NULL, cx, NULL, t101, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                    if (!t104) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 112);
                    }
                    void * t105 = GM_LD(void *, (((uint8_t *)&F.l12) + 40));
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 8) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)35ULL));
                            if (!t107) {
                                goto gm_lb15;
                            }
                            gm_l23 = ((uint8_t)1);
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_l23 = ((uint8_t)0);
                            goto gm_lb14;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 310, 8);
                    }
gm_lb14:;
                    uint8_t t108 = gm_l23;
                    if (t108) {
                        {
                            {
                                uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)6ULL));
                                if (!t110) {
                                    goto gm_lb18;
                                }
                                gm_l24 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l24 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 311, 12);
                        }
gm_lb17:;
                        uint8_t t111 = gm_l24;
                        if (t111) {
                            gm_b16_8 t112;
                            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sq0dqiq83b924));
                            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t112);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)8ULL));
                            if (!t114) {
                                goto gm_lb21;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 313, 8);
                    }
gm_lb20:;
                    uint8_t t115 = gm_l26;
                    if (t115) {
                        gm_l25 = ((uint8_t)1);
                    } else {
                        {
                            {
                                uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t117 = (uint8_t)(t116 == ((uint8_t)9ULL));
                                if (!t117) {
                                    goto gm_lb24;
                                }
                                gm_l27 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l27 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 313, 26);
                        }
gm_lb23:;
                        uint8_t t118 = gm_l27;
                        gm_l25 = t118;
                    }
                    uint8_t t119 = gm_l25;
                    if (t119) {
                        gm_b16_8 t120;
                        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_svklio0qebpog));
                        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t120);
                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                        goto gm_fdone;
                    }
                    {
                        memset(&gm_l22, 0, sizeof gm_l22);
                    }
                    goto gm_lb12;
                }
gm_lb13:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l22 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb12:;
            {
                memmove(((uint8_t *)&gm_l21), ((uint8_t *)&gm_l22), 24);
            }
            goto gm_lb10;
        }
gm_lb11:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
        gm_l21 = GM_ZERO(gm_th2lqbo77pvsc);
    }
gm_lb10:;
    memmove(gm_out, ((uint8_t *)&gm_l21), 24);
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
__attribute__((aligned(4))) uint8_t gm_f_path_eq_l3qbb7v(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_path_eq_l3qbb7v F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    uint32_t gm_l4; /* l1 */
    uint32_t gm_l5; /* x */
    uint32_t gm_l6; /* l2 */
    uint32_t gm_l7; /* y */
    uint64_t gm_l8; /* x */
    uint64_t gm_l9; /* y */
    void * gm_l10; /* b1 */
    uint32_t gm_l11; /* x1 */
    void * gm_l12; /* b2 */
    uint32_t gm_l13; /* x2 */
    void * gm_l14; /* x */
    void * gm_l15; /* y */
    void * gm_l16; /* b1 */
    void * gm_l17; /* x1 */
    void * gm_l18; /* b2 */
    void * gm_l19; /* x2 */
    GM_STACK_CHECK(&F, 471u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    void * t26 = gm_l0;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)15ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 8));
            gm_l2 = t29;
            {
                {
                    void * t30 = gm_l1;
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)15ULL));
                    if (!t32) {
                        goto gm_lb4;
                    }
                    uint32_t t33 = GM_LD(uint32_t, ((((uint8_t *)t30) + 8) + 8));
                    gm_l3 = t33;
                    uint32_t t34 = gm_l2;
                    uint32_t t35 = gm_l3;
                    uint8_t t36 = ((t34 == t35));
                    F.ret = t36;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)16ULL));
            if (!t38) {
                goto gm_lb5;
            }
            uint32_t t39 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 8));
            gm_l4 = t39;
            uint32_t t40 = GM_LD(uint32_t, (((((uint8_t *)t26) + 8) + 8) + 4));
            gm_l5 = t40;
            {
                {
                    void * t41 = gm_l1;
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t41) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)16ULL));
                    if (!t43) {
                        goto gm_lb7;
                    }
                    uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)t41) + 8) + 8));
                    gm_l6 = t44;
                    uint32_t t45 = GM_LD(uint32_t, (((((uint8_t *)t41) + 8) + 8) + 4));
                    gm_l7 = t45;
                    uint32_t t46 = gm_l4;
                    uint32_t t47 = gm_l6;
                    uint8_t t48 = ((t46 == t47));
                    if (t48) {
                        uint32_t t49 = gm_l5;
                        uint32_t t50 = gm_l7;
                        uint8_t t51 = ((t49 == t50));
                        gm_l23 = t51;
                    } else {
                        gm_l23 = ((uint8_t)0);
                    }
                    uint8_t t52 = gm_l23;
                    F.ret = t52;
                    goto gm_fret;
                }
gm_lb7:;
            }
gm_lb6:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)17ULL));
            if (!t54) {
                goto gm_lb8;
            }
            uint64_t t55 = GM_LD(uint64_t, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l8 = t55;
            {
                {
                    void * t56 = gm_l1;
                    uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)17ULL));
                    if (!t58) {
                        goto gm_lb10;
                    }
                    uint64_t t59 = GM_LD(uint64_t, (((((uint8_t *)t56) + 8) + 8) + 16));
                    gm_l9 = t59;
                    uint64_t t60 = gm_l8;
                    uint64_t t61 = gm_l9;
                    uint8_t t62 = ((t60 == t61));
                    F.ret = t62;
                    goto gm_fret;
                }
gm_lb10:;
            }
gm_lb9:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)19ULL));
            if (!t64) {
                goto gm_lb11;
            }
            void * t65 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l10 = t65;
            uint32_t t66 = GM_LD(uint32_t, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l11 = t66;
            {
                {
                    void * t67 = gm_l1;
                    uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)19ULL));
                    if (!t69) {
                        goto gm_lb13;
                    }
                    void * t70 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                    gm_l12 = t70;
                    uint32_t t71 = GM_LD(uint32_t, (((((uint8_t *)t67) + 8) + 8) + 8));
                    gm_l13 = t71;
                    uint32_t t72 = gm_l11;
                    uint32_t t73 = gm_l13;
                    uint8_t t74 = ((t72 == t73));
                    if (t74) {
                        void * t75 = gm_l10;
                        void * t76 = gm_l12;
                        uint8_t t77 = gm_f_path_eq_l3qbb7v(t75, t76);
                        gm_l24 = t77;
                    } else {
                        gm_l24 = ((uint8_t)0);
                    }
                    uint8_t t78 = gm_l24;
                    F.ret = t78;
                    goto gm_fret;
                }
gm_lb13:;
            }
gm_lb12:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)18ULL));
            if (!t80) {
                goto gm_lb14;
            }
            void * t81 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l14 = t81;
            {
                {
                    void * t82 = gm_l1;
                    uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)t82) + 8) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)18ULL));
                    if (!t84) {
                        goto gm_lb16;
                    }
                    void * t85 = GM_LD(void *, ((((uint8_t *)t82) + 8) + 8));
                    gm_l15 = t85;
                    void * t86 = gm_l14;
                    void * t87 = gm_l15;
                    uint8_t t88 = gm_f_path_eq_l3qbb7v(t86, t87);
                    F.ret = t88;
                    goto gm_fret;
                }
gm_lb16:;
            }
gm_lb15:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)20ULL));
            if (!t90) {
                goto gm_lb17;
            }
            void * t91 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l16 = t91;
            void * t92 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l17 = t92;
            {
                {
                    void * t93 = gm_l1;
                    uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t93) + 8) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)20ULL));
                    if (!t95) {
                        goto gm_lb19;
                    }
                    void * t96 = GM_LD(void *, ((((uint8_t *)t93) + 8) + 8));
                    gm_l18 = t96;
                    void * t97 = GM_LD(void *, (((((uint8_t *)t93) + 8) + 8) + 8));
                    gm_l19 = t97;
                    void * t98 = gm_l16;
                    void * t99 = gm_l18;
                    uint8_t t100 = gm_f_path_eq_l3qbb7v(t98, t99);
                    uint8_t t101 = (uint8_t)!t100;
                    if (t101) {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    {
                        {
                            void * t102 = gm_l17;
                            uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t102) + 8) + 0));
                            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)0ULL));
                            if (!t104) {
                                goto gm_lb21;
                            }
                            memmove(((uint8_t *)&F.l20), ((((uint8_t *)t102) + 8) + 8), 48);
                            {
                                {
                                    {
                                        void * t105 = gm_l19;
                                        uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 8) + 0));
                                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
                                        if (!t107) {
                                            goto gm_lb23;
                                        }
                                        memmove(((uint8_t *)&F.l21), ((((uint8_t *)t105) + 8) + 8), 48);
                                    }
                                    {
                                        uint8_t t108 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l20)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                                        F.ret = t108;
                                        goto gm_fret;
                                    }
                                }
gm_lb23:;
                            }
gm_lb22:;
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    void * t109 = gm_l17;
                    void * t110 = gm_l19;
                    uint8_t t111 = gm_f_path_eq_l3qbb7v(t109, t110);
                    F.ret = t111;
                    goto gm_fret;
                }
gm_lb19:;
            }
gm_lb18:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb17:;
        {
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 497, 58);
    }
gm_lb1:;
    uint8_t t112 = gm_l22;
    F.ret = t112;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_root_oq23mha(void * a0, uint32_t a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_root_oq23mha F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* e */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* local */
    uint32_t gm_l6; /* fr */
    void * gm_l7; /* base */
    void * gm_l8; /* base */
    gm_tao63pk3r18v5 gm_l9; /* sl */
    GM_STACK_CHECK(&F, 433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l10;
    void * t9 = gm_l2;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)15ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + 8) + 8));
            gm_l3 = t12;
            uint32_t t13 = gm_l1;
            uint32_t t14 = gm_l3;
            gm_tcc1rq4n1avb2 t15;
            GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t13);
            GM_ST(uint32_t, ((uint8_t *)&t15 + 4), t14);
            gm_t736djc66po0l t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 10, 0);
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[8] = 1;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)16ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint32_t t19 = GM_LD(uint32_t, ((((uint8_t *)t9) + 8) + 8));
            gm_l4 = t19;
            uint32_t t20 = GM_LD(uint32_t, (((((uint8_t *)t9) + 8) + 8) + 4));
            gm_l5 = t20;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            uint32_t t23 = gm_l1;
            uint32_t t24 = gm_l4;
            gm_t9805qtonbsag t25 = gm_f_frame_up_h0ddp1d(t22, t23, t24);
            gm_l10 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t26) {
                uint32_t t27 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                gm_l6 = t27;
            } else {
                gm_t736djc66po0l t28;
                memset(&t28, 0, sizeof t28);
                F.ret = t28;
                goto gm_fret;
            }
            uint32_t t29 = gm_l6;
            uint32_t t30 = gm_l5;
            gm_tcc1rq4n1avb2 t31;
            GM_ST(uint32_t, ((uint8_t *)&t31 + 0), t29);
            GM_ST(uint32_t, ((uint8_t *)&t31 + 4), t30);
            gm_t736djc66po0l t32;
            GM_ST(uint8_t, (uint8_t *)&t32 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t32 + 10, 0);
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t32), t31);
            ((uint8_t *)&t32)[8] = 1;
            F.ret = t32;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)19ULL));
            if (!t34) {
                goto gm_lb4;
            }
            void * t35 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l7 = t35;
            void * t36 = gm_l0;
            uint32_t t37 = gm_l1;
            void * t38 = gm_l7;
            gm_t736djc66po0l t39 = gm_f_root_oq23mha(t36, t37, t38);
            F.ret = t39;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)20ULL));
            if (!t41) {
                goto gm_lb5;
            }
            void * t42 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l8 = t42;
            void * t43 = gm_l0;
            void * t44 = GM_LD(void *, ((uint8_t *)t43));
            void * t45 = gm_l8;
            gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
            uint8_t t47 = gm_f_is_array_p7ehais(t44, GM_CONV(gm_csguankko4lmhd, t46));
            if (t47) {
                void * t48 = gm_l0;
                uint32_t t49 = gm_l1;
                void * t50 = gm_l8;
                gm_t736djc66po0l t51 = gm_f_root_oq23mha(t48, t49, t50);
                F.ret = t51;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)21ULL));
            if (!t53) {
                goto gm_lb6;
            }
            memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t9) + 8) + 8), 32);
            void * t54 = gm_l0;
            void * t55 = GM_LD(void *, ((uint8_t *)t54));
            void * t56 = GM_LD(void *, ((uint8_t *)&gm_l9));
            gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t56));
            uint8_t t58 = gm_f_is_array_p7ehais(t55, GM_CONV(gm_csguankko4lmhd, t57));
            if (t58) {
                void * t59 = gm_l0;
                uint32_t t60 = gm_l1;
                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                gm_t736djc66po0l t62 = gm_f_root_oq23mha(t59, t60, t61);
                F.ret = t62;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 320, 5);
    }
gm_lb1:;
    gm_t736djc66po0l t63;
    memset(&t63, 0, sizeof t63);
    F.ret = t63;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_run_checks_c17ks6r F;
    void * gm_l0; /* c */
    void * gm_l2; /* s */
    gm_closure gm_l3; /* file_ok */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint32_t gm_l11; /* f */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    uint32_t gm_l20; /* f */
    void * gm_l21; /* body */
    uint32_t gm_l23; /* outer */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint32_t gm_l26; /* g */
    gm_tf5srh4mp4b3i gm_l27; /* me */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l30; /* callee */
    uint32_t gm_l31; /* g */
    uint64_t gm_l32; /* d */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* k */
    void * gm_l36; /* init */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint32_t gm_l40; /* callee */
    uint64_t gm_l41; /* d */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* f */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint32_t gm_l47; /* body */
    uint32_t gm_l48; /* g */
    gm_b16_8 gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    gm_tl874t2atnlh3 gm_l52; /* span */
    gm_t6j6smj7qoctu gm_l53; /* may */
    gm_b16_8 gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* i */
    void * gm_l60; /* d */
    uint32_t gm_l62; /* f */
    void * gm_l63; /* sum */
    void * gm_l64; /* sig */
    gm_b16_8 gm_l66; /* <tmp> */
    uint64_t gm_l67; /* <tmp> */
    gm_tf1bjg81u0glv gm_l68; /* x */
    gm_b16_8 gm_l69; /* name */
    uint8_t gm_l70; /* declared */
    gm_b16_8 gm_l71; /* <tmp> */
    uint64_t gm_l72; /* <tmp> */
    uint64_t gm_l73; /* j */
    uint64_t gm_l75; /* t */
    uint64_t gm_l76; /* <tmp> */
    uint64_t gm_l77; /* <tmp> */
    uint64_t gm_l78; /* i */
    uint32_t gm_l79; /* f */
    gm_b16_8 gm_l81; /* <tmp> */
    uint64_t gm_l82; /* <tmp> */
    void * gm_l84; /* def */
    uint8_t gm_l85; /* own_params */
    gm_b16_8 gm_l86; /* <tmp> */
    uint64_t gm_l87; /* <tmp> */
    uint64_t gm_l88; /* j */
    uint32_t gm_l90; /* lid */
    uint8_t gm_l91; /* param */
    uint64_t gm_l92; /* writes */
    uint8_t gm_l93; /* mutated */
    void * gm_l94; /* u */
    uint64_t gm_l95; /* uses */
    uint32_t gm_l96; /* n */
    uint64_t gm_l97; /* <tmp> */
    uint64_t gm_l98; /* <tmp> */
    uint64_t gm_l99; /* i */
    void * gm_l100; /* d */
    gm_b16_8 gm_l101; /* name */
    gm_b16_8 gm_l102; /* what */
    uint8_t gm_l104; /* skip */
    gm_b16_8 gm_l105; /* <tmp> */
    uint64_t gm_l106; /* <tmp> */
    gm_b16_8 gm_l109; /* what */
    void * gm_l110; /* inner */
    gm_b16_8 gm_l112; /* <tmp> */
    uint64_t gm_l113; /* <tmp> */
    gm_tl874t2atnlh3 gm_l114; /* span */
    gm_b16_8 gm_l115; /* <tmp> */
    uint64_t gm_l116; /* <tmp> */
    gm_tl874t2atnlh3 gm_l117; /* span */
    gm_tl874t2atnlh3 gm_l118; /* arg */
    gm_b16_8 gm_l119; /* <tmp> */
    uint64_t gm_l120; /* <tmp> */
    gm_tl874t2atnlh3 gm_l121; /* span */
    gm_tl874t2atnlh3 gm_l122; /* qual */
    gm_b16_8 gm_l124; /* <tmp> */
    uint64_t gm_l125; /* <tmp> */
    gm_tl874t2atnlh3 gm_l127; /* span */
    gm_tl874t2atnlh3 gm_l128; /* span */
    gm_tl874t2atnlh3 gm_l129; /* span */
    gm_tl874t2atnlh3 gm_l130; /* span */
    gm_tl874t2atnlh3 gm_l131; /* span */
    gm_tl874t2atnlh3 gm_l132; /* span */
    uint8_t gm_l133; /* keep */
    GM_STACK_CHECK(&F, 9792u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_tpvb4j5d0u97f gm_l134;
    uint8_t gm_l135;
    uint8_t gm_l136;
    gm_t9805qtonbsag gm_l137;
    uint8_t gm_l138;
    gm_tpvb4j5d0u97f gm_l139;
    uint8_t gm_l140;
    uint8_t gm_l141;
    gm_tgsvmddj3e85e gm_l142;
    uint8_t gm_l143;
    uint8_t gm_l144;
    uint8_t gm_l145;
    uint8_t gm_l146;
    uint8_t gm_l147;
    uint8_t gm_l148;
    uint8_t gm_l149;
    gm_tv6kfc58ckdtk gm_l150;
    uint8_t gm_l151;
    uint8_t gm_l152;
    uint8_t gm_l153;
    void * gm_l154;
    gm_t9805qtonbsag gm_l155;
    gm_th2lqbo77pvsc gm_l156;
    uint8_t gm_l157;
    uint8_t gm_l158;
    uint8_t gm_l159;
    uint8_t gm_l160;
    uint8_t gm_l161;
    uint8_t gm_l162;
    uint8_t gm_l163;
    uint8_t gm_l164;
    uint8_t gm_l165;
    uint8_t gm_l166;
    {
        void * t216 = gm_l0;
        void * t217 = GM_LD(void *, ((uint8_t *)t216));
        gm_l2 = t217;
        gm_closure t218 = ((gm_closure){(void *)gm_f_file_ok_10cjeqm, (void *)&F.h, cx});
        gm_l3 = t218;
        gm_trqfvmjtt4sij t219;
        gm_f_list_fsi5en1((void *)&t219, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t219;
        gm_l6 = ((uint64_t)0ULL);
        void * t220 = gm_l2;
        uint64_t t221 = GM_LD(uint64_t, ((((uint8_t *)t220) + 456) + 8));
        gm_l5 = t221;
        {
            for (;;) {
                uint64_t t223 = gm_l6;
                uint64_t t224 = gm_l5;
                uint8_t t225 = (t223 < t224);
                if (!t225) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t226 = (void *)((uint8_t *)&F.l4);
                            gm_tf5srh4mp4b3i t227;
                            memset(&t227, 0, sizeof t227);
                            gm_b0_1 t228 = gm_f_push_s4q134v((void *)NULL, cx, NULL, t226, t227);
                            if (gm_unw.kind) {
                                goto gm_ll222;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 121, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t229 = gm_l6;
                uint64_t t230 = (uint64_t)((uint64_t)t229 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t230;
            }
        }
        goto gm_ls231;
gm_ll222:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls231:;
gm_lb1:;
        gm_l8 = ((uint64_t)0ULL);
        void * t232 = gm_l2;
        void * t233 = GM_LD(void *, ((uint8_t *)t232));
        uint64_t t234 = GM_LD(uint64_t, ((((uint8_t *)t233) + 240) + 8));
        gm_l7 = t234;
        {
            for (;;) {
                uint64_t t236 = gm_l8;
                uint64_t t237 = gm_l7;
                uint8_t t238 = (t236 < t237);
                if (!t238) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t239 = gm_l8;
                            gm_l9 = t239;
                            {
                                {
                                    {
                                        void * t240 = gm_l2;
                                        uint64_t t241 = gm_l9;
                                        gm_f_state_a5bnsjb((void *)&gm_l134, (void *)NULL, cx, NULL, t240, t241);
                                        if (gm_unw.kind) {
                                            goto gm_ll235;
                                        }
                                    }
                                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&gm_l134) + 0));
                                    uint8_t t243 = (uint8_t)(t242 == ((uint8_t)2ULL));
                                    if (!t243) {
                                        goto gm_lb12;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l134) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                            uint8_t t245 = (uint8_t)(t244 == ((uint8_t)6ULL));
                                            if (!t245) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t246 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 8));
                                            gm_l11 = t246;
                                            void * t247 = GM_LD(void *, ((uint8_t *)&F.l4));
                                            uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                            uint32_t t249 = gm_l11;
                                            if ((uintptr_t)t249 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t249, t248, gm_srco9vbah234t6e, 125, 20);
                                            {
                                                {
                                                    uint8_t t250 = (uint8_t)(((((uint8_t *)t247) + (uintptr_t)t249 * 16))[8] != 0);
                                                    if (t250) {
                                                        goto gm_lb16;
                                                    }
                                                    gm_l135 = ((uint8_t)1);
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                                {
                                                    gm_l135 = ((uint8_t)0);
                                                    goto gm_lb15;
                                                }
gm_lb17:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 125, 20);
                                            }
gm_lb15:;
                                            uint8_t t251 = gm_l135;
                                            if (t251) {
                                                void * t252 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                uint32_t t254 = gm_l11;
                                                if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srco9vbah234t6e, 125, 41);
                                                uint64_t t255 = gm_l9;
                                                gm_tf5srh4mp4b3i t256;
                                                GM_ST(uint8_t, (uint8_t *)&t256 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t256 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t256 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t256), t255);
                                                ((uint8_t *)&t256)[8] = 1;
                                                GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t252) + (uintptr_t)t254 * 16), t256);
                                            }
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 122, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t257 = gm_l8;
                uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t258;
            }
        }
        goto gm_ls259;
gm_ll235:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls259:;
gm_lb6:;
    }
    {
        gm_trqfvmjtt4sij t260;
        gm_f_list_go2qg0b((void *)&t260, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t260;
        void * t261 = gm_l2;
        gm_b16_8 t262 = GM_LD(gm_b16_8, (((uint8_t *)t261) + 1080));
        gm_l13 = t262;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t264 = gm_l14;
                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t266 = (t264 < t265);
                if (!t266) {
                    goto gm_lb18;
                }
                {
                    void * t267 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t268 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t269 = gm_l14;
                    {
                        {
                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t267) + (uintptr_t)t269 * 48), 48);
                            void * t270 = (void *)((uint8_t *)&F.l12);
                            uint32_t t271 = GM_LD(uint32_t, (((uint8_t *)&F.l15) + 44));
                            gm_b0_1 t272 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t270, t271);
                            if (gm_unw.kind) {
                                goto gm_ll263;
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 130, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t273 = gm_l14;
                uint64_t t274 = (uint64_t)((uint64_t)t273 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t274;
            }
        }
        goto gm_ls275;
gm_ll263:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls275:;
gm_lb18:;
        gm_trqfvmjtt4sij t276;
        gm_f_list_k5efes8((void *)&t276, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t276;
        gm_l18 = ((uint64_t)0ULL);
        void * t277 = gm_l2;
        uint64_t t278 = GM_LD(uint64_t, ((((uint8_t *)t277) + 496) + 8));
        gm_l17 = t278;
        {
            for (;;) {
                uint64_t t280 = gm_l18;
                uint64_t t281 = gm_l17;
                uint8_t t282 = (t280 < t281);
                if (!t282) {
                    goto gm_lb23;
                }
                {
                    {
                        {
                            uint64_t t283 = gm_l18;
                            gm_l19 = t283;
                            uint64_t t284 = gm_l19;
                            if (!((uint64_t)(t284) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 135, 14);
                            uint32_t t285 = (uint32_t)t284;
                            gm_l20 = t285;
                            void * t286 = gm_l2;
                            void * t287 = GM_LD(void *, (((uint8_t *)t286) + 456));
                            uint64_t t288 = GM_LD(uint64_t, ((((uint8_t *)t286) + 456) + 8));
                            uint64_t t289 = gm_l19;
                            if ((uintptr_t)t289 >= (uintptr_t)(t288)) gm_trap_index((uintptr_t)t289, t288, gm_srco9vbah234t6e, 136, 12);
                            {
                                {
                                    uint8_t t290 = (uint8_t)((((((uint8_t *)t287) + (uintptr_t)t289 * 200) + 96))[24] != 0);
                                    if (t290) {
                                        goto gm_lb29;
                                    }
                                    gm_l136 = ((uint8_t)0);
                                    goto gm_lb28;
                                }
gm_lb29:;
                                {
                                    gm_l136 = ((uint8_t)1);
                                    goto gm_lb28;
                                }
gm_lb30:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 136, 12);
                            }
gm_lb28:;
                            uint8_t t291 = gm_l136;
                            if (t291) {
                                goto gm_lb25;
                            }
                            void * t292 = gm_l2;
                            void * t293 = GM_LD(void *, (((uint8_t *)t292) + 496));
                            uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)t292) + 496) + 8));
                            uint64_t t295 = gm_l19;
                            if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srco9vbah234t6e, 137, 17);
                            uint8_t t296 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t293) + (uintptr_t)t295 * 64) + 40)) != 0);
                            if (t296) {
                                void * t297 = GM_LD(void *, ((((uint8_t *)t293) + (uintptr_t)t295 * 64) + 40));
                                gm_l21 = t297;
                            } else {
                                goto gm_lb25;
                            }
                            gm_trqfvmjtt4sij t298;
                            gm_f_list_go2qg0b((void *)&t298, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll279;
                            }
                            F.l22 = t298;
                            void * t299 = gm_l0;
                            uint32_t t300 = gm_l20;
                            void * t301 = gm_l21;
                            void * t302 = (void *)((uint8_t *)&F.l22);
                            gm_b0_1 t303 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t299, t300, t301, t302);
                            if (gm_unw.kind) {
                                goto gm_ll279;
                            }
                            void * t304 = gm_l2;
                            void * t305 = (void *)(((uint8_t *)t304) + 3632);
                            uint32_t t306 = gm_l20;
                            gm_t9805qtonbsag t307 = gm_f_get_q3uemcr(t305, t306);
                            gm_l137 = t307;
                            uint8_t t308 = (uint8_t)((((uint8_t *)&gm_l137))[4] != 0);
                            if (t308) {
                                uint32_t t309 = GM_LD(uint32_t, ((uint8_t *)&gm_l137));
                                gm_l23 = t309;
                            } else {
                                uint32_t t310 = gm_l20;
                                gm_l23 = t310;
                            }
                            void * t311 = gm_l0;
                            void * t312 = GM_LD(void *, (((uint8_t *)t311) + 160));
                            uint64_t t313 = GM_LD(uint64_t, ((((uint8_t *)t311) + 160) + 8));
                            uint32_t t314 = gm_l20;
                            if ((uintptr_t)t314 >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)t314, t313, gm_srco9vbah234t6e, 142, 12);
                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)t312) + (uintptr_t)t314 * 1));
                            if (t315) {
                                void * t316 = gm_l0;
                                void * t317 = GM_LD(void *, (((uint8_t *)t316) + 160));
                                uint64_t t318 = GM_LD(uint64_t, ((((uint8_t *)t316) + 160) + 8));
                                uint32_t t319 = gm_l23;
                                if ((uintptr_t)t319 >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)t319, t318, gm_srco9vbah234t6e, 142, 26);
                                GM_ST(uint8_t, (((uint8_t *)t317) + (uintptr_t)t319 * 1), ((uint8_t)1));
                            }
                            uint32_t t320 = gm_l23;
                            gm_b16_8 t321 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                            uint8_t t322 = 0;
                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t321) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t321))) + i * 4, ((uint8_t *)&t320))) { t322 = 1; break; }
                            uint8_t t323 = (uint8_t)(t322);
                            if (t323) {
                                gm_b16_8 t324 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                                gm_l24 = t324;
                                gm_l25 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t326 = gm_l25;
                                        uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                        uint8_t t328 = (t326 < t327);
                                        if (!t328) {
                                            goto gm_lb31;
                                        }
                                        {
                                            void * t329 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                            uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                            uint64_t t331 = gm_l25;
                                            {
                                                {
                                                    uint32_t t332 = GM_LD(uint32_t, (((uint8_t *)t329) + (uintptr_t)t331 * 4));
                                                    gm_l26 = t332;
                                                    void * t333 = (void *)((uint8_t *)&F.l16);
                                                    uint32_t t334 = gm_l23;
                                                    void * t335 = gm_l2;
                                                    uint32_t t336 = gm_l26;
                                                    uint32_t t337 = gm_f_generic_of_1861hm9(t335, t336);
                                                    gm_tcc1rq4n1avb2 t338;
                                                    GM_ST(uint32_t, ((uint8_t *)&t338 + 0), t334);
                                                    GM_ST(uint32_t, ((uint8_t *)&t338 + 4), t337);
                                                    gm_b0_1 t339 = gm_f_push_sgikgd8((void *)NULL, cx, NULL, t333, t338);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll325;
                                                    }
                                                    goto gm_lb34;
                                                }
gm_lb35:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 144, 13);
                                            }
gm_lb34:;
                                        }
gm_lb33:;
                                        uint64_t t340 = gm_l25;
                                        uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                                        gm_l25 = t341;
                                    }
                                }
                                goto gm_ls342;
gm_ll325:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb31; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb33; }
                                }
                                goto gm_ll279;
gm_ls342:;
gm_lb31:;
                            }
                            void * t343 = GM_LD(void *, ((uint8_t *)&F.l4));
                            uint64_t t344 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint32_t t345 = gm_l23;
                            if ((uintptr_t)t345 >= (uintptr_t)(t344)) gm_trap_index((uintptr_t)t345, t344, gm_srco9vbah234t6e, 146, 15);
                            gm_tf5srh4mp4b3i t346 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)t343) + (uintptr_t)t345 * 16));
                            gm_l27 = t346;
                            gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                            gm_l28 = t347;
                            gm_l29 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t349 = gm_l29;
                                    uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    uint8_t t351 = (t349 < t350);
                                    if (!t351) {
                                        goto gm_lb36;
                                    }
                                    {
                                        void * t352 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        uint64_t t354 = gm_l29;
                                        {
                                            {
                                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t352) + (uintptr_t)t354 * 4));
                                                gm_l30 = t355;
                                                void * t356 = gm_l2;
                                                uint32_t t357 = gm_l30;
                                                uint32_t t358 = gm_f_generic_of_1861hm9(t356, t357);
                                                gm_l31 = t358;
                                                {
                                                    {
                                                        void * t359 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t360 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        uint32_t t361 = gm_l31;
                                                        if ((uintptr_t)t361 >= (uintptr_t)(t360)) gm_trap_index((uintptr_t)t361, t360, gm_srco9vbah234t6e, 149, 21);
                                                        uint8_t t362 = (uint8_t)(((((uint8_t *)t359) + (uintptr_t)t361 * 16))[8] != 0);
                                                        if (!t362) {
                                                            goto gm_lb42;
                                                        }
                                                        uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)t359) + (uintptr_t)t361 * 16));
                                                        gm_l32 = t363;
                                                        gm_tf5srh4mp4b3i t364 = gm_l27;
                                                        uint64_t t365 = gm_l32;
                                                        gm_tf5srh4mp4b3i t366;
                                                        GM_ST(uint8_t, (uint8_t *)&t366 + 9, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t366 + 10, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t366 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t366), t365);
                                                        ((uint8_t *)&t366)[8] = 1;
                                                        uint8_t t367 = (!gm_eq7mri15hk78(((uint8_t *)&t364), ((uint8_t *)&t366)));
                                                        if (t367) {
                                                            void * t368 = gm_l0;
                                                            void * t369 = GM_LD(void *, (((uint8_t *)t368) + 80));
                                                            uint64_t t370 = GM_LD(uint64_t, ((((uint8_t *)t368) + 80) + 8));
                                                            uint64_t t371 = gm_l32;
                                                            if ((uintptr_t)t371 >= (uintptr_t)(t370)) gm_trap_index((uintptr_t)t371, t370, gm_srco9vbah234t6e, 150, 34);
                                                            GM_ST(uint8_t, (((uint8_t *)t369) + (uintptr_t)t371 * 1), ((uint8_t)1));
                                                        }
                                                        goto gm_lb41;
                                                    }
gm_lb42:;
                                                }
gm_lb41:;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 147, 9);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t372 = gm_l29;
                                    uint64_t t373 = (uint64_t)((uint64_t)t372 + (uint64_t)((uint64_t)1ULL));
                                    gm_l29 = t373;
                                }
                            }
gm_lb36:;
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 134, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t374 = gm_l18;
                uint64_t t375 = (uint64_t)((uint64_t)t374 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t375;
            }
        }
        goto gm_ls376;
gm_ll279:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls376:;
gm_lb23:;
    }
    {
        gm_l34 = ((uint64_t)0ULL);
        void * t377 = gm_l2;
        uint64_t t378 = GM_LD(uint64_t, ((((uint8_t *)t377) + 2280) + 8));
        gm_l33 = t378;
        {
            for (;;) {
                uint64_t t380 = gm_l34;
                uint64_t t381 = gm_l33;
                uint8_t t382 = (t380 < t381);
                if (!t382) {
                    goto gm_lb43;
                }
                {
                    {
                        {
                            uint64_t t383 = gm_l34;
                            gm_l35 = t383;
                            void * t384 = gm_l2;
                            void * t385 = GM_LD(void *, (((uint8_t *)t384) + 2280));
                            uint64_t t386 = GM_LD(uint64_t, ((((uint8_t *)t384) + 2280) + 8));
                            uint64_t t387 = gm_l35;
                            if ((uintptr_t)t387 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t387, t386, gm_srco9vbah234t6e, 155, 17);
                            uint8_t t388 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t385) + (uintptr_t)t387 * 88) + 64)) != 0);
                            if (t388) {
                                void * t389 = GM_LD(void *, ((((uint8_t *)t385) + (uintptr_t)t387 * 88) + 64));
                                gm_l36 = t389;
                            } else {
                                goto gm_lb45;
                            }
                            gm_trqfvmjtt4sij t390;
                            gm_f_list_go2qg0b((void *)&t390, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll379;
                            }
                            F.l37 = t390;
                            void * t391 = gm_l0;
                            void * t392 = gm_l36;
                            void * t393 = (void *)((uint8_t *)&F.l37);
                            gm_b0_1 t394 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t391, ((uint32_t)4294967295ULL), t392, t393);
                            if (gm_unw.kind) {
                                goto gm_ll379;
                            }
                            gm_b16_8 t395 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                            gm_l38 = t395;
                            gm_l39 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t397 = gm_l39;
                                    uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                    uint8_t t399 = (t397 < t398);
                                    if (!t399) {
                                        goto gm_lb48;
                                    }
                                    {
                                        void * t400 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                        uint64_t t401 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                        uint64_t t402 = gm_l39;
                                        {
                                            {
                                                uint32_t t403 = GM_LD(uint32_t, (((uint8_t *)t400) + (uintptr_t)t402 * 4));
                                                gm_l40 = t403;
                                                {
                                                    {
                                                        void * t404 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t405 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        void * t406 = gm_l2;
                                                        uint32_t t407 = gm_l40;
                                                        uint32_t t408 = gm_f_generic_of_1861hm9(t406, t407);
                                                        if ((uintptr_t)t408 >= (uintptr_t)(t405)) gm_trap_index((uintptr_t)t408, t405, gm_srco9vbah234t6e, 159, 21);
                                                        uint8_t t409 = (uint8_t)(((((uint8_t *)t404) + (uintptr_t)t408 * 16))[8] != 0);
                                                        if (!t409) {
                                                            goto gm_lb54;
                                                        }
                                                        uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)t404) + (uintptr_t)t408 * 16));
                                                        gm_l41 = t410;
                                                        void * t411 = gm_l0;
                                                        void * t412 = GM_LD(void *, (((uint8_t *)t411) + 80));
                                                        uint64_t t413 = GM_LD(uint64_t, ((((uint8_t *)t411) + 80) + 8));
                                                        uint64_t t414 = gm_l41;
                                                        if ((uintptr_t)t414 >= (uintptr_t)(t413)) gm_trap_index((uintptr_t)t414, t413, gm_srco9vbah234t6e, 159, 59);
                                                        GM_ST(uint8_t, (((uint8_t *)t412) + (uintptr_t)t414 * 1), ((uint8_t)1));
                                                        goto gm_lb53;
                                                    }
gm_lb54:;
                                                }
gm_lb53:;
                                                goto gm_lb51;
                                            }
gm_lb52:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 158, 9);
                                        }
gm_lb51:;
                                    }
gm_lb50:;
                                    uint64_t t415 = gm_l39;
                                    uint64_t t416 = (uint64_t)((uint64_t)t415 + (uint64_t)((uint64_t)1ULL));
                                    gm_l39 = t416;
                                }
                            }
gm_lb48:;
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 154, 5);
                    }
gm_lb46:;
                }
gm_lb45:;
                uint64_t t417 = gm_l34;
                uint64_t t418 = (uint64_t)((uint64_t)t417 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t418;
            }
        }
        goto gm_ls419;
gm_ll379:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb43; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb45; }
        }
        goto gm_lad;
gm_ls419:;
gm_lb43:;
    }
    {
        void * t420 = gm_l2;
        gm_b16_8 t421 = GM_LD(gm_b16_8, (((uint8_t *)t420) + 1032));
        gm_l42 = t421;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t423 = gm_l43;
                uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t425 = (t423 < t424);
                if (!t425) {
                    goto gm_lb55;
                }
                {
                    void * t426 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t428 = gm_l43;
                    {
                        {
                            uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)t426) + (uintptr_t)t428 * 4));
                            gm_l44 = t429;
                            void * t430 = gm_l0;
                            void * t431 = GM_LD(void *, (((uint8_t *)t430) + 120));
                            uint64_t t432 = GM_LD(uint64_t, ((((uint8_t *)t430) + 120) + 8));
                            uint32_t t433 = gm_l44;
                            if ((uintptr_t)t433 >= (uintptr_t)(t432)) gm_trap_index((uintptr_t)t433, t432, gm_srco9vbah234t6e, 162, 29);
                            GM_ST(uint8_t, (((uint8_t *)t431) + (uintptr_t)t433 * 1), ((uint8_t)1));
                            goto gm_lb58;
                        }
gm_lb59:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 162, 5);
                    }
gm_lb58:;
                }
gm_lb57:;
                uint64_t t434 = gm_l43;
                uint64_t t435 = (uint64_t)((uint64_t)t434 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t435;
            }
        }
gm_lb55:;
        gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        gm_l45 = t436;
        gm_l46 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t438 = gm_l46;
                uint64_t t439 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                uint8_t t440 = (t438 < t439);
                if (!t440) {
                    goto gm_lb60;
                }
                {
                    void * t441 = GM_LD(void *, ((uint8_t *)&gm_l45));
                    uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                    uint64_t t443 = gm_l46;
                    {
                        {
                            uint32_t t444 = GM_LD(uint32_t, (((uint8_t *)t441) + (uintptr_t)t443 * 8));
                            gm_l47 = t444;
                            uint32_t t445 = GM_LD(uint32_t, ((((uint8_t *)t441) + (uintptr_t)t443 * 8) + 4));
                            gm_l48 = t445;
                            {
                                {
                                    void * t446 = gm_l2;
                                    void * t447 = GM_LD(void *, (((uint8_t *)t446) + 456));
                                    uint64_t t448 = GM_LD(uint64_t, ((((uint8_t *)t446) + 456) + 8));
                                    uint32_t t449 = gm_l48;
                                    if ((uintptr_t)t449 >= (uintptr_t)(t448)) gm_trap_index((uintptr_t)t449, t448, gm_srco9vbah234t6e, 165, 12);
                                    uint64_t t450 = GM_LD(uint64_t, ((((uint8_t *)t447) + (uintptr_t)t449 * 200) + 32));
                                    void * t451 = gm_l2;
                                    void * t452 = GM_LD(void *, (((uint8_t *)t451) + 456));
                                    uint64_t t453 = GM_LD(uint64_t, ((((uint8_t *)t451) + 456) + 8));
                                    uint32_t t454 = gm_l47;
                                    if ((uintptr_t)t454 >= (uintptr_t)(t453)) gm_trap_index((uintptr_t)t454, t453, gm_srco9vbah234t6e, 165, 31);
                                    uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t452) + (uintptr_t)t454 * 200) + 32));
                                    uint8_t t456 = ((t450 == t455));
                                    if (!t456) {
                                        goto gm_lb66;
                                    }
                                    void * t457 = gm_l0;
                                    void * t458 = GM_LD(void *, (((uint8_t *)t457) + 160));
                                    uint64_t t459 = GM_LD(uint64_t, ((((uint8_t *)t457) + 160) + 8));
                                    uint32_t t460 = gm_l48;
                                    if ((uintptr_t)t460 >= (uintptr_t)(t459)) gm_trap_index((uintptr_t)t460, t459, gm_srco9vbah234t6e, 165, 54);
                                    uint8_t t461 = GM_LD(uint8_t, (((uint8_t *)t458) + (uintptr_t)t460 * 1));
                                    if (!t461) {
                                        goto gm_lb66;
                                    }
                                    void * t462 = gm_l0;
                                    void * t463 = GM_LD(void *, (((uint8_t *)t462) + 160));
                                    uint64_t t464 = GM_LD(uint64_t, ((((uint8_t *)t462) + 160) + 8));
                                    uint32_t t465 = gm_l47;
                                    if ((uintptr_t)t465 >= (uintptr_t)(t464)) gm_trap_index((uintptr_t)t465, t464, gm_srco9vbah234t6e, 165, 68);
                                    GM_ST(uint8_t, (((uint8_t *)t463) + (uintptr_t)t465 * 1), ((uint8_t)1));
                                    goto gm_lb65;
                                }
gm_lb66:;
                            }
gm_lb65:;
                            goto gm_lb63;
                        }
gm_lb64:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 164, 5);
                    }
gm_lb63:;
                }
gm_lb62:;
                uint64_t t466 = gm_l46;
                uint64_t t467 = (uint64_t)((uint64_t)t466 + (uint64_t)((uint64_t)1ULL));
                gm_l46 = t467;
            }
        }
gm_lb60:;
    }
    {
        void * t468 = gm_l2;
        gm_b16_8 t469 = GM_LD(gm_b16_8, (((uint8_t *)t468) + 1080));
        gm_l49 = t469;
        gm_l50 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t471 = gm_l50;
                uint64_t t472 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t473 = (t471 < t472);
                if (!t473) {
                    goto gm_lb67;
                }
                {
                    void * t474 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t475 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    uint64_t t476 = gm_l50;
                    {
                        {
                            memmove(((uint8_t *)&F.l51), (((uint8_t *)t474) + (uintptr_t)t476 * 48), 48);
                            void * t477 = gm_l2;
                            void * t478 = GM_LD(void *, (((uint8_t *)t477) + 456));
                            uint64_t t479 = GM_LD(uint64_t, ((((uint8_t *)t477) + 456) + 8));
                            uint32_t t480 = GM_LD(uint32_t, (((uint8_t *)&F.l51) + 44));
                            if ((uintptr_t)t480 >= (uintptr_t)(t479)) gm_trap_index((uintptr_t)t480, t479, gm_srco9vbah234t6e, 168, 17);
                            gm_tl874t2atnlh3 t481 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t478) + (uintptr_t)t480 * 200) + 16));
                            gm_l52 = t481;
                            {
                                {
                                    void * t482 = gm_l0;
                                    void * t483 = GM_LD(void *, (((uint8_t *)t482) + 160));
                                    uint64_t t484 = GM_LD(uint64_t, ((((uint8_t *)t482) + 160) + 8));
                                    uint32_t t485 = GM_LD(uint32_t, (((uint8_t *)&F.l51) + 44));
                                    if ((uintptr_t)t485 >= (uintptr_t)(t484)) gm_trap_index((uintptr_t)t485, t484, gm_srco9vbah234t6e, 169, 16);
                                    uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)t483) + (uintptr_t)t485 * 1));
                                    uint8_t t487 = (uint8_t)!t486;
                                    if (!t487) {
                                        goto gm_lb73;
                                    }
                                    gm_closure t488 = gm_l3;
                                    gm_tl874t2atnlh3 t489 = gm_l52;
                                    gm_closure t490 = t488;
                                    gm_node *ccx491 = t490.cx;
                                    void * t492 = t490.code;
                                    uint8_t t493;
                                    if (GM_PTR_TAGGED(t492)) {
                                        t493 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t492))(GM_CONV(gm_cseahvg8v7p0vs, t489));
                                    } else {
                                        t493 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t492)(t490.env, ccx491, NULL, t489);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll470;
                                    }
                                    if (!t493) {
                                        goto gm_lb73;
                                    }
                                    void * t494 = gm_l0;
                                    void * t495 = (void *)(((uint8_t *)t494) + 264);
                                    gm_tl874t2atnlh3 t496 = gm_l52;
                                    gm_ti4vqlmblhmla t497;
                                    memset(&t497, 0, sizeof t497);
                                    GM_ST(uint8_t, ((uint8_t *)&t497 + 0), ((uint8_t)12ULL));
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t497 + 8), t496);
                                    gm_b0_1 t498 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t495, &t497);
                                    if (gm_unw.kind) {
                                        goto gm_ll470;
                                    }
                                    goto gm_lb72;
                                }
gm_lb73:;
                            }
gm_lb72:;
                            goto gm_lb70;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 167, 5);
                    }
gm_lb70:;
                }
gm_lb69:;
                uint64_t t499 = gm_l50;
                uint64_t t500 = (uint64_t)((uint64_t)t499 + (uint64_t)((uint64_t)1ULL));
                gm_l50 = t500;
            }
        }
        goto gm_ls501;
gm_ll470:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb67; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb69; }
        }
        goto gm_lad;
gm_ls501:;
gm_lb67:;
        void * t502 = gm_l2;
        gm_f_possible_dead_values_u67hk8d((void *)&gm_l53, (void *)NULL, cx, NULL, t502);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t503 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
        gm_l54 = t503;
        gm_l55 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t505 = gm_l55;
                uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                uint8_t t507 = (t505 < t506);
                if (!t507) {
                    goto gm_lb74;
                }
                {
                    void * t508 = GM_LD(void *, ((uint8_t *)&gm_l54));
                    uint64_t t509 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint64_t t510 = gm_l55;
                    {
                        {
                            memmove(((uint8_t *)&F.l56), (((uint8_t *)t508) + (uintptr_t)t510 * 80), 80);
                            gm_closure t511 = gm_l3;
                            gm_tl874t2atnlh3 t512 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l56));
                            gm_closure t513 = t511;
                            gm_node *ccx514 = t513.cx;
                            void * t515 = t513.code;
                            uint8_t t516;
                            if (GM_PTR_TAGGED(t515)) {
                                t516 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t515))(GM_CONV(gm_cseahvg8v7p0vs, t512));
                            } else {
                                t516 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t515)(t513.env, ccx514, NULL, t512);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll504;
                            }
                            if (t516) {
                                void * t517 = gm_l0;
                                void * t518 = (void *)(((uint8_t *)t517) + 264);
                                gm_tl874t2atnlh3 t519 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l56));
                                gm_b16_8 t520 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                gm_b16_8 t521 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 32));
                                gm_b16_8 t522 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 48));
                                gm_tl874t2atnlh3 t523 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l56) + 64));
                                uint8_t t524 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 76));
                                gm_ttdo9s41hoeoa t525;
                                GM_ST(uint32_t, (uint8_t *)&t525 + 12, 0);
                                GM_ST(uint8_t, (uint8_t *)&t525 + 77, 0);
                                GM_ST(uint16_t, (uint8_t *)&t525 + 78, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t525 + 0), t519);
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 16), t520);
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 32), t521);
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 48), t522);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t525 + 64), t523);
                                GM_ST(uint8_t, ((uint8_t *)&t525 + 76), t524);
                                gm_ti4vqlmblhmla t526;
                                GM_ST(uint8_t, (uint8_t *)&t526 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t526 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t526 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)9ULL));
                                GM_ST(gm_ttdo9s41hoeoa, ((uint8_t *)&t526 + 8), t525);
                                gm_b0_1 t527 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t518, &t526);
                                if (gm_unw.kind) {
                                    goto gm_ll504;
                                }
                            }
                            goto gm_lb77;
                        }
gm_lb78:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 173, 5);
                    }
gm_lb77:;
                }
gm_lb76:;
                uint64_t t528 = gm_l55;
                uint64_t t529 = (uint64_t)((uint64_t)t528 + (uint64_t)((uint64_t)1ULL));
                gm_l55 = t529;
            }
        }
        goto gm_ls530;
gm_ll504:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb74; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb76; }
        }
        goto gm_lad;
gm_ls530:;
gm_lb74:;
    }
    {
        gm_l58 = ((uint64_t)0ULL);
        void * t531 = gm_l2;
        void * t532 = GM_LD(void *, ((uint8_t *)t531));
        uint64_t t533 = GM_LD(uint64_t, ((((uint8_t *)t532) + 240) + 8));
        gm_l57 = t533;
        {
            for (;;) {
                uint64_t t535 = gm_l58;
                uint64_t t536 = gm_l57;
                uint8_t t537 = (t535 < t536);
                if (!t537) {
                    goto gm_lb79;
                }
                {
                    {
                        {
                            uint64_t t538 = gm_l58;
                            gm_l59 = t538;
                            void * t539 = gm_l2;
                            void * t540 = GM_LD(void *, ((uint8_t *)t539));
                            void * t541 = GM_LD(void *, (((uint8_t *)t540) + 240));
                            uint64_t t542 = GM_LD(uint64_t, ((((uint8_t *)t540) + 240) + 8));
                            uint64_t t543 = gm_l59;
                            if ((uintptr_t)t543 >= (uintptr_t)(t542)) gm_trap_index((uintptr_t)t543, t542, gm_srco9vbah234t6e, 177, 15);
                            void * t544 = (void *)(((uint8_t *)t541) + (uintptr_t)t543 * 216);
                            gm_l60 = t544;
                            void * t545 = gm_l60;
                            gm_t9qkh0rsooc8d t546 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t545) + 40) + 56));
                            uint8_t t547 = GM_LD(uint8_t, (((uint8_t *)&t546) + 0));
                            uint8_t t548 = (uint8_t)(!(t547 == ((uint8_t)2ULL)));
                            gm_t9qkh0rsooc8d t549;
                            GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)2ULL));
                            if (t548) {
                                gm_l138 = ((uint8_t)1);
                            } else {
                                gm_closure t550 = gm_l3;
                                void * t551 = gm_l60;
                                gm_tl874t2atnlh3 t552 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t551) + 16));
                                gm_closure t553 = t550;
                                gm_node *ccx554 = t553.cx;
                                void * t555 = t553.code;
                                uint8_t t556;
                                if (GM_PTR_TAGGED(t555)) {
                                    t556 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t555))(GM_CONV(gm_cseahvg8v7p0vs, t552));
                                } else {
                                    t556 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t555)(t553.env, ccx554, NULL, t552);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll534;
                                }
                                uint8_t t557 = (uint8_t)!t556;
                                gm_l138 = t557;
                            }
                            uint8_t t558 = gm_l138;
                            if (t558) {
                                goto gm_lb81;
                            }
                            {
                                {
                                    {
                                        void * t559 = gm_l2;
                                        uint64_t t560 = gm_l59;
                                        gm_f_state_a5bnsjb((void *)&gm_l139, (void *)NULL, cx, NULL, t559, t560);
                                        if (gm_unw.kind) {
                                            goto gm_ll534;
                                        }
                                    }
                                    uint8_t t561 = GM_LD(uint8_t, (((uint8_t *)&gm_l139) + 0));
                                    uint8_t t562 = (uint8_t)(t561 == ((uint8_t)2ULL));
                                    if (!t562) {
                                        goto gm_lb85;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l61), (((uint8_t *)&gm_l139) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t563 = GM_LD(uint8_t, (((uint8_t *)&F.l61) + 0));
                                            uint8_t t564 = (uint8_t)(t563 == ((uint8_t)6ULL));
                                            if (!t564) {
                                                goto gm_lb87;
                                            }
                                            uint32_t t565 = GM_LD(uint32_t, (((uint8_t *)&F.l61) + 8));
                                            gm_l62 = t565;
                                            uint32_t t566 = gm_l62;
                                            uint64_t t567 = (uint64_t)t566;
                                            uint64_t t568 = GM_LD(uint64_t, ((((uint8_t *)&gm_l53) + 16) + 8));
                                            uint8_t t569 = (t567 >= t568);
                                            if (t569) {
                                                gm_l140 = ((uint8_t)1);
                                            } else {
                                                void * t570 = gm_l2;
                                                void * t571 = GM_LD(void *, (((uint8_t *)t570) + 456));
                                                uint64_t t572 = GM_LD(uint64_t, ((((uint8_t *)t570) + 456) + 8));
                                                uint32_t t573 = gm_l62;
                                                if ((uintptr_t)t573 >= (uintptr_t)(t572)) gm_trap_index((uintptr_t)t573, t572, gm_srco9vbah234t6e, 181, 40);
                                                {
                                                    {
                                                        uint8_t t574 = (uint8_t)((((((uint8_t *)t571) + (uintptr_t)t573 * 200) + 96))[24] != 0);
                                                        if (t574) {
                                                            goto gm_lb89;
                                                        }
                                                        gm_l141 = ((uint8_t)0);
                                                        goto gm_lb88;
                                                    }
gm_lb89:;
                                                    {
                                                        gm_l141 = ((uint8_t)1);
                                                        goto gm_lb88;
                                                    }
gm_lb90:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 181, 40);
                                                }
gm_lb88:;
                                                uint8_t t575 = gm_l141;
                                                gm_l140 = t575;
                                            }
                                            uint8_t t576 = gm_l140;
                                            if (t576) {
                                                goto gm_lb81;
                                            }
                                            void * t577 = GM_LD(void *, (((uint8_t *)&gm_l53) + 16));
                                            uint64_t t578 = GM_LD(uint64_t, ((((uint8_t *)&gm_l53) + 16) + 8));
                                            uint32_t t579 = gm_l62;
                                            if ((uintptr_t)t579 >= (uintptr_t)(t578)) gm_trap_index((uintptr_t)t579, t578, gm_srco9vbah234t6e, 182, 17);
                                            void * t580 = (void *)(((uint8_t *)t577) + (uintptr_t)t579 * 40);
                                            gm_l63 = t580;
                                            void * t581 = gm_l2;
                                            void * t582 = GM_LD(void *, (((uint8_t *)t581) + 456));
                                            uint64_t t583 = GM_LD(uint64_t, ((((uint8_t *)t581) + 456) + 8));
                                            uint32_t t584 = gm_l62;
                                            if ((uintptr_t)t584 >= (uintptr_t)(t583)) gm_trap_index((uintptr_t)t584, t583, gm_srco9vbah234t6e, 183, 17);
                                            void * t585 = (void *)(((uint8_t *)t582) + (uintptr_t)t584 * 200);
                                            gm_l64 = t585;
                                            gm_trqfvmjtt4sij t586;
                                            gm_f_list_epvducg((void *)&t586, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll534;
                                            }
                                            F.l65 = t586;
                                            void * t587 = gm_l63;
                                            gm_b16_8 t588 = GM_LD(gm_b16_8, ((uint8_t *)t587));
                                            gm_l66 = t588;
                                            gm_l67 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t590 = gm_l67;
                                                    uint64_t t591 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                                                    uint8_t t592 = (t590 < t591);
                                                    if (!t592) {
                                                        goto gm_lb91;
                                                    }
                                                    {
                                                        void * t593 = GM_LD(void *, ((uint8_t *)&gm_l66));
                                                        uint64_t t594 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                                                        uint64_t t595 = gm_l67;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&gm_l68), (((uint8_t *)t593) + (uintptr_t)t595 * 24), 24);
                                                                void * t596 = gm_l64;
                                                                uint64_t t597 = GM_LD(uint64_t, ((uint8_t *)&gm_l68));
                                                                gm_b16_8 t598 = gm_f_dv_param_name_71qd3qp(t596, t597);
                                                                gm_l69 = t598;
                                                                gm_b16_8 t599 = gm_l69;
                                                                gm_b16_8 t600 = GM_LD(gm_b16_8, ((uint8_t *)&F.l65));
                                                                uint8_t t601 = 0;
                                                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t600) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t600))) + i * 16, ((uint8_t *)&t599))) { t601 = 1; break; }
                                                                uint8_t t602 = (uint8_t)(t601);
                                                                if (t602) {
                                                                    goto gm_lb93;
                                                                }
                                                                gm_l70 = ((uint8_t)0);
                                                                void * t603 = gm_l64;
                                                                gm_b16_8 t604 = GM_LD(gm_b16_8, (((uint8_t *)t603) + 40));
                                                                gm_b16_8 t605 = GM_LD(gm_b16_8, ((uint8_t *)&t604));
                                                                gm_l71 = t605;
                                                                gm_l72 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t607 = gm_l72;
                                                                        uint64_t t608 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                        uint8_t t609 = (t607 < t608);
                                                                        if (!t609) {
                                                                            goto gm_lb96;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint64_t t610 = gm_l72;
                                                                                void * t611 = GM_LD(void *, ((uint8_t *)&gm_l71));
                                                                                uint64_t t612 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                                uint64_t t613 = gm_l72;
                                                                                gm_t5v0c8ia6a5mo t614 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t611) + (uintptr_t)t613 * 56));
                                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l142 + 0), t610);
                                                                                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l142 + 8), t614);
                                                                            }
                                                                            {
                                                                                {
                                                                                    uint64_t t615 = GM_LD(uint64_t, ((uint8_t *)&gm_l142));
                                                                                    gm_l73 = t615;
                                                                                    memmove(((uint8_t *)&F.l74), (((uint8_t *)&gm_l142) + 8), 56);
                                                                                    {
                                                                                        {
                                                                                            gm_b16_8 t616 = GM_LD(gm_b16_8, ((uint8_t *)&F.l74));
                                                                                            gm_b16_8 t617 = gm_l69;
                                                                                            uint8_t t618 = (gm_eq0iqiubfm7e(((uint8_t *)&t616), ((uint8_t *)&t617)));
                                                                                            if (!t618) {
                                                                                                goto gm_lb102;
                                                                                            }
                                                                                            uint64_t t619 = gm_l73;
                                                                                            uint8_t t620 = (t619 < ((uint64_t)64ULL));
                                                                                            if (!t620) {
                                                                                                goto gm_lb102;
                                                                                            }
                                                                                            void * t621 = gm_l64;
                                                                                            uint64_t t622 = GM_LD(uint64_t, (((uint8_t *)t621) + 144));
                                                                                            uint64_t t623 = gm_l73;
                                                                                            uint32_t t624 = (uint32_t)t623;
                                                                                            unsigned __int128 n625 = (unsigned __int128)t624;
                                                                                            if (n625 >= 64) gm_trap_shift((uint64_t)n625, "u64", gm_srco9vbah234t6e, 190, 69);
                                                                                            uint64_t r626 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n625);
                                                                                            bool o627 = (uint64_t)(r626 >> (int)n625) != ((uint64_t)1ULL);
                                                                                            if (o627) gm_trap("integer overflow in `<<`", gm_srco9vbah234t6e, 190, 69);
                                                                                            uint64_t t628 = r626;
                                                                                            uint64_t t629 = (uint64_t)(t622 & t628);
                                                                                            uint8_t t630 = (!(t629 == ((uint64_t)0ULL)));
                                                                                            if (!t630) {
                                                                                                goto gm_lb102;
                                                                                            }
                                                                                            gm_l70 = ((uint8_t)1);
                                                                                            goto gm_lb101;
                                                                                        }
gm_lb102:;
                                                                                    }
gm_lb101:;
                                                                                    goto gm_lb99;
                                                                                }
gm_lb100:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 189, 13);
                                                                            }
gm_lb99:;
                                                                        }
gm_lb98:;
                                                                        uint64_t t631 = gm_l72;
                                                                        uint64_t t632 = (uint64_t)((uint64_t)t631 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l72 = t632;
                                                                    }
                                                                }
gm_lb96:;
                                                                uint8_t t633 = gm_l70;
                                                                uint8_t t634 = (uint8_t)!t633;
                                                                if (t634) {
                                                                    void * t635 = (void *)((uint8_t *)&F.l65);
                                                                    gm_b16_8 t636 = gm_l69;
                                                                    gm_b0_1 t637 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t635, t636);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll589;
                                                                    }
                                                                }
                                                                goto gm_lb94;
                                                            }
gm_lb95:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 185, 9);
                                                        }
gm_lb94:;
                                                    }
gm_lb93:;
                                                    uint64_t t638 = gm_l67;
                                                    uint64_t t639 = (uint64_t)((uint64_t)t638 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l67 = t639;
                                                }
                                            }
                                            goto gm_ls640;
gm_ll589:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 13) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb91; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb93; }
                                            }
                                            goto gm_ll534;
gm_ls640:;
gm_lb91:;
                                            uint64_t t641 = GM_LD(uint64_t, (((uint8_t *)&F.l65) + 8));
                                            uint8_t t642 = (t641 > ((uint64_t)0ULL));
                                            if (t642) {
                                                void * t643 = gm_l0;
                                                void * t644 = (void *)(((uint8_t *)t643) + 264);
                                                void * t645 = gm_l60;
                                                gm_b16_8 t646 = GM_LD(gm_b16_8, ((uint8_t *)t645));
                                                void * t647 = gm_l60;
                                                gm_tl874t2atnlh3 t648 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t647) + 16));
                                                void * t649 = gm_l60;
                                                gm_tl874t2atnlh3 t650 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t649) + 40) + 4));
                                                gm_b16_8 t651 = GM_LD(gm_b16_8, ((uint8_t *)&F.l65));
                                                gm_b16_8 t652 = GM_LD(gm_b16_8, ((uint8_t *)&t651));
                                                gm_b16_8 t653;
                                                GM_ST(void *, (uint8_t *)&t653, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t653 + 8, (uintptr_t)(2));
                                                gm_b16_8 t654 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t652, t653);
                                                if (gm_unw.kind) {
                                                    goto gm_ll534;
                                                }
                                                gm_b16_8 t655 = GM_LD(gm_b16_8, ((uint8_t *)&t654));
                                                gm_tt384v6n8ojib t656;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t656 + 0), t646);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t656 + 16), t648);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t656 + 28), t650);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t656 + 40), t655);
                                                gm_ti4vqlmblhmla t657;
                                                GM_ST(uint8_t, (uint8_t *)&t657 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t657 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t657 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t657 + 64, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t657 + 72, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t657 + 80, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t657 + 0), ((uint8_t)10ULL));
                                                GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t657 + 8), t656);
                                                gm_b0_1 t658 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t644, &t657);
                                                if (gm_unw.kind) {
                                                    goto gm_ll534;
                                                }
                                            }
                                            {
                                                {
                                                    void * t659 = gm_l63;
                                                    uint8_t t660 = (uint8_t)(((((uint8_t *)t659) + 16))[8] != 0);
                                                    if (!t660) {
                                                        goto gm_lb104;
                                                    }
                                                    uint64_t t661 = GM_LD(uint64_t, (((uint8_t *)t659) + 16));
                                                    gm_l75 = t661;
                                                    void * t662 = gm_l63;
                                                    uint8_t t663 = GM_LD(uint8_t, (((uint8_t *)t662) + 32));
                                                    uint8_t t664 = (uint8_t)!t663;
                                                    if (!t664) {
                                                        goto gm_lb104;
                                                    }
                                                    void * t665 = gm_l64;
                                                    {
                                                        {
                                                            uint8_t t666 = (uint8_t)(((((uint8_t *)t665) + 132))[4] != 0);
                                                            if (t666) {
                                                                goto gm_lb106;
                                                            }
                                                            gm_l143 = ((uint8_t)1);
                                                            goto gm_lb105;
                                                        }
gm_lb106:;
                                                        {
                                                            gm_l143 = ((uint8_t)0);
                                                            goto gm_lb105;
                                                        }
gm_lb107:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 195, 52);
                                                    }
gm_lb105:;
                                                    uint8_t t667 = gm_l143;
                                                    if (!t667) {
                                                        goto gm_lb104;
                                                    }
                                                    {
                                                        void * t668 = gm_l0;
                                                        void * t669 = (void *)(((uint8_t *)t668) + 264);
                                                        void * t670 = gm_l60;
                                                        gm_b16_8 t671 = GM_LD(gm_b16_8, ((uint8_t *)t670));
                                                        void * t672 = gm_l60;
                                                        gm_tl874t2atnlh3 t673 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t672) + 16));
                                                        void * t674 = gm_l60;
                                                        gm_tl874t2atnlh3 t675 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t674) + 40) + 4));
                                                        void * t676 = gm_l64;
                                                        uint64_t t677 = gm_l75;
                                                        gm_b16_8 t678 = gm_f_dv_param_name_71qd3qp(t676, t677);
                                                        gm_tt384v6n8ojib t679;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t679 + 0), t671);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t679 + 16), t673);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t679 + 28), t675);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t679 + 40), t678);
                                                        gm_ti4vqlmblhmla t680;
                                                        GM_ST(uint8_t, (uint8_t *)&t680 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t680 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t680 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t680 + 64, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t680 + 72, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t680 + 80, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t680 + 0), ((uint8_t)11ULL));
                                                        GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t680 + 8), t679);
                                                        gm_b0_1 t681 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t669, &t680);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll534;
                                                        }
                                                    }
                                                    goto gm_lb103;
                                                }
gm_lb104:;
                                            }
gm_lb103:;
                                            goto gm_lb86;
                                        }
gm_lb87:;
                                        goto gm_lb81;
                                    }
gm_lb86:;
                                    goto gm_lb84;
                                }
gm_lb85:;
                                goto gm_lb81;
                            }
gm_lb84:;
                            goto gm_lb82;
                        }
gm_lb83:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 176, 5);
                    }
gm_lb82:;
                }
gm_lb81:;
                uint64_t t682 = gm_l58;
                uint64_t t683 = (uint64_t)((uint64_t)t682 + (uint64_t)((uint64_t)1ULL));
                gm_l58 = t683;
            }
        }
        goto gm_ls684;
gm_ll534:;
        if (gm_unw.frame == &F.h && gm_unw.label == 12) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb79; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb81; }
        }
        goto gm_lad;
gm_ls684:;
gm_lb79:;
    }
    {
        gm_l77 = ((uint64_t)0ULL);
        void * t685 = gm_l2;
        uint64_t t686 = GM_LD(uint64_t, ((((uint8_t *)t685) + 496) + 8));
        gm_l76 = t686;
        {
            for (;;) {
                {
                    uint64_t t688 = gm_l77;
                    uint64_t t689 = gm_l76;
                    uint8_t t690 = (t688 < t689);
                    if (!t690) {
                        goto gm_lb108;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t691 = gm_l77;
                                        gm_l78 = t691;
                                        uint64_t t692 = gm_l78;
                                        if (!((uint64_t)(t692) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 201, 14);
                                        uint32_t t693 = (uint32_t)t692;
                                        gm_l79 = t693;
                                        void * t694 = gm_l2;
                                        void * t695 = GM_LD(void *, (((uint8_t *)t694) + 456));
                                        uint64_t t696 = GM_LD(uint64_t, ((((uint8_t *)t694) + 456) + 8));
                                        uint64_t t697 = gm_l78;
                                        if ((uintptr_t)t697 >= (uintptr_t)(t696)) gm_trap_index((uintptr_t)t697, t696, gm_srco9vbah234t6e, 202, 12);
                                        {
                                            {
                                                uint8_t t698 = (uint8_t)((((((uint8_t *)t695) + (uintptr_t)t697 * 200) + 96))[24] != 0);
                                                if (t698) {
                                                    goto gm_lb114;
                                                }
                                                gm_l146 = ((uint8_t)0);
                                                goto gm_lb113;
                                            }
gm_lb114:;
                                            {
                                                gm_l146 = ((uint8_t)1);
                                                goto gm_lb113;
                                            }
gm_lb115:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 202, 12);
                                        }
gm_lb113:;
                                        uint8_t t699 = gm_l146;
                                        if (t699) {
                                            gm_l145 = ((uint8_t)1);
                                        } else {
                                            void * t700 = gm_l2;
                                            void * t701 = GM_LD(void *, (((uint8_t *)t700) + 496));
                                            uint64_t t702 = GM_LD(uint64_t, ((((uint8_t *)t700) + 496) + 8));
                                            uint64_t t703 = gm_l78;
                                            if ((uintptr_t)t703 >= (uintptr_t)(t702)) gm_trap_index((uintptr_t)t703, t702, gm_srco9vbah234t6e, 202, 45);
                                            {
                                                {
                                                    uint8_t t704 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t701) + (uintptr_t)t703 * 64) + 40)) != 0);
                                                    if (t704) {
                                                        goto gm_lb117;
                                                    }
                                                    gm_l147 = ((uint8_t)1);
                                                    goto gm_lb116;
                                                }
gm_lb117:;
                                                {
                                                    gm_l147 = ((uint8_t)0);
                                                    goto gm_lb116;
                                                }
gm_lb118:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 202, 45);
                                            }
gm_lb116:;
                                            uint8_t t705 = gm_l147;
                                            gm_l145 = t705;
                                        }
                                        uint8_t t706 = gm_l145;
                                        if (t706) {
                                            gm_l144 = ((uint8_t)1);
                                        } else {
                                            gm_closure t707 = gm_l3;
                                            void * t708 = gm_l2;
                                            void * t709 = GM_LD(void *, (((uint8_t *)t708) + 456));
                                            uint64_t t710 = GM_LD(uint64_t, ((((uint8_t *)t708) + 456) + 8));
                                            uint64_t t711 = gm_l78;
                                            if ((uintptr_t)t711 >= (uintptr_t)(t710)) gm_trap_index((uintptr_t)t711, t710, gm_srco9vbah234t6e, 202, 83);
                                            gm_tl874t2atnlh3 t712 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t709) + (uintptr_t)t711 * 200) + 16));
                                            gm_closure t713 = t707;
                                            gm_node *ccx714 = t713.cx;
                                            void * t715 = t713.code;
                                            uint8_t t716;
                                            if (GM_PTR_TAGGED(t715)) {
                                                t716 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t715))(GM_CONV(gm_cseahvg8v7p0vs, t712));
                                            } else {
                                                t716 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t715)(t713.env, ccx714, NULL, t712);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll687;
                                            }
                                            uint8_t t717 = (uint8_t)!t716;
                                            gm_l144 = t717;
                                        }
                                        uint8_t t718 = gm_l144;
                                        if (t718) {
                                            goto gm_lb110;
                                        }
                                        void * t719 = gm_l2;
                                        uint64_t t720 = gm_l78;
                                        gm_f_possible_dangling_addres_d403vr0((void *)&F.l80, (void *)NULL, cx, NULL, t719, t720);
                                        if (gm_unw.kind) {
                                            goto gm_ll687;
                                        }
                                        gm_b16_8 t721 = GM_LD(gm_b16_8, ((uint8_t *)&F.l80));
                                        gm_l81 = t721;
                                        gm_l82 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t723 = gm_l82;
                                                uint64_t t724 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                                                uint8_t t725 = (t723 < t724);
                                                if (!t725) {
                                                    goto gm_lb119;
                                                }
                                                {
                                                    void * t726 = GM_LD(void *, ((uint8_t *)&gm_l81));
                                                    uint64_t t727 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                                                    uint64_t t728 = gm_l82;
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l83), (((uint8_t *)t726) + (uintptr_t)t728 * 72), 72);
                                                            uint8_t t729 = GM_LD(uint8_t, (((uint8_t *)&F.l83) + 64));
                                                            uint8_t t730 = (uint8_t)!t729;
                                                            if (t730) {
                                                                void * t731 = gm_l0;
                                                                void * t732 = (void *)(((uint8_t *)t731) + 264);
                                                                gm_tl874t2atnlh3 t733 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l83));
                                                                gm_b16_8 t734 = GM_LD(gm_b16_8, (((uint8_t *)&F.l83) + 16));
                                                                gm_tl874t2atnlh3 t735 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l83) + 32));
                                                                gm_b16_8 t736 = GM_LD(gm_b16_8, (((uint8_t *)&F.l83) + 48));
                                                                gm_tllos8achgacq t737;
                                                                GM_ST(uint32_t, (uint8_t *)&t737 + 12, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t737 + 44, 0);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t737 + 0), t733);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t737 + 16), t734);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t737 + 32), t735);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t737 + 48), t736);
                                                                gm_ti4vqlmblhmla t738;
                                                                GM_ST(uint8_t, (uint8_t *)&t738 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t738 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t738 + 4, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t738 + 72, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t738 + 80, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t738 + 0), ((uint8_t)7ULL));
                                                                GM_ST(gm_tllos8achgacq, ((uint8_t *)&t738 + 8), t737);
                                                                gm_b0_1 t739 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t732, &t738);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll722;
                                                                }
                                                            }
                                                            goto gm_lb122;
                                                        }
gm_lb123:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 204, 9);
                                                    }
gm_lb122:;
                                                }
gm_lb121:;
                                                uint64_t t740 = gm_l82;
                                                uint64_t t741 = (uint64_t)((uint64_t)t740 + (uint64_t)((uint64_t)1ULL));
                                                gm_l82 = t741;
                                            }
                                        }
                                        goto gm_ls742;
gm_ll722:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb119; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb121; }
                                        }
                                        goto gm_ll687;
gm_ls742:;
gm_lb119:;
                                    }
                                    {
                                        void * t743 = gm_l2;
                                        uint64_t t744 = gm_l78;
                                        void * t745 = gm_l0;
                                        void * t746 = (void *)(((uint8_t *)t745) + 264);
                                        gm_b0_1 t747 = gm_f_mutated_copies_vc6lpss((void *)NULL, cx, NULL, t743, t744, t746);
                                        if (gm_unw.kind) {
                                            goto gm_ll687;
                                        }
                                        void * t748 = gm_l2;
                                        void * t749 = GM_LD(void *, (((uint8_t *)t748) + 496));
                                        uint64_t t750 = GM_LD(uint64_t, ((((uint8_t *)t748) + 496) + 8));
                                        uint64_t t751 = gm_l78;
                                        if ((uintptr_t)t751 >= (uintptr_t)(t750)) gm_trap_index((uintptr_t)t751, t750, gm_srco9vbah234t6e, 208, 17);
                                        void * t752 = (void *)(((uint8_t *)t749) + (uintptr_t)t751 * 64);
                                        gm_l84 = t752;
                                        void * t753 = gm_l84;
                                        gm_t9qkh0rsooc8d t754 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t753));
                                        uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&t754) + 0));
                                        uint8_t t756 = (uint8_t)((t755 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t757;
                                        GM_ST(uint8_t, ((uint8_t *)&t757 + 0), ((uint8_t)0ULL));
                                        if (t756) {
                                            void * t758 = gm_l0;
                                            void * t759 = GM_LD(void *, (((uint8_t *)t758) + 120));
                                            uint64_t t760 = GM_LD(uint64_t, ((((uint8_t *)t758) + 120) + 8));
                                            uint64_t t761 = gm_l78;
                                            if ((uintptr_t)t761 >= (uintptr_t)(t760)) gm_trap_index((uintptr_t)t761, t760, gm_srco9vbah234t6e, 209, 50);
                                            uint8_t t762 = GM_LD(uint8_t, (((uint8_t *)t759) + (uintptr_t)t761 * 1));
                                            uint8_t t763 = (uint8_t)!t762;
                                            gm_l149 = t763;
                                        } else {
                                            gm_l149 = ((uint8_t)0);
                                        }
                                        uint8_t t764 = gm_l149;
                                        if (t764) {
                                            void * t765 = gm_l2;
                                            void * t766 = GM_LD(void *, (((uint8_t *)t765) + 456));
                                            uint64_t t767 = GM_LD(uint64_t, ((((uint8_t *)t765) + 456) + 8));
                                            uint64_t t768 = gm_l78;
                                            if ((uintptr_t)t768 >= (uintptr_t)(t767)) gm_trap_index((uintptr_t)t768, t767, gm_srco9vbah234t6e, 209, 68);
                                            gm_b16_8 t769 = GM_LD(gm_b16_8, (((uint8_t *)t766) + (uintptr_t)t768 * 200));
                                            gm_b16_8 t770;
                                            GM_ST(void *, (uint8_t *)&t770, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t770 + 8, (uintptr_t)(4));
                                            uint8_t t771 = (!gm_eq0iqiubfm7e(((uint8_t *)&t769), ((uint8_t *)&t770)));
                                            gm_l148 = t771;
                                        } else {
                                            gm_l148 = ((uint8_t)0);
                                        }
                                        uint8_t t772 = gm_l148;
                                        gm_l85 = t772;
                                        void * t773 = gm_l84;
                                        gm_b16_8 t774 = GM_LD(gm_b16_8, (((uint8_t *)t773) + 24));
                                        gm_b16_8 t775 = GM_LD(gm_b16_8, ((uint8_t *)&t774));
                                        gm_l86 = t775;
                                        gm_l87 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t777 = gm_l87;
                                                uint64_t t778 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                                                uint8_t t779 = (t777 < t778);
                                                if (!t779) {
                                                    goto gm_lb124;
                                                }
                                                {
                                                    {
                                                        uint64_t t780 = gm_l87;
                                                        void * t781 = GM_LD(void *, ((uint8_t *)&gm_l86));
                                                        uint64_t t782 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                                                        uint64_t t783 = gm_l87;
                                                        gm_tmb01slovb6mb t784 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t781) + (uintptr_t)t783 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l150 + 0), t780);
                                                        GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l150 + 8), t784);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t785 = GM_LD(uint64_t, ((uint8_t *)&gm_l150));
                                                            gm_l88 = t785;
                                                            memmove(((uint8_t *)&F.l89), (((uint8_t *)&gm_l150) + 8), 40);
                                                            uint64_t t786 = gm_l88;
                                                            if (!((uint64_t)(t786) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 211, 20);
                                                            uint32_t t787 = (uint32_t)t786;
                                                            gm_l90 = t787;
                                                            gm_tl874t2atnlh3 t788 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                            gm_tl874t2atnlh3 t789 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                            uint8_t t790 = (gm_eqff85ac10o3(((uint8_t *)&t788), ((uint8_t *)&t789)));
                                                            if (t790) {
                                                                gm_l153 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t791 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                gm_b16_8 t792;
                                                                GM_ST(void *, (uint8_t *)&t792, (void *)(gm_s1f440st4mnkp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t792 + 8, (uintptr_t)(1));
                                                                uint8_t t793 = gm_f_starts_with_6vvt01e(t791, t792);
                                                                gm_l153 = t793;
                                                            }
                                                            uint8_t t794 = gm_l153;
                                                            if (t794) {
                                                                gm_l152 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t795 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                gm_b16_8 t796;
                                                                GM_ST(void *, (uint8_t *)&t796, (void *)(gm_sfdbfrv46lihd));
                                                                GM_ST(uintptr_t, (uint8_t *)&t796 + 8, (uintptr_t)(1));
                                                                uint8_t t797 = gm_f_starts_with_6vvt01e(t795, t796);
                                                                gm_l152 = t797;
                                                            }
                                                            uint8_t t798 = gm_l152;
                                                            if (t798) {
                                                                gm_l151 = ((uint8_t)1);
                                                            } else {
                                                                gm_closure t799 = gm_l3;
                                                                gm_tl874t2atnlh3 t800 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                gm_closure t801 = t799;
                                                                gm_node *ccx802 = t801.cx;
                                                                void * t803 = t801.code;
                                                                uint8_t t804;
                                                                if (GM_PTR_TAGGED(t803)) {
                                                                    t804 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t803))(GM_CONV(gm_cseahvg8v7p0vs, t800));
                                                                } else {
                                                                    t804 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t803)(t801.env, ccx802, NULL, t800);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll776;
                                                                }
                                                                uint8_t t805 = (uint8_t)!t804;
                                                                gm_l151 = t805;
                                                            }
                                                            uint8_t t806 = gm_l151;
                                                            if (t806) {
                                                                goto gm_lb126;
                                                            }
                                                            uint32_t t807 = gm_l90;
                                                            void * t808 = gm_l84;
                                                            gm_b16_8 t809 = GM_LD(gm_b16_8, (((uint8_t *)t808) + 8));
                                                            uint8_t t810 = 0;
                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t809) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t809))) + i * 4, ((uint8_t *)&t807))) { t810 = 1; break; }
                                                            uint8_t t811 = (uint8_t)(t810);
                                                            gm_l91 = t811;
                                                            {
                                                                {
                                                                    uint8_t t812 = gm_l91;
                                                                    if (!t812) {
                                                                        goto gm_lb130;
                                                                    }
                                                                    uint8_t t813 = gm_l85;
                                                                    uint8_t t814 = (uint8_t)!t813;
                                                                    if (!t814) {
                                                                        goto gm_lb130;
                                                                    }
                                                                    goto gm_lb126;
                                                                }
gm_lb130:;
                                                            }
gm_lb129:;
                                                            {
                                                                {
                                                                    uint8_t t815 = gm_l91;
                                                                    uint8_t t816 = (uint8_t)!t815;
                                                                    if (!t816) {
                                                                        goto gm_lb132;
                                                                    }
                                                                    void * t817 = gm_l0;
                                                                    void * t818 = (void *)(((uint8_t *)t817) + 200);
                                                                    uint32_t t819 = gm_l79;
                                                                    uint32_t t820 = gm_l90;
                                                                    gm_tcc1rq4n1avb2 t821;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t821 + 0), t819);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t821 + 4), t820);
                                                                    uint8_t t822 = gm_f_contains_14ai471(t818, t821);
                                                                    uint8_t t823 = (uint8_t)!t822;
                                                                    if (!t823) {
                                                                        goto gm_lb132;
                                                                    }
                                                                    goto gm_lb126;
                                                                }
gm_lb132:;
                                                            }
gm_lb131:;
                                                            gm_l92 = ((uint64_t)0ULL);
                                                            gm_l93 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    void * t824 = gm_l0;
                                                                    void * t825 = (void *)(((uint8_t *)t824) + 16);
                                                                    uint32_t t826 = gm_l79;
                                                                    uint32_t t827 = gm_l90;
                                                                    gm_tcc1rq4n1avb2 t828;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t828 + 0), t826);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t828 + 4), t827);
                                                                    void * t829 = gm_f_get_ptr_1a4voen(t825, t828);
                                                                    gm_l154 = t829;
                                                                    uint8_t t830 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l154)) != 0);
                                                                    if (!t830) {
                                                                        goto gm_lb134;
                                                                    }
                                                                    void * t831 = GM_LD(void *, ((uint8_t *)&gm_l154));
                                                                    gm_l94 = t831;
                                                                    void * t832 = gm_l94;
                                                                    uint64_t t833 = GM_LD(uint64_t, (((uint8_t *)t832) + 8));
                                                                    gm_l92 = t833;
                                                                    void * t834 = gm_l94;
                                                                    uint8_t t835 = GM_LD(uint8_t, (((uint8_t *)t834) + 40));
                                                                    gm_l93 = t835;
                                                                    goto gm_lb133;
                                                                }
gm_lb134:;
                                                            }
gm_lb133:;
                                                            gm_l95 = ((uint64_t)0ULL);
                                                            {
                                                                {
                                                                    void * t836 = gm_l2;
                                                                    void * t837 = (void *)(((uint8_t *)t836) + 3568);
                                                                    gm_tl874t2atnlh3 t838 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                    gm_t9805qtonbsag t839 = gm_f_get_rlnefnq(t837, GM_CONV(gm_cseahvg8v7p0vs, t838));
                                                                    gm_l155 = t839;
                                                                    uint8_t t840 = (uint8_t)((((uint8_t *)&gm_l155))[4] != 0);
                                                                    if (!t840) {
                                                                        goto gm_lb136;
                                                                    }
                                                                    uint32_t t841 = GM_LD(uint32_t, ((uint8_t *)&gm_l155));
                                                                    gm_l96 = t841;
                                                                    uint32_t t842 = gm_l96;
                                                                    uint64_t t843 = (uint64_t)t842;
                                                                    gm_l95 = t843;
                                                                    goto gm_lb135;
                                                                }
gm_lb136:;
                                                            }
gm_lb135:;
                                                            uint64_t t844 = gm_l95;
                                                            uint64_t t845 = gm_l92;
                                                            uint8_t t846 = ((t844 == t845));
                                                            if (t846) {
                                                                void * t847 = gm_l0;
                                                                void * t848 = (void *)(((uint8_t *)t847) + 264);
                                                                gm_b16_8 t849 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                gm_tl874t2atnlh3 t850 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                uint8_t t851 = gm_l91;
                                                                uint64_t t852 = gm_l92;
                                                                uint8_t t853 = (t852 > ((uint64_t)0ULL));
                                                                gm_tppdoi1slt2pr t854;
                                                                GM_ST(uint16_t, (uint8_t *)&t854 + 30, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t854 + 0), t849);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t854 + 16), t850);
                                                                GM_ST(uint8_t, ((uint8_t *)&t854 + 28), t851);
                                                                GM_ST(uint8_t, ((uint8_t *)&t854 + 29), t853);
                                                                gm_ti4vqlmblhmla t855;
                                                                memset(&t855, 0, sizeof t855);
                                                                GM_ST(uint8_t, ((uint8_t *)&t855 + 0), ((uint8_t)0ULL));
                                                                GM_ST(gm_tppdoi1slt2pr, ((uint8_t *)&t855 + 8), t854);
                                                                gm_b0_1 t856 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t848, &t855);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll776;
                                                                }
                                                            } else {
                                                                {
                                                                    {
                                                                        uint8_t t857 = GM_LD(uint8_t, (((uint8_t *)&F.l89) + 20));
                                                                        if (!t857) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        uint8_t t858 = gm_l91;
                                                                        uint8_t t859 = (uint8_t)!t858;
                                                                        if (!t859) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        uint8_t t860 = gm_l93;
                                                                        uint8_t t861 = (uint8_t)!t860;
                                                                        if (!t861) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        uint64_t t862 = gm_l92;
                                                                        uint8_t t863 = ((t862 == ((uint64_t)0ULL)));
                                                                        if (!t863) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        {
                                                                            void * t864 = gm_l0;
                                                                            void * t865 = (void *)(((uint8_t *)t864) + 264);
                                                                            gm_b16_8 t866 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                            gm_tl874t2atnlh3 t867 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                            gm_t08olq97rscn3 t868;
                                                                            GM_ST(uint32_t, (uint8_t *)&t868 + 28, 0);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t868 + 0), t866);
                                                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t868 + 16), t867);
                                                                            gm_ti4vqlmblhmla t869;
                                                                            memset(&t869, 0, sizeof t869);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t869 + 0), ((uint8_t)1ULL));
                                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t869 + 8), t868);
                                                                            gm_b0_1 t870 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t865, &t869);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll776;
                                                                            }
                                                                        }
                                                                        goto gm_lb137;
                                                                    }
gm_lb138:;
                                                                }
gm_lb137:;
                                                            }
                                                            goto gm_lb127;
                                                        }
gm_lb128:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 210, 9);
                                                    }
gm_lb127:;
                                                }
gm_lb126:;
                                                uint64_t t871 = gm_l87;
                                                uint64_t t872 = (uint64_t)((uint64_t)t871 + (uint64_t)((uint64_t)1ULL));
                                                gm_l87 = t872;
                                            }
                                        }
                                        goto gm_ls873;
gm_ll776:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 17) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb124; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb126; }
                                        }
                                        goto gm_ll687;
gm_ls873:;
gm_lb124:;
                                    }
                                    {
                                        goto gm_lb111;
                                    }
                                }
gm_lb112:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 200, 5);
                            }
                        }
gm_lb111:;
                    }
gm_lb110:;
                }
                {
                    uint64_t t874 = gm_l77;
                    uint64_t t875 = (uint64_t)((uint64_t)t874 + (uint64_t)((uint64_t)1ULL));
                    gm_l77 = t875;
                }
            }
        }
        goto gm_ls876;
gm_ll687:;
        if (gm_unw.frame == &F.h && gm_unw.label == 15) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb108; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb110; }
        }
        goto gm_lad;
gm_ls876:;
gm_lb108:;
    }
    {
        gm_l98 = ((uint64_t)0ULL);
        void * t877 = gm_l2;
        void * t878 = GM_LD(void *, ((uint8_t *)t877));
        uint64_t t879 = GM_LD(uint64_t, ((((uint8_t *)t878) + 240) + 8));
        gm_l97 = t879;
        {
            for (;;) {
                {
                    uint64_t t881 = gm_l98;
                    uint64_t t882 = gm_l97;
                    uint8_t t883 = (t881 < t882);
                    if (!t883) {
                        goto gm_lb139;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t884 = gm_l98;
                                        gm_l99 = t884;
                                        void * t885 = gm_l2;
                                        void * t886 = GM_LD(void *, ((uint8_t *)t885));
                                        void * t887 = GM_LD(void *, (((uint8_t *)t886) + 240));
                                        uint64_t t888 = GM_LD(uint64_t, ((((uint8_t *)t886) + 240) + 8));
                                        uint64_t t889 = gm_l99;
                                        if ((uintptr_t)t889 >= (uintptr_t)(t888)) gm_trap_index((uintptr_t)t889, t888, gm_srco9vbah234t6e, 233, 15);
                                        void * t890 = (void *)(((uint8_t *)t887) + (uintptr_t)t889 * 216);
                                        gm_l100 = t890;
                                        void * t891 = gm_l100;
                                        gm_b16_8 t892 = GM_LD(gm_b16_8, ((uint8_t *)t891));
                                        gm_l101 = t892;
                                        {
                                            {
                                                {
                                                    void * t893 = gm_l0;
                                                    uint64_t t894 = gm_l99;
                                                    gm_b16_8 t895 = F.l1;
                                                    gm_f_needless_pub_jqsnq13((void *)&gm_l156, (void *)NULL, cx, NULL, t893, t894, t895);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                uint8_t t896 = (uint8_t)((((uint8_t *)&gm_l156))[16] != 0);
                                                if (!t896) {
                                                    goto gm_lb145;
                                                }
                                                gm_b16_8 t897 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l156));
                                                gm_l102 = t897;
                                                {
                                                    void * t898 = gm_l0;
                                                    void * t899 = (void *)(((uint8_t *)t898) + 264);
                                                    void * t900 = gm_l100;
                                                    gm_b16_8 t901 = GM_LD(gm_b16_8, ((uint8_t *)t900));
                                                    void * t902 = gm_l100;
                                                    gm_tl874t2atnlh3 t903 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t902) + 16));
                                                    void * t904 = gm_l100;
                                                    gm_t9qkh0rsooc8d t905 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t904) + 40) + 56));
                                                    gm_b16_8 t906 = gm_l102;
                                                    gm_t26d2uc07m5o2 t907;
                                                    GM_ST(uint8_t, (uint8_t *)&t907 + 29, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t907 + 30, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t907 + 0), t901);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t907 + 16), t903);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t907 + 28), t905);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t907 + 32), t906);
                                                    gm_ti4vqlmblhmla t908;
                                                    memset(&t908, 0, sizeof t908);
                                                    GM_ST(uint8_t, ((uint8_t *)&t908 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_t26d2uc07m5o2, ((uint8_t *)&t908 + 8), t907);
                                                    gm_b0_1 t909 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t899, &t908);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                goto gm_lb144;
                                            }
gm_lb145:;
                                        }
gm_lb144:;
                                        void * t910 = gm_l100;
                                        gm_t9qkh0rsooc8d t911 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t910) + 40) + 56));
                                        uint8_t t912 = GM_LD(uint8_t, (((uint8_t *)&t911) + 0));
                                        uint8_t t913 = (uint8_t)((t912 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t914;
                                        GM_ST(uint8_t, ((uint8_t *)&t914 + 0), ((uint8_t)2ULL));
                                        if (t913) {
                                            gm_l162 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t915 = gm_l101;
                                            gm_b16_8 t916;
                                            GM_ST(void *, (uint8_t *)&t916, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t916 + 8, (uintptr_t)(4));
                                            uint8_t t917 = (gm_eq0iqiubfm7e(((uint8_t *)&t915), ((uint8_t *)&t916)));
                                            gm_l162 = t917;
                                        }
                                        uint8_t t918 = gm_l162;
                                        if (t918) {
                                            gm_l161 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t919 = gm_l101;
                                            gm_b16_8 t920;
                                            GM_ST(void *, (uint8_t *)&t920, (void *)(gm_sfdbfrv46lihd));
                                            GM_ST(uintptr_t, (uint8_t *)&t920 + 8, (uintptr_t)(1));
                                            uint8_t t921 = gm_f_starts_with_6vvt01e(t919, t920);
                                            gm_l161 = t921;
                                        }
                                        uint8_t t922 = gm_l161;
                                        if (t922) {
                                            gm_l160 = ((uint8_t)1);
                                        } else {
                                            void * t923 = gm_l2;
                                            void * t924 = GM_LD(void *, ((uint8_t *)t923));
                                            void * t925 = GM_LD(void *, (((uint8_t *)t924) + 200));
                                            uint64_t t926 = GM_LD(uint64_t, ((((uint8_t *)t924) + 200) + 8));
                                            void * t927 = gm_l100;
                                            uint64_t t928 = GM_LD(uint64_t, (((uint8_t *)t927) + 32));
                                            if ((uintptr_t)t928 >= (uintptr_t)(t926)) gm_trap_index((uintptr_t)t928, t926, gm_srco9vbah234t6e, 238, 80);
                                            uint8_t t929 = GM_LD(uint8_t, ((((uint8_t *)t925) + (uintptr_t)t928 * 192) + 120));
                                            gm_l160 = t929;
                                        }
                                    }
                                    {
                                        uint8_t t930 = gm_l160;
                                        if (t930) {
                                            gm_l159 = ((uint8_t)1);
                                        } else {
                                            gm_closure t931 = gm_l3;
                                            void * t932 = gm_l100;
                                            gm_tl874t2atnlh3 t933 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t932) + 16));
                                            gm_closure t934 = t931;
                                            gm_node *ccx935 = t934.cx;
                                            void * t936 = t934.code;
                                            uint8_t t937;
                                            if (GM_PTR_TAGGED(t936)) {
                                                t937 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t936))(GM_CONV(gm_cseahvg8v7p0vs, t933));
                                            } else {
                                                t937 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t936)(t934.env, ccx935, NULL, t933);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll880;
                                            }
                                            uint8_t t938 = (uint8_t)!t937;
                                            gm_l159 = t938;
                                        }
                                        uint8_t t939 = gm_l159;
                                        if (t939) {
                                            gm_l158 = ((uint8_t)1);
                                        } else {
                                            void * t940 = gm_l2;
                                            uint64_t t941 = gm_l99;
                                            uint8_t t942 = gm_f_is_decl_used_oldf2ja(t940, t941);
                                            gm_l158 = t942;
                                        }
                                        uint8_t t943 = gm_l158;
                                        if (t943) {
                                            gm_l157 = ((uint8_t)1);
                                        } else {
                                            void * t944 = gm_l0;
                                            void * t945 = GM_LD(void *, (((uint8_t *)t944) + 80));
                                            uint64_t t946 = GM_LD(uint64_t, ((((uint8_t *)t944) + 80) + 8));
                                            uint64_t t947 = gm_l99;
                                            if ((uintptr_t)t947 >= (uintptr_t)(t946)) gm_trap_index((uintptr_t)t947, t946, gm_srco9vbah234t6e, 238, 165);
                                            uint8_t t948 = GM_LD(uint8_t, (((uint8_t *)t945) + (uintptr_t)t947 * 1));
                                            gm_l157 = t948;
                                        }
                                        uint8_t t949 = gm_l157;
                                        if (t949) {
                                            goto gm_lb141;
                                        }
                                        {
                                            {
                                                {
                                                    void * t950 = gm_l100;
                                                    uint8_t t951 = GM_LD(uint8_t, (((((uint8_t *)t950) + 40) + 64) + 0));
                                                    uint8_t t952 = (uint8_t)(t951 == ((uint8_t)0ULL));
                                                    if (!t952) {
                                                        goto gm_lb147;
                                                    }
                                                    memmove(((uint8_t *)&F.l103), (((((uint8_t *)t950) + 40) + 64) + 8), 64);
                                                }
                                                gm_l104 = ((uint8_t)0);
                                                void * t953 = gm_l100;
                                                gm_b16_8 t954 = GM_LD(gm_b16_8, ((((uint8_t *)t953) + 40) + 40));
                                                gm_l105 = t954;
                                                gm_l106 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t956 = gm_l106;
                                                        uint64_t t957 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                                                        uint8_t t958 = (t956 < t957);
                                                        if (!t958) {
                                                            goto gm_lb148;
                                                        }
                                                        {
                                                            void * t959 = GM_LD(void *, ((uint8_t *)&gm_l105));
                                                            uint64_t t960 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                                                            uint64_t t961 = gm_l106;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l107), (((uint8_t *)t959) + (uintptr_t)t961 * 72), 72);
                                                                    }
                                                                    {
                                                                        gm_b16_8 t962 = GM_LD(gm_b16_8, ((uint8_t *)&F.l107));
                                                                        gm_b16_8 t963;
                                                                        GM_ST(void *, (uint8_t *)&t963, (void *)(gm_spe8t3e79vnal));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t963 + 8, (uintptr_t)(6));
                                                                        gm_b16_8 t964;
                                                                        GM_ST(void *, (uint8_t *)&t964, (void *)(gm_s1ft2nrvnhcbp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t964 + 8, (uintptr_t)(9));
                                                                        gm_t6j6smj7qoctu t965;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t965 + 0), t963);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t965 + 16), t964);
                                                                        uint8_t t966 = 0;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t965) + 0, ((uint8_t *)&t962))) t966 = 1;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t965) + 16, ((uint8_t *)&t962))) t966 = 1;
                                                                        uint8_t t967 = (uint8_t)(t966);
                                                                        if (t967) {
                                                                            gm_l104 = ((uint8_t)1);
                                                                        }
                                                                    }
                                                                    goto gm_lb151;
                                                                }
gm_lb152:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 241, 9);
                                                            }
gm_lb151:;
                                                        }
gm_lb150:;
                                                        uint64_t t968 = gm_l106;
                                                        uint64_t t969 = (uint64_t)((uint64_t)t968 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l106 = t969;
                                                    }
                                                }
gm_lb148:;
                                                uint8_t t970 = gm_l104;
                                                if (t970) {
                                                    goto gm_lb141;
                                                }
                                                {
                                                    void * t971 = gm_l2;
                                                    uint64_t t972 = gm_l99;
                                                    gm_f_state_a5bnsjb((void *)&F.l108, (void *)NULL, cx, NULL, t971, t972);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t973 = GM_LD(uint8_t, (((uint8_t *)&F.l108) + 0));
                                                        uint8_t t974 = (uint8_t)(t973 == ((uint8_t)2ULL));
                                                        if (!t974) {
                                                            goto gm_lb154;
                                                        }
                                                        gm_l163 = ((uint8_t)0);
                                                        goto gm_lb153;
                                                    }
gm_lb154:;
                                                    {
                                                        gm_l163 = ((uint8_t)1);
                                                        goto gm_lb153;
                                                    }
gm_lb155:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 246, 12);
                                                }
gm_lb153:;
                                                uint8_t t975 = gm_l163;
                                                if (t975) {
                                                    goto gm_lb141;
                                                }
                                                gm_b16_8 t976;
                                                GM_ST(void *, (uint8_t *)&t976, (void *)(gm_svklio0qebpog));
                                                GM_ST(uintptr_t, (uint8_t *)&t976 + 8, (uintptr_t)(8));
                                                gm_l109 = t976;
                                                void * t977 = GM_LD(void *, (((uint8_t *)&F.l103) + 40));
                                                {
                                                    {
                                                        uint8_t t978 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t979 = (uint8_t)(t978 == ((uint8_t)35ULL));
                                                        if (!t979) {
                                                            goto gm_lb157;
                                                        }
                                                        gm_b16_8 t980;
                                                        GM_ST(void *, (uint8_t *)&t980, (void *)(gm_sq0dqiq83b924));
                                                        GM_ST(uintptr_t, (uint8_t *)&t980 + 8, (uintptr_t)(8));
                                                        gm_l109 = t980;
                                                        goto gm_lb156;
                                                    }
gm_lb157:;
                                                    {
                                                        uint8_t t981 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t982 = (uint8_t)(t981 == ((uint8_t)37ULL));
                                                        if (!t982) {
                                                            goto gm_lb158;
                                                        }
                                                        gm_b16_8 t983;
                                                        GM_ST(void *, (uint8_t *)&t983, (void *)(gm_sg3kpa3h16no3));
                                                        GM_ST(uintptr_t, (uint8_t *)&t983 + 8, (uintptr_t)(6));
                                                        gm_l109 = t983;
                                                        goto gm_lb156;
                                                    }
gm_lb158:;
                                                    {
                                                        uint8_t t984 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t985 = (uint8_t)(t984 == ((uint8_t)38ULL));
                                                        if (!t985) {
                                                            goto gm_lb159;
                                                        }
                                                        gm_b16_8 t986;
                                                        GM_ST(void *, (uint8_t *)&t986, (void *)(gm_sa0amdcmvej1l));
                                                        GM_ST(uintptr_t, (uint8_t *)&t986 + 8, (uintptr_t)(13));
                                                        gm_l109 = t986;
                                                        goto gm_lb156;
                                                    }
gm_lb159:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t987 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                                uint8_t t988 = (uint8_t)(t987 == ((uint8_t)31ULL));
                                                                if (!t988) {
                                                                    goto gm_lb162;
                                                                }
                                                                goto gm_lb161;
                                                            }
gm_lb162:;
                                                            {
                                                                uint8_t t989 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                                uint8_t t990 = (uint8_t)(t989 == ((uint8_t)32ULL));
                                                                if (!t990) {
                                                                    goto gm_lb163;
                                                                }
                                                                goto gm_lb161;
                                                            }
gm_lb163:;
                                                            goto gm_lb160;
                                                        }
gm_lb161:;
                                                        gm_b16_8 t991;
                                                        GM_ST(void *, (uint8_t *)&t991, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t991 + 8, (uintptr_t)(4));
                                                        gm_l109 = t991;
                                                        goto gm_lb156;
                                                    }
gm_lb160:;
                                                    {
                                                        uint8_t t992 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t993 = (uint8_t)(t992 == ((uint8_t)33ULL));
                                                        if (!t993) {
                                                            goto gm_lb164;
                                                        }
                                                        gm_b16_8 t994;
                                                        GM_ST(void *, (uint8_t *)&t994, (void *)(gm_svqdrhms9i231));
                                                        GM_ST(uintptr_t, (uint8_t *)&t994 + 8, (uintptr_t)(6));
                                                        gm_l109 = t994;
                                                        goto gm_lb156;
                                                    }
gm_lb164:;
                                                    {
                                                        uint8_t t995 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t996 = (uint8_t)(t995 == ((uint8_t)34ULL));
                                                        if (!t996) {
                                                            goto gm_lb165;
                                                        }
                                                        void * t997 = GM_LD(void *, (((((uint8_t *)t977) + 8) + 8) + 16));
                                                        gm_l110 = t997;
                                                        void * t998 = gm_l110;
                                                        {
                                                            {
                                                                uint8_t t999 = GM_LD(uint8_t, ((((uint8_t *)t998) + 8) + 0));
                                                                uint8_t t1000 = (uint8_t)(t999 == ((uint8_t)31ULL));
                                                                if (!t1000) {
                                                                    goto gm_lb167;
                                                                }
                                                                gm_l165 = ((uint8_t)1);
                                                                goto gm_lb166;
                                                            }
gm_lb167:;
                                                            {
                                                                gm_l165 = ((uint8_t)0);
                                                                goto gm_lb166;
                                                            }
gm_lb168:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 254, 41);
                                                        }
gm_lb166:;
                                                        uint8_t t1001 = gm_l165;
                                                        if (t1001) {
                                                            gm_l164 = ((uint8_t)1);
                                                        } else {
                                                            void * t1002 = gm_l110;
                                                            {
                                                                {
                                                                    uint8_t t1003 = GM_LD(uint8_t, ((((uint8_t *)t1002) + 8) + 0));
                                                                    uint8_t t1004 = (uint8_t)(t1003 == ((uint8_t)32ULL));
                                                                    if (!t1004) {
                                                                        goto gm_lb170;
                                                                    }
                                                                    gm_l166 = ((uint8_t)1);
                                                                    goto gm_lb169;
                                                                }
gm_lb170:;
                                                                {
                                                                    gm_l166 = ((uint8_t)0);
                                                                    goto gm_lb169;
                                                                }
gm_lb171:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 254, 69);
                                                            }
gm_lb169:;
                                                            uint8_t t1005 = gm_l166;
                                                            gm_l164 = t1005;
                                                        }
                                                        uint8_t t1006 = gm_l164;
                                                        if (!t1006) {
                                                            goto gm_lb165;
                                                        }
                                                        gm_b16_8 t1007;
                                                        GM_ST(void *, (uint8_t *)&t1007, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t1007 + 8, (uintptr_t)(4));
                                                        gm_l109 = t1007;
                                                        goto gm_lb156;
                                                    }
gm_lb165:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t1008 = GM_LD(uint8_t, (((uint8_t *)&F.l108) + 0));
                                                                uint8_t t1009 = (uint8_t)(t1008 == ((uint8_t)2ULL));
                                                                if (!t1009) {
                                                                    goto gm_lb174;
                                                                }
                                                                memmove(((uint8_t *)&F.l111), (((uint8_t *)&F.l108) + 8), 112);
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t1010 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1011 = (uint8_t)(t1010 == ((uint8_t)0ULL));
                                                                                if (!t1011) {
                                                                                    goto gm_lb178;
                                                                                }
                                                                                goto gm_lb177;
                                                                            }
gm_lb178:;
                                                                            {
                                                                                uint8_t t1012 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1013 = (uint8_t)(t1012 == ((uint8_t)1ULL));
                                                                                if (!t1013) {
                                                                                    goto gm_lb179;
                                                                                }
                                                                                goto gm_lb177;
                                                                            }
gm_lb179:;
                                                                            goto gm_lb176;
                                                                        }
gm_lb177:;
                                                                        gm_b16_8 t1014;
                                                                        GM_ST(void *, (uint8_t *)&t1014, (void *)(gm_skr6p9lfc5ftp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1014 + 8, (uintptr_t)(10));
                                                                        gm_l109 = t1014;
                                                                        goto gm_lb175;
                                                                    }
gm_lb176:;
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t1015 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1016 = (uint8_t)(t1015 == ((uint8_t)5ULL));
                                                                                if (!t1016) {
                                                                                    goto gm_lb182;
                                                                                }
                                                                                goto gm_lb181;
                                                                            }
gm_lb182:;
                                                                            {
                                                                                uint8_t t1017 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1018 = (uint8_t)(t1017 == ((uint8_t)4ULL));
                                                                                if (!t1018) {
                                                                                    goto gm_lb183;
                                                                                }
                                                                                goto gm_lb181;
                                                                            }
gm_lb183:;
                                                                            goto gm_lb180;
                                                                        }
gm_lb181:;
                                                                        gm_b16_8 t1019;
                                                                        GM_ST(void *, (uint8_t *)&t1019, (void *)(gm_svqdrhms9i231));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1019 + 8, (uintptr_t)(6));
                                                                        gm_l109 = t1019;
                                                                        goto gm_lb175;
                                                                    }
gm_lb180:;
                                                                    {
                                                                        uint8_t t1020 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                        uint8_t t1021 = (uint8_t)(t1020 == ((uint8_t)11ULL));
                                                                        if (!t1021) {
                                                                            goto gm_lb184;
                                                                        }
                                                                        gm_b16_8 t1022;
                                                                        GM_ST(void *, (uint8_t *)&t1022, (void *)(gm_sptnm8c6c52dr));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1022 + 8, (uintptr_t)(6));
                                                                        gm_l109 = t1022;
                                                                        goto gm_lb175;
                                                                    }
gm_lb184:;
                                                                    {
                                                                        uint8_t t1023 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                        uint8_t t1024 = (uint8_t)(t1023 == ((uint8_t)10ULL));
                                                                        if (!t1024) {
                                                                            goto gm_lb185;
                                                                        }
                                                                        gm_b16_8 t1025;
                                                                        GM_ST(void *, (uint8_t *)&t1025, (void *)(gm_sg3kpa3h16no3));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1025 + 8, (uintptr_t)(6));
                                                                        gm_l109 = t1025;
                                                                        goto gm_lb175;
                                                                    }
gm_lb185:;
                                                                    {
                                                                        goto gm_lb175;
                                                                    }
gm_lb186:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 257, 21);
                                                                }
gm_lb175:;
                                                                goto gm_lb173;
                                                            }
gm_lb174:;
                                                        }
gm_lb173:;
                                                        goto gm_lb156;
                                                    }
gm_lb172:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 248, 9);
                                                }
gm_lb156:;
                                                {
                                                    void * t1026 = gm_l0;
                                                    void * t1027 = (void *)(((uint8_t *)t1026) + 264);
                                                    void * t1028 = gm_l100;
                                                    gm_b16_8 t1029 = GM_LD(gm_b16_8, ((uint8_t *)t1028));
                                                    void * t1030 = gm_l100;
                                                    gm_tl874t2atnlh3 t1031 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1030) + 16));
                                                    void * t1032 = gm_l100;
                                                    gm_tl874t2atnlh3 t1033 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t1032) + 40) + 4));
                                                    gm_b16_8 t1034 = gm_l109;
                                                    gm_tt384v6n8ojib t1035;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t1035 + 0), t1029);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1035 + 16), t1031);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1035 + 28), t1033);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t1035 + 40), t1034);
                                                    gm_ti4vqlmblhmla t1036;
                                                    GM_ST(uint8_t, (uint8_t *)&t1036 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1036 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t1036 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t1036 + 64, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t1036 + 72, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t1036 + 80, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1036 + 0), ((uint8_t)2ULL));
                                                    GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t1036 + 8), t1035);
                                                    gm_b0_1 t1037 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t1027, &t1036);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                goto gm_lb146;
                                            }
gm_lb147:;
                                            goto gm_lb141;
                                        }
gm_lb146:;
                                    }
                                    {
                                        goto gm_lb142;
                                    }
                                }
gm_lb143:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 232, 5);
                            }
                        }
gm_lb142:;
                    }
gm_lb141:;
                }
                {
                    uint64_t t1038 = gm_l98;
                    uint64_t t1039 = (uint64_t)((uint64_t)t1038 + (uint64_t)((uint64_t)1ULL));
                    gm_l98 = t1039;
                }
            }
        }
        goto gm_ls1040;
gm_ll880:;
        if (gm_unw.frame == &F.h && gm_unw.label == 18) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb139; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb141; }
        }
        goto gm_lad;
gm_ls1040:;
gm_lb139:;
    }
    {
        void * t1041 = gm_l2;
        gm_b16_8 t1042 = GM_LD(gm_b16_8, (((uint8_t *)t1041) + 3304));
        gm_l112 = t1042;
        gm_l113 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1044 = gm_l113;
                uint64_t t1045 = GM_LD(uint64_t, (((uint8_t *)&gm_l112) + 8));
                uint8_t t1046 = (t1044 < t1045);
                if (!t1046) {
                    goto gm_lb187;
                }
                {
                    void * t1047 = GM_LD(void *, ((uint8_t *)&gm_l112));
                    uint64_t t1048 = GM_LD(uint64_t, (((uint8_t *)&gm_l112) + 8));
                    uint64_t t1049 = gm_l113;
                    {
                        {
                            gm_tl874t2atnlh3 t1050 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1047) + (uintptr_t)t1049 * 12));
                            gm_l114 = t1050;
                            void * t1051 = gm_l0;
                            void * t1052 = (void *)(((uint8_t *)t1051) + 264);
                            gm_tl874t2atnlh3 t1053 = gm_l114;
                            gm_ti4vqlmblhmla t1054;
                            memset(&t1054, 0, sizeof t1054);
                            GM_ST(uint8_t, ((uint8_t *)&t1054 + 0), ((uint8_t)13ULL));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1054 + 8), t1053);
                            gm_b0_1 t1055 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t1052, &t1054);
                            if (gm_unw.kind) {
                                goto gm_ll1043;
                            }
                            goto gm_lb190;
                        }
gm_lb191:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 269, 5);
                    }
gm_lb190:;
                }
gm_lb189:;
                uint64_t t1056 = gm_l113;
                uint64_t t1057 = (uint64_t)((uint64_t)t1056 + (uint64_t)((uint64_t)1ULL));
                gm_l113 = t1057;
            }
        }
        goto gm_ls1058;
gm_ll1043:;
        if (gm_unw.frame == &F.h && gm_unw.label == 20) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb187; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb189; }
        }
        goto gm_lad;
gm_ls1058:;
gm_lb187:;
        void * t1059 = gm_l2;
        gm_b16_8 t1060 = GM_LD(gm_b16_8, (((uint8_t *)t1059) + 3344));
        gm_l115 = t1060;
        gm_l116 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1062 = gm_l116;
                uint64_t t1063 = GM_LD(uint64_t, (((uint8_t *)&gm_l115) + 8));
                uint8_t t1064 = (t1062 < t1063);
                if (!t1064) {
                    goto gm_lb192;
                }
                {
                    void * t1065 = GM_LD(void *, ((uint8_t *)&gm_l115));
                    uint64_t t1066 = GM_LD(uint64_t, (((uint8_t *)&gm_l115) + 8));
                    uint64_t t1067 = gm_l116;
                    {
                        {
                            gm_tl874t2atnlh3 t1068 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1065) + (uintptr_t)t1067 * 24));
                            gm_l117 = t1068;
                            gm_tl874t2atnlh3 t1069 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t1065) + (uintptr_t)t1067 * 24) + 12));
                            gm_l118 = t1069;
                            {
                                void * t1070 = gm_l0;
                                void * t1071 = (void *)(((uint8_t *)t1070) + 264);
                                gm_tl874t2atnlh3 t1072 = gm_l117;
                                gm_tl874t2atnlh3 t1073 = gm_l118;
                                gm_t2p74ki8sl4an t1074;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1074 + 0), t1072);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1074 + 12), t1073);
                                gm_ti4vqlmblhmla t1075;
                                memset(&t1075, 0, sizeof t1075);
                                GM_ST(uint8_t, ((uint8_t *)&t1075 + 0), ((uint8_t)14ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t1075 + 8), t1074);
                                gm_b0_1 t1076 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t1071, &t1075);
                                if (gm_unw.kind) {
                                    goto gm_ll1061;
                                }
                            }
                            goto gm_lb195;
                        }
gm_lb196:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 270, 5);
                    }
gm_lb195:;
                }
gm_lb194:;
                uint64_t t1077 = gm_l116;
                uint64_t t1078 = (uint64_t)((uint64_t)t1077 + (uint64_t)((uint64_t)1ULL));
                gm_l116 = t1078;
            }
        }
        goto gm_ls1079;
gm_ll1061:;
        if (gm_unw.frame == &F.h && gm_unw.label == 21) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb192; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb194; }
        }
        goto gm_lad;
gm_ls1079:;
gm_lb192:;
        void * t1080 = gm_l2;
        gm_b16_8 t1081 = GM_LD(gm_b16_8, (((uint8_t *)t1080) + 3384));
        gm_l119 = t1081;
        gm_l120 = ((uint64_t)0ULL);
    }
    {
        {
            for (;;) {
                uint64_t t1083 = gm_l120;
                uint64_t t1084 = GM_LD(uint64_t, (((uint8_t *)&gm_l119) + 8));
                uint8_t t1085 = (t1083 < t1084);
                if (!t1085) {
                    goto gm_lb197;
                }
                {
                    void * t1086 = GM_LD(void *, ((uint8_t *)&gm_l119));
                    uint64_t t1087 = GM_LD(uint64_t, (((uint8_t *)&gm_l119) + 8));
                    uint64_t t1088 = gm_l120;
                    {
                        {
                            gm_tl874t2atnlh3 t1089 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1086) + (uintptr_t)t1088 * 24));
                            gm_l121 = t1089;
                            gm_tl874t2atnlh3 t1090 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t1086) + (uintptr_t)t1088 * 24) + 12));
                            gm_l122 = t1090;
                            {
                                void * t1091 = gm_l0;
                                void * t1092 = (void *)(((uint8_t *)t1091) + 264);
                                gm_tl874t2atnlh3 t1093 = gm_l121;
                                gm_tl874t2atnlh3 t1094 = gm_l122;
                                gm_t2p74ki8sl4an t1095;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1095 + 0), t1093);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1095 + 12), t1094);
                                gm_ti4vqlmblhmla t1096;
                                memset(&t1096, 0, sizeof t1096);
                                GM_ST(uint8_t, ((uint8_t *)&t1096 + 0), ((uint8_t)15ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t1096 + 8), t1095);
                                gm_b0_1 t1097 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t1092, &t1096);
                                if (gm_unw.kind) {
                                    goto gm_ll1082;
                                }
                            }
                            goto gm_lb200;
                        }
gm_lb201:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 271, 5);
                    }
gm_lb200:;
                }
gm_lb199:;
                uint64_t t1098 = gm_l120;
                uint64_t t1099 = (uint64_t)((uint64_t)t1098 + (uint64_t)((uint64_t)1ULL));
                gm_l120 = t1099;
            }
        }
        goto gm_ls1100;
gm_ll1082:;
        if (gm_unw.frame == &F.h && gm_unw.label == 22) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb197; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb199; }
        }
        goto gm_lad;
gm_ls1100:;
gm_lb197:;
        gm_trqfvmjtt4sij t1101;
        gm_f_list_1aqn740((void *)&t1101, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l123 = t1101;
        void * t1102 = gm_l0;
        gm_b16_8 t1103 = GM_LD(gm_b16_8, (((uint8_t *)t1102) + 264));
        gm_l124 = t1103;
        gm_l125 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1105 = gm_l125;
                uint64_t t1106 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                uint8_t t1107 = (t1105 < t1106);
                if (!t1107) {
                    goto gm_lb202;
                }
                {
                    void * t1108 = GM_LD(void *, ((uint8_t *)&gm_l124));
                    uint64_t t1109 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                    uint64_t t1110 = gm_l125;
                    {
                        {
                            memmove(((uint8_t *)&F.l126), (((uint8_t *)t1108) + (uintptr_t)t1110 * 88), 88);
                            {
                                {
                                    uint8_t t1111 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1112 = (uint8_t)(t1111 == ((uint8_t)3ULL));
                                    if (!t1112) {
                                        goto gm_lb208;
                                    }
                                    gm_tl874t2atnlh3 t1113 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l127 = t1113;
                                    gm_closure t1114 = gm_l3;
                                    gm_tl874t2atnlh3 t1115 = gm_l127;
                                    gm_closure t1116 = t1114;
                                    gm_node *ccx1117 = t1116.cx;
                                    void * t1118 = t1116.code;
                                    uint8_t t1119;
                                    if (GM_PTR_TAGGED(t1118)) {
                                        t1119 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1118))(GM_CONV(gm_cseahvg8v7p0vs, t1115));
                                    } else {
                                        t1119 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1118)(t1116.env, ccx1117, NULL, t1115);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1119;
                                    goto gm_lb207;
                                }
gm_lb208:;
                                {
                                    uint8_t t1120 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1121 = (uint8_t)(t1120 == ((uint8_t)4ULL));
                                    if (!t1121) {
                                        goto gm_lb209;
                                    }
                                    gm_tl874t2atnlh3 t1122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l128 = t1122;
                                    gm_closure t1123 = gm_l3;
                                    gm_tl874t2atnlh3 t1124 = gm_l128;
                                    gm_closure t1125 = t1123;
                                    gm_node *ccx1126 = t1125.cx;
                                    void * t1127 = t1125.code;
                                    uint8_t t1128;
                                    if (GM_PTR_TAGGED(t1127)) {
                                        t1128 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1127))(GM_CONV(gm_cseahvg8v7p0vs, t1124));
                                    } else {
                                        t1128 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1127)(t1125.env, ccx1126, NULL, t1124);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1128;
                                    goto gm_lb207;
                                }
gm_lb209:;
                                {
                                    uint8_t t1129 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1130 = (uint8_t)(t1129 == ((uint8_t)5ULL));
                                    if (!t1130) {
                                        goto gm_lb210;
                                    }
                                    gm_tl874t2atnlh3 t1131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l129 = t1131;
                                    gm_closure t1132 = gm_l3;
                                    gm_tl874t2atnlh3 t1133 = gm_l129;
                                    gm_closure t1134 = t1132;
                                    gm_node *ccx1135 = t1134.cx;
                                    void * t1136 = t1134.code;
                                    uint8_t t1137;
                                    if (GM_PTR_TAGGED(t1136)) {
                                        t1137 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1136))(GM_CONV(gm_cseahvg8v7p0vs, t1133));
                                    } else {
                                        t1137 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1136)(t1134.env, ccx1135, NULL, t1133);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1137;
                                    goto gm_lb207;
                                }
gm_lb210:;
                                {
                                    uint8_t t1138 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1139 = (uint8_t)(t1138 == ((uint8_t)13ULL));
                                    if (!t1139) {
                                        goto gm_lb211;
                                    }
                                    gm_tl874t2atnlh3 t1140 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l130 = t1140;
                                    gm_closure t1141 = gm_l3;
                                    gm_tl874t2atnlh3 t1142 = gm_l130;
                                    gm_closure t1143 = t1141;
                                    gm_node *ccx1144 = t1143.cx;
                                    void * t1145 = t1143.code;
                                    uint8_t t1146;
                                    if (GM_PTR_TAGGED(t1145)) {
                                        t1146 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1145))(GM_CONV(gm_cseahvg8v7p0vs, t1142));
                                    } else {
                                        t1146 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1145)(t1143.env, ccx1144, NULL, t1142);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1146;
                                    goto gm_lb207;
                                }
gm_lb211:;
                                {
                                    uint8_t t1147 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1148 = (uint8_t)(t1147 == ((uint8_t)14ULL));
                                    if (!t1148) {
                                        goto gm_lb212;
                                    }
                                    gm_tl874t2atnlh3 t1149 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l131 = t1149;
                                    gm_closure t1150 = gm_l3;
                                    gm_tl874t2atnlh3 t1151 = gm_l131;
                                    gm_closure t1152 = t1150;
                                    gm_node *ccx1153 = t1152.cx;
                                    void * t1154 = t1152.code;
                                    uint8_t t1155;
                                    if (GM_PTR_TAGGED(t1154)) {
                                        t1155 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1154))(GM_CONV(gm_cseahvg8v7p0vs, t1151));
                                    } else {
                                        t1155 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1154)(t1152.env, ccx1153, NULL, t1151);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1155;
                                    goto gm_lb207;
                                }
gm_lb212:;
                                {
                                    uint8_t t1156 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1157 = (uint8_t)(t1156 == ((uint8_t)15ULL));
                                    if (!t1157) {
                                        goto gm_lb213;
                                    }
                                    gm_tl874t2atnlh3 t1158 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l132 = t1158;
                                    gm_closure t1159 = gm_l3;
                                    gm_tl874t2atnlh3 t1160 = gm_l132;
                                    gm_closure t1161 = t1159;
                                    gm_node *ccx1162 = t1161.cx;
                                    void * t1163 = t1161.code;
                                    uint8_t t1164;
                                    if (GM_PTR_TAGGED(t1163)) {
                                        t1164 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1163))(GM_CONV(gm_cseahvg8v7p0vs, t1160));
                                    } else {
                                        t1164 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1163)(t1161.env, ccx1162, NULL, t1160);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1164;
                                    goto gm_lb207;
                                }
gm_lb213:;
                                {
                                    gm_l133 = ((uint8_t)1);
                                    goto gm_lb207;
                                }
gm_lb214:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 274, 17);
                            }
gm_lb207:;
                            uint8_t t1165 = gm_l133;
                            if (t1165) {
                                void * t1166 = (void *)((uint8_t *)&F.l123);
                                gm_b0_1 t1167 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t1166, &(*(gm_ti4vqlmblhmla *)((uint8_t *)&F.l126)));
                                if (gm_unw.kind) {
                                    goto gm_ll1104;
                                }
                            }
                            goto gm_lb205;
                        }
gm_lb206:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 273, 5);
                    }
gm_lb205:;
                }
gm_lb204:;
                uint64_t t1168 = gm_l125;
                uint64_t t1169 = (uint64_t)((uint64_t)t1168 + (uint64_t)((uint64_t)1ULL));
                gm_l125 = t1169;
            }
        }
        goto gm_ls1170;
gm_ll1104:;
        if (gm_unw.frame == &F.h && gm_unw.label == 23) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb202; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb204; }
        }
        goto gm_lad;
gm_ls1170:;
gm_lb202:;
    }
    {
        void * t1171 = gm_l0;
        memmove((((uint8_t *)t1171) + 264), ((uint8_t *)&F.l123), 40);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_run_checks_c17ks6r F;
    void * gm_l0; /* c */
    void * gm_l2; /* s */
    gm_closure gm_l3; /* file_ok */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint32_t gm_l11; /* f */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    uint32_t gm_l20; /* f */
    void * gm_l21; /* body */
    uint32_t gm_l23; /* outer */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint32_t gm_l26; /* g */
    gm_tf5srh4mp4b3i gm_l27; /* me */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l30; /* callee */
    uint32_t gm_l31; /* g */
    uint64_t gm_l32; /* d */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* k */
    void * gm_l36; /* init */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint32_t gm_l40; /* callee */
    uint64_t gm_l41; /* d */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* f */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint32_t gm_l47; /* body */
    uint32_t gm_l48; /* g */
    gm_b16_8 gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    gm_tl874t2atnlh3 gm_l52; /* span */
    gm_t6j6smj7qoctu gm_l53; /* may */
    gm_b16_8 gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* i */
    void * gm_l60; /* d */
    uint32_t gm_l62; /* f */
    void * gm_l63; /* sum */
    void * gm_l64; /* sig */
    gm_b16_8 gm_l66; /* <tmp> */
    uint64_t gm_l67; /* <tmp> */
    gm_tf1bjg81u0glv gm_l68; /* x */
    gm_b16_8 gm_l69; /* name */
    uint8_t gm_l70; /* declared */
    gm_b16_8 gm_l71; /* <tmp> */
    uint64_t gm_l72; /* <tmp> */
    uint64_t gm_l73; /* j */
    uint64_t gm_l75; /* t */
    uint64_t gm_l76; /* <tmp> */
    uint64_t gm_l77; /* <tmp> */
    uint64_t gm_l78; /* i */
    uint32_t gm_l79; /* f */
    gm_b16_8 gm_l81; /* <tmp> */
    uint64_t gm_l82; /* <tmp> */
    void * gm_l84; /* def */
    uint8_t gm_l85; /* own_params */
    gm_b16_8 gm_l86; /* <tmp> */
    uint64_t gm_l87; /* <tmp> */
    uint64_t gm_l88; /* j */
    uint32_t gm_l90; /* lid */
    uint8_t gm_l91; /* param */
    uint64_t gm_l92; /* writes */
    uint8_t gm_l93; /* mutated */
    void * gm_l94; /* u */
    uint64_t gm_l95; /* uses */
    uint32_t gm_l96; /* n */
    uint64_t gm_l97; /* <tmp> */
    uint64_t gm_l98; /* <tmp> */
    uint64_t gm_l99; /* i */
    void * gm_l100; /* d */
    gm_b16_8 gm_l101; /* name */
    gm_b16_8 gm_l102; /* what */
    uint8_t gm_l104; /* skip */
    gm_b16_8 gm_l105; /* <tmp> */
    uint64_t gm_l106; /* <tmp> */
    gm_b16_8 gm_l109; /* what */
    void * gm_l110; /* inner */
    gm_b16_8 gm_l112; /* <tmp> */
    uint64_t gm_l113; /* <tmp> */
    gm_tl874t2atnlh3 gm_l114; /* span */
    gm_b16_8 gm_l115; /* <tmp> */
    uint64_t gm_l116; /* <tmp> */
    gm_tl874t2atnlh3 gm_l117; /* span */
    gm_tl874t2atnlh3 gm_l118; /* arg */
    gm_b16_8 gm_l119; /* <tmp> */
    uint64_t gm_l120; /* <tmp> */
    gm_tl874t2atnlh3 gm_l121; /* span */
    gm_tl874t2atnlh3 gm_l122; /* qual */
    gm_b16_8 gm_l124; /* <tmp> */
    uint64_t gm_l125; /* <tmp> */
    gm_tl874t2atnlh3 gm_l127; /* span */
    gm_tl874t2atnlh3 gm_l128; /* span */
    gm_tl874t2atnlh3 gm_l129; /* span */
    gm_tl874t2atnlh3 gm_l130; /* span */
    gm_tl874t2atnlh3 gm_l131; /* span */
    gm_tl874t2atnlh3 gm_l132; /* span */
    uint8_t gm_l133; /* keep */
    GM_STACK_CHECK(&F, 9792u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_tpvb4j5d0u97f gm_l134;
    uint8_t gm_l135;
    uint8_t gm_l136;
    gm_t9805qtonbsag gm_l137;
    uint8_t gm_l138;
    gm_tpvb4j5d0u97f gm_l139;
    uint8_t gm_l140;
    uint8_t gm_l141;
    gm_tgsvmddj3e85e gm_l142;
    uint8_t gm_l143;
    uint8_t gm_l144;
    uint8_t gm_l145;
    uint8_t gm_l146;
    uint8_t gm_l147;
    uint8_t gm_l148;
    uint8_t gm_l149;
    gm_tv6kfc58ckdtk gm_l150;
    uint8_t gm_l151;
    uint8_t gm_l152;
    uint8_t gm_l153;
    void * gm_l154;
    gm_t9805qtonbsag gm_l155;
    gm_th2lqbo77pvsc gm_l156;
    uint8_t gm_l157;
    uint8_t gm_l158;
    uint8_t gm_l159;
    uint8_t gm_l160;
    uint8_t gm_l161;
    uint8_t gm_l162;
    uint8_t gm_l163;
    uint8_t gm_l164;
    uint8_t gm_l165;
    uint8_t gm_l166;
    {
        void * t216 = gm_l0;
        void * t217 = GM_LD(void *, ((uint8_t *)t216));
        gm_l2 = t217;
        gm_closure t218 = ((gm_closure){(void *)gm_f_file_ok_10cjeqm, (void *)&F.h, cx});
        gm_l3 = t218;
        gm_trqfvmjtt4sij t219;
        gm_f_list_fsi5en1_sso7d0d((void *)&t219, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t219;
        gm_l6 = ((uint64_t)0ULL);
        void * t220 = gm_l2;
        uint64_t t221 = GM_LD(uint64_t, ((((uint8_t *)t220) + 456) + 8));
        gm_l5 = t221;
        {
            for (;;) {
                uint64_t t223 = gm_l6;
                uint64_t t224 = gm_l5;
                uint8_t t225 = (t223 < t224);
                if (!t225) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t226 = (void *)((uint8_t *)&F.l4);
                            gm_tf5srh4mp4b3i t227;
                            memset(&t227, 0, sizeof t227);
                            gm_b0_1 t228 = gm_f_push_s4q134v_sso7d0d((void *)NULL, cx, NULL, t226, t227);
                            if (gm_unw.kind) {
                                goto gm_ll222;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 121, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t229 = gm_l6;
                uint64_t t230 = (uint64_t)((uint64_t)t229 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t230;
            }
        }
        goto gm_ls231;
gm_ll222:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls231:;
gm_lb1:;
        gm_l8 = ((uint64_t)0ULL);
        void * t232 = gm_l2;
        void * t233 = GM_LD(void *, ((uint8_t *)t232));
        uint64_t t234 = GM_LD(uint64_t, ((((uint8_t *)t233) + 240) + 8));
        gm_l7 = t234;
        {
            for (;;) {
                uint64_t t236 = gm_l8;
                uint64_t t237 = gm_l7;
                uint8_t t238 = (t236 < t237);
                if (!t238) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t239 = gm_l8;
                            gm_l9 = t239;
                            {
                                {
                                    {
                                        void * t240 = gm_l2;
                                        uint64_t t241 = gm_l9;
                                        gm_f_state_a5bnsjb_sso7d0d((void *)&gm_l134, (void *)NULL, cx, NULL, t240, t241);
                                        if (gm_unw.kind) {
                                            goto gm_ll235;
                                        }
                                    }
                                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&gm_l134) + 0));
                                    uint8_t t243 = (uint8_t)(t242 == ((uint8_t)2ULL));
                                    if (!t243) {
                                        goto gm_lb12;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l134) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                            uint8_t t245 = (uint8_t)(t244 == ((uint8_t)6ULL));
                                            if (!t245) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t246 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 8));
                                            gm_l11 = t246;
                                            void * t247 = GM_LD(void *, ((uint8_t *)&F.l4));
                                            uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                            uint32_t t249 = gm_l11;
                                            if ((uintptr_t)t249 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t249, t248, gm_srco9vbah234t6e, 125, 20);
                                            {
                                                {
                                                    uint8_t t250 = (uint8_t)(((((uint8_t *)t247) + (uintptr_t)t249 * 16))[8] != 0);
                                                    if (t250) {
                                                        goto gm_lb16;
                                                    }
                                                    gm_l135 = ((uint8_t)1);
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                                {
                                                    gm_l135 = ((uint8_t)0);
                                                    goto gm_lb15;
                                                }
gm_lb17:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 125, 20);
                                            }
gm_lb15:;
                                            uint8_t t251 = gm_l135;
                                            if (t251) {
                                                void * t252 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                uint32_t t254 = gm_l11;
                                                if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srco9vbah234t6e, 125, 41);
                                                uint64_t t255 = gm_l9;
                                                gm_tf5srh4mp4b3i t256;
                                                GM_ST(uint8_t, (uint8_t *)&t256 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t256 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t256 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t256), t255);
                                                ((uint8_t *)&t256)[8] = 1;
                                                GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t252) + (uintptr_t)t254 * 16), t256);
                                            }
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 122, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t257 = gm_l8;
                uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t258;
            }
        }
        goto gm_ls259;
gm_ll235:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls259:;
gm_lb6:;
    }
    {
        gm_trqfvmjtt4sij t260;
        gm_f_list_go2qg0b_sso7d0d((void *)&t260, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t260;
        void * t261 = gm_l2;
        gm_b16_8 t262 = GM_LD(gm_b16_8, (((uint8_t *)t261) + 1080));
        gm_l13 = t262;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t264 = gm_l14;
                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t266 = (t264 < t265);
                if (!t266) {
                    goto gm_lb18;
                }
                {
                    void * t267 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t268 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t269 = gm_l14;
                    {
                        {
                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t267) + (uintptr_t)t269 * 48), 48);
                            void * t270 = (void *)((uint8_t *)&F.l12);
                            uint32_t t271 = GM_LD(uint32_t, (((uint8_t *)&F.l15) + 44));
                            gm_b0_1 t272 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t270, t271);
                            if (gm_unw.kind) {
                                goto gm_ll263;
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 130, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t273 = gm_l14;
                uint64_t t274 = (uint64_t)((uint64_t)t273 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t274;
            }
        }
        goto gm_ls275;
gm_ll263:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls275:;
gm_lb18:;
        gm_trqfvmjtt4sij t276;
        gm_f_list_k5efes8_sso7d0d((void *)&t276, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t276;
        gm_l18 = ((uint64_t)0ULL);
        void * t277 = gm_l2;
        uint64_t t278 = GM_LD(uint64_t, ((((uint8_t *)t277) + 496) + 8));
        gm_l17 = t278;
        {
            for (;;) {
                uint64_t t280 = gm_l18;
                uint64_t t281 = gm_l17;
                uint8_t t282 = (t280 < t281);
                if (!t282) {
                    goto gm_lb23;
                }
                {
                    {
                        {
                            uint64_t t283 = gm_l18;
                            gm_l19 = t283;
                            uint64_t t284 = gm_l19;
                            if (!((uint64_t)(t284) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 135, 14);
                            uint32_t t285 = (uint32_t)t284;
                            gm_l20 = t285;
                            void * t286 = gm_l2;
                            void * t287 = GM_LD(void *, (((uint8_t *)t286) + 456));
                            uint64_t t288 = GM_LD(uint64_t, ((((uint8_t *)t286) + 456) + 8));
                            uint64_t t289 = gm_l19;
                            if ((uintptr_t)t289 >= (uintptr_t)(t288)) gm_trap_index((uintptr_t)t289, t288, gm_srco9vbah234t6e, 136, 12);
                            {
                                {
                                    uint8_t t290 = (uint8_t)((((((uint8_t *)t287) + (uintptr_t)t289 * 200) + 96))[24] != 0);
                                    if (t290) {
                                        goto gm_lb29;
                                    }
                                    gm_l136 = ((uint8_t)0);
                                    goto gm_lb28;
                                }
gm_lb29:;
                                {
                                    gm_l136 = ((uint8_t)1);
                                    goto gm_lb28;
                                }
gm_lb30:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 136, 12);
                            }
gm_lb28:;
                            uint8_t t291 = gm_l136;
                            if (t291) {
                                goto gm_lb25;
                            }
                            void * t292 = gm_l2;
                            void * t293 = GM_LD(void *, (((uint8_t *)t292) + 496));
                            uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)t292) + 496) + 8));
                            uint64_t t295 = gm_l19;
                            if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srco9vbah234t6e, 137, 17);
                            uint8_t t296 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t293) + (uintptr_t)t295 * 64) + 40)) != 0);
                            if (t296) {
                                void * t297 = GM_LD(void *, ((((uint8_t *)t293) + (uintptr_t)t295 * 64) + 40));
                                gm_l21 = t297;
                            } else {
                                goto gm_lb25;
                            }
                            gm_trqfvmjtt4sij t298;
                            gm_f_list_go2qg0b_sso7d0d((void *)&t298, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll279;
                            }
                            F.l22 = t298;
                            void * t299 = gm_l0;
                            uint32_t t300 = gm_l20;
                            void * t301 = gm_l21;
                            void * t302 = (void *)((uint8_t *)&F.l22);
                            gm_b0_1 t303 = gm_f_visit_unu9ms6_sso7d0d((void *)NULL, cx, NULL, t299, t300, t301, t302);
                            if (gm_unw.kind) {
                                goto gm_ll279;
                            }
                            void * t304 = gm_l2;
                            void * t305 = (void *)(((uint8_t *)t304) + 3632);
                            uint32_t t306 = gm_l20;
                            gm_t9805qtonbsag t307 = gm_f_get_q3uemcr(t305, t306);
                            gm_l137 = t307;
                            uint8_t t308 = (uint8_t)((((uint8_t *)&gm_l137))[4] != 0);
                            if (t308) {
                                uint32_t t309 = GM_LD(uint32_t, ((uint8_t *)&gm_l137));
                                gm_l23 = t309;
                            } else {
                                uint32_t t310 = gm_l20;
                                gm_l23 = t310;
                            }
                            void * t311 = gm_l0;
                            void * t312 = GM_LD(void *, (((uint8_t *)t311) + 160));
                            uint64_t t313 = GM_LD(uint64_t, ((((uint8_t *)t311) + 160) + 8));
                            uint32_t t314 = gm_l20;
                            if ((uintptr_t)t314 >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)t314, t313, gm_srco9vbah234t6e, 142, 12);
                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)t312) + (uintptr_t)t314 * 1));
                            if (t315) {
                                void * t316 = gm_l0;
                                void * t317 = GM_LD(void *, (((uint8_t *)t316) + 160));
                                uint64_t t318 = GM_LD(uint64_t, ((((uint8_t *)t316) + 160) + 8));
                                uint32_t t319 = gm_l23;
                                if ((uintptr_t)t319 >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)t319, t318, gm_srco9vbah234t6e, 142, 26);
                                GM_ST(uint8_t, (((uint8_t *)t317) + (uintptr_t)t319 * 1), ((uint8_t)1));
                            }
                            uint32_t t320 = gm_l23;
                            gm_b16_8 t321 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                            uint8_t t322 = 0;
                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t321) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t321))) + i * 4, ((uint8_t *)&t320))) { t322 = 1; break; }
                            uint8_t t323 = (uint8_t)(t322);
                            if (t323) {
                                gm_b16_8 t324 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                                gm_l24 = t324;
                                gm_l25 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t326 = gm_l25;
                                        uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                        uint8_t t328 = (t326 < t327);
                                        if (!t328) {
                                            goto gm_lb31;
                                        }
                                        {
                                            void * t329 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                            uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                            uint64_t t331 = gm_l25;
                                            {
                                                {
                                                    uint32_t t332 = GM_LD(uint32_t, (((uint8_t *)t329) + (uintptr_t)t331 * 4));
                                                    gm_l26 = t332;
                                                    void * t333 = (void *)((uint8_t *)&F.l16);
                                                    uint32_t t334 = gm_l23;
                                                    void * t335 = gm_l2;
                                                    uint32_t t336 = gm_l26;
                                                    uint32_t t337 = gm_f_generic_of_1861hm9(t335, t336);
                                                    gm_tcc1rq4n1avb2 t338;
                                                    GM_ST(uint32_t, ((uint8_t *)&t338 + 0), t334);
                                                    GM_ST(uint32_t, ((uint8_t *)&t338 + 4), t337);
                                                    gm_b0_1 t339 = gm_f_push_sgikgd8_sso7d0d((void *)NULL, cx, NULL, t333, t338);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll325;
                                                    }
                                                    goto gm_lb34;
                                                }
gm_lb35:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 144, 13);
                                            }
gm_lb34:;
                                        }
gm_lb33:;
                                        uint64_t t340 = gm_l25;
                                        uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                                        gm_l25 = t341;
                                    }
                                }
                                goto gm_ls342;
gm_ll325:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb31; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb33; }
                                }
                                goto gm_ll279;
gm_ls342:;
gm_lb31:;
                            }
                            void * t343 = GM_LD(void *, ((uint8_t *)&F.l4));
                            uint64_t t344 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint32_t t345 = gm_l23;
                            if ((uintptr_t)t345 >= (uintptr_t)(t344)) gm_trap_index((uintptr_t)t345, t344, gm_srco9vbah234t6e, 146, 15);
                            gm_tf5srh4mp4b3i t346 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)t343) + (uintptr_t)t345 * 16));
                            gm_l27 = t346;
                            gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                            gm_l28 = t347;
                            gm_l29 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t349 = gm_l29;
                                    uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    uint8_t t351 = (t349 < t350);
                                    if (!t351) {
                                        goto gm_lb36;
                                    }
                                    {
                                        void * t352 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        uint64_t t354 = gm_l29;
                                        {
                                            {
                                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t352) + (uintptr_t)t354 * 4));
                                                gm_l30 = t355;
                                                void * t356 = gm_l2;
                                                uint32_t t357 = gm_l30;
                                                uint32_t t358 = gm_f_generic_of_1861hm9(t356, t357);
                                                gm_l31 = t358;
                                                {
                                                    {
                                                        void * t359 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t360 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        uint32_t t361 = gm_l31;
                                                        if ((uintptr_t)t361 >= (uintptr_t)(t360)) gm_trap_index((uintptr_t)t361, t360, gm_srco9vbah234t6e, 149, 21);
                                                        uint8_t t362 = (uint8_t)(((((uint8_t *)t359) + (uintptr_t)t361 * 16))[8] != 0);
                                                        if (!t362) {
                                                            goto gm_lb42;
                                                        }
                                                        uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)t359) + (uintptr_t)t361 * 16));
                                                        gm_l32 = t363;
                                                        gm_tf5srh4mp4b3i t364 = gm_l27;
                                                        uint64_t t365 = gm_l32;
                                                        gm_tf5srh4mp4b3i t366;
                                                        GM_ST(uint8_t, (uint8_t *)&t366 + 9, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t366 + 10, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t366 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t366), t365);
                                                        ((uint8_t *)&t366)[8] = 1;
                                                        uint8_t t367 = (!gm_eq7mri15hk78(((uint8_t *)&t364), ((uint8_t *)&t366)));
                                                        if (t367) {
                                                            void * t368 = gm_l0;
                                                            void * t369 = GM_LD(void *, (((uint8_t *)t368) + 80));
                                                            uint64_t t370 = GM_LD(uint64_t, ((((uint8_t *)t368) + 80) + 8));
                                                            uint64_t t371 = gm_l32;
                                                            if ((uintptr_t)t371 >= (uintptr_t)(t370)) gm_trap_index((uintptr_t)t371, t370, gm_srco9vbah234t6e, 150, 34);
                                                            GM_ST(uint8_t, (((uint8_t *)t369) + (uintptr_t)t371 * 1), ((uint8_t)1));
                                                        }
                                                        goto gm_lb41;
                                                    }
gm_lb42:;
                                                }
gm_lb41:;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 147, 9);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t372 = gm_l29;
                                    uint64_t t373 = (uint64_t)((uint64_t)t372 + (uint64_t)((uint64_t)1ULL));
                                    gm_l29 = t373;
                                }
                            }
gm_lb36:;
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 134, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t374 = gm_l18;
                uint64_t t375 = (uint64_t)((uint64_t)t374 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t375;
            }
        }
        goto gm_ls376;
gm_ll279:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls376:;
gm_lb23:;
    }
    {
        gm_l34 = ((uint64_t)0ULL);
        void * t377 = gm_l2;
        uint64_t t378 = GM_LD(uint64_t, ((((uint8_t *)t377) + 2280) + 8));
        gm_l33 = t378;
        {
            for (;;) {
                uint64_t t380 = gm_l34;
                uint64_t t381 = gm_l33;
                uint8_t t382 = (t380 < t381);
                if (!t382) {
                    goto gm_lb43;
                }
                {
                    {
                        {
                            uint64_t t383 = gm_l34;
                            gm_l35 = t383;
                            void * t384 = gm_l2;
                            void * t385 = GM_LD(void *, (((uint8_t *)t384) + 2280));
                            uint64_t t386 = GM_LD(uint64_t, ((((uint8_t *)t384) + 2280) + 8));
                            uint64_t t387 = gm_l35;
                            if ((uintptr_t)t387 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t387, t386, gm_srco9vbah234t6e, 155, 17);
                            uint8_t t388 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t385) + (uintptr_t)t387 * 88) + 64)) != 0);
                            if (t388) {
                                void * t389 = GM_LD(void *, ((((uint8_t *)t385) + (uintptr_t)t387 * 88) + 64));
                                gm_l36 = t389;
                            } else {
                                goto gm_lb45;
                            }
                            gm_trqfvmjtt4sij t390;
                            gm_f_list_go2qg0b_sso7d0d((void *)&t390, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll379;
                            }
                            F.l37 = t390;
                            void * t391 = gm_l0;
                            void * t392 = gm_l36;
                            void * t393 = (void *)((uint8_t *)&F.l37);
                            gm_b0_1 t394 = gm_f_visit_unu9ms6_sso7d0d((void *)NULL, cx, NULL, t391, ((uint32_t)4294967295ULL), t392, t393);
                            if (gm_unw.kind) {
                                goto gm_ll379;
                            }
                            gm_b16_8 t395 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                            gm_l38 = t395;
                            gm_l39 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t397 = gm_l39;
                                    uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                    uint8_t t399 = (t397 < t398);
                                    if (!t399) {
                                        goto gm_lb48;
                                    }
                                    {
                                        void * t400 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                        uint64_t t401 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                        uint64_t t402 = gm_l39;
                                        {
                                            {
                                                uint32_t t403 = GM_LD(uint32_t, (((uint8_t *)t400) + (uintptr_t)t402 * 4));
                                                gm_l40 = t403;
                                                {
                                                    {
                                                        void * t404 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t405 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        void * t406 = gm_l2;
                                                        uint32_t t407 = gm_l40;
                                                        uint32_t t408 = gm_f_generic_of_1861hm9(t406, t407);
                                                        if ((uintptr_t)t408 >= (uintptr_t)(t405)) gm_trap_index((uintptr_t)t408, t405, gm_srco9vbah234t6e, 159, 21);
                                                        uint8_t t409 = (uint8_t)(((((uint8_t *)t404) + (uintptr_t)t408 * 16))[8] != 0);
                                                        if (!t409) {
                                                            goto gm_lb54;
                                                        }
                                                        uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)t404) + (uintptr_t)t408 * 16));
                                                        gm_l41 = t410;
                                                        void * t411 = gm_l0;
                                                        void * t412 = GM_LD(void *, (((uint8_t *)t411) + 80));
                                                        uint64_t t413 = GM_LD(uint64_t, ((((uint8_t *)t411) + 80) + 8));
                                                        uint64_t t414 = gm_l41;
                                                        if ((uintptr_t)t414 >= (uintptr_t)(t413)) gm_trap_index((uintptr_t)t414, t413, gm_srco9vbah234t6e, 159, 59);
                                                        GM_ST(uint8_t, (((uint8_t *)t412) + (uintptr_t)t414 * 1), ((uint8_t)1));
                                                        goto gm_lb53;
                                                    }
gm_lb54:;
                                                }
gm_lb53:;
                                                goto gm_lb51;
                                            }
gm_lb52:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 158, 9);
                                        }
gm_lb51:;
                                    }
gm_lb50:;
                                    uint64_t t415 = gm_l39;
                                    uint64_t t416 = (uint64_t)((uint64_t)t415 + (uint64_t)((uint64_t)1ULL));
                                    gm_l39 = t416;
                                }
                            }
gm_lb48:;
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 154, 5);
                    }
gm_lb46:;
                }
gm_lb45:;
                uint64_t t417 = gm_l34;
                uint64_t t418 = (uint64_t)((uint64_t)t417 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t418;
            }
        }
        goto gm_ls419;
gm_ll379:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb43; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb45; }
        }
        goto gm_lad;
gm_ls419:;
gm_lb43:;
    }
    {
        void * t420 = gm_l2;
        gm_b16_8 t421 = GM_LD(gm_b16_8, (((uint8_t *)t420) + 1032));
        gm_l42 = t421;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t423 = gm_l43;
                uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t425 = (t423 < t424);
                if (!t425) {
                    goto gm_lb55;
                }
                {
                    void * t426 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t428 = gm_l43;
                    {
                        {
                            uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)t426) + (uintptr_t)t428 * 4));
                            gm_l44 = t429;
                            void * t430 = gm_l0;
                            void * t431 = GM_LD(void *, (((uint8_t *)t430) + 120));
                            uint64_t t432 = GM_LD(uint64_t, ((((uint8_t *)t430) + 120) + 8));
                            uint32_t t433 = gm_l44;
                            if ((uintptr_t)t433 >= (uintptr_t)(t432)) gm_trap_index((uintptr_t)t433, t432, gm_srco9vbah234t6e, 162, 29);
                            GM_ST(uint8_t, (((uint8_t *)t431) + (uintptr_t)t433 * 1), ((uint8_t)1));
                            goto gm_lb58;
                        }
gm_lb59:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 162, 5);
                    }
gm_lb58:;
                }
gm_lb57:;
                uint64_t t434 = gm_l43;
                uint64_t t435 = (uint64_t)((uint64_t)t434 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t435;
            }
        }
gm_lb55:;
        gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        gm_l45 = t436;
        gm_l46 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t438 = gm_l46;
                uint64_t t439 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                uint8_t t440 = (t438 < t439);
                if (!t440) {
                    goto gm_lb60;
                }
                {
                    void * t441 = GM_LD(void *, ((uint8_t *)&gm_l45));
                    uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                    uint64_t t443 = gm_l46;
                    {
                        {
                            uint32_t t444 = GM_LD(uint32_t, (((uint8_t *)t441) + (uintptr_t)t443 * 8));
                            gm_l47 = t444;
                            uint32_t t445 = GM_LD(uint32_t, ((((uint8_t *)t441) + (uintptr_t)t443 * 8) + 4));
                            gm_l48 = t445;
                            {
                                {
                                    void * t446 = gm_l2;
                                    void * t447 = GM_LD(void *, (((uint8_t *)t446) + 456));
                                    uint64_t t448 = GM_LD(uint64_t, ((((uint8_t *)t446) + 456) + 8));
                                    uint32_t t449 = gm_l48;
                                    if ((uintptr_t)t449 >= (uintptr_t)(t448)) gm_trap_index((uintptr_t)t449, t448, gm_srco9vbah234t6e, 165, 12);
                                    uint64_t t450 = GM_LD(uint64_t, ((((uint8_t *)t447) + (uintptr_t)t449 * 200) + 32));
                                    void * t451 = gm_l2;
                                    void * t452 = GM_LD(void *, (((uint8_t *)t451) + 456));
                                    uint64_t t453 = GM_LD(uint64_t, ((((uint8_t *)t451) + 456) + 8));
                                    uint32_t t454 = gm_l47;
                                    if ((uintptr_t)t454 >= (uintptr_t)(t453)) gm_trap_index((uintptr_t)t454, t453, gm_srco9vbah234t6e, 165, 31);
                                    uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t452) + (uintptr_t)t454 * 200) + 32));
                                    uint8_t t456 = ((t450 == t455));
                                    if (!t456) {
                                        goto gm_lb66;
                                    }
                                    void * t457 = gm_l0;
                                    void * t458 = GM_LD(void *, (((uint8_t *)t457) + 160));
                                    uint64_t t459 = GM_LD(uint64_t, ((((uint8_t *)t457) + 160) + 8));
                                    uint32_t t460 = gm_l48;
                                    if ((uintptr_t)t460 >= (uintptr_t)(t459)) gm_trap_index((uintptr_t)t460, t459, gm_srco9vbah234t6e, 165, 54);
                                    uint8_t t461 = GM_LD(uint8_t, (((uint8_t *)t458) + (uintptr_t)t460 * 1));
                                    if (!t461) {
                                        goto gm_lb66;
                                    }
                                    void * t462 = gm_l0;
                                    void * t463 = GM_LD(void *, (((uint8_t *)t462) + 160));
                                    uint64_t t464 = GM_LD(uint64_t, ((((uint8_t *)t462) + 160) + 8));
                                    uint32_t t465 = gm_l47;
                                    if ((uintptr_t)t465 >= (uintptr_t)(t464)) gm_trap_index((uintptr_t)t465, t464, gm_srco9vbah234t6e, 165, 68);
                                    GM_ST(uint8_t, (((uint8_t *)t463) + (uintptr_t)t465 * 1), ((uint8_t)1));
                                    goto gm_lb65;
                                }
gm_lb66:;
                            }
gm_lb65:;
                            goto gm_lb63;
                        }
gm_lb64:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 164, 5);
                    }
gm_lb63:;
                }
gm_lb62:;
                uint64_t t466 = gm_l46;
                uint64_t t467 = (uint64_t)((uint64_t)t466 + (uint64_t)((uint64_t)1ULL));
                gm_l46 = t467;
            }
        }
gm_lb60:;
    }
    {
        void * t468 = gm_l2;
        gm_b16_8 t469 = GM_LD(gm_b16_8, (((uint8_t *)t468) + 1080));
        gm_l49 = t469;
        gm_l50 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t471 = gm_l50;
                uint64_t t472 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t473 = (t471 < t472);
                if (!t473) {
                    goto gm_lb67;
                }
                {
                    void * t474 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t475 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    uint64_t t476 = gm_l50;
                    {
                        {
                            memmove(((uint8_t *)&F.l51), (((uint8_t *)t474) + (uintptr_t)t476 * 48), 48);
                            void * t477 = gm_l2;
                            void * t478 = GM_LD(void *, (((uint8_t *)t477) + 456));
                            uint64_t t479 = GM_LD(uint64_t, ((((uint8_t *)t477) + 456) + 8));
                            uint32_t t480 = GM_LD(uint32_t, (((uint8_t *)&F.l51) + 44));
                            if ((uintptr_t)t480 >= (uintptr_t)(t479)) gm_trap_index((uintptr_t)t480, t479, gm_srco9vbah234t6e, 168, 17);
                            gm_tl874t2atnlh3 t481 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t478) + (uintptr_t)t480 * 200) + 16));
                            gm_l52 = t481;
                            {
                                {
                                    void * t482 = gm_l0;
                                    void * t483 = GM_LD(void *, (((uint8_t *)t482) + 160));
                                    uint64_t t484 = GM_LD(uint64_t, ((((uint8_t *)t482) + 160) + 8));
                                    uint32_t t485 = GM_LD(uint32_t, (((uint8_t *)&F.l51) + 44));
                                    if ((uintptr_t)t485 >= (uintptr_t)(t484)) gm_trap_index((uintptr_t)t485, t484, gm_srco9vbah234t6e, 169, 16);
                                    uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)t483) + (uintptr_t)t485 * 1));
                                    uint8_t t487 = (uint8_t)!t486;
                                    if (!t487) {
                                        goto gm_lb73;
                                    }
                                    gm_closure t488 = gm_l3;
                                    gm_tl874t2atnlh3 t489 = gm_l52;
                                    gm_closure t490 = t488;
                                    gm_node *ccx491 = t490.cx;
                                    void * t492 = t490.code;
                                    uint8_t t493;
                                    if (GM_PTR_TAGGED(t492)) {
                                        t493 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t492))(GM_CONV(gm_cseahvg8v7p0vs, t489));
                                    } else {
                                        t493 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t492)(t490.env, ccx491, NULL, t489);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll470;
                                    }
                                    if (!t493) {
                                        goto gm_lb73;
                                    }
                                    void * t494 = gm_l0;
                                    void * t495 = (void *)(((uint8_t *)t494) + 264);
                                    gm_tl874t2atnlh3 t496 = gm_l52;
                                    gm_ti4vqlmblhmla t497;
                                    memset(&t497, 0, sizeof t497);
                                    GM_ST(uint8_t, ((uint8_t *)&t497 + 0), ((uint8_t)12ULL));
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t497 + 8), t496);
                                    gm_b0_1 t498 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t495, &t497);
                                    if (gm_unw.kind) {
                                        goto gm_ll470;
                                    }
                                    goto gm_lb72;
                                }
gm_lb73:;
                            }
gm_lb72:;
                            goto gm_lb70;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 167, 5);
                    }
gm_lb70:;
                }
gm_lb69:;
                uint64_t t499 = gm_l50;
                uint64_t t500 = (uint64_t)((uint64_t)t499 + (uint64_t)((uint64_t)1ULL));
                gm_l50 = t500;
            }
        }
        goto gm_ls501;
gm_ll470:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb67; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb69; }
        }
        goto gm_lad;
gm_ls501:;
gm_lb67:;
        void * t502 = gm_l2;
        gm_f_possible_dead_values_u67hk8d_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t502);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t503 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
        gm_l54 = t503;
        gm_l55 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t505 = gm_l55;
                uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                uint8_t t507 = (t505 < t506);
                if (!t507) {
                    goto gm_lb74;
                }
                {
                    void * t508 = GM_LD(void *, ((uint8_t *)&gm_l54));
                    uint64_t t509 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint64_t t510 = gm_l55;
                    {
                        {
                            memmove(((uint8_t *)&F.l56), (((uint8_t *)t508) + (uintptr_t)t510 * 80), 80);
                            gm_closure t511 = gm_l3;
                            gm_tl874t2atnlh3 t512 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l56));
                            gm_closure t513 = t511;
                            gm_node *ccx514 = t513.cx;
                            void * t515 = t513.code;
                            uint8_t t516;
                            if (GM_PTR_TAGGED(t515)) {
                                t516 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t515))(GM_CONV(gm_cseahvg8v7p0vs, t512));
                            } else {
                                t516 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t515)(t513.env, ccx514, NULL, t512);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll504;
                            }
                            if (t516) {
                                void * t517 = gm_l0;
                                void * t518 = (void *)(((uint8_t *)t517) + 264);
                                gm_tl874t2atnlh3 t519 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l56));
                                gm_b16_8 t520 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                gm_b16_8 t521 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 32));
                                gm_b16_8 t522 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 48));
                                gm_tl874t2atnlh3 t523 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l56) + 64));
                                uint8_t t524 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 76));
                                gm_ttdo9s41hoeoa t525;
                                GM_ST(uint32_t, (uint8_t *)&t525 + 12, 0);
                                GM_ST(uint8_t, (uint8_t *)&t525 + 77, 0);
                                GM_ST(uint16_t, (uint8_t *)&t525 + 78, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t525 + 0), t519);
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 16), t520);
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 32), t521);
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 48), t522);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t525 + 64), t523);
                                GM_ST(uint8_t, ((uint8_t *)&t525 + 76), t524);
                                gm_ti4vqlmblhmla t526;
                                GM_ST(uint8_t, (uint8_t *)&t526 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t526 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t526 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)9ULL));
                                GM_ST(gm_ttdo9s41hoeoa, ((uint8_t *)&t526 + 8), t525);
                                gm_b0_1 t527 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t518, &t526);
                                if (gm_unw.kind) {
                                    goto gm_ll504;
                                }
                            }
                            goto gm_lb77;
                        }
gm_lb78:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 173, 5);
                    }
gm_lb77:;
                }
gm_lb76:;
                uint64_t t528 = gm_l55;
                uint64_t t529 = (uint64_t)((uint64_t)t528 + (uint64_t)((uint64_t)1ULL));
                gm_l55 = t529;
            }
        }
        goto gm_ls530;
gm_ll504:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb74; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb76; }
        }
        goto gm_lad;
gm_ls530:;
gm_lb74:;
    }
    {
        gm_l58 = ((uint64_t)0ULL);
        void * t531 = gm_l2;
        void * t532 = GM_LD(void *, ((uint8_t *)t531));
        uint64_t t533 = GM_LD(uint64_t, ((((uint8_t *)t532) + 240) + 8));
        gm_l57 = t533;
        {
            for (;;) {
                uint64_t t535 = gm_l58;
                uint64_t t536 = gm_l57;
                uint8_t t537 = (t535 < t536);
                if (!t537) {
                    goto gm_lb79;
                }
                {
                    {
                        {
                            uint64_t t538 = gm_l58;
                            gm_l59 = t538;
                            void * t539 = gm_l2;
                            void * t540 = GM_LD(void *, ((uint8_t *)t539));
                            void * t541 = GM_LD(void *, (((uint8_t *)t540) + 240));
                            uint64_t t542 = GM_LD(uint64_t, ((((uint8_t *)t540) + 240) + 8));
                            uint64_t t543 = gm_l59;
                            if ((uintptr_t)t543 >= (uintptr_t)(t542)) gm_trap_index((uintptr_t)t543, t542, gm_srco9vbah234t6e, 177, 15);
                            void * t544 = (void *)(((uint8_t *)t541) + (uintptr_t)t543 * 216);
                            gm_l60 = t544;
                            void * t545 = gm_l60;
                            gm_t9qkh0rsooc8d t546 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t545) + 40) + 56));
                            uint8_t t547 = GM_LD(uint8_t, (((uint8_t *)&t546) + 0));
                            uint8_t t548 = (uint8_t)(!(t547 == ((uint8_t)2ULL)));
                            gm_t9qkh0rsooc8d t549;
                            GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)2ULL));
                            if (t548) {
                                gm_l138 = ((uint8_t)1);
                            } else {
                                gm_closure t550 = gm_l3;
                                void * t551 = gm_l60;
                                gm_tl874t2atnlh3 t552 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t551) + 16));
                                gm_closure t553 = t550;
                                gm_node *ccx554 = t553.cx;
                                void * t555 = t553.code;
                                uint8_t t556;
                                if (GM_PTR_TAGGED(t555)) {
                                    t556 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t555))(GM_CONV(gm_cseahvg8v7p0vs, t552));
                                } else {
                                    t556 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t555)(t553.env, ccx554, NULL, t552);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll534;
                                }
                                uint8_t t557 = (uint8_t)!t556;
                                gm_l138 = t557;
                            }
                            uint8_t t558 = gm_l138;
                            if (t558) {
                                goto gm_lb81;
                            }
                            {
                                {
                                    {
                                        void * t559 = gm_l2;
                                        uint64_t t560 = gm_l59;
                                        gm_f_state_a5bnsjb_sso7d0d((void *)&gm_l139, (void *)NULL, cx, NULL, t559, t560);
                                        if (gm_unw.kind) {
                                            goto gm_ll534;
                                        }
                                    }
                                    uint8_t t561 = GM_LD(uint8_t, (((uint8_t *)&gm_l139) + 0));
                                    uint8_t t562 = (uint8_t)(t561 == ((uint8_t)2ULL));
                                    if (!t562) {
                                        goto gm_lb85;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l61), (((uint8_t *)&gm_l139) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t563 = GM_LD(uint8_t, (((uint8_t *)&F.l61) + 0));
                                            uint8_t t564 = (uint8_t)(t563 == ((uint8_t)6ULL));
                                            if (!t564) {
                                                goto gm_lb87;
                                            }
                                            uint32_t t565 = GM_LD(uint32_t, (((uint8_t *)&F.l61) + 8));
                                            gm_l62 = t565;
                                            uint32_t t566 = gm_l62;
                                            uint64_t t567 = (uint64_t)t566;
                                            uint64_t t568 = GM_LD(uint64_t, ((((uint8_t *)&gm_l53) + 16) + 8));
                                            uint8_t t569 = (t567 >= t568);
                                            if (t569) {
                                                gm_l140 = ((uint8_t)1);
                                            } else {
                                                void * t570 = gm_l2;
                                                void * t571 = GM_LD(void *, (((uint8_t *)t570) + 456));
                                                uint64_t t572 = GM_LD(uint64_t, ((((uint8_t *)t570) + 456) + 8));
                                                uint32_t t573 = gm_l62;
                                                if ((uintptr_t)t573 >= (uintptr_t)(t572)) gm_trap_index((uintptr_t)t573, t572, gm_srco9vbah234t6e, 181, 40);
                                                {
                                                    {
                                                        uint8_t t574 = (uint8_t)((((((uint8_t *)t571) + (uintptr_t)t573 * 200) + 96))[24] != 0);
                                                        if (t574) {
                                                            goto gm_lb89;
                                                        }
                                                        gm_l141 = ((uint8_t)0);
                                                        goto gm_lb88;
                                                    }
gm_lb89:;
                                                    {
                                                        gm_l141 = ((uint8_t)1);
                                                        goto gm_lb88;
                                                    }
gm_lb90:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 181, 40);
                                                }
gm_lb88:;
                                                uint8_t t575 = gm_l141;
                                                gm_l140 = t575;
                                            }
                                            uint8_t t576 = gm_l140;
                                            if (t576) {
                                                goto gm_lb81;
                                            }
                                            void * t577 = GM_LD(void *, (((uint8_t *)&gm_l53) + 16));
                                            uint64_t t578 = GM_LD(uint64_t, ((((uint8_t *)&gm_l53) + 16) + 8));
                                            uint32_t t579 = gm_l62;
                                            if ((uintptr_t)t579 >= (uintptr_t)(t578)) gm_trap_index((uintptr_t)t579, t578, gm_srco9vbah234t6e, 182, 17);
                                            void * t580 = (void *)(((uint8_t *)t577) + (uintptr_t)t579 * 40);
                                            gm_l63 = t580;
                                            void * t581 = gm_l2;
                                            void * t582 = GM_LD(void *, (((uint8_t *)t581) + 456));
                                            uint64_t t583 = GM_LD(uint64_t, ((((uint8_t *)t581) + 456) + 8));
                                            uint32_t t584 = gm_l62;
                                            if ((uintptr_t)t584 >= (uintptr_t)(t583)) gm_trap_index((uintptr_t)t584, t583, gm_srco9vbah234t6e, 183, 17);
                                            void * t585 = (void *)(((uint8_t *)t582) + (uintptr_t)t584 * 200);
                                            gm_l64 = t585;
                                            gm_trqfvmjtt4sij t586;
                                            gm_f_list_epvducg_sso7d0d((void *)&t586, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll534;
                                            }
                                            F.l65 = t586;
                                            void * t587 = gm_l63;
                                            gm_b16_8 t588 = GM_LD(gm_b16_8, ((uint8_t *)t587));
                                            gm_l66 = t588;
                                            gm_l67 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t590 = gm_l67;
                                                    uint64_t t591 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                                                    uint8_t t592 = (t590 < t591);
                                                    if (!t592) {
                                                        goto gm_lb91;
                                                    }
                                                    {
                                                        void * t593 = GM_LD(void *, ((uint8_t *)&gm_l66));
                                                        uint64_t t594 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                                                        uint64_t t595 = gm_l67;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&gm_l68), (((uint8_t *)t593) + (uintptr_t)t595 * 24), 24);
                                                                void * t596 = gm_l64;
                                                                uint64_t t597 = GM_LD(uint64_t, ((uint8_t *)&gm_l68));
                                                                gm_b16_8 t598 = gm_f_dv_param_name_71qd3qp(t596, t597);
                                                                gm_l69 = t598;
                                                                gm_b16_8 t599 = gm_l69;
                                                                gm_b16_8 t600 = GM_LD(gm_b16_8, ((uint8_t *)&F.l65));
                                                                uint8_t t601 = 0;
                                                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t600) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t600))) + i * 16, ((uint8_t *)&t599))) { t601 = 1; break; }
                                                                uint8_t t602 = (uint8_t)(t601);
                                                                if (t602) {
                                                                    goto gm_lb93;
                                                                }
                                                                gm_l70 = ((uint8_t)0);
                                                                void * t603 = gm_l64;
                                                                gm_b16_8 t604 = GM_LD(gm_b16_8, (((uint8_t *)t603) + 40));
                                                                gm_b16_8 t605 = GM_LD(gm_b16_8, ((uint8_t *)&t604));
                                                                gm_l71 = t605;
                                                                gm_l72 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t607 = gm_l72;
                                                                        uint64_t t608 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                        uint8_t t609 = (t607 < t608);
                                                                        if (!t609) {
                                                                            goto gm_lb96;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint64_t t610 = gm_l72;
                                                                                void * t611 = GM_LD(void *, ((uint8_t *)&gm_l71));
                                                                                uint64_t t612 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                                uint64_t t613 = gm_l72;
                                                                                gm_t5v0c8ia6a5mo t614 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t611) + (uintptr_t)t613 * 56));
                                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l142 + 0), t610);
                                                                                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l142 + 8), t614);
                                                                            }
                                                                            {
                                                                                {
                                                                                    uint64_t t615 = GM_LD(uint64_t, ((uint8_t *)&gm_l142));
                                                                                    gm_l73 = t615;
                                                                                    memmove(((uint8_t *)&F.l74), (((uint8_t *)&gm_l142) + 8), 56);
                                                                                    {
                                                                                        {
                                                                                            gm_b16_8 t616 = GM_LD(gm_b16_8, ((uint8_t *)&F.l74));
                                                                                            gm_b16_8 t617 = gm_l69;
                                                                                            uint8_t t618 = (gm_eq0iqiubfm7e(((uint8_t *)&t616), ((uint8_t *)&t617)));
                                                                                            if (!t618) {
                                                                                                goto gm_lb102;
                                                                                            }
                                                                                            uint64_t t619 = gm_l73;
                                                                                            uint8_t t620 = (t619 < ((uint64_t)64ULL));
                                                                                            if (!t620) {
                                                                                                goto gm_lb102;
                                                                                            }
                                                                                            void * t621 = gm_l64;
                                                                                            uint64_t t622 = GM_LD(uint64_t, (((uint8_t *)t621) + 144));
                                                                                            uint64_t t623 = gm_l73;
                                                                                            uint32_t t624 = (uint32_t)t623;
                                                                                            unsigned __int128 n625 = (unsigned __int128)t624;
                                                                                            if (n625 >= 64) gm_trap_shift((uint64_t)n625, "u64", gm_srco9vbah234t6e, 190, 69);
                                                                                            uint64_t r626 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n625);
                                                                                            bool o627 = (uint64_t)(r626 >> (int)n625) != ((uint64_t)1ULL);
                                                                                            if (o627) gm_trap("integer overflow in `<<`", gm_srco9vbah234t6e, 190, 69);
                                                                                            uint64_t t628 = r626;
                                                                                            uint64_t t629 = (uint64_t)(t622 & t628);
                                                                                            uint8_t t630 = (!(t629 == ((uint64_t)0ULL)));
                                                                                            if (!t630) {
                                                                                                goto gm_lb102;
                                                                                            }
                                                                                            gm_l70 = ((uint8_t)1);
                                                                                            goto gm_lb101;
                                                                                        }
gm_lb102:;
                                                                                    }
gm_lb101:;
                                                                                    goto gm_lb99;
                                                                                }
gm_lb100:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 189, 13);
                                                                            }
gm_lb99:;
                                                                        }
gm_lb98:;
                                                                        uint64_t t631 = gm_l72;
                                                                        uint64_t t632 = (uint64_t)((uint64_t)t631 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l72 = t632;
                                                                    }
                                                                }
gm_lb96:;
                                                                uint8_t t633 = gm_l70;
                                                                uint8_t t634 = (uint8_t)!t633;
                                                                if (t634) {
                                                                    void * t635 = (void *)((uint8_t *)&F.l65);
                                                                    gm_b16_8 t636 = gm_l69;
                                                                    gm_b0_1 t637 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t635, t636);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll589;
                                                                    }
                                                                }
                                                                goto gm_lb94;
                                                            }
gm_lb95:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 185, 9);
                                                        }
gm_lb94:;
                                                    }
gm_lb93:;
                                                    uint64_t t638 = gm_l67;
                                                    uint64_t t639 = (uint64_t)((uint64_t)t638 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l67 = t639;
                                                }
                                            }
                                            goto gm_ls640;
gm_ll589:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 13) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb91; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb93; }
                                            }
                                            goto gm_ll534;
gm_ls640:;
gm_lb91:;
                                            uint64_t t641 = GM_LD(uint64_t, (((uint8_t *)&F.l65) + 8));
                                            uint8_t t642 = (t641 > ((uint64_t)0ULL));
                                            if (t642) {
                                                void * t643 = gm_l0;
                                                void * t644 = (void *)(((uint8_t *)t643) + 264);
                                                void * t645 = gm_l60;
                                                gm_b16_8 t646 = GM_LD(gm_b16_8, ((uint8_t *)t645));
                                                void * t647 = gm_l60;
                                                gm_tl874t2atnlh3 t648 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t647) + 16));
                                                void * t649 = gm_l60;
                                                gm_tl874t2atnlh3 t650 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t649) + 40) + 4));
                                                gm_b16_8 t651 = GM_LD(gm_b16_8, ((uint8_t *)&F.l65));
                                                gm_b16_8 t652 = GM_LD(gm_b16_8, ((uint8_t *)&t651));
                                                gm_b16_8 t653;
                                                GM_ST(void *, (uint8_t *)&t653, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t653 + 8, (uintptr_t)(2));
                                                gm_b16_8 t654 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t652, t653);
                                                if (gm_unw.kind) {
                                                    goto gm_ll534;
                                                }
                                                gm_b16_8 t655 = GM_LD(gm_b16_8, ((uint8_t *)&t654));
                                                gm_tt384v6n8ojib t656;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t656 + 0), t646);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t656 + 16), t648);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t656 + 28), t650);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t656 + 40), t655);
                                                gm_ti4vqlmblhmla t657;
                                                GM_ST(uint8_t, (uint8_t *)&t657 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t657 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t657 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t657 + 64, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t657 + 72, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t657 + 80, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t657 + 0), ((uint8_t)10ULL));
                                                GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t657 + 8), t656);
                                                gm_b0_1 t658 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t644, &t657);
                                                if (gm_unw.kind) {
                                                    goto gm_ll534;
                                                }
                                            }
                                            {
                                                {
                                                    void * t659 = gm_l63;
                                                    uint8_t t660 = (uint8_t)(((((uint8_t *)t659) + 16))[8] != 0);
                                                    if (!t660) {
                                                        goto gm_lb104;
                                                    }
                                                    uint64_t t661 = GM_LD(uint64_t, (((uint8_t *)t659) + 16));
                                                    gm_l75 = t661;
                                                    void * t662 = gm_l63;
                                                    uint8_t t663 = GM_LD(uint8_t, (((uint8_t *)t662) + 32));
                                                    uint8_t t664 = (uint8_t)!t663;
                                                    if (!t664) {
                                                        goto gm_lb104;
                                                    }
                                                    void * t665 = gm_l64;
                                                    {
                                                        {
                                                            uint8_t t666 = (uint8_t)(((((uint8_t *)t665) + 132))[4] != 0);
                                                            if (t666) {
                                                                goto gm_lb106;
                                                            }
                                                            gm_l143 = ((uint8_t)1);
                                                            goto gm_lb105;
                                                        }
gm_lb106:;
                                                        {
                                                            gm_l143 = ((uint8_t)0);
                                                            goto gm_lb105;
                                                        }
gm_lb107:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 195, 52);
                                                    }
gm_lb105:;
                                                    uint8_t t667 = gm_l143;
                                                    if (!t667) {
                                                        goto gm_lb104;
                                                    }
                                                    {
                                                        void * t668 = gm_l0;
                                                        void * t669 = (void *)(((uint8_t *)t668) + 264);
                                                        void * t670 = gm_l60;
                                                        gm_b16_8 t671 = GM_LD(gm_b16_8, ((uint8_t *)t670));
                                                        void * t672 = gm_l60;
                                                        gm_tl874t2atnlh3 t673 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t672) + 16));
                                                        void * t674 = gm_l60;
                                                        gm_tl874t2atnlh3 t675 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t674) + 40) + 4));
                                                        void * t676 = gm_l64;
                                                        uint64_t t677 = gm_l75;
                                                        gm_b16_8 t678 = gm_f_dv_param_name_71qd3qp(t676, t677);
                                                        gm_tt384v6n8ojib t679;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t679 + 0), t671);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t679 + 16), t673);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t679 + 28), t675);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t679 + 40), t678);
                                                        gm_ti4vqlmblhmla t680;
                                                        GM_ST(uint8_t, (uint8_t *)&t680 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t680 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t680 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t680 + 64, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t680 + 72, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t680 + 80, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t680 + 0), ((uint8_t)11ULL));
                                                        GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t680 + 8), t679);
                                                        gm_b0_1 t681 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t669, &t680);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll534;
                                                        }
                                                    }
                                                    goto gm_lb103;
                                                }
gm_lb104:;
                                            }
gm_lb103:;
                                            goto gm_lb86;
                                        }
gm_lb87:;
                                        goto gm_lb81;
                                    }
gm_lb86:;
                                    goto gm_lb84;
                                }
gm_lb85:;
                                goto gm_lb81;
                            }
gm_lb84:;
                            goto gm_lb82;
                        }
gm_lb83:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 176, 5);
                    }
gm_lb82:;
                }
gm_lb81:;
                uint64_t t682 = gm_l58;
                uint64_t t683 = (uint64_t)((uint64_t)t682 + (uint64_t)((uint64_t)1ULL));
                gm_l58 = t683;
            }
        }
        goto gm_ls684;
gm_ll534:;
        if (gm_unw.frame == &F.h && gm_unw.label == 12) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb79; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb81; }
        }
        goto gm_lad;
gm_ls684:;
gm_lb79:;
    }
    {
        gm_l77 = ((uint64_t)0ULL);
        void * t685 = gm_l2;
        uint64_t t686 = GM_LD(uint64_t, ((((uint8_t *)t685) + 496) + 8));
        gm_l76 = t686;
        {
            for (;;) {
                {
                    uint64_t t688 = gm_l77;
                    uint64_t t689 = gm_l76;
                    uint8_t t690 = (t688 < t689);
                    if (!t690) {
                        goto gm_lb108;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t691 = gm_l77;
                                        gm_l78 = t691;
                                        uint64_t t692 = gm_l78;
                                        if (!((uint64_t)(t692) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 201, 14);
                                        uint32_t t693 = (uint32_t)t692;
                                        gm_l79 = t693;
                                        void * t694 = gm_l2;
                                        void * t695 = GM_LD(void *, (((uint8_t *)t694) + 456));
                                        uint64_t t696 = GM_LD(uint64_t, ((((uint8_t *)t694) + 456) + 8));
                                        uint64_t t697 = gm_l78;
                                        if ((uintptr_t)t697 >= (uintptr_t)(t696)) gm_trap_index((uintptr_t)t697, t696, gm_srco9vbah234t6e, 202, 12);
                                        {
                                            {
                                                uint8_t t698 = (uint8_t)((((((uint8_t *)t695) + (uintptr_t)t697 * 200) + 96))[24] != 0);
                                                if (t698) {
                                                    goto gm_lb114;
                                                }
                                                gm_l146 = ((uint8_t)0);
                                                goto gm_lb113;
                                            }
gm_lb114:;
                                            {
                                                gm_l146 = ((uint8_t)1);
                                                goto gm_lb113;
                                            }
gm_lb115:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 202, 12);
                                        }
gm_lb113:;
                                        uint8_t t699 = gm_l146;
                                        if (t699) {
                                            gm_l145 = ((uint8_t)1);
                                        } else {
                                            void * t700 = gm_l2;
                                            void * t701 = GM_LD(void *, (((uint8_t *)t700) + 496));
                                            uint64_t t702 = GM_LD(uint64_t, ((((uint8_t *)t700) + 496) + 8));
                                            uint64_t t703 = gm_l78;
                                            if ((uintptr_t)t703 >= (uintptr_t)(t702)) gm_trap_index((uintptr_t)t703, t702, gm_srco9vbah234t6e, 202, 45);
                                            {
                                                {
                                                    uint8_t t704 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t701) + (uintptr_t)t703 * 64) + 40)) != 0);
                                                    if (t704) {
                                                        goto gm_lb117;
                                                    }
                                                    gm_l147 = ((uint8_t)1);
                                                    goto gm_lb116;
                                                }
gm_lb117:;
                                                {
                                                    gm_l147 = ((uint8_t)0);
                                                    goto gm_lb116;
                                                }
gm_lb118:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 202, 45);
                                            }
gm_lb116:;
                                            uint8_t t705 = gm_l147;
                                            gm_l145 = t705;
                                        }
                                        uint8_t t706 = gm_l145;
                                        if (t706) {
                                            gm_l144 = ((uint8_t)1);
                                        } else {
                                            gm_closure t707 = gm_l3;
                                            void * t708 = gm_l2;
                                            void * t709 = GM_LD(void *, (((uint8_t *)t708) + 456));
                                            uint64_t t710 = GM_LD(uint64_t, ((((uint8_t *)t708) + 456) + 8));
                                            uint64_t t711 = gm_l78;
                                            if ((uintptr_t)t711 >= (uintptr_t)(t710)) gm_trap_index((uintptr_t)t711, t710, gm_srco9vbah234t6e, 202, 83);
                                            gm_tl874t2atnlh3 t712 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t709) + (uintptr_t)t711 * 200) + 16));
                                            gm_closure t713 = t707;
                                            gm_node *ccx714 = t713.cx;
                                            void * t715 = t713.code;
                                            uint8_t t716;
                                            if (GM_PTR_TAGGED(t715)) {
                                                t716 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t715))(GM_CONV(gm_cseahvg8v7p0vs, t712));
                                            } else {
                                                t716 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t715)(t713.env, ccx714, NULL, t712);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll687;
                                            }
                                            uint8_t t717 = (uint8_t)!t716;
                                            gm_l144 = t717;
                                        }
                                        uint8_t t718 = gm_l144;
                                        if (t718) {
                                            goto gm_lb110;
                                        }
                                        void * t719 = gm_l2;
                                        uint64_t t720 = gm_l78;
                                        gm_f_possible_dangling_addres_d403vr0_sso7d0d((void *)&F.l80, (void *)NULL, cx, NULL, t719, t720);
                                        if (gm_unw.kind) {
                                            goto gm_ll687;
                                        }
                                        gm_b16_8 t721 = GM_LD(gm_b16_8, ((uint8_t *)&F.l80));
                                        gm_l81 = t721;
                                        gm_l82 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t723 = gm_l82;
                                                uint64_t t724 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                                                uint8_t t725 = (t723 < t724);
                                                if (!t725) {
                                                    goto gm_lb119;
                                                }
                                                {
                                                    void * t726 = GM_LD(void *, ((uint8_t *)&gm_l81));
                                                    uint64_t t727 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                                                    uint64_t t728 = gm_l82;
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l83), (((uint8_t *)t726) + (uintptr_t)t728 * 72), 72);
                                                            uint8_t t729 = GM_LD(uint8_t, (((uint8_t *)&F.l83) + 64));
                                                            uint8_t t730 = (uint8_t)!t729;
                                                            if (t730) {
                                                                void * t731 = gm_l0;
                                                                void * t732 = (void *)(((uint8_t *)t731) + 264);
                                                                gm_tl874t2atnlh3 t733 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l83));
                                                                gm_b16_8 t734 = GM_LD(gm_b16_8, (((uint8_t *)&F.l83) + 16));
                                                                gm_tl874t2atnlh3 t735 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l83) + 32));
                                                                gm_b16_8 t736 = GM_LD(gm_b16_8, (((uint8_t *)&F.l83) + 48));
                                                                gm_tllos8achgacq t737;
                                                                GM_ST(uint32_t, (uint8_t *)&t737 + 12, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t737 + 44, 0);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t737 + 0), t733);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t737 + 16), t734);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t737 + 32), t735);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t737 + 48), t736);
                                                                gm_ti4vqlmblhmla t738;
                                                                GM_ST(uint8_t, (uint8_t *)&t738 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t738 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t738 + 4, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t738 + 72, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t738 + 80, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t738 + 0), ((uint8_t)7ULL));
                                                                GM_ST(gm_tllos8achgacq, ((uint8_t *)&t738 + 8), t737);
                                                                gm_b0_1 t739 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t732, &t738);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll722;
                                                                }
                                                            }
                                                            goto gm_lb122;
                                                        }
gm_lb123:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 204, 9);
                                                    }
gm_lb122:;
                                                }
gm_lb121:;
                                                uint64_t t740 = gm_l82;
                                                uint64_t t741 = (uint64_t)((uint64_t)t740 + (uint64_t)((uint64_t)1ULL));
                                                gm_l82 = t741;
                                            }
                                        }
                                        goto gm_ls742;
gm_ll722:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb119; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb121; }
                                        }
                                        goto gm_ll687;
gm_ls742:;
gm_lb119:;
                                    }
                                    {
                                        void * t743 = gm_l2;
                                        uint64_t t744 = gm_l78;
                                        void * t745 = gm_l0;
                                        void * t746 = (void *)(((uint8_t *)t745) + 264);
                                        gm_b0_1 t747 = gm_f_mutated_copies_vc6lpss_sso7d0d((void *)NULL, cx, NULL, t743, t744, t746);
                                        if (gm_unw.kind) {
                                            goto gm_ll687;
                                        }
                                        void * t748 = gm_l2;
                                        void * t749 = GM_LD(void *, (((uint8_t *)t748) + 496));
                                        uint64_t t750 = GM_LD(uint64_t, ((((uint8_t *)t748) + 496) + 8));
                                        uint64_t t751 = gm_l78;
                                        if ((uintptr_t)t751 >= (uintptr_t)(t750)) gm_trap_index((uintptr_t)t751, t750, gm_srco9vbah234t6e, 208, 17);
                                        void * t752 = (void *)(((uint8_t *)t749) + (uintptr_t)t751 * 64);
                                        gm_l84 = t752;
                                        void * t753 = gm_l84;
                                        gm_t9qkh0rsooc8d t754 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t753));
                                        uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&t754) + 0));
                                        uint8_t t756 = (uint8_t)((t755 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t757;
                                        GM_ST(uint8_t, ((uint8_t *)&t757 + 0), ((uint8_t)0ULL));
                                        if (t756) {
                                            void * t758 = gm_l0;
                                            void * t759 = GM_LD(void *, (((uint8_t *)t758) + 120));
                                            uint64_t t760 = GM_LD(uint64_t, ((((uint8_t *)t758) + 120) + 8));
                                            uint64_t t761 = gm_l78;
                                            if ((uintptr_t)t761 >= (uintptr_t)(t760)) gm_trap_index((uintptr_t)t761, t760, gm_srco9vbah234t6e, 209, 50);
                                            uint8_t t762 = GM_LD(uint8_t, (((uint8_t *)t759) + (uintptr_t)t761 * 1));
                                            uint8_t t763 = (uint8_t)!t762;
                                            gm_l149 = t763;
                                        } else {
                                            gm_l149 = ((uint8_t)0);
                                        }
                                        uint8_t t764 = gm_l149;
                                        if (t764) {
                                            void * t765 = gm_l2;
                                            void * t766 = GM_LD(void *, (((uint8_t *)t765) + 456));
                                            uint64_t t767 = GM_LD(uint64_t, ((((uint8_t *)t765) + 456) + 8));
                                            uint64_t t768 = gm_l78;
                                            if ((uintptr_t)t768 >= (uintptr_t)(t767)) gm_trap_index((uintptr_t)t768, t767, gm_srco9vbah234t6e, 209, 68);
                                            gm_b16_8 t769 = GM_LD(gm_b16_8, (((uint8_t *)t766) + (uintptr_t)t768 * 200));
                                            gm_b16_8 t770;
                                            GM_ST(void *, (uint8_t *)&t770, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t770 + 8, (uintptr_t)(4));
                                            uint8_t t771 = (!gm_eq0iqiubfm7e(((uint8_t *)&t769), ((uint8_t *)&t770)));
                                            gm_l148 = t771;
                                        } else {
                                            gm_l148 = ((uint8_t)0);
                                        }
                                        uint8_t t772 = gm_l148;
                                        gm_l85 = t772;
                                        void * t773 = gm_l84;
                                        gm_b16_8 t774 = GM_LD(gm_b16_8, (((uint8_t *)t773) + 24));
                                        gm_b16_8 t775 = GM_LD(gm_b16_8, ((uint8_t *)&t774));
                                        gm_l86 = t775;
                                        gm_l87 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t777 = gm_l87;
                                                uint64_t t778 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                                                uint8_t t779 = (t777 < t778);
                                                if (!t779) {
                                                    goto gm_lb124;
                                                }
                                                {
                                                    {
                                                        uint64_t t780 = gm_l87;
                                                        void * t781 = GM_LD(void *, ((uint8_t *)&gm_l86));
                                                        uint64_t t782 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                                                        uint64_t t783 = gm_l87;
                                                        gm_tmb01slovb6mb t784 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t781) + (uintptr_t)t783 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l150 + 0), t780);
                                                        GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l150 + 8), t784);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t785 = GM_LD(uint64_t, ((uint8_t *)&gm_l150));
                                                            gm_l88 = t785;
                                                            memmove(((uint8_t *)&F.l89), (((uint8_t *)&gm_l150) + 8), 40);
                                                            uint64_t t786 = gm_l88;
                                                            if (!((uint64_t)(t786) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 211, 20);
                                                            uint32_t t787 = (uint32_t)t786;
                                                            gm_l90 = t787;
                                                            gm_tl874t2atnlh3 t788 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                            gm_tl874t2atnlh3 t789 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                            uint8_t t790 = (gm_eqff85ac10o3(((uint8_t *)&t788), ((uint8_t *)&t789)));
                                                            if (t790) {
                                                                gm_l153 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t791 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                gm_b16_8 t792;
                                                                GM_ST(void *, (uint8_t *)&t792, (void *)(gm_s1f440st4mnkp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t792 + 8, (uintptr_t)(1));
                                                                uint8_t t793 = gm_f_starts_with_6vvt01e(t791, t792);
                                                                gm_l153 = t793;
                                                            }
                                                            uint8_t t794 = gm_l153;
                                                            if (t794) {
                                                                gm_l152 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t795 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                gm_b16_8 t796;
                                                                GM_ST(void *, (uint8_t *)&t796, (void *)(gm_sfdbfrv46lihd));
                                                                GM_ST(uintptr_t, (uint8_t *)&t796 + 8, (uintptr_t)(1));
                                                                uint8_t t797 = gm_f_starts_with_6vvt01e(t795, t796);
                                                                gm_l152 = t797;
                                                            }
                                                            uint8_t t798 = gm_l152;
                                                            if (t798) {
                                                                gm_l151 = ((uint8_t)1);
                                                            } else {
                                                                gm_closure t799 = gm_l3;
                                                                gm_tl874t2atnlh3 t800 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                gm_closure t801 = t799;
                                                                gm_node *ccx802 = t801.cx;
                                                                void * t803 = t801.code;
                                                                uint8_t t804;
                                                                if (GM_PTR_TAGGED(t803)) {
                                                                    t804 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t803))(GM_CONV(gm_cseahvg8v7p0vs, t800));
                                                                } else {
                                                                    t804 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t803)(t801.env, ccx802, NULL, t800);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll776;
                                                                }
                                                                uint8_t t805 = (uint8_t)!t804;
                                                                gm_l151 = t805;
                                                            }
                                                            uint8_t t806 = gm_l151;
                                                            if (t806) {
                                                                goto gm_lb126;
                                                            }
                                                            uint32_t t807 = gm_l90;
                                                            void * t808 = gm_l84;
                                                            gm_b16_8 t809 = GM_LD(gm_b16_8, (((uint8_t *)t808) + 8));
                                                            uint8_t t810 = 0;
                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t809) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t809))) + i * 4, ((uint8_t *)&t807))) { t810 = 1; break; }
                                                            uint8_t t811 = (uint8_t)(t810);
                                                            gm_l91 = t811;
                                                            {
                                                                {
                                                                    uint8_t t812 = gm_l91;
                                                                    if (!t812) {
                                                                        goto gm_lb130;
                                                                    }
                                                                    uint8_t t813 = gm_l85;
                                                                    uint8_t t814 = (uint8_t)!t813;
                                                                    if (!t814) {
                                                                        goto gm_lb130;
                                                                    }
                                                                    goto gm_lb126;
                                                                }
gm_lb130:;
                                                            }
gm_lb129:;
                                                            {
                                                                {
                                                                    uint8_t t815 = gm_l91;
                                                                    uint8_t t816 = (uint8_t)!t815;
                                                                    if (!t816) {
                                                                        goto gm_lb132;
                                                                    }
                                                                    void * t817 = gm_l0;
                                                                    void * t818 = (void *)(((uint8_t *)t817) + 200);
                                                                    uint32_t t819 = gm_l79;
                                                                    uint32_t t820 = gm_l90;
                                                                    gm_tcc1rq4n1avb2 t821;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t821 + 0), t819);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t821 + 4), t820);
                                                                    uint8_t t822 = gm_f_contains_14ai471(t818, t821);
                                                                    uint8_t t823 = (uint8_t)!t822;
                                                                    if (!t823) {
                                                                        goto gm_lb132;
                                                                    }
                                                                    goto gm_lb126;
                                                                }
gm_lb132:;
                                                            }
gm_lb131:;
                                                            gm_l92 = ((uint64_t)0ULL);
                                                            gm_l93 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    void * t824 = gm_l0;
                                                                    void * t825 = (void *)(((uint8_t *)t824) + 16);
                                                                    uint32_t t826 = gm_l79;
                                                                    uint32_t t827 = gm_l90;
                                                                    gm_tcc1rq4n1avb2 t828;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t828 + 0), t826);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t828 + 4), t827);
                                                                    void * t829 = gm_f_get_ptr_1a4voen(t825, t828);
                                                                    gm_l154 = t829;
                                                                    uint8_t t830 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l154)) != 0);
                                                                    if (!t830) {
                                                                        goto gm_lb134;
                                                                    }
                                                                    void * t831 = GM_LD(void *, ((uint8_t *)&gm_l154));
                                                                    gm_l94 = t831;
                                                                    void * t832 = gm_l94;
                                                                    uint64_t t833 = GM_LD(uint64_t, (((uint8_t *)t832) + 8));
                                                                    gm_l92 = t833;
                                                                    void * t834 = gm_l94;
                                                                    uint8_t t835 = GM_LD(uint8_t, (((uint8_t *)t834) + 40));
                                                                    gm_l93 = t835;
                                                                    goto gm_lb133;
                                                                }
gm_lb134:;
                                                            }
gm_lb133:;
                                                            gm_l95 = ((uint64_t)0ULL);
                                                            {
                                                                {
                                                                    void * t836 = gm_l2;
                                                                    void * t837 = (void *)(((uint8_t *)t836) + 3568);
                                                                    gm_tl874t2atnlh3 t838 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                    gm_t9805qtonbsag t839 = gm_f_get_rlnefnq(t837, GM_CONV(gm_cseahvg8v7p0vs, t838));
                                                                    gm_l155 = t839;
                                                                    uint8_t t840 = (uint8_t)((((uint8_t *)&gm_l155))[4] != 0);
                                                                    if (!t840) {
                                                                        goto gm_lb136;
                                                                    }
                                                                    uint32_t t841 = GM_LD(uint32_t, ((uint8_t *)&gm_l155));
                                                                    gm_l96 = t841;
                                                                    uint32_t t842 = gm_l96;
                                                                    uint64_t t843 = (uint64_t)t842;
                                                                    gm_l95 = t843;
                                                                    goto gm_lb135;
                                                                }
gm_lb136:;
                                                            }
gm_lb135:;
                                                            uint64_t t844 = gm_l95;
                                                            uint64_t t845 = gm_l92;
                                                            uint8_t t846 = ((t844 == t845));
                                                            if (t846) {
                                                                void * t847 = gm_l0;
                                                                void * t848 = (void *)(((uint8_t *)t847) + 264);
                                                                gm_b16_8 t849 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                gm_tl874t2atnlh3 t850 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                uint8_t t851 = gm_l91;
                                                                uint64_t t852 = gm_l92;
                                                                uint8_t t853 = (t852 > ((uint64_t)0ULL));
                                                                gm_tppdoi1slt2pr t854;
                                                                GM_ST(uint16_t, (uint8_t *)&t854 + 30, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t854 + 0), t849);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t854 + 16), t850);
                                                                GM_ST(uint8_t, ((uint8_t *)&t854 + 28), t851);
                                                                GM_ST(uint8_t, ((uint8_t *)&t854 + 29), t853);
                                                                gm_ti4vqlmblhmla t855;
                                                                memset(&t855, 0, sizeof t855);
                                                                GM_ST(uint8_t, ((uint8_t *)&t855 + 0), ((uint8_t)0ULL));
                                                                GM_ST(gm_tppdoi1slt2pr, ((uint8_t *)&t855 + 8), t854);
                                                                gm_b0_1 t856 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t848, &t855);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll776;
                                                                }
                                                            } else {
                                                                {
                                                                    {
                                                                        uint8_t t857 = GM_LD(uint8_t, (((uint8_t *)&F.l89) + 20));
                                                                        if (!t857) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        uint8_t t858 = gm_l91;
                                                                        uint8_t t859 = (uint8_t)!t858;
                                                                        if (!t859) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        uint8_t t860 = gm_l93;
                                                                        uint8_t t861 = (uint8_t)!t860;
                                                                        if (!t861) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        uint64_t t862 = gm_l92;
                                                                        uint8_t t863 = ((t862 == ((uint64_t)0ULL)));
                                                                        if (!t863) {
                                                                            goto gm_lb138;
                                                                        }
                                                                        {
                                                                            void * t864 = gm_l0;
                                                                            void * t865 = (void *)(((uint8_t *)t864) + 264);
                                                                            gm_b16_8 t866 = GM_LD(gm_b16_8, ((uint8_t *)&F.l89));
                                                                            gm_tl874t2atnlh3 t867 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l89) + 24));
                                                                            gm_t08olq97rscn3 t868;
                                                                            GM_ST(uint32_t, (uint8_t *)&t868 + 28, 0);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t868 + 0), t866);
                                                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t868 + 16), t867);
                                                                            gm_ti4vqlmblhmla t869;
                                                                            memset(&t869, 0, sizeof t869);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t869 + 0), ((uint8_t)1ULL));
                                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t869 + 8), t868);
                                                                            gm_b0_1 t870 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t865, &t869);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll776;
                                                                            }
                                                                        }
                                                                        goto gm_lb137;
                                                                    }
gm_lb138:;
                                                                }
gm_lb137:;
                                                            }
                                                            goto gm_lb127;
                                                        }
gm_lb128:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 210, 9);
                                                    }
gm_lb127:;
                                                }
gm_lb126:;
                                                uint64_t t871 = gm_l87;
                                                uint64_t t872 = (uint64_t)((uint64_t)t871 + (uint64_t)((uint64_t)1ULL));
                                                gm_l87 = t872;
                                            }
                                        }
                                        goto gm_ls873;
gm_ll776:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 17) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb124; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb126; }
                                        }
                                        goto gm_ll687;
gm_ls873:;
gm_lb124:;
                                    }
                                    {
                                        goto gm_lb111;
                                    }
                                }
gm_lb112:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 200, 5);
                            }
                        }
gm_lb111:;
                    }
gm_lb110:;
                }
                {
                    uint64_t t874 = gm_l77;
                    uint64_t t875 = (uint64_t)((uint64_t)t874 + (uint64_t)((uint64_t)1ULL));
                    gm_l77 = t875;
                }
            }
        }
        goto gm_ls876;
gm_ll687:;
        if (gm_unw.frame == &F.h && gm_unw.label == 15) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb108; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb110; }
        }
        goto gm_lad;
gm_ls876:;
gm_lb108:;
    }
    {
        gm_l98 = ((uint64_t)0ULL);
        void * t877 = gm_l2;
        void * t878 = GM_LD(void *, ((uint8_t *)t877));
        uint64_t t879 = GM_LD(uint64_t, ((((uint8_t *)t878) + 240) + 8));
        gm_l97 = t879;
        {
            for (;;) {
                {
                    uint64_t t881 = gm_l98;
                    uint64_t t882 = gm_l97;
                    uint8_t t883 = (t881 < t882);
                    if (!t883) {
                        goto gm_lb139;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t884 = gm_l98;
                                        gm_l99 = t884;
                                        void * t885 = gm_l2;
                                        void * t886 = GM_LD(void *, ((uint8_t *)t885));
                                        void * t887 = GM_LD(void *, (((uint8_t *)t886) + 240));
                                        uint64_t t888 = GM_LD(uint64_t, ((((uint8_t *)t886) + 240) + 8));
                                        uint64_t t889 = gm_l99;
                                        if ((uintptr_t)t889 >= (uintptr_t)(t888)) gm_trap_index((uintptr_t)t889, t888, gm_srco9vbah234t6e, 233, 15);
                                        void * t890 = (void *)(((uint8_t *)t887) + (uintptr_t)t889 * 216);
                                        gm_l100 = t890;
                                        void * t891 = gm_l100;
                                        gm_b16_8 t892 = GM_LD(gm_b16_8, ((uint8_t *)t891));
                                        gm_l101 = t892;
                                        {
                                            {
                                                {
                                                    void * t893 = gm_l0;
                                                    uint64_t t894 = gm_l99;
                                                    gm_b16_8 t895 = F.l1;
                                                    gm_f_needless_pub_jqsnq13_sso7d0d((void *)&gm_l156, (void *)NULL, cx, NULL, t893, t894, t895);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                uint8_t t896 = (uint8_t)((((uint8_t *)&gm_l156))[16] != 0);
                                                if (!t896) {
                                                    goto gm_lb145;
                                                }
                                                gm_b16_8 t897 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l156));
                                                gm_l102 = t897;
                                                {
                                                    void * t898 = gm_l0;
                                                    void * t899 = (void *)(((uint8_t *)t898) + 264);
                                                    void * t900 = gm_l100;
                                                    gm_b16_8 t901 = GM_LD(gm_b16_8, ((uint8_t *)t900));
                                                    void * t902 = gm_l100;
                                                    gm_tl874t2atnlh3 t903 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t902) + 16));
                                                    void * t904 = gm_l100;
                                                    gm_t9qkh0rsooc8d t905 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t904) + 40) + 56));
                                                    gm_b16_8 t906 = gm_l102;
                                                    gm_t26d2uc07m5o2 t907;
                                                    GM_ST(uint8_t, (uint8_t *)&t907 + 29, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t907 + 30, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t907 + 0), t901);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t907 + 16), t903);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t907 + 28), t905);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t907 + 32), t906);
                                                    gm_ti4vqlmblhmla t908;
                                                    memset(&t908, 0, sizeof t908);
                                                    GM_ST(uint8_t, ((uint8_t *)&t908 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_t26d2uc07m5o2, ((uint8_t *)&t908 + 8), t907);
                                                    gm_b0_1 t909 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t899, &t908);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                goto gm_lb144;
                                            }
gm_lb145:;
                                        }
gm_lb144:;
                                        void * t910 = gm_l100;
                                        gm_t9qkh0rsooc8d t911 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t910) + 40) + 56));
                                        uint8_t t912 = GM_LD(uint8_t, (((uint8_t *)&t911) + 0));
                                        uint8_t t913 = (uint8_t)((t912 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t914;
                                        GM_ST(uint8_t, ((uint8_t *)&t914 + 0), ((uint8_t)2ULL));
                                        if (t913) {
                                            gm_l162 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t915 = gm_l101;
                                            gm_b16_8 t916;
                                            GM_ST(void *, (uint8_t *)&t916, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t916 + 8, (uintptr_t)(4));
                                            uint8_t t917 = (gm_eq0iqiubfm7e(((uint8_t *)&t915), ((uint8_t *)&t916)));
                                            gm_l162 = t917;
                                        }
                                        uint8_t t918 = gm_l162;
                                        if (t918) {
                                            gm_l161 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t919 = gm_l101;
                                            gm_b16_8 t920;
                                            GM_ST(void *, (uint8_t *)&t920, (void *)(gm_sfdbfrv46lihd));
                                            GM_ST(uintptr_t, (uint8_t *)&t920 + 8, (uintptr_t)(1));
                                            uint8_t t921 = gm_f_starts_with_6vvt01e(t919, t920);
                                            gm_l161 = t921;
                                        }
                                        uint8_t t922 = gm_l161;
                                        if (t922) {
                                            gm_l160 = ((uint8_t)1);
                                        } else {
                                            void * t923 = gm_l2;
                                            void * t924 = GM_LD(void *, ((uint8_t *)t923));
                                            void * t925 = GM_LD(void *, (((uint8_t *)t924) + 200));
                                            uint64_t t926 = GM_LD(uint64_t, ((((uint8_t *)t924) + 200) + 8));
                                            void * t927 = gm_l100;
                                            uint64_t t928 = GM_LD(uint64_t, (((uint8_t *)t927) + 32));
                                            if ((uintptr_t)t928 >= (uintptr_t)(t926)) gm_trap_index((uintptr_t)t928, t926, gm_srco9vbah234t6e, 238, 80);
                                            uint8_t t929 = GM_LD(uint8_t, ((((uint8_t *)t925) + (uintptr_t)t928 * 192) + 120));
                                            gm_l160 = t929;
                                        }
                                    }
                                    {
                                        uint8_t t930 = gm_l160;
                                        if (t930) {
                                            gm_l159 = ((uint8_t)1);
                                        } else {
                                            gm_closure t931 = gm_l3;
                                            void * t932 = gm_l100;
                                            gm_tl874t2atnlh3 t933 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t932) + 16));
                                            gm_closure t934 = t931;
                                            gm_node *ccx935 = t934.cx;
                                            void * t936 = t934.code;
                                            uint8_t t937;
                                            if (GM_PTR_TAGGED(t936)) {
                                                t937 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t936))(GM_CONV(gm_cseahvg8v7p0vs, t933));
                                            } else {
                                                t937 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t936)(t934.env, ccx935, NULL, t933);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll880;
                                            }
                                            uint8_t t938 = (uint8_t)!t937;
                                            gm_l159 = t938;
                                        }
                                        uint8_t t939 = gm_l159;
                                        if (t939) {
                                            gm_l158 = ((uint8_t)1);
                                        } else {
                                            void * t940 = gm_l2;
                                            uint64_t t941 = gm_l99;
                                            uint8_t t942 = gm_f_is_decl_used_oldf2ja(t940, t941);
                                            gm_l158 = t942;
                                        }
                                        uint8_t t943 = gm_l158;
                                        if (t943) {
                                            gm_l157 = ((uint8_t)1);
                                        } else {
                                            void * t944 = gm_l0;
                                            void * t945 = GM_LD(void *, (((uint8_t *)t944) + 80));
                                            uint64_t t946 = GM_LD(uint64_t, ((((uint8_t *)t944) + 80) + 8));
                                            uint64_t t947 = gm_l99;
                                            if ((uintptr_t)t947 >= (uintptr_t)(t946)) gm_trap_index((uintptr_t)t947, t946, gm_srco9vbah234t6e, 238, 165);
                                            uint8_t t948 = GM_LD(uint8_t, (((uint8_t *)t945) + (uintptr_t)t947 * 1));
                                            gm_l157 = t948;
                                        }
                                        uint8_t t949 = gm_l157;
                                        if (t949) {
                                            goto gm_lb141;
                                        }
                                        {
                                            {
                                                {
                                                    void * t950 = gm_l100;
                                                    uint8_t t951 = GM_LD(uint8_t, (((((uint8_t *)t950) + 40) + 64) + 0));
                                                    uint8_t t952 = (uint8_t)(t951 == ((uint8_t)0ULL));
                                                    if (!t952) {
                                                        goto gm_lb147;
                                                    }
                                                    memmove(((uint8_t *)&F.l103), (((((uint8_t *)t950) + 40) + 64) + 8), 64);
                                                }
                                                gm_l104 = ((uint8_t)0);
                                                void * t953 = gm_l100;
                                                gm_b16_8 t954 = GM_LD(gm_b16_8, ((((uint8_t *)t953) + 40) + 40));
                                                gm_l105 = t954;
                                                gm_l106 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t956 = gm_l106;
                                                        uint64_t t957 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                                                        uint8_t t958 = (t956 < t957);
                                                        if (!t958) {
                                                            goto gm_lb148;
                                                        }
                                                        {
                                                            void * t959 = GM_LD(void *, ((uint8_t *)&gm_l105));
                                                            uint64_t t960 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                                                            uint64_t t961 = gm_l106;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l107), (((uint8_t *)t959) + (uintptr_t)t961 * 72), 72);
                                                                    }
                                                                    {
                                                                        gm_b16_8 t962 = GM_LD(gm_b16_8, ((uint8_t *)&F.l107));
                                                                        gm_b16_8 t963;
                                                                        GM_ST(void *, (uint8_t *)&t963, (void *)(gm_spe8t3e79vnal));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t963 + 8, (uintptr_t)(6));
                                                                        gm_b16_8 t964;
                                                                        GM_ST(void *, (uint8_t *)&t964, (void *)(gm_s1ft2nrvnhcbp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t964 + 8, (uintptr_t)(9));
                                                                        gm_t6j6smj7qoctu t965;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t965 + 0), t963);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t965 + 16), t964);
                                                                        uint8_t t966 = 0;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t965) + 0, ((uint8_t *)&t962))) t966 = 1;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t965) + 16, ((uint8_t *)&t962))) t966 = 1;
                                                                        uint8_t t967 = (uint8_t)(t966);
                                                                        if (t967) {
                                                                            gm_l104 = ((uint8_t)1);
                                                                        }
                                                                    }
                                                                    goto gm_lb151;
                                                                }
gm_lb152:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 241, 9);
                                                            }
gm_lb151:;
                                                        }
gm_lb150:;
                                                        uint64_t t968 = gm_l106;
                                                        uint64_t t969 = (uint64_t)((uint64_t)t968 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l106 = t969;
                                                    }
                                                }
gm_lb148:;
                                                uint8_t t970 = gm_l104;
                                                if (t970) {
                                                    goto gm_lb141;
                                                }
                                                {
                                                    void * t971 = gm_l2;
                                                    uint64_t t972 = gm_l99;
                                                    gm_f_state_a5bnsjb_sso7d0d((void *)&F.l108, (void *)NULL, cx, NULL, t971, t972);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t973 = GM_LD(uint8_t, (((uint8_t *)&F.l108) + 0));
                                                        uint8_t t974 = (uint8_t)(t973 == ((uint8_t)2ULL));
                                                        if (!t974) {
                                                            goto gm_lb154;
                                                        }
                                                        gm_l163 = ((uint8_t)0);
                                                        goto gm_lb153;
                                                    }
gm_lb154:;
                                                    {
                                                        gm_l163 = ((uint8_t)1);
                                                        goto gm_lb153;
                                                    }
gm_lb155:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 246, 12);
                                                }
gm_lb153:;
                                                uint8_t t975 = gm_l163;
                                                if (t975) {
                                                    goto gm_lb141;
                                                }
                                                gm_b16_8 t976;
                                                GM_ST(void *, (uint8_t *)&t976, (void *)(gm_svklio0qebpog));
                                                GM_ST(uintptr_t, (uint8_t *)&t976 + 8, (uintptr_t)(8));
                                                gm_l109 = t976;
                                                void * t977 = GM_LD(void *, (((uint8_t *)&F.l103) + 40));
                                                {
                                                    {
                                                        uint8_t t978 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t979 = (uint8_t)(t978 == ((uint8_t)35ULL));
                                                        if (!t979) {
                                                            goto gm_lb157;
                                                        }
                                                        gm_b16_8 t980;
                                                        GM_ST(void *, (uint8_t *)&t980, (void *)(gm_sq0dqiq83b924));
                                                        GM_ST(uintptr_t, (uint8_t *)&t980 + 8, (uintptr_t)(8));
                                                        gm_l109 = t980;
                                                        goto gm_lb156;
                                                    }
gm_lb157:;
                                                    {
                                                        uint8_t t981 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t982 = (uint8_t)(t981 == ((uint8_t)37ULL));
                                                        if (!t982) {
                                                            goto gm_lb158;
                                                        }
                                                        gm_b16_8 t983;
                                                        GM_ST(void *, (uint8_t *)&t983, (void *)(gm_sg3kpa3h16no3));
                                                        GM_ST(uintptr_t, (uint8_t *)&t983 + 8, (uintptr_t)(6));
                                                        gm_l109 = t983;
                                                        goto gm_lb156;
                                                    }
gm_lb158:;
                                                    {
                                                        uint8_t t984 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t985 = (uint8_t)(t984 == ((uint8_t)38ULL));
                                                        if (!t985) {
                                                            goto gm_lb159;
                                                        }
                                                        gm_b16_8 t986;
                                                        GM_ST(void *, (uint8_t *)&t986, (void *)(gm_sa0amdcmvej1l));
                                                        GM_ST(uintptr_t, (uint8_t *)&t986 + 8, (uintptr_t)(13));
                                                        gm_l109 = t986;
                                                        goto gm_lb156;
                                                    }
gm_lb159:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t987 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                                uint8_t t988 = (uint8_t)(t987 == ((uint8_t)31ULL));
                                                                if (!t988) {
                                                                    goto gm_lb162;
                                                                }
                                                                goto gm_lb161;
                                                            }
gm_lb162:;
                                                            {
                                                                uint8_t t989 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                                uint8_t t990 = (uint8_t)(t989 == ((uint8_t)32ULL));
                                                                if (!t990) {
                                                                    goto gm_lb163;
                                                                }
                                                                goto gm_lb161;
                                                            }
gm_lb163:;
                                                            goto gm_lb160;
                                                        }
gm_lb161:;
                                                        gm_b16_8 t991;
                                                        GM_ST(void *, (uint8_t *)&t991, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t991 + 8, (uintptr_t)(4));
                                                        gm_l109 = t991;
                                                        goto gm_lb156;
                                                    }
gm_lb160:;
                                                    {
                                                        uint8_t t992 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t993 = (uint8_t)(t992 == ((uint8_t)33ULL));
                                                        if (!t993) {
                                                            goto gm_lb164;
                                                        }
                                                        gm_b16_8 t994;
                                                        GM_ST(void *, (uint8_t *)&t994, (void *)(gm_svqdrhms9i231));
                                                        GM_ST(uintptr_t, (uint8_t *)&t994 + 8, (uintptr_t)(6));
                                                        gm_l109 = t994;
                                                        goto gm_lb156;
                                                    }
gm_lb164:;
                                                    {
                                                        uint8_t t995 = GM_LD(uint8_t, ((((uint8_t *)t977) + 8) + 0));
                                                        uint8_t t996 = (uint8_t)(t995 == ((uint8_t)34ULL));
                                                        if (!t996) {
                                                            goto gm_lb165;
                                                        }
                                                        void * t997 = GM_LD(void *, (((((uint8_t *)t977) + 8) + 8) + 16));
                                                        gm_l110 = t997;
                                                        void * t998 = gm_l110;
                                                        {
                                                            {
                                                                uint8_t t999 = GM_LD(uint8_t, ((((uint8_t *)t998) + 8) + 0));
                                                                uint8_t t1000 = (uint8_t)(t999 == ((uint8_t)31ULL));
                                                                if (!t1000) {
                                                                    goto gm_lb167;
                                                                }
                                                                gm_l165 = ((uint8_t)1);
                                                                goto gm_lb166;
                                                            }
gm_lb167:;
                                                            {
                                                                gm_l165 = ((uint8_t)0);
                                                                goto gm_lb166;
                                                            }
gm_lb168:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 254, 41);
                                                        }
gm_lb166:;
                                                        uint8_t t1001 = gm_l165;
                                                        if (t1001) {
                                                            gm_l164 = ((uint8_t)1);
                                                        } else {
                                                            void * t1002 = gm_l110;
                                                            {
                                                                {
                                                                    uint8_t t1003 = GM_LD(uint8_t, ((((uint8_t *)t1002) + 8) + 0));
                                                                    uint8_t t1004 = (uint8_t)(t1003 == ((uint8_t)32ULL));
                                                                    if (!t1004) {
                                                                        goto gm_lb170;
                                                                    }
                                                                    gm_l166 = ((uint8_t)1);
                                                                    goto gm_lb169;
                                                                }
gm_lb170:;
                                                                {
                                                                    gm_l166 = ((uint8_t)0);
                                                                    goto gm_lb169;
                                                                }
gm_lb171:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 254, 69);
                                                            }
gm_lb169:;
                                                            uint8_t t1005 = gm_l166;
                                                            gm_l164 = t1005;
                                                        }
                                                        uint8_t t1006 = gm_l164;
                                                        if (!t1006) {
                                                            goto gm_lb165;
                                                        }
                                                        gm_b16_8 t1007;
                                                        GM_ST(void *, (uint8_t *)&t1007, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t1007 + 8, (uintptr_t)(4));
                                                        gm_l109 = t1007;
                                                        goto gm_lb156;
                                                    }
gm_lb165:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t1008 = GM_LD(uint8_t, (((uint8_t *)&F.l108) + 0));
                                                                uint8_t t1009 = (uint8_t)(t1008 == ((uint8_t)2ULL));
                                                                if (!t1009) {
                                                                    goto gm_lb174;
                                                                }
                                                                memmove(((uint8_t *)&F.l111), (((uint8_t *)&F.l108) + 8), 112);
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t1010 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1011 = (uint8_t)(t1010 == ((uint8_t)0ULL));
                                                                                if (!t1011) {
                                                                                    goto gm_lb178;
                                                                                }
                                                                                goto gm_lb177;
                                                                            }
gm_lb178:;
                                                                            {
                                                                                uint8_t t1012 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1013 = (uint8_t)(t1012 == ((uint8_t)1ULL));
                                                                                if (!t1013) {
                                                                                    goto gm_lb179;
                                                                                }
                                                                                goto gm_lb177;
                                                                            }
gm_lb179:;
                                                                            goto gm_lb176;
                                                                        }
gm_lb177:;
                                                                        gm_b16_8 t1014;
                                                                        GM_ST(void *, (uint8_t *)&t1014, (void *)(gm_skr6p9lfc5ftp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1014 + 8, (uintptr_t)(10));
                                                                        gm_l109 = t1014;
                                                                        goto gm_lb175;
                                                                    }
gm_lb176:;
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t1015 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1016 = (uint8_t)(t1015 == ((uint8_t)5ULL));
                                                                                if (!t1016) {
                                                                                    goto gm_lb182;
                                                                                }
                                                                                goto gm_lb181;
                                                                            }
gm_lb182:;
                                                                            {
                                                                                uint8_t t1017 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                                uint8_t t1018 = (uint8_t)(t1017 == ((uint8_t)4ULL));
                                                                                if (!t1018) {
                                                                                    goto gm_lb183;
                                                                                }
                                                                                goto gm_lb181;
                                                                            }
gm_lb183:;
                                                                            goto gm_lb180;
                                                                        }
gm_lb181:;
                                                                        gm_b16_8 t1019;
                                                                        GM_ST(void *, (uint8_t *)&t1019, (void *)(gm_svqdrhms9i231));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1019 + 8, (uintptr_t)(6));
                                                                        gm_l109 = t1019;
                                                                        goto gm_lb175;
                                                                    }
gm_lb180:;
                                                                    {
                                                                        uint8_t t1020 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                        uint8_t t1021 = (uint8_t)(t1020 == ((uint8_t)11ULL));
                                                                        if (!t1021) {
                                                                            goto gm_lb184;
                                                                        }
                                                                        gm_b16_8 t1022;
                                                                        GM_ST(void *, (uint8_t *)&t1022, (void *)(gm_sptnm8c6c52dr));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1022 + 8, (uintptr_t)(6));
                                                                        gm_l109 = t1022;
                                                                        goto gm_lb175;
                                                                    }
gm_lb184:;
                                                                    {
                                                                        uint8_t t1023 = GM_LD(uint8_t, (((uint8_t *)&F.l111) + 0));
                                                                        uint8_t t1024 = (uint8_t)(t1023 == ((uint8_t)10ULL));
                                                                        if (!t1024) {
                                                                            goto gm_lb185;
                                                                        }
                                                                        gm_b16_8 t1025;
                                                                        GM_ST(void *, (uint8_t *)&t1025, (void *)(gm_sg3kpa3h16no3));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t1025 + 8, (uintptr_t)(6));
                                                                        gm_l109 = t1025;
                                                                        goto gm_lb175;
                                                                    }
gm_lb185:;
                                                                    {
                                                                        goto gm_lb175;
                                                                    }
gm_lb186:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 257, 21);
                                                                }
gm_lb175:;
                                                                goto gm_lb173;
                                                            }
gm_lb174:;
                                                        }
gm_lb173:;
                                                        goto gm_lb156;
                                                    }
gm_lb172:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 248, 9);
                                                }
gm_lb156:;
                                                {
                                                    void * t1026 = gm_l0;
                                                    void * t1027 = (void *)(((uint8_t *)t1026) + 264);
                                                    void * t1028 = gm_l100;
                                                    gm_b16_8 t1029 = GM_LD(gm_b16_8, ((uint8_t *)t1028));
                                                    void * t1030 = gm_l100;
                                                    gm_tl874t2atnlh3 t1031 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1030) + 16));
                                                    void * t1032 = gm_l100;
                                                    gm_tl874t2atnlh3 t1033 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t1032) + 40) + 4));
                                                    gm_b16_8 t1034 = gm_l109;
                                                    gm_tt384v6n8ojib t1035;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t1035 + 0), t1029);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1035 + 16), t1031);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1035 + 28), t1033);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t1035 + 40), t1034);
                                                    gm_ti4vqlmblhmla t1036;
                                                    GM_ST(uint8_t, (uint8_t *)&t1036 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1036 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t1036 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t1036 + 64, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t1036 + 72, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t1036 + 80, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1036 + 0), ((uint8_t)2ULL));
                                                    GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t1036 + 8), t1035);
                                                    gm_b0_1 t1037 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t1027, &t1036);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll880;
                                                    }
                                                }
                                                goto gm_lb146;
                                            }
gm_lb147:;
                                            goto gm_lb141;
                                        }
gm_lb146:;
                                    }
                                    {
                                        goto gm_lb142;
                                    }
                                }
gm_lb143:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 232, 5);
                            }
                        }
gm_lb142:;
                    }
gm_lb141:;
                }
                {
                    uint64_t t1038 = gm_l98;
                    uint64_t t1039 = (uint64_t)((uint64_t)t1038 + (uint64_t)((uint64_t)1ULL));
                    gm_l98 = t1039;
                }
            }
        }
        goto gm_ls1040;
gm_ll880:;
        if (gm_unw.frame == &F.h && gm_unw.label == 18) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb139; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb141; }
        }
        goto gm_lad;
gm_ls1040:;
gm_lb139:;
    }
    {
        void * t1041 = gm_l2;
        gm_b16_8 t1042 = GM_LD(gm_b16_8, (((uint8_t *)t1041) + 3304));
        gm_l112 = t1042;
        gm_l113 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1044 = gm_l113;
                uint64_t t1045 = GM_LD(uint64_t, (((uint8_t *)&gm_l112) + 8));
                uint8_t t1046 = (t1044 < t1045);
                if (!t1046) {
                    goto gm_lb187;
                }
                {
                    void * t1047 = GM_LD(void *, ((uint8_t *)&gm_l112));
                    uint64_t t1048 = GM_LD(uint64_t, (((uint8_t *)&gm_l112) + 8));
                    uint64_t t1049 = gm_l113;
                    {
                        {
                            gm_tl874t2atnlh3 t1050 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1047) + (uintptr_t)t1049 * 12));
                            gm_l114 = t1050;
                            void * t1051 = gm_l0;
                            void * t1052 = (void *)(((uint8_t *)t1051) + 264);
                            gm_tl874t2atnlh3 t1053 = gm_l114;
                            gm_ti4vqlmblhmla t1054;
                            memset(&t1054, 0, sizeof t1054);
                            GM_ST(uint8_t, ((uint8_t *)&t1054 + 0), ((uint8_t)13ULL));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1054 + 8), t1053);
                            gm_b0_1 t1055 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t1052, &t1054);
                            if (gm_unw.kind) {
                                goto gm_ll1043;
                            }
                            goto gm_lb190;
                        }
gm_lb191:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 269, 5);
                    }
gm_lb190:;
                }
gm_lb189:;
                uint64_t t1056 = gm_l113;
                uint64_t t1057 = (uint64_t)((uint64_t)t1056 + (uint64_t)((uint64_t)1ULL));
                gm_l113 = t1057;
            }
        }
        goto gm_ls1058;
gm_ll1043:;
        if (gm_unw.frame == &F.h && gm_unw.label == 20) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb187; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb189; }
        }
        goto gm_lad;
gm_ls1058:;
gm_lb187:;
        void * t1059 = gm_l2;
        gm_b16_8 t1060 = GM_LD(gm_b16_8, (((uint8_t *)t1059) + 3344));
        gm_l115 = t1060;
        gm_l116 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1062 = gm_l116;
                uint64_t t1063 = GM_LD(uint64_t, (((uint8_t *)&gm_l115) + 8));
                uint8_t t1064 = (t1062 < t1063);
                if (!t1064) {
                    goto gm_lb192;
                }
                {
                    void * t1065 = GM_LD(void *, ((uint8_t *)&gm_l115));
                    uint64_t t1066 = GM_LD(uint64_t, (((uint8_t *)&gm_l115) + 8));
                    uint64_t t1067 = gm_l116;
                    {
                        {
                            gm_tl874t2atnlh3 t1068 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1065) + (uintptr_t)t1067 * 24));
                            gm_l117 = t1068;
                            gm_tl874t2atnlh3 t1069 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t1065) + (uintptr_t)t1067 * 24) + 12));
                            gm_l118 = t1069;
                            {
                                void * t1070 = gm_l0;
                                void * t1071 = (void *)(((uint8_t *)t1070) + 264);
                                gm_tl874t2atnlh3 t1072 = gm_l117;
                                gm_tl874t2atnlh3 t1073 = gm_l118;
                                gm_t2p74ki8sl4an t1074;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1074 + 0), t1072);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1074 + 12), t1073);
                                gm_ti4vqlmblhmla t1075;
                                memset(&t1075, 0, sizeof t1075);
                                GM_ST(uint8_t, ((uint8_t *)&t1075 + 0), ((uint8_t)14ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t1075 + 8), t1074);
                                gm_b0_1 t1076 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t1071, &t1075);
                                if (gm_unw.kind) {
                                    goto gm_ll1061;
                                }
                            }
                            goto gm_lb195;
                        }
gm_lb196:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 270, 5);
                    }
gm_lb195:;
                }
gm_lb194:;
                uint64_t t1077 = gm_l116;
                uint64_t t1078 = (uint64_t)((uint64_t)t1077 + (uint64_t)((uint64_t)1ULL));
                gm_l116 = t1078;
            }
        }
        goto gm_ls1079;
gm_ll1061:;
        if (gm_unw.frame == &F.h && gm_unw.label == 21) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb192; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb194; }
        }
        goto gm_lad;
gm_ls1079:;
gm_lb192:;
        void * t1080 = gm_l2;
        gm_b16_8 t1081 = GM_LD(gm_b16_8, (((uint8_t *)t1080) + 3384));
        gm_l119 = t1081;
        gm_l120 = ((uint64_t)0ULL);
    }
    {
        {
            for (;;) {
                uint64_t t1083 = gm_l120;
                uint64_t t1084 = GM_LD(uint64_t, (((uint8_t *)&gm_l119) + 8));
                uint8_t t1085 = (t1083 < t1084);
                if (!t1085) {
                    goto gm_lb197;
                }
                {
                    void * t1086 = GM_LD(void *, ((uint8_t *)&gm_l119));
                    uint64_t t1087 = GM_LD(uint64_t, (((uint8_t *)&gm_l119) + 8));
                    uint64_t t1088 = gm_l120;
                    {
                        {
                            gm_tl874t2atnlh3 t1089 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1086) + (uintptr_t)t1088 * 24));
                            gm_l121 = t1089;
                            gm_tl874t2atnlh3 t1090 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t1086) + (uintptr_t)t1088 * 24) + 12));
                            gm_l122 = t1090;
                            {
                                void * t1091 = gm_l0;
                                void * t1092 = (void *)(((uint8_t *)t1091) + 264);
                                gm_tl874t2atnlh3 t1093 = gm_l121;
                                gm_tl874t2atnlh3 t1094 = gm_l122;
                                gm_t2p74ki8sl4an t1095;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1095 + 0), t1093);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1095 + 12), t1094);
                                gm_ti4vqlmblhmla t1096;
                                memset(&t1096, 0, sizeof t1096);
                                GM_ST(uint8_t, ((uint8_t *)&t1096 + 0), ((uint8_t)15ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t1096 + 8), t1095);
                                gm_b0_1 t1097 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t1092, &t1096);
                                if (gm_unw.kind) {
                                    goto gm_ll1082;
                                }
                            }
                            goto gm_lb200;
                        }
gm_lb201:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 271, 5);
                    }
gm_lb200:;
                }
gm_lb199:;
                uint64_t t1098 = gm_l120;
                uint64_t t1099 = (uint64_t)((uint64_t)t1098 + (uint64_t)((uint64_t)1ULL));
                gm_l120 = t1099;
            }
        }
        goto gm_ls1100;
gm_ll1082:;
        if (gm_unw.frame == &F.h && gm_unw.label == 22) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb197; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb199; }
        }
        goto gm_lad;
gm_ls1100:;
gm_lb197:;
        gm_trqfvmjtt4sij t1101;
        gm_f_list_1aqn740_sso7d0d((void *)&t1101, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l123 = t1101;
        void * t1102 = gm_l0;
        gm_b16_8 t1103 = GM_LD(gm_b16_8, (((uint8_t *)t1102) + 264));
        gm_l124 = t1103;
        gm_l125 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1105 = gm_l125;
                uint64_t t1106 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                uint8_t t1107 = (t1105 < t1106);
                if (!t1107) {
                    goto gm_lb202;
                }
                {
                    void * t1108 = GM_LD(void *, ((uint8_t *)&gm_l124));
                    uint64_t t1109 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                    uint64_t t1110 = gm_l125;
                    {
                        {
                            memmove(((uint8_t *)&F.l126), (((uint8_t *)t1108) + (uintptr_t)t1110 * 88), 88);
                            {
                                {
                                    uint8_t t1111 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1112 = (uint8_t)(t1111 == ((uint8_t)3ULL));
                                    if (!t1112) {
                                        goto gm_lb208;
                                    }
                                    gm_tl874t2atnlh3 t1113 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l127 = t1113;
                                    gm_closure t1114 = gm_l3;
                                    gm_tl874t2atnlh3 t1115 = gm_l127;
                                    gm_closure t1116 = t1114;
                                    gm_node *ccx1117 = t1116.cx;
                                    void * t1118 = t1116.code;
                                    uint8_t t1119;
                                    if (GM_PTR_TAGGED(t1118)) {
                                        t1119 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1118))(GM_CONV(gm_cseahvg8v7p0vs, t1115));
                                    } else {
                                        t1119 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1118)(t1116.env, ccx1117, NULL, t1115);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1119;
                                    goto gm_lb207;
                                }
gm_lb208:;
                                {
                                    uint8_t t1120 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1121 = (uint8_t)(t1120 == ((uint8_t)4ULL));
                                    if (!t1121) {
                                        goto gm_lb209;
                                    }
                                    gm_tl874t2atnlh3 t1122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l128 = t1122;
                                    gm_closure t1123 = gm_l3;
                                    gm_tl874t2atnlh3 t1124 = gm_l128;
                                    gm_closure t1125 = t1123;
                                    gm_node *ccx1126 = t1125.cx;
                                    void * t1127 = t1125.code;
                                    uint8_t t1128;
                                    if (GM_PTR_TAGGED(t1127)) {
                                        t1128 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1127))(GM_CONV(gm_cseahvg8v7p0vs, t1124));
                                    } else {
                                        t1128 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1127)(t1125.env, ccx1126, NULL, t1124);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1128;
                                    goto gm_lb207;
                                }
gm_lb209:;
                                {
                                    uint8_t t1129 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1130 = (uint8_t)(t1129 == ((uint8_t)5ULL));
                                    if (!t1130) {
                                        goto gm_lb210;
                                    }
                                    gm_tl874t2atnlh3 t1131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l129 = t1131;
                                    gm_closure t1132 = gm_l3;
                                    gm_tl874t2atnlh3 t1133 = gm_l129;
                                    gm_closure t1134 = t1132;
                                    gm_node *ccx1135 = t1134.cx;
                                    void * t1136 = t1134.code;
                                    uint8_t t1137;
                                    if (GM_PTR_TAGGED(t1136)) {
                                        t1137 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1136))(GM_CONV(gm_cseahvg8v7p0vs, t1133));
                                    } else {
                                        t1137 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1136)(t1134.env, ccx1135, NULL, t1133);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1137;
                                    goto gm_lb207;
                                }
gm_lb210:;
                                {
                                    uint8_t t1138 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1139 = (uint8_t)(t1138 == ((uint8_t)13ULL));
                                    if (!t1139) {
                                        goto gm_lb211;
                                    }
                                    gm_tl874t2atnlh3 t1140 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l130 = t1140;
                                    gm_closure t1141 = gm_l3;
                                    gm_tl874t2atnlh3 t1142 = gm_l130;
                                    gm_closure t1143 = t1141;
                                    gm_node *ccx1144 = t1143.cx;
                                    void * t1145 = t1143.code;
                                    uint8_t t1146;
                                    if (GM_PTR_TAGGED(t1145)) {
                                        t1146 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1145))(GM_CONV(gm_cseahvg8v7p0vs, t1142));
                                    } else {
                                        t1146 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1145)(t1143.env, ccx1144, NULL, t1142);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1146;
                                    goto gm_lb207;
                                }
gm_lb211:;
                                {
                                    uint8_t t1147 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1148 = (uint8_t)(t1147 == ((uint8_t)14ULL));
                                    if (!t1148) {
                                        goto gm_lb212;
                                    }
                                    gm_tl874t2atnlh3 t1149 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l131 = t1149;
                                    gm_closure t1150 = gm_l3;
                                    gm_tl874t2atnlh3 t1151 = gm_l131;
                                    gm_closure t1152 = t1150;
                                    gm_node *ccx1153 = t1152.cx;
                                    void * t1154 = t1152.code;
                                    uint8_t t1155;
                                    if (GM_PTR_TAGGED(t1154)) {
                                        t1155 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1154))(GM_CONV(gm_cseahvg8v7p0vs, t1151));
                                    } else {
                                        t1155 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1154)(t1152.env, ccx1153, NULL, t1151);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1155;
                                    goto gm_lb207;
                                }
gm_lb212:;
                                {
                                    uint8_t t1156 = GM_LD(uint8_t, (((uint8_t *)&F.l126) + 0));
                                    uint8_t t1157 = (uint8_t)(t1156 == ((uint8_t)15ULL));
                                    if (!t1157) {
                                        goto gm_lb213;
                                    }
                                    gm_tl874t2atnlh3 t1158 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l126) + 8));
                                    gm_l132 = t1158;
                                    gm_closure t1159 = gm_l3;
                                    gm_tl874t2atnlh3 t1160 = gm_l132;
                                    gm_closure t1161 = t1159;
                                    gm_node *ccx1162 = t1161.cx;
                                    void * t1163 = t1161.code;
                                    uint8_t t1164;
                                    if (GM_PTR_TAGGED(t1163)) {
                                        t1164 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1163))(GM_CONV(gm_cseahvg8v7p0vs, t1160));
                                    } else {
                                        t1164 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1163)(t1161.env, ccx1162, NULL, t1160);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll1104;
                                    }
                                    gm_l133 = t1164;
                                    goto gm_lb207;
                                }
gm_lb213:;
                                {
                                    gm_l133 = ((uint8_t)1);
                                    goto gm_lb207;
                                }
gm_lb214:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 274, 17);
                            }
gm_lb207:;
                            uint8_t t1165 = gm_l133;
                            if (t1165) {
                                void * t1166 = (void *)((uint8_t *)&F.l123);
                                gm_b0_1 t1167 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t1166, &(*(gm_ti4vqlmblhmla *)((uint8_t *)&F.l126)));
                                if (gm_unw.kind) {
                                    goto gm_ll1104;
                                }
                            }
                            goto gm_lb205;
                        }
gm_lb206:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 273, 5);
                    }
gm_lb205:;
                }
gm_lb204:;
                uint64_t t1168 = gm_l125;
                uint64_t t1169 = (uint64_t)((uint64_t)t1168 + (uint64_t)((uint64_t)1ULL));
                gm_l125 = t1169;
            }
        }
        goto gm_ls1170;
gm_ll1104:;
        if (gm_unw.frame == &F.h && gm_unw.label == 23) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb202; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb204; }
        }
        goto gm_lad;
gm_ls1170:;
gm_lb202:;
    }
    {
        void * t1171 = gm_l0;
        memmove((((uint8_t *)t1171) + 264), ((uint8_t *)&F.l123), 40);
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
inline __attribute__((aligned(4))) uint8_t gm_f_same_value_7pehjnc(void * a0, void * a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_value_7pehjnc F;
    void * gm_l0; /* c */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* t */
    uint8_t gm_l5; /* plain */
    GM_STACK_CHECK(&F, 225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_l3 = t11;
    void * t12 = gm_l1;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
    gm_l4 = t13;
    void * t14 = gm_l3;
    gm_t88rcucg1b7uk t15 = gm_l4;
    uint8_t t16 = gm_f_is_integer_8d4f9ek(t14, GM_CONV(gm_csguankko4lmhd, t15));
    gm_l5 = t16;
    void * t17 = gm_l3;
    gm_t88rcucg1b7uk t18 = gm_l4;
    gm_f_kind_jcnt4hm((void *)&gm_l6, t17, GM_CONV(gm_csguankko4lmhd, t18));
    {
        {
            {
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)4ULL));
                    if (!t20) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)9ULL));
                    if (!t24) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 490, 5);
    }
gm_lb1:;
    uint8_t t25 = gm_l5;
    if (t25) {
        void * t26 = gm_l1;
        gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
        void * t28 = gm_l2;
        gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 72));
        uint8_t t30 = (!gm_eqff85ac10o3(((uint8_t *)&t27), ((uint8_t *)&t29)));
        gm_l8 = t30;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t31 = gm_l8;
    if (t31) {
        void * t32 = gm_l1;
        void * t33 = gm_l2;
        uint8_t t34 = gm_f_path_eq_l3qbb7v(t32, t33);
        gm_l7 = t34;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t35 = gm_l7;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_use_of_q9agaul(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_use_of_q9agaul F;
    void * gm_l0; /* c */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * gm_l3;
    void * gm_l4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 16);
    gm_tcc1rq4n1avb2 t7 = gm_l1;
    void * t8 = gm_f_get_ptr_1a4voen(t6, t7);
    gm_l3 = t8;
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 345, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l2;
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = (void *)(((uint8_t *)t11) + 16);
        gm_tcc1rq4n1avb2 t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_7s4om10((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t15 + 0), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 40), ((uint8_t)0));
        gm_b0_1 t16 = gm_f_put_he2q4rq((void *)NULL, cx, NULL, t12, t13, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 16);
    gm_tcc1rq4n1avb2 t19 = gm_l1;
    void * t20 = gm_f_get_ptr_1a4voen(t18, t19);
    gm_l4 = t20;
    uint8_t t21 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (!t21) gm_trap("unwrap of null", gm_srco9vbah234t6e, 346, 5);
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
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
inline __attribute__((aligned(4))) void * gm_f_use_of_q9agaul_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_use_of_q9agaul F;
    void * gm_l0; /* c */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * gm_l3;
    void * gm_l4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 16);
    gm_tcc1rq4n1avb2 t7 = gm_l1;
    void * t8 = gm_f_get_ptr_1a4voen(t6, t7);
    gm_l3 = t8;
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 345, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l2;
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = (void *)(((uint8_t *)t11) + 16);
        gm_tcc1rq4n1avb2 t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_7s4om10_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t15 + 0), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 40), ((uint8_t)0));
        gm_b0_1 t16 = gm_f_put_he2q4rq_sso7d0d((void *)NULL, cx, NULL, t12, t13, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 16);
    gm_tcc1rq4n1avb2 t19 = gm_l1;
    void * t20 = gm_f_get_ptr_1a4voen(t18, t19);
    gm_l4 = t20;
    uint8_t t21 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (!t21) gm_trap("unwrap of null", gm_srco9vbah234t6e, 346, 5);
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3) {
    struct gm_fr_visit_unu9ms6 F;
    void * gm_l2; /* e */
    void * gm_l4; /* tys */
    void * gm_l5; /* p */
    uint8_t gm_l6; /* is_const */
    gm_tao63pk3r18v5 gm_l7; /* sl */
    uint8_t gm_l8; /* is_const */
    uint32_t gm_l10; /* g */
    uint32_t gm_l11; /* g */
    uint32_t gm_l12; /* g */
    void * gm_l13; /* b */
    gm_b16_8 gm_l14; /* arms */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l17; /* a */
    gm_trl2khmuphncd gm_l18; /* x */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_tlr9dp305htm7 gm_l21; /* cp */
    void * gm_l22; /* pat */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_tlr9dp305htm7 gm_l26; /* cp */
    void * gm_l27; /* pat */
    gm_t3dcoc7077t1q gm_l28; /* x */
    uint32_t gm_l29; /* l */
    void * gm_l30; /* lhs */
    void * gm_l31; /* rhs */
    uint8_t gm_l32; /* negated */
    gm_tqs5p4n2tq19v gm_l33; /* lb */
    gm_tqs5p4n2tq19v gm_l34; /* rb */
    uint8_t gm_l35; /* b */
    void * gm_l36; /* other */
    gm_ts6oqppjh0ba3 gm_l37; /* op */
    void * gm_l38; /* lhs */
    void * gm_l39; /* rhs */
    GM_STACK_CHECK(&F, 2005u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    {
        void * t62 = F.l0;
        void * t63 = GM_LD(void *, ((uint8_t *)t62));
        void * t64 = (void *)(((uint8_t *)t63) + 8);
        gm_l4 = t64;
        {
            {
                uint32_t t65 = F.l1;
                uint8_t t66 = (!(t65 == ((uint32_t)4294967295ULL)));
                if (!t66) {
                    goto gm_lb2;
                }
                void * t67 = F.l0;
                void * t68 = gm_l2;
                uint8_t t69 = gm_f_is_check_nf6emlf(t67, t68);
                if (!t69) {
                    goto gm_lb2;
                }
                void * t70 = F.l0;
                void * t71 = GM_LD(void *, (((uint8_t *)t70) + 160));
                uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t70) + 160) + 8));
                uint32_t t73 = F.l1;
                if ((uintptr_t)t73 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t73, t72, gm_srco9vbah234t6e, 353, 48);
                GM_ST(uint8_t, (((uint8_t *)t71) + (uintptr_t)t73 * 1), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t74 = gm_l2;
        {
            {
                {
                    uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)24ULL));
                    if (!t76) {
                        goto gm_lb4;
                    }
                    void * t77 = GM_LD(void *, ((((uint8_t *)t74) + 8) + 8));
                    gm_l5 = t77;
                    {
                        {
                            void * t78 = gm_l4;
                            void * t79 = gm_l2;
                            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t79));
                            gm_f_kind_jcnt4hm((void *)&gm_l41, t78, GM_CONV(gm_csguankko4lmhd, t80));
                            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)8ULL));
                            if (!t82) {
                                goto gm_lb6;
                            }
                            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 8));
                            gm_l6 = t83;
                            uint8_t t84 = gm_l6;
                            uint8_t t85 = (uint8_t)!t84;
                            if (t85) {
                                void * t86 = F.l0;
                                uint32_t t87 = F.l1;
                                void * t88 = gm_l5;
                                gm_b0_1 t89 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t86, t87, t88);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)21ULL));
                    if (!t91) {
                        goto gm_lb7;
                    }
                    memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t74) + 8) + 8), 32);
                    {
                        {
                            void * t92 = gm_l4;
                            void * t93 = gm_l2;
                            gm_t88rcucg1b7uk t94 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t93));
                            gm_f_kind_jcnt4hm((void *)&gm_l42, t92, GM_CONV(gm_csguankko4lmhd, t94));
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)10ULL));
                            if (!t96) {
                                goto gm_lb9;
                            }
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 8));
                            gm_l8 = t97;
                            uint8_t t98 = gm_l8;
                            uint8_t t99 = (uint8_t)!t98;
                            if (t99) {
                                void * t100 = F.l0;
                                uint32_t t101 = F.l1;
                                void * t102 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                gm_b0_1 t103 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t100, t101, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb8;
                        }
gm_lb9:;
                    }
gm_lb8:;
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t105 = (uint8_t)(t104 == ((uint8_t)35ULL));
                    if (!t105) {
                        goto gm_lb10;
                    }
                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t74) + 8) + 8), 40);
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
                            if (!t107) {
                                goto gm_lb12;
                            }
                            uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 8));
                            gm_l10 = t108;
                            void * t109 = F.l3;
                            uint32_t t110 = gm_l10;
                            gm_b0_1 t111 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t109, t110);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                    }
gm_lb11:;
                    goto gm_lb3;
                }
gm_lb10:;
            }
            {
                {
                    {
                        {
                            uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)27ULL));
                            if (!t113) {
                                goto gm_lb15;
                            }
                            uint32_t t114 = GM_LD(uint32_t, ((((uint8_t *)t74) + 8) + 8));
                            gm_l11 = t114;
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                            uint8_t t116 = (uint8_t)(t115 == ((uint8_t)28ULL));
                            if (!t116) {
                                goto gm_lb16;
                            }
                            uint32_t t117 = GM_LD(uint32_t, ((((uint8_t *)t74) + 8) + 8));
                            gm_l11 = t117;
                            goto gm_lb14;
                        }
gm_lb16:;
                        goto gm_lb13;
                    }
gm_lb14:;
                    void * t118 = F.l3;
                    uint32_t t119 = gm_l11;
                    gm_b0_1 t120 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t118, t119);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t121 = F.l0;
                    void * t122 = GM_LD(void *, (((uint8_t *)t121) + 120));
                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t121) + 120) + 8));
                    void * t124 = F.l0;
                    void * t125 = GM_LD(void *, ((uint8_t *)t124));
                    uint32_t t126 = gm_l11;
                    uint32_t t127 = gm_f_generic_of_1861hm9(t125, t126);
                    if ((uintptr_t)t127 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t127, t123, gm_srco9vbah234t6e, 364, 13);
                    GM_ST(uint8_t, (((uint8_t *)t122) + (uintptr_t)t127 * 1), ((uint8_t)1));
                    goto gm_lb3;
                }
gm_lb13:;
                {
                    uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t129 = (uint8_t)(t128 == ((uint8_t)47ULL));
                    if (!t129) {
                        goto gm_lb17;
                    }
                    void * t130 = GM_LD(void *, ((((uint8_t *)t74) + 8) + 8));
                    gm_l13 = t130;
                    void * t131 = F.l0;
                    uint32_t t132 = F.l1;
                    void * t133 = gm_l13;
                    gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)t133));
                    gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
                    gm_b0_1 t136 = gm_f_block_stmts_c2nnk6m((void *)NULL, cx, NULL, t131, t132, t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb17:;
                {
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)45ULL));
                    if (!t138) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t139 = GM_LD(gm_b16_8, (((((uint8_t *)t74) + 8) + 8) + 8));
                    gm_l14 = t139;
                    gm_b16_8 t140 = gm_l14;
                    gm_l15 = t140;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t142 = gm_l16;
                            uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t144 = (t142 < t143);
                            if (!t144) {
                                goto gm_lb19;
                            }
                            {
                                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t147 = gm_l16;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l17), (((uint8_t *)t145) + (uintptr_t)t147 * 24), 24);
                                        void * t148 = F.l0;
                                        uint32_t t149 = F.l1;
                                        void * t150 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                        gm_b0_1 t151 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t148, t149, t150);
                                        if (gm_unw.kind) {
                                            goto gm_ll141;
                                        }
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 368, 13);
                                }
gm_lb22:;
                            }
gm_lb21:;
                            uint64_t t152 = gm_l16;
                            uint64_t t153 = (uint64_t)((uint64_t)t152 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t153;
                        }
                    }
                    goto gm_ls154;
gm_ll141:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb19; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb21; }
                    }
                    goto gm_lad;
gm_ls154:;
gm_lb19:;
                    goto gm_lb3;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t155 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t156 = (uint8_t)(t155 == ((uint8_t)48ULL));
                    if (!t156) {
                        goto gm_lb24;
                    }
                    memmove(((uint8_t *)&gm_l18), ((((uint8_t *)t74) + 8) + 8), 32);
                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                    gm_l19 = t157;
                    gm_l20 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t159 = gm_l20;
                            uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint8_t t161 = (t159 < t160);
                            if (!t161) {
                                goto gm_lb25;
                            }
                            {
                                void * t162 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint64_t t164 = gm_l20;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t162) + (uintptr_t)t164 * 24), 24);
                                        {
                                            {
                                                uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                uint8_t t166 = (uint8_t)(t165 == ((uint8_t)1ULL));
                                                if (!t166) {
                                                    goto gm_lb31;
                                                }
                                                void * t167 = GM_LD(void *, (((uint8_t *)&gm_l21) + 8));
                                                gm_l22 = t167;
                                                void * t168 = F.l0;
                                                uint32_t t169 = F.l1;
                                                void * t170 = gm_l22;
                                                gm_b0_1 t171 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t168, t169, t170);
                                                if (gm_unw.kind) {
                                                    goto gm_ll158;
                                                }
                                                goto gm_lb30;
                                            }
gm_lb31:;
                                        }
gm_lb30:;
                                        goto gm_lb28;
                                    }
gm_lb29:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 371, 13);
                                }
gm_lb28:;
                            }
gm_lb27:;
                            uint64_t t172 = gm_l20;
                            uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                            gm_l20 = t173;
                        }
                    }
                    goto gm_ls174;
gm_ll158:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb25; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb27; }
                    }
                    goto gm_lad;
gm_ls174:;
gm_lb25:;
                    goto gm_lb3;
                }
gm_lb24:;
                {
                    uint8_t t175 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)49ULL));
                    if (!t176) {
                        goto gm_lb32;
                    }
                    memmove(((uint8_t *)&F.l23), ((((uint8_t *)t74) + 8) + 8), 40);
                    gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 8));
                    gm_l24 = t177;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t179 = gm_l25;
                            uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t181 = (t179 < t180);
                            if (!t181) {
                                goto gm_lb33;
                            }
                            {
                                void * t182 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t184 = gm_l25;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l26), (((uint8_t *)t182) + (uintptr_t)t184 * 24), 24);
                                        {
                                            {
                                                uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                uint8_t t186 = (uint8_t)(t185 == ((uint8_t)1ULL));
                                                if (!t186) {
                                                    goto gm_lb39;
                                                }
                                                void * t187 = GM_LD(void *, (((uint8_t *)&gm_l26) + 8));
                                                gm_l27 = t187;
                                                void * t188 = F.l0;
                                                uint32_t t189 = F.l1;
                                                void * t190 = gm_l27;
                                                gm_b0_1 t191 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t188, t189, t190);
                                                if (gm_unw.kind) {
                                                    goto gm_ll178;
                                                }
                                                goto gm_lb38;
                                            }
gm_lb39:;
                                        }
gm_lb38:;
                                        goto gm_lb36;
                                    }
gm_lb37:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 376, 13);
                                }
gm_lb36:;
                            }
gm_lb35:;
                            uint64_t t192 = gm_l25;
                            uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t193;
                        }
                    }
                    goto gm_ls194;
gm_ll178:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb33; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb35; }
                    }
                    goto gm_lad;
gm_ls194:;
gm_lb33:;
                    goto gm_lb3;
                }
gm_lb32:;
            }
            {
                {
                    uint8_t t195 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)42ULL));
                    if (!t196) {
                        goto gm_lb40;
                    }
                    memmove(((uint8_t *)&gm_l28), ((((uint8_t *)t74) + 8) + 8), 24);
                    {
                        {
                            uint8_t t197 = (uint8_t)(((((uint8_t *)&gm_l28) + 8))[4] != 0);
                            if (!t197) {
                                goto gm_lb42;
                            }
                            uint32_t t198 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            gm_l29 = t198;
                            void * t199 = F.l0;
                            void * t200 = (void *)(((uint8_t *)t199) + 200);
                            uint32_t t201 = F.l1;
                            uint32_t t202 = gm_l29;
                            gm_tcc1rq4n1avb2 t203;
                            GM_ST(uint32_t, ((uint8_t *)&t203 + 0), t201);
                            GM_ST(uint32_t, ((uint8_t *)&t203 + 4), t202);
                            gm_b0_1 t204 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t200, t203, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb41;
                        }
gm_lb42:;
                    }
gm_lb41:;
                    goto gm_lb3;
                }
gm_lb40:;
                {
                    uint8_t t205 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)44ULL));
                    if (!t206) {
                        goto gm_lb43;
                    }
                    void * t207 = GM_LD(void *, ((((uint8_t *)t74) + 8) + 8));
                    gm_l30 = t207;
                    void * t208 = GM_LD(void *, (((((uint8_t *)t74) + 8) + 8) + 8));
                    gm_l31 = t208;
                    uint8_t t209 = GM_LD(uint8_t, (((((uint8_t *)t74) + 8) + 8) + 16));
                    gm_l32 = t209;
                    void * t210 = gm_l30;
                    gm_tqs5p4n2tq19v t211 = gm_f_bool_lit_q44074e(t210);
                    gm_l33 = t211;
                    void * t212 = gm_l31;
                    gm_tqs5p4n2tq19v t213 = gm_f_bool_lit_q44074e(t212);
                    gm_l34 = t213;
                    {
                        {
                            uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                            if (t214) {
                                goto gm_lb45;
                            }
                            gm_l43 = ((uint8_t)0);
                            goto gm_lb44;
                        }
gm_lb45:;
                        {
                            gm_l43 = ((uint8_t)1);
                            goto gm_lb44;
                        }
gm_lb46:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 384, 17);
                    }
gm_lb44:;
                    uint8_t t215 = gm_l43;
                    {
                        {
                            uint8_t t216 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (t216) {
                                goto gm_lb48;
                            }
                            gm_l44 = ((uint8_t)0);
                            goto gm_lb47;
                        }
gm_lb48:;
                        {
                            gm_l44 = ((uint8_t)1);
                            goto gm_lb47;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 384, 41);
                    }
gm_lb47:;
                    uint8_t t217 = gm_l44;
                    uint8_t t218 = (!(t215 == t217));
                    if (t218) {
                        uint8_t t219 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                        if (t219) {
                            uint8_t t220 = GM_LD(uint8_t, ((uint8_t *)&gm_l33));
                            gm_l35 = t220;
                        } else {
                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (!t221) gm_trap("unwrap of null", gm_srco9vbah234t6e, 385, 28);
                            uint8_t t222 = GM_LD(uint8_t, ((uint8_t *)&gm_l34));
                            gm_l35 = t222;
                        }
                        {
                            {
                                uint8_t t223 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                                if (t223) {
                                    goto gm_lb51;
                                }
                                gm_l45 = ((uint8_t)0);
                                goto gm_lb50;
                            }
gm_lb51:;
                            {
                                gm_l45 = ((uint8_t)1);
                                goto gm_lb50;
                            }
gm_lb52:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 386, 29);
                        }
gm_lb50:;
                        uint8_t t224 = gm_l45;
                        if (t224) {
                            void * t225 = gm_l31;
                            gm_l36 = t225;
                        } else {
                            void * t226 = gm_l30;
                            gm_l36 = t226;
                        }
                        {
                            {
                                {
                                    void * t227 = gm_l4;
                                    void * t228 = gm_l36;
                                    gm_t88rcucg1b7uk t229 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t228));
                                    gm_tlehlk3mrhb8h t230;
                                    gm_f_kind_jcnt4hm((void *)&t230, t227, GM_CONV(gm_csguankko4lmhd, t229));
                                    uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&t230) + 0));
                                    uint8_t t232 = (uint8_t)((t231 == ((uint8_t)4ULL)));
                                    if (!t232) {
                                        goto gm_lb54;
                                    }
                                }
                                void * t233 = gm_l2;
                                gm_tl874t2atnlh3 t234 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t233) + 72));
                                gm_tl874t2atnlh3 t235 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                uint8_t t236 = (!gm_eqff85ac10o3(((uint8_t *)&t234), ((uint8_t *)&t235)));
                                if (!t236) {
                                    goto gm_lb54;
                                }
                                {
                                    void * t237 = F.l0;
                                    void * t238 = (void *)(((uint8_t *)t237) + 264);
                                    void * t239 = gm_l2;
                                    gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t239) + 72));
                                    void * t241 = gm_l36;
                                    gm_tl874t2atnlh3 t242 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t241) + 72));
                                    uint8_t t243 = gm_l35;
                                    uint8_t t244 = gm_l32;
                                    uint8_t t245 = (!(t243 == t244));
                                    gm_tt7dbdq4n1egc t246;
                                    GM_ST(uint8_t, (uint8_t *)&t246 + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t246 + 26, 0);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t246 + 0), t240);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t246 + 12), t242);
                                    GM_ST(uint8_t, ((uint8_t *)&t246 + 24), t245);
                                    gm_ti4vqlmblhmla t247;
                                    memset(&t247, 0, sizeof t247);
                                    GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_tt7dbdq4n1egc, ((uint8_t *)&t247 + 8), t246);
                                    gm_b0_1 t248 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t238, &t247);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb53;
                            }
gm_lb54:;
                        }
gm_lb53:;
                    } else {
                        void * t249 = F.l0;
                        void * t250 = gm_l30;
                        void * t251 = gm_l31;
                        uint8_t t252 = gm_f_same_value_7pehjnc(t249, t250, t251);
                        if (t252) {
                            void * t253 = F.l0;
                            void * t254 = (void *)(((uint8_t *)t253) + 264);
                            void * t255 = gm_l2;
                            gm_tl874t2atnlh3 t256 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t255) + 72));
                            uint8_t t257 = gm_l32;
                            uint8_t t258 = (uint8_t)!t257;
                            gm_toceffb697p0u t259;
                            GM_ST(uint8_t, (uint8_t *)&t259 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t259 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t259 + 0), t256);
                            GM_ST(uint8_t, ((uint8_t *)&t259 + 12), t258);
                            gm_ti4vqlmblhmla t260;
                            memset(&t260, 0, sizeof t260);
                            GM_ST(uint8_t, ((uint8_t *)&t260 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t260 + 8), t259);
                            gm_b0_1 t261 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t254, &t260);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb3;
                }
gm_lb43:;
            }
            {
                {
                    uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t263 = (uint8_t)(t262 == ((uint8_t)31ULL));
                    if (!t263) {
                        goto gm_lb55;
                    }
                    gm_ts6oqppjh0ba3 t264 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t74) + 8) + 8));
                    gm_l37 = t264;
                    void * t265 = GM_LD(void *, (((((uint8_t *)t74) + 8) + 8) + 8));
                    gm_l38 = t265;
                    void * t266 = GM_LD(void *, (((((uint8_t *)t74) + 8) + 8) + 16));
                    gm_l39 = t266;
                    {
                        {
                            gm_ts6oqppjh0ba3 t267 = gm_l37;
                            gm_ts6oqppjh0ba3 t268;
                            GM_ST(uint8_t, (uint8_t *)&t268 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t268 + 0), ((uint8_t)10ULL));
                            gm_ts6oqppjh0ba3 t269;
                            GM_ST(uint8_t, (uint8_t *)&t269 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t270;
                            GM_ST(uint8_t, (uint8_t *)&t270 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t270 + 0), ((uint8_t)12ULL));
                            gm_ts6oqppjh0ba3 t271;
                            GM_ST(uint8_t, (uint8_t *)&t271 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)13ULL));
                            gm_t6htphat2tk14 t272;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 0), t268);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 2), t269);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 4), t270);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 6), t271);
                            uint8_t t273 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 0, ((uint8_t *)&t267))) t273 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 2, ((uint8_t *)&t267))) t273 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 4, ((uint8_t *)&t267))) t273 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 6, ((uint8_t *)&t267))) t273 = 1;
                            uint8_t t274 = (uint8_t)(t273);
                            if (!t274) {
                                goto gm_lb57;
                            }
                            void * t275 = F.l0;
                            void * t276 = gm_l38;
                            void * t277 = gm_l39;
                            uint8_t t278 = gm_f_same_value_7pehjnc(t275, t276, t277);
                            if (!t278) {
                                goto gm_lb57;
                            }
                            void * t279 = F.l0;
                            void * t280 = (void *)(((uint8_t *)t279) + 264);
                            void * t281 = gm_l2;
                            gm_tl874t2atnlh3 t282 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t281) + 72));
                            gm_ts6oqppjh0ba3 t283 = gm_l37;
                            gm_ts6oqppjh0ba3 t284;
                            GM_ST(uint8_t, (uint8_t *)&t284 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t284 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t285;
                            GM_ST(uint8_t, (uint8_t *)&t285 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)13ULL));
                            gm_t9ldr1q5hn9fq t286;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t286 + 0), t284);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t286 + 2), t285);
                            uint8_t t287 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t286) + 0, ((uint8_t *)&t283))) t287 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t286) + 2, ((uint8_t *)&t283))) t287 = 1;
                            uint8_t t288 = (uint8_t)(t287);
                            gm_toceffb697p0u t289;
                            GM_ST(uint8_t, (uint8_t *)&t289 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t289 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t289 + 0), t282);
                            GM_ST(uint8_t, ((uint8_t *)&t289 + 12), t288);
                            gm_ti4vqlmblhmla t290;
                            memset(&t290, 0, sizeof t290);
                            GM_ST(uint8_t, ((uint8_t *)&t290 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t290 + 8), t289);
                            gm_b0_1 t291 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t280, &t290);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                    }
gm_lb56:;
                    goto gm_lb3;
                }
gm_lb55:;
                {
                    goto gm_lb3;
                }
gm_lb58:;
                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 354, 5);
            }
        }
gm_lb3:;
    }
    {
        {
            {
                void * t292 = gm_l2;
                uint8_t t293 = GM_LD(uint8_t, ((((uint8_t *)t292) + 8) + 0));
                uint8_t t294 = (uint8_t)(t293 == ((uint8_t)49ULL));
                if (!t294) {
                    goto gm_lb60;
                }
                memmove(((uint8_t *)&F.l40), ((((uint8_t *)t292) + 8) + 8), 40);
                void * t295 = F.l0;
                uint32_t t296 = F.l1;
                void * t297 = GM_LD(void *, (((uint8_t *)&F.l40) + 24));
                gm_b16_8 t298 = GM_LD(gm_b16_8, ((uint8_t *)t297));
                gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                gm_b0_1 t300 = gm_f_block_stmts_c2nnk6m((void *)NULL, cx, NULL, t295, t296, t299);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb59;
            }
gm_lb60:;
        }
gm_lb59:;
        void * t301 = gm_l2;
        gm_closure t302 = ((gm_closure){(void *)gm_f_fn_aogdn61, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t301, t302);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3) {
    struct gm_fr_visit_unu9ms6 F;
    void * gm_l2; /* e */
    void * gm_l4; /* tys */
    void * gm_l5; /* p */
    uint8_t gm_l6; /* is_const */
    gm_tao63pk3r18v5 gm_l7; /* sl */
    uint8_t gm_l8; /* is_const */
    uint32_t gm_l10; /* g */
    uint32_t gm_l11; /* g */
    uint32_t gm_l12; /* g */
    void * gm_l13; /* b */
    gm_b16_8 gm_l14; /* arms */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l17; /* a */
    gm_trl2khmuphncd gm_l18; /* x */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_tlr9dp305htm7 gm_l21; /* cp */
    void * gm_l22; /* pat */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_tlr9dp305htm7 gm_l26; /* cp */
    void * gm_l27; /* pat */
    gm_t3dcoc7077t1q gm_l28; /* x */
    uint32_t gm_l29; /* l */
    void * gm_l30; /* lhs */
    void * gm_l31; /* rhs */
    uint8_t gm_l32; /* negated */
    gm_tqs5p4n2tq19v gm_l33; /* lb */
    gm_tqs5p4n2tq19v gm_l34; /* rb */
    uint8_t gm_l35; /* b */
    void * gm_l36; /* other */
    gm_ts6oqppjh0ba3 gm_l37; /* op */
    void * gm_l38; /* lhs */
    void * gm_l39; /* rhs */
    GM_STACK_CHECK(&F, 2005u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    {
        void * t62 = F.l0;
        void * t63 = GM_LD(void *, ((uint8_t *)t62));
        void * t64 = (void *)(((uint8_t *)t63) + 8);
        gm_l4 = t64;
        {
            {
                uint32_t t65 = F.l1;
                uint8_t t66 = (!(t65 == ((uint32_t)4294967295ULL)));
                if (!t66) {
                    goto gm_lb2;
                }
                void * t67 = F.l0;
                void * t68 = gm_l2;
                uint8_t t69 = gm_f_is_check_nf6emlf(t67, t68);
                if (!t69) {
                    goto gm_lb2;
                }
                void * t70 = F.l0;
                void * t71 = GM_LD(void *, (((uint8_t *)t70) + 160));
                uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t70) + 160) + 8));
                uint32_t t73 = F.l1;
                if ((uintptr_t)t73 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t73, t72, gm_srco9vbah234t6e, 353, 48);
                GM_ST(uint8_t, (((uint8_t *)t71) + (uintptr_t)t73 * 1), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t74 = gm_l2;
        {
            {
                {
                    uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)24ULL));
                    if (!t76) {
                        goto gm_lb4;
                    }
                    void * t77 = GM_LD(void *, ((((uint8_t *)t74) + 8) + 8));
                    gm_l5 = t77;
                    {
                        {
                            void * t78 = gm_l4;
                            void * t79 = gm_l2;
                            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t79));
                            gm_f_kind_jcnt4hm((void *)&gm_l41, t78, GM_CONV(gm_csguankko4lmhd, t80));
                            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)8ULL));
                            if (!t82) {
                                goto gm_lb6;
                            }
                            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 8));
                            gm_l6 = t83;
                            uint8_t t84 = gm_l6;
                            uint8_t t85 = (uint8_t)!t84;
                            if (t85) {
                                void * t86 = F.l0;
                                uint32_t t87 = F.l1;
                                void * t88 = gm_l5;
                                gm_b0_1 t89 = gm_f_mutate_oi1s4vs_sso7d0d((void *)NULL, cx, NULL, t86, t87, t88);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)21ULL));
                    if (!t91) {
                        goto gm_lb7;
                    }
                    memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t74) + 8) + 8), 32);
                    {
                        {
                            void * t92 = gm_l4;
                            void * t93 = gm_l2;
                            gm_t88rcucg1b7uk t94 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t93));
                            gm_f_kind_jcnt4hm((void *)&gm_l42, t92, GM_CONV(gm_csguankko4lmhd, t94));
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)10ULL));
                            if (!t96) {
                                goto gm_lb9;
                            }
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 8));
                            gm_l8 = t97;
                            uint8_t t98 = gm_l8;
                            uint8_t t99 = (uint8_t)!t98;
                            if (t99) {
                                void * t100 = F.l0;
                                uint32_t t101 = F.l1;
                                void * t102 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                gm_b0_1 t103 = gm_f_mutate_oi1s4vs_sso7d0d((void *)NULL, cx, NULL, t100, t101, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb8;
                        }
gm_lb9:;
                    }
gm_lb8:;
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t105 = (uint8_t)(t104 == ((uint8_t)35ULL));
                    if (!t105) {
                        goto gm_lb10;
                    }
                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t74) + 8) + 8), 40);
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
                            if (!t107) {
                                goto gm_lb12;
                            }
                            uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 8));
                            gm_l10 = t108;
                            void * t109 = F.l3;
                            uint32_t t110 = gm_l10;
                            gm_b0_1 t111 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t109, t110);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                    }
gm_lb11:;
                    goto gm_lb3;
                }
gm_lb10:;
            }
            {
                {
                    {
                        {
                            uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)27ULL));
                            if (!t113) {
                                goto gm_lb15;
                            }
                            uint32_t t114 = GM_LD(uint32_t, ((((uint8_t *)t74) + 8) + 8));
                            gm_l11 = t114;
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                            uint8_t t116 = (uint8_t)(t115 == ((uint8_t)28ULL));
                            if (!t116) {
                                goto gm_lb16;
                            }
                            uint32_t t117 = GM_LD(uint32_t, ((((uint8_t *)t74) + 8) + 8));
                            gm_l11 = t117;
                            goto gm_lb14;
                        }
gm_lb16:;
                        goto gm_lb13;
                    }
gm_lb14:;
                    void * t118 = F.l3;
                    uint32_t t119 = gm_l11;
                    gm_b0_1 t120 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t118, t119);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t121 = F.l0;
                    void * t122 = GM_LD(void *, (((uint8_t *)t121) + 120));
                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t121) + 120) + 8));
                    void * t124 = F.l0;
                    void * t125 = GM_LD(void *, ((uint8_t *)t124));
                    uint32_t t126 = gm_l11;
                    uint32_t t127 = gm_f_generic_of_1861hm9(t125, t126);
                    if ((uintptr_t)t127 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t127, t123, gm_srco9vbah234t6e, 364, 13);
                    GM_ST(uint8_t, (((uint8_t *)t122) + (uintptr_t)t127 * 1), ((uint8_t)1));
                    goto gm_lb3;
                }
gm_lb13:;
                {
                    uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t129 = (uint8_t)(t128 == ((uint8_t)47ULL));
                    if (!t129) {
                        goto gm_lb17;
                    }
                    void * t130 = GM_LD(void *, ((((uint8_t *)t74) + 8) + 8));
                    gm_l13 = t130;
                    void * t131 = F.l0;
                    uint32_t t132 = F.l1;
                    void * t133 = gm_l13;
                    gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)t133));
                    gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
                    gm_b0_1 t136 = gm_f_block_stmts_c2nnk6m_sso7d0d((void *)NULL, cx, NULL, t131, t132, t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb17:;
                {
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)45ULL));
                    if (!t138) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t139 = GM_LD(gm_b16_8, (((((uint8_t *)t74) + 8) + 8) + 8));
                    gm_l14 = t139;
                    gm_b16_8 t140 = gm_l14;
                    gm_l15 = t140;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t142 = gm_l16;
                            uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t144 = (t142 < t143);
                            if (!t144) {
                                goto gm_lb19;
                            }
                            {
                                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t147 = gm_l16;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l17), (((uint8_t *)t145) + (uintptr_t)t147 * 24), 24);
                                        void * t148 = F.l0;
                                        uint32_t t149 = F.l1;
                                        void * t150 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                        gm_b0_1 t151 = gm_f_binds_busqeo0_sso7d0d((void *)NULL, cx, NULL, t148, t149, t150);
                                        if (gm_unw.kind) {
                                            goto gm_ll141;
                                        }
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 368, 13);
                                }
gm_lb22:;
                            }
gm_lb21:;
                            uint64_t t152 = gm_l16;
                            uint64_t t153 = (uint64_t)((uint64_t)t152 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t153;
                        }
                    }
                    goto gm_ls154;
gm_ll141:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb19; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb21; }
                    }
                    goto gm_lad;
gm_ls154:;
gm_lb19:;
                    goto gm_lb3;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t155 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t156 = (uint8_t)(t155 == ((uint8_t)48ULL));
                    if (!t156) {
                        goto gm_lb24;
                    }
                    memmove(((uint8_t *)&gm_l18), ((((uint8_t *)t74) + 8) + 8), 32);
                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                    gm_l19 = t157;
                    gm_l20 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t159 = gm_l20;
                            uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint8_t t161 = (t159 < t160);
                            if (!t161) {
                                goto gm_lb25;
                            }
                            {
                                void * t162 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint64_t t164 = gm_l20;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t162) + (uintptr_t)t164 * 24), 24);
                                        {
                                            {
                                                uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                uint8_t t166 = (uint8_t)(t165 == ((uint8_t)1ULL));
                                                if (!t166) {
                                                    goto gm_lb31;
                                                }
                                                void * t167 = GM_LD(void *, (((uint8_t *)&gm_l21) + 8));
                                                gm_l22 = t167;
                                                void * t168 = F.l0;
                                                uint32_t t169 = F.l1;
                                                void * t170 = gm_l22;
                                                gm_b0_1 t171 = gm_f_binds_busqeo0_sso7d0d((void *)NULL, cx, NULL, t168, t169, t170);
                                                if (gm_unw.kind) {
                                                    goto gm_ll158;
                                                }
                                                goto gm_lb30;
                                            }
gm_lb31:;
                                        }
gm_lb30:;
                                        goto gm_lb28;
                                    }
gm_lb29:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 371, 13);
                                }
gm_lb28:;
                            }
gm_lb27:;
                            uint64_t t172 = gm_l20;
                            uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                            gm_l20 = t173;
                        }
                    }
                    goto gm_ls174;
gm_ll158:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb25; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb27; }
                    }
                    goto gm_lad;
gm_ls174:;
gm_lb25:;
                    goto gm_lb3;
                }
gm_lb24:;
                {
                    uint8_t t175 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)49ULL));
                    if (!t176) {
                        goto gm_lb32;
                    }
                    memmove(((uint8_t *)&F.l23), ((((uint8_t *)t74) + 8) + 8), 40);
                    gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 8));
                    gm_l24 = t177;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t179 = gm_l25;
                            uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t181 = (t179 < t180);
                            if (!t181) {
                                goto gm_lb33;
                            }
                            {
                                void * t182 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t184 = gm_l25;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l26), (((uint8_t *)t182) + (uintptr_t)t184 * 24), 24);
                                        {
                                            {
                                                uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                uint8_t t186 = (uint8_t)(t185 == ((uint8_t)1ULL));
                                                if (!t186) {
                                                    goto gm_lb39;
                                                }
                                                void * t187 = GM_LD(void *, (((uint8_t *)&gm_l26) + 8));
                                                gm_l27 = t187;
                                                void * t188 = F.l0;
                                                uint32_t t189 = F.l1;
                                                void * t190 = gm_l27;
                                                gm_b0_1 t191 = gm_f_binds_busqeo0_sso7d0d((void *)NULL, cx, NULL, t188, t189, t190);
                                                if (gm_unw.kind) {
                                                    goto gm_ll178;
                                                }
                                                goto gm_lb38;
                                            }
gm_lb39:;
                                        }
gm_lb38:;
                                        goto gm_lb36;
                                    }
gm_lb37:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 376, 13);
                                }
gm_lb36:;
                            }
gm_lb35:;
                            uint64_t t192 = gm_l25;
                            uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t193;
                        }
                    }
                    goto gm_ls194;
gm_ll178:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb33; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb35; }
                    }
                    goto gm_lad;
gm_ls194:;
gm_lb33:;
                    goto gm_lb3;
                }
gm_lb32:;
            }
            {
                {
                    uint8_t t195 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)42ULL));
                    if (!t196) {
                        goto gm_lb40;
                    }
                    memmove(((uint8_t *)&gm_l28), ((((uint8_t *)t74) + 8) + 8), 24);
                    {
                        {
                            uint8_t t197 = (uint8_t)(((((uint8_t *)&gm_l28) + 8))[4] != 0);
                            if (!t197) {
                                goto gm_lb42;
                            }
                            uint32_t t198 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            gm_l29 = t198;
                            void * t199 = F.l0;
                            void * t200 = (void *)(((uint8_t *)t199) + 200);
                            uint32_t t201 = F.l1;
                            uint32_t t202 = gm_l29;
                            gm_tcc1rq4n1avb2 t203;
                            GM_ST(uint32_t, ((uint8_t *)&t203 + 0), t201);
                            GM_ST(uint32_t, ((uint8_t *)&t203 + 4), t202);
                            gm_b0_1 t204 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t200, t203, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb41;
                        }
gm_lb42:;
                    }
gm_lb41:;
                    goto gm_lb3;
                }
gm_lb40:;
                {
                    uint8_t t205 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)44ULL));
                    if (!t206) {
                        goto gm_lb43;
                    }
                    void * t207 = GM_LD(void *, ((((uint8_t *)t74) + 8) + 8));
                    gm_l30 = t207;
                    void * t208 = GM_LD(void *, (((((uint8_t *)t74) + 8) + 8) + 8));
                    gm_l31 = t208;
                    uint8_t t209 = GM_LD(uint8_t, (((((uint8_t *)t74) + 8) + 8) + 16));
                    gm_l32 = t209;
                    void * t210 = gm_l30;
                    gm_tqs5p4n2tq19v t211 = gm_f_bool_lit_q44074e(t210);
                    gm_l33 = t211;
                    void * t212 = gm_l31;
                    gm_tqs5p4n2tq19v t213 = gm_f_bool_lit_q44074e(t212);
                    gm_l34 = t213;
                    {
                        {
                            uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                            if (t214) {
                                goto gm_lb45;
                            }
                            gm_l43 = ((uint8_t)0);
                            goto gm_lb44;
                        }
gm_lb45:;
                        {
                            gm_l43 = ((uint8_t)1);
                            goto gm_lb44;
                        }
gm_lb46:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 384, 17);
                    }
gm_lb44:;
                    uint8_t t215 = gm_l43;
                    {
                        {
                            uint8_t t216 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (t216) {
                                goto gm_lb48;
                            }
                            gm_l44 = ((uint8_t)0);
                            goto gm_lb47;
                        }
gm_lb48:;
                        {
                            gm_l44 = ((uint8_t)1);
                            goto gm_lb47;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 384, 41);
                    }
gm_lb47:;
                    uint8_t t217 = gm_l44;
                    uint8_t t218 = (!(t215 == t217));
                    if (t218) {
                        uint8_t t219 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                        if (t219) {
                            uint8_t t220 = GM_LD(uint8_t, ((uint8_t *)&gm_l33));
                            gm_l35 = t220;
                        } else {
                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (!t221) gm_trap("unwrap of null", gm_srco9vbah234t6e, 385, 28);
                            uint8_t t222 = GM_LD(uint8_t, ((uint8_t *)&gm_l34));
                            gm_l35 = t222;
                        }
                        {
                            {
                                uint8_t t223 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                                if (t223) {
                                    goto gm_lb51;
                                }
                                gm_l45 = ((uint8_t)0);
                                goto gm_lb50;
                            }
gm_lb51:;
                            {
                                gm_l45 = ((uint8_t)1);
                                goto gm_lb50;
                            }
gm_lb52:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 386, 29);
                        }
gm_lb50:;
                        uint8_t t224 = gm_l45;
                        if (t224) {
                            void * t225 = gm_l31;
                            gm_l36 = t225;
                        } else {
                            void * t226 = gm_l30;
                            gm_l36 = t226;
                        }
                        {
                            {
                                {
                                    void * t227 = gm_l4;
                                    void * t228 = gm_l36;
                                    gm_t88rcucg1b7uk t229 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t228));
                                    gm_tlehlk3mrhb8h t230;
                                    gm_f_kind_jcnt4hm((void *)&t230, t227, GM_CONV(gm_csguankko4lmhd, t229));
                                    uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&t230) + 0));
                                    uint8_t t232 = (uint8_t)((t231 == ((uint8_t)4ULL)));
                                    if (!t232) {
                                        goto gm_lb54;
                                    }
                                }
                                void * t233 = gm_l2;
                                gm_tl874t2atnlh3 t234 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t233) + 72));
                                gm_tl874t2atnlh3 t235 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                uint8_t t236 = (!gm_eqff85ac10o3(((uint8_t *)&t234), ((uint8_t *)&t235)));
                                if (!t236) {
                                    goto gm_lb54;
                                }
                                {
                                    void * t237 = F.l0;
                                    void * t238 = (void *)(((uint8_t *)t237) + 264);
                                    void * t239 = gm_l2;
                                    gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t239) + 72));
                                    void * t241 = gm_l36;
                                    gm_tl874t2atnlh3 t242 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t241) + 72));
                                    uint8_t t243 = gm_l35;
                                    uint8_t t244 = gm_l32;
                                    uint8_t t245 = (!(t243 == t244));
                                    gm_tt7dbdq4n1egc t246;
                                    GM_ST(uint8_t, (uint8_t *)&t246 + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t246 + 26, 0);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t246 + 0), t240);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t246 + 12), t242);
                                    GM_ST(uint8_t, ((uint8_t *)&t246 + 24), t245);
                                    gm_ti4vqlmblhmla t247;
                                    memset(&t247, 0, sizeof t247);
                                    GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_tt7dbdq4n1egc, ((uint8_t *)&t247 + 8), t246);
                                    gm_b0_1 t248 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t238, &t247);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb53;
                            }
gm_lb54:;
                        }
gm_lb53:;
                    } else {
                        void * t249 = F.l0;
                        void * t250 = gm_l30;
                        void * t251 = gm_l31;
                        uint8_t t252 = gm_f_same_value_7pehjnc(t249, t250, t251);
                        if (t252) {
                            void * t253 = F.l0;
                            void * t254 = (void *)(((uint8_t *)t253) + 264);
                            void * t255 = gm_l2;
                            gm_tl874t2atnlh3 t256 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t255) + 72));
                            uint8_t t257 = gm_l32;
                            uint8_t t258 = (uint8_t)!t257;
                            gm_toceffb697p0u t259;
                            GM_ST(uint8_t, (uint8_t *)&t259 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t259 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t259 + 0), t256);
                            GM_ST(uint8_t, ((uint8_t *)&t259 + 12), t258);
                            gm_ti4vqlmblhmla t260;
                            memset(&t260, 0, sizeof t260);
                            GM_ST(uint8_t, ((uint8_t *)&t260 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t260 + 8), t259);
                            gm_b0_1 t261 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t254, &t260);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb3;
                }
gm_lb43:;
            }
            {
                {
                    uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)t74) + 8) + 0));
                    uint8_t t263 = (uint8_t)(t262 == ((uint8_t)31ULL));
                    if (!t263) {
                        goto gm_lb55;
                    }
                    gm_ts6oqppjh0ba3 t264 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t74) + 8) + 8));
                    gm_l37 = t264;
                    void * t265 = GM_LD(void *, (((((uint8_t *)t74) + 8) + 8) + 8));
                    gm_l38 = t265;
                    void * t266 = GM_LD(void *, (((((uint8_t *)t74) + 8) + 8) + 16));
                    gm_l39 = t266;
                    {
                        {
                            gm_ts6oqppjh0ba3 t267 = gm_l37;
                            gm_ts6oqppjh0ba3 t268;
                            GM_ST(uint8_t, (uint8_t *)&t268 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t268 + 0), ((uint8_t)10ULL));
                            gm_ts6oqppjh0ba3 t269;
                            GM_ST(uint8_t, (uint8_t *)&t269 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t270;
                            GM_ST(uint8_t, (uint8_t *)&t270 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t270 + 0), ((uint8_t)12ULL));
                            gm_ts6oqppjh0ba3 t271;
                            GM_ST(uint8_t, (uint8_t *)&t271 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)13ULL));
                            gm_t6htphat2tk14 t272;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 0), t268);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 2), t269);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 4), t270);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t272 + 6), t271);
                            uint8_t t273 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 0, ((uint8_t *)&t267))) t273 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 2, ((uint8_t *)&t267))) t273 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 4, ((uint8_t *)&t267))) t273 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t272) + 6, ((uint8_t *)&t267))) t273 = 1;
                            uint8_t t274 = (uint8_t)(t273);
                            if (!t274) {
                                goto gm_lb57;
                            }
                            void * t275 = F.l0;
                            void * t276 = gm_l38;
                            void * t277 = gm_l39;
                            uint8_t t278 = gm_f_same_value_7pehjnc(t275, t276, t277);
                            if (!t278) {
                                goto gm_lb57;
                            }
                            void * t279 = F.l0;
                            void * t280 = (void *)(((uint8_t *)t279) + 264);
                            void * t281 = gm_l2;
                            gm_tl874t2atnlh3 t282 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t281) + 72));
                            gm_ts6oqppjh0ba3 t283 = gm_l37;
                            gm_ts6oqppjh0ba3 t284;
                            GM_ST(uint8_t, (uint8_t *)&t284 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t284 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t285;
                            GM_ST(uint8_t, (uint8_t *)&t285 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)13ULL));
                            gm_t9ldr1q5hn9fq t286;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t286 + 0), t284);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t286 + 2), t285);
                            uint8_t t287 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t286) + 0, ((uint8_t *)&t283))) t287 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t286) + 2, ((uint8_t *)&t283))) t287 = 1;
                            uint8_t t288 = (uint8_t)(t287);
                            gm_toceffb697p0u t289;
                            GM_ST(uint8_t, (uint8_t *)&t289 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t289 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t289 + 0), t282);
                            GM_ST(uint8_t, ((uint8_t *)&t289 + 12), t288);
                            gm_ti4vqlmblhmla t290;
                            memset(&t290, 0, sizeof t290);
                            GM_ST(uint8_t, ((uint8_t *)&t290 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t290 + 8), t289);
                            gm_b0_1 t291 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t280, &t290);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                    }
gm_lb56:;
                    goto gm_lb3;
                }
gm_lb55:;
                {
                    goto gm_lb3;
                }
gm_lb58:;
                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 354, 5);
            }
        }
gm_lb3:;
    }
    {
        {
            {
                void * t292 = gm_l2;
                uint8_t t293 = GM_LD(uint8_t, ((((uint8_t *)t292) + 8) + 0));
                uint8_t t294 = (uint8_t)(t293 == ((uint8_t)49ULL));
                if (!t294) {
                    goto gm_lb60;
                }
                memmove(((uint8_t *)&F.l40), ((((uint8_t *)t292) + 8) + 8), 40);
                void * t295 = F.l0;
                uint32_t t296 = F.l1;
                void * t297 = GM_LD(void *, (((uint8_t *)&F.l40) + 24));
                gm_b16_8 t298 = GM_LD(gm_b16_8, ((uint8_t *)t297));
                gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                gm_b0_1 t300 = gm_f_block_stmts_c2nnk6m_sso7d0d((void *)NULL, cx, NULL, t295, t296, t299);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb59;
            }
gm_lb60:;
        }
gm_lb59:;
        void * t301 = gm_l2;
        gm_closure t302 = ((gm_closure){(void *)gm_f_fn_aogdn61, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t301, t302);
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
