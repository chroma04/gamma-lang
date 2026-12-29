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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c4i68jc4bv0_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c50isunhcrj_t;
typedef struct { const void *f0; const void *f1; const void *f2; uint8_t f3[8]; } gm_cjlj93gp0or_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cka88d5t8lu_2_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cka88d5t8lu_3_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cka88d5t8lu_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_crqb3tjd618_t;
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { const void *f0; uint8_t f1[8]; } gm_ctngbflld19_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktnrulhe6rp_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; } gm_t4q2b5ibsrdik;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t a[3]; } gm_tc0nbpdhofi37;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { double f0; uint8_t f1; uint8_t pe[7]; } gm_th2bqc58ss467;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; int32_t v1; } f1; } gm_tsoiri44d0i6q;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
typedef struct gm_cssufuop7ld70p { gm_cs6mnftt383dnt f0; } gm_cssufuop7ld70p;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; uint8_t v1; } f1; } gm_t0tkvhfruj18c;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; int64_t v1; } f1; } gm_t11mbkfrj7jag;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_b16_8 v1; } f1; } gm_t3ujhu6qph7de;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t4q2b5ibsrdik) == 6 && _Alignof(gm_t4q2b5ibsrdik) == 1 && offsetof(gm_t4q2b5ibsrdik, f0) == 0 && offsetof(gm_t4q2b5ibsrdik, f1) == 1 && offsetof(gm_t4q2b5ibsrdik, f2) == 2 && offsetof(gm_t4q2b5ibsrdik, f3) == 3 && offsetof(gm_t4q2b5ibsrdik, f4) == 4 && offsetof(gm_t4q2b5ibsrdik, f5) == 5, "layout of `OpenOptions`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; gm_t88rcucg1b7uk v1; } f1; } gm_t5e6kkuq21nig;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; gm_t3mf58gv9kf3n f3; } gm_t5oniao0al09q;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_b16_8 v1; } f1; } gm_t5uv522f0p612;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
typedef struct { gm_t4ce0jd3tdro4 f0; uint8_t f1; uint8_t pe[7]; } gm_t6ie8iajlnpt1;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; gm_t9qkh0rsooc8d f6; } gm_t6ofeqo2h242p;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; } gm_t724v60om7sh5;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; } gm_t9rbkbpjtolar;
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_ta606rss5bi4r;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tc0nbpdhofi37) == 24 && _Alignof(gm_tc0nbpdhofi37) == 8 && offsetof(gm_tc0nbpdhofi37, a) == 0, "layout of `[3]usize`");
typedef struct { gm_t2lqu8jsj511d f0; uint8_t f1; uint8_t pe[7]; } gm_tc70a9dbbmgkg;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_th2bqc58ss467) == 16 && _Alignof(gm_th2bqc58ss467) == 8 && offsetof(gm_th2bqc58ss467, f0) == 0 && offsetof(gm_th2bqc58ss467, f1) == 8, "layout of `?f64`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t3mf58gv9kf3n f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; } gm_tjt4ka19str13;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tsoiri44d0i6q v1; } f1; } gm_tlmjd3nndlf3r;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_tsoiri44d0i6q f0; uint8_t f1; uint8_t pe[3]; } gm_tqnlpelep1582;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint8_t f3; uint8_t pe[7]; } gm_ts1lka1v5g5ua;
_Static_assert(sizeof(gm_tsoiri44d0i6q) == 8 && _Alignof(gm_tsoiri44d0i6q) == 4 && offsetof(gm_tsoiri44d0i6q, f0) == 0 && offsetof(gm_tsoiri44d0i6q, f1) == 4, "layout of `ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t4ce0jd3tdro4 v0; } f1; } gm_ttiiv5vhiuvvr;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; uint16_t v1; } f1; } gm_tvcqs9u9iqpct;
_Static_assert(sizeof(gm_cssufuop7ld70p) == 16 && _Alignof(gm_cssufuop7ld70p) == 8 && offsetof(gm_cssufuop7ld70p, f0) == 0, "layout of `Trapping`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_th2lqbo77pvsc f1; uint64_t f2; } gm_t04fuf8kbk07t;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t0tkvhfruj18c) == 12 && _Alignof(gm_t0tkvhfruj18c) == 4 && offsetof(gm_t0tkvhfruj18c, f0) == 0 && offsetof(gm_t0tkvhfruj18c, f1) == 4, "layout of `IoError!u8`");
_Static_assert(sizeof(gm_t11mbkfrj7jag) == 16 && _Alignof(gm_t11mbkfrj7jag) == 8 && offsetof(gm_t11mbkfrj7jag, f0) == 0 && offsetof(gm_t11mbkfrj7jag, f1) == 8, "layout of `IoError!i64`");
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t2792tsg5eg72;
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t3ujhu6qph7de) == 24 && _Alignof(gm_t3ujhu6qph7de) == 8 && offsetof(gm_t3ujhu6qph7de, f0) == 0 && offsetof(gm_t3ujhu6qph7de, f1) == 8, "layout of `string!string`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint8_t f3; gm_t9qkh0rsooc8d f4; gm_tqs5p4n2tq19v f5; uint8_t p6[4]; gm_th2lqbo77pvsc f6; gm_ta606rss5bi4r f7; } gm_t4h69vn79cphl;
_Static_assert(sizeof(gm_t5e6kkuq21nig) == 16 && _Alignof(gm_t5e6kkuq21nig) == 8 && offsetof(gm_t5e6kkuq21nig, f0) == 0 && offsetof(gm_t5e6kkuq21nig, f1) == 8, "layout of `ArrayLen`");
_Static_assert(sizeof(gm_t5oniao0al09q) == 48 && _Alignof(gm_t5oniao0al09q) == 8 && offsetof(gm_t5oniao0al09q, f0) == 0 && offsetof(gm_t5oniao0al09q, f1) == 16 && offsetof(gm_t5oniao0al09q, f2) == 24 && offsetof(gm_t5oniao0al09q, f3) == 32, "layout of `Deque(cont(()))`");
_Static_assert(sizeof(gm_t5uv522f0p612) == 24 && _Alignof(gm_t5uv522f0p612) == 8 && offsetof(gm_t5uv522f0p612, f0) == 0 && offsetof(gm_t5uv522f0p612, f1) == 8, "layout of `IoError![]u8`");
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
_Static_assert(sizeof(gm_t6ie8iajlnpt1) == 16 && _Alignof(gm_t6ie8iajlnpt1) == 8 && offsetof(gm_t6ie8iajlnpt1, f0) == 0 && offsetof(gm_t6ie8iajlnpt1, f1) == 8, "layout of `?Duration`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t6ofeqo2h242p) == 7 && _Alignof(gm_t6ofeqo2h242p) == 1 && offsetof(gm_t6ofeqo2h242p, f0) == 0 && offsetof(gm_t6ofeqo2h242p, f1) == 1 && offsetof(gm_t6ofeqo2h242p, f2) == 2 && offsetof(gm_t6ofeqo2h242p, f3) == 3 && offsetof(gm_t6ofeqo2h242p, f4) == 4 && offsetof(gm_t6ofeqo2h242p, f5) == 5 && offsetof(gm_t6ofeqo2h242p, f6) == 6, "layout of `(Command, Command, Command, Command, Command, Command, Command)`");
_Static_assert(sizeof(gm_t724v60om7sh5) == 5 && _Alignof(gm_t724v60om7sh5) == 1 && offsetof(gm_t724v60om7sh5, f0) == 0 && offsetof(gm_t724v60om7sh5, f1) == 1 && offsetof(gm_t724v60om7sh5, f2) == 2 && offsetof(gm_t724v60om7sh5, f3) == 3 && offsetof(gm_t724v60om7sh5, f4) == 4, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t9rbkbpjtolar) == 6 && _Alignof(gm_t9rbkbpjtolar) == 1 && offsetof(gm_t9rbkbpjtolar, f0) == 0 && offsetof(gm_t9rbkbpjtolar, f1) == 1 && offsetof(gm_t9rbkbpjtolar, f2) == 2 && offsetof(gm_t9rbkbpjtolar, f3) == 3 && offsetof(gm_t9rbkbpjtolar, f4) == 4 && offsetof(gm_t9rbkbpjtolar, f5) == 5, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_ta606rss5bi4r) == 64 && _Alignof(gm_ta606rss5bi4r) == 8 && offsetof(gm_ta606rss5bi4r, f0) == 0 && offsetof(gm_ta606rss5bi4r, f1) == 8 && offsetof(gm_ta606rss5bi4r, f2) == 16 && offsetof(gm_ta606rss5bi4r, f3) == 24 && offsetof(gm_ta606rss5bi4r, f4) == 40 && offsetof(gm_ta606rss5bi4r, f5) == 56, "layout of `Target`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tc70a9dbbmgkg) == 24 && _Alignof(gm_tc70a9dbbmgkg) == 8 && offsetof(gm_tc70a9dbbmgkg, f0) == 0 && offsetof(gm_tc70a9dbbmgkg, f1) == 16, "layout of `?(u64, u64)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_ti1pf1a08scv7 f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_ti1pf1a08scv7 f8; } gm_teau2nq25gfno;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
typedef struct { gm_taari1s0m51a7 f0; gm_tqs5p4n2tq19v f1; uint8_t p2[4]; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_th2lqbo77pvsc f4; gm_th2lqbo77pvsc f5; gm_th2lqbo77pvsc f6; gm_th2lqbo77pvsc f7; } gm_ti0g3bmheuq9o;
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tjt4ka19str13) == 48 && _Alignof(gm_tjt4ka19str13) == 8 && offsetof(gm_tjt4ka19str13, f0) == 0 && offsetof(gm_tjt4ka19str13, f1) == 16 && offsetof(gm_tjt4ka19str13, f2) == 24 && offsetof(gm_tjt4ka19str13, f3) == 32 && offsetof(gm_tjt4ka19str13, f4) == 40, "layout of `Arena`");
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tlmjd3nndlf3r) == 12 && _Alignof(gm_tlmjd3nndlf3r) == 4 && offsetof(gm_tlmjd3nndlf3r, f0) == 0 && offsetof(gm_tlmjd3nndlf3r, f1) == 4, "layout of `IoError!ExitStatus`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[5]; gm_trqfvmjtt4sij f3; } gm_tm4vhr17lpr3p;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint64_t f2; void * f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_tc0nbpdhofi37 f7; gm_trqfvmjtt4sij f8; uint8_t f9; uint8_t pe[7]; } gm_tmedovnrnumn6;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_tqnlpelep1582) == 12 && _Alignof(gm_tqnlpelep1582) == 4 && offsetof(gm_tqnlpelep1582, f0) == 0 && offsetof(gm_tqnlpelep1582, f1) == 8, "layout of `?ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tqnlpelep1582 v1; } f1; } gm_tr6norheal11n;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; } gm_tr8dvlu9ik4gj;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts1lka1v5g5ua) == 56 && _Alignof(gm_ts1lka1v5g5ua) == 8 && offsetof(gm_ts1lka1v5g5ua, f0) == 0 && offsetof(gm_ts1lka1v5g5ua, f1) == 16 && offsetof(gm_ts1lka1v5g5ua, f2) == 32 && offsetof(gm_ts1lka1v5g5ua, f3) == 48, "layout of `Toolchain`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttiiv5vhiuvvr v0; double v1; } f1; } gm_tspt3vn9ljcnd;
typedef struct { gm_ts1lka1v5g5ua f0; uint8_t f1; uint8_t pe[7]; } gm_ttfsv7cb524b2;
_Static_assert(sizeof(gm_ttiiv5vhiuvvr) == 16 && _Alignof(gm_ttiiv5vhiuvvr) == 8 && offsetof(gm_ttiiv5vhiuvvr, f0) == 0 && offsetof(gm_ttiiv5vhiuvvr, f1) == 8, "layout of `ParseError`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttiiv5vhiuvvr v0; uint64_t v1; } f1; } gm_tutnubt6u4hoq;
typedef struct { uint8_t f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; uint8_t p3[5]; gm_th2lqbo77pvsc f3; gm_b16_8 f4; } gm_tvcg39brotose;
_Static_assert(sizeof(gm_tvcqs9u9iqpct) == 12 && _Alignof(gm_tvcqs9u9iqpct) == 4 && offsetof(gm_tvcqs9u9iqpct, f0) == 0 && offsetof(gm_tvcqs9u9iqpct, f1) == 4, "layout of `IoError!u16`");
typedef struct { gm_trqfvmjtt4sij f0; void * f1; } gm_tvtvad16a0doj;
_Static_assert(sizeof(gm_t04fuf8kbk07t) == 40 && _Alignof(gm_t04fuf8kbk07t) == 8 && offsetof(gm_t04fuf8kbk07t, f0) == 0 && offsetof(gm_t04fuf8kbk07t, f1) == 8 && offsetof(gm_t04fuf8kbk07t, f2) == 32, "layout of `Hit`");
_Static_assert(sizeof(gm_t2792tsg5eg72) == 64 && _Alignof(gm_t2792tsg5eg72) == 8 && offsetof(gm_t2792tsg5eg72, f0) == 0 && offsetof(gm_t2792tsg5eg72, f1) == 40 && offsetof(gm_t2792tsg5eg72, f2) == 48 && offsetof(gm_t2792tsg5eg72, f3) == 56, "layout of `Diagnostics`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4h69vn79cphl) == 144 && _Alignof(gm_t4h69vn79cphl) == 8 && offsetof(gm_t4h69vn79cphl, f0) == 0 && offsetof(gm_t4h69vn79cphl, f1) == 16 && offsetof(gm_t4h69vn79cphl, f2) == 32 && offsetof(gm_t4h69vn79cphl, f3) == 48 && offsetof(gm_t4h69vn79cphl, f4) == 49 && offsetof(gm_t4h69vn79cphl, f5) == 50 && offsetof(gm_t4h69vn79cphl, f6) == 56 && offsetof(gm_t4h69vn79cphl, f7) == 80, "layout of `Setup`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { gm_tr8dvlu9ik4gj f0; uint8_t f1; uint8_t pe[7]; } gm_tctputthhrk9k;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tvcg39brotose v0; gm_b16_8 v1; } f1; } gm_tdpp5715iet0a;
_Static_assert(sizeof(gm_teau2nq25gfno) == 408 && _Alignof(gm_teau2nq25gfno) == 8 && offsetof(gm_teau2nq25gfno, f0) == 0 && offsetof(gm_teau2nq25gfno, f1) == 40 && offsetof(gm_teau2nq25gfno, f2) == 80 && offsetof(gm_teau2nq25gfno, f3) == 144 && offsetof(gm_teau2nq25gfno, f4) == 184 && offsetof(gm_teau2nq25gfno, f5) == 224 && offsetof(gm_teau2nq25gfno, f6) == 264 && offsetof(gm_teau2nq25gfno, f7) == 304 && offsetof(gm_teau2nq25gfno, f8) == 344, "layout of `Types`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t04fuf8kbk07t v0; gm_b16_8 v1; } f1; } gm_tepv5jklv667k;
typedef struct { gm_t5oniao0al09q f0; gm_tvtvad16a0doj f1; uint64_t f2; uint64_t f3; gm_tc70a9dbbmgkg f4; gm_th2lqbo77pvsc f5; uint64_t f6; } gm_th881cfrl0kco;
_Static_assert(sizeof(gm_ti0g3bmheuq9o) == 152 && _Alignof(gm_ti0g3bmheuq9o) == 8 && offsetof(gm_ti0g3bmheuq9o, f0) == 0 && offsetof(gm_ti0g3bmheuq9o, f1) == 2 && offsetof(gm_ti0g3bmheuq9o, f2) == 8 && offsetof(gm_ti0g3bmheuq9o, f3) == 32 && offsetof(gm_ti0g3bmheuq9o, f4) == 56 && offsetof(gm_ti0g3bmheuq9o, f5) == 80 && offsetof(gm_ti0g3bmheuq9o, f6) == 104 && offsetof(gm_ti0g3bmheuq9o, f7) == 128, "layout of `BuildSettings`");
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tm4vhr17lpr3p) == 48 && _Alignof(gm_tm4vhr17lpr3p) == 8 && offsetof(gm_tm4vhr17lpr3p, f0) == 0 && offsetof(gm_tm4vhr17lpr3p, f1) == 1 && offsetof(gm_tm4vhr17lpr3p, f2) == 2 && offsetof(gm_tm4vhr17lpr3p, f3) == 8, "layout of `Options`");
_Static_assert(sizeof(gm_tmedovnrnumn6) == 232 && _Alignof(gm_tmedovnrnumn6) == 8 && offsetof(gm_tmedovnrnumn6, f0) == 0 && offsetof(gm_tmedovnrnumn6, f1) == 8 && offsetof(gm_tmedovnrnumn6, f2) == 24 && offsetof(gm_tmedovnrnumn6, f3) == 32 && offsetof(gm_tmedovnrnumn6, f4) == 40 && offsetof(gm_tmedovnrnumn6, f5) == 80 && offsetof(gm_tmedovnrnumn6, f6) == 120 && offsetof(gm_tmedovnrnumn6, f7) == 160 && offsetof(gm_tmedovnrnumn6, f8) == 184 && offsetof(gm_tmedovnrnumn6, f9) == 224, "layout of `Lexer`");
typedef struct { gm_ti0g3bmheuq9o f0; uint8_t f1; uint8_t pe[7]; } gm_tmktnt0k5ner6;
typedef struct { void * f0; gm_teau2nq25gfno f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; uint8_t f9; uint8_t p10[7]; gm_trqfvmjtt4sij f10; gm_trqfvmjtt4sij f11; uint8_t f12; uint8_t p13[7]; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; gm_trqfvmjtt4sij f15; gm_trqfvmjtt4sij f16; gm_trqfvmjtt4sij f17; gm_trqfvmjtt4sij f18; gm_trqfvmjtt4sij f19; gm_t9805qtonbsag f20; gm_trqfvmjtt4sij f21; gm_trqfvmjtt4sij f22; gm_trqfvmjtt4sij f23; gm_trqfvmjtt4sij f24; gm_trqfvmjtt4sij f25; gm_trqfvmjtt4sij f26; gm_trqfvmjtt4sij f27; gm_ti1pf1a08scv7 f28; gm_ti1pf1a08scv7 f29; gm_trqfvmjtt4sij f30; uint32_t f31; uint8_t p32[4]; gm_ti1pf1a08scv7 f32; gm_ti1pf1a08scv7 f33; uint8_t f34; uint8_t p35[7]; gm_trqfvmjtt4sij f35; gm_trqfvmjtt4sij f36; gm_trqfvmjtt4sij f37; gm_trqfvmjtt4sij f38; gm_trqfvmjtt4sij f39; gm_trqfvmjtt4sij f40; gm_trqfvmjtt4sij f41; uint64_t f42; gm_trqfvmjtt4sij f43; gm_trqfvmjtt4sij f44; gm_trqfvmjtt4sij f45; uint32_t f46; uint8_t p47[4]; gm_trqfvmjtt4sij f47; uint32_t f48; uint8_t f49; uint8_t p50[3]; gm_trqfvmjtt4sij f50; uint8_t f51; uint8_t p52[7]; gm_trqfvmjtt4sij f52; gm_trqfvmjtt4sij f53; uint32_t f54; gm_t9805qtonbsag f55; uint8_t p56[4]; gm_trqfvmjtt4sij f56; gm_ti1pf1a08scv7 f57; gm_ti1pf1a08scv7 f58; gm_ti1pf1a08scv7 f59; gm_trqfvmjtt4sij f60; uint32_t f61; uint8_t f62; uint8_t p63[3]; void * f63; void * f64; void * f65; void * f66; void * f67; gm_trqfvmjtt4sij f68; gm_trqfvmjtt4sij f69; gm_ti1pf1a08scv7 f70; gm_ti1pf1a08scv7 f71; gm_trqfvmjtt4sij f72; gm_trqfvmjtt4sij f73; gm_ti1pf1a08scv7 f74; gm_ti1pf1a08scv7 f75; gm_trqfvmjtt4sij f76; gm_trqfvmjtt4sij f77; uint64_t f78; gm_ti1pf1a08scv7 f79; gm_trqfvmjtt4sij f80; gm_trqfvmjtt4sij f81; gm_toceffb697p0u f82; gm_trqfvmjtt4sij f83; gm_trqfvmjtt4sij f84; gm_trqfvmjtt4sij f85; gm_trqfvmjtt4sij f86; gm_trqfvmjtt4sij f87; gm_trqfvmjtt4sij f88; gm_ti1pf1a08scv7 f89; gm_ti1pf1a08scv7 f90; gm_ti1pf1a08scv7 f91; } gm_tn2f14g83nujs;
_Static_assert(sizeof(gm_tr6norheal11n) == 16 && _Alignof(gm_tr6norheal11n) == 4 && offsetof(gm_tr6norheal11n, f0) == 0 && offsetof(gm_tr6norheal11n, f1) == 4, "layout of `IoError!?ExitStatus`");
_Static_assert(sizeof(gm_tr8dvlu9ik4gj) == 120 && _Alignof(gm_tr8dvlu9ik4gj) == 8 && offsetof(gm_tr8dvlu9ik4gj, f0) == 0 && offsetof(gm_tr8dvlu9ik4gj, f1) == 40 && offsetof(gm_tr8dvlu9ik4gj, f2) == 80, "layout of `Extras`");
_Static_assert(sizeof(gm_tspt3vn9ljcnd) == 24 && _Alignof(gm_tspt3vn9ljcnd) == 8 && offsetof(gm_tspt3vn9ljcnd, f0) == 0 && offsetof(gm_tspt3vn9ljcnd, f1) == 8, "layout of `ParseError!f64`");
_Static_assert(sizeof(gm_ttfsv7cb524b2) == 64 && _Alignof(gm_ttfsv7cb524b2) == 8 && offsetof(gm_ttfsv7cb524b2, f0) == 0 && offsetof(gm_ttfsv7cb524b2, f1) == 56, "layout of `?Toolchain`");
_Static_assert(sizeof(gm_tutnubt6u4hoq) == 24 && _Alignof(gm_tutnubt6u4hoq) == 8 && offsetof(gm_tutnubt6u4hoq, f0) == 0 && offsetof(gm_tutnubt6u4hoq, f1) == 8, "layout of `ParseError!usize`");
typedef struct { gm_tin97tt4ud0s1 f0; uint8_t f1; uint8_t pe[7]; } gm_tv37d3dpt2opu;
_Static_assert(sizeof(gm_tvcg39brotose) == 48 && _Alignof(gm_tvcg39brotose) == 8 && offsetof(gm_tvcg39brotose, f0) == 0 && offsetof(gm_tvcg39brotose, f1) == 1 && offsetof(gm_tvcg39brotose, f2) == 2 && offsetof(gm_tvcg39brotose, f3) == 8 && offsetof(gm_tvcg39brotose, f4) == 32, "layout of `Options`");
_Static_assert(sizeof(gm_tvtvad16a0doj) == 48 && _Alignof(gm_tvtvad16a0doj) == 8 && offsetof(gm_tvtvad16a0doj, f0) == 0 && offsetof(gm_tvtvad16a0doj, f1) == 40, "layout of `Heap(Sleeper)`");
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t f4; uint8_t p5[6]; gm_trqfvmjtt4sij f5; gm_b16_8 f6; gm_ta606rss5bi4r f7; gm_b16_8 f8; gm_b16_8 f9; gm_b16_8 f10; gm_trqfvmjtt4sij f11; gm_trqfvmjtt4sij f12; gm_trqfvmjtt4sij f13; gm_tf5srh4mp4b3i f14; gm_trqfvmjtt4sij f15; gm_tv37d3dpt2opu f16; void * f17; gm_trqfvmjtt4sij f18; gm_tf5srh4mp4b3i f19; gm_trqfvmjtt4sij f20; gm_trqfvmjtt4sij f21; gm_trqfvmjtt4sij f22; } gm_t2m69r29vghtq;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t f3; gm_t9qkh0rsooc8d f4; uint8_t p5[3]; gm_th2lqbo77pvsc f5; uint8_t f6; uint8_t f7; uint8_t f8; uint8_t p9[5]; gm_b16_8 f9; uint8_t f10; uint8_t f11; uint8_t f12; uint8_t p13[5]; gm_tf5srh4mp4b3i f13; gm_th2lqbo77pvsc f14; uint8_t f15; uint8_t f16; uint8_t p17[6]; uint64_t f17; gm_th2bqc58ss467 f18; uint8_t f19; uint8_t f20; uint8_t p21[6]; gm_th2lqbo77pvsc f21; gm_th2lqbo77pvsc f22; uint8_t f23; uint8_t f24; uint8_t p25[6]; gm_th2lqbo77pvsc f25; uint8_t f26; uint8_t p27[7]; gm_tf5srh4mp4b3i f27; uint8_t f28; uint8_t p29[7]; gm_b16_8 f29; gm_b16_8 f30; gm_tctputthhrk9k f31; gm_th2lqbo77pvsc f32; gm_ta606rss5bi4r f33; gm_ttfsv7cb524b2 f34; gm_th2lqbo77pvsc f35; } gm_t4f862nh4dv5t;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tmktnt0k5ner6 v1; } f1; } gm_t9h00sl1nspi5;
_Static_assert(sizeof(gm_tctputthhrk9k) == 128 && _Alignof(gm_tctputthhrk9k) == 8 && offsetof(gm_tctputthhrk9k, f0) == 0 && offsetof(gm_tctputthhrk9k, f1) == 120, "layout of `?Extras`");
_Static_assert(sizeof(gm_tdpp5715iet0a) == 56 && _Alignof(gm_tdpp5715iet0a) == 8 && offsetof(gm_tdpp5715iet0a, f0) == 0 && offsetof(gm_tdpp5715iet0a, f1) == 8, "layout of `Cli`");
_Static_assert(sizeof(gm_tepv5jklv667k) == 48 && _Alignof(gm_tepv5jklv667k) == 8 && offsetof(gm_tepv5jklv667k, f0) == 0 && offsetof(gm_tepv5jklv667k, f1) == 8, "layout of `Scan`");
_Static_assert(sizeof(gm_th881cfrl0kco) == 168 && _Alignof(gm_th881cfrl0kco) == 8 && offsetof(gm_th881cfrl0kco, f0) == 0 && offsetof(gm_th881cfrl0kco, f1) == 48 && offsetof(gm_th881cfrl0kco, f2) == 96 && offsetof(gm_th881cfrl0kco, f3) == 104 && offsetof(gm_th881cfrl0kco, f4) == 112 && offsetof(gm_th881cfrl0kco, f5) == 136 && offsetof(gm_th881cfrl0kco, f6) == 160, "layout of `Scheduler`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tv37d3dpt2opu f0; gm_tr8dvlu9ik4gj f1; } gm_tljis7hgku5bj;
_Static_assert(sizeof(gm_tmktnt0k5ner6) == 160 && _Alignof(gm_tmktnt0k5ner6) == 8 && offsetof(gm_tmktnt0k5ner6, f0) == 0 && offsetof(gm_tmktnt0k5ner6, f1) == 152, "layout of `?BuildSettings`");
_Static_assert(sizeof(gm_tn2f14g83nujs) == 3696 && _Alignof(gm_tn2f14g83nujs) == 8 && offsetof(gm_tn2f14g83nujs, f0) == 0 && offsetof(gm_tn2f14g83nujs, f1) == 8 && offsetof(gm_tn2f14g83nujs, f2) == 416 && offsetof(gm_tn2f14g83nujs, f3) == 456 && offsetof(gm_tn2f14g83nujs, f4) == 496 && offsetof(gm_tn2f14g83nujs, f5) == 536 && offsetof(gm_tn2f14g83nujs, f6) == 576 && offsetof(gm_tn2f14g83nujs, f7) == 616 && offsetof(gm_tn2f14g83nujs, f8) == 656 && offsetof(gm_tn2f14g83nujs, f9) == 696 && offsetof(gm_tn2f14g83nujs, f10) == 704 && offsetof(gm_tn2f14g83nujs, f11) == 744 && offsetof(gm_tn2f14g83nujs, f12) == 784 && offsetof(gm_tn2f14g83nujs, f13) == 792 && offsetof(gm_tn2f14g83nujs, f14) == 832 && offsetof(gm_tn2f14g83nujs, f15) == 872 && offsetof(gm_tn2f14g83nujs, f16) == 912 && offsetof(gm_tn2f14g83nujs, f17) == 952 && offsetof(gm_tn2f14g83nujs, f18) == 992 && offsetof(gm_tn2f14g83nujs, f19) == 1032 && offsetof(gm_tn2f14g83nujs, f20) == 1072 && offsetof(gm_tn2f14g83nujs, f21) == 1080 && offsetof(gm_tn2f14g83nujs, f22) == 1120 && offsetof(gm_tn2f14g83nujs, f23) == 1160 && offsetof(gm_tn2f14g83nujs, f24) == 1200 && offsetof(gm_tn2f14g83nujs, f25) == 1240 && offsetof(gm_tn2f14g83nujs, f26) == 1280 && offsetof(gm_tn2f14g83nujs, f27) == 1320 && offsetof(gm_tn2f14g83nujs, f28) == 1360 && offsetof(gm_tn2f14g83nujs, f29) == 1424 && offsetof(gm_tn2f14g83nujs, f30) == 1488 && offsetof(gm_tn2f14g83nujs, f31) == 1528 && offsetof(gm_tn2f14g83nujs, f32) == 1536 && offsetof(gm_tn2f14g83nujs, f33) == 1600 && offsetof(gm_tn2f14g83nujs, f34) == 1664 && offsetof(gm_tn2f14g83nujs, f35) == 1672 && offsetof(gm_tn2f14g83nujs, f36) == 1712 && offsetof(gm_tn2f14g83nujs, f37) == 1752 && offsetof(gm_tn2f14g83nujs, f38) == 1792 && offsetof(gm_tn2f14g83nujs, f39) == 1832 && offsetof(gm_tn2f14g83nujs, f40) == 1872 && offsetof(gm_tn2f14g83nujs, f41) == 1912 && offsetof(gm_tn2f14g83nujs, f42) == 1952 && offsetof(gm_tn2f14g83nujs, f43) == 1960 && offsetof(gm_tn2f14g83nujs, f44) == 2000 && offsetof(gm_tn2f14g83nujs, f45) == 2040 && offsetof(gm_tn2f14g83nujs, f46) == 2080 && offsetof(gm_tn2f14g83nujs, f47) == 2088 && offsetof(gm_tn2f14g83nujs, f48) == 2128 && offsetof(gm_tn2f14g83nujs, f49) == 2132 && offsetof(gm_tn2f14g83nujs, f50) == 2136 && offsetof(gm_tn2f14g83nujs, f51) == 2176 && offsetof(gm_tn2f14g83nujs, f52) == 2184 && offsetof(gm_tn2f14g83nujs, f53) == 2224 && offsetof(gm_tn2f14g83nujs, f54) == 2264 && offsetof(gm_tn2f14g83nujs, f55) == 2268 && offsetof(gm_tn2f14g83nujs, f56) == 2280 && offsetof(gm_tn2f14g83nujs, f57) == 2320 && offsetof(gm_tn2f14g83nujs, f58) == 2384 && offsetof(gm_tn2f14g83nujs, f59) == 2448 && offsetof(gm_tn2f14g83nujs, f60) == 2512 && offsetof(gm_tn2f14g83nujs, f61) == 2552 && offsetof(gm_tn2f14g83nujs, f62) == 2556 && offsetof(gm_tn2f14g83nujs, f63) == 2560 && offsetof(gm_tn2f14g83nujs, f64) == 2568 && offsetof(gm_tn2f14g83nujs, f65) == 2576 && offsetof(gm_tn2f14g83nujs, f66) == 2584 && offsetof(gm_tn2f14g83nujs, f67) == 2592 && offsetof(gm_tn2f14g83nujs, f68) == 2600 && offsetof(gm_tn2f14g83nujs, f69) == 2640 && offsetof(gm_tn2f14g83nujs, f70) == 2680 && offsetof(gm_tn2f14g83nujs, f71) == 2744 && offsetof(gm_tn2f14g83nujs, f72) == 2808 && offsetof(gm_tn2f14g83nujs, f73) == 2848 && offsetof(gm_tn2f14g83nujs, f74) == 2888 && offsetof(gm_tn2f14g83nujs, f75) == 2952 && offsetof(gm_tn2f14g83nujs, f76) == 3016 && offsetof(gm_tn2f14g83nujs, f77) == 3056 && offsetof(gm_tn2f14g83nujs, f78) == 3096 && offsetof(gm_tn2f14g83nujs, f79) == 3104 && offsetof(gm_tn2f14g83nujs, f80) == 3168 && offsetof(gm_tn2f14g83nujs, f81) == 3208 && offsetof(gm_tn2f14g83nujs, f82) == 3248 && offsetof(gm_tn2f14g83nujs, f83) == 3264 && offsetof(gm_tn2f14g83nujs, f84) == 3304 && offsetof(gm_tn2f14g83nujs, f85) == 3344 && offsetof(gm_tn2f14g83nujs, f86) == 3384 && offsetof(gm_tn2f14g83nujs, f87) == 3424 && offsetof(gm_tn2f14g83nujs, f88) == 3464 && offsetof(gm_tn2f14g83nujs, f89) == 3504 && offsetof(gm_tn2f14g83nujs, f90) == 3568 && offsetof(gm_tn2f14g83nujs, f91) == 3632, "layout of `Sema`");
_Static_assert(sizeof(gm_tv37d3dpt2opu) == 48 && _Alignof(gm_tv37d3dpt2opu) == 8 && offsetof(gm_tv37d3dpt2opu, f0) == 0 && offsetof(gm_tv37d3dpt2opu, f1) == 40, "layout of `?Resolution`");
_Static_assert(sizeof(gm_t2m69r29vghtq) == 608 && _Alignof(gm_t2m69r29vghtq) == 8 && offsetof(gm_t2m69r29vghtq, f0) == 0 && offsetof(gm_t2m69r29vghtq, f1) == 8 && offsetof(gm_t2m69r29vghtq, f2) == 16 && offsetof(gm_t2m69r29vghtq, f3) == 24 && offsetof(gm_t2m69r29vghtq, f4) == 25 && offsetof(gm_t2m69r29vghtq, f5) == 32 && offsetof(gm_t2m69r29vghtq, f6) == 72 && offsetof(gm_t2m69r29vghtq, f7) == 88 && offsetof(gm_t2m69r29vghtq, f8) == 152 && offsetof(gm_t2m69r29vghtq, f9) == 168 && offsetof(gm_t2m69r29vghtq, f10) == 184 && offsetof(gm_t2m69r29vghtq, f11) == 200 && offsetof(gm_t2m69r29vghtq, f12) == 240 && offsetof(gm_t2m69r29vghtq, f13) == 280 && offsetof(gm_t2m69r29vghtq, f14) == 320 && offsetof(gm_t2m69r29vghtq, f15) == 336 && offsetof(gm_t2m69r29vghtq, f16) == 376 && offsetof(gm_t2m69r29vghtq, f17) == 424 && offsetof(gm_t2m69r29vghtq, f18) == 432 && offsetof(gm_t2m69r29vghtq, f19) == 472 && offsetof(gm_t2m69r29vghtq, f20) == 488 && offsetof(gm_t2m69r29vghtq, f21) == 528 && offsetof(gm_t2m69r29vghtq, f22) == 568, "layout of `Loader`");
_Static_assert(sizeof(gm_t4f862nh4dv5t) == 592 && _Alignof(gm_t4f862nh4dv5t) == 8 && offsetof(gm_t4f862nh4dv5t, f0) == 0 && offsetof(gm_t4f862nh4dv5t, f1) == 1 && offsetof(gm_t4f862nh4dv5t, f2) == 2 && offsetof(gm_t4f862nh4dv5t, f3) == 3 && offsetof(gm_t4f862nh4dv5t, f4) == 4 && offsetof(gm_t4f862nh4dv5t, f5) == 8 && offsetof(gm_t4f862nh4dv5t, f6) == 32 && offsetof(gm_t4f862nh4dv5t, f7) == 33 && offsetof(gm_t4f862nh4dv5t, f8) == 34 && offsetof(gm_t4f862nh4dv5t, f9) == 40 && offsetof(gm_t4f862nh4dv5t, f10) == 56 && offsetof(gm_t4f862nh4dv5t, f11) == 57 && offsetof(gm_t4f862nh4dv5t, f12) == 58 && offsetof(gm_t4f862nh4dv5t, f13) == 64 && offsetof(gm_t4f862nh4dv5t, f14) == 80 && offsetof(gm_t4f862nh4dv5t, f15) == 104 && offsetof(gm_t4f862nh4dv5t, f16) == 105 && offsetof(gm_t4f862nh4dv5t, f17) == 112 && offsetof(gm_t4f862nh4dv5t, f18) == 120 && offsetof(gm_t4f862nh4dv5t, f19) == 136 && offsetof(gm_t4f862nh4dv5t, f20) == 137 && offsetof(gm_t4f862nh4dv5t, f21) == 144 && offsetof(gm_t4f862nh4dv5t, f22) == 168 && offsetof(gm_t4f862nh4dv5t, f23) == 192 && offsetof(gm_t4f862nh4dv5t, f24) == 193 && offsetof(gm_t4f862nh4dv5t, f25) == 200 && offsetof(gm_t4f862nh4dv5t, f26) == 224 && offsetof(gm_t4f862nh4dv5t, f27) == 232 && offsetof(gm_t4f862nh4dv5t, f28) == 248 && offsetof(gm_t4f862nh4dv5t, f29) == 256 && offsetof(gm_t4f862nh4dv5t, f30) == 272 && offsetof(gm_t4f862nh4dv5t, f31) == 288 && offsetof(gm_t4f862nh4dv5t, f32) == 416 && offsetof(gm_t4f862nh4dv5t, f33) == 440 && offsetof(gm_t4f862nh4dv5t, f34) == 504 && offsetof(gm_t4f862nh4dv5t, f35) == 568, "layout of `Options`");
_Static_assert(sizeof(gm_t9h00sl1nspi5) == 168 && _Alignof(gm_t9h00sl1nspi5) == 8 && offsetof(gm_t9h00sl1nspi5, f0) == 0 && offsetof(gm_t9h00sl1nspi5, f1) == 8, "layout of `string!?BuildSettings`");
typedef struct { gm_tljis7hgku5bj f0; uint8_t f1; uint8_t pe[7]; } gm_tdsi8a7qahakk;
_Static_assert(sizeof(gm_tljis7hgku5bj) == 168 && _Alignof(gm_tljis7hgku5bj) == 8 && offsetof(gm_tljis7hgku5bj, f0) == 0 && offsetof(gm_tljis7hgku5bj, f1) == 48, "layout of `Prepared`");
_Static_assert(sizeof(gm_tdsi8a7qahakk) == 176 && _Alignof(gm_tdsi8a7qahakk) == 8 && offsetof(gm_tdsi8a7qahakk, f0) == 0 && offsetof(gm_tdsi8a7qahakk, f1) == 168, "layout of `?Prepared`");
struct gm_fr_allocator_5m783ja {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_apply_build_settings_bc3dtmk {
    gm_frame h;
    gm_ti0g3bmheuq9o l2; /* settings */
    gm_tl572d7579hns ret;
};
struct gm_fr_apply_option_uqodud5 {
    gm_frame h;
    gm_t04fuf8kbk07t l1; /* hit */
    gm_b0_1 ret;
};
struct gm_fr_canonical_0tj02et {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_check_arguments_are_text_r4m8jtj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_check_input_files_sg6pbj1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_close_20rsc8o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_dir_vu0sf8c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_fo4056i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_in_id0ptsn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_listener_2kse3kd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_command_named_i67jehs {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_compiler_main_rh1a7t4 {
    gm_frame h;
    gm_t4f862nh4dv5t l2; /* opts */
    gm_tm4vhr17lpr3p l3; /* lint_opts */
    gm_trqfvmjtt4sij l4; /* files */
    gm_b0_1 ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_cpu_count_0o5882g {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_current_adv06n0 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_current_o6n418e {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_current_pi1jlgk {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_cwd_btqvf7v {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_default_alloc_ebarq44 {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_deinit_1jtfr9i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_ab943ap {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_e8lr7h0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_gvn47sj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deque_cmj5e8j {
    gm_frame h;
    gm_t5oniao0al09q ret;
};
struct gm_fr_diagnostics_n3kkhf4 {
    gm_frame h;
    gm_t2792tsg5eg72 ret;
};
struct gm_fr_empty_slice_1th396a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7gkjmge {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8jt91p4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8t7bd38 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d0qag7q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fklmfmo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_lp6pm8g {
    gm_frame h;
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_exhausted_2k7agpf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_aeki4qe {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_r0oncnm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extras_joquqpb {
    gm_frame h;
    gm_tr8dvlu9ik4gj ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_fill_saajfbg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_teeh1mt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ovslcai {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_format_bveepsl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gl2aoqn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_j0ggm04 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l7u3cq2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t8kjjbp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tt07921 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vucln8v {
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
struct gm_fr_has_errors_if7ai0m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_heap_allocator_gihki37 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_heap_by_ntuk55i {
    gm_frame h;
    gm_tvtvad16a0doj ret;
};
struct gm_fr_help_topic_l4hcqu9 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_install_db2gf1l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_io_result_olh5erq {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_io_unit_ugl1g10 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_io_value_j2n57b1 {
    gm_frame h;
    gm_t11mbkfrj7jag ret;
};
struct gm_fr_is_empty_8l7niee {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kill_mctt2c4 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_lex_dc8mbmf {
    gm_frame h;
    gm_tmedovnrnumn6 l3; /* lx */
    gm_tr8dvlu9ik4gj ret;
};
struct gm_fr_lint_or_fix_2e18k8s {
    gm_frame h;
    gm_t4f862nh4dv5t l1; /* opts */
    gm_t4h69vn79cphl l5; /* setup */
    uint8_t ret;
};
struct gm_fr_list_32t1vti {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7h11c55 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_bvkp9ir {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_lovr05h {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_prbqo9j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_load_program_4cvaa3s {
    gm_frame h;
    gm_t4f862nh4dv5t l1; /* in_opts */
    gm_tjt4ka19str13 l2; /* a */
    gm_tin97tt4ud0s1 l3; /* sm */
    gm_t2792tsg5eg72 l4; /* diags */
    gm_t4f862nh4dv5t l7; /* opts */
    gm_t2m69r29vghtq l9; /* l */
    gm_tn2f14g83nujs l16; /* s */
    uint8_t ret;
    uint8_t w0;
};
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_main_6cov5v1 {
    gm_frame h;
    void * l0; /* p */
    gm_th881cfrl0kco l1; /* sched */
    void * l2;
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_make_dir_4on5hpc {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_new_jr5ejs0 {
    gm_frame h;
    gm_tjt4ka19str13 ret;
};
struct gm_fr_now_6nq37vv {
    gm_frame h;
    gm_t4ce0jd3tdro4 ret;
};
struct gm_fr_options_2r71b7i {
    gm_frame h;
    gm_tm4vhr17lpr3p ret;
};
struct gm_fr_parse_jobs_e7r1uqv {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_parse_timeout_4hlkio8 {
    gm_frame h;
    double ret;
};
struct gm_fr_peer_1fj4p6p {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_prepare_packages_tttjqji {
    gm_frame h;
    gm_t4f862nh4dv5t l1; /* opts */
    gm_tljis7hgku5bj l3; /* p */
    gm_tctputthhrk9k ret;
};
struct gm_fr_process_file_igvmu0h {
    gm_frame h;
    gm_t4f862nh4dv5t l1; /* in_opts */
    gm_t4f862nh4dv5t l3; /* opts */
    gm_tjt4ka19str13 l6; /* a */
    gm_tin97tt4ud0s1 l7; /* sm */
    gm_t2792tsg5eg72 l9; /* diags */
    gm_tr8dvlu9ik4gj l10; /* lexed */
    gm_trqfvmjtt4sij l11; /* out */
    gm_t0tkvhfruj18c ret;
    gm_b0_1 w0;
    gm_t0tkvhfruj18c w1;
};
struct gm_fr_process_files_1slg8oc {
    gm_frame h;
    gm_t4f862nh4dv5t l1; /* opts */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_read_hllrtga {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_read_link_4rorqls {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_read_options_44df0cc {
    gm_frame h;
    gm_t04fuf8kbk07t l6; /* hit */
    uint8_t ret;
};
struct gm_fr_read_qaco1hu {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_recv_ut7g8pa {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_refuse_freestanding_j543r5e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_remove_877c7et {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_remove_dir_nikrk1u {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_rename_022u0pc {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_render_36ljhn0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_run_standalone_command_rnlbo5h {
    gm_frame h;
    gm_tvcg39brotose l5; /* o */
    gm_tvcg39brotose l6; /* ro */
    uint8_t ret;
};
struct gm_fr_scheduler_p4n24jh {
    gm_frame h;
    gm_th881cfrl0kco ret;
};
struct gm_fr_send_lkhjhfp {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_set_mode_26n6nv2 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_set_modified_d6493k4 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_set_timeouts_mhekq64 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_shutdown_vo7ei5n {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_sleep_038rh99 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sleeper_before_1ctd6u3 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_source_map_4v8dg4b {
    gm_frame h;
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_symlink_kiejlmf {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_sync_i42phge {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_system_io_mcjcl9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_system_terminal_4teh9i3 {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_terminal_7f2m58t {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_timeout_ns_khm4a6r {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_truncate_8je6rbq {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_type_of_expr_l8qm9vv {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usage_8jc42fu {
    gm_frame h;
    gm_trqfvmjtt4sij l0; /* out */
    gm_b16_8 ret;
};
struct gm_fr_usage_error_898tao9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_wall_f74djg7 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_write_bh3k012 {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_write_c15v5na {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_pr_main_6cov5v1_21 { gm_node *n; };
gm_b0_1 gm_dt3ip07hju0a_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_b0_1 gm_dt3ip07hju0a_1(void *env, gm_node *cx, gm_node *inst, void * a1, void * a2, gm_b16_8 a3, gm_b16_8 a4);
gm_b0_1 gm_dt3ip07hju0a_2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_b0_1 gm_dt3ip07hju0a_3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_b0_1 gm_dt3ip07hju0a_4(void *env, gm_node *cx, gm_node *inst, void * a1, gm_b16_8 a2);
gm_b0_1 gm_dt3ip07hju0a_5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a1, gm_b16_8 a2);
gm_t3mf58gv9kf3n gm_dt3t1u951rul_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_t3mf58gv9kf3n gm_dt3vv13rje3f_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3vv13rje3f_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_t62ebbi2i5rkd gm_dt48fi57divu_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, const void * a2);
gm_thf5kr0is9u9i gm_dt48fi57divu_1(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_b0_1 gm_dt48fi57divu_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
void gm_dt48fi57divu_3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_tlmjd3nndlf3r gm_dt48fi57divu_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_tr6norheal11n gm_dt48fi57divu_5(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_ttln0d0hd70en gm_dt48fi57divu_6(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_t62ebbi2i5rkd gm_dt8ateehvhnf_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_t4q2b5ibsrdik a2);
gm_b0_1 gm_dt8ateehvhnf_1(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_t62ebbi2i5rkd gm_dt8ateehvhnf_10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
void gm_dt8ateehvhnf_11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_b0_1 gm_dt8ateehvhnf_12(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
void gm_dt8ateehvhnf_13(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_14(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, uint64_t a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_15(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_16(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_17(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_18(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_19(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_20(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, uint32_t a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_21(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, int64_t a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_3(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_thf5kr0is9u9i gm_dt8ateehvhnf_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, int64_t a2, gm_t9qkh0rsooc8d a3);
void gm_dt8ateehvhnf_5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_6(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2);
gm_ttln0d0hd70en gm_dt8ateehvhnf_8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_ttln0d0hd70en gm_dt8ateehvhnf_9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_t3mf58gv9kf3n gm_dtc8vom6of5j_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtc8vom6of5j_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_t62ebbi2i5rkd gm_dtg94u71fodk_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, uint16_t a2);
gm_t62ebbi2i5rkd gm_dtg94u71fodk_1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, uint16_t a2);
gm_thf5kr0is9u9i gm_dtg94u71fodk_10(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_tvcqs9u9iqpct gm_dtg94u71fodk_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_t62ebbi2i5rkd gm_dtg94u71fodk_3(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_thf5kr0is9u9i gm_dtg94u71fodk_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_thf5kr0is9u9i gm_dtg94u71fodk_5(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_b0_1 gm_dtg94u71fodk_6(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_b0_1 gm_dtg94u71fodk_7(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_ttln0d0hd70en gm_dtg94u71fodk_8(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_t9qkh0rsooc8d a2);
gm_ttln0d0hd70en gm_dtg94u71fodk_9(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_t6ie8iajlnpt1 a2, gm_t6ie8iajlnpt1 a3);
gm_thf5kr0is9u9i gm_dtgeou7r8me4_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_t736djc66po0l gm_dtgeou7r8me4_1(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dti89od33hkv_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_t4ce0jd3tdro4 gm_dtiro1akhbi4_0(void *env, gm_node *cx, gm_node *inst);
int64_t gm_dtiro1akhbi4_1(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtiro1akhbi4_2(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a1);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7nse29dnpe(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_accept_t2c3b61(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) uint32_t gm_f_add_pva1tcq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0);
__attribute__((aligned(4))) void gm_f_apply_build_settings_bc3dtmk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_apply_option_uqodud5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t5e6kkuq21nig gm_f_array_length_f852tll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3);
__attribute__((aligned(4))) uint8_t gm_f_build_vkmrjt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_canonical_0tj02et(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_arguments_are_text_r4m8jtj(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_check_const_expr_2ot4q9v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_consts_fsj0q4a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_input_files_sg6pbj1(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_program_rltsqqp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_20rsc8o(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_dir_vu0sf8c(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_fo4056i(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_in_id0ptsn(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_listener_2kse3kd(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) uint8_t gm_f_command_4iublbb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_command_g3pch81(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_command_je557ls(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_command_m3momds(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, const void * a2);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_command_named_i67jehs(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_command_run_06r7r92(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_command_ugm7q4e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_compiler_main_rh1a7t4(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_connect_18ao9uh(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint16_t a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_hook_2qtf05o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_core_root_d5ufjkm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_core_root_d5ufjkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint32_t gm_f_cpu_count_0o5882g(void);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_adv06n0(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_o6n418e(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_cwd_btqvf7v(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_decl_dump_iah0p30_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_default_alloc_ebarq44(void);
inline __attribute__((aligned(4))) void gm_f_deinit_1jtfr9i(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_ab943ap(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_e8lr7h0(void * a0);
__attribute__((aligned(4))) void gm_f_deinit_f4hdl85(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_gvn47sj(void * a0);
__attribute__((aligned(4))) void gm_f_deinit_sejdpqv(void * a0);
__attribute__((aligned(4))) void gm_f_dependency_dir_grk9phj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_deque_cmj5e8j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_dump_file_cno3fos_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_dump_tokens_4c95gl6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7gkjmge(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8jt91p4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8t7bd38(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d0qag7q(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fklmfmo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_entry_lp6pm8g(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_eval_computed_bk58m2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_2k7agpf(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_aeki4qe(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_r0oncnm(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_exit_uv6c4kt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fill_saajfbg(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_find_root_kjnm6hf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bveepsl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gl2aoqn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j0ggm04(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7u3cq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_format_of_nbvl1cj(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8kjjbp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tt07921(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vucln8v(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_rkuh2rm_sb9n84p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_generic_arg_c40ue9u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_heap_allocator_gihki37(void);
inline __attribute__((aligned(4))) void gm_f_heap_by_ntuk55i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_help_topic_l4hcqu9(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_help_topic_l4hcqu9_c(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_host_target_vsu78om(void *gm_out);
inline __attribute__((aligned(4))) void gm_f_install_db2gf1l(void * a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_toe5fmr3vvf4d gm_f_io_error_h43olo2(int64_t a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_io_result_olh5erq(int64_t a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_io_unit_ugl1g10(int64_t a0);
inline __attribute__((aligned(4))) gm_t11mbkfrj7jag gm_f_io_value_j2n57b1(int64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_8l7niee(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_package_command_ufjt5rp(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_join_grbu1ev(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_kill_mctt2c4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_lex_recovering_obo2892_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_lint_or_fix_2e18k8s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_list_32t1vti(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7h11c55_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_bvkp9ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lovr05h(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_list_rules_1ctd9st(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_listen_23m1p5e(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint16_t a2);
__attribute__((aligned(4))) uint8_t gm_f_load_core_du4go5i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_load_modules_2vujekg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_load_package_modules_t4hh6gf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_load_program_4cvaa3s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_load_root_af4ud7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_loader_on0up0a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) gm_tvcqs9u9iqpct gm_f_local_port_193jtvh(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_lstat_jd5lmh6(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_main_6cov5v1(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_make_dir_4on5hpc(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_mode_name_vpt4nrc(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_mode_of_pq04he2(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_new_session_2d945g9(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_new_session_2d945g9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_next_entry_kf6n3ih(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t4ce0jd3tdro4 gm_f_now_6nq37vv(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_open_9t571u6(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_t4q2b5ibsrdik a2);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_open_dir_9arqsml(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_options_2r71b7i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_options_help_tlgad4v(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_park_vgvjsco(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_parse_arg_3o22rma(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_file_70g7vok_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, void * a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_parse_float_17hgksa(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_int_3ce02np(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_int_8aueeu2(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) uint64_t gm_f_parse_jobs_e7r1uqv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_options_9st61k7(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) double gm_f_parse_timeout_4hlkio8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_peer_1fj4p6p(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_prepare_build_b1lg1n1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tqs5p4n2tq19v a1, const void * a2);
__attribute__((aligned(4))) void gm_f_prepare_build_b1lg1n1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tqs5p4n2tq19v a1, const void * a2);
__attribute__((aligned(4))) void gm_f_prepare_packages_tttjqji(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_prepare_packages_tttjqji_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_primer_command_q0uqml8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_t0tkvhfruj18c gm_f_process_file_igvmu0h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_process_files_1slg8oc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_program_dump_1hbikmr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_read_50t8pg9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_hllrtga(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_link_4rorqls(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_read_options_44df0cc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, void * a2, void * a3);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_qaco1hu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_recv_ut7g8pa(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_refuse_freestanding_j543r5e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_877c7et(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_dir_nikrk1u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_rename_022u0pc(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_36ljhn0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_36ljhn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_all_pnh0ufh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_all_pnh0ufh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_notes_df40tjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_ambient_6orl0vo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_declarations_vrpg1fl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_root_settings_cs4jjnk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_run_6mplkoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_run_command_s4fhqaq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_run_dg4eogs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_run_interp_t6l3qao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_run_standalone_command_rnlbo5h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_run_v26is74_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_scan_ll1gqkn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) void gm_f_scheduler_p4n24jh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_seek_3v957i5(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, int64_t a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) void gm_f_sema_r1nlnnm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_send_lkhjhfp(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_mode_26n6nv2(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_modified_d6493k4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, int64_t a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_timeouts_mhekq64(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t6ie8iajlnpt1 a2, gm_t6ie8iajlnpt1 a3);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_shutdown_vo7ei5n(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sleep_038rh99(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_sleep_raw_7hguo7n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_sleeper_before_1ctd6u3(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_source_map_4v8dg4b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_spawn_nlkdv57(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_spawn_raw_2nq9bc4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) uint8_t gm_f_spec_command_r02lu3o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_stat_mk0me92(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4_sso7d0d(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_supervise_hvohndn(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_symlink_kiejlmf(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_sync_i42phge(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_io_mcjcl9m(void);
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_system_terminal_4teh9i3(int32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_7f2m58t(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_timeout_ns_khm4a6r(gm_t6ie8iajlnpt1 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_tir_dump_ppa6e9g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_truncate_8je6rbq(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, uint64_t a2);
__attribute__((aligned(4))) gm_tr6norheal11n gm_f_try_wait_v7n652k(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_of_expr_l8qm9vv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_usage_8jc42fu(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_usage_error_898tao9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_utf8_valid_a8oc1t8(gm_b16_8 a0);
__attribute__((aligned(4))) gm_tlmjd3nndlf3r gm_f_wait_hscs002(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) int64_t gm_f_wall_f74djg7(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_bh3k012(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_c15v5na(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_yield_now_189f1nq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
GM_NOINLINE void gm_pf0nmuupvugn(gm_node *cx, gm_b16_8 a, const char *file, uint32_t line, uint32_t col);
GM_NOINLINE bool gm_pf1m4b8q4e78(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
GM_NOINLINE bool gm_pf454qfrpt6r(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
GM_NOINLINE void gm_pfmaojsuds6a(gm_node *cx, gm_b16_8 a, const char *file, uint32_t line, uint32_t col);
void gm_pt_main_6cov5v1_21(void *req, gm_cont k);
void gm_wb_main_6cov5v1_0_17(gm_fiber *fb);
extern void * gm_x_calloc_2ucrv2u(uint64_t, uint64_t) __asm__(GM_SYM("calloc"));
extern void gm_x_free_evc6tnk(void *) __asm__(GM_SYM("free"));
extern const gm_c4i68jc4bv0_t gm_c4i68jc4bv0[1] __attribute__((aligned(8)));
extern const gm_c50isunhcrj_t gm_c50isunhcrj[1] __attribute__((aligned(8)));
extern const uint8_t gm_c94f17fblj5[1] __attribute__((aligned(1)));
extern const void *const gm_cgd1khc5sal[4] __attribute__((aligned(8)));
extern const uint8_t gm_chtf2n20g83[1] __attribute__((aligned(1)));
extern const gm_cjlj93gp0or_t gm_cjlj93gp0or[1] __attribute__((aligned(8)));
extern const gm_cka88d5t8lu_t gm_cka88d5t8lu[1] __attribute__((aligned(8)));
extern const gm_cka88d5t8lu_2_t gm_cka88d5t8lu_2[1] __attribute__((aligned(8)));
extern const gm_cka88d5t8lu_3_t gm_cka88d5t8lu_3[1] __attribute__((aligned(8)));
extern const gm_crqb3tjd618_t gm_crqb3tjd618[1] __attribute__((aligned(8)));
extern const gm_ctngbflld19_t gm_ctngbflld19[1] __attribute__((aligned(8)));
extern void *const gm_hd3ip07hju0a[];
extern void *const gm_hd3t1u951rul[];
extern void *const gm_hd3vv13rje3f[];
extern void *const gm_hd48fi57divu[];
extern void *const gm_hd8ateehvhnf[];
extern void *const gm_hdc8vom6of5j[];
extern void *const gm_hdg94u71fodk[];
extern void *const gm_hdgeou7r8me4[];
extern void *const gm_hdi89od33hkv[];
extern void *const gm_hdiro1akhbi4[];
extern const gm_ktnrulhe6rp_t gm_ktnrulhe6rp[1] __attribute__((aligned(8)));
extern const uint8_t gm_s06m3met1mb9v[3];
extern const uint8_t gm_s07iqjq52hems[5];
extern const uint8_t gm_s19jg4ct3aq11[6];
extern const uint8_t gm_s1okgcsikv9p1[38];
extern const uint8_t gm_s2gnpj7k4l22n[2];
extern const uint8_t gm_s352761194jbs[9];
extern const uint8_t gm_s3a1oio07ri1p[3];
extern const uint8_t gm_s4chbmodjkinv[7];
extern const uint8_t gm_s5fr2d95c9bu3[4];
extern const uint8_t gm_s5gaofiqkqtj6[6];
extern const uint8_t gm_s5l940r05dqqv[95];
extern const uint8_t gm_s5lnt4i227rfk[34];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s601j8au4fcin[6];
extern const uint8_t gm_s60ne24sg7mat[49];
extern const uint8_t gm_s6rsd5hkg3dmo[6];
extern const uint8_t gm_s7fe51b314hmf[7];
extern const uint8_t gm_s7l9fi1pqlcp5[4];
extern const uint8_t gm_s88makc8ms40g[271];
extern const uint8_t gm_s8rsdirj4dmun[4];
extern const uint8_t gm_s9qbs07c2ca5q[5];
extern const uint8_t gm_s9r64t1166q1f[5];
extern const uint8_t gm_sa7tr9aaspmun[5];
extern const uint8_t gm_saojq2l3thnfg[14];
extern const uint8_t gm_sdjba9ailb8m1[4];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfvbeam2o42hd[38];
extern const uint8_t gm_sh1emun6fmppt[4];
extern const uint8_t gm_sidpdvffdra02[14];
extern const uint8_t gm_sjfs8et3lk0l5[7];
extern const uint8_t gm_skijrg68314qg[9];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_skou19srual26[10];
extern const uint8_t gm_sla3alt5340mf[8];
extern const uint8_t gm_slllafvm0pbeb[6];
extern const uint8_t gm_slrfv83pestqp[31];
extern const uint8_t gm_sn2furlv6e7jl[4];
extern const uint8_t gm_so3hs9kj1bue6[21];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so6kuvn2nvuue[4];
extern const uint8_t gm_soduqpin16t7d[6];
extern const uint8_t gm_soeesub7ccc96[31];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_som446v3b5hhj[176];
extern const uint8_t gm_soo4rtckloi4d[13];
extern const uint8_t gm_soohe0i8iafj3[20];
extern const uint8_t gm_sovg8lhrcqaa0[34];
extern const uint8_t gm_sqefppq1so38u[21];
extern const uint8_t gm_sqfjq2bflaog3[66];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_srbaplcuib5iq[89];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_src947s096ojljr[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcgs96ai7rj93j[];
extern const char gm_srcip69en21ht7v[];
extern const char gm_srcok2brbaepru3[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srculpag43u4cfa[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srfagufvviad7[6];
extern const uint8_t gm_sso5146mra52j[18];
extern const uint8_t gm_stjq3hbrk4g4r[4];
extern const uint8_t gm_stv6f87bn9v0e[7];
extern const uint8_t gm_su5tga7voctrl[7];
extern const uint8_t gm_sv1gci5lo7scg[5];
extern const uint8_t gm_sv1m05cs5u8tg[5];
extern const uint8_t gm_svdcmt7tps0ma[57];
extern const uint8_t gm_svtut88rj5dr8[15];
extern const uint8_t gm_svua787vprkp6[8];
extern const gm_tmpl gm_tplak3m2u7csc51;
extern const gm_tmpl gm_tplbog2sc0rf3ot;
extern const gm_tmpl gm_tplenatqap1hjoj;
extern const gm_tmpl gm_tplgcrr0tu9874k;
extern const gm_tmpl gm_tplnrs6u0h2oc92;
extern const gm_tmpl gm_tplq54tg5m6aueh;
extern const gm_tmpl gm_tplqipe054or34v;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq7nse29dnpe(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_allocator_5m783ja F;
    void * gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)gm_cjlj93gp0or);
    gm_t3mf58gv9kf3n t5;
    GM_ST(void *, ((uint8_t *)&t5 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_canonical_0tj02et(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_canonical_0tj02et F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_canonical((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 60, 70);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t2cmv53p8kr8d t4;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t4 + 0), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_20rsc8o(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_20rsc8o F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_net_close(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_dir_vu0sf8c(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_dir_vu0sf8c F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* d */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_fs_close_dir(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_fo4056i(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_fo4056i F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_fs_close(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_in_id0ptsn(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_in_id0ptsn F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_proc_close_in(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_listener_2kse3kd(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_listener_2kse3kd F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* l */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_net_close(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_gkki4kq F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    GM_STACK_CHECK_SHALLOW(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7 = gm_f_find_nab29co(t5, t6);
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
        gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 113, 50);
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
inline __attribute__((aligned(4))) uint32_t gm_f_cpu_count_0o5882g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cpu_count_0o5882g F;
    GM_STACK_CHECK(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint32_t t2 = gm_cpu_count();
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_adv06n0(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0) {
    struct gm_fr_current_adv06n0 F;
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
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_cwd_btqvf7v(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_cwd_btqvf7v F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_cwd((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_thf5kr0is9u9i t4 = gm_f_io_result_olh5erq(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_default_alloc_ebarq44(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_default_alloc_ebarq44 F;
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_heap_allocator_gihki37());
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
gm_fprop:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_deinit_1jtfr9i(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_1jtfr9i F;
    void * gm_l0; /* h */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)t2);
    gm_f_deinit_e8lr7h0(t3);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_ab943ap(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_ab943ap F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)t2);
    gm_f_deinit_f4hdl85(t3);
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 48);
    gm_f_deinit_1jtfr9i(t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_e8lr7h0(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_e8lr7h0 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)32ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_7gkjmge();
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
inline __attribute__((aligned(4))) void gm_f_deinit_gvn47sj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_gvn47sj F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)16ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) void gm_f_deque_cmj5e8j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_deque_cmj5e8j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d0qag7q();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_src947s096ojljr, 37, 61);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5oniao0al09q *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t5oniao0al09q *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t5oniao0al09q *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t5oniao0al09q *)gm_out) + 32), t4);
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 60, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 40), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 48), ((uint64_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 56), ((uint32_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1th396a F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 184)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7gkjmge(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7gkjmge F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8jt91p4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8jt91p4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8t7bd38(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8t7bd38 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d0qag7q(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d0qag7q F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fklmfmo(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fklmfmo F;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_2k7agpf(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_2k7agpf F;
    gm_t2cmv53p8kr8d gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1okgcsikv9p1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), gm_srcf5u59b6eh8ac, 57, 37);
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_aeki4qe(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_aeki4qe F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_node *pn4 = gm_find(cx, 587034433);
    if (!pn4) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 33, 37);
    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn4->clauses[1])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_r0oncnm(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_r0oncnm F;
    gm_t2cmv53p8kr8d gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sidpdvffdra02));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), gm_srcf5u59b6eh8ac, 42, 37);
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
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_extras_joquqpb F;
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_7h11c55_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_epvducg_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_epvducg_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 40), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 80), t4);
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
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_file_o15fqku F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 115, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fill_saajfbg(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_fill_saajfbg F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_rand_fill((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bveepsl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bveepsl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfvbeam2o42hd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplenatqap1hjoj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gl2aoqn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gl2aoqn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so3hs9kj1bue6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnrs6u0h2oc92), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j0ggm04(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_j0ggm04 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soohe0i8iafj3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqipe054or34v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7u3cq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l7u3cq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sovg8lhrcqaa0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgcrr0tu9874k), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8kjjbp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_t8kjjbp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5lnt4i227rfk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplak3m2u7csc51), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tt07921(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tt07921 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svdcmt7tps0ma));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbog2sc0rf3ot), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vucln8v(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_vucln8v F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soeesub7ccc96));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq54tg5m6aueh), t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 206, 12);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_errors_if7ai0m F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 40));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_heap_allocator_gihki37(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_allocator_gihki37 F;
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = (void *)((uint8_t *)gm_cgd1khc5sal);
    void * t3 = (void *)((uint8_t *)gm_cgd1khc5sal);
    gm_t3mf58gv9kf3n t4;
    GM_ST(void *, ((uint8_t *)&t4 + 0), t2);
    GM_ST(void *, ((uint8_t *)&t4 + 8), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_heap_by_ntuk55i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_heap_by_ntuk55i F;
    void * gm_l0; /* less */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_lovr05h((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t3 = gm_l0;
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tvtvad16a0doj *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_tvtvad16a0doj *)gm_out) + 40), t3);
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
inline __attribute__((aligned(4))) void gm_f_install_db2gf1l(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_install_db2gf1l F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    GM_ST(void *, (((uint8_t *)t2) + 2560), ((void *)gm_f_const_hook_2qtf05o));
    void * t3 = gm_l0;
    GM_ST(void *, (((uint8_t *)t3) + 2568), ((void *)gm_f_array_length_f852tll));
    void * t4 = gm_l0;
    GM_ST(void *, (((uint8_t *)t4) + 2576), ((void *)gm_f_type_of_expr_l8qm9vv));
    void * t5 = gm_l0;
    GM_ST(void *, (((uint8_t *)t5) + 2584), ((void *)gm_f_generic_arg_c40ue9u));
    void * t6 = gm_l0;
    GM_ST(void *, (((uint8_t *)t6) + 2592), ((void *)gm_f_eval_computed_bk58m2t));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_io_result_olh5erq(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_result_olh5erq F;
    int64_t gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((int64_t)0LL));
    if (t3) {
        int64_t t4 = gm_l0;
        if (!((int64_t)(t4) >= 0)) gm_trap("integer conversion out of range", gm_srculpag43u4cfa, 7, 24);
        uint64_t t5 = (uint64_t)t4;
        gm_thf5kr0is9u9i t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        ((uint8_t *)&t6)[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
        F.ret = t6;
        goto gm_fret;
    }
    int64_t t7 = gm_l0;
    gm_toe5fmr3vvf4d t8 = gm_f_io_error_h43olo2(t7);
    gm_thf5kr0is9u9i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    ((uint8_t *)&t9)[0] = 1;
    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t9 + 8), t8);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_io_unit_ugl1g10(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_unit_ugl1g10 F;
    int64_t gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t11mbkfrj7jag gm_l1;
    int64_t t2 = gm_l0;
    gm_t11mbkfrj7jag t3 = gm_f_io_value_j2n57b1(t2);
    gm_l1 = t3;
    uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t4) {
    } else {
        gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l1) + 8));
        gm_ttln0d0hd70en t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        ((uint8_t *)&t6)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t6 + 4), t5);
        F.ret = t6;
        goto gm_fret;
    }
    int64_t t7 = GM_LD(int64_t, (((uint8_t *)&gm_l1) + 8));
    gm_ttln0d0hd70en t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 8, 0);
    ((uint8_t *)&t8)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t8 + 4), GM_ZERO(gm_b0_1));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t11mbkfrj7jag gm_f_io_value_j2n57b1(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_value_j2n57b1 F;
    int64_t gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((int64_t)0LL));
    if (t3) {
        int64_t t4 = gm_l0;
        gm_t11mbkfrj7jag t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
        ((uint8_t *)&t5)[0] = 0;
        GM_ST(int64_t, ((uint8_t *)&t5 + 8), t4);
        F.ret = t5;
        goto gm_fret;
    }
    int64_t t6 = gm_l0;
    gm_toe5fmr3vvf4d t7 = gm_f_io_error_h43olo2(t6);
    gm_t11mbkfrj7jag t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    ((uint8_t *)&t8)[0] = 1;
    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t8 + 8), t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_8l7niee(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_empty_8l7niee F;
    void * gm_l0; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        void * t5 = gm_l0;
        uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 40) + 8));
        uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
        gm_l2 = t7;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l2;
    if (t8) {
        void * t9 = gm_l0;
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 80) + 8));
        uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
        gm_l1 = t11;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t12 = gm_l1;
    F.ret = t12;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_kill_mctt2c4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_kill_mctt2c4 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_proc_kill(t2);
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_lex_dc8mbmf F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        void * t4 = gm_l2;
        gm_tmedovnrnumn6 t5;
        gm_f_new_lexer_dm12g12_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, t2, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t5;
    }
    {
        void * t6 = (void *)((uint8_t *)&F.l3);
        gm_f_run_v26is74_sso7d0d((void *)&(*(gm_tr8dvlu9ik4gj *)gm_out), (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_list_32t1vti(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_32t1vti F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8t7bd38();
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
inline __attribute__((aligned(4))) void gm_f_list_7h11c55_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7h11c55 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fklmfmo();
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
inline __attribute__((aligned(4))) void gm_f_list_bvkp9ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_bvkp9ir F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8jt91p4();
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
inline __attribute__((aligned(4))) void gm_f_list_lovr05h(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lovr05h F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7gkjmge();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_make_dir_4on5hpc(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_make_dir_4on5hpc F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_make_dir((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_jr5ejs0 F;
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcip69en21ht7v, 43, 55);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 0), t3);
    GM_ST(void *, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 16), ((void *)0));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 40), ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) gm_t4ce0jd3tdro4 gm_f_now_6nq37vv(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_now_6nq37vv F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_clock_now();
    gm_t4ce0jd3tdro4 t3;
    GM_ST(uint64_t, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_options_2r71b7i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_options_2r71b7i F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_32t1vti((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tm4vhr17lpr3p *)gm_out) + 3, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tm4vhr17lpr3p *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tm4vhr17lpr3p *)gm_out) + 0), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tm4vhr17lpr3p *)gm_out) + 1), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tm4vhr17lpr3p *)gm_out) + 2), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tm4vhr17lpr3p *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_peer_1fj4p6p(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_peer_1fj4p6p F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_net_peer(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_hllrtga(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_read_hllrtga F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_read(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_link_4rorqls(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_read_link_4rorqls F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_read_link((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_qaco1hu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_read_qaco1hu F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_sys_read((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_thf5kr0is9u9i t4 = gm_f_io_result_olh5erq(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_recv_ut7g8pa(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_recv_ut7g8pa F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_net_recv(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_refuse_freestanding_j543r5e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_refuse_freestanding_j543r5e F;
    void * gm_l0; /* opts */
    gm_b16_8 gm_l1; /* command */
    GM_STACK_CHECK(&F, 83u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((((uint8_t *)t2) + 440) + 24));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_soo4rtckloi4d));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    uint8_t t5 = (!gm_eq0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t4)));
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t6 = gm_l1;
    if (gm_pf454qfrpt6r(cx, gm_svtut88rj5dr8, 14, gm_srcok2brbaepru3, 43, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t6)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8), gm_srcok2brbaepru3, 43, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_s88makc8ms40g, 270, gm_srcok2brbaepru3, 43, 5)) {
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_877c7et(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_remove_877c7et F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_remove((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_dir_nikrk1u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_remove_dir_nikrk1u F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_remove_dir((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_rename_022u0pc(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_rename_022u0pc F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* from */
    gm_b16_8 gm_l2; /* to */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_rename((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_36ljhn0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_render_36ljhn0 F;
    void * gm_l0; /* sm */
    void * gm_l1; /* diags */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_t9qkh0rsooc8d t4 = gm_l2;
    gm_b0_1 t5 = gm_f_render_all_pnh0ufh((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_36ljhn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_render_36ljhn0 F;
    void * gm_l0; /* sm */
    void * gm_l1; /* diags */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_t9qkh0rsooc8d t4 = gm_l2;
    gm_b0_1 t5 = gm_f_render_all_pnh0ufh_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_scheduler_p4n24jh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_scheduler_p4n24jh F;
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5oniao0al09q t2;
    gm_f_deque_cmj5e8j((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tvtvad16a0doj t3;
    gm_f_heap_by_ntuk55i((void *)&t3, (void *)NULL, cx, NULL, ((void *)gm_f_sleeper_before_1ctd6u3));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tc70a9dbbmgkg t4;
    memset(&t4, 0, sizeof t4);
    gm_th2lqbo77pvsc t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(gm_t5oniao0al09q, ((uint8_t *)&(*(gm_th881cfrl0kco *)gm_out) + 0), t2);
    GM_ST(gm_tvtvad16a0doj, ((uint8_t *)&(*(gm_th881cfrl0kco *)gm_out) + 48), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_th881cfrl0kco *)gm_out) + 96), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_th881cfrl0kco *)gm_out) + 104), ((uint64_t)0ULL));
    GM_ST(gm_tc70a9dbbmgkg, ((uint8_t *)&(*(gm_th881cfrl0kco *)gm_out) + 112), t4);
    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_th881cfrl0kco *)gm_out) + 136), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_th881cfrl0kco *)gm_out) + 160), ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_send_lkhjhfp(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_send_lkhjhfp F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_b16_8 gm_l2; /* bytes */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_net_send(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_mode_26n6nv2(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_set_mode_26n6nv2 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    uint32_t gm_l2; /* mode */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    uint32_t t3 = gm_l2;
    int64_t t4 = gm_fs_set_mode((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), t3);
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_modified_d6493k4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, int64_t a2) {
    struct gm_fr_set_modified_d6493k4 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    int64_t gm_l2; /* ns */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_l2;
    int64_t t4 = gm_fs_set_modified((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), t3);
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_timeouts_mhekq64(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t6ie8iajlnpt1 a2, gm_t6ie8iajlnpt1 a3) {
    struct gm_fr_set_timeouts_mhekq64 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_t6ie8iajlnpt1 gm_l2; /* recv */
    gm_t6ie8iajlnpt1 gm_l3; /* send */
    GM_STACK_CHECK(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_t6ie8iajlnpt1 t3 = gm_l2;
    uint64_t t4 = gm_f_timeout_ns_khm4a6r(t3);
    gm_t6ie8iajlnpt1 t5 = gm_l3;
    uint64_t t6 = gm_f_timeout_ns_khm4a6r(t5);
    int64_t t7 = gm_net_set_timeouts(t2, t4, t6);
    gm_ttln0d0hd70en t8 = gm_f_io_unit_ugl1g10(t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_shutdown_vo7ei5n(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_shutdown_vo7ei5n F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_t9qkh0rsooc8d gm_l2; /* how */
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_t9qkh0rsooc8d t3 = gm_l2;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)&t3));
    uint32_t t5 = (uint32_t)t4;
    int64_t t6 = gm_net_shutdown(t2, t5);
    gm_ttln0d0hd70en t7 = gm_f_io_unit_ugl1g10(t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sleep_038rh99(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_sleep_038rh99 F;
    gm_b0_1 gm_l0; /* self */
    gm_t4ce0jd3tdro4 gm_l1; /* d */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    gm_clock_sleep(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_sleeper_before_1ctd6u3(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sleeper_before_1ctd6u3 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)t2));
    void * t4 = gm_l1;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)t4));
    uint8_t t6 = ((t3 == t5));
    if (t6) {
        void * t7 = gm_l0;
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        void * t9 = gm_l1;
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
        uint8_t t11 = (t8 < t10);
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)t12));
    void * t14 = gm_l1;
    uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)t14));
    uint8_t t16 = (t13 < t15);
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_source_map_4v8dg4b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_source_map_4v8dg4b F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_bvkp9ir_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_symlink_kiejlmf(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_symlink_kiejlmf F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* target */
    gm_b16_8 gm_l2; /* path */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_symlink((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_sync_i42phge(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_sync_i42phge F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_fs_sync(t2);
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_io_mcjcl9m(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_system_io_mcjcl9m F;
    GM_STACK_CHECK_SHALLOW(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_system_terminal_4teh9i3(int32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_system_terminal_4teh9i3 F;
    int32_t gm_l0; /* fd */
    int64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int32_t t2 = gm_l0;
    int64_t t3 = gm_term_size(t2);
    gm_l1 = t3;
    int64_t t4 = gm_l1;
    uint8_t t5 = (t4 < ((int64_t)0LL));
    if (t5) {
        gm_t736djc66po0l t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    int64_t t7 = gm_l1;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)32ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "i64", gm_srculpag43u4cfa, 48, 24);
    int64_t t9 = (int64_t)(t7 >> (int)n8);
    uint32_t t10 = (uint32_t)t9;
    int64_t t11 = gm_l1;
    int64_t t12 = (int64_t)(t11 & ((int64_t)4294967295LL));
    uint32_t t13 = (uint32_t)t12;
    gm_tcc1rq4n1avb2 t14;
    GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t10);
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
    gm_t736djc66po0l t15;
    GM_ST(uint8_t, (uint8_t *)&t15 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 10, 0);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t15), t14);
    ((uint8_t *)&t15)[8] = 1;
    F.ret = t15;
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
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_7f2m58t(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_terminal_7f2m58t F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t736djc66po0l t2 = gm_f_system_terminal_4teh9i3(((int32_t)0LL));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_timeout_ns_khm4a6r(gm_t6ie8iajlnpt1 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_timeout_ns_khm4a6r F;
    gm_t6ie8iajlnpt1 gm_l0; /* d */
    gm_t4ce0jd3tdro4 gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l0))[8] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_t4ce0jd3tdro4 t5 = GM_LD(gm_t4ce0jd3tdro4, ((uint8_t *)&gm_l0));
            gm_l1 = t5;
            uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
            uint64_t t7 = (t6 > ((uint64_t)1ULL) ? t6 : ((uint64_t)1ULL));
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = ((uint64_t)0ULL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_truncate_8je6rbq(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, uint64_t a2) {
    struct gm_fr_truncate_8je6rbq F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    uint64_t gm_l2; /* size */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    uint64_t t3 = gm_l2;
    int64_t t4 = gm_fs_truncate(t2, t3);
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_of_expr_l8qm9vv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_type_of_expr_l8qm9vv F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    void * gm_l3; /* ex */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l4;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    uint8_t t7 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t7) {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t8;
    } else {
        void * t9 = gm_l0;
        void * t10 = (void *)(((uint8_t *)t9) + 8);
        gm_t88rcucg1b7uk t11 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l3;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_usage_8jc42fu(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_usage_8jc42fu F;
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l0 = t2;
    void * t3 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)gm_ctngbflld19));
    gm_b0_1 t5 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l0);
    gm_b0_1 t7 = gm_f_options_help_tlgad4v((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)gm_c50isunhcrj));
    gm_b0_1 t10 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l0));
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
    F.ret = t12;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_usage_error_898tao9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_usage_error_898tao9 F;
    gm_b16_8 gm_l0; /* message */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcgs96ai7rj93j, 413, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t2) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), gm_srcgs96ai7rj93j, 413, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_s60ne24sg7mat, 48, gm_srcgs96ai7rj93j, 413, 5)) {
        goto gm_lad;
    }
    gm_node *pn3 = gm_find(cx, 621690230);
    if (!pn3) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 414, 5);
    if (pn3->kind == GM_NATIVE) {
        gm_unw.code = (uint8_t)((uint8_t)2ULL);
        gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
        goto gm_lad;
    } else {
        ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn3->clauses[2])(pn3->env, pn3->hctx, pn3, ((uint8_t)2ULL));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_wall_f74djg7(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_wall_f74djg7 F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t t2 = gm_clock_wall();
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_bh3k012(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_write_bh3k012 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    gm_b16_8 gm_l2; /* bytes */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_write(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_c15v5na(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_write_c15v5na F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    gm_b16_8 gm_l2; /* bytes */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_proc_write_in(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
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
gm_b0_1 gm_dt3ip07hju0a_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_yield_now_189f1nq(NULL, cx, inst, GM_LD(void *, env), a1); }
gm_b0_1 gm_dt3ip07hju0a_1(void *env, gm_node *cx, gm_node *inst, void * a1, void * a2, gm_b16_8 a3, gm_b16_8 a4) { return gm_f_spawn_raw_2nq9bc4(NULL, cx, inst, GM_LD(void *, env), a1, a2, a3, a4); }
gm_b0_1 gm_dt3ip07hju0a_2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_exit_uv6c4kt(NULL, cx, inst, GM_LD(void *, env), a1); }
gm_b0_1 gm_dt3ip07hju0a_3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_join_grbu1ev(NULL, cx, inst, GM_LD(void *, env), a1); }
gm_b0_1 gm_dt3ip07hju0a_4(void *env, gm_node *cx, gm_node *inst, void * a1, gm_b16_8 a2) { return gm_f_park_vgvjsco(NULL, cx, inst, GM_LD(void *, env), a1, a2); }
gm_b0_1 gm_dt3ip07hju0a_5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a1, gm_b16_8 a2) { return gm_f_sleep_raw_7hguo7n(NULL, cx, inst, GM_LD(void *, env), a1, a2); }
gm_t3mf58gv9kf3n gm_dt3t1u951rul_0(void *env, gm_node *cx, gm_node *inst) { return gm_f_current_pi1jlgk(NULL, cx, inst, GM_LD(gm_t3mf58gv9kf3n, env)); }
gm_b0_1 gm_dt3t1u951rul_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2) { return gm_f_exhausted_aeki4qe(NULL, cx, inst, GM_LD(gm_t3mf58gv9kf3n, env), a1, a2); }
gm_t3mf58gv9kf3n gm_dt3vv13rje3f_0(void *env, gm_node *cx, gm_node *inst) { return gm_f_current_o6n418e(NULL, cx, inst, GM_LD(gm_t2cmv53p8kr8d, env)); }
gm_b0_1 gm_dt3vv13rje3f_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2) { return gm_f_exhausted_r0oncnm(NULL, cx, inst, GM_LD(gm_t2cmv53p8kr8d, env), a1, a2); }
gm_t62ebbi2i5rkd gm_dt48fi57divu_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, const void * a2) { return gm_f_spawn_nlkdv57(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_thf5kr0is9u9i gm_dt48fi57divu_1(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { return gm_f_write_c15v5na(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_b0_1 gm_dt48fi57divu_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_close_in_id0ptsn(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
void gm_dt48fi57divu_3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { gm_f_read_50t8pg9(gm_out, NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_tlmjd3nndlf3r gm_dt48fi57divu_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_wait_hscs002(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_tr6norheal11n gm_dt48fi57divu_5(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_try_wait_v7n652k(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_ttln0d0hd70en gm_dt48fi57divu_6(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_kill_mctt2c4(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_t62ebbi2i5rkd gm_dt8ateehvhnf_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_t4q2b5ibsrdik a2) { return gm_f_open_9t571u6(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_b0_1 gm_dt8ateehvhnf_1(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_close_fo4056i(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_t62ebbi2i5rkd gm_dt8ateehvhnf_10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_open_dir_9arqsml(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
void gm_dt8ateehvhnf_11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { gm_f_next_entry_kf6n3ih(gm_out, NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_b0_1 gm_dt8ateehvhnf_12(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_close_dir_vu0sf8c(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
void gm_dt8ateehvhnf_13(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { gm_f_lstat_jd5lmh6(gm_out, NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_14(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, uint64_t a2) { return gm_f_truncate_8je6rbq(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_15(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_sync_i42phge(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_thf5kr0is9u9i gm_dt8ateehvhnf_16(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_cwd_btqvf7v(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_thf5kr0is9u9i gm_dt8ateehvhnf_17(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2) { return gm_f_canonical_0tj02et(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_thf5kr0is9u9i gm_dt8ateehvhnf_18(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2) { return gm_f_read_link_4rorqls(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_19(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2) { return gm_f_symlink_kiejlmf(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_thf5kr0is9u9i gm_dt8ateehvhnf_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { return gm_f_read_hllrtga(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_20(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, uint32_t a2) { return gm_f_set_mode_26n6nv2(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_21(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, int64_t a2) { return gm_f_set_modified_d6493k4(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_thf5kr0is9u9i gm_dt8ateehvhnf_3(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { return gm_f_write_bh3k012(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_thf5kr0is9u9i gm_dt8ateehvhnf_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, int64_t a2, gm_t9qkh0rsooc8d a3) { return gm_f_seek_3v957i5(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2, a3); }
void gm_dt8ateehvhnf_5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { gm_f_stat_mk0me92(gm_out, NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_6(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_remove_877c7et(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, gm_b16_8 a2) { return gm_f_rename_022u0pc(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_make_dir_4on5hpc(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_ttln0d0hd70en gm_dt8ateehvhnf_9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_remove_dir_nikrk1u(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_t3mf58gv9kf3n gm_dtc8vom6of5j_0(void *env, gm_node *cx, gm_node *inst) { return gm_f_current_adv06n0(NULL, cx, inst, GM_LD(gm_t2cmv53p8kr8d, env)); }
gm_b0_1 gm_dtc8vom6of5j_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2) { return gm_f_exhausted_2k7agpf(NULL, cx, inst, GM_LD(gm_t2cmv53p8kr8d, env), a1, a2); }
gm_t62ebbi2i5rkd gm_dtg94u71fodk_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, uint16_t a2) { return gm_f_connect_18ao9uh(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_t62ebbi2i5rkd gm_dtg94u71fodk_1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, uint16_t a2) { return gm_f_listen_23m1p5e(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_thf5kr0is9u9i gm_dtg94u71fodk_10(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { return gm_f_peer_1fj4p6p(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_tvcqs9u9iqpct gm_dtg94u71fodk_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_local_port_193jtvh(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_t62ebbi2i5rkd gm_dtg94u71fodk_3(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_accept_t2c3b61(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_thf5kr0is9u9i gm_dtg94u71fodk_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { return gm_f_send_lkhjhfp(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_thf5kr0is9u9i gm_dtg94u71fodk_5(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2) { return gm_f_recv_ut7g8pa(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_b0_1 gm_dtg94u71fodk_6(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_close_20rsc8o(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_b0_1 gm_dtg94u71fodk_7(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1) { return gm_f_close_listener_2kse3kd(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_ttln0d0hd70en gm_dtg94u71fodk_8(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_t9qkh0rsooc8d a2) { return gm_f_shutdown_vo7ei5n(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2); }
gm_ttln0d0hd70en gm_dtg94u71fodk_9(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_t6ie8iajlnpt1 a2, gm_t6ie8iajlnpt1 a3) { return gm_f_set_timeouts_mhekq64(NULL, cx, inst, GM_LD(gm_b0_1, env), a1, a2, a3); }
gm_thf5kr0is9u9i gm_dtgeou7r8me4_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_read_qaco1hu(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_t736djc66po0l gm_dtgeou7r8me4_1(void *env, gm_node *cx, gm_node *inst) { return gm_f_terminal_7f2m58t(NULL, cx, inst, GM_LD(gm_b0_1, env)); }
gm_b0_1 gm_dti89od33hkv_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1) { return gm_f_fill_saajfbg(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
gm_t4ce0jd3tdro4 gm_dtiro1akhbi4_0(void *env, gm_node *cx, gm_node *inst) { return gm_f_now_6nq37vv(NULL, cx, inst, GM_LD(gm_b0_1, env)); }
int64_t gm_dtiro1akhbi4_1(void *env, gm_node *cx, gm_node *inst) { return gm_f_wall_f74djg7(NULL, cx, inst, GM_LD(gm_b0_1, env)); }
gm_b0_1 gm_dtiro1akhbi4_2(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a1) { return gm_f_sleep_038rh99(NULL, cx, inst, GM_LD(gm_b0_1, env), a1); }
inline __attribute__((aligned(4))) void gm_f_apply_build_settings_bc3dtmk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_apply_build_settings_bc3dtmk F;
    gm_b16_8 gm_l0; /* input */
    void * gm_l1; /* opts */
    gm_t9qkh0rsooc8d gm_l3; /* m */
    uint8_t gm_l4; /* d */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9h00sl1nspi5 gm_l5;
    gm_tmktnt0k5ner6 gm_l6;
    gm_b16_8 gm_l7;
    gm_b16_8 gm_l8;
    {
        gm_b16_8 t6 = gm_l0;
        void * t7 = gm_l1;
        gm_th2lqbo77pvsc t8 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)t7) + 200));
        gm_f_root_settings_cs4jjnk((void *)&gm_l5, (void *)NULL, cx, NULL, t6, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t9) {
    } else {
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l5) + 8), 160);
    }
    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l6))[152] != 0);
    if (t11) {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l6), 152);
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t12 = gm_l1;
    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t12) + 248));
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        {
            {
                uint8_t t15 = (uint8_t)((((uint8_t *)&F.l2))[1] != 0);
                if (!t15) {
                    goto gm_lb2;
                }
                gm_t9qkh0rsooc8d t16 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
                gm_l3 = t16;
                void * t17 = gm_l1;
                gm_t9qkh0rsooc8d t18 = gm_l3;
                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t17) + 4), t18);
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t19 = gm_l1;
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t19) + 34));
    uint8_t t21 = (uint8_t)!t20;
    if (t21) {
        {
            {
                uint8_t t22 = (uint8_t)(((((uint8_t *)&F.l2) + 2))[1] != 0);
                if (!t22) {
                    goto gm_lb4;
                }
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 2));
                gm_l4 = t23;
                void * t24 = gm_l1;
                uint8_t t25 = gm_l4;
                GM_ST(uint8_t, (((uint8_t *)t24) + 33), t25);
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    void * t26 = gm_l1;
    uint8_t t27 = (uint8_t)(((((uint8_t *)&F.l2) + 8))[16] != 0);
    if (t27) {
        gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_l7 = t28;
    } else {
        gm_b16_8 t29 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
        gm_l7 = t30;
    }
    gm_b16_8 t31 = gm_l7;
    GM_ST(gm_b16_8, (((uint8_t *)t26) + 256), t31);
    void * t32 = gm_l1;
    uint8_t t33 = (uint8_t)(((((uint8_t *)&F.l2) + 32))[16] != 0);
    if (t33) {
        gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        gm_l8 = t34;
    } else {
        gm_b16_8 t35 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
        gm_l8 = t36;
    }
    gm_b16_8 t37 = gm_l8;
    GM_ST(gm_b16_8, (((uint8_t *)t32) + 272), t37);
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_apply_option_uqodud5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_apply_option_uqodud5 F;
    void * gm_l0; /* opts */
    gm_b16_8 gm_l2; /* value */
    gm_b16_8 gm_l3; /* file */
    GM_STACK_CHECK(&F, 1254u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l4;
    gm_tutnubt6u4hoq gm_l5;
    uint64_t gm_l6;
    gm_tutnubt6u4hoq gm_l7;
    {
        uint8_t t34 = (uint8_t)(((((uint8_t *)a1) + 8))[16] != 0);
        if (t34) {
            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
            gm_l2 = t35;
        } else {
            gm_b16_8 t36;
            GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(0));
            gm_l2 = t36;
        }
        {
            {
                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)4ULL));
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                gm_b16_8 t40 = gm_l2;
                gm_t9qkh0rsooc8d t41 = gm_f_mode_of_pq04he2(t40);
                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t39) + 4), t41);
                void * t42 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t42) + 248), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)0ULL));
                if (!t44) {
                    goto gm_lb3;
                }
                void * t45 = gm_l0;
                gm_b16_8 t46 = gm_l2;
                gm_t9qkh0rsooc8d t47 = gm_f_format_of_nbvl1cj(t46);
                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t45) + 1), t47);
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)2ULL));
                if (!t49) {
                    goto gm_lb4;
                }
                void * t50 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t50) + 2), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
                if (!t52) {
                    goto gm_lb5;
                }
                void * t53 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t53) + 3), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb5:;
            {
                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)5ULL));
                if (!t55) {
                    goto gm_lb6;
                }
                void * t56 = gm_l0;
                gm_b16_8 t57 = gm_l2;
                gm_th2lqbo77pvsc t58;
                GM_ST(uint8_t, (uint8_t *)&t58 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t58 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t58 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t58), t57);
                ((uint8_t *)&t58)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t56) + 416), t58);
                goto gm_lb1;
            }
gm_lb6:;
            {
                uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)6ULL));
                if (!t60) {
                    goto gm_lb7;
                }
                void * t61 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t61) + 33), ((uint8_t)1));
                void * t62 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t62) + 34), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb7:;
            {
                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)7ULL));
                if (!t64) {
                    goto gm_lb8;
                }
                void * t65 = gm_l0;
                gm_b16_8 t66 = gm_l2;
                gm_th2lqbo77pvsc t67;
                GM_ST(uint8_t, (uint8_t *)&t67 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t67 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t67 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t67), t66);
                ((uint8_t *)&t67)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t65) + 8), t67);
                goto gm_lb1;
            }
gm_lb8:;
            {
                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t69 = (uint8_t)(t68 == ((uint8_t)8ULL));
                if (!t69) {
                    goto gm_lb9;
                }
                void * t70 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t70) + 32), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb9:;
            {
                uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t72 = (uint8_t)(t71 == ((uint8_t)9ULL));
                if (!t72) {
                    goto gm_lb10;
                }
                void * t73 = gm_l0;
                gm_b16_8 t74 = gm_l2;
                gm_th2lqbo77pvsc t75;
                GM_ST(uint8_t, (uint8_t *)&t75 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t75 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t75 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t75), t74);
                ((uint8_t *)&t75)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t73) + 80), t75);
                goto gm_lb1;
            }
gm_lb10:;
            {
                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t77 = (uint8_t)(t76 == ((uint8_t)10ULL));
                if (!t77) {
                    goto gm_lb11;
                }
                void * t78 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t78) + 104), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb11:;
            {
                uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t80 = (uint8_t)(t79 == ((uint8_t)11ULL));
                if (!t80) {
                    goto gm_lb12;
                }
                void * t81 = gm_l0;
                gm_b16_8 t82 = gm_l2;
                gm_th2lqbo77pvsc t83;
                GM_ST(uint8_t, (uint8_t *)&t83 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t83 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t83 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t83), t82);
                ((uint8_t *)&t83)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t81) + 168), t83);
                goto gm_lb1;
            }
gm_lb12:;
            {
                uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t85 = (uint8_t)(t84 == ((uint8_t)12ULL));
                if (!t85) {
                    goto gm_lb13;
                }
                void * t86 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t86) + 105), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb13:;
            {
                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t88 = (uint8_t)(t87 == ((uint8_t)13ULL));
                if (!t88) {
                    goto gm_lb14;
                }
                void * t89 = gm_l0;
                gm_b16_8 t90 = gm_l2;
                uint64_t t91 = gm_f_parse_jobs_e7r1uqv((void *)NULL, cx, NULL, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint64_t, (((uint8_t *)t89) + 112), t91);
                goto gm_lb1;
            }
gm_lb14:;
            {
                uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t93 = (uint8_t)(t92 == ((uint8_t)14ULL));
                if (!t93) {
                    goto gm_lb15;
                }
                void * t94 = gm_l0;
                gm_b16_8 t95 = gm_l2;
                double t96 = gm_f_parse_timeout_4hlkio8((void *)NULL, cx, NULL, t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_th2bqc58ss467 t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t97 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t97 + 12, 0);
                GM_ST(double, ((uint8_t *)&t97), t96);
                ((uint8_t *)&t97)[8] = 1;
                GM_ST(gm_th2bqc58ss467, (((uint8_t *)t94) + 120), t97);
                goto gm_lb1;
            }
gm_lb15:;
            {
                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t99 = (uint8_t)(t98 == ((uint8_t)15ULL));
                if (!t99) {
                    goto gm_lb16;
                }
                void * t100 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t100) + 136), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb16:;
            {
                uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t102 = (uint8_t)(t101 == ((uint8_t)16ULL));
                if (!t102) {
                    goto gm_lb17;
                }
                void * t103 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t103) + 137), ((uint8_t)1));
                {
                    {
                        uint8_t t104 = (uint8_t)(((((uint8_t *)a1) + 8))[16] != 0);
                        if (!t104) {
                            goto gm_lb19;
                        }
                        gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                        gm_l3 = t105;
                        void * t106 = gm_l0;
                        gm_b16_8 t107 = gm_l3;
                        gm_th2lqbo77pvsc t108;
                        GM_ST(uint8_t, (uint8_t *)&t108 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t108 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t108 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t108), t107);
                        ((uint8_t *)&t108)[16] = 1;
                        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t106) + 144), t108);
                        goto gm_lb18;
                    }
gm_lb19:;
                }
gm_lb18:;
                goto gm_lb1;
            }
gm_lb17:;
            {
                uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)17ULL));
                if (!t110) {
                    goto gm_lb20;
                }
                {
                    {
                        gm_b16_8 t111 = gm_l2;
                        gm_b16_8 t112;
                        GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sjfs8et3lk0l5));
                        GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(6));
                        uint8_t t113 = (gm_eq0iqiubfm7e(((uint8_t *)&t111), ((uint8_t *)&t112)));
                        if (!t113) {
                            goto gm_lb22;
                        }
                        void * t114 = gm_l0;
                        gm_t9qkh0rsooc8d t115 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t114));
                        gm_t9qkh0rsooc8d t116;
                        GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)10ULL));
                        gm_t9qkh0rsooc8d t117;
                        GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)11ULL));
                        gm_t9qkh0rsooc8d t118;
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)12ULL));
                        gm_tk22flr9mh3ql t119;
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t119 + 0), t116);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t119 + 1), t117);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t119 + 2), t118);
                        uint8_t t120 = 0;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t119) + 0, ((uint8_t *)&t115))) t120 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t119) + 1, ((uint8_t *)&t115))) t120 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t119) + 2, ((uint8_t *)&t115))) t120 = 1;
                        uint8_t t121 = (uint8_t)(!t120);
                        if (!t121) {
                            goto gm_lb22;
                        }
                        gm_b16_8 t122;
                        GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s5l940r05dqqv));
                        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(94));
                        gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t122);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        __builtin_unreachable();
                    }
gm_lb22:;
                }
gm_lb21:;
                void * t123 = gm_l0;
                gm_b16_8 t124 = gm_l2;
                gm_b16_8 t125;
                GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sjfs8et3lk0l5));
                GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(6));
                uint8_t t126 = (gm_eq0iqiubfm7e(((uint8_t *)&t124), ((uint8_t *)&t125)));
                GM_ST(uint8_t, (((uint8_t *)t123) + 56), t126);
                void * t127 = gm_l0;
                gm_b16_8 t128 = gm_l2;
                gm_b16_8 t129;
                GM_ST(void *, (uint8_t *)&t129, (void *)(gm_stv6f87bn9v0e));
                GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(6));
                uint8_t t130 = (gm_eq0iqiubfm7e(((uint8_t *)&t128), ((uint8_t *)&t129)));
                GM_ST(uint8_t, (((uint8_t *)t127) + 57), t130);
                void * t131 = gm_l0;
                gm_b16_8 t132 = gm_l2;
                gm_b16_8 t133;
                GM_ST(void *, (uint8_t *)&t133, (void *)(gm_s2gnpj7k4l22n));
                GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(1));
                uint8_t t134 = (gm_eq0iqiubfm7e(((uint8_t *)&t132), ((uint8_t *)&t133)));
                GM_ST(uint8_t, (((uint8_t *)t131) + 58), t134);
                goto gm_lb1;
            }
gm_lb20:;
            {
                uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t136 = (uint8_t)(t135 == ((uint8_t)18ULL));
                if (!t136) {
                    goto gm_lb23;
                }
                void * t137 = gm_l0;
                gm_b16_8 t138 = gm_l2;
                gm_f_parse_int_3ce02np((void *)&gm_l5, t138);
                uint8_t t139 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                if (t139) {
                    uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    gm_l4 = t140;
                } else {
                    gm_b16_8 t141 = gm_l2;
                    gm_tnpifv20irnph t142;
                    GM_ST(gm_b16_8, ((uint8_t *)&t142 + 0), t141);
                    gm_b16_8 t143 = gm_f_format_bveepsl((void *)NULL, cx, NULL, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
                    gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t144);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    __builtin_unreachable();
                }
                uint64_t t145 = gm_l4;
                gm_tf5srh4mp4b3i t146;
                GM_ST(uint8_t, (uint8_t *)&t146 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t146 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t146 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t146), t145);
                ((uint8_t *)&t146)[8] = 1;
                GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t137) + 64), t146);
                goto gm_lb1;
            }
gm_lb23:;
            {
                uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t148 = (uint8_t)(t147 == ((uint8_t)19ULL));
                if (!t148) {
                    goto gm_lb24;
                }
                void * t149 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t149) + 192), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb24:;
            {
                uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t151 = (uint8_t)(t150 == ((uint8_t)20ULL));
                if (!t151) {
                    goto gm_lb25;
                }
                void * t152 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t152) + 193), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb25:;
            {
                uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t154 = (uint8_t)(t153 == ((uint8_t)21ULL));
                if (!t154) {
                    goto gm_lb26;
                }
                void * t155 = gm_l0;
                gm_b16_8 t156 = gm_l2;
                gm_th2lqbo77pvsc t157;
                GM_ST(uint8_t, (uint8_t *)&t157 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t157 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t157 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t157), t156);
                ((uint8_t *)&t157)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t155) + 200), t157);
                goto gm_lb1;
            }
gm_lb26:;
            {
                uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t159 = (uint8_t)(t158 == ((uint8_t)22ULL));
                if (!t159) {
                    goto gm_lb27;
                }
                void * t160 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t160) + 224), ((uint8_t)1));
                goto gm_lb1;
            }
gm_lb27:;
            {
                uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t162 = (uint8_t)(t161 == ((uint8_t)23ULL));
                if (!t162) {
                    goto gm_lb28;
                }
                gm_b16_8 t163 = gm_l2;
                gm_b16_8 t164;
                GM_ST(void *, (uint8_t *)&t164, (void *)(gm_sfdbfrv46lihd));
                GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(1));
                uint8_t t165 = gm_f_contains_gkki4kq(t163, t164);
                if (t165) {
                    gm_b16_8 t166 = gm_l2;
                    gm_tnpifv20irnph t167;
                    GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t166);
                    gm_b16_8 t168 = gm_f_format_t8kjjbp((void *)NULL, cx, NULL, t167);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
                    gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t169);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    __builtin_unreachable();
                }
                void * t170 = gm_l0;
                gm_b16_8 t171 = gm_l2;
                gm_f_parse_int_8aueeu2((void *)&gm_l7, t171);
                uint8_t t172 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t172) {
                    uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    gm_l6 = t173;
                } else {
                    gm_b16_8 t174 = gm_l2;
                    gm_tnpifv20irnph t175;
                    GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t174);
                    gm_b16_8 t176 = gm_f_format_t8kjjbp((void *)NULL, cx, NULL, t175);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                    gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t177);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    __builtin_unreachable();
                }
                uint64_t t178 = gm_l6;
                gm_tf5srh4mp4b3i t179;
                GM_ST(uint8_t, (uint8_t *)&t179 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t179 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t179 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t179), t178);
                ((uint8_t *)&t179)[8] = 1;
                GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t170) + 232), t179);
                goto gm_lb1;
            }
gm_lb28:;
            {
                {
                    {
                        uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                        uint8_t t181 = (uint8_t)(t180 == ((uint8_t)1ULL));
                        if (!t181) {
                            goto gm_lb31;
                        }
                        goto gm_lb30;
                    }
gm_lb31:;
                    {
                        uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                        uint8_t t183 = (uint8_t)(t182 == ((uint8_t)24ULL));
                        if (!t183) {
                            goto gm_lb32;
                        }
                        goto gm_lb30;
                    }
gm_lb32:;
                    goto gm_lb29;
                }
gm_lb30:;
                goto gm_lb1;
            }
gm_lb29:;
            gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 297, 5);
        }
gm_lb1:;
    }
    {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_arguments_are_text_r4m8jtj(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_check_arguments_are_text_r4m8jtj F;
    gm_b16_8 gm_l0; /* args */
    gm_b16_8 gm_l1; /* command */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* a */
    GM_STACK_CHECK(&F, 369u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t9 = (((uint64_t)1ULL) < t8);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)t7) + (uintptr_t)((uint64_t)1ULL) * 16));
        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t10);
        ((uint8_t *)&gm_l4)[16] = 1;
    } else {
        memset(&gm_l4, 0, sizeof gm_l4);
    }
    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l4), 24);
    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t11) {
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l1 = t12;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_l2 = ((uint64_t)1ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l2;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t18 = gm_l2;
                gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t16) + (uintptr_t)t18 * 16));
                gm_l3 = t19;
                gm_b16_8 t20 = gm_l3;
                uint8_t t21 = gm_f_utf8_valid_a8oc1t8(t20);
                uint8_t t22 = (uint8_t)!t21;
                if (t22) {
                    uint64_t t23 = gm_l2;
                    gm_t4ce0jd3tdro4 t24;
                    GM_ST(uint64_t, ((uint8_t *)&t24 + 0), t23);
                    gm_b16_8 t25 = gm_f_format_vucln8v((void *)NULL, cx, NULL, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                    gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    __builtin_unreachable();
                }
                uint64_t t27 = gm_l2;
                uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                if (o29) gm_trap("integer overflow in `+`", gm_srcgs96ai7rj93j, 397, 9);
                uint64_t t30 = r28;
                gm_l2 = t30;
                {
                    {
                        gm_b16_8 t31 = gm_l1;
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sn2furlv6e7jl));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(3));
                        uint8_t t33 = (gm_eq0iqiubfm7e(((uint8_t *)&t31), ((uint8_t *)&t32)));
                        if (!t33) {
                            goto gm_lb5;
                        }
                        uint64_t t34 = gm_l2;
                        uint8_t t35 = (t34 > ((uint64_t)2ULL));
                        if (!t35) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t36 = gm_l3;
                        gm_b16_8 t37;
                        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_skolmnfc0ccbd));
                        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
                        uint8_t t38 = gm_f_starts_with_6vvt01e(t36, t37);
                        uint8_t t39 = (uint8_t)!t38;
                        if (!t39) {
                            goto gm_lb5;
                        }
                        goto gm_lb1;
                    }
gm_lb5:;
                }
gm_lb4:;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_input_files_sg6pbj1(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, gm_b16_8 a1) {
    struct gm_fr_check_input_files_sg6pbj1 F;
    gm_t9qkh0rsooc8d gm_l0; /* command */
    gm_b16_8 gm_l1; /* files */
    GM_STACK_CHECK(&F, 82u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_saojq2l3thnfg));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(13));
        gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    {
        {
            gm_t9qkh0rsooc8d t7 = gm_l0;
            gm_t9qkh0rsooc8d t8;
            GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)9ULL));
            gm_t9qkh0rsooc8d t9;
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)10ULL));
            gm_t9qkh0rsooc8d t10;
            GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)7ULL));
            gm_t9qkh0rsooc8d t11;
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)8ULL));
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)11ULL));
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)12ULL));
            gm_t9rbkbpjtolar t14;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 0), t8);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t9);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 2), t10);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 3), t11);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 4), t12);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 5), t13);
            uint8_t t15 = 0;
            if (gm_eq7nse29dnpe(((uint8_t *)&t14) + 0, ((uint8_t *)&t7))) t15 = 1;
            if (gm_eq7nse29dnpe(((uint8_t *)&t14) + 1, ((uint8_t *)&t7))) t15 = 1;
            if (gm_eq7nse29dnpe(((uint8_t *)&t14) + 2, ((uint8_t *)&t7))) t15 = 1;
            if (gm_eq7nse29dnpe(((uint8_t *)&t14) + 3, ((uint8_t *)&t7))) t15 = 1;
            if (gm_eq7nse29dnpe(((uint8_t *)&t14) + 4, ((uint8_t *)&t7))) t15 = 1;
            if (gm_eq7nse29dnpe(((uint8_t *)&t14) + 5, ((uint8_t *)&t7))) t15 = 1;
            uint8_t t16 = (uint8_t)(t15);
            if (!t16) {
                goto gm_lb2;
            }
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t18 = (t17 > ((uint64_t)1ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_slrfv83pestqp));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(30));
            gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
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
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_command_named_i67jehs(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_command_named_i67jehs F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK(&F, 575u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    {
        {
            gm_b16_8 t18 = gm_l0;
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_so6kuvn2nvuue));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(3));
            uint8_t t20 = (gm_eq0iqiubfm7e(((uint8_t *)&t18), ((uint8_t *)&t19)));
            if (!t20) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t21;
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)0ULL));
            gm_l1 = t21;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t22 = gm_l0;
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s601j8au4fcin));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(5));
            uint8_t t24 = (gm_eq0iqiubfm7e(((uint8_t *)&t22), ((uint8_t *)&t23)));
            if (!t24) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)1ULL));
            gm_l1 = t25;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_b16_8 t26 = gm_l0;
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_svua787vprkp6));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(7));
            uint8_t t28 = (gm_eq0iqiubfm7e(((uint8_t *)&t26), ((uint8_t *)&t27)));
            if (!t28) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
            gm_l1 = t29;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_b16_8 t30 = gm_l0;
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_soduqpin16t7d));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(5));
            uint8_t t32 = (gm_eq0iqiubfm7e(((uint8_t *)&t30), ((uint8_t *)&t31)));
            if (!t32) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)3ULL));
            gm_l1 = t33;
            goto gm_lb1;
        }
gm_lb5:;
        {
            gm_b16_8 t34 = gm_l0;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_stjq3hbrk4g4r));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(3));
            uint8_t t36 = (gm_eq0iqiubfm7e(((uint8_t *)&t34), ((uint8_t *)&t35)));
            if (!t36) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)4ULL));
            gm_l1 = t37;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_b16_8 t38 = gm_l0;
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s5fr2d95c9bu3));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(3));
            uint8_t t40 = (gm_eq0iqiubfm7e(((uint8_t *)&t38), ((uint8_t *)&t39)));
            if (!t40) {
                goto gm_lb7;
            }
            gm_t9qkh0rsooc8d t41;
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)5ULL));
            gm_l1 = t41;
            goto gm_lb1;
        }
gm_lb7:;
        {
            gm_b16_8 t42 = gm_l0;
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s6rsd5hkg3dmo));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
            uint8_t t44 = (gm_eq0iqiubfm7e(((uint8_t *)&t42), ((uint8_t *)&t43)));
            if (!t44) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)6ULL));
            gm_l1 = t45;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_b16_8 t46 = gm_l0;
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sv1gci5lo7scg));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(4));
            uint8_t t48 = (gm_eq0iqiubfm7e(((uint8_t *)&t46), ((uint8_t *)&t47)));
            if (!t48) {
                goto gm_lb9;
            }
            gm_t9qkh0rsooc8d t49;
            GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)7ULL));
            gm_l1 = t49;
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_b16_8 t50 = gm_l0;
            gm_b16_8 t51;
            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sh1emun6fmppt));
            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(3));
            uint8_t t52 = (gm_eq0iqiubfm7e(((uint8_t *)&t50), ((uint8_t *)&t51)));
            if (!t52) {
                goto gm_lb10;
            }
            gm_t9qkh0rsooc8d t53;
            GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)8ULL));
            gm_l1 = t53;
            goto gm_lb1;
        }
gm_lb10:;
        {
            gm_b16_8 t54 = gm_l0;
            gm_b16_8 t55;
            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_slllafvm0pbeb));
            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(5));
            uint8_t t56 = (gm_eq0iqiubfm7e(((uint8_t *)&t54), ((uint8_t *)&t55)));
            if (!t56) {
                goto gm_lb11;
            }
            gm_t9qkh0rsooc8d t57;
            GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)9ULL));
            gm_l1 = t57;
            goto gm_lb1;
        }
gm_lb11:;
        {
            gm_b16_8 t58 = gm_l0;
            gm_b16_8 t59;
            GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sn2furlv6e7jl));
            GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(3));
            uint8_t t60 = (gm_eq0iqiubfm7e(((uint8_t *)&t58), ((uint8_t *)&t59)));
            if (!t60) {
                goto gm_lb12;
            }
            gm_t9qkh0rsooc8d t61;
            GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)10ULL));
            gm_l1 = t61;
            goto gm_lb1;
        }
gm_lb12:;
        {
            gm_b16_8 t62 = gm_l0;
            gm_b16_8 t63;
            GM_ST(void *, (uint8_t *)&t63, (void *)(gm_s9r64t1166q1f));
            GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(4));
            uint8_t t64 = (gm_eq0iqiubfm7e(((uint8_t *)&t62), ((uint8_t *)&t63)));
            if (!t64) {
                goto gm_lb13;
            }
            gm_t9qkh0rsooc8d t65;
            GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)11ULL));
            gm_l1 = t65;
            goto gm_lb1;
        }
gm_lb13:;
        {
            gm_b16_8 t66 = gm_l0;
            gm_b16_8 t67;
            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_srfagufvviad7));
            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(5));
            uint8_t t68 = (gm_eq0iqiubfm7e(((uint8_t *)&t66), ((uint8_t *)&t67)));
            if (!t68) {
                goto gm_lb14;
            }
            gm_t9qkh0rsooc8d t69;
            GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)12ULL));
            gm_l1 = t69;
            goto gm_lb1;
        }
gm_lb14:;
        {
            gm_b16_8 t70 = gm_l0;
            gm_b16_8 t71;
            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(0));
            uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
            if (!t72) {
                goto gm_lb15;
            }
            gm_b16_8 t73 = gm_f_usage_8jc42fu((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_pf0nmuupvugn(cx, t73, gm_srcgs96ai7rj93j, 253, 9);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_node *pn74 = gm_find(cx, 621690230);
            if (!pn74) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 254, 9);
            if (pn74->kind == GM_NATIVE) {
                gm_unw.code = (uint8_t)((uint8_t)2ULL);
                gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
                goto gm_lad;
            } else {
                ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn74->clauses[2])(pn74->env, pn74->hctx, pn74, ((uint8_t)2ULL));
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
gm_lb15:;
        {
            gm_b16_8 t75 = gm_l0;
            gm_tnpifv20irnph t76;
            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
            gm_b16_8 t77 = gm_f_format_gl2aoqn((void *)NULL, cx, NULL, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 238, 80);
    }
gm_lb1:;
    gm_t9qkh0rsooc8d t79 = gm_l1;
    F.ret = t79;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_compiler_main_rh1a7t4(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_compiler_main_rh1a7t4 F;
    gm_b16_8 gm_l0; /* args */
    gm_b16_8 gm_l1; /* command */
    GM_STACK_CHECK(&F, 1608u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    uint8_t gm_l7;
    {
        gm_node *pn11 = gm_find(cx, 621690230);
        if (!pn11) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 158, 13);
        gm_b16_8 t12;
        if (pn11->kind == GM_NATIVE) {
            size_t argn; const void *argp = gm_args(&argn);
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(argp));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(argn));
            t12 = t13;
        } else {
            t12 = ((gm_b16_8 (*)(void *, gm_node *, gm_node *))pn11->clauses[0])(pn11->env, pn11->hctx, pn11);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l0 = t12;
        gm_b16_8 t14 = gm_l0;
        gm_b0_1 t15 = gm_f_check_arguments_are_text_r4m8jtj((void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = gm_l0;
        uint8_t t17 = gm_f_run_standalone_command_rnlbo5h((void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t17) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t20 = (((uint64_t)1ULL) < t19);
        if (t20) {
            gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 16));
            GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l5), t21);
            ((uint8_t *)&gm_l5)[16] = 1;
        } else {
            memset(&gm_l5, 0, sizeof gm_l5);
        }
        {
            memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l5), 24);
        }
        uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
        if (t22) {
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l1 = t23;
        } else {
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(0));
            gm_l1 = t24;
        }
        {
            gm_b16_8 t25 = gm_l1;
            gm_t9qkh0rsooc8d t26 = gm_f_command_named_i67jehs((void *)NULL, cx, NULL, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9qkh0rsooc8d t27 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_c94f17fblj5));
            gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_chtf2n20g83));
            gm_th2lqbo77pvsc t29;
            memset(&t29, 0, sizeof t29);
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)gm_cka88d5t8lu));
            gm_tf5srh4mp4b3i t31;
            memset(&t31, 0, sizeof t31);
            gm_th2lqbo77pvsc t32;
            memset(&t32, 0, sizeof t32);
            gm_th2bqc58ss467 t33;
            memset(&t33, 0, sizeof t33);
            gm_th2lqbo77pvsc t34;
            memset(&t34, 0, sizeof t34);
            gm_th2lqbo77pvsc t35;
            memset(&t35, 0, sizeof t35);
            gm_th2lqbo77pvsc t36;
            memset(&t36, 0, sizeof t36);
            gm_tf5srh4mp4b3i t37;
            memset(&t37, 0, sizeof t37);
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)gm_cka88d5t8lu_2));
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)gm_cka88d5t8lu_3));
            gm_tctputthhrk9k t40;
            memset(&t40, 0, sizeof t40);
            gm_th2lqbo77pvsc t41;
            memset(&t41, 0, sizeof t41);
            gm_ta606rss5bi4r t42;
            gm_f_host_target_vsu78om((void *)&t42);
            gm_ttfsv7cb524b2 t43;
            memset(&t43, 0, sizeof t43);
            gm_th2lqbo77pvsc t44;
            memset(&t44, 0, sizeof t44);
            gm_t4f862nh4dv5t t45;
            memset(&t45, 0, sizeof t45);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 0), t26);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 1), t27);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 3), ((uint8_t)0));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 4), t28);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t45 + 8), t29);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 32), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 33), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 34), ((uint8_t)0));
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 40), t30);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 56), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 57), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 58), ((uint8_t)0));
            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t45 + 64), t31);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t45 + 80), t32);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 104), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 105), ((uint8_t)0));
            GM_ST(uint64_t, ((uint8_t *)&t45 + 112), ((uint64_t)1ULL));
            GM_ST(gm_th2bqc58ss467, ((uint8_t *)&t45 + 120), t33);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 136), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 137), ((uint8_t)0));
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t45 + 144), t34);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t45 + 168), t35);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 192), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t45 + 193), ((uint8_t)0));
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t45 + 200), t36);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 224), ((uint8_t)0));
            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t45 + 232), t37);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 248), ((uint8_t)0));
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 256), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 272), t39);
            GM_ST(gm_tctputthhrk9k, ((uint8_t *)&t45 + 288), t40);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t45 + 416), t41);
            GM_ST(gm_ta606rss5bi4r, ((uint8_t *)&t45 + 440), t42);
            GM_ST(gm_ttfsv7cb524b2, ((uint8_t *)&t45 + 504), t43);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t45 + 568), t44);
            F.l2 = t45;
        }
        {
            gm_tm4vhr17lpr3p t46;
            gm_f_options_2r71b7i((void *)&t46, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t46;
        }
        gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&t47) + 0));
        uint8_t t49 = (uint8_t)((t48 == ((uint8_t)12ULL)));
        gm_t9qkh0rsooc8d t50;
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)12ULL));
        if (t49) {
            gm_t9qkh0rsooc8d t51;
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 4), t51);
        }
        {
            gm_trqfvmjtt4sij t52;
            gm_f_list_epvducg((void *)&t52, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l4 = t52;
        }
        gm_b16_8 t53 = gm_l0;
        void * t54 = (void *)((uint8_t *)&F.l2);
        void * t55 = (void *)((uint8_t *)&F.l3);
        void * t56 = (void *)((uint8_t *)&F.l4);
        uint8_t t57 = gm_f_read_options_44df0cc((void *)NULL, cx, NULL, t53, t54, t55, t56);
        if (gm_unw.kind) {
            goto gm_ld10_1;
        }
        uint8_t t58 = (uint8_t)!t57;
        if (t58) {
            gm_b16_8 t59 = gm_f_usage_8jc42fu((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld10_1;
            }
            gm_pfmaojsuds6a(cx, t59, gm_srcgs96ai7rj93j, 169, 9);
            if (gm_unw.kind) {
                goto gm_ld10_1;
            }
            F.ret = GM_ZERO(gm_b0_1);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ld10_1;
        }
        {
            {
                gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                uint8_t t62 = (uint8_t)((t61 == ((uint8_t)7ULL)));
                if (!t62) {
                    goto gm_lb3;
                }
                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 1));
                if (!t63) {
                    goto gm_lb3;
                }
                gm_t9qkh0rsooc8d t64;
                GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)7ULL));
                gm_b0_1 t65 = gm_f_list_rules_1ctd9st((void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld10_1;
                }
                F.ret = GM_ZERO(gm_b0_1);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_ld10_1;
            }
gm_lb3:;
        }
gm_lb2:;
        {
            {
                {
                    {
                        uint8_t t66 = (uint8_t)(((((uint8_t *)&F.l2) + 232))[8] != 0);
                        if (t66) {
                            goto gm_lb7;
                        }
                        gm_l7 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l7 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 176, 8);
                }
gm_lb6:;
                uint8_t t67 = gm_l7;
                if (!t67) {
                    goto gm_lb5;
                }
                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
                uint8_t t69 = (uint8_t)!t68;
                if (!t69) {
                    goto gm_lb5;
                }
                gm_b16_8 t70;
                GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sqfjq2bflaog3));
                GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(65));
                gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t70);
                if (gm_unw.kind) {
                    goto gm_ld10_1;
                }
                __builtin_unreachable();
            }
gm_lb5:;
        }
gm_lb4:;
        gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
        gm_b0_1 t74 = gm_f_check_input_files_sg6pbj1((void *)NULL, cx, NULL, t71, t73);
        if (gm_unw.kind) {
            goto gm_ld10_1;
        }
        {
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
            void * t77 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t78 = gm_f_process_files_1slg8oc((void *)NULL, cx, NULL, t76, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)), t77);
            if (gm_unw.kind) {
                goto gm_ld10_1;
            }
        }
    }
    {
        void * t80 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_gvn47sj(t80);
    }
    goto gm_ls81;
gm_ld10_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t83 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_gvn47sj(t83);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls81:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_entry_lp6pm8g(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_entry_lp6pm8g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_t2cmv53p8kr8d t3 = GM_CONV(gm_t2cmv53p8kr8d, gm_f_default_alloc_ebarq44());
        gm_t2cmv53p8kr8d t4 = t3;
        gm_node wn5 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3vv13rje3f, .env = (void *)&t4, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b0_1 t6 = gm_f_system_io_mcjcl9m();
        gm_b0_1 t7 = GM_ZERO(gm_b0_1);
        gm_node wn8 = {.eff = 1018230276, .kind = GM_DECL, .clauses = gm_hdgeou7r8me4, .env = (void *)&t7, .hctx = (&wn5), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn5)};
        gm_node wn9 = {.eff = 1579066750, .kind = GM_DECL, .clauses = gm_hdiro1akhbi4, .env = (void *)&t7, .hctx = (&wn5), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn8)};
        gm_node wn10 = {.eff = 1087599154, .kind = GM_DECL, .clauses = gm_hdi89od33hkv, .env = (void *)&t7, .hctx = (&wn5), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn9)};
        gm_node wn11 = {.eff = 2126215853, .kind = GM_DECL, .clauses = gm_hd8ateehvhnf, .env = (void *)&t7, .hctx = (&wn5), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn10)};
        gm_node wn12 = {.eff = 163658498, .kind = GM_DECL, .clauses = gm_hdg94u71fodk, .env = (void *)&t7, .hctx = (&wn5), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn11)};
        gm_node wn13 = {.eff = 2119230, .kind = GM_DECL, .clauses = gm_hd48fi57divu, .env = (void *)&t7, .hctx = (&wn5), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn12)};
        gm_b0_1 t16 = gm_f_main_6cov5v1((void *)NULL, (&wn13), NULL);
        if (gm_unw.kind) {
            goto gm_ll15;
        }
    }
    goto gm_ls17;
gm_ll15:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we14; }
    goto gm_lad;
gm_ls17:;
gm_lb1:;
we14:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_help_topic_l4hcqu9(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_help_topic_l4hcqu9 F;
    gm_b16_8 gm_l0; /* args */
    gm_b16_8 gm_l1; /* command */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 487u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t9 = (((uint64_t)1ULL) < t8);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)t7) + (uintptr_t)((uint64_t)1ULL) * 16));
        GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l5), t10);
        ((uint8_t *)&gm_l5)[16] = 1;
    } else {
        memset(&gm_l5, 0, sizeof gm_l5);
    }
    {
        memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l5), 24);
    }
    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (t11) {
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
        gm_l1 = t12;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t13 = gm_l1;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sa7tr9aaspmun));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
    uint8_t t15 = (gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t14)));
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t18 = (((uint64_t)2ULL) < t17);
        if (t18) {
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t16) + (uintptr_t)((uint64_t)2ULL) * 16));
            GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t19);
            ((uint8_t *)&gm_l7)[16] = 1;
        } else {
            memset(&gm_l7, 0, sizeof gm_l7);
        }
        memmove(gm_out, ((uint8_t *)&gm_l7), 24);
        goto gm_fdone;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = (uintptr_t)((uint64_t)2ULL);
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t21) gm_trap_slice(t22, t23, t21, gm_srcgs96ai7rj93j, 406, 14);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)2ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)2ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l2 = t25;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l3;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t31 = gm_l3;
                {
                    {
                        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t29) + (uintptr_t)t31 * 16));
                        gm_l4 = t32;
                        gm_b16_8 t33 = gm_l4;
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s4chbmodjkinv));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(6));
                        gm_b16_8 t35;
                        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s3a1oio07ri1p));
                        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(2));
                        gm_t6j6smj7qoctu t36;
                        GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t34);
                        GM_ST(gm_b16_8, ((uint8_t *)&t36 + 16), t35);
                        uint8_t t37 = 0;
                        if (gm_eq0iqiubfm7e(((uint8_t *)&t36) + 0, ((uint8_t *)&t33))) t37 = 1;
                        if (gm_eq0iqiubfm7e(((uint8_t *)&t36) + 16, ((uint8_t *)&t33))) t37 = 1;
                        uint8_t t38 = (uint8_t)(t37);
                        if (t38) {
                            gm_b16_8 t39 = gm_l1;
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t39);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 406, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l3;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t41;
        }
    }
gm_lb1:;
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_help_topic_l4hcqu9_c(gm_b16_8 a0) { gm_th2lqbo77pvsc gm_r; gm_f_help_topic_l4hcqu9(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) uint8_t gm_f_lint_or_fix_2e18k8s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2) {
    struct gm_fr_lint_or_fix_2e18k8s F;
    gm_b16_8 gm_l0; /* path */
    void * gm_l2; /* lint_opts */
    gm_b16_8 gm_l3; /* std */
    gm_tqs5p4n2tq19v gm_l4; /* packages */
    GM_STACK_CHECK(&F, 267u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_b16_8 t2 = gm_f_std_root_rbsgjs4((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t2;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 192));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 193));
    gm_tqs5p4n2tq19v t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 1), t4);
    gm_l4 = t5;
    {
        gm_b16_8 t6 = gm_l3;
        gm_b16_8 t7 = gm_l3;
        gm_b16_8 t8 = gm_f_core_root_d5ufjkm((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 4));
        gm_b16_8 t10 = gm_f_mode_name_vpt4nrc(t9);
        uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 2));
        gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 1));
        gm_tqs5p4n2tq19v t13 = gm_l4;
        gm_th2lqbo77pvsc t14 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l1) + 200));
        gm_ta606rss5bi4r t15 = GM_LD(gm_ta606rss5bi4r, (((uint8_t *)&F.l1) + 440));
        GM_ST(uint32_t, (uint8_t *)&F.l5 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l5 + 0), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l5 + 16), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l5 + 32), t10);
        GM_ST(uint8_t, ((uint8_t *)&F.l5 + 48), t11);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l5 + 49), t12);
        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&F.l5 + 50), t13);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l5 + 56), t14);
        GM_ST(gm_ta606rss5bi4r, ((uint8_t *)&F.l5 + 80), t15);
    }
    gm_t9qkh0rsooc8d t16 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&t16) + 0));
    uint8_t t18 = (uint8_t)((t17 == ((uint8_t)8ULL)));
    gm_t9qkh0rsooc8d t19;
    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)8ULL));
    if (t18) {
        gm_b16_8 t20 = gm_l0;
        uint8_t t21 = gm_f_command_ugm7q4e((void *)NULL, cx, NULL, t20, &(*(gm_t4h69vn79cphl *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
    }
    {
        gm_b16_8 t22 = gm_l0;
        void * t23 = gm_l2;
        uint8_t t24 = gm_f_command_m3momds((void *)NULL, cx, NULL, t22, t23, &(*(gm_t4h69vn79cphl *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t24;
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
__attribute__((aligned(4))) uint8_t gm_f_load_program_4cvaa3s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_load_program_4cvaa3s F;
    gm_b16_8 gm_l0; /* input */
    uint32_t gm_l5; /* next_id */
    gm_b16_8 gm_l6; /* std */
    gm_b16_8 gm_l8; /* e */
    gm_b16_8 gm_l10; /* root */
    gm_b16_8 gm_l11; /* name */
    gm_b16_8 gm_l12; /* package_root */
    gm_b16_8 gm_l13; /* e */
    gm_b16_8 gm_l14; /* graph */
    uint8_t gm_l15; /* status */
    uint64_t gm_l17; /* m */
    uint8_t gm_l18; /* tests */
    uint8_t gm_l19; /* errors */
    GM_STACK_CHECK(&F, 7400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_tr8dvlu9ik4gj gm_l22;
    gm_tctputthhrk9k gm_l23;
    gm_tr8dvlu9ik4gj gm_l24;
    gm_tr8dvlu9ik4gj gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    gm_b16_8 gm_l27;
    gm_t3ujhu6qph7de gm_l28;
    gm_th2lqbo77pvsc gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_th2lqbo77pvsc gm_l32;
    gm_tf5srh4mp4b3i gm_l33;
    uint8_t gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    gm_tf5srh4mp4b3i gm_l37;
    uint8_t gm_l38;
    {
        {
            {
                gm_tjt4ka19str13 t41;
                gm_f_new_jr5ejs0((void *)&t41, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t41;
                {
                    void * t42 = (void *)((uint8_t *)&F.l2);
                    gm_t3mf58gv9kf3n t43 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t42));
                    gm_t3mf58gv9kf3n t44 = t43;
                    gm_node wn45 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t44, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                    {
                        gm_tin97tt4ud0s1 t48;
                        gm_f_source_map_4v8dg4b_sso7d0d((void *)&t48, (void *)NULL, (&wn45), NULL);
                        if (gm_unw.kind) {
                            goto gm_ll47;
                        }
                        F.l3 = t48;
                        gm_t2792tsg5eg72 t49;
                        gm_f_diagnostics_n3kkhf4_sso7d0d((void *)&t49, (void *)NULL, (&wn45), NULL);
                        if (gm_unw.kind) {
                            goto gm_ll47;
                        }
                        F.l4 = t49;
                        gm_l5 = ((uint32_t)0ULL);
                        gm_b16_8 t50 = gm_f_std_root_rbsgjs4_sso7d0d((void *)NULL, (&wn45), NULL);
                        if (gm_unw.kind) {
                            goto gm_ll47;
                        }
                        gm_l6 = t50;
                        memmove(((uint8_t *)&F.l7), ((uint8_t *)&F.l1), 592);
                        gm_t9qkh0rsooc8d t51 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                        gm_t9qkh0rsooc8d t52;
                        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)6ULL));
                        gm_t9qkh0rsooc8d t53;
                        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)9ULL));
                        gm_t9qkh0rsooc8d t54;
                        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)10ULL));
                        gm_t9qkh0rsooc8d t55;
                        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)11ULL));
                        gm_t9qkh0rsooc8d t56;
                        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)12ULL));
                        gm_t724v60om7sh5 t57;
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t57 + 0), t52);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t57 + 1), t53);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t57 + 2), t54);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t57 + 3), t55);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t57 + 4), t56);
                        uint8_t t58 = 0;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t57) + 0, ((uint8_t *)&t51))) t58 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t57) + 1, ((uint8_t *)&t51))) t58 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t57) + 2, ((uint8_t *)&t51))) t58 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t57) + 3, ((uint8_t *)&t51))) t58 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t57) + 4, ((uint8_t *)&t51))) t58 = 1;
                        uint8_t t59 = (uint8_t)(t58);
                        if (t59) {
                            void * t60 = (void *)((uint8_t *)&F.l7);
                            gm_b0_1 t61 = gm_f_new_session_2d945g9_sso7d0d((void *)NULL, (&wn45), NULL, t60);
                            if (gm_unw.kind) {
                                goto gm_ll47;
                            }
                            {
                                {
                                    gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&t62) + 0));
                                    uint8_t t64 = (uint8_t)((t63 == ((uint8_t)10ULL)));
                                    if (!t64) {
                                        goto gm_lb4;
                                    }
                                    void * t65 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t66;
                                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sn2furlv6e7jl));
                                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(3));
                                    gm_t9qkh0rsooc8d t67;
                                    GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)10ULL));
                                    uint8_t t68 = gm_f_refuse_freestanding_j543r5e_sso7d0d((void *)NULL, (&wn45), NULL, t65, t66);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                    if (!t68) {
                                        goto gm_lb4;
                                    }
                                    F.ret = ((uint8_t)1ULL);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll47;
                                }
gm_lb4:;
                            }
gm_lb3:;
                            {
                                {
                                    gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                    uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&t69) + 0));
                                    uint8_t t71 = (uint8_t)((t70 == ((uint8_t)11ULL)));
                                    if (!t71) {
                                        goto gm_lb6;
                                    }
                                    void * t72 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t73;
                                    GM_ST(void *, (uint8_t *)&t73, (void *)(gm_s9r64t1166q1f));
                                    GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(4));
                                    gm_t9qkh0rsooc8d t74;
                                    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)11ULL));
                                    uint8_t t75 = gm_f_refuse_freestanding_j543r5e_sso7d0d((void *)NULL, (&wn45), NULL, t72, t73);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                    if (!t75) {
                                        goto gm_lb6;
                                    }
                                    F.ret = ((uint8_t)1ULL);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll47;
                                }
gm_lb6:;
                            }
gm_lb5:;
                            {
                                {
                                    gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&t76) + 0));
                                    uint8_t t78 = (uint8_t)((t77 == ((uint8_t)12ULL)));
                                    if (!t78) {
                                        goto gm_lb8;
                                    }
                                    void * t79 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t80;
                                    GM_ST(void *, (uint8_t *)&t80, (void *)(gm_srfagufvviad7));
                                    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(5));
                                    gm_t9qkh0rsooc8d t81;
                                    GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)12ULL));
                                    uint8_t t82 = gm_f_refuse_freestanding_j543r5e_sso7d0d((void *)NULL, (&wn45), NULL, t79, t80);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                    if (!t82) {
                                        goto gm_lb8;
                                    }
                                    F.ret = ((uint8_t)1ULL);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll47;
                                }
gm_lb8:;
                            }
gm_lb7:;
                            gm_t9qkh0rsooc8d t83 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&t83) + 0));
                            uint8_t t85 = (uint8_t)((t84 == ((uint8_t)9ULL)));
                            gm_t9qkh0rsooc8d t86;
                            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)9ULL));
                            if (t85) {
                                {
                                    {
                                        uint8_t t87 = (uint8_t)(((((uint8_t *)&F.l7) + 568))[16] != 0);
                                        if (!t87) {
                                            goto gm_lb10;
                                        }
                                        gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 568));
                                        gm_l8 = t88;
                                        gm_b16_8 t89 = gm_l8;
                                        if (gm_pf454qfrpt6r((&wn45), gm_s5lqhiu2bn6of, 7, gm_srcgs96ai7rj93j, 510, 21)) {
                                            goto gm_ll47;
                                        }
                                        if ((GM_LD(uintptr_t, ((uint8_t *)&t89) + 8) != 0 && gm_pf454qfrpt6r((&wn45), GM_LD(void *, ((uint8_t *)&t89)), GM_LD(uintptr_t, ((uint8_t *)&t89) + 8), gm_srcgs96ai7rj93j, 510, 21))) {
                                            goto gm_ll47;
                                        }
                                        if (gm_pf454qfrpt6r((&wn45), gm_so514oj5nbhcu, 1, gm_srcgs96ai7rj93j, 510, 21)) {
                                            goto gm_ll47;
                                        }
                                        F.ret = ((uint8_t)1ULL);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll47;
                                    }
gm_lb10:;
                                }
gm_lb9:;
                            }
                        }
                    }
                    {
                        void * t90 = (void *)((uint8_t *)&F.l3);
                        void * t91 = (void *)((uint8_t *)&F.l4);
                        void * t92 = (void *)((uint8_t *)&gm_l5);
                        gm_b16_8 t93 = gm_l6;
                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 2));
                        gm_t2m69r29vghtq t95;
                        gm_f_loader_on0up0a_sso7d0d((void *)&t95, (void *)NULL, (&wn45), NULL, t90, t91, t92, t93, t94);
                        if (gm_unw.kind) {
                            goto gm_ll47;
                        }
                        F.l9 = t95;
                        memmove((((uint8_t *)&F.l9) + 88), (((uint8_t *)&F.l7) + 440), 64);
                        gm_b16_8 t96 = gm_l0;
                        gm_l10 = t96;
                        gm_t9qkh0rsooc8d t97 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                        gm_t9qkh0rsooc8d t98;
                        GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)6ULL));
                        gm_t9qkh0rsooc8d t99;
                        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)9ULL));
                        gm_t9qkh0rsooc8d t100;
                        GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)10ULL));
                        gm_t9qkh0rsooc8d t101;
                        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)11ULL));
                        gm_t9qkh0rsooc8d t102;
                        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)12ULL));
                        gm_t724v60om7sh5 t103;
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 0), t98);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 1), t99);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 2), t100);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 3), t101);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 4), t102);
                        uint8_t t104 = 0;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t103) + 0, ((uint8_t *)&t97))) t104 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t103) + 1, ((uint8_t *)&t97))) t104 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t103) + 2, ((uint8_t *)&t97))) t104 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t103) + 3, ((uint8_t *)&t97))) t104 = 1;
                        if (gm_eq7nse29dnpe(((uint8_t *)&t103) + 4, ((uint8_t *)&t97))) t104 = 1;
                        uint8_t t105 = (uint8_t)(t104);
                        if (t105) {
                            {
                                gm_b16_8 t106 = gm_l0;
                                void * t107 = (void *)((uint8_t *)&F.l9);
                                gm_t4f862nh4dv5t t108 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l7));
                                gm_f_prepare_packages_tttjqji_sso7d0d((void *)&gm_l23, (void *)NULL, (&wn45), NULL, t106, &t108, t107);
                                if (gm_unw.kind) {
                                    goto gm_ll47;
                                }
                            }
                            uint8_t t109 = (uint8_t)((((uint8_t *)&gm_l23))[120] != 0);
                            if (t109) {
                                memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l23), 120);
                            } else {
                                F.ret = ((uint8_t)1ULL);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                goto gm_ll47;
                            }
                            {
                                gm_tr8dvlu9ik4gj t110 = GM_LD(gm_tr8dvlu9ik4gj, ((uint8_t *)&gm_l22));
                                gm_tctputthhrk9k t111;
                                GM_ST(uint8_t, (uint8_t *)&t111 + 121, 0);
                                GM_ST(uint16_t, (uint8_t *)&t111 + 122, 0);
                                GM_ST(uint32_t, (uint8_t *)&t111 + 124, 0);
                                GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&t111), t110);
                                ((uint8_t *)&t111)[120] = 1;
                                GM_ST(gm_tctputthhrk9k, (((uint8_t *)&F.l7) + 288), t111);
                            }
                            {
                                {
                                    gm_t9qkh0rsooc8d t112 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&t112) + 0));
                                    uint8_t t114 = (uint8_t)((t113 == ((uint8_t)9ULL)));
                                    if (!t114) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l7) + 440) + 24));
                                    gm_b16_8 t116;
                                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_soo4rtckloi4d));
                                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(12));
                                    uint8_t t117 = (gm_eq0iqiubfm7e(((uint8_t *)&t115), ((uint8_t *)&t116)));
                                    if (!t117) {
                                        goto gm_lb12;
                                    }
                                    uint8_t t118 = (uint8_t)(((((uint8_t *)&F.l7) + 288))[120] != 0);
                                    gm_t9qkh0rsooc8d t119;
                                    GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)9ULL));
                                    if (t118) {
                                        memmove(((uint8_t *)&gm_l24), (((uint8_t *)&F.l7) + 288), 120);
                                    } else {
                                        gm_f_extras_joquqpb_sso7d0d((void *)&gm_l24, (void *)NULL, (&wn45), NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll47;
                                        }
                                    }
                                    memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l24), 120);
                                    void * t120 = (void *)((uint8_t *)&gm_l25);
                                    uint8_t t121 = gm_f_is_empty_8l7niee(t120);
                                    uint8_t t122 = (uint8_t)!t121;
                                    if (!t122) {
                                        goto gm_lb12;
                                    }
                                    if (gm_pf454qfrpt6r((&wn45), gm_som446v3b5hhj, 175, gm_srcgs96ai7rj93j, 521, 17)) {
                                        goto gm_ll47;
                                    }
                                    F.ret = ((uint8_t)1ULL);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll47;
                                }
gm_lb12:;
                            }
gm_lb11:;
                        }
                        {
                            {
                                uint8_t t123 = (uint8_t)(((((uint8_t *)&F.l7) + 168))[16] != 0);
                                if (!t123) {
                                    goto gm_lb14;
                                }
                                gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 168));
                                gm_l11 = t124;
                                {
                                    gm_b16_8 t125 = gm_l0;
                                    gm_f_find_root_kjnm6hf_sso7d0d((void *)&gm_l26, (void *)NULL, (&wn45), NULL, t125);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                }
                                uint8_t t126 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
                                if (t126) {
                                    gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
                                    gm_l12 = t127;
                                } else {
                                    if (gm_pf454qfrpt6r((&wn45), gm_srbaplcuib5iq, 88, gm_srcgs96ai7rj93j, 529, 17)) {
                                        goto gm_ll47;
                                    }
                                    F.ret = ((uint8_t)2ULL);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll47;
                                }
                                {
                                    gm_b16_8 t128 = gm_l12;
                                    gm_b16_8 t129 = gm_l11;
                                    gm_tv37d3dpt2opu t130 = GM_LD(gm_tv37d3dpt2opu, (((uint8_t *)&F.l9) + 376));
                                    gm_f_dependency_dir_grk9phj_sso7d0d((void *)&gm_l28, (void *)NULL, (&wn45), NULL, t128, &t130, t129);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                }
                                uint8_t t131 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                if (t131) {
                                    gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
                                    gm_l27 = t132;
                                } else {
                                    gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
                                    gm_l13 = t133;
                                    gm_b16_8 t134 = gm_l13;
                                    if (gm_pf454qfrpt6r((&wn45), gm_s5lqhiu2bn6of, 7, gm_srcgs96ai7rj93j, 533, 17)) {
                                        goto gm_ll47;
                                    }
                                    if ((GM_LD(uintptr_t, ((uint8_t *)&t134) + 8) != 0 && gm_pf454qfrpt6r((&wn45), GM_LD(void *, ((uint8_t *)&t134)), GM_LD(uintptr_t, ((uint8_t *)&t134) + 8), gm_srcgs96ai7rj93j, 533, 17))) {
                                        goto gm_ll47;
                                    }
                                    if (gm_pf454qfrpt6r((&wn45), gm_so514oj5nbhcu, 1, gm_srcgs96ai7rj93j, 533, 17)) {
                                        goto gm_ll47;
                                    }
                                    F.ret = ((uint8_t)2ULL);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll47;
                                }
                                gm_b16_8 t135 = gm_l27;
                                gm_l10 = t135;
                                goto gm_lb13;
                            }
gm_lb14:;
                        }
gm_lb13:;
                    }
                    {
                        gm_t9qkh0rsooc8d t136 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                        uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&t136) + 0));
                        uint8_t t138 = (uint8_t)((t137 == ((uint8_t)2ULL)));
                        gm_t9qkh0rsooc8d t139;
                        GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)2ULL));
                        if (t138) {
                            {
                                {
                                    void * t140 = (void *)((uint8_t *)&F.l9);
                                    gm_b16_8 t141 = gm_l10;
                                    gm_f_load_modules_2vujekg_sso7d0d((void *)&gm_l29, (void *)NULL, (&wn45), NULL, t140, t141);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                    uint8_t t142 = (uint8_t)((((uint8_t *)&gm_l29))[16] != 0);
                                    if (!t142) {
                                        goto gm_lb16;
                                    }
                                    gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l29));
                                    gm_l14 = t143;
                                    gm_b16_8 t144 = gm_l14;
                                    gm_pfmaojsuds6a((&wn45), t144, gm_srcgs96ai7rj93j, 538, 48);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                    goto gm_lb15;
                                }
gm_lb16:;
                            }
gm_lb15:;
                            void * t145 = (void *)((uint8_t *)&F.l3);
                            void * t146 = (void *)((uint8_t *)&F.l4);
                            gm_t9qkh0rsooc8d t147 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l7) + 1));
                            gm_b0_1 t148 = gm_f_render_36ljhn0_sso7d0d((void *)NULL, (&wn45), NULL, t145, t146, t147);
                            if (gm_unw.kind) {
                                goto gm_ll47;
                            }
                            void * t149 = (void *)((uint8_t *)&F.l4);
                            uint8_t t150 = gm_f_has_errors_if7ai0m(t149);
                            if (t150) {
                                gm_l30 = ((uint8_t)1ULL);
                            } else {
                                gm_l30 = ((uint8_t)0ULL);
                            }
                            uint8_t t151 = gm_l30;
                            F.ret = t151;
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                            goto gm_ll47;
                        }
                        gm_l15 = ((uint8_t)0ULL);
                        void * t152 = (void *)((uint8_t *)&F.l9);
                        gm_b16_8 t153 = gm_l6;
                        gm_b16_8 t154 = gm_f_core_root_d5ufjkm_sso7d0d((void *)NULL, (&wn45), NULL, t153);
                        if (gm_unw.kind) {
                            goto gm_ll47;
                        }
                        gm_t9qkh0rsooc8d t155 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l7) + 4));
                        gm_b16_8 t156 = gm_f_mode_name_vpt4nrc(t155);
                        uint8_t t157 = gm_f_load_core_du4go5i_sso7d0d((void *)NULL, (&wn45), NULL, t152, t154, t156);
                        if (gm_unw.kind) {
                            goto gm_ll47;
                        }
                        if (t157) {
                            {
                                void * t158 = (void *)((uint8_t *)&F.l9);
                                gm_tn2f14g83nujs t159;
                                gm_f_sema_r1nlnnm_sso7d0d((void *)&t159, (void *)NULL, (&wn45), NULL, t158);
                                if (gm_unw.kind) {
                                    goto gm_ll47;
                                }
                                F.l16 = t159;
                            }
                            {
                                gm_b16_8 t160;
                                GM_ST(void *, (uint8_t *)&t160, (void *)(gm_sso5146mra52j));
                                GM_ST(uintptr_t, (uint8_t *)&t160 + 8, (uintptr_t)(17));
                                gm_node *pn161 = gm_find((&wn45), 621690230);
                                if (!pn161) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 545, 29);
                                gm_th2lqbo77pvsc t162;
                                if (pn161->kind == GM_NATIVE) {
                                    const uint8_t *ev; size_t evn;
                                    bool evok = gm_env_var(GM_LD(void *, &t160), GM_LD(uintptr_t, (uint8_t *)&t160 + 8), &ev, &evn);
                                    gm_b16_8 t163;
                                    GM_ST(void *, (uint8_t *)&t163, (void *)(ev));
                                    GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(evn));
                                    gm_th2lqbo77pvsc t164;
                                    GM_ST(uint8_t, (uint8_t *)&t164 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t164 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t164 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t164), t163);
                                    ((uint8_t *)&t164)[16] = 1;
                                    gm_th2lqbo77pvsc t165;
                                    memset(&t165, 0, sizeof t165);
                                    t162 = evok ? t164 : t165;
                                } else {
                                    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn161->clauses[1])((void *)&t162, pn161->env, pn161->hctx, pn161, t160);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll47;
                                }
                                gm_l32 = t162;
                            }
                            {
                                {
                                    uint8_t t166 = (uint8_t)((((uint8_t *)&gm_l32))[16] != 0);
                                    if (t166) {
                                        goto gm_lb18;
                                    }
                                    gm_l31 = ((uint8_t)0);
                                    goto gm_lb17;
                                }
gm_lb18:;
                                {
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb17;
                                }
gm_lb19:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 545, 29);
                            }
gm_lb17:;
                            uint8_t t167 = gm_l31;
                            GM_ST(uint8_t, (((uint8_t *)&F.l16) + 2556), t167);
                            void * t168 = (void *)((uint8_t *)&F.l16);
                            gm_f_install_db2gf1l(t168);
                            void * t169 = (void *)((uint8_t *)&F.l16);
                            gm_b0_1 t170 = gm_f_resolve_ambient_6orl0vo_sso7d0d((void *)NULL, (&wn45), NULL, t169);
                            if (gm_unw.kind) {
                                goto gm_ll47;
                            }
                            {
                                {
                                    void * t171 = (void *)((uint8_t *)&F.l9);
                                    gm_b16_8 t172 = gm_l10;
                                    gm_tf5srh4mp4b3i t173 = gm_f_load_root_af4ud7b_sso7d0d((void *)NULL, (&wn45), NULL, t171, t172);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                    gm_l33 = t173;
                                    uint8_t t174 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                                    if (!t174) {
                                        goto gm_lb21;
                                    }
                                    uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                    gm_l17 = t175;
                                    uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 104));
                                    if (t176) {
                                        void * t177 = (void *)((uint8_t *)&F.l9);
                                        uint64_t t178 = gm_l17;
                                        gm_b0_1 t179 = gm_f_load_package_modules_t4hh6gf_sso7d0d((void *)NULL, (&wn45), NULL, t177, t178);
                                        if (gm_unw.kind) {
                                            goto gm_ll47;
                                        }
                                    }
                                    void * t180 = (void *)((uint8_t *)&F.l16);
                                    gm_b0_1 t181 = gm_f_resolve_declarations_vrpg1fl_sso7d0d((void *)NULL, (&wn45), NULL, t180);
                                    if (gm_unw.kind) {
                                        goto gm_ll47;
                                    }
                                    gm_t9qkh0rsooc8d t182 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                    uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&t182) + 0));
                                    uint8_t t184 = (uint8_t)((t183 == ((uint8_t)3ULL)));
                                    gm_t9qkh0rsooc8d t185;
                                    GM_ST(uint8_t, ((uint8_t *)&t185 + 0), ((uint8_t)3ULL));
                                    if (t184) {
                                        void * t186 = (void *)((uint8_t *)&F.l16);
                                        gm_b0_1 t187 = gm_f_check_consts_fsj0q4a_sso7d0d((void *)NULL, (&wn45), NULL, t186);
                                        if (gm_unw.kind) {
                                            goto gm_ll47;
                                        }
                                        void * t188 = (void *)((uint8_t *)&F.l16);
                                        gm_b16_8 t189 = gm_f_decl_dump_iah0p30_sso7d0d((void *)NULL, (&wn45), NULL, t188);
                                        if (gm_unw.kind) {
                                            goto gm_ll47;
                                        }
                                        gm_pfmaojsuds6a((&wn45), t189, gm_srcgs96ai7rj93j, 554, 21);
                                        if (gm_unw.kind) {
                                            goto gm_ll47;
                                        }
                                    } else {
                                        gm_t9qkh0rsooc8d t190 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                        gm_t9qkh0rsooc8d t191;
                                        GM_ST(uint8_t, ((uint8_t *)&t191 + 0), ((uint8_t)11ULL));
                                        gm_t9qkh0rsooc8d t192;
                                        GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)12ULL));
                                        gm_t0am46iohlpol t193;
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 0), t191);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 1), t192);
                                        uint8_t t194 = 0;
                                        if (gm_eq7nse29dnpe(((uint8_t *)&t193) + 0, ((uint8_t *)&t190))) t194 = 1;
                                        if (gm_eq7nse29dnpe(((uint8_t *)&t193) + 1, ((uint8_t *)&t190))) t194 = 1;
                                        uint8_t t195 = (uint8_t)(t194);
                                        if (t195) {
                                            gm_l34 = ((uint8_t)1);
                                        } else {
                                            gm_t9qkh0rsooc8d t196 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                            gm_t9qkh0rsooc8d t197;
                                            GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)6ULL));
                                            gm_t9qkh0rsooc8d t198;
                                            GM_ST(uint8_t, ((uint8_t *)&t198 + 0), ((uint8_t)4ULL));
                                            gm_t9qkh0rsooc8d t199;
                                            GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)5ULL));
                                            gm_tk22flr9mh3ql t200;
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t200 + 0), t197);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t200 + 1), t198);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t200 + 2), t199);
                                            uint8_t t201 = 0;
                                            if (gm_eq7nse29dnpe(((uint8_t *)&t200) + 0, ((uint8_t *)&t196))) t201 = 1;
                                            if (gm_eq7nse29dnpe(((uint8_t *)&t200) + 1, ((uint8_t *)&t196))) t201 = 1;
                                            if (gm_eq7nse29dnpe(((uint8_t *)&t200) + 2, ((uint8_t *)&t196))) t201 = 1;
                                            uint8_t t202 = (uint8_t)(t201);
                                            if (t202) {
                                                void * t203 = (void *)((uint8_t *)&F.l9);
                                                uint64_t t204 = gm_l17;
                                                gm_b16_8 t205;
                                                GM_ST(void *, (uint8_t *)&t205, (void *)(gm_sog4rksrmsqd2));
                                                GM_ST(uintptr_t, (uint8_t *)&t205 + 8, (uintptr_t)(4));
                                                gm_tf5srh4mp4b3i t206 = gm_f_lookup_59juqoo(t203, t204, t205);
                                                gm_l37 = t206;
                                                {
                                                    {
                                                        uint8_t t207 = (uint8_t)((((uint8_t *)&gm_l37))[8] != 0);
                                                        if (t207) {
                                                            goto gm_lb23;
                                                        }
                                                        gm_l36 = ((uint8_t)1);
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                    {
                                                        gm_l36 = ((uint8_t)0);
                                                        goto gm_lb22;
                                                    }
gm_lb24:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 558, 107);
                                                }
gm_lb22:;
                                                uint8_t t208 = gm_l36;
                                                gm_l35 = t208;
                                            } else {
                                                gm_l35 = ((uint8_t)0);
                                            }
                                            uint8_t t209 = gm_l35;
                                            gm_l34 = t209;
                                        }
                                        uint8_t t210 = gm_l34;
                                        gm_l18 = t210;
                                        void * t211 = (void *)((uint8_t *)&F.l16);
                                        uint64_t t212 = gm_l17;
                                        uint8_t t213 = gm_l18;
                                        gm_b0_1 t214 = gm_f_check_program_rltsqqp_sso7d0d((void *)NULL, (&wn45), NULL, t211, t212, t213);
                                        if (gm_unw.kind) {
                                            goto gm_ll47;
                                        }
                                        void * t215 = (void *)((uint8_t *)&F.l4);
                                        uint8_t t216 = gm_f_has_errors_if7ai0m(t215);
                                        gm_l19 = t216;
                                        {
                                            {
                                                uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 224));
                                                if (!t217) {
                                                    goto gm_lb26;
                                                }
                                                uint8_t t218 = gm_l19;
                                                uint8_t t219 = (uint8_t)!t218;
                                                if (!t219) {
                                                    goto gm_lb26;
                                                }
                                                gm_t9qkh0rsooc8d t220 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l7));
                                                gm_t9qkh0rsooc8d t221;
                                                GM_ST(uint8_t, ((uint8_t *)&t221 + 0), ((uint8_t)6ULL));
                                                gm_t9qkh0rsooc8d t222;
                                                GM_ST(uint8_t, ((uint8_t *)&t222 + 0), ((uint8_t)9ULL));
                                                gm_t9qkh0rsooc8d t223;
                                                GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)10ULL));
                                                gm_tk22flr9mh3ql t224;
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 0), t221);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 1), t222);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 2), t223);
                                                uint8_t t225 = 0;
                                                if (gm_eq7nse29dnpe(((uint8_t *)&t224) + 0, ((uint8_t *)&t220))) t225 = 1;
                                                if (gm_eq7nse29dnpe(((uint8_t *)&t224) + 1, ((uint8_t *)&t220))) t225 = 1;
                                                if (gm_eq7nse29dnpe(((uint8_t *)&t224) + 2, ((uint8_t *)&t220))) t225 = 1;
                                                uint8_t t226 = (uint8_t)(t225);
                                                if (!t226) {
                                                    goto gm_lb26;
                                                }
                                                void * t227 = (void *)((uint8_t *)&F.l16);
                                                gm_b16_8 t228 = gm_l10;
                                                void * t229 = (void *)((uint8_t *)&F.l4);
                                                gm_b0_1 t230 = gm_f_report_notes_df40tjv_sso7d0d((void *)NULL, (&wn45), NULL, t227, t228, t229);
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                                goto gm_lb25;
                                            }
gm_lb26:;
                                        }
gm_lb25:;
                                        void * t231 = (void *)((uint8_t *)&F.l3);
                                        void * t232 = (void *)((uint8_t *)&F.l4);
                                        gm_t9qkh0rsooc8d t233 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l7) + 1));
                                        gm_b0_1 t234 = gm_f_render_36ljhn0_sso7d0d((void *)NULL, (&wn45), NULL, t231, t232, t233);
                                        if (gm_unw.kind) {
                                            goto gm_ll47;
                                        }
                                        uint8_t t235 = gm_l19;
                                        if (t235) {
                                            F.ret = ((uint8_t)1ULL);
                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                            goto gm_ll47;
                                        }
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t236 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                                        uint8_t t237 = (uint8_t)(t236 == ((uint8_t)11ULL));
                                                        if (!t237) {
                                                            goto gm_lb30;
                                                        }
                                                        goto gm_lb29;
                                                    }
gm_lb30:;
                                                    {
                                                        uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                                        uint8_t t239 = (uint8_t)(t238 == ((uint8_t)12ULL));
                                                        if (!t239) {
                                                            goto gm_lb31;
                                                        }
                                                        goto gm_lb29;
                                                    }
gm_lb31:;
                                                    goto gm_lb28;
                                                }
gm_lb29:;
                                                void * t240 = (void *)((uint8_t *)&F.l16);
                                                gm_b16_8 t241 = gm_l10;
                                                uint8_t t242 = gm_f_run_6mplkoc_sso7d0d((void *)NULL, (&wn45), NULL, t240, t241, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l7)));
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                                gm_l15 = t242;
                                                goto gm_lb27;
                                            }
gm_lb28:;
                                            {
                                                uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                                uint8_t t244 = (uint8_t)(t243 == ((uint8_t)4ULL));
                                                if (!t244) {
                                                    goto gm_lb32;
                                                }
                                                void * t245 = (void *)((uint8_t *)&F.l16);
                                                gm_b16_8 t246 = gm_f_tir_dump_ppa6e9g_sso7d0d((void *)NULL, (&wn45), NULL, t245);
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                                gm_pfmaojsuds6a((&wn45), t246, gm_srcgs96ai7rj93j, 567, 33);
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                                goto gm_lb27;
                                            }
gm_lb32:;
                                            {
                                                uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                                uint8_t t248 = (uint8_t)(t247 == ((uint8_t)5ULL));
                                                if (!t248) {
                                                    goto gm_lb33;
                                                }
                                                void * t249 = (void *)((uint8_t *)&F.l16);
                                                gm_t9qkh0rsooc8d t250 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l7) + 4));
                                                uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&t250) + 0));
                                                uint8_t t252 = (uint8_t)((t251 == ((uint8_t)1ULL)));
                                                gm_t9qkh0rsooc8d t253;
                                                GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)1ULL));
                                                gm_b16_8 t254 = gm_f_program_dump_1hbikmr_sso7d0d((void *)NULL, (&wn45), NULL, t249, t252);
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                                gm_pfmaojsuds6a((&wn45), t254, gm_srcgs96ai7rj93j, 568, 33);
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                                goto gm_lb27;
                                            }
gm_lb33:;
                                            {
                                                uint8_t t255 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                                uint8_t t256 = (uint8_t)(t255 == ((uint8_t)9ULL));
                                                if (!t256) {
                                                    goto gm_lb34;
                                                }
                                                void * t257 = (void *)((uint8_t *)&F.l16);
                                                uint64_t t258 = gm_l17;
                                                gm_b16_8 t259 = gm_l10;
                                                uint8_t t260 = gm_f_build_vkmrjt3_sso7d0d((void *)NULL, (&wn45), NULL, t257, t258, t259, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l7)));
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                                uint8_t t261 = (uint8_t)!t260;
                                                if (t261) {
                                                    gm_l15 = ((uint8_t)1ULL);
                                                }
                                                goto gm_lb27;
                                            }
gm_lb34:;
                                            {
                                                uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                                uint8_t t263 = (uint8_t)(t262 == ((uint8_t)10ULL));
                                                if (!t263) {
                                                    goto gm_lb35;
                                                }
                                                uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 56));
                                                if (t264) {
                                                    void * t265 = (void *)((uint8_t *)&F.l16);
                                                    uint64_t t266 = gm_l17;
                                                    gm_b16_8 t267 = gm_l10;
                                                    uint8_t t268 = gm_f_run_interp_t6l3qao_sso7d0d((void *)NULL, (&wn45), NULL, t265, t266, t267, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l7)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    gm_l38 = t268;
                                                } else {
                                                    void * t269 = (void *)((uint8_t *)&F.l16);
                                                    uint64_t t270 = gm_l17;
                                                    gm_b16_8 t271 = gm_l10;
                                                    uint8_t t272 = gm_f_run_dg4eogs_sso7d0d((void *)NULL, (&wn45), NULL, t269, t270, t271, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l7)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    gm_l38 = t272;
                                                }
                                                uint8_t t273 = gm_l38;
                                                gm_l15 = t273;
                                                goto gm_lb27;
                                            }
gm_lb35:;
                                            {
                                                goto gm_lb27;
                                            }
gm_lb36:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 565, 21);
                                        }
gm_lb27:;
                                    }
                                    goto gm_lb20;
                                }
gm_lb21:;
                            }
gm_lb20:;
                        }
                    }
                    {
                        {
                            {
                                void * t274 = (void *)((uint8_t *)&F.l4);
                                uint8_t t275 = gm_f_has_errors_if7ai0m(t274);
                                if (!t275) {
                                    goto gm_lb38;
                                }
                                uint8_t t276 = gm_l15;
                                uint8_t t277 = ((t276 == ((uint8_t)0ULL)));
                                if (!t277) {
                                    goto gm_lb38;
                                }
                                gm_l15 = ((uint8_t)1ULL);
                                goto gm_lb37;
                            }
gm_lb38:;
                        }
gm_lb37:;
                        void * t278 = (void *)((uint8_t *)&F.l3);
                        void * t279 = (void *)((uint8_t *)&F.l4);
                        gm_t9qkh0rsooc8d t280 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l7) + 1));
                        gm_b0_1 t281 = gm_f_render_36ljhn0_sso7d0d((void *)NULL, (&wn45), NULL, t278, t279, t280);
                        if (gm_unw.kind) {
                            goto gm_ll47;
                        }
                        uint8_t t282 = gm_l15;
                        F.ret = t282;
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                        goto gm_ll47;
                    }
                }
                goto gm_ls283;
gm_ll47:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
                gm_unw.kind = GM_NONE; goto we46; }
                goto gm_ld40_1;
gm_ls283:;
gm_lb2:;
                F.w0 = gm_l21;
we46:;
                gm_l21 = F.w0;
            }
            {
                uint8_t t284 = gm_l21;
                gm_l20 = t284;
            }
        }
        {
            void * t286 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_sejdpqv(t286);
        }
        goto gm_ls287;
gm_ld40_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t289 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_sejdpqv(t289);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls287:;
gm_lb1:;
    }
    {
        uint8_t t290 = gm_l20;
        F.ret = t290;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_main_6cov5v1(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_main_6cov5v1 F;
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        void * t5 = gm_x_calloc_2ucrv2u(((uint64_t)1ULL), ((uint64_t)1073741824ULL));
        F.l2 = t5;
        uint8_t t6 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l2)) != 0);
        if (t6) {
            void * t7 = GM_LD(void *, ((uint8_t *)&F.l2));
            F.l0 = t7;
        } else {
            gm_b0_1 t8 = gm_f_compiler_main_rh1a7t4((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_th881cfrl0kco t9;
        gm_f_scheduler_p4n24jh((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_ld4_1;
        }
        F.l1 = t9;
        void * t10 = F.l0;
        uint64_t t11 = ((uintptr_t)((uint64_t)1073741824ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t10 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        {
            gm_with gw13; memset(&gw13, 0, sizeof gw13);
            void * t14 = (void *)((uint8_t *)&F.l1);
            void * t15 = t14;
            gm_node wn16 = {.eff = 1597678050, .kind = GM_DECL, .clauses = gm_hd3ip07hju0a, .env = (void *)&t15, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = &gw13, .next = cx};
            gw13.body_cx = (&wn16);
            gm_fiber *fb23 = gm_fiber_new(&gw13, (uint8_t *)GM_LD(void *, ((uint8_t *)&t12)), GM_LD(uintptr_t, ((uint8_t *)&t12) + 8), gm_wb_main_6cov5v1_0_17, 0, gm_srcgs96ai7rj93j, 151, 5);
            fb23->frame = &F; fb23->env = env; fb23->inst = inst; fb23->cx = (&wn16);
            gm_with_go(&gw13, fb23);
            for (;;) {
                if (gw13.event == GM_EV_PERFORM) {
                    gm_with_clause(&gw13);
                    if (gm_unw.kind == GM_RESUME) { gm_unw.kind = GM_NONE; gm_with_go(&gw13, gw13.next); continue; }
                    gm_with_end(&gw13, !(gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0), gm_srcgs96ai7rj93j, 151, 5);
                } else if (gw13.event_fiber == fb23 && !gm_unw.kind) {
                    gm_with_end(&gw13, false, gm_srcgs96ai7rj93j, 151, 5);
                    goto gm_lb2;
                } else {
                    if (!gm_unw.kind) gm_trap("a fiber's function returned", gm_srcgs96ai7rj93j, 151, 5);
                    gm_with_end(&gw13, true, gm_srcgs96ai7rj93j, 151, 5);
                }
                if (!gm_unw.kind) gm_trap("internal error: a `ctl` clause finished normally", gm_srcgs96ai7rj93j, 151, 5);
                goto gm_ll25;
gm_ll25:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
                gm_unw.kind = GM_NONE; goto we24; }
                goto gm_ld4_2;
            }
        }
we24:;
gm_lb2:;
    }
    {
        void * t27 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_ab943ap(t27);
    }
    {
        void * t29 = F.l0;
        gm_x_free_evc6tnk(t29);
    }
    goto gm_ls30;
gm_ld4_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t32 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_ab943ap(t32);
        gm_unw = gm_saved;
    }
gm_ld4_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t34 = F.l0;
        gm_x_free_evc6tnk(t34);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls30:;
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
inline __attribute__((aligned(4))) uint64_t gm_f_parse_jobs_e7r1uqv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_jobs_e7r1uqv F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 295u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tutnubt6u4hoq gm_l2;
    uint64_t gm_l3;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfdbfrv46lihd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(1));
    uint8_t t4 = gm_f_contains_gkki4kq(t2, t3);
    if (t4) {
        gm_b16_8 t5 = gm_l0;
        gm_tnpifv20irnph t6;
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
        gm_b16_8 t7 = gm_f_format_l7u3cq2((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    gm_b16_8 t9 = gm_l0;
    gm_f_parse_int_3ce02np((void *)&gm_l2, t9);
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t10) {
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l1 = t11;
    } else {
        gm_b16_8 t12 = gm_l0;
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_l7u3cq2((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    uint64_t t16 = gm_l1;
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        uint32_t t18 = gm_f_cpu_count_0o5882g();
        uint64_t t19 = (uint64_t)t18;
        gm_l3 = t19;
    } else {
        uint64_t t20 = gm_l1;
        gm_l3 = t20;
    }
    uint64_t t21 = gm_l3;
    F.ret = t21;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_parse_timeout_4hlkio8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_timeout_4hlkio8 F;
    gm_b16_8 gm_l0; /* text */
    double gm_l1; /* seconds */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    double gm_l2;
    gm_tspt3vn9ljcnd gm_l3;
    gm_b16_8 t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sfdbfrv46lihd));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(1));
    uint8_t t6 = gm_f_contains_gkki4kq(t4, t5);
    if (t6) {
        gm_l1 = ((double)0e0);
    } else {
        gm_b16_8 t7 = gm_l0;
        gm_f_parse_float_17hgksa((void *)&gm_l3, t7);
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t8) {
            double t9 = GM_LD(double, (((uint8_t *)&gm_l3) + 8));
            gm_l2 = t9;
        } else {
            gm_l2 = ((double)0e0);
        }
        double t10 = gm_l2;
        gm_l1 = t10;
    }
    {
        {
            double t11 = gm_l1;
            uint8_t t12 = (t11 > ((double)0e0));
            if (!t12) {
                goto gm_lb2;
            }
            double t13 = gm_l1;
            uint8_t t14 = (t13 < ((double)1e9));
            if (!t14) {
                goto gm_lb2;
            }
            double t15 = gm_l1;
            F.ret = t15;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t16 = gm_l0;
    gm_tnpifv20irnph t17;
    GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t16);
    gm_b16_8 t18 = gm_f_format_tt07921((void *)NULL, cx, NULL, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
    gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_prepare_packages_tttjqji(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2) {
    struct gm_fr_prepare_packages_tttjqji F;
    gm_b16_8 gm_l0; /* input */
    void * gm_l2; /* l */
    GM_STACK_CHECK(&F, 373u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_tdsi8a7qahakk gm_l4;
    {
        gm_b16_8 t2 = gm_l0;
        uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 192));
        uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 193));
        gm_tqs5p4n2tq19v t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 1), t4);
        gm_th2lqbo77pvsc t6 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l1) + 200));
        gm_f_prepare_build_b1lg1n1((void *)&gm_l4, (void *)NULL, cx, NULL, t2, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l4))[168] != 0);
    if (t7) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l4), 168);
    } else {
        memset(&(*(gm_tctputthhrk9k *)gm_out), 0, sizeof (*(gm_tctputthhrk9k *)gm_out));
        goto gm_fdone;
    }
    {
        void * t8 = gm_l2;
        memmove((((uint8_t *)t8) + 376), ((uint8_t *)&F.l3), 48);
    }
    {
        gm_tr8dvlu9ik4gj t9 = GM_LD(gm_tr8dvlu9ik4gj, (((uint8_t *)&F.l3) + 48));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tctputthhrk9k *)gm_out) + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tctputthhrk9k *)gm_out) + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tctputthhrk9k *)gm_out) + 124, 0);
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&(*(gm_tctputthhrk9k *)gm_out)), t9);
        ((uint8_t *)&(*(gm_tctputthhrk9k *)gm_out))[120] = 1;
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
inline __attribute__((aligned(4))) void gm_f_prepare_packages_tttjqji_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2) {
    struct gm_fr_prepare_packages_tttjqji F;
    gm_b16_8 gm_l0; /* input */
    void * gm_l2; /* l */
    GM_STACK_CHECK(&F, 373u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_tdsi8a7qahakk gm_l4;
    {
        gm_b16_8 t2 = gm_l0;
        uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 192));
        uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 193));
        gm_tqs5p4n2tq19v t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 1), t4);
        gm_th2lqbo77pvsc t6 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l1) + 200));
        gm_f_prepare_build_b1lg1n1_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t2, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l4))[168] != 0);
    if (t7) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l4), 168);
    } else {
        memset(&(*(gm_tctputthhrk9k *)gm_out), 0, sizeof (*(gm_tctputthhrk9k *)gm_out));
        goto gm_fdone;
    }
    {
        void * t8 = gm_l2;
        memmove((((uint8_t *)t8) + 376), ((uint8_t *)&F.l3), 48);
    }
    {
        gm_tr8dvlu9ik4gj t9 = GM_LD(gm_tr8dvlu9ik4gj, (((uint8_t *)&F.l3) + 48));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tctputthhrk9k *)gm_out) + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tctputthhrk9k *)gm_out) + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tctputthhrk9k *)gm_out) + 124, 0);
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&(*(gm_tctputthhrk9k *)gm_out)), t9);
        ((uint8_t *)&(*(gm_tctputthhrk9k *)gm_out))[120] = 1;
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
__attribute__((aligned(4))) gm_t0tkvhfruj18c gm_f_process_file_igvmu0h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2) {
    struct gm_fr_process_file_igvmu0h F;
    gm_b16_8 gm_l0; /* path */
    void * gm_l2; /* lint_opts */
    gm_b16_8 gm_l4; /* e */
    gm_b16_8 gm_l5; /* text */
    uint32_t gm_l8; /* id */
    uint32_t gm_l12; /* next_id */
    gm_t08olq97rscn3 gm_l13; /* tree */
    GM_STACK_CHECK(&F, 1458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_t0tkvhfruj18c gm_l14;
    gm_tl572d7579hns gm_l15;
    uint8_t gm_l16;
    gm_t5uv522f0p612 gm_l17;
    gm_t0tkvhfruj18c gm_l18;
    gm_t0tkvhfruj18c gm_l19;
    {
        {
            memmove(((uint8_t *)&F.l3), ((uint8_t *)a1), 592);
        }
        gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)6ULL));
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)10ULL));
        gm_t9qkh0rsooc8d t13;
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t14;
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t16;
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)8ULL));
        gm_t6ofeqo2h242p t17;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 0), t10);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 1), t11);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 2), t12);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 3), t13);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 4), t14);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 5), t15);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 6), t16);
        uint8_t t18 = 0;
        if (gm_eq7nse29dnpe(((uint8_t *)&t17) + 0, ((uint8_t *)&t9))) t18 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t17) + 1, ((uint8_t *)&t9))) t18 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t17) + 2, ((uint8_t *)&t9))) t18 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t17) + 3, ((uint8_t *)&t9))) t18 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t17) + 4, ((uint8_t *)&t9))) t18 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t17) + 5, ((uint8_t *)&t9))) t18 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t17) + 6, ((uint8_t *)&t9))) t18 = 1;
        uint8_t t19 = (uint8_t)(t18);
        if (t19) {
            gm_b16_8 t20 = gm_l0;
            void * t21 = (void *)((uint8_t *)&F.l3);
            gm_f_apply_build_settings_bc3dtmk((void *)&gm_l15, (void *)NULL, cx, NULL, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
            if (t22) {
            } else {
                gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                gm_l4 = t23;
                gm_b16_8 t24 = gm_l4;
                if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcgs96ai7rj93j, 423, 13)) {
                    goto gm_lad;
                }
                if ((GM_LD(uintptr_t, ((uint8_t *)&t24) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t24)), GM_LD(uintptr_t, ((uint8_t *)&t24) + 8), gm_srcgs96ai7rj93j, 423, 13))) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcgs96ai7rj93j, 423, 13)) {
                    goto gm_lad;
                }
                gm_t0tkvhfruj18c t25;
                GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t25 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 8, 0);
                ((uint8_t *)&t25)[0] = 0;
                GM_ST(uint8_t, ((uint8_t *)&t25 + 4), ((uint8_t)1ULL));
                F.ret = t25;
                goto gm_fret;
            }
        }
        gm_t9qkh0rsooc8d t26 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t28;
        GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)8ULL));
        gm_t0am46iohlpol t29;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 0), t27);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 1), t28);
        uint8_t t30 = 0;
        if (gm_eq7nse29dnpe(((uint8_t *)&t29) + 0, ((uint8_t *)&t26))) t30 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t29) + 1, ((uint8_t *)&t26))) t30 = 1;
        uint8_t t31 = (uint8_t)(t30);
        if (t31) {
            {
                {
                    uint8_t t32 = (uint8_t)(((((uint8_t *)&F.l3) + 416))[16] != 0);
                    if (t32) {
                        goto gm_lb3;
                    }
                    gm_l16 = ((uint8_t)0);
                    goto gm_lb2;
                }
gm_lb3:;
                {
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb2;
                }
gm_lb4:;
                gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 429, 12);
            }
gm_lb2:;
            uint8_t t33 = gm_l16;
            if (t33) {
                void * t34 = (void *)((uint8_t *)&F.l3);
                gm_b0_1 t35 = gm_f_new_session_2d945g9((void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t36 = gm_l0;
            void * t37 = gm_l2;
            uint8_t t38 = gm_f_lint_or_fix_2e18k8s((void *)NULL, cx, NULL, t36, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)), t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t0tkvhfruj18c t39;
            GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
            GM_ST(uint8_t, (uint8_t *)&t39 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t39 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t39 + 8, 0);
            ((uint8_t *)&t39)[0] = 0;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 4), t38);
            F.ret = t39;
            goto gm_fret;
        }
        gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t41;
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)0ULL));
        gm_t9qkh0rsooc8d t42;
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)1ULL));
        gm_t0am46iohlpol t43;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 0), t41);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 1), t42);
        uint8_t t44 = 0;
        if (gm_eq7nse29dnpe(((uint8_t *)&t43) + 0, ((uint8_t *)&t40))) t44 = 1;
        if (gm_eq7nse29dnpe(((uint8_t *)&t43) + 1, ((uint8_t *)&t40))) t44 = 1;
        uint8_t t45 = (uint8_t)(!t44);
        if (t45) {
            gm_b16_8 t46 = gm_l0;
            uint8_t t47 = gm_f_load_program_4cvaa3s((void *)NULL, cx, NULL, t46, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t0tkvhfruj18c t48;
            GM_ST(uint8_t, (uint8_t *)&t48 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t48 + 2, 0);
            GM_ST(uint8_t, (uint8_t *)&t48 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t48 + 6, 0);
            GM_ST(uint32_t, (uint8_t *)&t48 + 8, 0);
            ((uint8_t *)&t48)[0] = 0;
            GM_ST(uint8_t, ((uint8_t *)&t48 + 4), t47);
            F.ret = t48;
            goto gm_fret;
        }
        {
            gm_b16_8 t49 = gm_l0;
            gm_f_read_all_r9rh9qd((void *)&gm_l17, (void *)NULL, cx, NULL, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
        if (t50) {
        } else {
            gm_toe5fmr3vvf4d t51 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l17) + 8));
            gm_t0tkvhfruj18c t52;
            GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t52 + 2, 0);
            ((uint8_t *)&t52)[0] = 1;
            GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t52 + 4), t51);
            F.ret = t52;
            goto gm_fret;
        }
        gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
        gm_l5 = t53;
        {
            gm_tjt4ka19str13 t54;
            gm_f_new_jr5ejs0((void *)&t54, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            F.l6 = t54;
        }
        {
            void * t55 = (void *)((uint8_t *)&F.l6);
            gm_t3mf58gv9kf3n t56 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t55));
            gm_t3mf58gv9kf3n t57 = t56;
            gm_node wn58 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t57, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            {
                gm_tin97tt4ud0s1 t61;
                gm_f_source_map_4v8dg4b_sso7d0d((void *)&t61, (void *)NULL, (&wn58), NULL);
                if (gm_unw.kind) {
                    goto gm_ll60;
                }
                F.l7 = t61;
            }
            void * t62 = (void *)((uint8_t *)&F.l7);
            gm_b16_8 t63 = gm_l0;
            gm_b16_8 t64 = gm_l5;
            gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
            uint32_t t66 = gm_f_add_pva1tcq_sso7d0d((void *)NULL, (&wn58), NULL, t62, t63, t65);
            if (gm_unw.kind) {
                goto gm_ll60;
            }
            gm_l8 = t66;
            {
                gm_t2792tsg5eg72 t67;
                gm_f_diagnostics_n3kkhf4_sso7d0d((void *)&t67, (void *)NULL, (&wn58), NULL);
                if (gm_unw.kind) {
                    goto gm_ll60;
                }
                F.l9 = t67;
            }
            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 2));
            if (t68) {
                uint32_t t69 = gm_l8;
                gm_b16_8 t70 = gm_l5;
                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                void * t72 = (void *)((uint8_t *)&F.l9);
                gm_tr8dvlu9ik4gj t73;
                gm_f_lex_recovering_obo2892_sso7d0d((void *)&t73, (void *)NULL, (&wn58), NULL, t69, t71, t72);
                if (gm_unw.kind) {
                    goto gm_ll60;
                }
                F.l10 = t73;
            } else {
                uint32_t t74 = gm_l8;
                gm_b16_8 t75 = gm_l5;
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                void * t77 = (void *)((uint8_t *)&F.l9);
                gm_tr8dvlu9ik4gj t78;
                gm_f_lex_dc8mbmf_sso7d0d((void *)&t78, (void *)NULL, (&wn58), NULL, t74, t76, t77);
                if (gm_unw.kind) {
                    goto gm_ll60;
                }
                F.l10 = t78;
            }
            {
                gm_trqfvmjtt4sij t79;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t79, (void *)NULL, (&wn58), NULL);
                if (gm_unw.kind) {
                    goto gm_ll60;
                }
                F.l11 = t79;
            }
            gm_t9qkh0rsooc8d t80 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l3));
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&t80) + 0));
            uint8_t t82 = (uint8_t)((t81 == ((uint8_t)0ULL)));
            gm_t9qkh0rsooc8d t83;
            GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)0ULL));
            if (t82) {
                void * t84 = (void *)((uint8_t *)&F.l7);
                uint32_t t85 = gm_l8;
                void * t86 = gm_f_file_o15fqku(t84, t85);
                gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                void * t89 = (void *)((uint8_t *)&F.l11);
                gm_b0_1 t90 = gm_f_dump_tokens_4c95gl6_sso7d0d((void *)NULL, (&wn58), NULL, t86, t88, t89);
                if (gm_unw.kind) {
                    goto gm_ll60;
                }
            } else {
                gm_l12 = ((uint32_t)0ULL);
                uint32_t t91 = gm_l8;
                void * t92 = (void *)((uint8_t *)&F.l10);
                void * t93 = (void *)((uint8_t *)&gm_l12);
                void * t94 = (void *)((uint8_t *)&F.l9);
                gm_t08olq97rscn3 t95;
                gm_f_parse_file_70g7vok_sso7d0d((void *)&t95, (void *)NULL, (&wn58), NULL, t91, t92, t93, t94);
                if (gm_unw.kind) {
                    goto gm_ll60;
                }
                gm_l13 = t95;
                uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 3));
                if (t96) {
                    void * t97 = (void *)((uint8_t *)&gm_l13);
                    void * t98 = (void *)((uint8_t *)&F.l11);
                    gm_b0_1 t99 = gm_f_dump_file_cno3fos_sso7d0d((void *)NULL, (&wn58), NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_ll60;
                    }
                }
            }
            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
            gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
            gm_pfmaojsuds6a((&wn58), t101, gm_srcgs96ai7rj93j, 450, 9);
            if (gm_unw.kind) {
                goto gm_ll60;
            }
            void * t102 = (void *)((uint8_t *)&F.l7);
            void * t103 = (void *)((uint8_t *)&F.l9);
            gm_t9qkh0rsooc8d t104 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 1));
            gm_b0_1 t105 = gm_f_render_36ljhn0_sso7d0d((void *)NULL, (&wn58), NULL, t102, t103, t104);
            if (gm_unw.kind) {
                goto gm_ll60;
            }
            void * t106 = (void *)((uint8_t *)&F.l9);
            uint8_t t107 = gm_f_has_errors_if7ai0m(t106);
            if (t107) {
                gm_t0tkvhfruj18c t108;
                GM_ST(uint8_t, (uint8_t *)&t108 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t108 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t108 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t108 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t108 + 8, 0);
                ((uint8_t *)&t108)[0] = 0;
                GM_ST(uint8_t, ((uint8_t *)&t108 + 4), ((uint8_t)1ULL));
                gm_l19 = t108;
            } else {
                gm_t0tkvhfruj18c t109;
                GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t109 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t109 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t109 + 8, 0);
                ((uint8_t *)&t109)[0] = 0;
                GM_ST(uint8_t, ((uint8_t *)&t109 + 4), ((uint8_t)0ULL));
                gm_l19 = t109;
            }
            gm_t0tkvhfruj18c t110 = gm_l19;
            F.ret = t110;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ll60;
        }
        goto gm_ls111;
gm_ll60:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we59; }
        goto gm_ld8_2;
gm_ls111:;
gm_lb6:;
        F.w1 = gm_l18;
we59:;
        gm_l18 = F.w1;
        gm_t0tkvhfruj18c t112 = gm_l18;
        gm_l14 = t112;
    }
    {
        void * t114 = (void *)((uint8_t *)&F.l6);
        gm_f_deinit_sejdpqv(t114);
    }
    {
        {
            gm_t2cmv53p8kr8d t117 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt115;
            }
            gm_t2cmv53p8kr8d t118 = t117;
            gm_node wn119 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t118, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            gm_b16_8 t122 = gm_l5;
            gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&t122));
            gm_b0_1 t124 = gm_f_free_rkuh2rm_sb9n84p((void *)NULL, (&wn119), NULL, t123, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktnrulhe6rp)));
        }
gm_lb116:;
we120:;
        goto gm_ls125;
gm_lt115:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcgs96ai7rj93j, 434, 11);
gm_ls125:;
    }
    goto gm_ls126;
gm_ld8_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t128 = (void *)((uint8_t *)&F.l6);
        gm_f_deinit_sejdpqv(t128);
        gm_unw = gm_saved;
    }
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t131 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt129;
            }
            gm_t2cmv53p8kr8d t132 = t131;
            gm_node wn133 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t132, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            gm_b16_8 t136 = gm_l5;
            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
            gm_b0_1 t138 = gm_f_free_rkuh2rm_sb9n84p((void *)NULL, (&wn133), NULL, t137, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktnrulhe6rp)));
        }
gm_lb130:;
we134:;
        goto gm_ls139;
gm_lt129:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcgs96ai7rj93j, 434, 11);
gm_ls139:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls126:;
gm_lb1:;
    gm_t0tkvhfruj18c t140 = gm_l14;
    F.ret = t140;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_process_files_1slg8oc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, void * a2) {
    struct gm_fr_process_files_1slg8oc F;
    gm_b16_8 gm_l0; /* files */
    void * gm_l2; /* lint_opts */
    uint8_t gm_l3; /* status */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* path */
    uint8_t gm_l7; /* code */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t0tkvhfruj18c gm_l8;
    gm_l3 = ((uint8_t)0ULL);
    gm_b16_8 t10 = gm_l0;
    gm_l4 = t10;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t16 = gm_l5;
                {
                    {
                        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t14) + (uintptr_t)t16 * 16));
                        gm_l6 = t17;
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t19 = (t18 > ((uint64_t)1ULL));
                        if (t19) {
                            gm_b16_8 t20 = gm_l6;
                            if (gm_pf1m4b8q4e78(cx, gm_s07iqjq52hems, 4, gm_srcgs96ai7rj93j, 357, 13)) {
                                goto gm_lad;
                            }
                            if ((GM_LD(uintptr_t, ((uint8_t *)&t20) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t20)), GM_LD(uintptr_t, ((uint8_t *)&t20) + 8), gm_srcgs96ai7rj93j, 357, 13))) {
                                goto gm_lad;
                            }
                            if (gm_pf1m4b8q4e78(cx, gm_s5gaofiqkqtj6, 5, gm_srcgs96ai7rj93j, 357, 13)) {
                                goto gm_lad;
                            }
                            gm_b16_8 t21 = gm_l6;
                            if (gm_pf454qfrpt6r(cx, gm_s07iqjq52hems, 4, gm_srcgs96ai7rj93j, 358, 13)) {
                                goto gm_lad;
                            }
                            if ((GM_LD(uintptr_t, ((uint8_t *)&t21) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t21)), GM_LD(uintptr_t, ((uint8_t *)&t21) + 8), gm_srcgs96ai7rj93j, 358, 13))) {
                                goto gm_lad;
                            }
                            if (gm_pf454qfrpt6r(cx, gm_s5gaofiqkqtj6, 5, gm_srcgs96ai7rj93j, 358, 13)) {
                                goto gm_lad;
                            }
                        }
                        gm_b16_8 t22 = gm_l6;
                        void * t23 = gm_l2;
                        gm_t0tkvhfruj18c t24 = gm_f_process_file_igvmu0h((void *)NULL, cx, NULL, t22, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l1)), t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t24;
                        {
                            {
                                uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                                if (t25) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t26 = gm_l6;
                                if (gm_pf454qfrpt6r(cx, gm_sqefppq1so38u, 20, gm_srcgs96ai7rj93j, 362, 17)) {
                                    goto gm_lad;
                                }
                                if ((GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8), gm_srcgs96ai7rj93j, 362, 17))) {
                                    goto gm_lad;
                                }
                                if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcgs96ai7rj93j, 362, 17)) {
                                    goto gm_lad;
                                }
                                gm_l3 = ((uint8_t)2ULL);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                                if (!t27) {
                                    goto gm_lb8;
                                }
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l7 = t28;
                                uint8_t t29 = gm_l3;
                                uint8_t t30 = ((t29 == ((uint8_t)0ULL)));
                                if (t30) {
                                    uint8_t t31 = gm_l7;
                                    gm_l3 = t31;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 360, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 355, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t32 = gm_l5;
            uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t33;
        }
    }
gm_lb1:;
    uint8_t t34 = gm_l3;
    uint8_t t35 = (!(t34 == ((uint8_t)0ULL)));
    if (t35) {
        uint8_t t36 = gm_l3;
        gm_node *pn37 = gm_find(cx, 621690230);
        if (!pn37) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 370, 26);
        if (pn37->kind == GM_NATIVE) {
            gm_unw.code = (uint8_t)t36;
            gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
            goto gm_lad;
        } else {
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn37->clauses[2])(pn37->env, pn37->hctx, pn37, t36);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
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
__attribute__((aligned(4))) uint8_t gm_f_read_options_44df0cc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, void * a2, void * a3) {
    struct gm_fr_read_options_44df0cc F;
    gm_b16_8 gm_l0; /* args */
    void * gm_l1; /* opts */
    void * gm_l2; /* lint_opts */
    void * gm_l3; /* files */
    uint64_t gm_l4; /* i */
    gm_b16_8 gm_l5; /* a */
    gm_b16_8 gm_l7; /* message */
    gm_b16_8 gm_l8; /* message */
    GM_STACK_CHECK(&F, 683u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tepv5jklv667k gm_l9;
    gm_tl572d7579hns gm_l10;
    gm_l4 = ((uint64_t)2ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l4;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l4;
                gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)t20 * 16));
                gm_l5 = t21;
                {
                    {
                        void * t22 = gm_l1;
                        gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t22));
                        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                        uint8_t t25 = (uint8_t)((t24 == ((uint8_t)10ULL)));
                        if (!t25) {
                            goto gm_lb5;
                        }
                        void * t26 = gm_l3;
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 8));
                        uint8_t t28 = (t27 > ((uint64_t)0ULL));
                        if (!t28) {
                            goto gm_lb5;
                        }
                        void * t29 = gm_l1;
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l4;
                        uint64_t t33 = ((uintptr_t)t31) - (uintptr_t)t32;
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(((uint8_t *)t30 + (uintptr_t)t32 * 16)));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(t33));
                        gm_t9qkh0rsooc8d t35;
                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_b16_8, (((uint8_t *)t29) + 40), t34);
                        goto gm_lb1;
                    }
gm_lb5:;
                }
gm_lb4:;
                {
                    gm_b16_8 t36 = gm_l5;
                    gm_b16_8 t37;
                    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s4chbmodjkinv));
                    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(6));
                    gm_b16_8 t38;
                    GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s3a1oio07ri1p));
                    GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(2));
                    gm_t6j6smj7qoctu t39;
                    GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t37);
                    GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t38);
                    uint8_t t40 = 0;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t39) + 0, ((uint8_t *)&t36))) t40 = 1;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t39) + 16, ((uint8_t *)&t36))) t40 = 1;
                    uint8_t t41 = (uint8_t)(t40);
                    if (t41) {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                }
                {
                    gm_b16_8 t42 = gm_l0;
                    uint64_t t43 = gm_l4;
                    gm_f_scan_ll1gqkn((void *)&gm_l9, (void *)NULL, cx, NULL, t42, t43, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    {
                        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                        uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                        if (!t45) {
                            goto gm_lb7;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l9) + 8), 40);
                        }
                        {
                            void * t46 = gm_l1;
                            gm_b0_1 t47 = gm_f_apply_option_uqodud5((void *)NULL, cx, NULL, t46, &(*(gm_t04fuf8kbk07t *)((uint8_t *)&F.l6)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
                        gm_l4 = t48;
                        goto gm_lb3;
                    }
gm_lb7:;
                    {
                        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                        uint8_t t50 = (uint8_t)(t49 == ((uint8_t)2ULL));
                        if (!t50) {
                            goto gm_lb8;
                        }
                        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                        gm_l7 = t51;
                        gm_b16_8 t52 = gm_l7;
                        gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        __builtin_unreachable();
                    }
gm_lb8:;
                    {
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                        if (!t54) {
                            goto gm_lb9;
                        }
                        goto gm_lb6;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 271, 9);
                }
gm_lb6:;
                uint64_t t55 = gm_l4;
                uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                if (o57) gm_trap("integer overflow in `+`", gm_srcgs96ai7rj93j, 280, 9);
                uint64_t t58 = r56;
                gm_l4 = t58;
                void * t59 = gm_l1;
                gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t59));
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                uint8_t t62 = (uint8_t)((t61 == ((uint8_t)7ULL)));
                gm_t9qkh0rsooc8d t63;
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)7ULL));
                if (t62) {
                    void * t64 = gm_l2;
                    gm_b16_8 t65 = gm_l5;
                    gm_f_parse_arg_3o22rma((void *)&gm_l10, (void *)NULL, cx, NULL, t64, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)1ULL));
                            if (!t67) {
                                goto gm_lb11;
                            }
                            goto gm_lb3;
                        }
gm_lb11:;
                        {
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)2ULL));
                            if (!t69) {
                                goto gm_lb12;
                            }
                            gm_b16_8 t70 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                            gm_l8 = t70;
                            gm_b16_8 t71 = gm_l8;
                            gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t71);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            __builtin_unreachable();
                        }
gm_lb12:;
                        {
                            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)0ULL));
                            if (!t73) {
                                goto gm_lb13;
                            }
                            goto gm_lb10;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 282, 13);
                    }
gm_lb10:;
                }
                gm_b16_8 t74 = gm_l5;
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_skolmnfc0ccbd));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(1));
                uint8_t t76 = gm_f_starts_with_6vvt01e(t74, t75);
                if (t76) {
                    gm_b16_8 t77 = gm_l5;
                    gm_tnpifv20irnph t78;
                    GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t77);
                    gm_b16_8 t79 = gm_f_format_j0ggm04((void *)NULL, cx, NULL, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                    gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t80);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    __builtin_unreachable();
                }
                void * t81 = gm_l3;
                gm_b16_8 t82 = gm_l5;
                gm_b0_1 t83 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t81, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_render_36ljhn0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_render_36ljhn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) uint8_t gm_f_run_standalone_command_rnlbo5h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_run_standalone_command_rnlbo5h F;
    gm_b16_8 gm_l0; /* args */
    gm_b16_8 gm_l1; /* command */
    gm_b16_8 gm_l2; /* topic */
    gm_tpmdr2hmdhsqr gm_l3; /* help */
    gm_b16_8 gm_l4; /* message */
    GM_STACK_CHECK(&F, 1912u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    uint8_t gm_l10;
    gm_tdpp5715iet0a gm_l11;
    void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t14 = (((uint64_t)1ULL) < t13);
    if (t14) {
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t12) + (uintptr_t)((uint64_t)1ULL) * 16));
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t15);
        ((uint8_t *)&gm_l7)[16] = 1;
    } else {
        memset(&gm_l7, 0, sizeof gm_l7);
    }
    {
        memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l7), 24);
    }
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t16) {
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
        gm_l1 = t17;
    } else {
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(0));
        gm_l1 = t18;
    }
    gm_b16_8 t19 = gm_l1;
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s7l9fi1pqlcp5));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(3));
    uint8_t t21 = (gm_eq0iqiubfm7e(((uint8_t *)&t19), ((uint8_t *)&t20)));
    if (t21) {
        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t24 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t25 = (uintptr_t)t23;
        if (t24 > t25 || t25 > (uintptr_t)t23) gm_trap_slice(t24, t25, t23, gm_srcgs96ai7rj93j, 186, 48);
        uint64_t t26 = ((uintptr_t)t23) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t22 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
        uint8_t t28 = gm_f_command_4iublbb((void *)NULL, cx, NULL, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_node *pn29 = gm_find(cx, 621690230);
        if (!pn29) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 186, 27);
        if (pn29->kind == GM_NATIVE) {
            gm_unw.code = (uint8_t)t28;
            gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
            goto gm_lad;
        } else {
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn29->clauses[2])(pn29->env, pn29->hctx, pn29, t28);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    {
        {
            gm_b16_8 t30 = gm_l0;
            gm_f_help_topic_l4hcqu9((void *)&gm_l9, t30);
            uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (!t31) {
                goto gm_lb2;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
            gm_l2 = t32;
            gm_b16_8 t33 = gm_l2;
            uint8_t t34 = gm_f_is_package_command_ufjt5rp(t33);
            if (t34) {
                gm_l10 = ((uint8_t)1);
            } else {
                gm_b16_8 t35 = gm_l2;
                gm_b16_8 t36;
                GM_ST(void *, (uint8_t *)&t36, (void *)(gm_skijrg68314qg));
                GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(8));
                uint8_t t37 = (gm_eq0iqiubfm7e(((uint8_t *)&t35), ((uint8_t *)&t36)));
                gm_l10 = t37;
            }
            uint8_t t38 = gm_l10;
            if (t38) {
                gm_b16_8 t39 = gm_f_usage_8jc42fu((void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)gm_crqb3tjd618));
                if ((GM_LD(uintptr_t, ((uint8_t *)&t39) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t39)), GM_LD(uintptr_t, ((uint8_t *)&t39) + 8), gm_srcgs96ai7rj93j, 189, 13))) {
                    goto gm_lad;
                }
                if (gm_pf1m4b8q4e78(cx, gm_so514oj5nbhcu, 1, gm_srcgs96ai7rj93j, 189, 13)) {
                    goto gm_lad;
                }
                if ((GM_LD(uintptr_t, ((uint8_t *)&t40) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t40)), GM_LD(uintptr_t, ((uint8_t *)&t40) + 8), gm_srcgs96ai7rj93j, 189, 13))) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
            gm_b16_8 t41;
            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s4chbmodjkinv));
            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(6));
            gm_tpmdr2hmdhsqr t42;
            GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t41);
            gm_l3 = t42;
            gm_b16_8 t43 = gm_l2;
            gm_b16_8 t44;
            GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s8rsdirj4dmun));
            GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(3));
            uint8_t t45 = (gm_eq0iqiubfm7e(((uint8_t *)&t43), ((uint8_t *)&t44)));
            if (t45) {
                void * t46 = (void *)((uint8_t *)&gm_l3);
                uint64_t t47 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                uint8_t t50 = gm_f_command_g3pch81((void *)NULL, cx, NULL, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_node *pn51 = gm_find(cx, 621690230);
                if (!pn51) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 193, 29);
                if (pn51->kind == GM_NATIVE) {
                    gm_unw.code = (uint8_t)t50;
                    gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
                    goto gm_lad;
                } else {
                    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn51->clauses[2])(pn51->env, pn51->hctx, pn51, t50);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
            gm_b16_8 t52 = gm_l2;
            gm_b16_8 t53;
            GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s7l9fi1pqlcp5));
            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(3));
            uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
            if (t54) {
                void * t55 = (void *)((uint8_t *)&gm_l3);
                uint64_t t56 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t55 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                uint8_t t59 = gm_f_command_4iublbb((void *)NULL, cx, NULL, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_node *pn60 = gm_find(cx, 621690230);
                if (!pn60) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 194, 29);
                if (pn60->kind == GM_NATIVE) {
                    gm_unw.code = (uint8_t)t59;
                    gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
                    goto gm_lad;
                } else {
                    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn60->clauses[2])(pn60->env, pn60->hctx, pn60, t59);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
            gm_b16_8 t61 = gm_l2;
            gm_b16_8 t62;
            GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s7fe51b314hmf));
            GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(6));
            uint8_t t63 = (gm_eq0iqiubfm7e(((uint8_t *)&t61), ((uint8_t *)&t62)));
            if (t63) {
                void * t64 = (void *)((uint8_t *)&gm_l3);
                uint64_t t65 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(((uint8_t *)t64 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(t65));
                gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                uint8_t t68 = gm_f_primer_command_q0uqml8((void *)NULL, cx, NULL, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_node *pn69 = gm_find(cx, 621690230);
                if (!pn69) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 195, 32);
                if (pn69->kind == GM_NATIVE) {
                    gm_unw.code = (uint8_t)t68;
                    gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
                    goto gm_lad;
                } else {
                    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn69->clauses[2])(pn69->env, pn69->hctx, pn69, t68);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
            gm_b16_8 t70 = gm_l2;
            gm_b16_8 t71;
            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sv1m05cs5u8tg));
            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(4));
            uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
            if (t72) {
                void * t73 = (void *)((uint8_t *)&gm_l3);
                uint64_t t74 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(((uint8_t *)t73 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(t74));
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                uint8_t t77 = gm_f_spec_command_r02lu3o((void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_node *pn78 = gm_find(cx, 621690230);
                if (!pn78) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 196, 30);
                if (pn78->kind == GM_NATIVE) {
                    gm_unw.code = (uint8_t)t77;
                    gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
                    goto gm_lad;
                } else {
                    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn78->clauses[2])(pn78->env, pn78->hctx, pn78, t77);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t79 = gm_l1;
    uint8_t t80 = gm_f_is_package_command_ufjt5rp(t79);
    if (t80) {
        gm_b16_8 t81;
        GM_ST(void *, (uint8_t *)&t81, (void *)(gm_s19jg4ct3aq11));
        GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(5));
        gm_b16_8 t82 = gm_l1;
        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t85 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t86 = (uintptr_t)t84;
        if (t85 > t86 || t86 > (uintptr_t)t84) gm_trap_slice(t85, t86, t84, gm_srcgs96ai7rj93j, 198, 85);
        uint64_t t87 = ((uintptr_t)t84) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t88;
        GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t83 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
        uint8_t t89 = gm_f_run_command_s4fhqaq((void *)NULL, cx, NULL, t81, t82, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_node *pn90 = gm_find(cx, 621690230);
        if (!pn90) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 198, 42);
        if (pn90->kind == GM_NATIVE) {
            gm_unw.code = (uint8_t)t89;
            gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
            goto gm_lad;
        } else {
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn90->clauses[2])(pn90->env, pn90->hctx, pn90, t89);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    {
        gm_b16_8 t91 = gm_l1;
        gm_b16_8 t92;
        GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sa7tr9aaspmun));
        GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(4));
        gm_b16_8 t93;
        GM_ST(void *, (uint8_t *)&t93, (void *)(gm_s4chbmodjkinv));
        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(6));
        gm_b16_8 t94;
        GM_ST(void *, (uint8_t *)&t94, (void *)(gm_s3a1oio07ri1p));
        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(2));
        gm_tfeab279c16rr t95;
        GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t92);
        GM_ST(gm_b16_8, ((uint8_t *)&t95 + 16), t93);
        GM_ST(gm_b16_8, ((uint8_t *)&t95 + 32), t94);
        uint8_t t96 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t95) + 0, ((uint8_t *)&t91))) t96 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t95) + 16, ((uint8_t *)&t91))) t96 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t95) + 32, ((uint8_t *)&t91))) t96 = 1;
        uint8_t t97 = (uint8_t)(t96);
        if (t97) {
            gm_b16_8 t98 = gm_f_usage_8jc42fu((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_pfmaojsuds6a(cx, t98, gm_srcgs96ai7rj93j, 200, 9);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
    }
    {
        gm_b16_8 t99 = gm_l1;
        gm_b16_8 t100;
        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sla3alt5340mf));
        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(7));
        gm_b16_8 t101;
        GM_ST(void *, (uint8_t *)&t101, (void *)(gm_skou19srual26));
        GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(9));
        gm_t6j6smj7qoctu t102;
        GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t100);
        GM_ST(gm_b16_8, ((uint8_t *)&t102 + 16), t101);
        uint8_t t103 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t102) + 0, ((uint8_t *)&t99))) t103 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t102) + 16, ((uint8_t *)&t99))) t103 = 1;
        uint8_t t104 = (uint8_t)(t103);
        if (t104) {
            gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)gm_c4i68jc4bv0));
            if (gm_pf1m4b8q4e78(cx, gm_su5tga7voctrl, 6, gm_srcgs96ai7rj93j, 204, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t105) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t105)), GM_LD(uintptr_t, ((uint8_t *)&t105) + 8), gm_srcgs96ai7rj93j, 204, 9))) {
                goto gm_lad;
            }
            if (gm_pf1m4b8q4e78(cx, gm_so514oj5nbhcu, 1, gm_srcgs96ai7rj93j, 204, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
    }
    gm_b16_8 t106 = gm_l1;
    gm_b16_8 t107;
    GM_ST(void *, (uint8_t *)&t107, (void *)(gm_s8rsdirj4dmun));
    GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(3));
    uint8_t t108 = (gm_eq0iqiubfm7e(((uint8_t *)&t106), ((uint8_t *)&t107)));
    if (t108) {
        void * t109 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t111 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t112 = (uintptr_t)t110;
        if (t111 > t112 || t112 > (uintptr_t)t110) gm_trap_slice(t111, t112, t110, gm_srcgs96ai7rj93j, 207, 48);
        uint64_t t113 = ((uintptr_t)t110) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t114;
        GM_ST(void *, (uint8_t *)&t114, (void *)(((uint8_t *)t109 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(t113));
        uint8_t t115 = gm_f_command_g3pch81((void *)NULL, cx, NULL, t114);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_node *pn116 = gm_find(cx, 621690230);
        if (!pn116) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 207, 27);
        if (pn116->kind == GM_NATIVE) {
            gm_unw.code = (uint8_t)t115;
            gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
            goto gm_lad;
        } else {
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn116->clauses[2])(pn116->env, pn116->hctx, pn116, t115);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    gm_b16_8 t117 = gm_l1;
    gm_b16_8 t118;
    GM_ST(void *, (uint8_t *)&t118, (void *)(gm_s7fe51b314hmf));
    GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(6));
    uint8_t t119 = (gm_eq0iqiubfm7e(((uint8_t *)&t117), ((uint8_t *)&t118)));
    if (t119) {
        void * t120 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t122 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t123 = (uintptr_t)t121;
        if (t122 > t123 || t123 > (uintptr_t)t121) gm_trap_slice(t122, t123, t121, gm_srcgs96ai7rj93j, 208, 61);
        uint64_t t124 = ((uintptr_t)t121) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t125;
        GM_ST(void *, (uint8_t *)&t125, (void *)(((uint8_t *)t120 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(t124));
        uint8_t t126 = gm_f_primer_command_q0uqml8((void *)NULL, cx, NULL, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_node *pn127 = gm_find(cx, 621690230);
        if (!pn127) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 208, 30);
        if (pn127->kind == GM_NATIVE) {
            gm_unw.code = (uint8_t)t126;
            gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
            goto gm_lad;
        } else {
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn127->clauses[2])(pn127->env, pn127->hctx, pn127, t126);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    gm_b16_8 t128 = gm_l1;
    gm_b16_8 t129;
    GM_ST(void *, (uint8_t *)&t129, (void *)(gm_sv1m05cs5u8tg));
    GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(4));
    uint8_t t130 = (gm_eq0iqiubfm7e(((uint8_t *)&t128), ((uint8_t *)&t129)));
    if (t130) {
        void * t131 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t133 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t134 = (uintptr_t)t132;
        if (t133 > t134 || t134 > (uintptr_t)t132) gm_trap_slice(t133, t134, t132, gm_srcgs96ai7rj93j, 209, 57);
        uint64_t t135 = ((uintptr_t)t132) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t136;
        GM_ST(void *, (uint8_t *)&t136, (void *)(((uint8_t *)t131 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(t135));
        uint8_t t137 = gm_f_spec_command_r02lu3o((void *)NULL, cx, NULL, t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_node *pn138 = gm_find(cx, 621690230);
        if (!pn138) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 209, 28);
        if (pn138->kind == GM_NATIVE) {
            gm_unw.code = (uint8_t)t137;
            gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
            goto gm_lad;
        } else {
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn138->clauses[2])(pn138->env, pn138->hctx, pn138, t137);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    gm_b16_8 t139 = gm_l1;
    gm_b16_8 t140;
    GM_ST(void *, (uint8_t *)&t140, (void *)(gm_sdjba9ailb8m1));
    GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(3));
    uint8_t t141 = (gm_eq0iqiubfm7e(((uint8_t *)&t139), ((uint8_t *)&t140)));
    if (t141) {
        {
            {
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t143 = (t142 > ((uint64_t)2ULL));
                if (!t143) {
                    goto gm_lb4;
                }
                void * t144 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                gm_b16_8 t146 = GM_LD(gm_b16_8, (((uint8_t *)t144) + (uintptr_t)((uint64_t)2ULL) * 16));
                gm_b16_8 t147;
                GM_ST(void *, (uint8_t *)&t147, (void *)(gm_s4chbmodjkinv));
                GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(6));
                gm_b16_8 t148;
                GM_ST(void *, (uint8_t *)&t148, (void *)(gm_s3a1oio07ri1p));
                GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(2));
                gm_t6j6smj7qoctu t149;
                GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t147);
                GM_ST(gm_b16_8, ((uint8_t *)&t149 + 16), t148);
                uint8_t t150 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t149) + 0, ((uint8_t *)&t146))) t150 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t149) + 16, ((uint8_t *)&t146))) t150 = 1;
                uint8_t t151 = (uint8_t)(t150);
                if (!t151) {
                    goto gm_lb4;
                }
                gm_b16_8 t152 = gm_f_usage_8jc42fu((void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_pfmaojsuds6a(cx, t152, gm_srcgs96ai7rj93j, 212, 13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t154 = ((t153 == ((uint64_t)3ULL)));
                if (!t154) {
                    goto gm_lb6;
                }
                void * t155 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t156, gm_srcgs96ai7rj93j, 216, 30);
                gm_b16_8 t157 = GM_LD(gm_b16_8, (((uint8_t *)t155) + (uintptr_t)((uint64_t)2ULL) * 16));
                gm_b16_8 t158;
                GM_ST(void *, (uint8_t *)&t158, (void *)(gm_s352761194jbs));
                GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(8));
                uint8_t t159 = (gm_eq0iqiubfm7e(((uint8_t *)&t157), ((uint8_t *)&t158)));
                if (!t159) {
                    goto gm_lb6;
                }
                uint8_t t160 = gm_f_command_je557ls((void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_node *pn161 = gm_find(cx, 621690230);
                if (!pn161) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 216, 54);
                if (pn161->kind == GM_NATIVE) {
                    gm_unw.code = (uint8_t)t160;
                    gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
                    goto gm_lad;
                } else {
                    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn161->clauses[2])(pn161->env, pn161->hctx, pn161, t160);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
gm_lb6:;
        }
gm_lb5:;
        uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t163 = (t162 > ((uint64_t)2ULL));
        if (t163) {
            void * t164 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)t164) + (uintptr_t)((uint64_t)2ULL) * 16));
            gm_tnpifv20irnph t167;
            GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t166);
            gm_b16_8 t168 = gm_f_format_j0ggm04((void *)NULL, cx, NULL, t167);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
            gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t169);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        uint8_t t170 = gm_f_supervise_hvohndn((void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_node *pn171 = gm_find(cx, 621690230);
        if (!pn171) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 218, 9);
        if (pn171->kind == GM_NATIVE) {
            gm_unw.code = (uint8_t)t170;
            gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
            goto gm_lad;
        } else {
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn171->clauses[2])(pn171->env, pn171->hctx, pn171, t170);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        __builtin_unreachable();
    }
    gm_b16_8 t172 = gm_l1;
    gm_b16_8 t173;
    GM_ST(void *, (uint8_t *)&t173, (void *)(gm_s9qbs07c2ca5q));
    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(4));
    uint8_t t174 = (gm_eq0iqiubfm7e(((uint8_t *)&t172), ((uint8_t *)&t173)));
    if (t174) {
        void * t175 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t177 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t178 = (uintptr_t)t176;
        if (t177 > t178 || t178 > (uintptr_t)t176) gm_trap_slice(t177, t178, t176, gm_srcgs96ai7rj93j, 221, 34);
        uint64_t t179 = ((uintptr_t)t176) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t180;
        GM_ST(void *, (uint8_t *)&t180, (void *)(((uint8_t *)t175 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(t179));
        gm_f_parse_options_9st61k7((void *)&gm_l11, (void *)NULL, cx, NULL, t180);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t182 = (uint8_t)(t181 == ((uint8_t)1ULL));
                if (!t182) {
                    goto gm_lb8;
                }
                gm_b16_8 t183 = gm_f_usage_8jc42fu((void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_pfmaojsuds6a(cx, t183, gm_srcgs96ai7rj93j, 223, 17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
gm_lb8:;
            {
                uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t185 = (uint8_t)(t184 == ((uint8_t)2ULL));
                if (!t185) {
                    goto gm_lb9;
                }
                gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
                gm_l4 = t186;
                gm_b16_8 t187 = gm_l4;
                gm_f_usage_error_898tao9((void *)NULL, cx, NULL, t187);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
gm_lb9:;
            {
                uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t189 = (uint8_t)(t188 == ((uint8_t)0ULL));
                if (!t189) {
                    goto gm_lb10;
                }
                {
                    memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l11) + 8), 48);
                }
                {
                    memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l5), 48);
                }
                gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)gm_c4i68jc4bv0));
                GM_ST(gm_b16_8, (((uint8_t *)&F.l6) + 32), t190);
                {
                    uint8_t t191 = gm_f_command_run_06r7r92((void *)NULL, cx, NULL, &(*(gm_tvcg39brotose *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_node *pn192 = gm_find(cx, 621690230);
                    if (!pn192) gm_trap("no handler installed for effect `Env`", gm_srcgs96ai7rj93j, 230, 17);
                    if (pn192->kind == GM_NATIVE) {
                        gm_unw.code = (uint8_t)t191;
                        gm_unw.kind = GM_EXIT; gm_unw.frame = NULL; gm_unw.label = 0; gm_unw.is_err = 1;
                        goto gm_lad;
                    } else {
                        ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))pn192->clauses[2])(pn192->env, pn192->hctx, pn192, t191);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                __builtin_unreachable();
            }
gm_lb10:;
            gm_trap("no match arm matched the scrutinee", gm_srcgs96ai7rj93j, 221, 9);
        }
gm_lb7:;
    }
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_usage_8jc42fu(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_usage_error_898tao9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
void gm_pt_main_6cov5v1_21(void *req, gm_cont k) { struct gm_pr_main_6cov5v1_21 *r = (struct gm_pr_main_6cov5v1_21 *)req; gm_node *n = r->n; gm_b16_8 kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))n->clauses[3])(n->env, n->hctx, n, kb); }
void gm_wb_main_6cov5v1_0_17(gm_fiber *fb) {
    struct gm_fr_main_6cov5v1 *gm_Fp = (struct gm_fr_main_6cov5v1 *)fb->frame;
    void *env = fb->env; gm_node *cx = fb->cx; gm_node *inst = fb->inst;
    (void)env; (void)cx; (void)inst;
#define F (*gm_Fp)
    gm_b0_1 t19 = gm_f_compiler_main_rh1a7t4((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_fprop;
    }
    gm_node *pn20 = gm_find(cx, 1597678050);
    if (!pn20) gm_trap("no handler installed for effect `Sched`", gm_srcgs96ai7rj93j, 153, 9);
    struct gm_pr_main_6cov5v1_21 pr22 = {pn20};
    gm_ctl_perform(pn20->fw, gm_pt_main_6cov5v1_21, &pr22, NULL);
    if (gm_unw.kind) {
        goto gm_fprop;
    }
gm_lb18:;
gm_fprop:;
    gm_fiber_finish(fb);
#undef F
}
