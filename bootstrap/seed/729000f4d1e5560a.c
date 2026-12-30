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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c397a852g56_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; } gm_c3c901bgg39_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3dq62rrli9_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cd231ebi1kg_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cfc3i2mbui9_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cfumivlldvt_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_7_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[24]; const void *f4; uint8_t f5[32]; } gm_ckn82q1d0li_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; } gm_cp0okt01b9q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k17mnbtqkid_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1hbaem0hr0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k283tqf07ju_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2ttsptt3gk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k699i8s0fgv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6jatl01jkr_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6ogl6vmc4r_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9lmp7f1681_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka7ou2g2rbh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kab2j15a6bl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kadkjrg8p54_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kakahc46vcu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc4vavs6ohl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdicmjcqqa3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdpdp43fgkn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keot2ffrugh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf4jqnuehk8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfg7n313qio_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kg99dahnqc1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj6q0en85k1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kki0mcoqmlc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkojatl8t06_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klgdnp2tggj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klui7mk871s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knf1jeoq425_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knv44ken7vj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ko8m4efada6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kp3jacqh2jp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kp9fj7eotpk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kr6bh0vc4ij_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kr6tj9ir4o1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krblea7vjeq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksoha3n1t84_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktf2itiartk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktn4hvr3bn3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktqg8o79jhs_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ku3cuufa1p4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ku65m25phbn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvb4b5md57i_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
struct gm_fr_for_body_h01bk8b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_terms_gfuh3dq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* words */
    gm_trqfvmjtt4sij l3; /* content */
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 l12; /* w */
    gm_trqfvmjtt4sij l13; /* alts */
    uint8_t l17; /* in_group */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
    gm_b0_1 w4;
    gm_b0_1 w5;
};
gm_b0_1 gm_dt365sua5c99_0(void *env, gm_node *cx, gm_node *inst, uint32_t a1, gm_b16_8 a2);
gm_t3mf58gv9kf3n gm_dtjacf2443bu_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtjacf2443bu_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_36hlp7s(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bqaplsh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_d2m8p9l(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_gc90qnl(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h01bk8b(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_odkkn1s(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ukps8ob(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern const uint8_t gm_c010t14t24f[17] __attribute__((aligned(1)));
extern const uint8_t gm_c01islu35ha[7] __attribute__((aligned(1)));
extern const uint8_t gm_c08nj74isec[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0ddi5g0pl4[10] __attribute__((aligned(1)));
extern const uint8_t gm_c0do3l8akum[8] __attribute__((aligned(1)));
extern const uint8_t gm_c16jhtmr7g0[3] __attribute__((aligned(1)));
extern const uint8_t gm_c19umjpmhmi[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1hrtm4f1jg[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1porvbiqi6[195] __attribute__((aligned(1)));
extern const uint8_t gm_c21ua5ort2c[320] __attribute__((aligned(4)));
extern const uint8_t gm_c264f0qs8io[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2q7tqdkj1b[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2u9eibq8r6[16] __attribute__((aligned(16)));
extern const gm_c397a852g56_t gm_c397a852g56[1] __attribute__((aligned(8)));
extern const uint8_t gm_c3ainqjenmj[14] __attribute__((aligned(1)));
extern const gm_c3c901bgg39_t gm_c3c901bgg39[1] __attribute__((aligned(8)));
extern const gm_c3dq62rrli9_t gm_c3dq62rrli9[1] __attribute__((aligned(8)));
extern const uint8_t gm_c3drlshk5rc[15] __attribute__((aligned(1)));
extern const uint8_t gm_c3tda66lp1g[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4elqijafqs[6] __attribute__((aligned(1)));
extern const uint8_t gm_c4lg3tqgson[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4nirk94p0t[6] __attribute__((aligned(1)));
extern const uint8_t gm_c4qfm55t8rc[3] __attribute__((aligned(1)));
extern const uint8_t gm_c4uoo6ehkoh[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5cogsf50vi[7] __attribute__((aligned(1)));
extern const uint8_t gm_c5v8no5fc62[2] __attribute__((aligned(1)));
extern const uint8_t gm_c6813sc43us[22] __attribute__((aligned(1)));
extern const uint8_t gm_c68irsk04ae[13] __attribute__((aligned(1)));
extern const uint8_t gm_c69khji5tbg[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6ojdgkpe75[3] __attribute__((aligned(1)));
extern const uint8_t gm_c6t0rh38ll2[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6u2sqpstrr[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6vt1eiun0b[12] __attribute__((aligned(1)));
extern const uint8_t gm_c7819e3q58l[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7c79b023ph[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7jg7fig0r2[2] __attribute__((aligned(1)));
extern const uint8_t gm_c7p4meqi7ks[41] __attribute__((aligned(1)));
extern const uint8_t gm_c7s7ihkh2sc[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8ki2tjrrgn[14] __attribute__((aligned(1)));
extern const uint8_t gm_c9h924ckf95[4] __attribute__((aligned(1)));
extern const uint8_t gm_c9q8ttc5mna[22] __attribute__((aligned(1)));
extern const uint8_t gm_c9u9j58cjg2[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9vtlq5nq7n[17] __attribute__((aligned(1)));
extern const uint8_t gm_ca5dt7v2sq7[21] __attribute__((aligned(1)));
extern const uint8_t gm_ca670t619tg_2[1] __attribute__((aligned(1)));
extern const uint8_t gm_ca9a9qf5uf3[11] __attribute__((aligned(1)));
extern const uint8_t gm_caefpmpmgmm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cb03c1ad5oh[1] __attribute__((aligned(1)));
extern const uint8_t gm_cb82bnbqkrv[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbata63g83q[3] __attribute__((aligned(1)));
extern const uint8_t gm_cbci9h62d87[8] __attribute__((aligned(1)));
extern const uint8_t gm_cbkngm2o96p[5] __attribute__((aligned(1)));
extern const uint8_t gm_cbl863mvqt1[3] __attribute__((aligned(1)));
extern const uint8_t gm_cbr6nfilhfs[8] __attribute__((aligned(1)));
extern const uint8_t gm_cbrd7qaam49[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbsebiq1p67[5] __attribute__((aligned(1)));
extern const uint8_t gm_cc1iltmfemi[15] __attribute__((aligned(1)));
extern const uint8_t gm_cc3u1rvem4m[4] __attribute__((aligned(1)));
extern const uint8_t gm_ccju38ilqnu[6] __attribute__((aligned(1)));
extern const uint8_t gm_ccs2od9vgvc[92] __attribute__((aligned(1)));
extern const gm_cd231ebi1kg_t gm_cd231ebi1kg[1] __attribute__((aligned(8)));
extern const uint8_t gm_cd2sjgica1b[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd85grtbm3j[14] __attribute__((aligned(1)));
extern const uint8_t gm_cddttd9did1[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_ceclao5kgu9[14] __attribute__((aligned(1)));
extern const uint8_t gm_cee7d410l6g[12] __attribute__((aligned(1)));
extern const uint8_t gm_ceeb6g1h1gk[12] __attribute__((aligned(1)));
extern const uint8_t gm_cei9u1ugk56[8] __attribute__((aligned(1)));
extern const uint8_t gm_ceioj7d3509[2] __attribute__((aligned(1)));
extern const uint8_t gm_cel0duaak22[61] __attribute__((aligned(1)));
extern const uint8_t gm_cerr265i7p8[1] __attribute__((aligned(1)));
extern const uint8_t gm_cet825h9hds[3] __attribute__((aligned(1)));
extern const uint8_t gm_cf029ssb0mp[14] __attribute__((aligned(1)));
extern const gm_cfc3i2mbui9_t gm_cfc3i2mbui9[1] __attribute__((aligned(8)));
extern const uint8_t gm_cffvn27h3lg[16] __attribute__((aligned(1)));
extern const uint8_t gm_cfl6qoievuv[20] __attribute__((aligned(1)));
extern const uint8_t gm_cftccdhogk8[11] __attribute__((aligned(1)));
extern const gm_cfumivlldvt_t gm_cfumivlldvt[1] __attribute__((aligned(8)));
extern const uint8_t gm_cfvcca8ruj1[6] __attribute__((aligned(1)));
extern const uint8_t gm_cgfibmbf962[3] __attribute__((aligned(1)));
extern const uint8_t gm_cgmp0va57g3[5] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_7_t gm_cgsmfcq937e_7[1] __attribute__((aligned(8)));
extern const uint8_t gm_cgtp1rnh19l[7] __attribute__((aligned(1)));
extern const uint8_t gm_ch2tv6khdi5[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch3qcmtapgq[1] __attribute__((aligned(1)));
extern const uint8_t gm_ch92utta9bv[1] __attribute__((aligned(1)));
extern const uint8_t gm_chha0770svm[17] __attribute__((aligned(1)));
extern const uint8_t gm_chsleolm0d9[15] __attribute__((aligned(1)));
extern const uint8_t gm_ci303fjl6q3[10] __attribute__((aligned(1)));
extern const uint8_t gm_cickc92n19b[15] __attribute__((aligned(1)));
extern const uint8_t gm_cj54d91346t[2] __attribute__((aligned(1)));
extern const uint8_t gm_cjgs9qd5v6k[5] __attribute__((aligned(1)));
extern const gm_ckn82q1d0li_t gm_ckn82q1d0li[1] __attribute__((aligned(8)));
extern const uint8_t gm_ckouco586cc[14] __attribute__((aligned(1)));
extern const uint8_t gm_clb2b60g1qs[13] __attribute__((aligned(1)));
extern const uint8_t gm_clps76qnh98[3] __attribute__((aligned(1)));
extern const uint8_t gm_cmb1h2b437i[32] __attribute__((aligned(1)));
extern const uint8_t gm_cmj4te5hjvj[13] __attribute__((aligned(1)));
extern const uint8_t gm_cmn34an81kn[16] __attribute__((aligned(4)));
extern const uint8_t gm_cmtghg3p0tb[12] __attribute__((aligned(1)));
extern const uint8_t gm_cn1t5riok43[10] __attribute__((aligned(1)));
extern const uint8_t gm_cn272phb9hm[17] __attribute__((aligned(1)));
extern const uint8_t gm_cn4fr0bemic[12] __attribute__((aligned(1)));
extern const uint8_t gm_cn70ctm390k[13] __attribute__((aligned(1)));
extern const uint8_t gm_cna5t6g5c6f[7] __attribute__((aligned(1)));
extern const uint8_t gm_cni0u9hoiuk[3] __attribute__((aligned(1)));
extern const uint8_t gm_cnndpq19cjm[10] __attribute__((aligned(1)));
extern const uint8_t gm_cntjgiv42f7[23] __attribute__((aligned(1)));
extern const uint8_t gm_co0cbjfonfv[16] __attribute__((aligned(1)));
extern const uint8_t gm_co7i3rf4i67[14] __attribute__((aligned(1)));
extern const uint8_t gm_cogdbob2e97[5] __attribute__((aligned(1)));
extern const uint8_t gm_com4t85th4l[21] __attribute__((aligned(1)));
extern const gm_cp0okt01b9q_t gm_cp0okt01b9q[1] __attribute__((aligned(8)));
extern const uint8_t gm_cp3vdr1lhrm[3] __attribute__((aligned(1)));
extern const uint8_t gm_cpdomj1c29b[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpi9n8ms3ie[4] __attribute__((aligned(1)));
extern const uint8_t gm_cq5tmp9hkoj[26] __attribute__((aligned(1)));
extern const uint8_t gm_cqkanjom3vt[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqlde1925ht[8] __attribute__((aligned(1)));
extern const uint8_t gm_cqn2mciirkb[9] __attribute__((aligned(1)));
extern const uint8_t gm_cqnhs2dhso0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqtn1r3tf68[2] __attribute__((aligned(1)));
extern const uint8_t gm_cquh14scu4k[9] __attribute__((aligned(1)));
extern const uint8_t gm_cr046dlv3ko[4] __attribute__((aligned(1)));
extern const uint8_t gm_cr07ni2frod[15] __attribute__((aligned(1)));
extern const uint8_t gm_cr9tkd1skqs[4] __attribute__((aligned(1)));
extern const uint8_t gm_crmhomsqkn5[5] __attribute__((aligned(1)));
extern const uint8_t gm_crr0lcslqi7[7] __attribute__((aligned(1)));
extern const uint8_t gm_csem906k37c[67] __attribute__((aligned(1)));
extern const uint8_t gm_csldcr3pgm3[3] __attribute__((aligned(1)));
extern const uint8_t gm_cslsq4l73kp[3] __attribute__((aligned(1)));
extern const uint8_t gm_csqft97s62s[11] __attribute__((aligned(1)));
extern const uint8_t gm_ct04sva93t7[1358] __attribute__((aligned(1)));
extern const uint8_t gm_ct83omg0g7h[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctdos761qhv[24] __attribute__((aligned(1)));
extern const uint8_t gm_ctllhfa9fbt[9] __attribute__((aligned(1)));
extern const uint8_t gm_cu6c7r2uv4n[14] __attribute__((aligned(1)));
extern const uint8_t gm_cu6pb2rap57[3] __attribute__((aligned(1)));
extern const uint8_t gm_cu9rb0mk96g[6] __attribute__((aligned(1)));
extern const uint8_t gm_cuhq1607h6k[8] __attribute__((aligned(1)));
extern const uint8_t gm_cun229g6qqk[1] __attribute__((aligned(1)));
extern const uint8_t gm_cv4kdf7orp7[14] __attribute__((aligned(1)));
extern const uint8_t gm_cvisg4bnu9a[15] __attribute__((aligned(1)));
extern const uint8_t gm_cvootfto5ct[8] __attribute__((aligned(1)));
extern void *const gm_hd365sua5c99[];
extern void *const gm_hdjacf2443bu[];
extern void *const gm_hl3eohg13ts7[];
extern void *const gm_hl8ubgvihbvs[];
extern void *const gm_hll2fv6gi8g7[];
extern void *const gm_hllmhv56ppkl[];
extern void *const gm_hlp3rmob15g9[];
extern void *const gm_hlusqsd00u9k[];
extern void *const gm_hlv7g8lirbs2[];
extern const gm_k17mnbtqkid_t gm_k17mnbtqkid[1] __attribute__((aligned(8)));
extern const gm_k1hbaem0hr0_t gm_k1hbaem0hr0[1] __attribute__((aligned(8)));
extern const gm_k283tqf07ju_t gm_k283tqf07ju[1] __attribute__((aligned(8)));
extern const gm_k2ttsptt3gk_t gm_k2ttsptt3gk[1] __attribute__((aligned(8)));
extern const gm_k699i8s0fgv_t gm_k699i8s0fgv[1] __attribute__((aligned(8)));
extern const gm_k6jatl01jkr_t gm_k6jatl01jkr[1] __attribute__((aligned(8)));
extern const gm_k6ogl6vmc4r_t gm_k6ogl6vmc4r[1] __attribute__((aligned(8)));
extern const gm_k9lmp7f1681_t gm_k9lmp7f1681[1] __attribute__((aligned(8)));
extern const gm_ka7ou2g2rbh_t gm_ka7ou2g2rbh[1] __attribute__((aligned(8)));
extern const gm_kab2j15a6bl_t gm_kab2j15a6bl[1] __attribute__((aligned(8)));
extern const gm_kadkjrg8p54_t gm_kadkjrg8p54[1] __attribute__((aligned(8)));
extern const gm_kakahc46vcu_t gm_kakahc46vcu[1] __attribute__((aligned(8)));
extern const gm_kc4vavs6ohl_t gm_kc4vavs6ohl[1] __attribute__((aligned(8)));
extern const gm_kdicmjcqqa3_t gm_kdicmjcqqa3[1] __attribute__((aligned(8)));
extern const gm_kdpdp43fgkn_t gm_kdpdp43fgkn[1] __attribute__((aligned(8)));
extern const gm_keot2ffrugh_t gm_keot2ffrugh[1] __attribute__((aligned(8)));
extern const gm_kf4jqnuehk8_t gm_kf4jqnuehk8[1] __attribute__((aligned(8)));
extern const gm_kfg7n313qio_t gm_kfg7n313qio[1] __attribute__((aligned(8)));
extern const gm_kg99dahnqc1_t gm_kg99dahnqc1[1] __attribute__((aligned(8)));
extern const gm_kj6q0en85k1_t gm_kj6q0en85k1[1] __attribute__((aligned(8)));
extern const gm_kki0mcoqmlc_t gm_kki0mcoqmlc[1] __attribute__((aligned(8)));
extern const gm_kkojatl8t06_t gm_kkojatl8t06[1] __attribute__((aligned(8)));
extern const gm_klgdnp2tggj_t gm_klgdnp2tggj[1] __attribute__((aligned(8)));
extern const gm_klui7mk871s_t gm_klui7mk871s[1] __attribute__((aligned(8)));
extern const gm_knf1jeoq425_t gm_knf1jeoq425[1] __attribute__((aligned(8)));
extern const gm_knv44ken7vj_t gm_knv44ken7vj[1] __attribute__((aligned(8)));
extern const gm_ko8m4efada6_t gm_ko8m4efada6[1] __attribute__((aligned(8)));
extern const gm_kp3jacqh2jp_t gm_kp3jacqh2jp[1] __attribute__((aligned(8)));
extern const gm_kp9fj7eotpk_t gm_kp9fj7eotpk[1] __attribute__((aligned(8)));
extern const gm_kr6bh0vc4ij_t gm_kr6bh0vc4ij[1] __attribute__((aligned(8)));
extern const gm_kr6tj9ir4o1_t gm_kr6tj9ir4o1[1] __attribute__((aligned(8)));
extern const gm_krblea7vjeq_t gm_krblea7vjeq[1] __attribute__((aligned(8)));
extern const gm_ksoha3n1t84_t gm_ksoha3n1t84[1] __attribute__((aligned(8)));
extern const gm_ktf2itiartk_t gm_ktf2itiartk[1] __attribute__((aligned(8)));
extern const gm_ktn4hvr3bn3_t gm_ktn4hvr3bn3[1] __attribute__((aligned(8)));
extern const gm_ktqg8o79jhs_t gm_ktqg8o79jhs[1] __attribute__((aligned(8)));
extern const gm_ku3cuufa1p4_t gm_ku3cuufa1p4[1] __attribute__((aligned(8)));
extern const gm_ku65m25phbn_t gm_ku65m25phbn[1] __attribute__((aligned(8)));
extern const gm_kvb4b5md57i_t gm_kvb4b5md57i[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0116oq3lk1rs[4];
extern const uint8_t gm_s018g1qkt4p93[9];
extern const uint8_t gm_s020nnomb61pi[11];
extern const uint8_t gm_s039kgqbmm0mv[10];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s03s7smc9pnp4[8];
extern const uint8_t gm_s048hmhpmbi7c[8];
extern const uint8_t gm_s057lt2ftppgt[21];
extern const uint8_t gm_s070mdv4o3o2t[28];
extern const uint8_t gm_s0814i1l1mghr[13];
extern const uint8_t gm_s0886ibkvne07[52];
extern const uint8_t gm_s08mr7037nglf[5];
extern const uint8_t gm_s0a1ag8clb46q[13];
extern const uint8_t gm_s0b795193rvs2[7];
extern const uint8_t gm_s0bpji6inee0r[19];
extern const uint8_t gm_s0cbtht1q1psr[17];
extern const uint8_t gm_s0ek1hibl01t2[47];
extern const uint8_t gm_s0fim1krogkdi[18];
extern const uint8_t gm_s0g6c2mg1vd79[39];
extern const uint8_t gm_s0h9r2boh81d2[65];
extern const uint8_t gm_s0kbmt1jdfkkg[14];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0mtf4em37at6[29];
extern const uint8_t gm_s0n03nrf296lf[33];
extern const uint8_t gm_s0o9ngaj56qhu[12];
extern const uint8_t gm_s0or3fmpls89m[8];
extern const uint8_t gm_s0pi0emdqd3vb[2];
extern const uint8_t gm_s0tcmdi0f1hme[46];
extern const uint8_t gm_s0u47ivcj4oar[8];
extern const uint8_t gm_s0u8mps9im3l5[42];
extern const uint8_t gm_s10c6kdop6107[76];
extern const uint8_t gm_s16mf4cvajh59[13];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1ecd3tdb8cgq[8];
extern const uint8_t gm_s1g69u68g0ra5[3];
extern const uint8_t gm_s1ibrsd5chnot[21];
extern const uint8_t gm_s1jr736ro7ss3[4];
extern const uint8_t gm_s1l1fmn0hvo9d[68];
extern const uint8_t gm_s1lh34nabv9g2[5];
extern const uint8_t gm_s1luj6qiaolq1[34];
extern const uint8_t gm_s1q2nkavemrqf[9];
extern const uint8_t gm_s1s57v200fem0[6];
extern const uint8_t gm_s1sbi8ubhu50k[51];
extern const uint8_t gm_s1tdqlhdsnu5l[14];
extern const uint8_t gm_s1tv0n9hk7497[58];
extern const uint8_t gm_s1u0odc4938o8[58];
extern const uint8_t gm_s1vtc1o6iel66[2];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s226st57gplo6[7];
extern const uint8_t gm_s2328gjukbu28[16];
extern const uint8_t gm_s23n3pek53qm1[24];
extern const uint8_t gm_s24frr2u6q1at[9];
extern const uint8_t gm_s252dj7ek002d[8];
extern const uint8_t gm_s2568a81aaotm[70];
extern const uint8_t gm_s26crtotu14pn[3];
extern const uint8_t gm_s277jq8ulrihr[7];
extern const uint8_t gm_s27tupsc0esm0[17];
extern const uint8_t gm_s2bl27qev8o2g[47];
extern const uint8_t gm_s2bl9bnncn3nj[8];
extern const uint8_t gm_s2bp59r6c3pt6[23];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2dr5fk8djior[58];
extern const uint8_t gm_s2e2o3u4kr3q0[5];
extern const uint8_t gm_s2lvi3hi0vkjl[30];
extern const uint8_t gm_s2m4r2316r14d[11];
extern const uint8_t gm_s2oe2s4851fv5[4];
extern const uint8_t gm_s2ph9f020upd2[7];
extern const uint8_t gm_s2pjtecsb3r85[56];
extern const uint8_t gm_s2q18esn6v4q4[17];
extern const uint8_t gm_s2t2dldl583td[24];
extern const uint8_t gm_s2to760maglj8[13];
extern const uint8_t gm_s30jlcv6uaqf6[12];
extern const uint8_t gm_s30po4sp7tnru[26];
extern const uint8_t gm_s30rt0lbjn52b[19];
extern const uint8_t gm_s31g9ftlb6lgj[11];
extern const uint8_t gm_s3347hvco05di[6];
extern const uint8_t gm_s33a8rv0vs9rh[3];
extern const uint8_t gm_s33h2lce46bnm[9];
extern const uint8_t gm_s34sbia23trj3[3];
extern const uint8_t gm_s35gfshei80n5[8];
extern const uint8_t gm_s36eqnq31lemp[29];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3a1gf31m3ei6[10];
extern const uint8_t gm_s3ackkputege8[24];
extern const uint8_t gm_s3bakerohlr2a[3];
extern const uint8_t gm_s3cv29r83pgn4[6];
extern const uint8_t gm_s3dj47j0skrv7[60];
extern const uint8_t gm_s3e1pn3bonjpd[9];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3ip7072og1t3[8];
extern const uint8_t gm_s3jee7k0fg1iu[60];
extern const uint8_t gm_s3kin7bltuqdc[35];
extern const uint8_t gm_s3kumt3nslbnp[9];
extern const uint8_t gm_s3l9vh8s8h1c1[54];
extern const uint8_t gm_s3m769if3iik9[32];
extern const uint8_t gm_s3mnje3d1c6qa[27];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p8lcj7mb79t[35];
extern const uint8_t gm_s3s5u5e6aukj7[48];
extern const uint8_t gm_s3s76fqo1a9jk[24];
extern const uint8_t gm_s3sgbpnnlr6sb[5];
extern const uint8_t gm_s3ukoldgd7ran[24];
extern const uint8_t gm_s407iureo3mia[17];
extern const uint8_t gm_s4109lou8dsdj[12];
extern const uint8_t gm_s419erk5rpblh[39];
extern const uint8_t gm_s4296alm81si3[14];
extern const uint8_t gm_s42fqdud8jceo[17];
extern const uint8_t gm_s44hmpi9drj41[24];
extern const uint8_t gm_s454sq1vshj3e[77];
extern const uint8_t gm_s48kgrvvt4siu[13];
extern const uint8_t gm_s48mth5kvvbh6[69];
extern const uint8_t gm_s48njnbffa02m[5];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4e657clfm7ik[11];
extern const uint8_t gm_s4fd35uidvgkn[4];
extern const uint8_t gm_s4gda3ab1m4m9[54];
extern const uint8_t gm_s4gpk7qrpl657[42];
extern const uint8_t gm_s4h6hphsrrhvo[14];
extern const uint8_t gm_s4hkvakvlumnl[34];
extern const uint8_t gm_s4hv5fsmnuq3r[15];
extern const uint8_t gm_s4l2s2smm9apo[21];
extern const uint8_t gm_s4mqk7h9f98g3[30];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4rr6a2j9pjhb[35];
extern const uint8_t gm_s4s1nl0uacdl1[22];
extern const uint8_t gm_s4ss30tejbl47[32];
extern const uint8_t gm_s4v8j7s5sr5c1[66];
extern const uint8_t gm_s537q3uugt6rj[90];
extern const uint8_t gm_s542rn9shphg8[16];
extern const uint8_t gm_s5bj0g5l66kjo[43];
extern const uint8_t gm_s5bvhb1j14g3q[9];
extern const uint8_t gm_s5cr5924ev095[65];
extern const uint8_t gm_s5e5797b1jurs[20];
extern const uint8_t gm_s5fgj0n2t69gl[8];
extern const uint8_t gm_s5fp4pem84feo[14];
extern const uint8_t gm_s5frmv5tebja4[50];
extern const uint8_t gm_s5gaofiqkqtj6[6];
extern const uint8_t gm_s5hmldklohj31[36];
extern const uint8_t gm_s5hode9408atm[9];
extern const uint8_t gm_s5hom3aej4i0k[10];
extern const uint8_t gm_s5i5916q14n4u[11];
extern const uint8_t gm_s5iqbpk190ist[14];
extern const uint8_t gm_s5ivi0sts5foi[9];
extern const uint8_t gm_s5j39opibacm9[12];
extern const uint8_t gm_s5kue8bfcvqfr[27];
extern const uint8_t gm_s5lecs8v1je8f[18];
extern const uint8_t gm_s5m9qimbv7e8k[3];
extern const uint8_t gm_s5magefo2cq54[10];
extern const uint8_t gm_s5n2fcc13shk3[7];
extern const uint8_t gm_s5r4hcdoqsklk[53];
extern const uint8_t gm_s5trirh6cc9u8[86];
extern const uint8_t gm_s5v77412turdm[10];
extern const uint8_t gm_s5vogfeoqmvr7[4];
extern const uint8_t gm_s60eo1gv73iic[5];
extern const uint8_t gm_s61oa7qjdgj6d[57];
extern const uint8_t gm_s65dghs61r7cp[13];
extern const uint8_t gm_s675qdc57vqo0[49];
extern const uint8_t gm_s67fd8s6hf84e[24];
extern const uint8_t gm_s68nsnvq9a8da[20];
extern const uint8_t gm_s69crkid1kjkv[22];
extern const uint8_t gm_s6a2r0c9rjsfi[22];
extern const uint8_t gm_s6bs3s06kr0hi[10];
extern const uint8_t gm_s6c128h826nsg[25];
extern const uint8_t gm_s6d57grm686e3[27];
extern const uint8_t gm_s6e8s18mgu3dj[19];
extern const uint8_t gm_s6hm1n44pvhl2[50];
extern const uint8_t gm_s6iln1emufss5[20];
extern const uint8_t gm_s6j4ug98j8dce[39];
extern const uint8_t gm_s6jhtq2i0nhlu[19];
extern const uint8_t gm_s6jl7m58qn5mg[20];
extern const uint8_t gm_s6kovajv9bgg3[24];
extern const uint8_t gm_s6lnp3h2ojl1f[77];
extern const uint8_t gm_s6lr92ekld44s[13];
extern const uint8_t gm_s6m55kvvtug5k[12];
extern const uint8_t gm_s6m88j5u3flig[6];
extern const uint8_t gm_s6nbs6o2qkgvg[16];
extern const uint8_t gm_s6ofccoi3ursa[12];
extern const uint8_t gm_s6oom4f88nlt6[27];
extern const uint8_t gm_s6tk7vj0njd3g[35];
extern const uint8_t gm_s719fakvceli5[11];
extern const uint8_t gm_s71idfs8d1gmo[12];
extern const uint8_t gm_s71l0hs29ihls[39];
extern const uint8_t gm_s73ofu7ms28r6[23];
extern const uint8_t gm_s73qv4ju7m615[18];
extern const uint8_t gm_s74e79gh1o7o8[237];
extern const uint8_t gm_s756ctefg4er5[59];
extern const uint8_t gm_s76ud0alkjfse[4];
extern const uint8_t gm_s786i8duem00q[27];
extern const uint8_t gm_s7a42e93eb2m6[15];
extern const uint8_t gm_s7agona8glbka[13];
extern const uint8_t gm_s7c8ep4trp7bk[7];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7fpdr39r789h[15];
extern const uint8_t gm_s7ipvt5onv6ht[4];
extern const uint8_t gm_s7l5ja8irjnif[53];
extern const uint8_t gm_s7moa4u0q6e5d[8];
extern const uint8_t gm_s7oeg458clh6b[51];
extern const uint8_t gm_s7pnhdrn5iusl[53];
extern const uint8_t gm_s7qcnd652ae6d[25];
extern const uint8_t gm_s7ss5dueeuc9a[5];
extern const uint8_t gm_s7tvcka4r1prv[10];
extern const uint8_t gm_s7u6ij52clodh[7];
extern const uint8_t gm_s7ucknluds45h[5];
extern const uint8_t gm_s7uepsfl7trr3[70];
extern const uint8_t gm_s81l00c48rg4v[26];
extern const uint8_t gm_s83uh7m5068c7[14];
extern const uint8_t gm_s84ckbhm2d3ul[9];
extern const uint8_t gm_s84slj5sakdj6[7];
extern const uint8_t gm_s854pefj7q39a[10];
extern const uint8_t gm_s85dm2g5teksu[7];
extern const uint8_t gm_s867pan9gjjlg[39];
extern const uint8_t gm_s86g8amsftemj[8];
extern const uint8_t gm_s885vckaljhqv[3];
extern const uint8_t gm_s88makc8ms40g[271];
extern const uint8_t gm_s89fn6dpk70na[17];
extern const uint8_t gm_s8abg3vemofr6[4];
extern const uint8_t gm_s8d8bnm2cl1li[7];
extern const uint8_t gm_s8e4i8e286ns3[25];
extern const uint8_t gm_s8elfu9mreigg[24];
extern const uint8_t gm_s8eoogq65pabj[44];
extern const uint8_t gm_s8jclq8b6mi27[17];
extern const uint8_t gm_s8krdq6a1r5nt[53];
extern const uint8_t gm_s8lvo4deu27ek[16];
extern const uint8_t gm_s8mrl2natb3kq[162];
extern const uint8_t gm_s8nqtbn86t1qf[16];
extern const uint8_t gm_s8oho6fnunkdm[14];
extern const uint8_t gm_s8p032eorpf80[3];
extern const uint8_t gm_s8p1h96ji9kh0[6];
extern const uint8_t gm_s8pn1mi65qe3c[11];
extern const uint8_t gm_s8pt0g4bme9og[30];
extern const uint8_t gm_s8smqaa2ks5mb[9];
extern const uint8_t gm_s8tcfoh4csv95[21];
extern const uint8_t gm_s903nhsp8hiug[14];
extern const uint8_t gm_s90v506qgl3r0[11];
extern const uint8_t gm_s91ab3v9oinn7[11];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s920dpvvv6cej[4];
extern const uint8_t gm_s9236sqnmc8uc[9];
extern const uint8_t gm_s92f6uihka8a6[16];
extern const uint8_t gm_s94bv82atjueb[5];
extern const uint8_t gm_s94loquj8r6hq[19];
extern const uint8_t gm_s966nqk7bt67q[19];
extern const uint8_t gm_s96bbamhk00af[29];
extern const uint8_t gm_s9819enjtsd7t[10];
extern const uint8_t gm_s99d8nbbgh68j[15];
extern const uint8_t gm_s9aa9jihjgf22[9];
extern const uint8_t gm_s9c2oj94op2h6[10];
extern const uint8_t gm_s9cduqitehhdu[13];
extern const uint8_t gm_s9cg870cl2t07[6];
extern const uint8_t gm_s9d8lr4ogalse[23];
extern const uint8_t gm_s9d990kf69gae[7];
extern const uint8_t gm_s9gvr11eg30o7[31];
extern const uint8_t gm_s9h0c99c5auht[3];
extern const uint8_t gm_s9h42skj8t388[90];
extern const uint8_t gm_s9hst152mpfjl[42];
extern const uint8_t gm_s9j65lfldjn8j[20];
extern const uint8_t gm_s9kclu2dkmivs[24];
extern const uint8_t gm_s9nc0lk9srfom[8];
extern const uint8_t gm_s9nvmaqikg2bc[8];
extern const uint8_t gm_s9p1knha37i5h[27];
extern const uint8_t gm_s9pqiujjjjsta[55];
extern const uint8_t gm_s9tth144tddms[13];
extern const uint8_t gm_s9uf4t24m7c3t[31];
extern const uint8_t gm_s9vatvuvh26vj[32];
extern const uint8_t gm_s9vfcoh7jj30b[17];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa02hnnbcobh9[36];
extern const uint8_t gm_sa0alba1kin3k[8];
extern const uint8_t gm_sa0kbl9vbckel[8];
extern const uint8_t gm_sa2qid34u7vod[39];
extern const uint8_t gm_sa349un8b060v[19];
extern const uint8_t gm_sa45sq4bgugc4[50];
extern const uint8_t gm_sa71447djt33j[49];
extern const uint8_t gm_sa7g9ebnm90nd[100];
extern const uint8_t gm_sa92b78uccipd[26];
extern const uint8_t gm_sabg8jacekhg6[96];
extern const uint8_t gm_sac45tip59t28[26];
extern const uint8_t gm_sad0udrpgk27o[3];
extern const uint8_t gm_sad95m298up5o[44];
extern const uint8_t gm_saed870gk04of[14];
extern const uint8_t gm_saeqiapbqfqhj[28];
extern const uint8_t gm_sag54uem03dhc[17];
extern const uint8_t gm_sahhdqu3892em[17];
extern const uint8_t gm_sai3vjkob4s2v[10];
extern const uint8_t gm_sait90vqr6gam[33];
extern const uint8_t gm_sakto9q5516h3[50];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sao63co4ca3js[34];
extern const uint8_t gm_saojq2l3thnfg[14];
extern const uint8_t gm_sapag1m4a00vt[16];
extern const uint8_t gm_sape9vso1m5fa[2];
extern const uint8_t gm_sarl3i9jhbaa4[61];
extern const uint8_t gm_sauf6ibu7mnba[5];
extern const uint8_t gm_savkl1knf20fd[11];
extern const uint8_t gm_savtbnmf9bjnr[17];
extern const uint8_t gm_sb0sf4cj1u78i[12];
extern const uint8_t gm_sb1sh2ue7631q[12];
extern const uint8_t gm_sb26s4qotngkv[27];
extern const uint8_t gm_sb2g05uae0a5c[73];
extern const uint8_t gm_sb49lg0fssjs7[19];
extern const uint8_t gm_sb6o09d34a4ta[8];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb9352gc5i144[21];
extern const uint8_t gm_sba4cjt08ps1i[58];
extern const uint8_t gm_sbbucsktpih4c[44];
extern const uint8_t gm_sbcq15b9em6fm[9];
extern const uint8_t gm_sbe61ep7tock5[5];
extern const uint8_t gm_sbgcf6rjaqh5h[8];
extern const uint8_t gm_sbgg6ditbtoea[11];
extern const uint8_t gm_sbiv1tnsmo6hr[35];
extern const uint8_t gm_sbiv3c5qa6ipi[6];
extern const uint8_t gm_sbkdguo8k1k9v[19];
extern const uint8_t gm_sbkv73ka66bk5[42];
extern const uint8_t gm_sbl7p8tv4j986[17];
extern const uint8_t gm_sbldpr44kjle1[25];
extern const uint8_t gm_sbmip2b8id5kt[4];
extern const uint8_t gm_sbq9k9kvdokbf[20];
extern const uint8_t gm_sbu7knoujlojo[56];
extern const uint8_t gm_sbv2g4bojm899[104];
extern const uint8_t gm_sbvqgqcoh1qhn[56];
extern const uint8_t gm_sc0brfbvonphe[64];
extern const uint8_t gm_sc21u906vi2gp[72];
extern const uint8_t gm_sc5r1r2po4512[6];
extern const uint8_t gm_sc6st5mdtp49u[16];
extern const uint8_t gm_sc7nhpcejp1mj[21];
extern const uint8_t gm_sc7o25d56sh4d[9];
extern const uint8_t gm_sca8l83n950sa[8];
extern const uint8_t gm_scfgh3fkfcf0s[14];
extern const uint8_t gm_schgt5qiipu2t[7];
extern const uint8_t gm_scie7c08n3kes[146];
extern const uint8_t gm_scobpbsitcahe[10];
extern const uint8_t gm_scotq6054g01h[6];
extern const uint8_t gm_scrq475mutg06[4];
extern const uint8_t gm_scs7jonv1denn[64];
extern const uint8_t gm_sct8p36kk9r5q[5];
extern const uint8_t gm_scvb80fgq305s[11];
extern const uint8_t gm_scvbgrionqh1g[75];
extern const uint8_t gm_sd1tvohjm34vg[37];
extern const uint8_t gm_sd1uj6gf5v8qh[8];
extern const uint8_t gm_sd276t5aajuq8[3];
extern const uint8_t gm_sd2mrmucl6ngt[7];
extern const uint8_t gm_sd41m8r3ekflv[20];
extern const uint8_t gm_sd5vi98jbevdj[66];
extern const uint8_t gm_sd6gna8nkqir4[4];
extern const uint8_t gm_sd9i4iia5r4dp[72];
extern const uint8_t gm_sdbekdpro29kh[39];
extern const uint8_t gm_sddghgsivu6pc[17];
extern const uint8_t gm_sdgvv61taqc3d[11];
extern const uint8_t gm_sdh3pk0b3jsnu[67];
extern const uint8_t gm_sdi3k3oc2kq9i[15];
extern const uint8_t gm_sdl79mh8cjas1[24];
extern const uint8_t gm_sdrhpr2s6028d[6];
extern const uint8_t gm_sdriahok6illd[12];
extern const uint8_t gm_sdscrog2npict[23];
extern const uint8_t gm_sdsd71bjtv81c[98];
extern const uint8_t gm_sdsu0imtl17e3[3];
extern const uint8_t gm_sdtjos7av9cn7[22];
extern const uint8_t gm_sdtthp48kia81[5];
extern const uint8_t gm_sdv3b0kjlrdl2[46];
extern const uint8_t gm_sdv4asmg9feh5[12];
extern const uint8_t gm_sdvuu27hpddqp[11];
extern const uint8_t gm_se01ng9cs6jft[7];
extern const uint8_t gm_se04n7tgfgnvh[6];
extern const uint8_t gm_se055duut4b83[32];
extern const uint8_t gm_se065qepctbj3[12];
extern const uint8_t gm_se0cqtnfss5el[9];
extern const uint8_t gm_se100h2tovcbn[23];
extern const uint8_t gm_se1pn0lpfg41k[18];
extern const uint8_t gm_se31bb9e7icn2[11];
extern const uint8_t gm_se502suv2csbm[5];
extern const uint8_t gm_se6fhe7nkildm[18];
extern const uint8_t gm_seb4744hqkrro[13];
extern const uint8_t gm_sec6dmbivc7bs[13];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_sede9aur1dpts[82];
extern const uint8_t gm_segrf6njnsvht[69];
extern const uint8_t gm_sehe453la4gnj[9];
extern const uint8_t gm_sej0mmp3fhvu3[20];
extern const uint8_t gm_sejbaeqb5aort[57];
extern const uint8_t gm_sejtof4qcrkoq[8];
extern const uint8_t gm_sek3nvre3su54[17];
extern const uint8_t gm_seqji52qmi3ea[4];
extern const uint8_t gm_sequ7jfvtub5t[10];
extern const uint8_t gm_sere4egksv3ac[103];
extern const uint8_t gm_sett0rbmg4jjf[60];
extern const uint8_t gm_sf18e6o1dss49[6];
extern const uint8_t gm_sf3uq7o37v8ks[13];
extern const uint8_t gm_sf50oc24o4dhk[11];
extern const uint8_t gm_sf6i3pjks8s6u[21];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfde9lsgge1ld[26];
extern const uint8_t gm_sfedolermchpo[19];
extern const uint8_t gm_sfg1e0lbt8sf5[3];
extern const uint8_t gm_sfh7t0gvf9bnt[5];
extern const uint8_t gm_sfhcr4tad3e77[85];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_sfljf7mvjr19m[106];
extern const uint8_t gm_sfm035nfvvou3[29];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmb8jkfrpmiv[8];
extern const uint8_t gm_sfmna3qgfshki[9];
extern const uint8_t gm_sfn640udk6pjn[19];
extern const uint8_t gm_sfpbhobv3f9e4[23];
extern const uint8_t gm_sfrlts7iu6kt3[23];
extern const uint8_t gm_sfsgd7am8l08o[26];
extern const uint8_t gm_sfuqunhihj7cu[7];
extern const uint8_t gm_sg027ftm3ja87[33];
extern const uint8_t gm_sg0v3k1drvvpq[48];
extern const uint8_t gm_sg2v9mrrllp4h[16];
extern const uint8_t gm_sg398rgmck67b[4];
extern const uint8_t gm_sg3a8rmfq3j12[50];
extern const uint8_t gm_sg47fk1l3ancv[19];
extern const uint8_t gm_sg4nlara1m052[14];
extern const uint8_t gm_sg5e6vqb8nie3[18];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg79s08t0g5g9[34];
extern const uint8_t gm_sg7m4t90kovch[35];
extern const uint8_t gm_sg7q4ebvc557r[14];
extern const uint8_t gm_sg8f7kt1n4uc5[48];
extern const uint8_t gm_sg8ojjtakanaa[5];
extern const uint8_t gm_sg8s3e7n1hsck[34];
extern const uint8_t gm_sg90up8jjg51i[15];
extern const uint8_t gm_sg9102k54psou[16];
extern const uint8_t gm_sg9q01iq4gs6d[7];
extern const uint8_t gm_sgankvlme129s[3];
extern const uint8_t gm_sgb7sja94ppju[26];
extern const uint8_t gm_sgc02r26g8j6o[57];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgc7crh43q9tj[6];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sgh9e8ka5t0qj[12];
extern const uint8_t gm_sgk015tlfp2cu[5];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgosg5fctcl72[17];
extern const uint8_t gm_sgp994oe5b2ne[123];
extern const uint8_t gm_sgpo1se8uggtq[18];
extern const uint8_t gm_sgpokbp1avpcv[14];
extern const uint8_t gm_sgqep6dpse2vs[64];
extern const uint8_t gm_sgr7vbgb5cqmg[29];
extern const uint8_t gm_sgtpi35uur9ic[7];
extern const uint8_t gm_sgur19lpnttci[7];
extern const uint8_t gm_sgv98i2v4c6ls[93];
extern const uint8_t gm_sh0huebkcvk29[20];
extern const uint8_t gm_sh0j2ggs1vvoa[2];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh1mtg7vgtsom[11];
extern const uint8_t gm_sh2l5nl06vsci[23];
extern const uint8_t gm_sh3p0d7e3dc4p[5];
extern const uint8_t gm_sh4e4kqha06b3[7];
extern const uint8_t gm_sh4f06c2ecgj1[5];
extern const uint8_t gm_sh5k7nstldaeg[7];
extern const uint8_t gm_sh60fnu12bsq9[24];
extern const uint8_t gm_sh60ig4u675k6[74];
extern const uint8_t gm_sh8fu37sl1p5b[9];
extern const uint8_t gm_sh8j22p8lpudd[15];
extern const uint8_t gm_sh92psivi881g[20];
extern const uint8_t gm_shciqla3d0quk[14];
extern const uint8_t gm_shcmihp6nmad0[10];
extern const uint8_t gm_shdies4nuf4tc[8];
extern const uint8_t gm_shfae2hkjlb47[15];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shl253arneuel[19];
extern const uint8_t gm_shmdne5cle16i[8];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_shoqerd2q4l99[9];
extern const uint8_t gm_shqseesnqrpjf[22];
extern const uint8_t gm_shs3nem6t7u8g[4];
extern const uint8_t gm_sht5iivcbi64u[12];
extern const uint8_t gm_si4cm43juo5bi[7];
extern const uint8_t gm_si7nk951uu78e[16];
extern const uint8_t gm_si7pm1nlmobd4[19];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_siblunnp4nahm[10];
extern const uint8_t gm_sic09fl7nt2ch[27];
extern const uint8_t gm_sicbi0f2lpkk2[4];
extern const uint8_t gm_sif0dkn6qfr02[23];
extern const uint8_t gm_sif9movmkfkm2[17];
extern const uint8_t gm_sigoiei37ooh3[24];
extern const uint8_t gm_sigup1gvr7a13[5];
extern const uint8_t gm_sihb07k8fk2nc[35];
extern const uint8_t gm_sihb3eljrjar6[16];
extern const uint8_t gm_sij5o3c83dah7[11];
extern const uint8_t gm_sijd6ejnpm02u[8];
extern const uint8_t gm_sijhi2d4gchim[10];
extern const uint8_t gm_simh6hd7oitki[22];
extern const uint8_t gm_siqc5cjnsa99v[38];
extern const uint8_t gm_sirn08c749sdd[28];
extern const uint8_t gm_siscc5ella8ma[4];
extern const uint8_t gm_sitlbs33jqqal[2];
extern const uint8_t gm_sj1d6tstgco64[89];
extern const uint8_t gm_sj1gcl0qo4i9p[7];
extern const uint8_t gm_sj2b1u1jl8sml[25];
extern const uint8_t gm_sj62oio2kg58e[20];
extern const uint8_t gm_sj6g27066vk8v[5];
extern const uint8_t gm_sj7kfef17i9q2[9];
extern const uint8_t gm_sja1nsq0b10to[16];
extern const uint8_t gm_sjaapc5hanq0p[5];
extern const uint8_t gm_sjac221bnk353[8];
extern const uint8_t gm_sjbtfuea8qauf[23];
extern const uint8_t gm_sjbtn8nt9amae[3];
extern const uint8_t gm_sjc2du8rt4816[4];
extern const uint8_t gm_sjdmecn43mg7g[5];
extern const uint8_t gm_sje5ju3g50khr[13];
extern const uint8_t gm_sje7f0tutf03b[18];
extern const uint8_t gm_sjehit11lds9h[34];
extern const uint8_t gm_sjf1ubv0c0jn1[38];
extern const uint8_t gm_sjfrmur8rvp24[34];
extern const uint8_t gm_sjgng334veu6f[8];
extern const uint8_t gm_sjhhuab713r3m[34];
extern const uint8_t gm_sji4vvsvb44qu[19];
extern const uint8_t gm_sjik6bsmdi5g2[83];
extern const uint8_t gm_sjjb6u8f31rna[15];
extern const uint8_t gm_sjm9r4dj90vdb[13];
extern const uint8_t gm_sjmk41k41gtlj[11];
extern const uint8_t gm_sjnu6spl5smv6[107];
extern const uint8_t gm_sjoaauk0ndamd[16];
extern const uint8_t gm_sjoo8crl1p58g[9];
extern const uint8_t gm_sjourjtj9e3to[9];
extern const uint8_t gm_sjqf7m3o9alo0[9];
extern const uint8_t gm_sjrrutdn3dhvh[3];
extern const uint8_t gm_sjrvlb7869u1f[57];
extern const uint8_t gm_sjt41g4f7bvrv[32];
extern const uint8_t gm_sk4ro9m1bc5ck[98];
extern const uint8_t gm_sk5t5d1qd2ftu[24];
extern const uint8_t gm_sk6k62bfi6ka6[19];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk77bvr488rq3[10];
extern const uint8_t gm_sk96ie971jidi[4];
extern const uint8_t gm_skbd3tdpfkbk5[24];
extern const uint8_t gm_ske6jjg1tns3b[9];
extern const uint8_t gm_skftljk77e6mu[4];
extern const uint8_t gm_skitlfth41vkq[7];
extern const uint8_t gm_skk0hh6be703h[20];
extern const uint8_t gm_skk6lm5m17t6v[11];
extern const uint8_t gm_skkag3ue0m9in[24];
extern const uint8_t gm_skkpbu0t25nrh[28];
extern const uint8_t gm_skmihva1k80f6[58];
extern const uint8_t gm_skncrb7cb0ivn[22];
extern const uint8_t gm_skprsag8qovlp[22];
extern const uint8_t gm_skqas99ada0fa[26];
extern const uint8_t gm_skr4l871ttakp[13];
extern const uint8_t gm_sks5ueb3h9e10[24];
extern const uint8_t gm_sl02tfafo85hr[29];
extern const uint8_t gm_sl18ijvhkhm7m[8];
extern const uint8_t gm_sl24u2f29gnqn[25];
extern const uint8_t gm_sl2go63ga5soo[8];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl4co37h2cmmb[3];
extern const uint8_t gm_sl4p6vo2bm2sl[15];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_sl5rf5cfkcmdk[7];
extern const uint8_t gm_sl628i1qguhss[13];
extern const uint8_t gm_sl7a8f8pe8le9[21];
extern const uint8_t gm_sla3alt5340mf[8];
extern const uint8_t gm_slc3n2ku5uff5[55];
extern const uint8_t gm_sld5pmb7t0r25[9];
extern const uint8_t gm_slf1jt4j4vgli[9];
extern const uint8_t gm_slf85brqp8fiu[125];
extern const uint8_t gm_slgf61fmeeof0[28];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slhllpfip1vpg[3];
extern const uint8_t gm_slihpvinlr4pp[30];
extern const uint8_t gm_slj3uno8bsqk4[27];
extern const uint8_t gm_slmas8vbhthkn[20];
extern const uint8_t gm_slmii6hjigrcr[7];
extern const uint8_t gm_slmprk6mos437[8];
extern const uint8_t gm_sln7cduaimh0h[14];
extern const uint8_t gm_slnlsebkdpqrk[9];
extern const uint8_t gm_slpl0dlmfo4jt[6];
extern const uint8_t gm_slq8b0dsnkd8e[14];
extern const uint8_t gm_slrmmf184fvu8[26];
extern const uint8_t gm_slsjbc1d3p61j[12];
extern const uint8_t gm_sltjg0sbhbo73[13];
extern const uint8_t gm_sm34bm8ke9n7b[22];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_sm7s66sg1itc1[4];
extern const uint8_t gm_sm89ieaqiarhc[54];
extern const uint8_t gm_sm8koj69v1cfv[5];
extern const uint8_t gm_sm8m4kp0f7r62[13];
extern const uint8_t gm_sm8tqmj46uffd[14];
extern const uint8_t gm_sm9e3sucstgal[9];
extern const uint8_t gm_smd171q6j6al8[20];
extern const uint8_t gm_sme977fiiha9g[56];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_smerqm8g793l6[2];
extern const uint8_t gm_smh02pqf13cjq[19];
extern const uint8_t gm_smi2s23d2qqne[6];
extern const uint8_t gm_smigg1aipbdcm[37];
extern const uint8_t gm_smkeks49vtheo[31];
extern const uint8_t gm_smktpoks16pgi[6];
extern const uint8_t gm_sml9migrmgip7[103];
extern const uint8_t gm_smlifs2umbvsq[8];
extern const uint8_t gm_smloid035k91b[55];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smpb9qb8m3meo[7];
extern const uint8_t gm_smr3su985na96[16];
extern const uint8_t gm_sms4ogdvf6doh[3];
extern const uint8_t gm_smviu3logd6du[4];
extern const uint8_t gm_sn1r957vteiku[8];
extern const uint8_t gm_sn2qlgie5sklu[45];
extern const uint8_t gm_sn2risld8qhf6[65];
extern const uint8_t gm_sn35ih51dmdii[45];
extern const uint8_t gm_sn4ua1mltfudn[13];
extern const uint8_t gm_sn5pv7k63ni4c[11];
extern const uint8_t gm_sn7bvu3mrono4[17];
extern const uint8_t gm_sn88c2jg5b9gv[4];
extern const uint8_t gm_sn8c3ncqbb12q[8];
extern const uint8_t gm_sn937bfucthvg[4];
extern const uint8_t gm_sn9nkqgu8isqo[3];
extern const uint8_t gm_snaa0qqkutias[6];
extern const uint8_t gm_snb6cqvn98fai[13];
extern const uint8_t gm_snccvgkvg2rbv[66];
extern const uint8_t gm_snekrjln06tfl[14];
extern const uint8_t gm_sngug8co99ok1[26];
extern const uint8_t gm_snh0sl2cdagdn[13];
extern const uint8_t gm_snj97npgnlm7d[48];
extern const uint8_t gm_snjpp7e9obf05[10];
extern const uint8_t gm_snkd6gvgqkc4j[36];
extern const uint8_t gm_snm3509s12ig4[26];
extern const uint8_t gm_snm77g00so1si[12];
extern const uint8_t gm_sno4prhi3j67n[52];
extern const uint8_t gm_snod68sv8lqq6[45];
extern const uint8_t gm_snp3hu7kun7ag[23];
extern const uint8_t gm_snqm9b8h9b70a[120];
extern const uint8_t gm_snqnbq4qjgiud[10];
extern const uint8_t gm_snqrph78256p1[8];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snsk55u8cnlkd[28];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_so2blaqutst8g[53];
extern const uint8_t gm_so3hcc3nm7078[40];
extern const uint8_t gm_so3hs9kj1bue6[21];
extern const uint8_t gm_so4k586t2v79t[64];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so6ip6bkb1lgs[9];
extern const uint8_t gm_so71vi5k36o6d[22];
extern const uint8_t gm_so7l0chqarptu[13];
extern const uint8_t gm_so8cik47e3h2s[19];
extern const uint8_t gm_so91sclkgrupd[33];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_so9n4mmd960c7[6];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_soa9mnl4ahjud[8];
extern const uint8_t gm_soerl6rds8b9v[12];
extern const uint8_t gm_sofs2uc27fjvk[3];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_soih9c32vea8r[6];
extern const uint8_t gm_soiotnern2p8m[19];
extern const uint8_t gm_sok5td4pn5ar7[47];
extern const uint8_t gm_sokol7c4qt12p[6];
extern const uint8_t gm_solbcai20h8gs[7];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_sonhdjr4nc418[10];
extern const uint8_t gm_sopcc4aih66es[18];
extern const uint8_t gm_soq0ggq4q028p[18];
extern const uint8_t gm_soq2ek179sau3[19];
extern const uint8_t gm_soqhm2vmt2g9o[21];
extern const uint8_t gm_sorc6ciip4ja7[51];
extern const uint8_t gm_sorj7s21pobku[45];
extern const uint8_t gm_sosrg8fhr95t2[38];
extern const uint8_t gm_soukc8goe066i[6];
extern const uint8_t gm_southrlg4k72m[6];
extern const uint8_t gm_sovlckpk2gctr[16];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp1cnbsshsv9k[18];
extern const uint8_t gm_sp1h1hg79ru76[38];
extern const uint8_t gm_sp1nce97af2b9[6];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp45k690j55rb[330];
extern const uint8_t gm_sp4m2sm1j5k9e[23];
extern const uint8_t gm_sp525daee5j3r[85];
extern const uint8_t gm_sp5b2hbslij9l[5];
extern const uint8_t gm_sp625mljmvm7d[11];
extern const uint8_t gm_sp6eh19rmca8b[36];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp9jtqh284d6q[10];
extern const uint8_t gm_spbe8tkekhitf[194];
extern const uint8_t gm_spdft68ac8308[95];
extern const uint8_t gm_spferj7kepn49[115];
extern const uint8_t gm_spffvcegd6os6[6];
extern const uint8_t gm_spg4d1df6jnji[7];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_splm7v4oko2tv[15];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_spo1m07h1ml30[24];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spp0f644is6jb[12];
extern const uint8_t gm_spp1c7975jken[5];
extern const uint8_t gm_spq70fpukdeb8[7];
extern const uint8_t gm_spqf88ftq0gqk[29];
extern const uint8_t gm_spqsghvh824ch[50];
extern const uint8_t gm_sprt3p79om6rs[16];
extern const uint8_t gm_spu32ed945op3[49];
extern const uint8_t gm_spvjnpejqaf76[18];
extern const uint8_t gm_sq17986ir1cd2[41];
extern const uint8_t gm_sq1oij2hrovtv[4];
extern const uint8_t gm_sq6kdq5587s3n[11];
extern const uint8_t gm_sq74d2mm90j1l[12];
extern const uint8_t gm_sq7hosdc1dcud[25];
extern const uint8_t gm_sq800qhfmpfk7[39];
extern const uint8_t gm_sqa5gdfklkjii[39];
extern const uint8_t gm_sqalimuc6s35k[32];
extern const uint8_t gm_sqbeg0292ok95[7];
extern const uint8_t gm_sqe4aodms9tfs[14];
extern const uint8_t gm_sqjl5ctt5ah23[8];
extern const uint8_t gm_sqnu8fg3ikbeg[35];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqp19rc6ncseh[60];
extern const uint8_t gm_sqp26euqk4rkd[16];
extern const uint8_t gm_sqqh9r6c17rju[7];
extern const uint8_t gm_sqrjr8qjf37v8[17];
extern const uint8_t gm_sqrv3igf39742[6];
extern const uint8_t gm_sqtdrs7a8a9fj[5];
extern const uint8_t gm_sqtvhnbm32dvp[23];
extern const uint8_t gm_sqvmq8s6lkh1c[98];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr2i0hp71qc0v[6];
extern const uint8_t gm_sr389r8t7d0mf[11];
extern const uint8_t gm_sr4magk9naq4q[23];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr5mr0r3jci3n[12];
extern const uint8_t gm_sr7ga013iei9a[4];
extern const uint8_t gm_sr9q8kbf253ia[45];
extern const uint8_t gm_srb6jo7bihtpb[14];
extern const uint8_t gm_src0qvon2jl38[28];
extern const char gm_src1vqcngjdmom7[];
extern const char gm_src2l8r1fo101rn[];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_src3s76fqo1a9jk[];
extern const char gm_src4bf0k692g3lg[];
extern const char gm_src4vq75vtnd3bq[];
extern const uint8_t gm_src6o2vd3tqas[343];
extern const char gm_src786i8duem00q[];
extern const char gm_src8sgunk80orlb[];
extern const char gm_srcb9ccvcdlp6nm[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcdo1hnokt0mq8[];
extern const char gm_srcegq43u5q468e[];
extern const char gm_srcfsgd7am8l08o[];
extern const char gm_srch081ittgol24[];
extern const char gm_srch470kggqbqqi[];
extern const char gm_srcici0r1ok5poc[];
extern const char gm_srcicq0s9qknrke[];
extern const char gm_srck2hgk32jk2a3[];
extern const char gm_srck6bk8q21r07v[];
extern const char gm_srckksgqim0hrum[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcr4magk9naq4q[];
extern const char gm_srcs9q7ghsrcgv5[];
extern const char gm_srcvksed7nkdegg[];
extern const char gm_srcvn94halp7d1n[];
extern const uint8_t gm_srd5daqbo6ilc[58];
extern const uint8_t gm_srd9nmnenu6c1[9];
extern const uint8_t gm_srde9g7jkr6t8[19];
extern const uint8_t gm_srfcef0kpuv1k[3];
extern const uint8_t gm_srgp1m0q2ut8m[12];
extern const uint8_t gm_srio0gkdttkj2[61];
extern const uint8_t gm_srk226j8lb4rq[9];
extern const uint8_t gm_srmistf0k19ab[72];
extern const uint8_t gm_sroje34o1kfta[38];
extern const uint8_t gm_srqr27qbutlf7[78];
extern const uint8_t gm_srrq1irp1jfep[12];
extern const uint8_t gm_srs4r9h62u04l[13];
extern const uint8_t gm_srseag2mc3c6u[115];
extern const uint8_t gm_srtkupsn5fo0o[123];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srvl2rg1hpk9a[16];
extern const uint8_t gm_ss2l6r6gldk9s[23];
extern const uint8_t gm_ss3cao14a6jed[13];
extern const uint8_t gm_ss3f61htk015v[7];
extern const uint8_t gm_ss3kdmf5g7qmv[82];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_ss57t1l5iltlq[14];
extern const uint8_t gm_ss5q3rrcb010f[27];
extern const uint8_t gm_ss738pdss75oa[9];
extern const uint8_t gm_ss8v6rf5v54r7[9];
extern const uint8_t gm_ss9sitl8h5uvg[18];
extern const uint8_t gm_ssa5e93p23oqi[90];
extern const uint8_t gm_ssahfv3fs006c[10];
extern const uint8_t gm_sscsdlec4a8vt[18];
extern const uint8_t gm_ssd99k9slj99i[3];
extern const uint8_t gm_ssdhcleah4ujj[16];
extern const uint8_t gm_ssdq5556n77en[42];
extern const uint8_t gm_ssevkle1ss77c[13];
extern const uint8_t gm_ssf8mqtfpipac[45];
extern const uint8_t gm_ssfcudki1m4ds[170];
extern const uint8_t gm_ssfjmtpagd1pu[6];
extern const uint8_t gm_ssg5cub3gqpc7[13];
extern const uint8_t gm_sshv7blujc475[52];
extern const uint8_t gm_ssi40jo2ghpq5[24];
extern const uint8_t gm_ssittsnqegtmd[16];
extern const uint8_t gm_ssjpne8pvea7e[23];
extern const uint8_t gm_ssm3bl5los9iv[5];
extern const uint8_t gm_ssmb6ukuk62fe[53];
extern const uint8_t gm_ssnjqj4qermak[6];
extern const uint8_t gm_ssnku2e1q7u3k[13];
extern const uint8_t gm_sspd8sv58p3ks[72];
extern const uint8_t gm_ssq1no648r8mj[63];
extern const uint8_t gm_ssr91slt3ah1c[11];
extern const uint8_t gm_ssuviq43v4ptn[51];
extern const uint8_t gm_st02nolqdtiev[9];
extern const uint8_t gm_st2nn5u1qsdr0[9];
extern const uint8_t gm_st41kcig385p4[25];
extern const uint8_t gm_st49tt11e1avl[8];
extern const uint8_t gm_st4t0ufodvddp[59];
extern const uint8_t gm_st547kc8a6rg5[16];
extern const uint8_t gm_st6hj8v0h80gt[6];
extern const uint8_t gm_st7fm661apctp[17];
extern const uint8_t gm_st7j9rqo01n3i[17];
extern const uint8_t gm_st87fk7ojs4l8[6];
extern const uint8_t gm_sta91ot91ebrb[11];
extern const uint8_t gm_stb0ck7v8hutn[8];
extern const uint8_t gm_stbfccqg9qrkr[7];
extern const uint8_t gm_stbrououb87po[51];
extern const uint8_t gm_stcivomuinkhh[21];
extern const uint8_t gm_std7upetcqgjg[41];
extern const uint8_t gm_stdh0kbfgj33k[9];
extern const uint8_t gm_stdvq0tcga0vp[8];
extern const uint8_t gm_stfpae614bc1t[35];
extern const uint8_t gm_sti61120eur38[59];
extern const uint8_t gm_stingg155o3k5[8];
extern const uint8_t gm_stmau395n74vu[86];
extern const uint8_t gm_stoicv7ns2elf[14];
extern const uint8_t gm_stomts41b7rc3[5];
extern const uint8_t gm_str5cv7vo3ins[24];
extern const uint8_t gm_sttjufsdc5704[7];
extern const uint8_t gm_stu0uvs5p21oc[17];
extern const uint8_t gm_stucn95m8hs6h[9];
extern const uint8_t gm_stuutd7nfq21h[3];
extern const uint8_t gm_stvspp709ordv[3];
extern const uint8_t gm_su036f1aq9858[23];
extern const uint8_t gm_su22guvkav5b5[21];
extern const uint8_t gm_su2flp9mbv542[38];
extern const uint8_t gm_su6n29b7mlgqj[11];
extern const uint8_t gm_su8bu9ae1ds2f[19];
extern const uint8_t gm_su981gl4jgjg2[3];
extern const uint8_t gm_sua01pcqp9hid[29];
extern const uint8_t gm_sua08g8f9l2h5[12];
extern const uint8_t gm_sudnegb3umvac[12];
extern const uint8_t gm_suekibjsm2ees[34];
extern const uint8_t gm_suendu2vrbm6r[8];
extern const uint8_t gm_sugv53k5dm8d7[24];
extern const uint8_t gm_suitv8mjj9ki7[3];
extern const uint8_t gm_suk7nc9hc39vu[13];
extern const uint8_t gm_suketc630ddb9[61];
extern const uint8_t gm_sukjjfkvr8401[40];
extern const uint8_t gm_sumgmkmso5sgi[8];
extern const uint8_t gm_sun80ccb875r1[13];
extern const uint8_t gm_suncgsc2jc1to[16];
extern const uint8_t gm_suntqnp3vfhar[16];
extern const uint8_t gm_suornq817q1pp[40];
extern const uint8_t gm_supnh5d0f56vu[8];
extern const uint8_t gm_suptd32i8k1qp[26];
extern const uint8_t gm_suq3bgh3anb87[58];
extern const uint8_t gm_suro6ues1f2m7[47];
extern const uint8_t gm_sv02k1ik556bb[28];
extern const uint8_t gm_sv0odl408mcff[24];
extern const uint8_t gm_sv3b9otfi5rpg[24];
extern const uint8_t gm_sv5ocddemulil[22];
extern const uint8_t gm_svb0o9boa5j7e[29];
extern const uint8_t gm_svc4683ihq7oh[7];
extern const uint8_t gm_sveqamj7c2438[12];
extern const uint8_t gm_svf6c78u0jfvo[18];
extern const uint8_t gm_svgk3n4sk1uat[9];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svokmu75u5n0c[14];
extern const uint8_t gm_svqbt6tnehohi[14];
extern const uint8_t gm_svr1ohtrtj17p[64];
extern const uint8_t gm_svrv9jmovu8v4[20];
extern const uint8_t gm_svsm5u96riots[18];
extern const uint8_t gm_svt8aldhoetro[3];
extern const uint8_t gm_svubtddeidu1d[2];
extern const uint8_t gm_svv8ekm8mbf1b[7];
extern const gm_spec *const gm_tpl00b67aeoiuop_s[];
extern const gm_spec *const gm_tpl01td1tko3qio_s[];
extern const gm_tmpl gm_tpl07e4gjk0ub6d;
extern const uint32_t gm_tpl07e4gjk0ub6d_i[];
extern const gm_tmpl_piece gm_tpl07e4gjk0ub6d_p[];
extern const gm_spec *const gm_tpl07e4gjk0ub6d_s[];
extern const gm_spec *const gm_tpl07mnbdjjl9l9_s[];
extern const uint32_t gm_tpl083ga8282tol_i[];
extern const gm_tmpl_piece gm_tpl09i91qe7df8d_p[];
extern const gm_tmpl gm_tpl0gp8c85b2lf5;
extern const uint32_t gm_tpl0gp8c85b2lf5_i[];
extern const gm_tmpl_piece gm_tpl0gp8c85b2lf5_p[];
extern const gm_spec *const gm_tpl0gp8c85b2lf5_s[];
extern const gm_tmpl gm_tpl0i3m534oiqrt;
extern const uint32_t gm_tpl0i3m534oiqrt_i[];
extern const gm_tmpl_piece gm_tpl0i3m534oiqrt_p[];
extern const gm_spec *const gm_tpl0i3m534oiqrt_s[];
extern const gm_tmpl_piece gm_tpl0jj60jomb08c_p[];
extern const uint32_t gm_tpl0nkr24e0pbov_i[];
extern const gm_tmpl_piece gm_tpl0nkr24e0pbov_p[];
extern const gm_spec *const gm_tpl0o2pvt74r1jo_s[];
extern const uint32_t gm_tpl0o80ilivc5vg_i[];
extern const gm_spec *const gm_tpl0q3rsndpu857_s[];
extern const gm_tmpl_piece gm_tpl0uott3s3afvp_p[];
extern const gm_tmpl_piece gm_tpl0v2pofusugn6_p[];
extern const uint32_t gm_tpl0vock46lp3ec_i[];
extern const gm_tmpl_piece gm_tpl128vde47jcsu_p[];
extern const gm_tmpl_piece gm_tpl17l9mok2be4a_p[];
extern const uint32_t gm_tpl19m2mv1u5l7n_i[];
extern const gm_tmpl gm_tpl1c419vqpem2n;
extern const uint32_t gm_tpl1c419vqpem2n_i[];
extern const gm_tmpl_piece gm_tpl1c419vqpem2n_p[];
extern const gm_spec *const gm_tpl1c419vqpem2n_s[];
extern const gm_spec *const gm_tpl1hek9uhvdtmo_s[];
extern const gm_tmpl gm_tpl1lj3ah7qeq42;
extern const uint32_t gm_tpl1lj3ah7qeq42_i[];
extern const gm_tmpl_piece gm_tpl1lj3ah7qeq42_p[];
extern const gm_spec *const gm_tpl1lj3ah7qeq42_s[];
extern const uint32_t gm_tpl1nu6rmh8q2pa_i[];
extern const gm_spec *const gm_tpl1o8uodh0pvjc_s[];
extern const uint32_t gm_tpl1qq6rf1tb5ds_i[];
extern const gm_tmpl_piece gm_tpl1u24a06iag0n_p[];
extern const uint32_t gm_tpl1u3j3qlmtjj2_i[];
extern const gm_spec *const gm_tpl20lquokhrvrc_s[];
extern const gm_tmpl_piece gm_tpl23mh8eh9cef6_p[];
extern const gm_tmpl_piece gm_tpl24akea6083ka_p[];
extern const gm_tmpl gm_tpl2btkd0vtln0o;
extern const uint32_t gm_tpl2btkd0vtln0o_i[];
extern const gm_tmpl_piece gm_tpl2btkd0vtln0o_p[];
extern const gm_spec *const gm_tpl2btkd0vtln0o_s[];
extern const uint32_t gm_tpl2elhnsa5eket_i[];
extern const gm_tmpl gm_tpl2fcbm03ka11j;
extern const uint32_t gm_tpl2fcbm03ka11j_i[];
extern const gm_tmpl_piece gm_tpl2fcbm03ka11j_p[];
extern const gm_spec *const gm_tpl2fcbm03ka11j_s[];
extern const gm_spec *const gm_tpl2gebin91ghlu_s[];
extern const gm_tmpl gm_tpl2uf0gbqi8flv;
extern const uint32_t gm_tpl2uf0gbqi8flv_i[];
extern const gm_tmpl_piece gm_tpl2uf0gbqi8flv_p[];
extern const gm_spec *const gm_tpl2uf0gbqi8flv_s[];
extern const gm_tmpl_piece gm_tpl335dut97l9dl_p[];
extern const gm_spec *const gm_tpl34lim186g0fm_s[];
extern const uint32_t gm_tpl37q9cimrglbm_i[];
extern const gm_tmpl_piece gm_tpl37tn8qet01om_p[];
extern const gm_spec *const gm_tpl386j11hdkrib_s[];
extern const gm_spec *const gm_tpl398tmjigf269_s[];
extern const gm_tmpl gm_tpl3b00264af9oi;
extern const uint32_t gm_tpl3b00264af9oi_i[];
extern const gm_tmpl_piece gm_tpl3b00264af9oi_p[];
extern const gm_spec *const gm_tpl3b00264af9oi_s[];
extern const gm_tmpl_piece gm_tpl3ec7hs9olnns_p[];
extern const gm_tmpl_piece gm_tpl3fu53qt58qjh_p[];
extern const gm_spec *const gm_tpl3fu53qt58qjh_s[];
extern const gm_tmpl gm_tpl3g6m615e5f14;
extern const uint32_t gm_tpl3g6m615e5f14_i[];
extern const gm_tmpl_piece gm_tpl3g6m615e5f14_p[];
extern const gm_spec *const gm_tpl3g6m615e5f14_s[];
extern const gm_spec *const gm_tpl3m6tjsa4flq8_s[];
extern const uint32_t gm_tpl3q3m44l3pqqn_i[];
extern const gm_tmpl gm_tpl3ssq6hkk3qrj;
extern const uint32_t gm_tpl3ssq6hkk3qrj_i[];
extern const gm_tmpl_piece gm_tpl3ssq6hkk3qrj_p[];
extern const gm_spec *const gm_tpl3ssq6hkk3qrj_s[];
extern const uint32_t gm_tpl3svm07kenben_i[];
extern const gm_spec *const gm_tpl3svm07kenben_s[];
extern const gm_tmpl gm_tpl3vt9nasckl6p;
extern const uint32_t gm_tpl3vt9nasckl6p_i[];
extern const gm_tmpl_piece gm_tpl3vt9nasckl6p_p[];
extern const gm_spec *const gm_tpl3vt9nasckl6p_s[];
extern const uint32_t gm_tpl444untmuvpno_i[];
extern const gm_tmpl_piece gm_tpl45g4k55r77bt_p[];
extern const gm_spec *const gm_tpl45g4k55r77bt_s[];
extern const gm_tmpl_piece gm_tpl460itqvve0p4_p[];
extern const uint32_t gm_tpl46q9qc00shi4_i[];
extern const uint32_t gm_tpl48l20a2sm5r0_i[];
extern const gm_spec *const gm_tpl4agldel7o6b2_s[];
extern const gm_tmpl_piece gm_tpl4agmckd5aebn_p[];
extern const gm_tmpl gm_tpl4auv8p2j34k5;
extern const uint32_t gm_tpl4auv8p2j34k5_i[];
extern const gm_tmpl_piece gm_tpl4auv8p2j34k5_p[];
extern const gm_spec *const gm_tpl4auv8p2j34k5_s[];
extern const gm_tmpl gm_tpl4dkmnviaa508;
extern const uint32_t gm_tpl4dkmnviaa508_i[];
extern const gm_tmpl_piece gm_tpl4dkmnviaa508_p[];
extern const gm_spec *const gm_tpl4dkmnviaa508_s[];
extern const gm_tmpl gm_tpl4eg9pptom3ij;
extern const uint32_t gm_tpl4eg9pptom3ij_i[];
extern const gm_tmpl_piece gm_tpl4eg9pptom3ij_p[];
extern const gm_spec *const gm_tpl4eg9pptom3ij_s[];
extern const gm_tmpl_piece gm_tpl4esqdh06rpvt_p[];
extern const gm_tmpl gm_tpl4g6bpqlb10dt;
extern const uint32_t gm_tpl4g6bpqlb10dt_i[];
extern const gm_tmpl_piece gm_tpl4g6bpqlb10dt_p[];
extern const gm_spec *const gm_tpl4g6bpqlb10dt_s[];
extern const gm_spec *const gm_tpl4i05ieg4a32v_s[];
extern const gm_tmpl_piece gm_tpl4ibp8q7a1cpp_p[];
extern const uint32_t gm_tpl4iu2nfn1okgb_i[];
extern const gm_tmpl_piece gm_tpl4js09etrrdbl_p[];
extern const uint32_t gm_tpl4kmab8oiki17_i[];
extern const uint32_t gm_tpl4mhnbmvg0r80_i[];
extern const uint32_t gm_tpl4n3cnfr6vo96_i[];
extern const gm_tmpl gm_tpl4nfbp2ikscbk;
extern const uint32_t gm_tpl4nfbp2ikscbk_i[];
extern const gm_tmpl_piece gm_tpl4nfbp2ikscbk_p[];
extern const gm_spec *const gm_tpl4nfbp2ikscbk_s[];
extern const gm_tmpl gm_tpl4o9g8c43tino;
extern const uint32_t gm_tpl4o9g8c43tino_i[];
extern const gm_tmpl_piece gm_tpl4o9g8c43tino_p[];
extern const gm_spec *const gm_tpl4o9g8c43tino_s[];
extern const gm_tmpl gm_tpl4s7g8d4v4djl;
extern const uint32_t gm_tpl4s7g8d4v4djl_i[];
extern const gm_tmpl_piece gm_tpl4s7g8d4v4djl_p[];
extern const gm_spec *const gm_tpl4s7g8d4v4djl_s[];
extern const gm_tmpl gm_tpl4slc3so8u8pa;
extern const uint32_t gm_tpl4slc3so8u8pa_i[];
extern const gm_tmpl_piece gm_tpl4slc3so8u8pa_p[];
extern const gm_spec *const gm_tpl4slc3so8u8pa_s[];
extern const gm_tmpl_piece gm_tpl5536lp5da6eq_p[];
extern const uint32_t gm_tpl56vg2jjplgvg_i[];
extern const gm_spec *const gm_tpl57885m6mq8et_s[];
extern const gm_spec *const gm_tpl598lk1ciiqvp_s[];
extern const gm_tmpl gm_tpl5a2cf520ffq7;
extern const uint32_t gm_tpl5a2cf520ffq7_i[];
extern const gm_tmpl_piece gm_tpl5a2cf520ffq7_p[];
extern const gm_spec *const gm_tpl5a2cf520ffq7_s[];
extern const gm_tmpl_piece gm_tpl5a7qf3e2brk4_p[];
extern const gm_spec *const gm_tpl5b7905cihaqk_s[];
extern const uint32_t gm_tpl5fsj55qp5br4_i[];
extern const gm_tmpl gm_tpl5g0hj2vn6uah;
extern const uint32_t gm_tpl5g0hj2vn6uah_i[];
extern const gm_tmpl_piece gm_tpl5g0hj2vn6uah_p[];
extern const gm_spec *const gm_tpl5g0hj2vn6uah_s[];
extern const gm_tmpl_piece gm_tpl5gi69k0u6g2j_p[];
extern const gm_tmpl_piece gm_tpl5gsbuafad9iq_p[];
extern const gm_tmpl gm_tpl5igv3ckbutrp;
extern const uint32_t gm_tpl5igv3ckbutrp_i[];
extern const gm_tmpl_piece gm_tpl5igv3ckbutrp_p[];
extern const gm_spec *const gm_tpl5igv3ckbutrp_s[];
extern const gm_tmpl_piece gm_tpl5ikuibflsuu2_p[];
extern const gm_spec *const gm_tpl5jffirbo3a3v_s[];
extern const gm_spec *const gm_tpl5jhqvjrqbu80_s[];
extern const gm_tmpl_piece gm_tpl5o8dcpa0ctot_p[];
extern const gm_tmpl gm_tpl5qgrl10qvakk;
extern const uint32_t gm_tpl5qgrl10qvakk_i[];
extern const gm_tmpl_piece gm_tpl5qgrl10qvakk_p[];
extern const gm_spec *const gm_tpl5qgrl10qvakk_s[];
extern const gm_tmpl_piece gm_tpl5qkek6smv4rg_p[];
extern const gm_spec *const gm_tpl5s6q12qjusi2_s[];
extern const gm_tmpl gm_tpl606t7k5n88ss;
extern const uint32_t gm_tpl606t7k5n88ss_i[];
extern const gm_tmpl_piece gm_tpl606t7k5n88ss_p[];
extern const gm_spec *const gm_tpl606t7k5n88ss_s[];
extern const uint32_t gm_tpl642cf7k81lop_i[];
extern const gm_spec *const gm_tpl6aun18n95934_s[];
extern const uint32_t gm_tpl6bjoajp2fh2n_i[];
extern const uint32_t gm_tpl6gmot6d7lh6n_i[];
extern const gm_spec *const gm_tpl6ilgcn878l74_s[];
extern const uint32_t gm_tpl6md5hu7rmp82_i[];
extern const gm_spec *const gm_tpl6pohii1e8pbg_s[];
extern const gm_tmpl gm_tpl6ptbf3l6su1b;
extern const uint32_t gm_tpl6ptbf3l6su1b_i[];
extern const gm_tmpl_piece gm_tpl6ptbf3l6su1b_p[];
extern const gm_spec *const gm_tpl6ptbf3l6su1b_s[];
extern const uint32_t gm_tpl6salfcvi63n2_i[];
extern const gm_tmpl_piece gm_tpl6u21hsinpli4_p[];
extern const gm_tmpl_piece gm_tpl6uesap599qjt_p[];
extern const gm_tmpl gm_tpl75h0vbo3vani;
extern const uint32_t gm_tpl75h0vbo3vani_i[];
extern const gm_tmpl_piece gm_tpl75h0vbo3vani_p[];
extern const gm_spec *const gm_tpl75h0vbo3vani_s[];
extern const gm_spec *const gm_tpl7avuc618ph2c_s[];
extern const uint32_t gm_tpl7b2kb2ainpff_i[];
extern const gm_spec *const gm_tpl7b2kb2ainpff_s[];
extern const gm_tmpl gm_tpl7dh44jmr11le;
extern const uint32_t gm_tpl7dh44jmr11le_i[];
extern const gm_tmpl_piece gm_tpl7dh44jmr11le_p[];
extern const gm_spec *const gm_tpl7dh44jmr11le_s[];
extern const uint32_t gm_tpl7jau285qbbrq_i[];
extern const gm_spec *const gm_tpl7jau285qbbrq_s[];
extern const gm_spec *const gm_tpl7kgo5i3aumd2_s[];
extern const gm_spec *const gm_tpl7medmjmlvos1_s[];
extern const gm_spec *const gm_tpl7net9ifts13e_s[];
extern const gm_tmpl gm_tpl7qhjt2sh6hk9;
extern const uint32_t gm_tpl7qhjt2sh6hk9_i[];
extern const gm_tmpl_piece gm_tpl7qhjt2sh6hk9_p[];
extern const gm_spec *const gm_tpl7qhjt2sh6hk9_s[];
extern const gm_spec *const gm_tpl7r2hapk3cdfk_s[];
extern const gm_tmpl gm_tpl7u908v0idbhi;
extern const uint32_t gm_tpl7u908v0idbhi_i[];
extern const gm_tmpl_piece gm_tpl7u908v0idbhi_p[];
extern const gm_spec *const gm_tpl7u908v0idbhi_s[];
extern const gm_tmpl_piece gm_tpl80jqm34ojjrn_p[];
extern const gm_spec *const gm_tpl82nt5tav1er7_s[];
extern const gm_spec *const gm_tpl836j8jfosfs0_s[];
extern const gm_tmpl gm_tpl83abvjjf3qd1;
extern const uint32_t gm_tpl83abvjjf3qd1_i[];
extern const gm_tmpl_piece gm_tpl83abvjjf3qd1_p[];
extern const gm_spec *const gm_tpl83abvjjf3qd1_s[];
extern const uint32_t gm_tpl84s3o9ou695u_i[];
extern const gm_tmpl gm_tpl86cip41cbf58;
extern const uint32_t gm_tpl86cip41cbf58_i[];
extern const gm_tmpl_piece gm_tpl86cip41cbf58_p[];
extern const gm_spec *const gm_tpl86cip41cbf58_s[];
extern const gm_tmpl_piece gm_tpl87um69vt0amn_p[];
extern const uint32_t gm_tpl8g9lchslmbjf_i[];
extern const gm_tmpl_piece gm_tpl8g9lchslmbjf_p[];
extern const gm_spec *const gm_tpl8ibqu193m6kd_s[];
extern const uint32_t gm_tpl8nqn0hncnfd4_i[];
extern const uint32_t gm_tpl8nvimfep33sn_i[];
extern const gm_tmpl gm_tpl8ocve2bpsu72;
extern const uint32_t gm_tpl8ocve2bpsu72_i[];
extern const gm_tmpl_piece gm_tpl8ocve2bpsu72_p[];
extern const gm_spec *const gm_tpl8ocve2bpsu72_s[];
extern const gm_tmpl_piece gm_tpl8ptl55ago227_p[];
extern const uint32_t gm_tpl8pvdc7qbgge6_i[];
extern const uint32_t gm_tpl8q4oglbimjm0_i[];
extern const gm_spec *const gm_tpl8qio6t1f01je_s[];
extern const gm_tmpl gm_tpl8un0qv11eeom;
extern const uint32_t gm_tpl8un0qv11eeom_i[];
extern const gm_tmpl_piece gm_tpl8un0qv11eeom_p[];
extern const gm_spec *const gm_tpl8un0qv11eeom_s[];
extern const gm_tmpl gm_tpl9aq9a9o4f6b1;
extern const uint32_t gm_tpl9aq9a9o4f6b1_i[];
extern const gm_tmpl_piece gm_tpl9aq9a9o4f6b1_p[];
extern const gm_spec *const gm_tpl9aq9a9o4f6b1_s[];
extern const gm_tmpl_piece gm_tpl9cnfdsdh5t3p_p[];
extern const gm_spec *const gm_tpl9cnfdsdh5t3p_s[];
extern const uint32_t gm_tpl9dqq7pjdmqnl_i[];
extern const gm_tmpl gm_tpl9h9af6kus46t;
extern const uint32_t gm_tpl9h9af6kus46t_i[];
extern const gm_tmpl_piece gm_tpl9h9af6kus46t_p[];
extern const gm_spec *const gm_tpl9h9af6kus46t_s[];
extern const uint32_t gm_tpl9iaqf5bbsv8o_i[];
extern const gm_tmpl_piece gm_tpl9j6430b38k4f_p[];
extern const gm_tmpl gm_tpl9l4fqsojrjsa;
extern const uint32_t gm_tpl9l4fqsojrjsa_i[];
extern const gm_tmpl_piece gm_tpl9l4fqsojrjsa_p[];
extern const gm_spec *const gm_tpl9l4fqsojrjsa_s[];
extern const gm_tmpl gm_tpl9l9rgf8juo7o;
extern const uint32_t gm_tpl9l9rgf8juo7o_i[];
extern const gm_tmpl_piece gm_tpl9l9rgf8juo7o_p[];
extern const gm_spec *const gm_tpl9l9rgf8juo7o_s[];
extern const gm_tmpl gm_tpl9pelssvuodft;
extern const uint32_t gm_tpl9pelssvuodft_i[];
extern const gm_tmpl_piece gm_tpl9pelssvuodft_p[];
extern const gm_spec *const gm_tpl9pelssvuodft_s[];
extern const gm_tmpl_piece gm_tpl9rm8d4b25q2c_p[];
extern const gm_tmpl_piece gm_tpla1fscog446dv_p[];
extern const gm_spec *const gm_tpla2agpt5tr41d_s[];
extern const gm_spec *const gm_tpla5rqmr49dnnk_s[];
extern const gm_spec *const gm_tpla6iguqiv4jat_s[];
extern const gm_tmpl_piece gm_tpla6rojfclgc54_p[];
extern const gm_spec *const gm_tpla9stdteeiicv_s[];
extern const gm_spec *const gm_tplad88kt6677ij_s[];
extern const uint32_t gm_tplae6k9mv0s1dm_i[];
extern const gm_tmpl_piece gm_tplae6k9mv0s1dm_p[];
extern const gm_tmpl gm_tplai4t67ppan77;
extern const uint32_t gm_tplai4t67ppan77_i[];
extern const gm_tmpl_piece gm_tplai4t67ppan77_p[];
extern const gm_spec *const gm_tplai4t67ppan77_s[];
extern const gm_spec *const gm_tplastf5j9ge45b_s[];
extern const gm_tmpl_piece gm_tplb05kqqtmbu7v_p[];
extern const gm_spec *const gm_tplb0pnfmak0d3p_s[];
extern const gm_tmpl_piece gm_tplb1gestv9ofck_p[];
extern const uint32_t gm_tplb2gsdj8iioqj_i[];
extern const gm_spec *const gm_tplbathm90qd36n_s[];
extern const gm_spec *const gm_tplbbsc15j8h2ga_s[];
extern const gm_tmpl_piece gm_tplbcublle8ivup_p[];
extern const gm_tmpl gm_tplbds9vab28sq8;
extern const uint32_t gm_tplbds9vab28sq8_i[];
extern const gm_tmpl_piece gm_tplbds9vab28sq8_p[];
extern const gm_spec *const gm_tplbds9vab28sq8_s[];
extern const gm_tmpl gm_tplbfelm46ug3ld;
extern const uint32_t gm_tplbfelm46ug3ld_i[];
extern const gm_tmpl_piece gm_tplbfelm46ug3ld_p[];
extern const gm_spec *const gm_tplbfelm46ug3ld_s[];
extern const gm_tmpl_piece gm_tplbg97dugo9otc_p[];
extern const gm_tmpl gm_tplbgu1ah9e6d87;
extern const uint32_t gm_tplbgu1ah9e6d87_i[];
extern const gm_tmpl_piece gm_tplbgu1ah9e6d87_p[];
extern const gm_spec *const gm_tplbgu1ah9e6d87_s[];
extern const gm_tmpl gm_tplbh7305mc9stu;
extern const uint32_t gm_tplbh7305mc9stu_i[];
extern const gm_tmpl_piece gm_tplbh7305mc9stu_p[];
extern const gm_spec *const gm_tplbh7305mc9stu_s[];
extern const uint32_t gm_tplbj3gvifc61li_i[];
extern const gm_spec *const gm_tplbj3gvifc61li_s[];
extern const gm_spec *const gm_tplbj4npuroda3f_s[];
extern const gm_tmpl gm_tplbjh9dr2llnkb;
extern const uint32_t gm_tplbjh9dr2llnkb_i[];
extern const gm_tmpl_piece gm_tplbjh9dr2llnkb_p[];
extern const gm_spec *const gm_tplbjh9dr2llnkb_s[];
extern const gm_tmpl_piece gm_tplbk1k026jl879_p[];
extern const gm_tmpl gm_tplbm5ip0ejsndh;
extern const uint32_t gm_tplbm5ip0ejsndh_i[];
extern const gm_tmpl_piece gm_tplbm5ip0ejsndh_p[];
extern const gm_spec *const gm_tplbm5ip0ejsndh_s[];
extern const uint32_t gm_tplbnm8984s77af_i[];
extern const gm_spec *const gm_tplbo11j4rgqkb3_s[];
extern const gm_tmpl_piece gm_tplbp75knfmjbql_p[];
extern const gm_spec *const gm_tplbp75knfmjbql_s[];
extern const gm_spec *const gm_tplbr5d1kr4l84u_s[];
extern const gm_tmpl_piece gm_tplbtqgdimqhkr1_p[];
extern const uint32_t gm_tplbuqsocd18odl_i[];
extern const uint32_t gm_tplbvvstq0buplr_i[];
extern const gm_spec *const gm_tplbvvstq0buplr_s[];
extern const gm_spec *const gm_tplc0jhs849b438_s[];
extern const gm_tmpl gm_tplc47d0vivqs48;
extern const uint32_t gm_tplc47d0vivqs48_i[];
extern const gm_tmpl_piece gm_tplc47d0vivqs48_p[];
extern const gm_spec *const gm_tplc47d0vivqs48_s[];
extern const gm_spec *const gm_tplc5prn5jeukj6_s[];
extern const gm_tmpl gm_tplc602b53sq3fq;
extern const uint32_t gm_tplc602b53sq3fq_i[];
extern const gm_tmpl_piece gm_tplc602b53sq3fq_p[];
extern const gm_spec *const gm_tplc602b53sq3fq_s[];
extern const gm_tmpl_piece gm_tplc70rik6173ge_p[];
extern const gm_tmpl gm_tplc809u7fr7kg6;
extern const uint32_t gm_tplc809u7fr7kg6_i[];
extern const gm_tmpl_piece gm_tplc809u7fr7kg6_p[];
extern const gm_spec *const gm_tplc809u7fr7kg6_s[];
extern const gm_tmpl gm_tplc9tn3pkjdpf4;
extern const uint32_t gm_tplc9tn3pkjdpf4_i[];
extern const gm_tmpl_piece gm_tplc9tn3pkjdpf4_p[];
extern const gm_spec *const gm_tplc9tn3pkjdpf4_s[];
extern const uint32_t gm_tplcbc0rm8gc6d9_i[];
extern const uint32_t gm_tplccs2j0kgin1q_i[];
extern const gm_tmpl gm_tplcd6nl7u265qf;
extern const uint32_t gm_tplcd6nl7u265qf_i[];
extern const gm_tmpl_piece gm_tplcd6nl7u265qf_p[];
extern const gm_spec *const gm_tplcd6nl7u265qf_s[];
extern const gm_tmpl_piece gm_tplcds7lgoqlsvc_p[];
extern const gm_spec *const gm_tplcds7lgoqlsvc_s[];
extern const uint32_t gm_tplcef5l6cvp5lt_i[];
extern const gm_tmpl_piece gm_tplceqrbdtcd9p5_p[];
extern const gm_spec *const gm_tplcfgu8t9fq299_s[];
extern const gm_tmpl_piece gm_tplchsi5ghu9772_p[];
extern const gm_spec *const gm_tplchsi5ghu9772_s[];
extern const gm_tmpl_piece gm_tplclks93pirumq_p[];
extern const gm_tmpl_piece gm_tplcne9d7171tqp_p[];
extern const uint32_t gm_tplcnvlhj00qs0h_i[];
extern const gm_spec *const gm_tplcpa735d0vjnu_s[];
extern const gm_spec *const gm_tplcpp8u5i709mj_s[];
extern const gm_spec *const gm_tplcpt7hf5iscqd_s[];
extern const uint32_t gm_tplcs33nfcb37s3_i[];
extern const gm_tmpl_piece gm_tplcsb5vnabjejk_p[];
extern const gm_spec *const gm_tplcsb5vnabjejk_s[];
extern const gm_tmpl gm_tplctjp7jb08m5t;
extern const uint32_t gm_tplctjp7jb08m5t_i[];
extern const gm_tmpl_piece gm_tplctjp7jb08m5t_p[];
extern const gm_spec *const gm_tplctjp7jb08m5t_s[];
extern const gm_spec *const gm_tplcu2s09ea4ipp_s[];
extern const uint32_t gm_tpld611fjclu2tb_i[];
extern const gm_tmpl_piece gm_tpld6a9rk5r1ghn_p[];
extern const gm_tmpl_piece gm_tpld76me7t4lkag_p[];
extern const gm_tmpl gm_tplda38mm1025ge;
extern const uint32_t gm_tplda38mm1025ge_i[];
extern const gm_tmpl_piece gm_tplda38mm1025ge_p[];
extern const gm_spec *const gm_tplda38mm1025ge_s[];
extern const uint32_t gm_tpldbdicaqsk0c8_i[];
extern const gm_tmpl_piece gm_tpldbdicaqsk0c8_p[];
extern const gm_tmpl gm_tpldhlg8liga08k;
extern const uint32_t gm_tpldhlg8liga08k_i[];
extern const gm_tmpl_piece gm_tpldhlg8liga08k_p[];
extern const gm_spec *const gm_tpldhlg8liga08k_s[];
extern const gm_tmpl_piece gm_tpldiue2fuur0b4_p[];
extern const gm_tmpl gm_tpldjbe17jhbkpg;
extern const uint32_t gm_tpldjbe17jhbkpg_i[];
extern const gm_tmpl_piece gm_tpldjbe17jhbkpg_p[];
extern const gm_spec *const gm_tpldjbe17jhbkpg_s[];
extern const gm_spec *const gm_tpldn0f5pu1hnuj_s[];
extern const uint32_t gm_tpldq0sm30o8mph_i[];
extern const gm_tmpl_piece gm_tpldq0sm30o8mph_p[];
extern const gm_tmpl gm_tpldqrk6ll2jb23;
extern const uint32_t gm_tpldqrk6ll2jb23_i[];
extern const gm_tmpl_piece gm_tpldqrk6ll2jb23_p[];
extern const gm_spec *const gm_tpldqrk6ll2jb23_s[];
extern const gm_spec *const gm_tpldrcjvgmk3ig3_s[];
extern const gm_tmpl_piece gm_tpldrlq7uo0cbrm_p[];
extern const gm_tmpl_piece gm_tplds37t0q7le95_p[];
extern const gm_tmpl gm_tpldsg332pn89g6;
extern const uint32_t gm_tpldsg332pn89g6_i[];
extern const gm_tmpl_piece gm_tpldsg332pn89g6_p[];
extern const gm_spec *const gm_tpldsg332pn89g6_s[];
extern const gm_tmpl_piece gm_tple34dj6br49e3_p[];
extern const gm_tmpl gm_tple4r0jrrru5m7;
extern const uint32_t gm_tple4r0jrrru5m7_i[];
extern const gm_tmpl_piece gm_tple4r0jrrru5m7_p[];
extern const gm_spec *const gm_tple4r0jrrru5m7_s[];
extern const gm_spec *const gm_tple63p32c9sech_s[];
extern const gm_spec *const gm_tple6jpca094i2j_s[];
extern const gm_tmpl gm_tple7msnncsq0hr;
extern const uint32_t gm_tple7msnncsq0hr_i[];
extern const gm_tmpl_piece gm_tple7msnncsq0hr_p[];
extern const gm_spec *const gm_tple7msnncsq0hr_s[];
extern const uint32_t gm_tplebqthjijvqt0_i[];
extern const gm_tmpl_piece gm_tpleg5u95laqcd0_p[];
extern const gm_spec *const gm_tplegelorakvcn7_s[];
extern const gm_tmpl_piece gm_tpleiobdo4rm4hs_p[];
extern const gm_tmpl_piece gm_tplej21mtlj140h_p[];
extern const gm_spec *const gm_tplemu1bmibr9ve_s[];
extern const uint32_t gm_tplep2l66hmuvrc_i[];
extern const gm_spec *const gm_tplep2l66hmuvrc_s[];
extern const gm_tmpl gm_tplett0du8rhujl;
extern const uint32_t gm_tplett0du8rhujl_i[];
extern const gm_tmpl_piece gm_tplett0du8rhujl_p[];
extern const gm_spec *const gm_tplett0du8rhujl_s[];
extern const gm_spec *const gm_tplf11rsbkg9afs_s[];
extern const uint32_t gm_tplf1r4lr6ofdql_i[];
extern const gm_tmpl gm_tplf27d39e1vcer;
extern const uint32_t gm_tplf27d39e1vcer_i[];
extern const gm_tmpl_piece gm_tplf27d39e1vcer_p[];
extern const gm_spec *const gm_tplf27d39e1vcer_s[];
extern const gm_tmpl_piece gm_tplf28d52hmmd2n_p[];
extern const gm_spec *const gm_tplf3c2iulsht2e_s[];
extern const gm_tmpl_piece gm_tplf3en286s8fa5_p[];
extern const uint32_t gm_tplf48rihumtlpr_i[];
extern const uint32_t gm_tplf96v1giopohr_i[];
extern const uint32_t gm_tplf9crpl3nv17l_i[];
extern const uint32_t gm_tplfc5euhhi8t98_i[];
extern const uint32_t gm_tplfe6giveqr9e1_i[];
extern const uint32_t gm_tplfjobpnodgc6e_i[];
extern const uint32_t gm_tplfkugp8hqqhvu_i[];
extern const uint32_t gm_tplfmqnc0q3nc41_i[];
extern const gm_tmpl gm_tplfnm34ailh6k9;
extern const uint32_t gm_tplfnm34ailh6k9_i[];
extern const gm_tmpl_piece gm_tplfnm34ailh6k9_p[];
extern const gm_spec *const gm_tplfnm34ailh6k9_s[];
extern const gm_tmpl gm_tplfqju53pb0vaj;
extern const uint32_t gm_tplfqju53pb0vaj_i[];
extern const gm_tmpl_piece gm_tplfqju53pb0vaj_p[];
extern const gm_spec *const gm_tplfqju53pb0vaj_s[];
extern const gm_spec *const gm_tplfqr816g9de0k_s[];
extern const uint32_t gm_tplfr6nl2m52h19_i[];
extern const gm_tmpl_piece gm_tplfsk62pc25cdb_p[];
extern const gm_tmpl gm_tplft4ksaprlqfg;
extern const uint32_t gm_tplft4ksaprlqfg_i[];
extern const gm_tmpl_piece gm_tplft4ksaprlqfg_p[];
extern const gm_spec *const gm_tplft4ksaprlqfg_s[];
extern const gm_spec *const gm_tplftchh41b473r_s[];
extern const gm_spec *const gm_tplfuemip10iqt4_s[];
extern const gm_tmpl gm_tplful0p0r5pifs;
extern const uint32_t gm_tplful0p0r5pifs_i[];
extern const gm_tmpl_piece gm_tplful0p0r5pifs_p[];
extern const gm_spec *const gm_tplful0p0r5pifs_s[];
extern const uint32_t gm_tplfvv1qe6os0le_i[];
extern const gm_tmpl_piece gm_tplg33trjjbevq2_p[];
extern const uint32_t gm_tplg45fl0f0qtll_i[];
extern const uint32_t gm_tplg4k0uitmfhf0_i[];
extern const gm_tmpl gm_tplg500ggupdf4i;
extern const uint32_t gm_tplg500ggupdf4i_i[];
extern const gm_tmpl_piece gm_tplg500ggupdf4i_p[];
extern const gm_spec *const gm_tplg500ggupdf4i_s[];
extern const uint32_t gm_tplg9fiebfrg07k_i[];
extern const gm_tmpl_piece gm_tplgan4klju39em_p[];
extern const gm_spec *const gm_tplgjeridtvkml4_s[];
extern const gm_tmpl gm_tplgjqa4ejl8op1;
extern const uint32_t gm_tplgjqa4ejl8op1_i[];
extern const gm_tmpl_piece gm_tplgjqa4ejl8op1_p[];
extern const gm_spec *const gm_tplgjqa4ejl8op1_s[];
extern const gm_tmpl_piece gm_tplgl79fs8kklen_p[];
extern const gm_tmpl gm_tplgmvsoof1iasa;
extern const uint32_t gm_tplgmvsoof1iasa_i[];
extern const gm_tmpl_piece gm_tplgmvsoof1iasa_p[];
extern const gm_spec *const gm_tplgmvsoof1iasa_s[];
extern const gm_spec *const gm_tplgp15dehsbtkk_s[];
extern const gm_spec *const gm_tplgqohfqetaph7_s[];
extern const gm_tmpl gm_tplgr5ke8m2gifs;
extern const uint32_t gm_tplgr5ke8m2gifs_i[];
extern const gm_tmpl_piece gm_tplgr5ke8m2gifs_p[];
extern const gm_spec *const gm_tplgr5ke8m2gifs_s[];
extern const gm_spec *const gm_tplgvu725182gad_s[];
extern const gm_tmpl_piece gm_tplh05i67kfcnal_p[];
extern const gm_spec *const gm_tplh05i67kfcnal_s[];
extern const gm_spec *const gm_tplh0kdp5708tgq_s[];
extern const gm_tmpl_piece gm_tplh1blptpemhkl_p[];
extern const gm_tmpl_piece gm_tplh2sse9mocm92_p[];
extern const gm_tmpl gm_tplh44tsrebev3j;
extern const uint32_t gm_tplh44tsrebev3j_i[];
extern const gm_tmpl_piece gm_tplh44tsrebev3j_p[];
extern const gm_spec *const gm_tplh44tsrebev3j_s[];
extern const gm_tmpl_piece gm_tplh6c513o0038j_p[];
extern const gm_spec *const gm_tplh78gsuiavvas_s[];
extern const gm_tmpl_piece gm_tplhciekfbsqng7_p[];
extern const uint32_t gm_tplhen8m8tu01kk_i[];
extern const gm_tmpl gm_tplhgdgs8lv4h7d;
extern const uint32_t gm_tplhgdgs8lv4h7d_i[];
extern const gm_tmpl_piece gm_tplhgdgs8lv4h7d_p[];
extern const gm_spec *const gm_tplhgdgs8lv4h7d_s[];
extern const gm_tmpl gm_tplhhuh415jqli4;
extern const uint32_t gm_tplhhuh415jqli4_i[];
extern const gm_tmpl_piece gm_tplhhuh415jqli4_p[];
extern const gm_spec *const gm_tplhhuh415jqli4_s[];
extern const gm_tmpl gm_tplhksbien67lqe;
extern const uint32_t gm_tplhksbien67lqe_i[];
extern const gm_tmpl_piece gm_tplhksbien67lqe_p[];
extern const gm_spec *const gm_tplhksbien67lqe_s[];
extern const gm_tmpl_piece gm_tplhon5g1o0vuqi_p[];
extern const gm_tmpl gm_tplhphg08jcb4qr;
extern const uint32_t gm_tplhphg08jcb4qr_i[];
extern const gm_tmpl_piece gm_tplhphg08jcb4qr_p[];
extern const gm_spec *const gm_tplhphg08jcb4qr_s[];
extern const gm_tmpl gm_tplhpkbpbdl6lee;
extern const uint32_t gm_tplhpkbpbdl6lee_i[];
extern const gm_tmpl_piece gm_tplhpkbpbdl6lee_p[];
extern const gm_spec *const gm_tplhpkbpbdl6lee_s[];
extern const gm_tmpl_piece gm_tplhqn73lii80gt_p[];
extern const gm_tmpl gm_tplhsmbcv8t80v3;
extern const uint32_t gm_tplhsmbcv8t80v3_i[];
extern const gm_tmpl_piece gm_tplhsmbcv8t80v3_p[];
extern const gm_spec *const gm_tplhsmbcv8t80v3_s[];
extern const gm_tmpl_piece gm_tplhtkhdjclkudk_p[];
extern const gm_spec *const gm_tplhtkhdjclkudk_s[];
extern const uint32_t gm_tplhu5cefj26aau_i[];
extern const gm_spec *const gm_tplhu7i2tvvfh15_s[];
extern const gm_spec *const gm_tpli08vvf1bckj4_s[];
extern const uint32_t gm_tpli0v9k7mac3tj_i[];
extern const gm_tmpl gm_tpli9mr2dqh2vqo;
extern const uint32_t gm_tpli9mr2dqh2vqo_i[];
extern const gm_tmpl_piece gm_tpli9mr2dqh2vqo_p[];
extern const gm_spec *const gm_tpli9mr2dqh2vqo_s[];
extern const gm_tmpl_piece gm_tplidajav2hoc6k_p[];
extern const gm_tmpl gm_tplidb7upjrao3q;
extern const uint32_t gm_tplidb7upjrao3q_i[];
extern const gm_tmpl_piece gm_tplidb7upjrao3q_p[];
extern const gm_spec *const gm_tplidb7upjrao3q_s[];
extern const gm_tmpl gm_tplie81jau63n6g;
extern const uint32_t gm_tplie81jau63n6g_i[];
extern const gm_tmpl_piece gm_tplie81jau63n6g_p[];
extern const gm_spec *const gm_tplie81jau63n6g_s[];
extern const gm_spec *const gm_tpligbj3kvvunpr_s[];
extern const gm_tmpl_piece gm_tpliiq04jggp7ha_p[];
extern const gm_tmpl gm_tplikisll89mgrm;
extern const uint32_t gm_tplikisll89mgrm_i[];
extern const gm_tmpl_piece gm_tplikisll89mgrm_p[];
extern const gm_spec *const gm_tplikisll89mgrm_s[];
extern const gm_tmpl_piece gm_tplims1qainr636_p[];
extern const uint32_t gm_tplio7v2odie8p1_i[];
extern const gm_tmpl gm_tplipqn9urt53l3;
extern const uint32_t gm_tplipqn9urt53l3_i[];
extern const gm_tmpl_piece gm_tplipqn9urt53l3_p[];
extern const gm_spec *const gm_tplipqn9urt53l3_s[];
extern const gm_spec *const gm_tpliqi7pna59a9o_s[];
extern const gm_tmpl gm_tpliqpvgtpo05sn;
extern const uint32_t gm_tpliqpvgtpo05sn_i[];
extern const gm_tmpl_piece gm_tpliqpvgtpo05sn_p[];
extern const gm_spec *const gm_tpliqpvgtpo05sn_s[];
extern const gm_spec *const gm_tplir6i0jod9ogg_s[];
extern const gm_tmpl_piece gm_tpliucrr7pqi5es_p[];
extern const uint32_t gm_tplivckk5jvcluc_i[];
extern const uint32_t gm_tplj2nt5hsf4u73_i[];
extern const gm_spec *const gm_tplj2qf541fmi6f_s[];
extern const gm_tmpl gm_tplj3bqjm2hv786;
extern const uint32_t gm_tplj3bqjm2hv786_i[];
extern const gm_tmpl_piece gm_tplj3bqjm2hv786_p[];
extern const gm_spec *const gm_tplj3bqjm2hv786_s[];
extern const gm_spec *const gm_tplj6bgc315nev3_s[];
extern const gm_tmpl gm_tplj6m5ttjte39q;
extern const uint32_t gm_tplj6m5ttjte39q_i[];
extern const gm_tmpl_piece gm_tplj6m5ttjte39q_p[];
extern const gm_spec *const gm_tplj6m5ttjte39q_s[];
extern const gm_tmpl gm_tpljm6mn1j3nrs6;
extern const uint32_t gm_tpljm6mn1j3nrs6_i[];
extern const gm_tmpl_piece gm_tpljm6mn1j3nrs6_p[];
extern const gm_spec *const gm_tpljm6mn1j3nrs6_s[];
extern const gm_spec *const gm_tpljpjg7sv41er0_s[];
extern const gm_spec *const gm_tpljtaapes6rh2u_s[];
extern const uint32_t gm_tplk1dctbs79mmk_i[];
extern const gm_tmpl gm_tplk1keglepka61;
extern const uint32_t gm_tplk1keglepka61_i[];
extern const gm_tmpl_piece gm_tplk1keglepka61_p[];
extern const gm_spec *const gm_tplk1keglepka61_s[];
extern const gm_spec *const gm_tplk27ieg1b14ol_s[];
extern const gm_tmpl_piece gm_tplk2nk1v0q7fq6_p[];
extern const uint32_t gm_tplk51k04l6756s_i[];
extern const gm_spec *const gm_tplk5o80h990o81_s[];
extern const gm_tmpl_piece gm_tplka0n288r3ccr_p[];
extern const uint32_t gm_tplkaran1m5lpqm_i[];
extern const gm_tmpl_piece gm_tplkh4k0ikfsmp6_p[];
extern const gm_tmpl gm_tplkk98947i5b3i;
extern const uint32_t gm_tplkk98947i5b3i_i[];
extern const gm_tmpl_piece gm_tplkk98947i5b3i_p[];
extern const gm_spec *const gm_tplkk98947i5b3i_s[];
extern const gm_tmpl gm_tplknu1chv781cc;
extern const uint32_t gm_tplknu1chv781cc_i[];
extern const gm_tmpl_piece gm_tplknu1chv781cc_p[];
extern const gm_spec *const gm_tplknu1chv781cc_s[];
extern const gm_tmpl_piece gm_tplkr4062p8a8bi_p[];
extern const gm_tmpl gm_tplkte26oe5429d;
extern const uint32_t gm_tplkte26oe5429d_i[];
extern const gm_tmpl_piece gm_tplkte26oe5429d_p[];
extern const gm_spec *const gm_tplkte26oe5429d_s[];
extern const gm_spec *const gm_tplkv6ui0mqvq2g_s[];
extern const uint32_t gm_tpll1g8iua2gpdb_i[];
extern const uint32_t gm_tpll1ot8bjie65s_i[];
extern const gm_tmpl gm_tpll1qgtsa3fmcg;
extern const uint32_t gm_tpll1qgtsa3fmcg_i[];
extern const gm_tmpl_piece gm_tpll1qgtsa3fmcg_p[];
extern const gm_spec *const gm_tpll1qgtsa3fmcg_s[];
extern const gm_tmpl_piece gm_tpll1t63hmppo21_p[];
extern const gm_tmpl_piece gm_tpll3bcqsckmobi_p[];
extern const gm_tmpl gm_tpll6jntfkrhtt4;
extern const uint32_t gm_tpll6jntfkrhtt4_i[];
extern const gm_tmpl_piece gm_tpll6jntfkrhtt4_p[];
extern const gm_spec *const gm_tpll6jntfkrhtt4_s[];
extern const uint32_t gm_tpll6udkhd3c609_i[];
extern const uint32_t gm_tpll7e7l256ra8m_i[];
extern const gm_tmpl gm_tpllbgi055uoiek;
extern const uint32_t gm_tpllbgi055uoiek_i[];
extern const gm_tmpl_piece gm_tpllbgi055uoiek_p[];
extern const gm_spec *const gm_tpllbgi055uoiek_s[];
extern const uint32_t gm_tpllbu1ke0v3v7a_i[];
extern const gm_tmpl_piece gm_tpllcjujjfoc50t_p[];
extern const uint32_t gm_tpllddo4nlukosd_i[];
extern const gm_tmpl_piece gm_tpllddo4nlukosd_p[];
extern const gm_tmpl gm_tpllfgb42aufjqd;
extern const uint32_t gm_tpllfgb42aufjqd_i[];
extern const gm_tmpl_piece gm_tpllfgb42aufjqd_p[];
extern const gm_spec *const gm_tpllfgb42aufjqd_s[];
extern const uint32_t gm_tpllg65m2i6jvjk_i[];
extern const gm_spec *const gm_tpllg6ik7v6st8g_s[];
extern const gm_spec *const gm_tpllgrg03l2v74l_s[];
extern const gm_tmpl gm_tpllo1j5d36u8hp;
extern const uint32_t gm_tpllo1j5d36u8hp_i[];
extern const gm_tmpl_piece gm_tpllo1j5d36u8hp_p[];
extern const gm_spec *const gm_tpllo1j5d36u8hp_s[];
extern const uint32_t gm_tplloue1uueuiig_i[];
extern const gm_spec *const gm_tpllqbinchipsao_s[];
extern const gm_tmpl gm_tpllsre3itruefn;
extern const uint32_t gm_tpllsre3itruefn_i[];
extern const gm_tmpl_piece gm_tpllsre3itruefn_p[];
extern const gm_spec *const gm_tpllsre3itruefn_s[];
extern const gm_tmpl gm_tplm0bsttjtt8b0;
extern const uint32_t gm_tplm0bsttjtt8b0_i[];
extern const gm_tmpl_piece gm_tplm0bsttjtt8b0_p[];
extern const gm_spec *const gm_tplm0bsttjtt8b0_s[];
extern const gm_spec *const gm_tplm3qlt5n96af0_s[];
extern const gm_tmpl gm_tplm6eva47f6qld;
extern const uint32_t gm_tplm6eva47f6qld_i[];
extern const gm_tmpl_piece gm_tplm6eva47f6qld_p[];
extern const gm_spec *const gm_tplm6eva47f6qld_s[];
extern const gm_tmpl gm_tplm8s7gnb70j1j;
extern const uint32_t gm_tplm8s7gnb70j1j_i[];
extern const gm_tmpl_piece gm_tplm8s7gnb70j1j_p[];
extern const gm_spec *const gm_tplm8s7gnb70j1j_s[];
extern const uint32_t gm_tplm9t4pej720h2_i[];
extern const gm_tmpl gm_tplmcmsjqrp0d64;
extern const uint32_t gm_tplmcmsjqrp0d64_i[];
extern const gm_tmpl_piece gm_tplmcmsjqrp0d64_p[];
extern const gm_spec *const gm_tplmcmsjqrp0d64_s[];
extern const gm_tmpl gm_tplmdrqv39apuot;
extern const uint32_t gm_tplmdrqv39apuot_i[];
extern const gm_tmpl_piece gm_tplmdrqv39apuot_p[];
extern const gm_spec *const gm_tplmdrqv39apuot_s[];
extern const gm_spec *const gm_tplmeuuf37dghpi_s[];
extern const gm_spec *const gm_tplmf8455dp92a3_s[];
extern const gm_tmpl gm_tplmg7sb8gq6o3a;
extern const uint32_t gm_tplmg7sb8gq6o3a_i[];
extern const gm_tmpl_piece gm_tplmg7sb8gq6o3a_p[];
extern const gm_spec *const gm_tplmg7sb8gq6o3a_s[];
extern const gm_spec *const gm_tplmgfdkn914lr7_s[];
extern const gm_tmpl gm_tplmjmservvuqtp;
extern const uint32_t gm_tplmjmservvuqtp_i[];
extern const gm_tmpl_piece gm_tplmjmservvuqtp_p[];
extern const gm_spec *const gm_tplmjmservvuqtp_s[];
extern const gm_tmpl_piece gm_tplmk3amvcsk2gu_p[];
extern const gm_spec *const gm_tplmk3amvcsk2gu_s[];
extern const gm_spec *const gm_tplmm5mgnjalbfr_s[];
extern const gm_tmpl gm_tplmn77qas0g7s4;
extern const uint32_t gm_tplmn77qas0g7s4_i[];
extern const gm_tmpl_piece gm_tplmn77qas0g7s4_p[];
extern const gm_spec *const gm_tplmn77qas0g7s4_s[];
extern const gm_spec *const gm_tplmnat7396cfm2_s[];
extern const uint32_t gm_tplmsd0sfgf2v66_i[];
extern const gm_spec *const gm_tpln3j86kdpqd7a_s[];
extern const gm_tmpl_piece gm_tpln4i290aeoim9_p[];
extern const gm_tmpl gm_tpln4k7ltoriuv9;
extern const uint32_t gm_tpln4k7ltoriuv9_i[];
extern const gm_tmpl_piece gm_tpln4k7ltoriuv9_p[];
extern const gm_spec *const gm_tpln4k7ltoriuv9_s[];
extern const uint32_t gm_tpln4t9g9do4qg7_i[];
extern const gm_tmpl_piece gm_tpln54me92nbia5_p[];
extern const gm_tmpl gm_tpln8gtl1e9t7j8;
extern const uint32_t gm_tpln8gtl1e9t7j8_i[];
extern const gm_tmpl_piece gm_tpln8gtl1e9t7j8_p[];
extern const gm_spec *const gm_tpln8gtl1e9t7j8_s[];
extern const gm_spec *const gm_tplna8gfl3ukgs3_s[];
extern const gm_tmpl gm_tplnb9cl2s2ukch;
extern const uint32_t gm_tplnb9cl2s2ukch_i[];
extern const gm_tmpl_piece gm_tplnb9cl2s2ukch_p[];
extern const gm_spec *const gm_tplnb9cl2s2ukch_s[];
extern const gm_tmpl gm_tplnbbj7t6ap7ht;
extern const uint32_t gm_tplnbbj7t6ap7ht_i[];
extern const gm_tmpl_piece gm_tplnbbj7t6ap7ht_p[];
extern const gm_spec *const gm_tplnbbj7t6ap7ht_s[];
extern const gm_tmpl gm_tplneb8585d50a4;
extern const uint32_t gm_tplneb8585d50a4_i[];
extern const gm_tmpl_piece gm_tplneb8585d50a4_p[];
extern const gm_spec *const gm_tplneb8585d50a4_s[];
extern const uint32_t gm_tplneoolql7n1n7_i[];
extern const gm_tmpl gm_tplnf26gla7mdtp;
extern const uint32_t gm_tplnf26gla7mdtp_i[];
extern const gm_tmpl_piece gm_tplnf26gla7mdtp_p[];
extern const gm_spec *const gm_tplnf26gla7mdtp_s[];
extern const gm_spec *const gm_tplnfcleo92vmvj_s[];
extern const gm_tmpl_piece gm_tplng9oodjda6bg_p[];
extern const gm_tmpl_piece gm_tplni8hldscvkpt_p[];
extern const uint32_t gm_tplnj652dueebni_i[];
extern const gm_tmpl_piece gm_tplnko388ar3ptd_p[];
extern const gm_tmpl gm_tplnnqg0hvtcqac;
extern const uint32_t gm_tplnnqg0hvtcqac_i[];
extern const gm_tmpl_piece gm_tplnnqg0hvtcqac_p[];
extern const gm_spec *const gm_tplnnqg0hvtcqac_s[];
extern const gm_tmpl gm_tplnqad0r40bfej;
extern const uint32_t gm_tplnqad0r40bfej_i[];
extern const gm_tmpl_piece gm_tplnqad0r40bfej_p[];
extern const gm_spec *const gm_tplnqad0r40bfej_s[];
extern const uint32_t gm_tplnr9pmjldkl35_i[];
extern const gm_spec *const gm_tplnrs6u0h2oc92_s[];
extern const gm_tmpl_piece gm_tplnrt3ito76b2v_p[];
extern const gm_tmpl_piece gm_tplns4e3al0r331_p[];
extern const gm_spec *const gm_tplnutbsbls06ko_s[];
extern const uint32_t gm_tplo4cs7gli8ts2_i[];
extern const uint32_t gm_tplo86vjskljqn2_i[];
extern const gm_tmpl_piece gm_tplo9jqsuhc8mto_p[];
extern const gm_spec *const gm_tploa81ch7hbsd0_s[];
extern const gm_tmpl gm_tplob0n62u6gqqu;
extern const uint32_t gm_tplob0n62u6gqqu_i[];
extern const gm_tmpl_piece gm_tplob0n62u6gqqu_p[];
extern const gm_spec *const gm_tplob0n62u6gqqu_s[];
extern const gm_spec *const gm_tploik9nhlf98dm_s[];
extern const gm_tmpl_piece gm_tploj5r79v5kirr_p[];
extern const uint32_t gm_tploj8vgi84m11i_i[];
extern const uint32_t gm_tplokvovhsdbec1_i[];
extern const gm_tmpl gm_tplolsc5tfmth66;
extern const uint32_t gm_tplolsc5tfmth66_i[];
extern const gm_tmpl_piece gm_tplolsc5tfmth66_p[];
extern const gm_spec *const gm_tplolsc5tfmth66_s[];
extern const uint32_t gm_tplos5garngkrde_i[];
extern const gm_tmpl_piece gm_tplot35igvpc5og_p[];
extern const gm_tmpl_piece gm_tplp3l2s17nqpoi_p[];
extern const uint32_t gm_tplp72dgv8cvduk_i[];
extern const gm_tmpl_piece gm_tplp7r8om0fn81o_p[];
extern const uint32_t gm_tplpa2ap60lqeo8_i[];
extern const gm_tmpl_piece gm_tplpaq33rl4cnb8_p[];
extern const uint32_t gm_tplpdqokb3gljs2_i[];
extern const gm_tmpl gm_tplpfavv7btb1m5;
extern const uint32_t gm_tplpfavv7btb1m5_i[];
extern const gm_tmpl_piece gm_tplpfavv7btb1m5_p[];
extern const gm_spec *const gm_tplpfavv7btb1m5_s[];
extern const gm_tmpl_piece gm_tplpfv6kueslks8_p[];
extern const uint32_t gm_tplph8v0nbmofpg_i[];
extern const gm_tmpl gm_tplpisv4chqaruo;
extern const uint32_t gm_tplpisv4chqaruo_i[];
extern const gm_tmpl_piece gm_tplpisv4chqaruo_p[];
extern const gm_spec *const gm_tplpisv4chqaruo_s[];
extern const gm_tmpl gm_tplpjjba8pqbhe2;
extern const uint32_t gm_tplpjjba8pqbhe2_i[];
extern const gm_tmpl_piece gm_tplpjjba8pqbhe2_p[];
extern const gm_spec *const gm_tplpjjba8pqbhe2_s[];
extern const gm_tmpl_piece gm_tplpjsmktfrt57b_p[];
extern const gm_tmpl gm_tplpog54do9oh2a;
extern const uint32_t gm_tplpog54do9oh2a_i[];
extern const gm_tmpl_piece gm_tplpog54do9oh2a_p[];
extern const gm_spec *const gm_tplpog54do9oh2a_s[];
extern const gm_spec *const gm_tplprl3f63vi5u6_s[];
extern const gm_tmpl gm_tplpvmvg9ce66cu;
extern const uint32_t gm_tplpvmvg9ce66cu_i[];
extern const gm_tmpl_piece gm_tplpvmvg9ce66cu_p[];
extern const gm_spec *const gm_tplpvmvg9ce66cu_s[];
extern const gm_tmpl_piece gm_tplq0gioeoiukeh_p[];
extern const gm_spec *const gm_tplq0stkp3a31gd_s[];
extern const gm_spec *const gm_tplq2jm9n7vekeo_s[];
extern const gm_tmpl gm_tplq54tg5m6aueh;
extern const uint32_t gm_tplq54tg5m6aueh_i[];
extern const gm_tmpl_piece gm_tplq54tg5m6aueh_p[];
extern const gm_spec *const gm_tplq54tg5m6aueh_s[];
extern const gm_tmpl_piece gm_tplq73iq4gr17op_p[];
extern const gm_spec *const gm_tplq74l4dgr0l9g_s[];
extern const gm_spec *const gm_tplq75gqr5tvlmd_s[];
extern const gm_tmpl gm_tplq85e99v067d0;
extern const uint32_t gm_tplq85e99v067d0_i[];
extern const gm_tmpl_piece gm_tplq85e99v067d0_p[];
extern const gm_spec *const gm_tplq85e99v067d0_s[];
extern const gm_tmpl gm_tplqc1ev2l2fda9;
extern const uint32_t gm_tplqc1ev2l2fda9_i[];
extern const gm_tmpl_piece gm_tplqc1ev2l2fda9_p[];
extern const gm_spec *const gm_tplqc1ev2l2fda9_s[];
extern const gm_tmpl gm_tplqd1jqet3gtu1;
extern const uint32_t gm_tplqd1jqet3gtu1_i[];
extern const gm_tmpl_piece gm_tplqd1jqet3gtu1_p[];
extern const gm_spec *const gm_tplqd1jqet3gtu1_s[];
extern const gm_tmpl gm_tplqd2g84l5ne39;
extern const uint32_t gm_tplqd2g84l5ne39_i[];
extern const gm_tmpl_piece gm_tplqd2g84l5ne39_p[];
extern const gm_spec *const gm_tplqd2g84l5ne39_s[];
extern const gm_tmpl gm_tplqg9a6t74ffg7;
extern const uint32_t gm_tplqg9a6t74ffg7_i[];
extern const gm_tmpl_piece gm_tplqg9a6t74ffg7_p[];
extern const gm_spec *const gm_tplqg9a6t74ffg7_s[];
extern const gm_tmpl gm_tplqhugo4i82obv;
extern const uint32_t gm_tplqhugo4i82obv_i[];
extern const gm_tmpl_piece gm_tplqhugo4i82obv_p[];
extern const gm_spec *const gm_tplqhugo4i82obv_s[];
extern const gm_spec *const gm_tplqnau1elkkogs_s[];
extern const gm_tmpl gm_tplqpi0kdavqkt9;
extern const uint32_t gm_tplqpi0kdavqkt9_i[];
extern const gm_tmpl_piece gm_tplqpi0kdavqkt9_p[];
extern const gm_spec *const gm_tplqpi0kdavqkt9_s[];
extern const gm_spec *const gm_tplqs444tiucf98_s[];
extern const gm_tmpl gm_tplqug1td3hpetg;
extern const uint32_t gm_tplqug1td3hpetg_i[];
extern const gm_tmpl_piece gm_tplqug1td3hpetg_p[];
extern const gm_spec *const gm_tplqug1td3hpetg_s[];
extern const gm_tmpl_piece gm_tplr35nagqnpmad_p[];
extern const uint32_t gm_tplr5guiqmg1mn9_i[];
extern const gm_tmpl gm_tplr7pcqj5621b9;
extern const uint32_t gm_tplr7pcqj5621b9_i[];
extern const gm_tmpl_piece gm_tplr7pcqj5621b9_p[];
extern const gm_spec *const gm_tplr7pcqj5621b9_s[];
extern const gm_tmpl_piece gm_tplr87ajinlifq9_p[];
extern const gm_spec *const gm_tplr9kq0pku58q3_s[];
extern const gm_tmpl gm_tplrcurrnquacuf;
extern const uint32_t gm_tplrcurrnquacuf_i[];
extern const gm_tmpl_piece gm_tplrcurrnquacuf_p[];
extern const gm_spec *const gm_tplrcurrnquacuf_s[];
extern const gm_tmpl_piece gm_tplrd5hip684e7e_p[];
extern const gm_tmpl gm_tplrgo7romk0g20;
extern const uint32_t gm_tplrgo7romk0g20_i[];
extern const gm_tmpl_piece gm_tplrgo7romk0g20_p[];
extern const gm_spec *const gm_tplrgo7romk0g20_s[];
extern const uint32_t gm_tplrgrenp48d2mr_i[];
extern const gm_tmpl gm_tplrq1qj3euarkk;
extern const uint32_t gm_tplrq1qj3euarkk_i[];
extern const gm_tmpl_piece gm_tplrq1qj3euarkk_p[];
extern const gm_spec *const gm_tplrq1qj3euarkk_s[];
extern const uint32_t gm_tplrqgv2l0evbdg_i[];
extern const gm_spec *const gm_tplrsu0pn6pbour_s[];
extern const uint32_t gm_tplrtd64pk59l9s_i[];
extern const gm_tmpl_piece gm_tplru5t7oahrjah_p[];
extern const gm_tmpl_piece gm_tplruf3ms5lqgst_p[];
extern const gm_tmpl_piece gm_tpls19nuda8st36_p[];
extern const gm_tmpl gm_tpls4bcac20qnq6;
extern const uint32_t gm_tpls4bcac20qnq6_i[];
extern const gm_tmpl_piece gm_tpls4bcac20qnq6_p[];
extern const gm_spec *const gm_tpls4bcac20qnq6_s[];
extern const gm_tmpl_piece gm_tpls5b11sf5gq9o_p[];
extern const gm_tmpl_piece gm_tpls5kpq7mskrde_p[];
extern const gm_tmpl_piece gm_tpls6dj3unub5ff_p[];
extern const gm_tmpl gm_tpls7kn7htisa6n;
extern const uint32_t gm_tpls7kn7htisa6n_i[];
extern const gm_tmpl_piece gm_tpls7kn7htisa6n_p[];
extern const gm_spec *const gm_tpls7kn7htisa6n_s[];
extern const uint32_t gm_tplsb492k540eai_i[];
extern const uint32_t gm_tplsdvt6aocmtuo_i[];
extern const gm_tmpl_piece gm_tplsdvt6aocmtuo_p[];
extern const uint32_t gm_tplseoa473k1gbu_i[];
extern const gm_tmpl_piece gm_tplsfvmvc84j85p_p[];
extern const gm_tmpl gm_tplsgm949s33v8m;
extern const uint32_t gm_tplsgm949s33v8m_i[];
extern const gm_tmpl_piece gm_tplsgm949s33v8m_p[];
extern const gm_spec *const gm_tplsgm949s33v8m_s[];
extern const gm_tmpl_piece gm_tplshk2l4vr6fa3_p[];
extern const gm_tmpl_piece gm_tplsil8jb9ng0ao_p[];
extern const uint32_t gm_tplsjsgtuerrig2_i[];
extern const gm_spec *const gm_tplsk9b8o9jgshf_s[];
extern const gm_tmpl_piece gm_tplsl1s2bnhtmnn_p[];
extern const gm_tmpl_piece gm_tplsnmu9a7htqov_p[];
extern const gm_tmpl gm_tplso413blsqnmm;
extern const uint32_t gm_tplso413blsqnmm_i[];
extern const gm_tmpl_piece gm_tplso413blsqnmm_p[];
extern const gm_spec *const gm_tplso413blsqnmm_s[];
extern const uint32_t gm_tplsrmv18emggok_i[];
extern const uint32_t gm_tplstvathjp5opl_i[];
extern const gm_tmpl_piece gm_tplsvdv91ohcdg6_p[];
extern const gm_spec *const gm_tplt129oa9ve3j7_s[];
extern const gm_tmpl gm_tplt1555ki49he5;
extern const uint32_t gm_tplt1555ki49he5_i[];
extern const gm_tmpl_piece gm_tplt1555ki49he5_p[];
extern const gm_spec *const gm_tplt1555ki49he5_s[];
extern const gm_tmpl gm_tplt1i3tc7bfdhf;
extern const uint32_t gm_tplt1i3tc7bfdhf_i[];
extern const gm_tmpl_piece gm_tplt1i3tc7bfdhf_p[];
extern const gm_spec *const gm_tplt1i3tc7bfdhf_s[];
extern const uint32_t gm_tplt1qet9kkgdjv_i[];
extern const gm_tmpl_piece gm_tplt2babpet96ij_p[];
extern const uint32_t gm_tplt5jbb3iqgb9i_i[];
extern const uint32_t gm_tpltag76st48j6c_i[];
extern const gm_tmpl_piece gm_tpltag76st48j6c_p[];
extern const gm_tmpl gm_tpltb9h1t5060dp;
extern const uint32_t gm_tpltb9h1t5060dp_i[];
extern const gm_tmpl_piece gm_tpltb9h1t5060dp_p[];
extern const gm_spec *const gm_tpltb9h1t5060dp_s[];
extern const uint32_t gm_tpltbjeg9j1cop1_i[];
extern const gm_tmpl_piece gm_tpltc1l980uvcep_p[];
extern const gm_spec *const gm_tpltc1l980uvcep_s[];
extern const gm_tmpl_piece gm_tpltc341vi3mg7c_p[];
extern const uint32_t gm_tpltgqv8dvi81j3_i[];
extern const gm_tmpl_piece gm_tpltgqv8dvi81j3_p[];
extern const gm_tmpl_piece gm_tpltnai7di796d8_p[];
extern const gm_spec *const gm_tpltng0q64u6p80_s[];
extern const gm_tmpl gm_tpltpd3ap2ql1ip;
extern const uint32_t gm_tpltpd3ap2ql1ip_i[];
extern const gm_tmpl_piece gm_tpltpd3ap2ql1ip_p[];
extern const gm_spec *const gm_tpltpd3ap2ql1ip_s[];
extern const gm_tmpl gm_tpltpdi9dr9uccc;
extern const uint32_t gm_tpltpdi9dr9uccc_i[];
extern const gm_tmpl_piece gm_tpltpdi9dr9uccc_p[];
extern const gm_spec *const gm_tpltpdi9dr9uccc_s[];
extern const gm_tmpl gm_tplts1d4nefj5gf;
extern const uint32_t gm_tplts1d4nefj5gf_i[];
extern const gm_tmpl_piece gm_tplts1d4nefj5gf_p[];
extern const gm_spec *const gm_tplts1d4nefj5gf_s[];
extern const uint32_t gm_tplu0ijdfgp8vs3_i[];
extern const gm_spec *const gm_tplu1eag3nb9r8a_s[];
extern const gm_tmpl gm_tplu1iq79c95f9r;
extern const uint32_t gm_tplu1iq79c95f9r_i[];
extern const gm_tmpl_piece gm_tplu1iq79c95f9r_p[];
extern const gm_spec *const gm_tplu1iq79c95f9r_s[];
extern const gm_spec *const gm_tplu2kaori4llai_s[];
extern const gm_tmpl_piece gm_tplu4465vjgoqre_p[];
extern const gm_tmpl gm_tplu49icuspir05;
extern const uint32_t gm_tplu49icuspir05_i[];
extern const gm_tmpl_piece gm_tplu49icuspir05_p[];
extern const gm_spec *const gm_tplu49icuspir05_s[];
extern const gm_tmpl_piece gm_tplu65jn8nvmavg_p[];
extern const gm_tmpl gm_tplu67atara5p0u;
extern const uint32_t gm_tplu67atara5p0u_i[];
extern const gm_tmpl_piece gm_tplu67atara5p0u_p[];
extern const gm_spec *const gm_tplu67atara5p0u_s[];
extern const gm_tmpl gm_tplubjng587610o;
extern const uint32_t gm_tplubjng587610o_i[];
extern const gm_tmpl_piece gm_tplubjng587610o_p[];
extern const gm_spec *const gm_tplubjng587610o_s[];
extern const gm_tmpl_piece gm_tpludgprff7jihr_p[];
extern const gm_spec *const gm_tpludqpd0ngjfu6_s[];
extern const gm_tmpl gm_tpludt9aee4n14r;
extern const uint32_t gm_tpludt9aee4n14r_i[];
extern const gm_tmpl_piece gm_tpludt9aee4n14r_p[];
extern const gm_spec *const gm_tpludt9aee4n14r_s[];
extern const gm_spec *const gm_tpluduaa40ad285_s[];
extern const uint32_t gm_tplueje3nombrfc_i[];
extern const uint32_t gm_tplufdr5r98ll05_i[];
extern const gm_spec *const gm_tplugm36655v1ns_s[];
extern const uint32_t gm_tplui184heavke2_i[];
extern const gm_tmpl_piece gm_tplui184heavke2_p[];
extern const uint32_t gm_tpluoji9akrnj9c_i[];
extern const gm_spec *const gm_tplut4ib9ov72oe_s[];
extern const gm_tmpl gm_tpluvvj643rir9m;
extern const gm_tmpl_piece gm_tpluvvj643rir9m_p[];
extern const gm_spec *const gm_tplv516qd7l6o3q_s[];
extern const gm_tmpl_piece gm_tplvajlmotjd2qr_p[];
extern const gm_tmpl_piece gm_tplvbcfr0k6nmhv_p[];
extern const uint32_t gm_tplvdf3kbq8rjbi_i[];
extern const uint32_t gm_tplveaglbhvc5ls_i[];
extern const gm_tmpl_piece gm_tplvftnuchaenfj_p[];
extern const gm_spec *const gm_tplvh6h6ohtn4gb_s[];
extern const gm_spec *const gm_tplvj2lddfm3egc_s[];
extern const gm_spec *const gm_tplvkf7arb107q2_s[];
extern const gm_tmpl gm_tplvm3qupt9dved;
extern const uint32_t gm_tplvm3qupt9dved_i[];
extern const gm_tmpl_piece gm_tplvm3qupt9dved_p[];
extern const gm_spec *const gm_tplvm3qupt9dved_s[];
extern const gm_tmpl_piece gm_tplvn75kjrvm9sc_p[];
extern const uint32_t gm_tplvsi2nj3fl777_i[];
extern const gm_spec *const gm_tplvsi2nj3fl777_s[];
extern const gm_tmpl_piece gm_tplvtbp1lqj0h61_p[];
extern const gm_type gm_ty6groq37ram;
extern const gm_type gm_tyasplg81cl8;
extern const gm_variant gm_tyasplg81cl8_v[];
extern const gm_type gm_tykmtkqcnt4t;
extern const gm_variant gm_tykmtkqcnt4t_v[];
extern const gm_type gm_tysqt22rph28;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h01bk8b(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_h01bk8b F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* g */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l12));
            uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l17), ((uint8_t)1));
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 96, 13);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
const char gm_src1vqcngjdmom7[] = "compiler/native/lower_type.gm";
const char gm_src2l8r1fo101rn[] = "compiler/ide/walk_members.gm";
const char gm_src3d0v42kavhv7[] = "lib/std/str/str.gm";
const char gm_src3s76fqo1a9jk[] = "compiler/pkg/archive.gm";
const char gm_src4bf0k692g3lg[] = "compiler/driver/pkg_cache.gm";
const char gm_src4vq75vtnd3bq[] = "compiler/check/coerce.gm";
const char gm_src786i8duem00q[] = "compiler/check/matching.gm";
const char gm_src8sgunk80orlb[] = "compiler/interp/consts.gm";
const char gm_srcb9ccvcdlp6nm[] = "compiler/native/lower.gm";
const char gm_srcbsc23is03ttm[] = "<core>/map.gm";
const char gm_srcdo1hnokt0mq8[] = "lib/std/fs/fs.gm";
const char gm_srcegq43u5q468e[] = "compiler/native/round.gm";
const char gm_srch081ittgol24[] = "compiler/lir/lir.gm";
const char gm_srch470kggqbqqi[] = "compiler/check/tests.gm";
const char gm_srcici0r1ok5poc[] = "compiler/check/jumps.gm";
const char gm_srcicq0s9qknrke[] = "compiler/eval/builtin.gm";
const char gm_srck2hgk32jk2a3[] = "lib/std/thread/thread.gm";
const char gm_srck6bk8q21r07v[] = "compiler/ast/dump.gm";
const char gm_srckksgqim0hrum[] = "compiler/driver/machine.gm";
const char gm_srcnqtpfma6qe4a[] = "compiler/interp/values.gm";
const char gm_srcr4magk9naq4q[] = "compiler/repl/input.gm";
const char gm_srcs9q7ghsrcgv5[] = "compiler/cgen/views.gm";
const char gm_srcvksed7nkdegg[] = "compiler/lsp/features.gm";
const char gm_srcvn94halp7d1n[] = "lib/std/toml/parse.gm";
const gm_c397a852g56_t gm_c397a852g56[1] __attribute__((aligned(8))) = {{(const void *)(gm_c6t0rh38ll2), {15,0,0,0,0,0,0,0}}};
const gm_c3c901bgg39_t gm_c3c901bgg39[1] __attribute__((aligned(8))) = {{(const void *)(gm_cna5t6g5c6f), {7,0,0,0,0,0,0,0}, (const void *)(gm_clb2b60g1qs), {13,0,0,0,0,0,0,0}, (const void *)(gm_c08nj74isec), {14,0,0,0,0,0,0,0}, (const void *)(gm_cfl6qoievuv), {20,0,0,0,0,0,0,0}, (const void *)(gm_cmb1h2b437i), {32,0,0,0,0,0,0,0}, (const void *)(gm_cu6c7r2uv4n), {14,0,0,0,0,0,0,0}}};
const gm_c3dq62rrli9_t gm_c3dq62rrli9[1] __attribute__((aligned(8))) = {{(const void *)(gm_ca9a9qf5uf3), {11,0,0,0,0,0,0,0}}};
const gm_cd231ebi1kg_t gm_cd231ebi1kg[1] __attribute__((aligned(8))) = {{(const void *)(gm_csem906k37c), {67,0,0,0,0,0,0,0}}};
const gm_cfc3i2mbui9_t gm_cfc3i2mbui9[1] __attribute__((aligned(8))) = {{(const void *)(gm_cntjgiv42f7), {23,0,0,0,0,0,0,0}}};
const gm_cfumivlldvt_t gm_cfumivlldvt[1] __attribute__((aligned(8))) = {{(const void *)(gm_ca5dt7v2sq7), {21,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_7_t gm_cgsmfcq937e_7[1] __attribute__((aligned(8))) = {{(const void *)(gm_ch3qcmtapgq), {0,0,0,0,0,0,0,0}}};
const gm_ckn82q1d0li_t gm_ckn82q1d0li[1] __attribute__((aligned(8))) = {{(const void *)(gm_cv4kdf7orp7), {14,0,0,0,0,0,0,0}, (const void *)(gm_c4uoo6ehkoh), {15,0,0,0,0,0,0,0,40,240,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c4elqijafqs), {6,0,0,0,0,0,0,0,255,0,2,0,47,0,0,0,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}}};
const gm_cp0okt01b9q_t gm_cp0okt01b9q[1] __attribute__((aligned(8))) = {{(const void *)(gm_clps76qnh98), {3,0,0,0,0,0,0,0}, (const void *)(gm_cu6pb2rap57), {3,0,0,0,0,0,0,0}, (const void *)(gm_c6ojdgkpe75), {3,0,0,0,0,0,0,0}, (const void *)(gm_crmhomsqkn5), {5,0,0,0,0,0,0,0}, (const void *)(gm_cgfibmbf962), {3,0,0,0,0,0,0,0}, (const void *)(gm_cqtn1r3tf68), {2,0,0,0,0,0,0,0}, (const void *)(gm_cbkngm2o96p), {5,0,0,0,0,0,0,0}, (const void *)(gm_cr046dlv3ko), {4,0,0,0,0,0,0,0}, (const void *)(gm_c7jg7fig0r2), {2,0,0,0,0,0,0,0}, (const void *)(gm_c4qfm55t8rc), {3,0,0,0,0,0,0,0}, (const void *)(gm_c9h924ckf95), {4,0,0,0,0,0,0,0}, (const void *)(gm_cr9tkd1skqs), {4,0,0,0,0,0,0,0}}};
const gm_k17mnbtqkid_t gm_k17mnbtqkid[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,102,0,0,0,13,0,0,0}, (const void *)(gm_sovlckpk2gctr), {15,0,0,0,0,0,0,0}}};
const gm_k1hbaem0hr0_t gm_k1hbaem0hr0[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3s76fqo1a9jk), {23,0,0,0,0,0,0,0,141,0,0,0,20,0,0,0}, (const void *)(gm_s6m88j5u3flig), {5,0,0,0,0,0,0,0}}};
const gm_k283tqf07ju_t gm_k283tqf07ju[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfde9lsgge1ld), {25,0,0,0,0,0,0,0,200,1,0,0,16,0,0,0}, (const void *)(gm_sg90up8jjg51i), {14,0,0,0,0,0,0,0}}};
const gm_k2ttsptt3gk_t gm_k2ttsptt3gk[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,87,2,0,0,32,0,0,0}, (const void *)(gm_ss496b65r9omj), {5,0,0,0,0,0,0,0}}};
const gm_k699i8s0fgv_t gm_k699i8s0fgv[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3ukoldgd7ran), {23,0,0,0,0,0,0,0,17,0,0,0,91,0,0,0}, (const void *)(gm_sp625mljmvm7d), {10,0,0,0,0,0,0,0}}};
const gm_k6jatl01jkr_t gm_k6jatl01jkr[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkpbu0t25nrh), {27,0,0,0,0,0,0,0,156,0,0,0,14,0,0,0}, (const void *)(gm_s8tcfoh4csv95), {20,0,0,0,0,0,0,0}}};
const gm_k6ogl6vmc4r_t gm_k6ogl6vmc4r[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,35,2,0,0,13,0,0,0}, (const void *)(gm_scfgh3fkfcf0s), {13,0,0,0,0,0,0,0}}};
const gm_k9lmp7f1681_t gm_k9lmp7f1681[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,190,0,0,0,12,0,0,0}, (const void *)(gm_ske6jjg1tns3b), {8,0,0,0,0,0,0,0}}};
const gm_ka7ou2g2rbh_t gm_ka7ou2g2rbh[1] __attribute__((aligned(8))) = {{(const void *)(gm_st41kcig385p4), {24,0,0,0,0,0,0,0,101,0,0,0,5,0,0,0}, (const void *)(gm_sijhi2d4gchim), {9,0,0,0,0,0,0,0}}};
const gm_kab2j15a6bl_t gm_kab2j15a6bl[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbq9k9kvdokbf), {19,0,0,0,0,0,0,0,225,0,0,0,20,0,0,0}, (const void *)(gm_si7nk951uu78e), {15,0,0,0,0,0,0,0}}};
const gm_kadkjrg8p54_t gm_kadkjrg8p54[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6d57grm686e3), {26,0,0,0,0,0,0,0,51,2,0,0,21,0,0,0}, (const void *)(gm_s903nhsp8hiug), {13,0,0,0,0,0,0,0}}};
const gm_kakahc46vcu_t gm_kakahc46vcu[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2lvi3hi0vkjl), {29,0,0,0,0,0,0,0,90,1,0,0,115,0,0,0}, (const void *)(gm_sn1r957vteiku), {7,0,0,0,0,0,0,0}}};
const gm_kc4vavs6ohl_t gm_kc4vavs6ohl[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkag3ue0m9in), {23,0,0,0,0,0,0,0,56,0,0,0,13,0,0,0}, (const void *)(gm_s5i5916q14n4u), {10,0,0,0,0,0,0,0}}};
const gm_kdicmjcqqa3_t gm_kdicmjcqqa3[1] __attribute__((aligned(8))) = {{(const void *)(gm_skqas99ada0fa), {25,0,0,0,0,0,0,0,106,0,0,0,32,0,0,0}, (const void *)(gm_sqbeg0292ok95), {6,0,0,0,0,0,0,0}}};
const gm_kdpdp43fgkn_t gm_kdpdp43fgkn[1] __attribute__((aligned(8))) = {{(const void *)(gm_sv3b9otfi5rpg), {23,0,0,0,0,0,0,0,246,2,0,0,12,0,0,0}, (const void *)(gm_seb4744hqkrro), {12,0,0,0,0,0,0,0}}};
const gm_keot2ffrugh_t gm_keot2ffrugh[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,60,1,0,0,39,0,0,0}, (const void *)(gm_sp9jtqh284d6q), {9,0,0,0,0,0,0,0}}};
const gm_kf4jqnuehk8_t gm_kf4jqnuehk8[1] __attribute__((aligned(8))) = {{(const void *)(gm_skqas99ada0fa), {25,0,0,0,0,0,0,0,251,0,0,0,25,0,0,0}, (const void *)(gm_sqbeg0292ok95), {6,0,0,0,0,0,0,0}}};
const gm_kfg7n313qio_t gm_kfg7n313qio[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,43,1,0,0,61,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_kg99dahnqc1_t gm_kg99dahnqc1[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,216,0,0,0,16,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_kj6q0en85k1_t gm_kj6q0en85k1[1] __attribute__((aligned(8))) = {{(const void *)(gm_smkeks49vtheo), {30,0,0,0,0,0,0,0,120,0,0,0,27,0,0,0}, (const void *)(gm_shdies4nuf4tc), {7,0,0,0,0,0,0,0}}};
const gm_kki0mcoqmlc_t gm_kki0mcoqmlc[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh60fnu12bsq9), {23,0,0,0,0,0,0,0,129,1,0,0,43,0,0,0}, (const void *)(gm_sje5ju3g50khr), {12,0,0,0,0,0,0,0}}};
const gm_kkojatl8t06_t gm_kkojatl8t06[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,189,1,0,0,19,0,0,0}, (const void *)(gm_sfh7t0gvf9bnt), {4,0,0,0,0,0,0,0}}};
const gm_klgdnp2tggj_t gm_klgdnp2tggj[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,177,1,0,0,33,0,0,0}, (const void *)(gm_s018g1qkt4p93), {8,0,0,0,0,0,0,0}}};
const gm_klui7mk871s_t gm_klui7mk871s[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,114,0,0,0,49,0,0,0}, (const void *)(gm_srs4r9h62u04l), {12,0,0,0,0,0,0,0}}};
const gm_knf1jeoq425_t gm_knf1jeoq425[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,11,1,0,0,181,0,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_knv44ken7vj_t gm_knv44ken7vj[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7hosdc1dcud), {24,0,0,0,0,0,0,0,14,3,0,0,12,0,0,0}, (const void *)(gm_sjoo8crl1p58g), {8,0,0,0,0,0,0,0}}};
const gm_ko8m4efada6_t gm_ko8m4efada6[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh2l5nl06vsci), {22,0,0,0,0,0,0,0,192,0,0,0,5,0,0,0}, (const void *)(gm_sb1sh2ue7631q), {11,0,0,0,0,0,0,0}}};
const gm_kp3jacqh2jp_t gm_kp3jacqh2jp[1] __attribute__((aligned(8))) = {{(const void *)(gm_shntnl6m6g3am), {26,0,0,0,0,0,0,0,252,0,0,0,22,0,0,0}, (const void *)(gm_sr5mr0r3jci3n), {11,0,0,0,0,0,0,0}}};
const gm_kp9fj7eotpk_t gm_kp9fj7eotpk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,92,0,0,0,52,0,0,0}, (const void *)(gm_stucn95m8hs6h), {8,0,0,0,0,0,0,0}}};
const gm_kr6bh0vc4ij_t gm_kr6bh0vc4ij[1] __attribute__((aligned(8))) = {{(const void *)(gm_sigoiei37ooh3), {23,0,0,0,0,0,0,0,99,0,0,0,11,0,0,0}, (const void *)(gm_sij5o3c83dah7), {10,0,0,0,0,0,0,0}}};
const gm_kr6tj9ir4o1_t gm_kr6tj9ir4o1[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfde9lsgge1ld), {25,0,0,0,0,0,0,0,202,1,0,0,9,0,0,0}, (const void *)(gm_sg90up8jjg51i), {14,0,0,0,0,0,0,0}}};
const gm_krblea7vjeq_t gm_krblea7vjeq[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,38,0,0,0,18,0,0,0}, (const void *)(gm_sgc0gatbmtea3), {12,0,0,0,0,0,0,0}}};
const gm_ksoha3n1t84_t gm_ksoha3n1t84[1] __attribute__((aligned(8))) = {{(const void *)(gm_slihpvinlr4pp), {29,0,0,0,0,0,0,0,30,2,0,0,33,0,0,0}, (const void *)(gm_s90v506qgl3r0), {10,0,0,0,0,0,0,0}}};
const gm_ktf2itiartk_t gm_ktf2itiartk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfsgd7am8l08o), {25,0,0,0,0,0,0,0,158,0,0,0,11,0,0,0}, (const void *)(gm_spq70fpukdeb8), {6,0,0,0,0,0,0,0}}};
const gm_ktn4hvr3bn3_t gm_ktn4hvr3bn3[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6c128h826nsg), {24,0,0,0,0,0,0,0,191,0,0,0,26,0,0,0}, (const void *)(gm_s7a42e93eb2m6), {14,0,0,0,0,0,0,0}}};
const gm_ktqg8o79jhs_t gm_ktqg8o79jhs[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,14,0,0,0,14,0,0,0}, (const void *)(gm_se01ng9cs6jft), {6,0,0,0,0,0,0,0}}};
const gm_ku3cuufa1p4_t gm_ku3cuufa1p4[1] __attribute__((aligned(8))) = {{(const void *)(gm_sv5ocddemulil), {21,0,0,0,0,0,0,0,207,0,0,0,12,0,0,0}, (const void *)(gm_suk7nc9hc39vu), {12,0,0,0,0,0,0,0}}};
const gm_ku65m25phbn_t gm_ku65m25phbn[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,25,2,0,0,25,0,0,0}, (const void *)(gm_s6m88j5u3flig), {5,0,0,0,0,0,0,0}}};
const gm_kvb4b5md57i_t gm_kvb4b5md57i[1] __attribute__((aligned(8))) = {{(const void *)(gm_s786i8duem00q), {26,0,0,0,0,0,0,0,76,1,0,0,57,0,0,0}, (const void *)(gm_sg9102k54psou), {15,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl00b67aeoiuop_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl01td1tko3qio_s[] = {NULL, NULL};
const gm_spec *const gm_tpl07mnbdjjl9l9_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0o2pvt74r1jo_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0q3rsndpu857_s[] = {NULL};
const gm_spec *const gm_tpl1hek9uhvdtmo_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl1o8uodh0pvjc_s[] = {NULL, NULL};
const gm_spec *const gm_tpl20lquokhrvrc_s[] = {NULL};
const gm_spec *const gm_tpl2gebin91ghlu_s[] = {NULL, NULL};
const gm_spec *const gm_tpl34lim186g0fm_s[] = {NULL};
const gm_spec *const gm_tpl386j11hdkrib_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl398tmjigf269_s[] = {NULL};
const gm_spec *const gm_tpl3fu53qt58qjh_s[] = {NULL};
const gm_spec *const gm_tpl3m6tjsa4flq8_s[] = {NULL};
const gm_spec *const gm_tpl3svm07kenben_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl3vt9nasckl6p_s[] = {NULL, NULL};
const gm_spec *const gm_tpl45g4k55r77bt_s[] = {NULL};
const gm_spec *const gm_tpl4agldel7o6b2_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4auv8p2j34k5_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4i05ieg4a32v_s[] = {NULL, NULL};
const gm_spec *const gm_tpl57885m6mq8et_s[] = {NULL};
const gm_spec *const gm_tpl598lk1ciiqvp_s[] = {NULL};
const gm_spec *const gm_tpl5b7905cihaqk_s[] = {NULL};
const gm_spec *const gm_tpl5g0hj2vn6uah_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5jffirbo3a3v_s[] = {NULL};
const gm_spec *const gm_tpl5jhqvjrqbu80_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5qgrl10qvakk_s[] = {NULL};
const gm_spec *const gm_tpl5s6q12qjusi2_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl6aun18n95934_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl6ilgcn878l74_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6pohii1e8pbg_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7avuc618ph2c_s[] = {NULL};
const gm_spec *const gm_tpl7b2kb2ainpff_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7jau285qbbrq_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7kgo5i3aumd2_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7medmjmlvos1_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7net9ifts13e_s[] = {NULL};
const gm_spec *const gm_tpl7r2hapk3cdfk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl7u908v0idbhi_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl82nt5tav1er7_s[] = {NULL};
const gm_spec *const gm_tpl836j8jfosfs0_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl8ibqu193m6kd_s[] = {NULL};
const gm_spec *const gm_tpl8qio6t1f01je_s[] = {NULL};
const gm_spec *const gm_tpl9cnfdsdh5t3p_s[] = {NULL, NULL};
const gm_spec *const gm_tpla2agpt5tr41d_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpla5rqmr49dnnk_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpla6iguqiv4jat_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpla9stdteeiicv_s[] = {NULL};
const gm_spec *const gm_tplad88kt6677ij_s[] = {NULL};
const gm_spec *const gm_tplastf5j9ge45b_s[] = {NULL};
const gm_spec *const gm_tplb0pnfmak0d3p_s[] = {NULL};
const gm_spec *const gm_tplbathm90qd36n_s[] = {NULL, NULL};
const gm_spec *const gm_tplbbsc15j8h2ga_s[] = {NULL};
const gm_spec *const gm_tplbj3gvifc61li_s[] = {NULL};
const gm_spec *const gm_tplbj4npuroda3f_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbo11j4rgqkb3_s[] = {NULL};
const gm_spec *const gm_tplbp75knfmjbql_s[] = {NULL};
const gm_spec *const gm_tplbr5d1kr4l84u_s[] = {NULL};
const gm_spec *const gm_tplbvvstq0buplr_s[] = {NULL};
const gm_spec *const gm_tplc0jhs849b438_s[] = {NULL};
const gm_spec *const gm_tplc5prn5jeukj6_s[] = {NULL, NULL};
const gm_spec *const gm_tplcds7lgoqlsvc_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcfgu8t9fq299_s[] = {NULL, NULL};
const gm_spec *const gm_tplchsi5ghu9772_s[] = {NULL, NULL};
const gm_spec *const gm_tplcpa735d0vjnu_s[] = {NULL};
const gm_spec *const gm_tplcpp8u5i709mj_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplcpt7hf5iscqd_s[] = {NULL};
const gm_spec *const gm_tplcsb5vnabjejk_s[] = {NULL};
const gm_spec *const gm_tplcu2s09ea4ipp_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpldn0f5pu1hnuj_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpldrcjvgmk3ig3_s[] = {NULL};
const gm_spec *const gm_tple63p32c9sech_s[] = {NULL};
const gm_spec *const gm_tple6jpca094i2j_s[] = {NULL, NULL};
const gm_spec *const gm_tplegelorakvcn7_s[] = {NULL};
const gm_spec *const gm_tplemu1bmibr9ve_s[] = {NULL};
const gm_spec *const gm_tplep2l66hmuvrc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplf11rsbkg9afs_s[] = {NULL, NULL};
const gm_spec *const gm_tplf3c2iulsht2e_s[] = {NULL};
const gm_spec *const gm_tplfqr816g9de0k_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplftchh41b473r_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplfuemip10iqt4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplgjeridtvkml4_s[] = {NULL};
const gm_spec *const gm_tplgp15dehsbtkk_s[] = {NULL};
const gm_spec *const gm_tplgqohfqetaph7_s[] = {NULL};
const gm_spec *const gm_tplgvu725182gad_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplh05i67kfcnal_s[] = {NULL, NULL};
const gm_spec *const gm_tplh0kdp5708tgq_s[] = {NULL};
const gm_spec *const gm_tplh78gsuiavvas_s[] = {NULL};
const gm_spec *const gm_tplhtkhdjclkudk_s[] = {NULL, NULL};
const gm_spec *const gm_tplhu7i2tvvfh15_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpli08vvf1bckj4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpligbj3kvvunpr_s[] = {NULL};
const gm_spec *const gm_tpliqi7pna59a9o_s[] = {NULL};
const gm_spec *const gm_tplir6i0jod9ogg_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplj2qf541fmi6f_s[] = {NULL};
const gm_spec *const gm_tplj6bgc315nev3_s[] = {NULL};
const gm_spec *const gm_tpljpjg7sv41er0_s[] = {NULL};
const gm_spec *const gm_tpljtaapes6rh2u_s[] = {NULL, NULL};
const gm_spec *const gm_tplk27ieg1b14ol_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplk5o80h990o81_s[] = {NULL};
const gm_spec *const gm_tplknu1chv781cc_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplkv6ui0mqvq2g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpllg6ik7v6st8g_s[] = {NULL};
const gm_spec *const gm_tpllgrg03l2v74l_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpllqbinchipsao_s[] = {NULL, NULL};
const gm_spec *const gm_tplm3qlt5n96af0_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplmeuuf37dghpi_s[] = {NULL, NULL};
const gm_spec *const gm_tplmf8455dp92a3_s[] = {NULL};
const gm_spec *const gm_tplmgfdkn914lr7_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplmk3amvcsk2gu_s[] = {NULL, NULL};
const gm_spec *const gm_tplmm5mgnjalbfr_s[] = {NULL};
const gm_spec *const gm_tplmnat7396cfm2_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpln3j86kdpqd7a_s[] = {NULL};
const gm_spec *const gm_tplna8gfl3ukgs3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplneb8585d50a4_s[] = {NULL};
const gm_spec *const gm_tplnfcleo92vmvj_s[] = {NULL};
const gm_spec *const gm_tplnrs6u0h2oc92_s[] = {NULL};
const gm_spec *const gm_tplnutbsbls06ko_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tploa81ch7hbsd0_s[] = {NULL};
const gm_spec *const gm_tploik9nhlf98dm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplpjjba8pqbhe2_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplprl3f63vi5u6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplq0stkp3a31gd_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplq2jm9n7vekeo_s[] = {NULL};
const gm_spec *const gm_tplq74l4dgr0l9g_s[] = {NULL};
const gm_spec *const gm_tplq75gqr5tvlmd_s[] = {NULL, NULL};
const gm_spec *const gm_tplqnau1elkkogs_s[] = {NULL, NULL};
const gm_spec *const gm_tplqs444tiucf98_s[] = {NULL};
const gm_spec *const gm_tplr9kq0pku58q3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplrsu0pn6pbour_s[] = {NULL, NULL};
const gm_spec *const gm_tplsk9b8o9jgshf_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplt129oa9ve3j7_s[] = {NULL};
const gm_spec *const gm_tpltc1l980uvcep_s[] = {NULL, NULL};
const gm_spec *const gm_tpltng0q64u6p80_s[] = {NULL, NULL};
const gm_spec *const gm_tplu1eag3nb9r8a_s[] = {NULL};
const gm_spec *const gm_tplu2kaori4llai_s[] = {NULL, NULL};
const gm_spec *const gm_tpludqpd0ngjfu6_s[] = {NULL, NULL};
const gm_spec *const gm_tpluduaa40ad285_s[] = {NULL};
const gm_spec *const gm_tplugm36655v1ns_s[] = {NULL};
const gm_spec *const gm_tplut4ib9ov72oe_s[] = {NULL};
const gm_spec *const gm_tplv516qd7l6o3q_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplvh6h6ohtn4gb_s[] = {NULL};
const gm_spec *const gm_tplvj2lddfm3egc_s[] = {NULL, NULL};
const gm_spec *const gm_tplvkf7arb107q2_s[] = {NULL};
const gm_spec *const gm_tplvsi2nj3fl777_s[] = {NULL, NULL};
const gm_tmpl gm_tpl07e4gjk0ub6d = {4u, gm_tpl07e4gjk0ub6d_p, gm_tpl07e4gjk0ub6d_i, gm_tpl07e4gjk0ub6d_s};
const gm_tmpl gm_tpl0gp8c85b2lf5 = {1u, gm_tpl0gp8c85b2lf5_p, gm_tpl0gp8c85b2lf5_i, gm_tpl0gp8c85b2lf5_s};
const gm_tmpl gm_tpl0i3m534oiqrt = {2u, gm_tpl0i3m534oiqrt_p, gm_tpl0i3m534oiqrt_i, gm_tpl0i3m534oiqrt_s};
const gm_tmpl gm_tpl1c419vqpem2n = {2u, gm_tpl1c419vqpem2n_p, gm_tpl1c419vqpem2n_i, gm_tpl1c419vqpem2n_s};
const gm_tmpl gm_tpl1lj3ah7qeq42 = {1u, gm_tpl1lj3ah7qeq42_p, gm_tpl1lj3ah7qeq42_i, gm_tpl1lj3ah7qeq42_s};
const gm_tmpl gm_tpl2btkd0vtln0o = {1u, gm_tpl2btkd0vtln0o_p, gm_tpl2btkd0vtln0o_i, gm_tpl2btkd0vtln0o_s};
const gm_tmpl gm_tpl2fcbm03ka11j = {2u, gm_tpl2fcbm03ka11j_p, gm_tpl2fcbm03ka11j_i, gm_tpl2fcbm03ka11j_s};
const gm_tmpl gm_tpl2uf0gbqi8flv = {2u, gm_tpl2uf0gbqi8flv_p, gm_tpl2uf0gbqi8flv_i, gm_tpl2uf0gbqi8flv_s};
const gm_tmpl gm_tpl3b00264af9oi = {1u, gm_tpl3b00264af9oi_p, gm_tpl3b00264af9oi_i, gm_tpl3b00264af9oi_s};
const gm_tmpl gm_tpl3g6m615e5f14 = {2u, gm_tpl3g6m615e5f14_p, gm_tpl3g6m615e5f14_i, gm_tpl3g6m615e5f14_s};
const gm_tmpl gm_tpl3ssq6hkk3qrj = {1u, gm_tpl3ssq6hkk3qrj_p, gm_tpl3ssq6hkk3qrj_i, gm_tpl3ssq6hkk3qrj_s};
const gm_tmpl gm_tpl3vt9nasckl6p = {2u, gm_tpl3vt9nasckl6p_p, gm_tpl3vt9nasckl6p_i, gm_tpl3vt9nasckl6p_s};
const gm_tmpl gm_tpl4auv8p2j34k5 = {2u, gm_tpl4auv8p2j34k5_p, gm_tpl4auv8p2j34k5_i, gm_tpl4auv8p2j34k5_s};
const gm_tmpl gm_tpl4dkmnviaa508 = {2u, gm_tpl4dkmnviaa508_p, gm_tpl4dkmnviaa508_i, gm_tpl4dkmnviaa508_s};
const gm_tmpl gm_tpl4eg9pptom3ij = {2u, gm_tpl4eg9pptom3ij_p, gm_tpl4eg9pptom3ij_i, gm_tpl4eg9pptom3ij_s};
const gm_tmpl gm_tpl4g6bpqlb10dt = {1u, gm_tpl4g6bpqlb10dt_p, gm_tpl4g6bpqlb10dt_i, gm_tpl4g6bpqlb10dt_s};
const gm_tmpl gm_tpl4nfbp2ikscbk = {1u, gm_tpl4nfbp2ikscbk_p, gm_tpl4nfbp2ikscbk_i, gm_tpl4nfbp2ikscbk_s};
const gm_tmpl gm_tpl4o9g8c43tino = {4u, gm_tpl4o9g8c43tino_p, gm_tpl4o9g8c43tino_i, gm_tpl4o9g8c43tino_s};
const gm_tmpl gm_tpl4s7g8d4v4djl = {1u, gm_tpl4s7g8d4v4djl_p, gm_tpl4s7g8d4v4djl_i, gm_tpl4s7g8d4v4djl_s};
const gm_tmpl gm_tpl4slc3so8u8pa = {3u, gm_tpl4slc3so8u8pa_p, gm_tpl4slc3so8u8pa_i, gm_tpl4slc3so8u8pa_s};
const gm_tmpl gm_tpl5a2cf520ffq7 = {1u, gm_tpl5a2cf520ffq7_p, gm_tpl5a2cf520ffq7_i, gm_tpl5a2cf520ffq7_s};
const gm_tmpl gm_tpl5g0hj2vn6uah = {2u, gm_tpl5g0hj2vn6uah_p, gm_tpl5g0hj2vn6uah_i, gm_tpl5g0hj2vn6uah_s};
const gm_tmpl gm_tpl5igv3ckbutrp = {1u, gm_tpl5igv3ckbutrp_p, gm_tpl5igv3ckbutrp_i, gm_tpl5igv3ckbutrp_s};
const gm_tmpl gm_tpl5qgrl10qvakk = {1u, gm_tpl5qgrl10qvakk_p, gm_tpl5qgrl10qvakk_i, gm_tpl5qgrl10qvakk_s};
const gm_tmpl gm_tpl606t7k5n88ss = {2u, gm_tpl606t7k5n88ss_p, gm_tpl606t7k5n88ss_i, gm_tpl606t7k5n88ss_s};
const gm_tmpl gm_tpl6ptbf3l6su1b = {1u, gm_tpl6ptbf3l6su1b_p, gm_tpl6ptbf3l6su1b_i, gm_tpl6ptbf3l6su1b_s};
const gm_tmpl gm_tpl75h0vbo3vani = {1u, gm_tpl75h0vbo3vani_p, gm_tpl75h0vbo3vani_i, gm_tpl75h0vbo3vani_s};
const gm_tmpl gm_tpl7dh44jmr11le = {6u, gm_tpl7dh44jmr11le_p, gm_tpl7dh44jmr11le_i, gm_tpl7dh44jmr11le_s};
const gm_tmpl gm_tpl7qhjt2sh6hk9 = {2u, gm_tpl7qhjt2sh6hk9_p, gm_tpl7qhjt2sh6hk9_i, gm_tpl7qhjt2sh6hk9_s};
const gm_tmpl gm_tpl7u908v0idbhi = {4u, gm_tpl7u908v0idbhi_p, gm_tpl7u908v0idbhi_i, gm_tpl7u908v0idbhi_s};
const gm_tmpl gm_tpl83abvjjf3qd1 = {2u, gm_tpl83abvjjf3qd1_p, gm_tpl83abvjjf3qd1_i, gm_tpl83abvjjf3qd1_s};
const gm_tmpl gm_tpl86cip41cbf58 = {1u, gm_tpl86cip41cbf58_p, gm_tpl86cip41cbf58_i, gm_tpl86cip41cbf58_s};
const gm_tmpl gm_tpl8ocve2bpsu72 = {1u, gm_tpl8ocve2bpsu72_p, gm_tpl8ocve2bpsu72_i, gm_tpl8ocve2bpsu72_s};
const gm_tmpl gm_tpl8un0qv11eeom = {1u, gm_tpl8un0qv11eeom_p, gm_tpl8un0qv11eeom_i, gm_tpl8un0qv11eeom_s};
const gm_tmpl gm_tpl9aq9a9o4f6b1 = {1u, gm_tpl9aq9a9o4f6b1_p, gm_tpl9aq9a9o4f6b1_i, gm_tpl9aq9a9o4f6b1_s};
const gm_tmpl gm_tpl9h9af6kus46t = {2u, gm_tpl9h9af6kus46t_p, gm_tpl9h9af6kus46t_i, gm_tpl9h9af6kus46t_s};
const gm_tmpl gm_tpl9l4fqsojrjsa = {1u, gm_tpl9l4fqsojrjsa_p, gm_tpl9l4fqsojrjsa_i, gm_tpl9l4fqsojrjsa_s};
const gm_tmpl gm_tpl9l9rgf8juo7o = {2u, gm_tpl9l9rgf8juo7o_p, gm_tpl9l9rgf8juo7o_i, gm_tpl9l9rgf8juo7o_s};
const gm_tmpl gm_tpl9pelssvuodft = {1u, gm_tpl9pelssvuodft_p, gm_tpl9pelssvuodft_i, gm_tpl9pelssvuodft_s};
const gm_tmpl gm_tplai4t67ppan77 = {1u, gm_tplai4t67ppan77_p, gm_tplai4t67ppan77_i, gm_tplai4t67ppan77_s};
const gm_tmpl gm_tplbds9vab28sq8 = {2u, gm_tplbds9vab28sq8_p, gm_tplbds9vab28sq8_i, gm_tplbds9vab28sq8_s};
const gm_tmpl gm_tplbfelm46ug3ld = {1u, gm_tplbfelm46ug3ld_p, gm_tplbfelm46ug3ld_i, gm_tplbfelm46ug3ld_s};
const gm_tmpl gm_tplbgu1ah9e6d87 = {1u, gm_tplbgu1ah9e6d87_p, gm_tplbgu1ah9e6d87_i, gm_tplbgu1ah9e6d87_s};
const gm_tmpl gm_tplbh7305mc9stu = {2u, gm_tplbh7305mc9stu_p, gm_tplbh7305mc9stu_i, gm_tplbh7305mc9stu_s};
const gm_tmpl gm_tplbjh9dr2llnkb = {2u, gm_tplbjh9dr2llnkb_p, gm_tplbjh9dr2llnkb_i, gm_tplbjh9dr2llnkb_s};
const gm_tmpl gm_tplbm5ip0ejsndh = {3u, gm_tplbm5ip0ejsndh_p, gm_tplbm5ip0ejsndh_i, gm_tplbm5ip0ejsndh_s};
const gm_tmpl gm_tplc47d0vivqs48 = {1u, gm_tplc47d0vivqs48_p, gm_tplc47d0vivqs48_i, gm_tplc47d0vivqs48_s};
const gm_tmpl gm_tplc602b53sq3fq = {1u, gm_tplc602b53sq3fq_p, gm_tplc602b53sq3fq_i, gm_tplc602b53sq3fq_s};
const gm_tmpl gm_tplc809u7fr7kg6 = {3u, gm_tplc809u7fr7kg6_p, gm_tplc809u7fr7kg6_i, gm_tplc809u7fr7kg6_s};
const gm_tmpl gm_tplc9tn3pkjdpf4 = {2u, gm_tplc9tn3pkjdpf4_p, gm_tplc9tn3pkjdpf4_i, gm_tplc9tn3pkjdpf4_s};
const gm_tmpl gm_tplcd6nl7u265qf = {4u, gm_tplcd6nl7u265qf_p, gm_tplcd6nl7u265qf_i, gm_tplcd6nl7u265qf_s};
const gm_tmpl gm_tplctjp7jb08m5t = {1u, gm_tplctjp7jb08m5t_p, gm_tplctjp7jb08m5t_i, gm_tplctjp7jb08m5t_s};
const gm_tmpl gm_tplda38mm1025ge = {6u, gm_tplda38mm1025ge_p, gm_tplda38mm1025ge_i, gm_tplda38mm1025ge_s};
const gm_tmpl gm_tpldhlg8liga08k = {4u, gm_tpldhlg8liga08k_p, gm_tpldhlg8liga08k_i, gm_tpldhlg8liga08k_s};
const gm_tmpl gm_tpldjbe17jhbkpg = {2u, gm_tpldjbe17jhbkpg_p, gm_tpldjbe17jhbkpg_i, gm_tpldjbe17jhbkpg_s};
const gm_tmpl gm_tpldqrk6ll2jb23 = {1u, gm_tpldqrk6ll2jb23_p, gm_tpldqrk6ll2jb23_i, gm_tpldqrk6ll2jb23_s};
const gm_tmpl gm_tpldsg332pn89g6 = {1u, gm_tpldsg332pn89g6_p, gm_tpldsg332pn89g6_i, gm_tpldsg332pn89g6_s};
const gm_tmpl gm_tple4r0jrrru5m7 = {1u, gm_tple4r0jrrru5m7_p, gm_tple4r0jrrru5m7_i, gm_tple4r0jrrru5m7_s};
const gm_tmpl gm_tple7msnncsq0hr = {3u, gm_tple7msnncsq0hr_p, gm_tple7msnncsq0hr_i, gm_tple7msnncsq0hr_s};
const gm_tmpl gm_tplett0du8rhujl = {2u, gm_tplett0du8rhujl_p, gm_tplett0du8rhujl_i, gm_tplett0du8rhujl_s};
const gm_tmpl gm_tplf27d39e1vcer = {2u, gm_tplf27d39e1vcer_p, gm_tplf27d39e1vcer_i, gm_tplf27d39e1vcer_s};
const gm_tmpl gm_tplfnm34ailh6k9 = {5u, gm_tplfnm34ailh6k9_p, gm_tplfnm34ailh6k9_i, gm_tplfnm34ailh6k9_s};
const gm_tmpl gm_tplfqju53pb0vaj = {1u, gm_tplfqju53pb0vaj_p, gm_tplfqju53pb0vaj_i, gm_tplfqju53pb0vaj_s};
const gm_tmpl gm_tplft4ksaprlqfg = {1u, gm_tplft4ksaprlqfg_p, gm_tplft4ksaprlqfg_i, gm_tplft4ksaprlqfg_s};
const gm_tmpl gm_tplful0p0r5pifs = {2u, gm_tplful0p0r5pifs_p, gm_tplful0p0r5pifs_i, gm_tplful0p0r5pifs_s};
const gm_tmpl gm_tplg500ggupdf4i = {1u, gm_tplg500ggupdf4i_p, gm_tplg500ggupdf4i_i, gm_tplg500ggupdf4i_s};
const gm_tmpl gm_tplgjqa4ejl8op1 = {1u, gm_tplgjqa4ejl8op1_p, gm_tplgjqa4ejl8op1_i, gm_tplgjqa4ejl8op1_s};
const gm_tmpl gm_tplgmvsoof1iasa = {2u, gm_tplgmvsoof1iasa_p, gm_tplgmvsoof1iasa_i, gm_tplgmvsoof1iasa_s};
const gm_tmpl gm_tplgr5ke8m2gifs = {3u, gm_tplgr5ke8m2gifs_p, gm_tplgr5ke8m2gifs_i, gm_tplgr5ke8m2gifs_s};
const gm_tmpl gm_tplh44tsrebev3j = {4u, gm_tplh44tsrebev3j_p, gm_tplh44tsrebev3j_i, gm_tplh44tsrebev3j_s};
const gm_tmpl gm_tplhgdgs8lv4h7d = {5u, gm_tplhgdgs8lv4h7d_p, gm_tplhgdgs8lv4h7d_i, gm_tplhgdgs8lv4h7d_s};
const gm_tmpl gm_tplhhuh415jqli4 = {2u, gm_tplhhuh415jqli4_p, gm_tplhhuh415jqli4_i, gm_tplhhuh415jqli4_s};
const gm_tmpl gm_tplhksbien67lqe = {1u, gm_tplhksbien67lqe_p, gm_tplhksbien67lqe_i, gm_tplhksbien67lqe_s};
const gm_tmpl gm_tplhphg08jcb4qr = {1u, gm_tplhphg08jcb4qr_p, gm_tplhphg08jcb4qr_i, gm_tplhphg08jcb4qr_s};
const gm_tmpl gm_tplhpkbpbdl6lee = {1u, gm_tplhpkbpbdl6lee_p, gm_tplhpkbpbdl6lee_i, gm_tplhpkbpbdl6lee_s};
const gm_tmpl gm_tplhsmbcv8t80v3 = {3u, gm_tplhsmbcv8t80v3_p, gm_tplhsmbcv8t80v3_i, gm_tplhsmbcv8t80v3_s};
const gm_tmpl gm_tpli9mr2dqh2vqo = {2u, gm_tpli9mr2dqh2vqo_p, gm_tpli9mr2dqh2vqo_i, gm_tpli9mr2dqh2vqo_s};
const gm_tmpl gm_tplidb7upjrao3q = {2u, gm_tplidb7upjrao3q_p, gm_tplidb7upjrao3q_i, gm_tplidb7upjrao3q_s};
const gm_tmpl gm_tplie81jau63n6g = {1u, gm_tplie81jau63n6g_p, gm_tplie81jau63n6g_i, gm_tplie81jau63n6g_s};
const gm_tmpl gm_tplikisll89mgrm = {1u, gm_tplikisll89mgrm_p, gm_tplikisll89mgrm_i, gm_tplikisll89mgrm_s};
const gm_tmpl gm_tplipqn9urt53l3 = {1u, gm_tplipqn9urt53l3_p, gm_tplipqn9urt53l3_i, gm_tplipqn9urt53l3_s};
const gm_tmpl gm_tpliqpvgtpo05sn = {3u, gm_tpliqpvgtpo05sn_p, gm_tpliqpvgtpo05sn_i, gm_tpliqpvgtpo05sn_s};
const gm_tmpl gm_tplj3bqjm2hv786 = {4u, gm_tplj3bqjm2hv786_p, gm_tplj3bqjm2hv786_i, gm_tplj3bqjm2hv786_s};
const gm_tmpl gm_tplj6m5ttjte39q = {2u, gm_tplj6m5ttjte39q_p, gm_tplj6m5ttjte39q_i, gm_tplj6m5ttjte39q_s};
const gm_tmpl gm_tpljm6mn1j3nrs6 = {2u, gm_tpljm6mn1j3nrs6_p, gm_tpljm6mn1j3nrs6_i, gm_tpljm6mn1j3nrs6_s};
const gm_tmpl gm_tplk1keglepka61 = {3u, gm_tplk1keglepka61_p, gm_tplk1keglepka61_i, gm_tplk1keglepka61_s};
const gm_tmpl gm_tplkk98947i5b3i = {2u, gm_tplkk98947i5b3i_p, gm_tplkk98947i5b3i_i, gm_tplkk98947i5b3i_s};
const gm_tmpl gm_tplknu1chv781cc = {4u, gm_tplknu1chv781cc_p, gm_tplknu1chv781cc_i, gm_tplknu1chv781cc_s};
const gm_tmpl gm_tplkte26oe5429d = {1u, gm_tplkte26oe5429d_p, gm_tplkte26oe5429d_i, gm_tplkte26oe5429d_s};
const gm_tmpl gm_tpll1qgtsa3fmcg = {3u, gm_tpll1qgtsa3fmcg_p, gm_tpll1qgtsa3fmcg_i, gm_tpll1qgtsa3fmcg_s};
const gm_tmpl gm_tpll6jntfkrhtt4 = {2u, gm_tpll6jntfkrhtt4_p, gm_tpll6jntfkrhtt4_i, gm_tpll6jntfkrhtt4_s};
const gm_tmpl gm_tpllbgi055uoiek = {2u, gm_tpllbgi055uoiek_p, gm_tpllbgi055uoiek_i, gm_tpllbgi055uoiek_s};
const gm_tmpl gm_tpllfgb42aufjqd = {1u, gm_tpllfgb42aufjqd_p, gm_tpllfgb42aufjqd_i, gm_tpllfgb42aufjqd_s};
const gm_tmpl gm_tpllo1j5d36u8hp = {3u, gm_tpllo1j5d36u8hp_p, gm_tpllo1j5d36u8hp_i, gm_tpllo1j5d36u8hp_s};
const gm_tmpl gm_tpllsre3itruefn = {2u, gm_tpllsre3itruefn_p, gm_tpllsre3itruefn_i, gm_tpllsre3itruefn_s};
const gm_tmpl gm_tplm0bsttjtt8b0 = {2u, gm_tplm0bsttjtt8b0_p, gm_tplm0bsttjtt8b0_i, gm_tplm0bsttjtt8b0_s};
const gm_tmpl gm_tplm6eva47f6qld = {1u, gm_tplm6eva47f6qld_p, gm_tplm6eva47f6qld_i, gm_tplm6eva47f6qld_s};
const gm_tmpl gm_tplm8s7gnb70j1j = {1u, gm_tplm8s7gnb70j1j_p, gm_tplm8s7gnb70j1j_i, gm_tplm8s7gnb70j1j_s};
const gm_tmpl gm_tplmcmsjqrp0d64 = {1u, gm_tplmcmsjqrp0d64_p, gm_tplmcmsjqrp0d64_i, gm_tplmcmsjqrp0d64_s};
const gm_tmpl gm_tplmdrqv39apuot = {1u, gm_tplmdrqv39apuot_p, gm_tplmdrqv39apuot_i, gm_tplmdrqv39apuot_s};
const gm_tmpl gm_tplmg7sb8gq6o3a = {1u, gm_tplmg7sb8gq6o3a_p, gm_tplmg7sb8gq6o3a_i, gm_tplmg7sb8gq6o3a_s};
const gm_tmpl gm_tplmjmservvuqtp = {2u, gm_tplmjmservvuqtp_p, gm_tplmjmservvuqtp_i, gm_tplmjmservvuqtp_s};
const gm_tmpl gm_tplmn77qas0g7s4 = {1u, gm_tplmn77qas0g7s4_p, gm_tplmn77qas0g7s4_i, gm_tplmn77qas0g7s4_s};
const gm_tmpl gm_tpln4k7ltoriuv9 = {2u, gm_tpln4k7ltoriuv9_p, gm_tpln4k7ltoriuv9_i, gm_tpln4k7ltoriuv9_s};
const gm_tmpl gm_tpln8gtl1e9t7j8 = {1u, gm_tpln8gtl1e9t7j8_p, gm_tpln8gtl1e9t7j8_i, gm_tpln8gtl1e9t7j8_s};
const gm_tmpl gm_tplnb9cl2s2ukch = {1u, gm_tplnb9cl2s2ukch_p, gm_tplnb9cl2s2ukch_i, gm_tplnb9cl2s2ukch_s};
const gm_tmpl gm_tplnbbj7t6ap7ht = {3u, gm_tplnbbj7t6ap7ht_p, gm_tplnbbj7t6ap7ht_i, gm_tplnbbj7t6ap7ht_s};
const gm_tmpl gm_tplneb8585d50a4 = {1u, gm_tplneb8585d50a4_p, gm_tplneb8585d50a4_i, gm_tplneb8585d50a4_s};
const gm_tmpl gm_tplnf26gla7mdtp = {1u, gm_tplnf26gla7mdtp_p, gm_tplnf26gla7mdtp_i, gm_tplnf26gla7mdtp_s};
const gm_tmpl gm_tplnnqg0hvtcqac = {1u, gm_tplnnqg0hvtcqac_p, gm_tplnnqg0hvtcqac_i, gm_tplnnqg0hvtcqac_s};
const gm_tmpl gm_tplnqad0r40bfej = {1u, gm_tplnqad0r40bfej_p, gm_tplnqad0r40bfej_i, gm_tplnqad0r40bfej_s};
const gm_tmpl gm_tplob0n62u6gqqu = {8u, gm_tplob0n62u6gqqu_p, gm_tplob0n62u6gqqu_i, gm_tplob0n62u6gqqu_s};
const gm_tmpl gm_tplolsc5tfmth66 = {4u, gm_tplolsc5tfmth66_p, gm_tplolsc5tfmth66_i, gm_tplolsc5tfmth66_s};
const gm_tmpl gm_tplpfavv7btb1m5 = {2u, gm_tplpfavv7btb1m5_p, gm_tplpfavv7btb1m5_i, gm_tplpfavv7btb1m5_s};
const gm_tmpl gm_tplpisv4chqaruo = {1u, gm_tplpisv4chqaruo_p, gm_tplpisv4chqaruo_i, gm_tplpisv4chqaruo_s};
const gm_tmpl gm_tplpjjba8pqbhe2 = {4u, gm_tplpjjba8pqbhe2_p, gm_tplpjjba8pqbhe2_i, gm_tplpjjba8pqbhe2_s};
const gm_tmpl gm_tplpog54do9oh2a = {2u, gm_tplpog54do9oh2a_p, gm_tplpog54do9oh2a_i, gm_tplpog54do9oh2a_s};
const gm_tmpl gm_tplpvmvg9ce66cu = {1u, gm_tplpvmvg9ce66cu_p, gm_tplpvmvg9ce66cu_i, gm_tplpvmvg9ce66cu_s};
const gm_tmpl gm_tplq54tg5m6aueh = {1u, gm_tplq54tg5m6aueh_p, gm_tplq54tg5m6aueh_i, gm_tplq54tg5m6aueh_s};
const gm_tmpl gm_tplq85e99v067d0 = {1u, gm_tplq85e99v067d0_p, gm_tplq85e99v067d0_i, gm_tplq85e99v067d0_s};
const gm_tmpl gm_tplqc1ev2l2fda9 = {4u, gm_tplqc1ev2l2fda9_p, gm_tplqc1ev2l2fda9_i, gm_tplqc1ev2l2fda9_s};
const gm_tmpl gm_tplqd1jqet3gtu1 = {2u, gm_tplqd1jqet3gtu1_p, gm_tplqd1jqet3gtu1_i, gm_tplqd1jqet3gtu1_s};
const gm_tmpl gm_tplqd2g84l5ne39 = {2u, gm_tplqd2g84l5ne39_p, gm_tplqd2g84l5ne39_i, gm_tplqd2g84l5ne39_s};
const gm_tmpl gm_tplqg9a6t74ffg7 = {2u, gm_tplqg9a6t74ffg7_p, gm_tplqg9a6t74ffg7_i, gm_tplqg9a6t74ffg7_s};
const gm_tmpl gm_tplqhugo4i82obv = {2u, gm_tplqhugo4i82obv_p, gm_tplqhugo4i82obv_i, gm_tplqhugo4i82obv_s};
const gm_tmpl gm_tplqpi0kdavqkt9 = {2u, gm_tplqpi0kdavqkt9_p, gm_tplqpi0kdavqkt9_i, gm_tplqpi0kdavqkt9_s};
const gm_tmpl gm_tplqug1td3hpetg = {2u, gm_tplqug1td3hpetg_p, gm_tplqug1td3hpetg_i, gm_tplqug1td3hpetg_s};
const gm_tmpl gm_tplr7pcqj5621b9 = {3u, gm_tplr7pcqj5621b9_p, gm_tplr7pcqj5621b9_i, gm_tplr7pcqj5621b9_s};
const gm_tmpl gm_tplrcurrnquacuf = {8u, gm_tplrcurrnquacuf_p, gm_tplrcurrnquacuf_i, gm_tplrcurrnquacuf_s};
const gm_tmpl gm_tplrgo7romk0g20 = {1u, gm_tplrgo7romk0g20_p, gm_tplrgo7romk0g20_i, gm_tplrgo7romk0g20_s};
const gm_tmpl gm_tplrq1qj3euarkk = {1u, gm_tplrq1qj3euarkk_p, gm_tplrq1qj3euarkk_i, gm_tplrq1qj3euarkk_s};
const gm_tmpl gm_tpls4bcac20qnq6 = {1u, gm_tpls4bcac20qnq6_p, gm_tpls4bcac20qnq6_i, gm_tpls4bcac20qnq6_s};
const gm_tmpl gm_tpls7kn7htisa6n = {1u, gm_tpls7kn7htisa6n_p, gm_tpls7kn7htisa6n_i, gm_tpls7kn7htisa6n_s};
const gm_tmpl gm_tplsgm949s33v8m = {1u, gm_tplsgm949s33v8m_p, gm_tplsgm949s33v8m_i, gm_tplsgm949s33v8m_s};
const gm_tmpl gm_tplso413blsqnmm = {3u, gm_tplso413blsqnmm_p, gm_tplso413blsqnmm_i, gm_tplso413blsqnmm_s};
const gm_tmpl gm_tplt1555ki49he5 = {1u, gm_tplt1555ki49he5_p, gm_tplt1555ki49he5_i, gm_tplt1555ki49he5_s};
const gm_tmpl gm_tplt1i3tc7bfdhf = {2u, gm_tplt1i3tc7bfdhf_p, gm_tplt1i3tc7bfdhf_i, gm_tplt1i3tc7bfdhf_s};
const gm_tmpl gm_tpltb9h1t5060dp = {2u, gm_tpltb9h1t5060dp_p, gm_tpltb9h1t5060dp_i, gm_tpltb9h1t5060dp_s};
const gm_tmpl gm_tpltpd3ap2ql1ip = {2u, gm_tpltpd3ap2ql1ip_p, gm_tpltpd3ap2ql1ip_i, gm_tpltpd3ap2ql1ip_s};
const gm_tmpl gm_tpltpdi9dr9uccc = {9u, gm_tpltpdi9dr9uccc_p, gm_tpltpdi9dr9uccc_i, gm_tpltpdi9dr9uccc_s};
const gm_tmpl gm_tplts1d4nefj5gf = {2u, gm_tplts1d4nefj5gf_p, gm_tplts1d4nefj5gf_i, gm_tplts1d4nefj5gf_s};
const gm_tmpl gm_tplu1iq79c95f9r = {1u, gm_tplu1iq79c95f9r_p, gm_tplu1iq79c95f9r_i, gm_tplu1iq79c95f9r_s};
const gm_tmpl gm_tplu49icuspir05 = {2u, gm_tplu49icuspir05_p, gm_tplu49icuspir05_i, gm_tplu49icuspir05_s};
const gm_tmpl gm_tplu67atara5p0u = {5u, gm_tplu67atara5p0u_p, gm_tplu67atara5p0u_i, gm_tplu67atara5p0u_s};
const gm_tmpl gm_tplubjng587610o = {3u, gm_tplubjng587610o_p, gm_tplubjng587610o_i, gm_tplubjng587610o_s};
const gm_tmpl gm_tpludt9aee4n14r = {4u, gm_tpludt9aee4n14r_p, gm_tpludt9aee4n14r_i, gm_tpludt9aee4n14r_s};
const gm_tmpl gm_tpluvvj643rir9m = {0u, gm_tpluvvj643rir9m_p, NULL, NULL};
const gm_tmpl gm_tplvm3qupt9dved = {1u, gm_tplvm3qupt9dved_p, gm_tplvm3qupt9dved_i, gm_tplvm3qupt9dved_s};
const gm_tmpl_piece gm_tpl09i91qe7df8d_p[] = {{gm_spffvcegd6os6, 5}, {gm_sgpo1se8uggtq, 17}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl0jj60jomb08c_p[] = {{gm_s5bj0g5l66kjo, 42}, {gm_s8smqaa2ks5mb, 8}, {gm_s5fp4pem84feo, 13}};
const gm_tmpl_piece gm_tpl0nkr24e0pbov_p[] = {{gm_sms4ogdvf6doh, 2}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl0uott3s3afvp_p[] = {{gm_sjm9r4dj90vdb, 12}, {gm_slhllpfip1vpg, 2}, {gm_stuutd7nfq21h, 2}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_sf18e6o1dss49, 5}};
const gm_tmpl_piece gm_tpl0v2pofusugn6_p[] = {{gm_sltjg0sbhbo73, 12}, {gm_s0h9r2boh81d2, 64}};
const gm_tmpl_piece gm_tpl128vde47jcsu_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ss3kdmf5g7qmv, 81}};
const gm_tmpl_piece gm_tpl17l9mok2be4a_p[] = {{gm_s0bpji6inee0r, 18}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl1u24a06iag0n_p[] = {{gm_sgankvlme129s, 2}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl23mh8eh9cef6_p[] = {{gm_smpb9qb8m3meo, 6}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl24akea6083ka_p[] = {{gm_s61oa7qjdgj6d, 56}, {gm_s48mth5kvvbh6, 68}};
const gm_tmpl_piece gm_tpl335dut97l9dl_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sa7g9ebnm90nd, 99}, {gm_snm77g00so1si, 11}, {gm_sopcc4aih66es, 17}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tpl37tn8qet01om_p[] = {{gm_sq74d2mm90j1l, 11}, {gm_suendu2vrbm6r, 7}, {gm_sg47fk1l3ancv, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3ec7hs9olnns_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s4hkvakvlumnl, 33}, {gm_stmau395n74vu, 85}};
const gm_tmpl_piece gm_tpl3fu53qt58qjh_p[] = {{gm_sm8m4kp0f7r62, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3ssq6hkk3qrj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s1u0odc4938o8, 57}};
const gm_tmpl_piece gm_tpl45g4k55r77bt_p[] = {{gm_sape9vso1m5fa, 1}, {gm_s0pi0emdqd3vb, 1}};
const gm_tmpl_piece gm_tpl460itqvve0p4_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s5v77412turdm, 9}};
const gm_tmpl_piece gm_tpl4agmckd5aebn_p[] = {{gm_str5cv7vo3ins, 23}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sjc2du8rt4816, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl4eg9pptom3ij_p[] = {{gm_sjoaauk0ndamd, 15}, {gm_scvb80fgq305s, 10}, {gm_s5m9qimbv7e8k, 2}};
const gm_tmpl_piece gm_tpl4esqdh06rpvt_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s10c6kdop6107, 75}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl4ibp8q7a1cpp_p[] = {{gm_s83uh7m5068c7, 13}, {gm_sqjl5ctt5ah23, 7}, {gm_sgfqei77bsia8, 3}, {gm_smviu3logd6du, 3}, {gm_sqrv3igf39742, 5}};
const gm_tmpl_piece gm_tpl4js09etrrdbl_p[] = {{gm_secrjke11f3ph, 12}, {gm_sbgcf6rjaqh5h, 7}, {gm_sd5vi98jbevdj, 65}, {gm_smigg1aipbdcm, 36}, {gm_sdl79mh8cjas1, 23}, {gm_s2dr5fk8djior, 57}};
const gm_tmpl_piece gm_tpl4slc3so8u8pa_p[] = {{gm_sm55k23067j17, 15}, {gm_ssevkle1ss77c, 12}, {gm_s39mljh669qgl, 1}, {gm_sf6i3pjks8s6u, 20}};
const gm_tmpl_piece gm_tpl5536lp5da6eq_p[] = {{gm_sait90vqr6gam, 32}, {gm_s0b795193rvs2, 6}, {gm_s65dghs61r7cp, 12}, {gm_s0b795193rvs2, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5a7qf3e2brk4_p[] = {{gm_s03c24qg7i06q, 12}, {gm_s7c8ep4trp7bk, 6}, {gm_sg4nlara1m052, 13}, {gm_sv0odl408mcff, 23}};
const gm_tmpl_piece gm_tpl5gi69k0u6g2j_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_sg5gdnrith2i6, 2}, {gm_s1jr736ro7ss3, 3}};
const gm_tmpl_piece gm_tpl5gsbuafad9iq_p[] = {{gm_so71vi5k36o6d, 21}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sqtdrs7a8a9fj, 4}, {gm_sjdmecn43mg7g, 4}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl5ikuibflsuu2_p[] = {{gm_sdtthp48kia81, 4}, {gm_s26crtotu14pn, 2}};
const gm_tmpl_piece gm_tpl5o8dcpa0ctot_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sd1uj6gf5v8qh, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5qkek6smv4rg_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sdi3k3oc2kq9i, 14}};
const gm_tmpl_piece gm_tpl6u21hsinpli4_p[] = {{gm_suketc630ddb9, 60}, {gm_s9kclu2dkmivs, 23}};
const gm_tmpl_piece gm_tpl6uesap599qjt_p[] = {{gm_s8nqtbn86t1qf, 15}, {gm_se04n7tgfgnvh, 5}, {gm_sk754mj3p1el6, 1}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tpl80jqm34ojjrn_p[] = {{gm_s9c2oj94op2h6, 9}, {gm_st6hj8v0h80gt, 5}, {gm_s8abg3vemofr6, 3}, {gm_s4v8j7s5sr5c1, 65}};
const gm_tmpl_piece gm_tpl87um69vt0amn_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_so8cik47e3h2s, 18}, {gm_s9p1knha37i5h, 26}, {gm_sao4mumvadoct, 3}, {gm_s4hv5fsmnuq3r, 14}};
const gm_tmpl_piece gm_tpl8g9lchslmbjf_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s0m0qaokk51g0, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl8ptl55ago227_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sk96ie971jidi, 3}};
const gm_tmpl_piece gm_tpl9cnfdsdh5t3p_p[] = {{gm_sbe61ep7tock5, 4}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9j6430b38k4f_p[] = {{gm_s4oil3epcv041, 2}, {gm_s44hmpi9drj41, 23}, {gm_sh3p0d7e3dc4p, 4}};
const gm_tmpl_piece gm_tpl9rm8d4b25q2c_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_siscc5ella8ma, 3}};
const gm_tmpl_piece gm_tpla1fscog446dv_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpla6rojfclgc54_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s9nc0lk9srfom, 7}};
const gm_tmpl_piece gm_tplae6k9mv0s1dm_p[] = {{gm_s1g69u68g0ra5, 2}, {gm_sn35ih51dmdii, 44}, {gm_sh5k7nstldaeg, 6}};
const gm_tmpl_piece gm_tplb05kqqtmbu7v_p[] = {{gm_sscsdlec4a8vt, 17}, {gm_sd9i4iia5r4dp, 71}, {gm_spnr89edksdqp, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplb1gestv9ofck_p[] = {{gm_slgmqgkioa4u6, 2}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbcublle8ivup_p[] = {{gm_st7fm661apctp, 16}, {gm_sm34bm8ke9n7b, 21}};
const gm_tmpl_piece gm_tplbg97dugo9otc_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sa02hnnbcobh9, 35}};
const gm_tmpl_piece gm_tplbk1k026jl879_p[] = {{gm_shfae2hkjlb47, 14}, {gm_sgc7crh43q9tj, 5}, {gm_s4rr6a2j9pjhb, 34}};
const gm_tmpl_piece gm_tplbp75knfmjbql_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_srd5daqbo6ilc, 57}};
const gm_tmpl_piece gm_tplbtqgdimqhkr1_p[] = {{gm_sdvuu27hpddqp, 10}, {gm_southrlg4k72m, 5}, {gm_sua08g8f9l2h5, 11}};
const gm_tmpl_piece gm_tplc70rik6173ge_p[] = {{gm_sm8tqmj46uffd, 13}, {gm_sg5gdnrith2i6, 2}, {gm_s3347hvco05di, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcds7lgoqlsvc_p[] = {{gm_so9fi6r28770a, 2}, {gm_sbkdguo8k1k9v, 18}, {gm_sg5gdnrith2i6, 2}, {gm_sr2i0hp71qc0v, 5}, {gm_sr7ga013iei9a, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplceqrbdtcd9p5_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3sgbpnnlr6sb, 4}};
const gm_tmpl_piece gm_tplchsi5ghu9772_p[] = {{gm_sa349un8b060v, 18}, {gm_sp4m2sm1j5k9e, 22}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplclks93pirumq_p[] = {{gm_smooaouqmm8dj, 1}, {gm_su981gl4jgjg2, 2}, {gm_s2cuflhqkkuaq, 1}};
const gm_tmpl_piece gm_tplcne9d7171tqp_p[] = {{gm_s4oil3epcv041, 2}, {gm_sme977fiiha9g, 55}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplcsb5vnabjejk_p[] = {{gm_stu0uvs5p21oc, 16}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpld6a9rk5r1ghn_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpld76me7t4lkag_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_svnpflkpvd513, 4}, {gm_sigup1gvr7a13, 4}, {gm_sn8c3ncqbb12q, 7}, {gm_sao4mumvadoct, 3}, {gm_sb2g05uae0a5c, 72}, {gm_sua01pcqp9hid, 28}, {gm_stomts41b7rc3, 4}, {gm_svc4683ihq7oh, 6}};
const gm_tmpl_piece gm_tpldbdicaqsk0c8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sjrrutdn3dhvh, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpldiue2fuur0b4_p[] = {{gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldq0sm30o8mph_p[] = {{gm_s7fpdr39r789h, 14}, {gm_ss738pdss75oa, 8}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tpldrlq7uo0cbrm_p[] = {{gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplds37t0q7le95_p[] = {{gm_somhu4vltiil1, 3}, {gm_sjaapc5hanq0p, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tple34dj6br49e3_p[] = {{gm_sirn08c749sdd, 27}, {gm_s0m0qaokk51g0, 3}, {gm_sonhdjr4nc418, 9}, {gm_s0m0qaokk51g0, 3}, {gm_sj62oio2kg58e, 19}};
const gm_tmpl_piece gm_tpleg5u95laqcd0_p[] = {{gm_ssittsnqegtmd, 15}, {gm_sbkv73ka66bk5, 41}, {gm_st2nn5u1qsdr0, 8}, {gm_skncrb7cb0ivn, 21}};
const gm_tmpl_piece gm_tpleiobdo4rm4hs_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sht5iivcbi64u, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplej21mtlj140h_p[] = {{gm_s7ipvt5onv6ht, 3}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplf28d52hmmd2n_p[] = {{gm_stbrououb87po, 50}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplf3en286s8fa5_p[] = {{gm_smerqm8g793l6, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfqju53pb0vaj_p[] = {{gm_sb26s4qotngkv, 26}, {gm_sn5pv7k63ni4c, 10}};
const gm_tmpl_piece gm_tplfsk62pc25cdb_p[] = {{gm_st547kc8a6rg5, 15}, {gm_s542rn9shphg8, 15}};
const gm_tmpl_piece gm_tplft4ksaprlqfg_p[] = {{gm_shmdne5cle16i, 7}, {gm_sfuqunhihj7cu, 6}};
const gm_tmpl_piece gm_tplg33trjjbevq2_p[] = {{gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplgan4klju39em_p[] = {{gm_s6iln1emufss5, 19}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplgl79fs8kklen_p[] = {{gm_s7pnhdrn5iusl, 52}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplh05i67kfcnal_p[] = {{gm_s6lr92ekld44s, 12}, {gm_s966nqk7bt67q, 18}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplh1blptpemhkl_p[] = {{gm_solbcai20h8gs, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplh2sse9mocm92_p[] = {{gm_s0mtf4em37at6, 28}, {gm_sm9e3sucstgal, 8}, {gm_sg398rgmck67b, 3}};
const gm_tmpl_piece gm_tplh44tsrebev3j_p[] = {{gm_srfcef0kpuv1k, 2}, {gm_s8pn1mi65qe3c, 10}, {gm_sveqamj7c2438, 11}, {gm_slsjbc1d3p61j, 11}, {gm_sji4vvsvb44qu, 18}};
const gm_tmpl_piece gm_tplh6c513o0038j_p[] = {{gm_se055duut4b83, 31}, {gm_s2bp59r6c3pt6, 22}};
const gm_tmpl_piece gm_tplhciekfbsqng7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s756ctefg4er5, 58}};
const gm_tmpl_piece gm_tplhon5g1o0vuqi_p[] = {{gm_sgtpi35uur9ic, 6}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhqn73lii80gt_p[] = {{gm_snh0sl2cdagdn, 12}, {gm_s867pan9gjjlg, 38}};
const gm_tmpl_piece gm_tplhtkhdjclkudk_p[] = {{gm_spg4d1df6jnji, 6}, {gm_sp1cnbsshsv9k, 17}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplidajav2hoc6k_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s2t2dldl583td, 23}, {gm_sp7cdd0n91vli, 7}, {gm_sqtvhnbm32dvp, 22}};
const gm_tmpl_piece gm_tpliiq04jggp7ha_p[] = {{gm_sno4prhi3j67n, 51}, {gm_s6a2r0c9rjsfi, 21}};
const gm_tmpl_piece gm_tplikisll89mgrm_p[] = {{gm_sn2qlgie5sklu, 44}, {gm_siscc5ella8ma, 3}};
const gm_tmpl_piece gm_tplims1qainr636_p[] = {{gm_ssg5cub3gqpc7, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpliucrr7pqi5es_p[] = {{gm_s3a1gf31m3ei6, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplk1keglepka61_p[] = {{gm_s5iqbpk190ist, 13}, {gm_s81l00c48rg4v, 25}, {gm_sbl7p8tv4j986, 16}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplk2nk1v0q7fq6_p[] = {{gm_sfi2ha42r1nr2, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplka0n288r3ccr_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_s3mnje3d1c6qa, 26}};
const gm_tmpl_piece gm_tplkh4k0ikfsmp6_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s9hst152mpfjl, 41}};
const gm_tmpl_piece gm_tplkr4062p8a8bi_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_svnpflkpvd513, 4}, {gm_so3hcc3nm7078, 39}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpll1t63hmppo21_p[] = {{gm_s89fn6dpk70na, 16}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpll3bcqsckmobi_p[] = {{gm_sn88c2jg5b9gv, 3}, {gm_s4h6hphsrrhvo, 13}};
const gm_tmpl_piece gm_tpllcjujjfoc50t_p[] = {{gm_ssr91slt3ah1c, 10}, {gm_sgur19lpnttci, 6}};
const gm_tmpl_piece gm_tpllddo4nlukosd_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sere4egksv3ac, 102}};
const gm_tmpl_piece gm_tplmk3amvcsk2gu_p[] = {{gm_srvl2rg1hpk9a, 15}, {gm_s0n03nrf296lf, 32}, {gm_sdh3pk0b3jsnu, 66}};
const gm_tmpl_piece gm_tpln4i290aeoim9_p[] = {{gm_s6bs3s06kr0hi, 9}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpln54me92nbia5_p[] = {{gm_shmdne5cle16i, 7}, {gm_se502suv2csbm, 4}};
const gm_tmpl_piece gm_tplng9oodjda6bg_p[] = {{gm_s2m4r2316r14d, 10}, {gm_sh8fu37sl1p5b, 8}, {gm_svgk3n4sk1uat, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplni8hldscvkpt_p[] = {{gm_scie7c08n3kes, 145}, {gm_sg5gdnrith2i6, 2}, {gm_sarl3i9jhbaa4, 60}, {gm_s0m0qaokk51g0, 3}, {gm_s1ibrsd5chnot, 20}};
const gm_tmpl_piece gm_tplnko388ar3ptd_p[] = {{gm_sqa5gdfklkjii, 38}, {gm_sjfrmur8rvp24, 33}};
const gm_tmpl_piece gm_tplnrt3ito76b2v_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_svqbt6tnehohi, 13}};
const gm_tmpl_piece gm_tplns4e3al0r331_p[] = {{gm_s8pt0g4bme9og, 29}, {gm_sn5pv7k63ni4c, 10}};
const gm_tmpl_piece gm_tplo9jqsuhc8mto_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_somhu4vltiil1, 3}, {gm_shi7nidbc64qf, 3}, {gm_sh1bhfq1aiqkg, 5}};
const gm_tmpl_piece gm_tploj5r79v5kirr_p[] = {{gm_sjac221bnk353, 7}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplot35igvpc5og_p[] = {{gm_svb0o9boa5j7e, 28}, {gm_sjf1ubv0c0jn1, 37}, {gm_s9236sqnmc8uc, 8}};
const gm_tmpl_piece gm_tplp3l2s17nqpoi_p[] = {{gm_suekibjsm2ees, 33}, {gm_s407iureo3mia, 16}};
const gm_tmpl_piece gm_tplp7r8om0fn81o_p[] = {{gm_sqvmq8s6lkh1c, 97}, {gm_s2q18esn6v4q4, 16}};
const gm_tmpl_piece gm_tplpaq33rl4cnb8_p[] = {{gm_shqseesnqrpjf, 21}, {gm_svgk3n4sk1uat, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpfv6kueslks8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s1lh34nabv9g2, 4}, {gm_s39mljh669qgl, 1}, {gm_s39mljh669qgl, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplpjsmktfrt57b_p[] = {{gm_sif0dkn6qfr02, 22}, {gm_sqtdrs7a8a9fj, 4}, {gm_sjdmecn43mg7g, 4}, {gm_sokol7c4qt12p, 5}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplq0gioeoiukeh_p[] = {{gm_so9fi6r28770a, 2}, {gm_shi7nidbc64qf, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplq73iq4gr17op_p[] = {{gm_sc5r1r2po4512, 5}, {gm_s0116oq3lk1rs, 3}};
const gm_tmpl_piece gm_tplqpi0kdavqkt9_p[] = {{gm_siamquc19uikr, 1}, {gm_sfmna3qgfshki, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplr35nagqnpmad_p[] = {{gm_sitlbs33jqqal, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplr87ajinlifq9_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sp02qqgucmpt7, 2}, {gm_s3p0rbs9hc3lg, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplrd5hip684e7e_p[] = {{gm_s08mr7037nglf, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplru5t7oahrjah_p[] = {{gm_s1vtc1o6iel66, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplruf3ms5lqgst_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s8jclq8b6mi27, 16}};
const gm_tmpl_piece gm_tpls19nuda8st36_p[] = {{gm_s16mf4cvajh59, 12}, {gm_sgosg5fctcl72, 16}};
const gm_tmpl_piece gm_tpls5b11sf5gq9o_p[] = {{gm_s1tdqlhdsnu5l, 13}, {gm_snccvgkvg2rbv, 65}};
const gm_tmpl_piece gm_tpls5kpq7mskrde_p[] = {{gm_sc0brfbvonphe, 63}, {gm_sfm035nfvvou3, 28}};
const gm_tmpl_piece gm_tpls6dj3unub5ff_p[] = {{gm_snekrjln06tfl, 13}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsdvt6aocmtuo_p[] = {{gm_spp0f644is6jb, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsfvmvc84j85p_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s0m0qaokk51g0, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplshk2l4vr6fa3_p[] = {{gm_skk0hh6be703h, 19}, {gm_smlifs2umbvsq, 7}, {gm_sq800qhfmpfk7, 38}};
const gm_tmpl_piece gm_tplsil8jb9ng0ao_p[] = {{gm_s7ucknluds45h, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsl1s2bnhtmnn_p[] = {{gm_sj2b1u1jl8sml, 24}, {gm_s0tcmdi0f1hme, 45}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplsnmu9a7htqov_p[] = {{gm_skbd3tdpfkbk5, 23}, {gm_ssq1no648r8mj, 62}};
const gm_tmpl_piece gm_tplsvdv91ohcdg6_p[] = {{gm_sdtjos7av9cn7, 21}, {gm_stdvq0tcga0vp, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt2babpet96ij_p[] = {{gm_s0ek1hibl01t2, 46}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpltag76st48j6c_p[] = {{gm_s4oil3epcv041, 2}, {gm_s33h2lce46bnm, 8}, {gm_simh6hd7oitki, 21}};
const gm_tmpl_piece gm_tpltc1l980uvcep_p[] = {{gm_s7qcnd652ae6d, 24}, {gm_s5ivi0sts5foi, 8}, {gm_sg398rgmck67b, 3}};
const gm_tmpl_piece gm_tpltc341vi3mg7c_p[] = {{gm_sif9movmkfkm2, 16}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpltgqv8dvi81j3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sm8koj69v1cfv, 4}, {gm_stuutd7nfq21h, 2}};
const gm_tmpl_piece gm_tpltnai7di796d8_p[] = {{gm_sh1mtg7vgtsom, 10}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplu4465vjgoqre_p[] = {{gm_spu32ed945op3, 48}, {gm_s3m769if3iik9, 31}};
const gm_tmpl_piece gm_tplu65jn8nvmavg_p[] = {{gm_s0886ibkvne07, 51}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpludgprff7jihr_p[] = {{gm_s8krdq6a1r5nt, 52}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplui184heavke2_p[] = {{gm_sta91ot91ebrb, 10}, {gm_s9j65lfldjn8j, 19}};
const gm_tmpl_piece gm_tplvajlmotjd2qr_p[] = {{gm_s27tupsc0esm0, 16}, {gm_stdh0kbfgj33k, 8}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplvbcfr0k6nmhv_p[] = {{gm_skr4l871ttakp, 12}, {gm_s34sbia23trj3, 2}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tplvftnuchaenfj_p[] = {{gm_s3kumt3nslbnp, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvn75kjrvm9sc_p[] = {{gm_spffvcegd6os6, 5}, {gm_sgpo1se8uggtq, 17}, {gm_sg5gdnrith2i6, 2}, {gm_s0m0qaokk51g0, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplvtbp1lqj0h61_p[] = {{gm_s6oom4f88nlt6, 26}, {gm_sa2qid34u7vod, 38}};
const gm_type gm_ty6groq37ram = {.size = 8, .align = 8, .kind = GM_K_INT, .bits = 64, .is_signed = false};
const gm_type gm_ty6groq37ram;
const gm_type gm_tyasplg81cl8 = {.size = 1, .align = 1, .name = "LaneOp", .kind = GM_K_UNION, .nvariants = 6, .variants = gm_tyasplg81cl8_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tyasplg81cl8;
const gm_type gm_tykmtkqcnt4t = {.size = 16, .align = 8, .name = "ParseError", .kind = GM_K_UNION, .nvariants = 1, .variants = gm_tykmtkqcnt4t_v, .tag_offset = 0, .payload_offset = 8, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tykmtkqcnt4t;
const gm_type gm_tysqt22rph28 = {.size = 8, .align = 8, .kind = GM_K_INT, .bits = 64, .is_signed = true};
const gm_type gm_tysqt22rph28;
const uint32_t gm_tpl083ga8282tol_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0nkr24e0pbov_i[] = {0u};
const uint32_t gm_tpl0o80ilivc5vg_i[] = {0u, 1u};
const uint32_t gm_tpl0vock46lp3ec_i[] = {0u, 1u};
const uint32_t gm_tpl19m2mv1u5l7n_i[] = {0u};
const uint32_t gm_tpl1nu6rmh8q2pa_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl1qq6rf1tb5ds_i[] = {0u};
const uint32_t gm_tpl1u3j3qlmtjj2_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl2btkd0vtln0o_i[] = {0u};
const uint32_t gm_tpl2elhnsa5eket_i[] = {0u};
const uint32_t gm_tpl37q9cimrglbm_i[] = {0u, 1u};
const uint32_t gm_tpl3b00264af9oi_i[] = {0u};
const uint32_t gm_tpl3q3m44l3pqqn_i[] = {0u, 1u};
const uint32_t gm_tpl3svm07kenben_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl444untmuvpno_i[] = {0u};
const uint32_t gm_tpl46q9qc00shi4_i[] = {0u};
const uint32_t gm_tpl48l20a2sm5r0_i[] = {0u};
const uint32_t gm_tpl4dkmnviaa508_i[] = {0u, 1u};
const uint32_t gm_tpl4iu2nfn1okgb_i[] = {0u, 1u};
const uint32_t gm_tpl4kmab8oiki17_i[] = {0u};
const uint32_t gm_tpl4mhnbmvg0r80_i[] = {0u};
const uint32_t gm_tpl4n3cnfr6vo96_i[] = {0u};
const uint32_t gm_tpl56vg2jjplgvg_i[] = {0u};
const uint32_t gm_tpl5fsj55qp5br4_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tpl5g0hj2vn6uah_i[] = {0u, 1u};
const uint32_t gm_tpl642cf7k81lop_i[] = {0u};
const uint32_t gm_tpl6bjoajp2fh2n_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpl6gmot6d7lh6n_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6md5hu7rmp82_i[] = {0u};
const uint32_t gm_tpl6salfcvi63n2_i[] = {0u, 1u};
const uint32_t gm_tpl7b2kb2ainpff_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl7jau285qbbrq_i[] = {0u, 1u};
const uint32_t gm_tpl84s3o9ou695u_i[] = {0u};
const uint32_t gm_tpl8g9lchslmbjf_i[] = {0u, 1u};
const uint32_t gm_tpl8nqn0hncnfd4_i[] = {0u, 1u};
const uint32_t gm_tpl8nvimfep33sn_i[] = {0u, 1u};
const uint32_t gm_tpl8pvdc7qbgge6_i[] = {0u};
const uint32_t gm_tpl8q4oglbimjm0_i[] = {0u};
const uint32_t gm_tpl9dqq7pjdmqnl_i[] = {0u};
const uint32_t gm_tpl9iaqf5bbsv8o_i[] = {0u};
const uint32_t gm_tplae6k9mv0s1dm_i[] = {0u, 1u};
const uint32_t gm_tplb2gsdj8iioqj_i[] = {0u, 1u};
const uint32_t gm_tplbj3gvifc61li_i[] = {0u};
const uint32_t gm_tplbnm8984s77af_i[] = {0u};
const uint32_t gm_tplbuqsocd18odl_i[] = {0u};
const uint32_t gm_tplbvvstq0buplr_i[] = {0u};
const uint32_t gm_tplcbc0rm8gc6d9_i[] = {0u};
const uint32_t gm_tplccs2j0kgin1q_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplcef5l6cvp5lt_i[] = {0u, 1u};
const uint32_t gm_tplcnvlhj00qs0h_i[] = {0u};
const uint32_t gm_tplcs33nfcb37s3_i[] = {0u, 1u};
const uint32_t gm_tpld611fjclu2tb_i[] = {0u, 1u};
const uint32_t gm_tpldbdicaqsk0c8_i[] = {0u, 1u};
const uint32_t gm_tpldq0sm30o8mph_i[] = {0u, 1u};
const uint32_t gm_tple7msnncsq0hr_i[] = {0u, 1u, 2u};
const uint32_t gm_tplebqthjijvqt0_i[] = {0u, 1u};
const uint32_t gm_tplep2l66hmuvrc_i[] = {0u, 1u, 2u};
const uint32_t gm_tplett0du8rhujl_i[] = {0u, 1u};
const uint32_t gm_tplf1r4lr6ofdql_i[] = {0u, 1u};
const uint32_t gm_tplf48rihumtlpr_i[] = {0u, 1u, 2u};
const uint32_t gm_tplf96v1giopohr_i[] = {0u};
const uint32_t gm_tplf9crpl3nv17l_i[] = {0u};
const uint32_t gm_tplfc5euhhi8t98_i[] = {0u};
const uint32_t gm_tplfe6giveqr9e1_i[] = {0u};
const uint32_t gm_tplfjobpnodgc6e_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplfkugp8hqqhvu_i[] = {0u, 1u, 2u};
const uint32_t gm_tplfmqnc0q3nc41_i[] = {0u, 1u, 2u};
const uint32_t gm_tplfr6nl2m52h19_i[] = {0u};
const uint32_t gm_tplfvv1qe6os0le_i[] = {0u};
const uint32_t gm_tplg45fl0f0qtll_i[] = {0u};
const uint32_t gm_tplg4k0uitmfhf0_i[] = {0u, 1u};
const uint32_t gm_tplg9fiebfrg07k_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplhen8m8tu01kk_i[] = {0u, 1u};
const uint32_t gm_tplhu5cefj26aau_i[] = {0u};
const uint32_t gm_tpli0v9k7mac3tj_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplio7v2odie8p1_i[] = {0u, 1u};
const uint32_t gm_tplivckk5jvcluc_i[] = {0u};
const uint32_t gm_tplj2nt5hsf4u73_i[] = {0u};
const uint32_t gm_tplk1dctbs79mmk_i[] = {0u, 1u, 2u};
const uint32_t gm_tplk51k04l6756s_i[] = {0u};
const uint32_t gm_tplkaran1m5lpqm_i[] = {0u, 1u};
const uint32_t gm_tpll1g8iua2gpdb_i[] = {0u, 1u};
const uint32_t gm_tpll1ot8bjie65s_i[] = {0u};
const uint32_t gm_tpll6udkhd3c609_i[] = {0u};
const uint32_t gm_tpll7e7l256ra8m_i[] = {0u};
const uint32_t gm_tpllbu1ke0v3v7a_i[] = {0u, 1u};
const uint32_t gm_tpllddo4nlukosd_i[] = {0u};
const uint32_t gm_tpllg65m2i6jvjk_i[] = {0u, 1u};
const uint32_t gm_tplloue1uueuiig_i[] = {0u};
const uint32_t gm_tplm9t4pej720h2_i[] = {0u, 1u, 2u};
const uint32_t gm_tplmjmservvuqtp_i[] = {0u, 1u};
const uint32_t gm_tplmsd0sfgf2v66_i[] = {0u, 1u};
const uint32_t gm_tpln4t9g9do4qg7_i[] = {0u, 1u};
const uint32_t gm_tplneoolql7n1n7_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplnj652dueebni_i[] = {0u, 1u};
const uint32_t gm_tplnr9pmjldkl35_i[] = {0u, 1u};
const uint32_t gm_tplo4cs7gli8ts2_i[] = {0u, 1u, 2u};
const uint32_t gm_tplo86vjskljqn2_i[] = {0u, 1u, 2u};
const uint32_t gm_tploj8vgi84m11i_i[] = {0u};
const uint32_t gm_tplokvovhsdbec1_i[] = {0u};
const uint32_t gm_tplos5garngkrde_i[] = {0u, 1u};
const uint32_t gm_tplp72dgv8cvduk_i[] = {0u, 1u, 2u};
const uint32_t gm_tplpa2ap60lqeo8_i[] = {0u, 1u};
const uint32_t gm_tplpdqokb3gljs2_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplph8v0nbmofpg_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplr5guiqmg1mn9_i[] = {0u, 1u, 2u};
const uint32_t gm_tplrgrenp48d2mr_i[] = {0u};
const uint32_t gm_tplrqgv2l0evbdg_i[] = {0u, 1u};
const uint32_t gm_tplrtd64pk59l9s_i[] = {0u, 1u, 2u};
const uint32_t gm_tplsb492k540eai_i[] = {0u};
const uint32_t gm_tplsdvt6aocmtuo_i[] = {0u};
const uint32_t gm_tplseoa473k1gbu_i[] = {0u};
const uint32_t gm_tplsgm949s33v8m_i[] = {0u};
const uint32_t gm_tplsjsgtuerrig2_i[] = {0u, 1u, 2u};
const uint32_t gm_tplsrmv18emggok_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplstvathjp5opl_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplt1qet9kkgdjv_i[] = {0u, 1u, 2u};
const uint32_t gm_tplt5jbb3iqgb9i_i[] = {0u, 1u};
const uint32_t gm_tpltag76st48j6c_i[] = {0u, 1u};
const uint32_t gm_tpltbjeg9j1cop1_i[] = {0u, 1u, 2u};
const uint32_t gm_tpltgqv8dvi81j3_i[] = {0u, 1u};
const uint32_t gm_tplu0ijdfgp8vs3_i[] = {0u};
const uint32_t gm_tplu1iq79c95f9r_i[] = {0u};
const uint32_t gm_tplubjng587610o_i[] = {0u, 1u, 2u};
const uint32_t gm_tplueje3nombrfc_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplufdr5r98ll05_i[] = {0u, 1u};
const uint32_t gm_tplui184heavke2_i[] = {0u};
const uint32_t gm_tpluoji9akrnj9c_i[] = {0u, 1u, 2u};
const uint32_t gm_tplvdf3kbq8rjbi_i[] = {0u, 1u};
const uint32_t gm_tplveaglbhvc5ls_i[] = {0u};
const uint32_t gm_tplvsi2nj3fl777_i[] = {0u, 1u};
const uint8_t gm_c010t14t24f[17] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,101,120,116,101,110,115,105,111,110};
const uint8_t gm_c01islu35ha[7] __attribute__((aligned(1))) = {83,116,114,117,99,116,115};
const uint8_t gm_c0ddi5g0pl4[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,108,111,97,100};
const uint8_t gm_c0do3l8akum[8] __attribute__((aligned(1))) = {118,97,114,105,97,98,108,101};
const uint8_t gm_c16jhtmr7g0[3] __attribute__((aligned(1))) = {9,10,11};
const uint8_t gm_c19umjpmhmi[12] __attribute__((aligned(1))) = {105,110,100,101,120,95,111,102,95,112,116,114};
const uint8_t gm_c1hrtm4f1jg[13] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,108,101,110,100};
const uint8_t gm_c1porvbiqi6[195] __attribute__((aligned(1))) = {119,105,116,104,32,45,45,98,97,99,107,101,110,100,61,105,110,116,101,114,112,58,32,108,101,116,32,60,110,62,32,99,104,111,111,115,101,32,119,104,101,110,32,116,104,114,101,97,100,115,32,115,119,105,116,99,104,32,97,110,100,32,119,104,105,99,104,10,114,117,110,115,32,110,101,120,116,44,32,99,117,116,32,114,101,97,100,115,32,97,110,100,32,119,114,105,116,101,115,32,115,104,111,114,116,32,97,110,100,32,119,97,107,101,32,102,117,116,101,120,32,119,97,105,116,101,114,115,32,101,97,114,108,121,44,10,116,111,32,102,105,110,100,32,99,111,100,101,32,116,104,97,116,32,100,101,112,101,110,100,115,32,111,110,32,111,110,101,32,115,99,104,101,100,117,108,101,32,111,114,32,111,110,32,119,104,111,108,101,32,114,101,97,100,115};
const uint8_t gm_c21ua5ort2c[320] __attribute__((aligned(4))) = {20,102,0,0,0,56,192,78,21,102,0,0,0,120,192,78,219,102,0,0,0,28,32,78,235,102,0,0,0,28,160,78,239,102,0,0,0,28,32,110,248,102,0,0,0,132,32,110,249,102,0,0,0,132,96,110,250,102,0,0,0,132,160,110,251,102,0,0,0,132,224,110,252,102,0,0,0,132,32,78,253,102,0,0,0,132,96,78,254,102,0,0,0,132,160,78,212,102,0,0,0,132,224,78,213,102,0,0,0,156,96,78,64,102,0,0,0,156,160,78,217,102,0,0,0,44,96,110,218,102,0,0,0,108,32,110,222,102,0,0,0,100,32,110,234,102,0,0,0,108,96,78,238,102,0,0,0,100,96,78,116,102,0,0,0,140,32,110,117,102,0,0,0,140,96,110,118,102,0,0,0,140,160,110,100,102,0,0,0,52,32,78,101,102,0,0,0,52,96,78,102,102,0,0,0,52,160,78,96,102,0,0,0,56,0,78,97,102,0,0,0,56,64,78,98,102,0,0,0,56,128,78,104,102,0,0,0,120,0,78,105,102,0,0,0,120,64,78,106,102,0,0,0,120,128,78,88,0,0,0,0,212,32,78,88,102,0,0,0,212,96,78,92,0,0,0,0,212,160,78,92,102,0,0,0,212,224,78,89,0,0,0,0,220,32,110,89,102,0,0,0,220,96,110,94,0,0,0,0,252,32,110,94,102,0,0,0,252,96,110};
const uint8_t gm_c264f0qs8io[11] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,109,97,105,110};
const uint8_t gm_c2q7tqdkj1b[11] __attribute__((aligned(1))) = {103,109,95,115,118,105,101,119,95,97,116};
const uint8_t gm_c2u9eibq8r6[16] __attribute__((aligned(16))) = {32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32};
const uint8_t gm_c3ainqjenmj[14] __attribute__((aligned(1))) = {103,109,95,111,118,101,114,102,108,111,119,105,110,103};
const uint8_t gm_c3drlshk5rc[15] __attribute__((aligned(1))) = {103,109,95,102,115,95,99,97,110,111,110,105,99,97,108};
const uint8_t gm_c3tda66lp1g[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,101,120,112,111,115,101};
const uint8_t gm_c4lg3tqgson[10] __attribute__((aligned(1))) = {116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_c4nirk94p0t[6] __attribute__((aligned(1))) = {105,105,105,105,105,58};
const uint8_t gm_c5cogsf50vi[7] __attribute__((aligned(1))) = {105,105,105,105,105,105,58};
const uint8_t gm_c5v8no5fc62[2] __attribute__((aligned(1))) = {105,58};
const uint8_t gm_c6813sc43us[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116,115,95,101,110,100};
const uint8_t gm_c68irsk04ae[13] __attribute__((aligned(1))) = {103,109,95,99,104,95,97,108,105,103,110,101,100};
const uint8_t gm_c69khji5tbg[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,114,97,112,95,117,97,102};
const uint8_t gm_c6u2sqpstrr[12] __attribute__((aligned(1))) = {103,109,95,99,104,95,104,105,100,100,101,110};
const uint8_t gm_c6vt1eiun0b[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,107,105,108,108};
const uint8_t gm_c7819e3q58l[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,105,110,100,101,120};
const uint8_t gm_c7c79b023ph[18] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,108,105,103,104,116,95,99,108,101,97,114};
const uint8_t gm_c7p4meqi7ks[41] __attribute__((aligned(1))) = {96,101,108,115,101,32,123,32,105,102,32,226,128,166,32,125,96,44,32,119,104,105,99,104,32,105,115,32,96,101,108,115,101,32,105,102,32,226,128,166,96};
const uint8_t gm_c7s7ihkh2sc[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,111,110,108,105,110,101};
const uint8_t gm_c8ki2tjrrgn[14] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,115,112,97,114,101};
const uint8_t gm_c9q8ttc5mna[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,97,108,95,99,108,101,97,114,95,99,97,112,115};
const uint8_t gm_c9u9j58cjg2[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,101,99,107,95,111,117,116};
const uint8_t gm_c9vtlq5nq7n[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,95,99,117,114,114,101,110,116};
const uint8_t gm_ca670t619tg_2[1] __attribute__((aligned(1))) = {11};
const uint8_t gm_caefpmpmgmm[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,101,103,95,116,108,115};
const uint8_t gm_cb03c1ad5oh[1] __attribute__((aligned(1))) = {110};
const uint8_t gm_cb82bnbqkrv[10] __attribute__((aligned(1))) = {3,8,58,15,59,15,2,24,73,19};
const uint8_t gm_cbata63g83q[3] __attribute__((aligned(1))) = {112,117,98};
const uint8_t gm_cbci9h62d87[8] __attribute__((aligned(1))) = {68,105,114,69,110,116,114,121};
const uint8_t gm_cbl863mvqt1[3] __attribute__((aligned(1))) = {99,97,110};
const uint8_t gm_cbr6nfilhfs[8] __attribute__((aligned(1))) = {108,105,98,45,100,105,114,115};
const uint8_t gm_cbrd7qaam49[11] __attribute__((aligned(1))) = {117,112,112,101,114,95,98,111,117,110,100};
const uint8_t gm_cbsebiq1p67[5] __attribute__((aligned(1))) = {98,117,105,108,100};
const uint8_t gm_cc1iltmfemi[15] __attribute__((aligned(1))) = {103,109,95,110,111,116,101,95,102,97,105,108,117,114,101};
const uint8_t gm_cc3u1rvem4m[4] __attribute__((aligned(1))) = {100,100,58,100};
const uint8_t gm_ccju38ilqnu[6] __attribute__((aligned(1))) = {105,105,105,105,105,58};
const uint8_t gm_ccs2od9vgvc[92] __attribute__((aligned(1))) = {99,111,117,110,116,32,116,104,101,32,108,105,110,101,115,32,111,102,32,116,104,101,32,112,97,99,107,97,103,101,32,116,104,97,116,32,116,104,101,32,116,101,115,116,115,32,114,117,110,59,32,112,114,105,110,116,10,97,32,116,97,98,108,101,44,32,97,110,100,32,119,105,116,104,32,60,102,105,108,101,62,32,119,114,105,116,101,32,76,67,79,86};
const uint8_t gm_cd2sjgica1b[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,115,95,102,114,101,101};
const uint8_t gm_cd85grtbm3j[14] __attribute__((aligned(1))) = {103,109,95,115,118,105,101,119,95,115,108,105,99,101};
const uint8_t gm_cddttd9did1[11] __attribute__((aligned(1))) = {103,109,95,115,105,116,101,95,115,116,114};
const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_ceclao5kgu9[14] __attribute__((aligned(1))) = {103,109,95,99,97,110,99,101,108,95,99,111,110,116};
const uint8_t gm_cee7d410l6g[12] __attribute__((aligned(1))) = {117,110,117,115,101,100,45,108,97,98,101,108};
const uint8_t gm_ceeb6g1h1gk[12] __attribute__((aligned(1))) = {109,117,116,97,116,101,100,45,99,111,112,121};
const uint8_t gm_cei9u1ugk56[8] __attribute__((aligned(1))) = {105,105,105,105,108,105,58,105};
const uint8_t gm_ceioj7d3509[2] __attribute__((aligned(1))) = {100,111};
const uint8_t gm_cel0duaak22[61] __attribute__((aligned(1))) = {95,95,114,101,112,108,95,116,121,112,101,32,58,58,32,102,110,40,84,58,32,116,121,112,101,44,32,118,58,32,84,41,32,45,62,32,115,116,114,105,110,103,32,61,62,32,64,116,121,112,101,95,110,97,109,101,40,84,41,10,10};
const uint8_t gm_cerr265i7p8[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cet825h9hds[3] __attribute__((aligned(1))) = {105,105,58};
const uint8_t gm_cf029ssb0mp[14] __attribute__((aligned(1))) = {103,109,95,99,116,108,95,112,101,114,102,111,114,109};
const uint8_t gm_cffvn27h3lg[16] __attribute__((aligned(1))) = {103,109,95,101,114,114,100,101,102,101,114,95,114,117,110,115};
const uint8_t gm_cftccdhogk8[11] __attribute__((aligned(1))) = {103,109,95,97,116,97,103,95,99,97,112};
const uint8_t gm_cfvcca8ruj1[6] __attribute__((aligned(1))) = {105,105,105,105,58,105};
const uint8_t gm_cgfibmbf962[3] __attribute__((aligned(1))) = {83,121,115};
const uint8_t gm_cgmp0va57g3[5] __attribute__((aligned(1))) = {45,45,97,108,108};
const uint8_t gm_cgtp1rnh19l[7] __attribute__((aligned(1))) = {103,109,95,97,114,103,115};
const uint8_t gm_ch2tv6khdi5[13] __attribute__((aligned(1))) = {103,109,95,99,104,95,114,101,103,105,111,110,115};
const uint8_t gm_ch92utta9bv[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_chha0770svm[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,103,105,118,101,95,105,100,120,115};
const uint8_t gm_chsleolm0d9[15] __attribute__((aligned(1))) = {103,109,95,97,116,111,109,105,99,95,101,110,116,101,114};
const uint8_t gm_ci303fjl6q3[10] __attribute__((aligned(1))) = {117,116,102,56,95,118,97,108,105,100};
const uint8_t gm_cickc92n19b[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,101,99,107,95,119};
const uint8_t gm_cj54d91346t[2] __attribute__((aligned(1))) = {105,102};
const uint8_t gm_cjgs9qd5v6k[5] __attribute__((aligned(1))) = {105,105,105,58,105};
const uint8_t gm_ckouco586cc[14] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,107,101,121,101,100};
const uint8_t gm_cmj4te5hjvj[13] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,104,101,97,112};
const uint8_t gm_cmn34an81kn[16] __attribute__((aligned(4))) = {255,255,255,255,255,255,255,255,0,0,0,0,0,0,0,0};
const uint8_t gm_cmtghg3p0tb[12] __attribute__((aligned(1))) = {103,109,95,114,116,95,115,119,105,116,99,104};
const uint8_t gm_cn1t5riok43[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,97,114,107};
const uint8_t gm_cn272phb9hm[17] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,108,111,99,97,108,95,112,111,114,116};
const uint8_t gm_cn4fr0bemic[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,111,95,99};
const uint8_t gm_cn70ctm390k[13] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,112,114,105,110,116};
const uint8_t gm_cni0u9hoiuk[3] __attribute__((aligned(1))) = {105,105,58};
const uint8_t gm_cnndpq19cjm[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,106,111,105,110};
const uint8_t gm_co0cbjfonfv[16] __attribute__((aligned(1))) = {103,109,95,102,115,95,114,101,109,111,118,101,95,100,105,114};
const uint8_t gm_co7i3rf4i67[14] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,114,101,108,105,101,102};
const uint8_t gm_cogdbob2e97[5] __attribute__((aligned(1))) = {83,116,100,105,111};
const uint8_t gm_com4t85th4l[21] __attribute__((aligned(1))) = {112,97,99,107,97,103,101,32,109,111,100,117,108,101,32,105,109,112,111,114,116};
const uint8_t gm_cp3vdr1lhrm[3] __attribute__((aligned(1))) = {114,101,116};
const uint8_t gm_cpdomj1c29b[13] __attribute__((aligned(1))) = {117,110,115,105,103,110,101,100,32,117,105,110,116};
const uint8_t gm_cpi9n8ms3ie[4] __attribute__((aligned(1))) = {101,108,115,101};
const uint8_t gm_cq5tmp9hkoj[26] __attribute__((aligned(1))) = {101,120,99,101,112,116,105,111,110,32,116,114,97,112,32,112,97,110,105,99,32,97,98,111,114,116};
const uint8_t gm_cqkanjom3vt[11] __attribute__((aligned(1))) = {103,109,95,115,104,97,50,53,54,95,107};
const uint8_t gm_cqlde1925ht[8] __attribute__((aligned(1))) = {45,45,108,111,99,107,101,100};
const uint8_t gm_cqn2mciirkb[9] __attribute__((aligned(1))) = {103,109,95,115,101,99,111,110,100};
const uint8_t gm_cqnhs2dhso0[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,102,105,110,100};
const uint8_t gm_cquh14scu4k[9] __attribute__((aligned(1))) = {103,109,95,100,105,103,105,116,115};
const uint8_t gm_cr07ni2frod[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,101,116,105,114,101,100};
const uint8_t gm_crr0lcslqi7[7] __attribute__((aligned(1))) = {103,101,116,95,112,116,114};
const uint8_t gm_csldcr3pgm3[3] __attribute__((aligned(1))) = {108,58,100};
const uint8_t gm_cslsq4l73kp[3] __attribute__((aligned(1))) = {105,58,108};
const uint8_t gm_csqft97s62s[11] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,97,114,103};
const uint8_t gm_ct04sva93t7[1358] __attribute__((aligned(1))) = {10,101,110,118,105,114,111,110,109,101,110,116,58,10,32,32,71,65,77,77,65,95,83,84,68,32,32,32,32,32,32,116,104,101,32,115,116,97,110,100,97,114,100,32,108,105,98,114,97,114,121,32,40,100,101,102,97,117,108,116,58,32,108,105,98,47,103,97,109,109,97,47,115,116,100,32,110,101,120,116,32,116,111,32,98,105,110,47,44,32,111,114,32,108,105,98,47,115,116,100,32,111,102,32,116,104,101,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,99,104,101,99,107,111,117,116,32,97,32,99,111,109,112,105,108,101,114,32,98,117,105,108,116,32,105,110,32,116,97,114,103,101,116,47,60,100,105,114,62,47,32,105,115,32,105,110,41,10,32,32,71,65,77,77,65,95,67,79,82,69,32,32,32,32,32,116,104,101,32,99,111,114,101,32,108,105,98,114,97,114,121,32,40,100,101,102,97,117,108,116,58,32,99,111,114,101,32,110,101,120,116,32,116,111,32,116,104,101,32,115,116,97,110,100,97,114,100,32,108,105,98,114,97,114,121,41,10,32,32,71,65,77,77,65,95,82,85,78,84,73,77,69,32,32,116,104,101,32,114,117,110,116,105,109,101,39,115,32,67,32,115,111,117,114,99,101,115,32,40,100,101,102,97,117,108,116,58,32,114,117,110,116,105,109,101,32,110,101,120,116,32,116,111,32,116,104,101,32,115,116,97,110,100,97,114,100,32,108,105,98,114,97,114,121,44,32,111,114,32,105,110,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,116,104,101,32,99,104,101,99,107,111,117,116,41,10,32,32,67,67,32,32,32,32,32,32,32,32,32,32,32,32,32,116,104,101,32,67,32,99,111,109,112,105,108,101,114,32,119,105,116,104,32,105,116,115,32,97,114,103,117,109,101,110,116,115,32,40,100,101,102,97,117,108,116,58,32,99,99,59,32,99,108,97,110,103,44,32,105,102,32,102,111,117,110,100,44,32,102,111,114,32,98,117,105,108,100,115,32,111,116,104,101,114,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,116,104,97,110,32,100,101,98,117,103,32,111,110,101,115,41,10,32,32,67,70,76,65,71,83,32,32,32,32,32,32,32,32,32,102,108,97,103,115,32,102,111,114,32,101,118,101,114,121,32,67,32,99,111,109,112,105,108,101,44,32,76,68,70,76,65,71,83,32,102,108,97,103,115,32,102,111,114,32,116,104,101,32,108,105,110,107,32,40,97,102,116,101,114,32,116,104,111,115,101,32,111,102,32,103,97,109,109,97,46,116,111,109,108,41,10,32,32,71,65,77,77,65,95,67,65,67,72,69,95,68,73,82,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,116,104,101,32,99,97,99,104,101,32,111,102,32,112,97,99,107,97,103,101,115,32,97,110,100,32,98,117,105,108,100,115,32,40,100,101,102,97,117,108,116,58,32,116,104,101,32,117,115,101,114,39,115,32,99,97,99,104,101,32,100,105,114,101,99,116,111,114,121,59,32,101,109,112,116,121,32,116,117,114,110,115,32,105,116,32,111,102,102,41,10,32,32,71,65,77,77,65,95,67,95,85,78,73,84,83,32,32,116,104,101,32,110,117,109,98,101,114,32,111,102,32,67,32,117,110,105,116,115,32,111,102,32,97,32,68,101,98,117,103,32,98,117,105,108,100,32,40,100,101,102,97,117,108,116,58,32,98,121,32,115,105,122,101,32,97,110,100,32,112,114,111,99,101,115,115,111,114,115,41,10,32,32,71,65,77,77,65,95,85,78,73,84,95,79,66,74,69,67,84,83,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,97,32,100,105,114,101,99,116,111,114,121,32,111,102,32,111,98,106,101,99,116,115,32,99,111,109,112,105,108,101,100,32,97,104,101,97,100,32,102,111,114,32,116,104,101,32,67,32,117,110,105,116,115,32,111,102,32,97,32,98,117,105,108,100,10,32,32,71,65,77,77,65,95,75,69,69,80,95,67,72,69,67,75,83,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,105,102,32,115,101,116,44,32,107,101,101,112,32,101,118,101,114,121,32,98,111,117,110,100,115,32,97,110,100,32,115,108,105,99,105,110,103,32,99,104,101,99,107,32,116,104,97,116,32,99,111,109,112,97,114,105,115,111,110,115,32,112,114,111,118,101,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,117,110,110,101,101,100,101,100,32,40,102,111,114,32,116,101,115,116,105,110,103,32,116,104,101,32,99,111,109,112,105,108,101,114,41,10,32,32,71,65,77,77,65,95,82,85,78,78,69,82,32,32,32,116,104,101,32,112,114,111,103,114,97,109,32,116,104,97,116,32,114,117,110,115,32,116,104,101,32,101,120,101,99,117,116,97,98,108,101,115,32,111,102,32,97,110,111,116,104,101,114,32,116,97,114,103,101,116,32,40,101,46,103,46,32,113,101,109,117,45,115,51,57,48,120,41,10,32,32,87,65,83,73,95,83,68,75,95,80,65,84,72,32,32,116,104,101,32,87,65,83,73,32,83,68,75,32,40,102,111,114,32,119,97,115,109,51,50,45,119,97,115,105,59,32,105,116,115,32,99,108,97,110,103,32,105,115,32,116,104,101,32,100,101,102,97,117,108,116,32,67,32,99,111,109,112,105,108,101,114,32,116,104,101,114,101,41,10,32,32,87,65,83,77,95,79,80,84,32,32,32,32,32,32,32,116,104,101,32,119,97,115,109,45,111,112,116,32,112,114,111,103,114,97,109,32,40,100,101,102,97,117,108,116,58,32,119,97,115,109,45,111,112,116,41,32,102,111,114,32,112,114,111,103,114,97,109,115,32,116,104,97,116,32,117,115,101,32,102,105,98,101,114,115,10,10};
const uint8_t gm_ct83omg0g7h[12] __attribute__((aligned(1))) = {103,109,95,99,104,95,114,101,103,105,111,110};
const uint8_t gm_ctdos761qhv[24] __attribute__((aligned(1))) = {45,87,110,111,45,102,114,101,101,45,110,111,110,104,101,97,112,45,111,98,106,101,99,116};
const uint8_t gm_ctllhfa9fbt[9] __attribute__((aligned(1))) = {45,45,112,114,111,102,105,108,101};
const uint8_t gm_cu6c7r2uv4n[14] __attribute__((aligned(1))) = {71,73,84,95,67,79,77,77,79,78,95,68,73,82};
const uint8_t gm_cu9rb0mk96g[6] __attribute__((aligned(1))) = {105,109,112,111,114,116};
const uint8_t gm_cuhq1607h6k[8] __attribute__((aligned(1))) = {103,109,95,118,49,54,113,105};
const uint8_t gm_cun229g6qqk[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cvisg4bnu9a[15] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,114,101,108,101,97,115,101};
const uint8_t gm_cvootfto5ct[8] __attribute__((aligned(1))) = {105,105,105,105,105,105,58,105};
const uint8_t gm_s020nnomb61pi[11] = "` (\302\24711.6)";
const uint8_t gm_s039kgqbmm0mv[10] = " escapes ";
const uint8_t gm_s03s7smc9pnp4[8] = "numeric";
const uint8_t gm_s048hmhpmbi7c[8] = "Windows";
const uint8_t gm_s057lt2ftppgt[21] = "comparisons removed ";
const uint8_t gm_s070mdv4o3o2t[28] = "a numeric literal after `-`";
const uint8_t gm_s0814i1l1mghr[13] = "F.fc_l{}.cap";
const uint8_t gm_s0a1ag8clb46q[13] = "    {} w{};\012";
const uint8_t gm_s0cbtht1q1psr[17] = "gm_safe_cstr_len";
const uint8_t gm_s0fim1krogkdi[18] = "</title>\012<style>\012";
const uint8_t gm_s0g6c2mg1vd79[39] = "unexpected end of input while parsing ";
const uint8_t gm_s0kbmt1jdfkkg[14] = "untyped_float";
const uint8_t gm_s0o9ngaj56qhu[12] = "initialized";
const uint8_t gm_s0or3fmpls89m[8] = "gm_lt{}";
const uint8_t gm_s0u47ivcj4oar[8] = "#simd [";
const uint8_t gm_s0u8mps9im3l5[42] = "(({})gm_safe_check_fn({}, {}ULL, {}))({})";
const uint8_t gm_s1ecd3tdb8cgq[8] = "prelude";
const uint8_t gm_s1g69u68g0ra5[3] = "`#";
const uint8_t gm_s1l1fmn0hvo9d[68] = "    gm_flush();\012    return (uint8_t)GM_LD({}, (uint8_t *)&r + {});\012";
const uint8_t gm_s1luj6qiaolq1[34] = "main :: fn() -> IoError!() needs ";
const uint8_t gm_s1q2nkavemrqf[9] = "BlackBox";
const uint8_t gm_s1s57v200fem0[6] = "{} {}";
const uint8_t gm_s1sbi8ubhu50k[51] = "an integer pattern needs an integer, but this is `";
const uint8_t gm_s1tv0n9hk7497[58] = "internal error: a shuffle of a value that is not a vector";
const uint8_t gm_s226st57gplo6[7] = " bits)";
const uint8_t gm_s2328gjukbu28[16] = "expected a type";
const uint8_t gm_s23n3pek53qm1[24] = "the type of parameter `";
const uint8_t gm_s24frr2u6q1at[9] = "mips64el";
const uint8_t gm_s252dj7ek002d[8] = "fn-type";
const uint8_t gm_s2568a81aaotm[70] = "unknown profile `{}`: gamma.toml defines no `[profile.<name>]` tables";
const uint8_t gm_s277jq8ulrihr[7] = "return";
const uint8_t gm_s2bl27qev8o2g[47] = "`{}` is a keyword and cannot be used as a name";
const uint8_t gm_s2bl9bnncn3nj[8] = "Riscv32";
const uint8_t gm_s2e2o3u4kr3q0[5] = "code";
const uint8_t gm_s2oe2s4851fv5[4] = "Net";
const uint8_t gm_s2ph9f020upd2[7] = "packed";
const uint8_t gm_s2pjtecsb3r85[56] = "native: `{}` is of type {}, but is called as {} in `{}`";
const uint8_t gm_s2to760maglj8[13] = "{}/bin/clang";
const uint8_t gm_s30jlcv6uaqf6[12] = "(uintptr_t)";
const uint8_t gm_s30po4sp7tnru[26] = "needless-index-conversion";
const uint8_t gm_s30rt0lbjn52b[19] = "reached through {}";
const uint8_t gm_s31g9ftlb6lgj[11] = ", .next = ";
const uint8_t gm_s33a8rv0vs9rh[3] = "-x";
const uint8_t gm_s33h2lce46bnm[9] = "` takes ";
const uint8_t gm_s35gfshei80n5[8] = "ToConst";
const uint8_t gm_s36eqnq31lemp[29] = "(T)` converts the lanes of `";
const uint8_t gm_s3ackkputege8[24] = " != 0) gm_safe_memmove(";
const uint8_t gm_s3bakerohlr2a[3] = "lo";
const uint8_t gm_s3cv29r83pgn4[6] = "never";
const uint8_t gm_s3dj47j0skrv7[60] = "invalid profile name `{}`: use letters, digits, `-` and `_`";
const uint8_t gm_s3e1pn3bonjpd[9] = "infinity";
const uint8_t gm_s3e9133b3pasn[3] = " `";
const uint8_t gm_s3ip7072og1t3[8] = "{}(i{})";
const uint8_t gm_s3jee7k0fg1iu[60] = "` has a length that is a compile-time parameter; fill it: `";
const uint8_t gm_s3kin7bltuqdc[35] = "`{}` is the name of a builtin type";
const uint8_t gm_s3l9vh8s8h1c1[54] = "`try` needs an optional or a result, but this is `{}`";
const uint8_t gm_s3p8lcj7mb79t[35] = "    return memcmp(va.p, vb.p, n * ";
const uint8_t gm_s3s5u5e6aukj7[48] = "range patterns match integers, but this is `{}`";
const uint8_t gm_s4109lou8dsdj[12] = "wasm32-wasi";
const uint8_t gm_s419erk5rpblh[39] = "`{}` in {} must be an array of strings";
const uint8_t gm_s4296alm81si3[14] = "unused-import";
const uint8_t gm_s42fqdud8jceo[17] = "write {} {} ({})";
const uint8_t gm_s454sq1vshj3e[77] = "`{}` cannot be constructed outside its {}: its field `{}` is private (\302\2473.3)";
const uint8_t gm_s48kgrvvt4siu[13] = "HeapPartsEnd";
const uint8_t gm_s48mth5kvvbh6[69] = "` may free or move the memory it points into on the way out (\302\24715.7)";
const uint8_t gm_s48njnbffa02m[5] = "File";
const uint8_t gm_s4e657clfm7ik[11] = "swap_place";
const uint8_t gm_s4fd35uidvgkn[4] = "try";
const uint8_t gm_s4gda3ab1m4m9[54] = "gm_trap(\"an exit left a deferred statement (\302\2478.8)\", ";
const uint8_t gm_s4gpk7qrpl657[42] = "gamma: `primer` takes no arguments (got `";
const uint8_t gm_s4l2s2smm9apo[21] = ", \"debugger view\");\012";
const uint8_t gm_s4mqk7h9f98g3[30] = " elements, but the value has ";
const uint8_t gm_s4s1nl0uacdl1[22] = " arguments, expected ";
const uint8_t gm_s4ss30tejbl47[32] = "there is nothing to rename here";
const uint8_t gm_s537q3uugt6rj[90] = "    uint8_t l{}[{}] __attribute__((aligned({}))); /* {} */\012    gm_safe_frame_cap fc_l{};\012";
const uint8_t gm_s5bvhb1j14g3q[9] = "err = {}";
const uint8_t gm_s5cr5924ev095[65] = "this `defer` runs at once: it is the last statement of its block";
const uint8_t gm_s5e5797b1jurs[20] = "this vector builtin";
const uint8_t gm_s5fgj0n2t69gl[8] = "offline";
const uint8_t gm_s5frmv5tebja4[50] = "hexadecimal float literals require a `p` exponent";
const uint8_t gm_s5gaofiqkqtj6[6] = " <==\012";
const uint8_t gm_s5hmldklohj31[36] = "two handlers for `{}` in one `with`";
const uint8_t gm_s5hode9408atm[9] = "-lws2_32";
const uint8_t gm_s5hom3aej4i0k[10] = "--git-dir";
const uint8_t gm_s5j39opibacm9[12] = " = gm_find(";
const uint8_t gm_s5kue8bfcvqfr[27] = "this performs the effect `";
const uint8_t gm_s5lecs8v1je8f[18] = "-Wl,--stack-first";
const uint8_t gm_s5magefo2cq54[10] = " captured";
const uint8_t gm_s5n2fcc13shk3[7] = "; else";
const uint8_t gm_s5r4hcdoqsklk[53] = "` is not an integer, so it cannot be an array length";
const uint8_t gm_s5trirh6cc9u8[86] = "an element of a `#soa` is assigned whole with `=`; assign to its fields with `a[i].f`";
const uint8_t gm_s5vogfeoqmvr7[4] = "DA:";
const uint8_t gm_s60eo1gv73iic[5] = "fb{}";
const uint8_t gm_s675qdc57vqo0[49] = "` needs an enum type, but the expected type is `";
const uint8_t gm_s67fd8s6hf84e[24] = "this compile-time value";
const uint8_t gm_s68nsnvq9a8da[20] = "cannot copy into {}";
const uint8_t gm_s69crkid1kjkv[22] = "    {} l{}; /* {} */\012";
const uint8_t gm_s6e8s18mgu3dj[19] = "no version tag of ";
const uint8_t gm_s6hm1n44pvhl2[50] = "    static const gm_safe_static_desc gm_sd[] = {\012";
const uint8_t gm_s6j4ug98j8dce[39] = "postfix operators after a construction";
const uint8_t gm_s6jhtq2i0nhlu[19] = "{} - (uintptr_t){}";
const uint8_t gm_s6jl7m58qn5mg[20] = "((uint8_t *)&F.ret)";
const uint8_t gm_s6kovajv9bgg3[24] = " is no predecessor of b";
const uint8_t gm_s6lnp3h2ojl1f[77] = "top-level bindings are immutable; use `::` (mutable storage needs `#global`)";
const uint8_t gm_s6m55kvvtug5k[12] = "); memcpy(&";
const uint8_t gm_s6nbs6o2qkgvg[16] = "type-is{} {} {}";
const uint8_t gm_s6ofccoi3ursa[12] = "FsCanonical";
const uint8_t gm_s6tk7vj0njd3g[35] = "add `{}` to the function's effects";
const uint8_t gm_s719fakvceli5[11] = "atomic_add";
const uint8_t gm_s71idfs8d1gmo[12] = "[0] != 0);\012";
const uint8_t gm_s71l0hs29ihls[39] = "((void (*)({}))GM_PTR_UNTAG(code))({})";
const uint8_t gm_s73ofu7ms28r6[23] = "shift amount too large";
const uint8_t gm_s73qv4ju7m615[18] = "`in` on this type";
const uint8_t gm_s74e79gh1o7o8[237] = "{{ gm_buf mb = {{0}}; size_t ml = {}; const uint8_t *mp = {}; if (ml == {} && memcmp(mp, \"{}\", {}) == 0) gm_buf_push(&mb, mp, ml); else {{ gm_buf_push(&mb, \"{}: \", {}); gm_buf_push(&mb, mp, ml); }} gm_trap_bytes(mb.data, mb.len, {}); }}";
const uint8_t gm_s76ud0alkjfse[4] = "arm";
const uint8_t gm_s7agona8glbka[13] = ")n->clauses[";
const uint8_t gm_s7l5ja8irjnif[53] = ", 0);\012        uintptr_t sn = GM_LD(uintptr_t, a.b + ";
const uint8_t gm_s7moa4u0q6e5d[8] = "pow_sat";
const uint8_t gm_s7oeg458clh6b[51] = "this handler literal handles `{}` and nothing else";
const uint8_t gm_s7ss5dueeuc9a[5] = "<h1>";
const uint8_t gm_s7tvcka4r1prv[10] = "system_io";
const uint8_t gm_s7u6ij52clodh[7] = "PtrAdd";
const uint8_t gm_s7uepsfl7trr3[70] = "`{}` takes `bool` values; on the lanes of a mask use `&`, `|` and `~`";
const uint8_t gm_s84ckbhm2d3ul[9] = "FileInfo";
const uint8_t gm_s84slj5sakdj6[7] = ")); }\012";
const uint8_t gm_s854pefj7q39a[10] = "primer.md";
const uint8_t gm_s85dm2g5teksu[7] = "unless";
const uint8_t gm_s867pan9gjjlg[39] = "` does not apply to an enum or a union";
const uint8_t gm_s86g8amsftemj[8] = "Shl({})";
const uint8_t gm_s885vckaljhqv[3] = "(&";
const uint8_t gm_s88makc8ms40g[271] = "` cannot run a program for a freestanding target (the C compiler targets no operating system); build it with `gamma build`, which writes an object file to link into the firmware or kernel. Tests and benchmarks run on the host: leave out --target (and unset CC) for them\012";
const uint8_t gm_s89fn6dpk70na[17] = "unknown effect `";
const uint8_t gm_s8d8bnm2cl1li[7] = "</h2>\012";
const uint8_t gm_s8e4i8e286ns3[25] = "({})(({}){{0}} - ({}){})";
const uint8_t gm_s8elfu9mreigg[24] = "header line is too long";
const uint8_t gm_s8eoogq65pabj[44] = " of an array type with a constant length: `";
const uint8_t gm_s8lvo4deu27ek[16] = "tag_signed = {}";
const uint8_t gm_s8mrl2natb3kq[162] = "`.make(n)` leaves the elements uninitialized, which requires a plain-data type, but `{}` is not (\302\2475.6.4){}; `.make_fill(n, x)` gives every element the value `x`";
const uint8_t gm_s8oho6fnunkdm[14] = "_Alignas({}) ";
const uint8_t gm_s8p032eorpf80[3] = ".o";
const uint8_t gm_s8p1h96ji9kh0[6] = "union";
const uint8_t gm_s91ab3v9oinn7[11] = "refs/gamma";
const uint8_t gm_s920dpvvv6cej[4] = "and";
const uint8_t gm_s92f6uihka8a6[16] = "invalid digit `";
const uint8_t gm_s94bv82atjueb[5] = "nf{}";
const uint8_t gm_s94loquj8r6hq[19] = "@{} is not a label";
const uint8_t gm_s96bbamhk00af[29] = "` to integer lanes, not to `";
const uint8_t gm_s9819enjtsd7t[10] = "fs_remove";
const uint8_t gm_s99d8nbbgh68j[15] = "` without `()`";
const uint8_t gm_s9aa9jihjgf22[9] = "arm64_be";
const uint8_t gm_s9cduqitehhdu[13] = "b{} is empty";
const uint8_t gm_s9cg870cl2t07[6] = "items";
const uint8_t gm_s9d8lr4ogalse[23] = ", NULL, cx->hctx, cx, ";
const uint8_t gm_s9d990kf69gae[7] = "#endif";
const uint8_t gm_s9gvr11eg30o7[31] = "((uint8_t *)GM_LD(void *, {}))";
const uint8_t gm_s9h0c99c5auht[3] = "u;";
const uint8_t gm_s9h42skj8t388[90] = "{}; a type parameter that the arguments determine is written by name, if at all: `{}: {}`";
const uint8_t gm_s9nvmaqikg2bc[8] = "GM_EXIT";
const uint8_t gm_s9pqiujjjjsta[55] = "internal error: not supported by the interpreter yet: ";
const uint8_t gm_s9tth144tddms[13] = " = bits-set ";
const uint8_t gm_s9uf4t24m7c3t[31] = "gamma.toml has no dependency `";
const uint8_t gm_s9vatvuvh26vj[32] = "to write its result, call it: `";
const uint8_t gm_s9vfcoh7jj30b[17] = " has no commit `";
const uint8_t gm_sa0alba1kin3k[8] = "VecLoad";
const uint8_t gm_sa0kbl9vbckel[8] = "`, not ";
const uint8_t gm_sa45sq4bgugc4[50] = "{} an integer, float, `bool` or pointer, not `{}`";
const uint8_t gm_sa71447djt33j[49] = "` is an effect set, not a single effect (\302\24712.3)";
const uint8_t gm_sa7g9ebnm90nd[100] = "(x)` would be a conversion to a type parameter, which is not lossless for every type; use `x.trunc(";
const uint8_t gm_sa92b78uccipd[26] = "needless-qualified-member";
const uint8_t gm_sabg8jacekhg6[96] = "`and` cannot chain an optional with a result; convert it first: `r or null` (\302\24710.4); this is `";
const uint8_t gm_sac45tip59t28[26] = "to begin the handler body";
const uint8_t gm_sad0udrpgk27o[3] = "*|";
const uint8_t gm_sad95m298up5o[44] = "the generated C cannot be split into units\012";
const uint8_t gm_saed870gk04of[14] = "slice bounds ";
const uint8_t gm_saeqiapbqfqhj[28] = "; a scalar is not added to ";
const uint8_t gm_sag54uem03dhc[17] = "remove `ok(\342\200\246)`";
const uint8_t gm_sahhdqu3892em[17] = "install handler ";
const uint8_t gm_sai3vjkob4s2v[10] = "FsSymlink";
const uint8_t gm_sait90vqr6gam[33] = "`.bits` needs equal sizes, but `";
const uint8_t gm_sakto9q5516h3[50] = "`^` dereferences a pointer `^T`, but this is `{}`";
const uint8_t gm_sao63co4ca3js[34] = "(const void *)((const uint8_t *)(";
const uint8_t gm_saojq2l3thnfg[14] = "no input file";
const uint8_t gm_sapag1m4a00vt[16] = "a union literal";
const uint8_t gm_sarl3i9jhbaa4[61] = ", (gm_sptr){(uintptr_t)file, cf}); GM_ST(uintptr_t, loc.b + ";
const uint8_t gm_sauf6ibu7mnba[5] = "the ";
const uint8_t gm_savkl1knf20fd[11] = "# Module `";
const uint8_t gm_savtbnmf9bjnr[17] = "<{}-bit integer>";
const uint8_t gm_sb0sf4cj1u78i[12] = "remove `{}`";
const uint8_t gm_sb49lg0fssjs7[19] = "`: there are only ";
const uint8_t gm_sb6o09d34a4ta[8] = " (cold)";
const uint8_t gm_sb9352gc5i144[21] = "tag() of a non-union";
const uint8_t gm_sba4cjt08ps1i[58] = "variadic parameters are allowed only in foreign functions";
const uint8_t gm_sbbucsktpih4c[44] = "` is a keyword and cannot be used as a name";
const uint8_t gm_sbcq15b9em6fm[9] = "SysWrite";
const uint8_t gm_sbgg6ditbtoea[11] = "gm_nt_{}{}";
const uint8_t gm_sbiv1tnsmo6hr[35] = "no instantiation is available here";
const uint8_t gm_sbiv3c5qa6ipi[6] = "unary";
const uint8_t gm_sbldpr44kjle1[25] = "gm_safe_from_c((void *)(";
const uint8_t gm_sbmip2b8id5kt[4] = ".c[";
const uint8_t gm_sbu7knoujlojo[56] = "a slice bound must have an unsigned integer type, not `";
const uint8_t gm_sbv2g4bojm899[104] = "it passes whatever the code it runs returns: compare a result with `expect_eq`, or unwrap one with `ok`";
const uint8_t gm_sbvqgqcoh1qhn[56] = "the field `{}` of `{}` is private to its module (\302\2473.3)";
const uint8_t gm_sc21u906vi2gp[72] = "a spread needs a tuple, an array or a struct with visible fields, not `";
const uint8_t gm_sc6st5mdtp49u[16] = "unknown type {}";
const uint8_t gm_sc7nhpcejp1mj[21] = "(__builtin_isfinite(";
const uint8_t gm_sc7o25d56sh4d[9] = "generate";
const uint8_t gm_sca8l83n950sa[8] = "{:.1}ms";
const uint8_t gm_schgt5qiipu2t[7] = "lc_gen";
const uint8_t gm_scobpbsitcahe[10] = "construct";
const uint8_t gm_scotq6054g01h[6] = "lane ";
const uint8_t gm_scrq475mutg06[4] = " F;";
const uint8_t gm_scs7jonv1denn[64] = "invalid library name `{}` in {}: write `z`, not `-lz` or a path";
const uint8_t gm_sct8p36kk9r5q[5] = ", nn";
const uint8_t gm_scvbgrionqh1g[75] = "`try x {} y` is ambiguous: write `try (x {} y)` or `(try x) {} y` (\302\24710.5)";
const uint8_t gm_sd1tvohjm34vg[37] = "invalid `url` of dependency `{}`: {}";
const uint8_t gm_sd276t5aajuq8[3] = "[=";
const uint8_t gm_sd2mrmucl6ngt[7] = ", env)";
const uint8_t gm_sd41m8r3ekflv[20] = "nontrapping-fptoint";
const uint8_t gm_sd6gna8nkqir4[4] = " ^ ";
const uint8_t gm_sdbekdpro29kh[39] = "for (uintptr_t i = 0; i < (uintptr_t)(";
const uint8_t gm_sddghgsivu6pc[17] = "(gm_node *cx) {\012";
const uint8_t gm_sdgvv61taqc3d[11] = "variants `";
const uint8_t gm_sdrhpr2s6028d[6] = "\"));\012";
const uint8_t gm_sdriahok6illd[12] = "the field `";
const uint8_t gm_sdscrog2npict[23] = "stack size needed here";
const uint8_t gm_sdsd71bjtv81c[98] = "a second-class function cannot be returned; return a function pointer `^fn(\342\200\246)` instead (\302\24711.6)";
const uint8_t gm_sdsu0imtl17e3[3] = "./";
const uint8_t gm_sdv3b0kjlrdl2[46] = "allocation alignment {} is not a power of two";
const uint8_t gm_sdv4asmg9feh5[12] = "--run-test=";
const uint8_t gm_se065qepctbj3[12] = "    if (e) ";
const uint8_t gm_se0cqtnfss5el[9] = " bytes; ";
const uint8_t gm_se100h2tovcbn[23] = "    __asm__ volatile (";
const uint8_t gm_se1pn0lpfg41k[18] = "parse_handler_lit";
const uint8_t gm_se31bb9e7icn2[11] = "foreign-fn";
const uint8_t gm_se502suv2csbm[5] = "(e)`";
const uint8_t gm_se6fhe7nkildm[18] = "__SIZEOF_INT128__";
const uint8_t gm_sec6dmbivc7bs[13] = "+-*/%<>&|~=:";
const uint8_t gm_sede9aur1dpts[82] = "{}; if you trust the package, add `foreign = true` to the dependency `{}` in {}{}";
const uint8_t gm_segrf6njnsvht[69] = "`{}` has several variants carrying `{}`; handle the error explicitly";
const uint8_t gm_sehe453la4gnj[9] = "write `\077";
const uint8_t gm_sej0mmp3fhvu3[20] = " bytes does not fit";
const uint8_t gm_sejbaeqb5aort[57] = "a vector holds at most {} bytes; {} lanes of `{}` are {}";
const uint8_t gm_sejtof4qcrkoq[8] = "-endian";
const uint8_t gm_sek3nvre3su54[17] = "boolean constant";
const uint8_t gm_seqji52qmi3ea[4] = "F.w";
const uint8_t gm_sequ7jfvtub5t[10] = " = slice ";
const uint8_t gm_sett0rbmg4jjf[60] = "`{}` is inferred as both `{}` and `{}`; write it explicitly";
const uint8_t gm_sf3uq7o37v8ks[13] = "nfields = {}";
const uint8_t gm_sf50oc24o4dhk[11] = "write `{}`";
const uint8_t gm_sfedolermchpo[19] = "gm_trap(\"{}\", {});";
const uint8_t gm_sfg1e0lbt8sf5[3] = "-|";
const uint8_t gm_sfh7t0gvf9bnt[5] = "copy";
const uint8_t gm_sfhcr4tad3e77[85] = "` is generic, so it needs its compile-time arguments to be a function value: write `";
const uint8_t gm_sfljf7mvjr19m[106] = "a `ctl` clause must not finish normally: end every path with `resume`, an exit or a `never` call (\302\24714.3)";
const uint8_t gm_sfmb8jkfrpmiv[8] = "crashed";
const uint8_t gm_sfn640udk6pjn[19] = "` must be a string";
const uint8_t gm_sfpbhobv3f9e4[23] = "gm_sview a, gm_sview b";
const uint8_t gm_sfrlts7iu6kt3[23] = "an unresolved coercion";
const uint8_t gm_sg027ftm3ja87[33] = "`, which does not see the change";
const uint8_t gm_sg0v3k1drvvpq[48] = ", and to bind a present value, `v\077 = e` (\302\2478.2)";
const uint8_t gm_sg2v9mrrllp4h[16] = "gm_safe_to_c_fn";
const uint8_t gm_sg3a8rmfq3j12[50] = "`main` must return `()`, `u8` or `E!()`, not `{}`";
const uint8_t gm_sg5e6vqb8nie3[18] = ") __asm__(GM_SYM(";
const uint8_t gm_sg79s08t0g5g9[34] = "if ({}.event == GM_EV_PERFORM) {{";
const uint8_t gm_sg7m4t90kovch[35] = "the receiver and argument of `.{}`";
const uint8_t gm_sg7q4ebvc557r[14] = "array length ";
const uint8_t gm_sg8f7kt1n4uc5[48] = "` is not supported on this target (x86-64 only)";
const uint8_t gm_sg8ojjtakanaa[5] = "obj-";
const uint8_t gm_sg8s3e7n1hsck[34] = "the element and the range of `in`";
const uint8_t gm_sg9q01iq4gs6d[7] = " param";
const uint8_t gm_sgb7sja94ppju[26] = "out of memory allocating ";
const uint8_t gm_sgc02r26g8j6o[57] = "`{}` is not available on {}: an element cannot be `null`";
const uint8_t gm_sgh9e8ka5t0qj[12] = "<pre><code>";
const uint8_t gm_sgk015tlfp2cu[5] = "body";
const uint8_t gm_sgp994oe5b2ne[123] = "    uintptr_t m = na < nb \077 na : nb;\012    int c = m == 0 \077 0 : memcmp(va.p, vb.p, m);\012    return c != 0 \077 c < 0 : na < nb;\012";
const uint8_t gm_sgpokbp1avpcv[14] = "hoverProvider";
const uint8_t gm_sgqep6dpse2vs[64] = "the type of parameter `{}` cannot be inferred here; annotate it";
const uint8_t gm_sgr7vbgb5cqmg[29] = "compiler/testing/coverage.gm";
const uint8_t gm_sgtpi35uur9ic[7] = "upvar ";
const uint8_t gm_sgv98i2v4c6ls[93] = "a function literal used as a value cannot be generic; bind it with `name :: fn \342\200\246` (\302\24711.8)";
const uint8_t gm_sh0huebkcvk29[20] = "the exported name `";
const uint8_t gm_sh0j2ggs1vvoa[2] = "=";
const uint8_t gm_sh4e4kqha06b3[7] = "not-in";
const uint8_t gm_sh4f06c2ecgj1[5] = "'\\t'";
const uint8_t gm_sh60ig4u675k6[74] = ", so the type it is passed at cannot be inferred; write the type argument";
const uint8_t gm_sh8j22p8lpudd[15] = "gm_ctz({}, {})";
const uint8_t gm_sh92psivi881g[20] = "` is declared for `";
const uint8_t gm_shciqla3d0quk[14] = " points into ";
const uint8_t gm_shcmihp6nmad0[10] = "offset_of";
const uint8_t gm_shl253arneuel[19] = "gamma: cannot put ";
const uint8_t gm_shoqerd2q4l99[9] = "\\u{:04X}";
const uint8_t gm_shs3nem6t7u8g[4] = "lit";
const uint8_t gm_si4cm43juo5bi[7] = "gm_as-";
const uint8_t gm_si7nk951uu78e[16] = "collect_entries";
const uint8_t gm_si7pm1nlmobd4[19] = "\012pub mode :: Mode.";
const uint8_t gm_siblunnp4nahm[10] = "uintptr_t";
const uint8_t gm_sic09fl7nt2ch[27] = "the Gamma language server ";
const uint8_t gm_sicbi0f2lpkk2[4] = " n ";
const uint8_t gm_sigoiei37ooh3[24] = "compiler/native/wasm.gm";
const uint8_t gm_sihb07k8fk2nc[35] = "expected a value, found the type `";
const uint8_t gm_sihb3eljrjar6[16] = "converting to `";
const uint8_t gm_sij5o3c83dah7[11] = "write_wasm";
const uint8_t gm_sijd6ejnpm02u[8] = "is-some";
const uint8_t gm_siqc5cjnsa99v[38] = "`@prefetch` takes a pointer, not `{}`";
const uint8_t gm_sitlbs33jqqal[2] = "i";
const uint8_t gm_sj1d6tstgco64[89] = "`: after the first segment it may not contain empty, `..` or absolute components (\302\2473.2)";
const uint8_t gm_sj1gcl0qo4i9p[7] = " bytes";
const uint8_t gm_sj6g27066vk8v[5] = "<em>";
const uint8_t gm_sja1nsq0b10to[16] = "(\342\200\246)` (\302\24712.1)";
const uint8_t gm_sjbtfuea8qauf[23] = "` is not a struct type";
const uint8_t gm_sjbtn8nt9amae[3] = " f";
const uint8_t gm_sjc2du8rt4816[4] = "}, ";
const uint8_t gm_sje7f0tutf03b[18] = "not a valid value";
const uint8_t gm_sjehit11lds9h[34] = "        default: return 2;\012    }\012";
const uint8_t gm_sjgng334veu6f[8] = "dry-run";
const uint8_t gm_sjhhuab713r3m[34] = "` must be a hexadecimal commit id";
const uint8_t gm_sjik6bsmdi5g2[83] = "an array indexed by a type needs a concrete enum type, not the type parameter `{}`";
const uint8_t gm_sjjb6u8f31rna[15] = "GM_LD({}, loc)";
const uint8_t gm_sjmk41k41gtlj[11] = "scratch_at";
const uint8_t gm_sjnu6spl5smv6[107] = "`@fiber` needs a function pointer `^fn(a: A) -> never needs \342\200\246` with the C calling convention, found `{}`";
const uint8_t gm_sjourjtj9e3to[9] = "pat-some";
const uint8_t gm_sjqf7m3o9alo0[9] = "tag `{}`";
const uint8_t gm_sjrvlb7869u1f[57] = ": its success type `{}` does not convert to `{}` (\302\2476.5)";
const uint8_t gm_sjt41g4f7bvrv[32] = "__atomic_exchange_n({}, {}, {})";
const uint8_t gm_sk4ro9m1bc5ck[98] = "this value is the value of its block, but a deferred `free` frees it when the block ends (\302\24715.6)";
const uint8_t gm_sk5t5d1qd2ftu[24] = "gm_safe_check_str_slice";
const uint8_t gm_sk6k62bfi6ka6[19] = ", (uint8_t *)&r + ";
const uint8_t gm_sk77bvr488rq3[10] = "net_close";
const uint8_t gm_skftljk77e6mu[4] = "any";
const uint8_t gm_skitlfth41vkq[7] = "] = x[";
const uint8_t gm_skk6lm5m17t6v[11] = "futex_wait";
const uint8_t gm_skkag3ue0m9in[24] = "compiler/native/coff.gm";
const uint8_t gm_skmihva1k80f6[58] = "gm_safe_val_store_sb({}, {}, {}, {}, {}.b, {}.c, {}, {});";
const uint8_t gm_skprsag8qovlp[22] = "expected {}, found {}";
const uint8_t gm_sks5ueb3h9e10[24] = "{} does not fit in `{}`";
const uint8_t gm_sl02tfafo85hr[29] = ") gm_trap(\"unwrap of null\", ";
const uint8_t gm_sl18ijvhkhm7m[8] = "carries";
const uint8_t gm_sl24u2f29gnqn[25] = "</code></h3>\012<pre><code>";
const uint8_t gm_sl2go63ga5soo[8] = ".strtab";
const uint8_t gm_sl4co37h2cmmb[3] = "~=";
const uint8_t gm_sl4p6vo2bm2sl[15] = ": dependency `";
const uint8_t gm_sl5h9isb3bijl[5] = "{}{}";
const uint8_t gm_sl5rf5cfkcmdk[7] = "_WIN32";
const uint8_t gm_sl628i1qguhss[13] = "GM_BT_AT(B, ";
const uint8_t gm_sl7a8f8pe8le9[21] = "a `match` expression";
const uint8_t gm_sla3alt5340mf[8] = "version";
const uint8_t gm_slc3n2ku5uff5[55] = "`profile` must be a table of `[profile.<name>]` tables";
const uint8_t gm_sld5pmb7t0r25[9] = "){0} - (";
const uint8_t gm_slf1jt4j4vgli[9] = ", 0xAA, ";
const uint8_t gm_slf85brqp8fiu[125] = "generic instantiations nest more than {} deep; does a generic function call itself with ever-larger type arguments\077 (\302\24716.7)";
const uint8_t gm_slgf61fmeeof0[28] = "to begin the parameter list";
const uint8_t gm_slj3uno8bsqk4[27] = "unsupported conversion to ";
const uint8_t gm_slmas8vbhthkn[20] = "`, which contains `";
const uint8_t gm_slmii6hjigrcr[7] = "<core>";
const uint8_t gm_slmprk6mos437[8] = "zero:{}";
const uint8_t gm_sln7cduaimh0h[14] = "version = {}\012";
const uint8_t gm_slnlsebkdpqrk[9] = "not ({})";
const uint8_t gm_slpl0dlmfo4jt[6] = "]) {\012";
const uint8_t gm_slq8b0dsnkd8e[14] = "core module `";
const uint8_t gm_slrmmf184fvu8[26] = "LiftErr {{ variant: {} }}";
const uint8_t gm_sm7s66sg1itc1[4] = " {\012";
const uint8_t gm_sm89ieaqiarhc[54] = "if ({} == {}) gm_trap(\"integer overflow in `-`\", {});";
const uint8_t gm_sm8tqmj46uffd[14] = " && offsetof(";
const uint8_t gm_smd171q6j6al8[20] = "LiftErr { variant: ";
const uint8_t gm_smee1janbl2t9[3] = "\\\"";
const uint8_t gm_smh02pqf13cjq[19] = "makes no C to emit";
const uint8_t gm_smi2s23d2qqne[6] = "gm_rt";
const uint8_t gm_smktpoks16pgi[6] = " ({})";
const uint8_t gm_sml9migrmgip7[103] = "    static gm_node amb{}; amb{} = (gm_node){{.eff = {}, .kind = GM_NATIVE, .next = cx}}; cx = &amb{};\012";
const uint8_t gm_smloid035k91b[55] = "cannot rename `{}`: it is part of the standard library";
const uint8_t gm_smooaouqmm8dj[2] = "(";
const uint8_t gm_smr3su985na96[16] = "this conversion";
const uint8_t gm_sn2risld8qhf6[65] = "the package in {} has no dependency `{}`; it has no dependencies";
const uint8_t gm_sn4ua1mltfudn[13] = "iterator_arg";
const uint8_t gm_sn7bvu3mrono4[17] = "spread the value";
const uint8_t gm_sn937bfucthvg[4] = "Out";
const uint8_t gm_sn9nkqgu8isqo[3] = ":t";
const uint8_t gm_snaa0qqkutias[6] = ".ptr ";
const uint8_t gm_snb6cqvn98fai[13] = "gm_nt_assert";
const uint8_t gm_sngug8co99ok1[26] = "compiler/check/methods.gm";
const uint8_t gm_snj97npgnlm7d[48] = "(gm_sview){{(const uint8_t *)&r + {}, NULL, 0}}";
const uint8_t gm_snjpp7e9obf05[10] = "make_fill";
const uint8_t gm_snkd6gvgqkc4j[36] = "gamma: cannot read runtime source `";
const uint8_t gm_snm3509s12ig4[26] = "((uint8_t *)&{})[{}] = 1;";
const uint8_t gm_snod68sv8lqq6[45] = "negative shift amount in constant expression";
const uint8_t gm_snp3hu7kun7ag[23] = "static const gm_field ";
const uint8_t gm_snqm9b8h9b70a[120] = "arithmetic does not apply to arrays; use a `#vec [N]T` math vector (\302\2475.6.3), a `#simd [N]T` vector (\302\2475.6.2) or a loop";
const uint8_t gm_snqnbq4qjgiud[10] = "unsigned ";
const uint8_t gm_snqrph78256p1[8] = "linking";
const uint8_t gm_snsk55u8cnlkd[28] = "GM_SAFE_FORGET(gm_vw{}_{});";
const uint8_t gm_so2blaqutst8g[53] = " was modified (`gamma cache clean --all` removes it)";
const uint8_t gm_so3hs9kj1bue6[21] = "unknown command `{}`";
const uint8_t gm_so4k586t2v79t[64] = "a `for` pattern must match every value (it must be irrefutable)";
const uint8_t gm_so6ip6bkb1lgs[9] = "break {}";
const uint8_t gm_so7l0chqarptu[13] = "{:.3} ms/run";
const uint8_t gm_so91sclkgrupd[33] = "((__int128)(((unsigned __int128)";
const uint8_t gm_so9n4mmd960c7[6] = "cache";
const uint8_t gm_soerl6rds8b9v[12] = "NetShutdown";
const uint8_t gm_sofs2uc27fjvk[3] = "%\012";
const uint8_t gm_sogehh8t1m7tn[6] = "false";
const uint8_t gm_soih9c32vea8r[6] = "temp ";
const uint8_t gm_soiotnern2p8m[19] = "converting to `{}`";
const uint8_t gm_sok5td4pn5ar7[47] = "static __attribute__((aligned(4))) {}{} {}({})";
const uint8_t gm_soq0ggq4q028p[18] = "{} = (uint8_t){};";
const uint8_t gm_soq2ek179sau3[19] = "GAMMA_NATIVE_CHECK";
const uint8_t gm_soqhm2vmt2g9o[21] = "__atomic_exchange_n(";
const uint8_t gm_sorc6ciip4ja7[51] = "    return n == 0 || memcmp(pa, pb, n * {}) == 0;\012";
const uint8_t gm_sorj7s21pobku[45] = "gm_safe_ptr_add({}, {}((uintptr_t){} * {}u))";
const uint8_t gm_sosrg8fhr95t2[38] = ") gm_trap(\"integer overflow in `-`\", ";
const uint8_t gm_soukc8goe066i[6] = "-fPIC";
const uint8_t gm_sp1h1hg79ru76[38] = "`{}` lives until the end of its scope";
const uint8_t gm_sp1nce97af2b9[6] = "] || ";
const uint8_t gm_sp33bek143l58[23] = "compiler/parse/stmt.gm";
const uint8_t gm_sp45k690j55rb[330] = " {\012    gm_buf b = {0};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *fd;\012    uint64_t dc;\012    size_t fn = gm_format_view(&b, sb, d, v, &fd, &dc);\012    if (fn != 0) {\012        gm_safe_frame_cap *mark = gm_safe_stack_top; gm_safe_frame_cap fc;\012        uint64_t ch = dc != 0 \077 dc : gm_safe_stack_push(&fc, (void *)fd, fn);\012        ";
const uint8_t gm_sp525daee5j3r[85] = "unknown constraint `{}`; the constraints are Eq, Ord, Num, Int, Neg, Float and Plain";
const uint8_t gm_sp5b2hbslij9l[5] = "argp";
const uint8_t gm_sp6eh19rmca8b[36] = "`.norm` needs float elements, not `";
const uint8_t gm_spbe8tkekhitf[194] = "static GM_TLS uint8_t gm_gi{};\012static void gm_ginit{}(void);\012static inline gm_sptr gm_ga{}(void) {{ if (!gm_gi{}) {{ gm_gi{} = 1; gm_ginit{}(); }} return (gm_sptr){{(uintptr_t)gm_g{}, {}}}; }}\012";
const uint8_t gm_spdft68ac8308[95] = "if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }";
const uint8_t gm_spferj7kepn49[115] = "`[n]T` is an array type: an array value is written with its type, `[_]i32(1, 2)` (\302\2477.11), and a tuple as `(a, b)`";
const uint8_t gm_spffvcegd6os6[6] = "if (!";
const uint8_t gm_splm7v4oko2tv[15] = "float constant";
const uint8_t gm_spo1m07h1ml30[24] = ", which allows it for `";
const uint8_t gm_spp1c7975jken[5] = "| [`";
const uint8_t gm_spqf88ftq0gqk[29] = "bit builtin on a non-integer";
const uint8_t gm_spqsghvh824ch[50] = "    uint8_t s = {}[{}] != 0; h = gm_mix64(h, s);\012";
const uint8_t gm_sprt3p79om6rs[16] = "gm_safe_ffi_end";
const uint8_t gm_spvjnpejqaf76[18] = "an intrinsic call";
const uint8_t gm_sq17986ir1cd2[41] = "    return n == 0 || memcmp(pa, pb, n * ";
const uint8_t gm_sq1oij2hrovtv[4] = "*%=";
const uint8_t gm_sq6kdq5587s3n[11] = " { struct ";
const uint8_t gm_sqalimuc6s35k[32] = "`; use `.addr()` for an address";
const uint8_t gm_sqe4aodms9tfs[14] = "this operator";
const uint8_t gm_sqjl5ctt5ah23[8] = " = 0; i";
const uint8_t gm_sqnu8fg3ikbeg[35] = "no match arm matched the scrutinee";
const uint8_t gm_sqp19rc6ncseh[60] = "` may free or move the memory it points into first (\302\24715.7)";
const uint8_t gm_sqp26euqk4rkd[16] = "slice too large";
const uint8_t gm_sqqh9r6c17rju[7] = "argn{}";
const uint8_t gm_sqrjr8qjf37v8[17] = " != UINTPTR_MAX;";
const uint8_t gm_sr389r8t7d0mf[11] = "__wasm32__";
const uint8_t gm_sr4magk9naq4q[23] = "compiler/repl/input.gm";
const uint8_t gm_sr9q8kbf253ia[45] = "; use a function pointer `^fn(\342\200\246)` (\302\24711.6)";
const uint8_t gm_srb6jo7bihtpb[14] = "    uint8_t l";
const uint8_t gm_src0qvon2jl38[28] = "cannot unpack the archive: ";
const uint8_t gm_src6o2vd3tqas[343] = "pub Os :: enum {{ Linux, MacOS, Windows, FreeBSD, Wasi, Freestanding }}\012pub Arch :: enum {{ X86_64, Aarch64, Arm, Riscv32, Riscv64, S390x, Wasm32, Other }}\012pub Endian :: enum {{ Little, Big }}\012pub Mode :: enum {{ Debug, Checked, Safe, Fast }}\012pub os :: Os.{}\012pub arch :: Arch.{}\012pub endian :: Endian.{}\012pub ptr_bits :: {}\012pub mode :: Mode.{}\012";
const uint8_t gm_srd9nmnenu6c1[9] = "gm_safe_";
const uint8_t gm_srde9g7jkr6t8[19] = "to close `resume(`";
const uint8_t gm_srgp1m0q2ut8m[12] = "\012actual:   ";
const uint8_t gm_srio0gkdttkj2[61] = "a constraint applies to a type parameter of this declaration";
const uint8_t gm_srk226j8lb4rq[9] = "popcount";
const uint8_t gm_srmistf0k19ab[72] = "this continuation is no longer valid: its `with` has completed (\302\24714.2)";
const uint8_t gm_sroje34o1kfta[38] = "this `resume` ends the handler clause";
const uint8_t gm_srqr27qbutlf7[78] = "a compile-time argument must be a constant expression, but `{}` is a variable";
const uint8_t gm_srrq1irp1jfep[12] = "a hard link";
const uint8_t gm_srseag2mc3c6u[115] = "` has a variant with a payload, which a tag alone cannot give; only a simple enum is made from an integer (\302\2475.11)";
const uint8_t gm_srtkupsn5fo0o[123] = "a temporary array used as a slice is held until the end of its block (\302\24715.1); put it in a variable that lives long enough";
const uint8_t gm_ss2l6r6gldk9s[23] = "replace `{}` with `{}`";
const uint8_t gm_ss3cao14a6jed[13] = "process_file";
const uint8_t gm_ss3f61htk015v[7] = "is_nan";
const uint8_t gm_ss57t1l5iltlq[14] = "check bounds ";
const uint8_t gm_ss5q3rrcb010f[27] = "    GM_ST(uint32_t, loc + ";
const uint8_t gm_ss738pdss75oa[9] = ", NULL, ";
const uint8_t gm_ss8v6rf5v54r7[9] = " column ";
const uint8_t gm_ss9sitl8h5uvg[18] = "` starts with `-`";
const uint8_t gm_ssa5e93p23oqi[90] = "this performs {}, so the type it is passed at cannot be inferred; write the type argument";
const uint8_t gm_ssahfv3fs006c[10] = "rev = {}\012";
const uint8_t gm_ssd99k9slj99i[3] = "||";
const uint8_t gm_ssdhcleah4ujj[16] = "a compile-time ";
const uint8_t gm_ssdq5556n77en[42] = "an exit left a deferred statement (\302\2478.8)";
const uint8_t gm_ssf8mqtfpipac[45] = "shifts cannot be chained without parentheses";
const uint8_t gm_ssfcudki1m4ds[170] = "internal error in the Gamma language server: {}. The server restarted; please report this, with the file that caused it, at https://github.com/chroma04/gamma-lang/issues";
const uint8_t gm_ssfjmtpagd1pu[6] = ":list";
const uint8_t gm_sshv7blujc475[52] = "a function type cannot have compile-time parameters";
const uint8_t gm_ssi40jo2ghpq5[24] = "gm_unw.code = (uint8_t)";
const uint8_t gm_ssjpne8pvea7e[23] = "compiler/native/opt.gm";
const uint8_t gm_ssm3bl5los9iv[5] = "{}.c";
const uint8_t gm_ssmb6ukuk62fe[53] = "`#soa` needs a struct with fields, and `{}` has none";
const uint8_t gm_ssnjqj4qermak[6] = " <b{}";
const uint8_t gm_ssnku2e1q7u3k[13] = " samples of ";
const uint8_t gm_sspd8sv58p3ks[72] = "the result of this constant expression is too large (more than {} bits)";
const uint8_t gm_ssuviq43v4ptn[51] = "` goes directly before a `struct` literal (\302\24720.2)";
const uint8_t gm_st02nolqdtiev[9] = "local {}";
const uint8_t gm_st49tt11e1avl[8] = "Add({})";
const uint8_t gm_st4t0ufodvddp[59] = "`<<\077` is not available on vectors: a lane cannot be `null`";
const uint8_t gm_st7j9rqo01n3i[17] = " operands, not `";
const uint8_t gm_st87fk7ojs4l8[6] = "array";
const uint8_t gm_stb0ck7v8hutn[8] = "gm_fr{}";
const uint8_t gm_stbfccqg9qrkr[7] = "b{}:{}";
const uint8_t gm_stcivomuinkhh[21] = "@{} is defined twice";
const uint8_t gm_std7upetcqgjg[41] = "no enclosing loop or `with` is labeled `";
const uint8_t gm_stdvq0tcga0vp[8] = " after ";
const uint8_t gm_stfpae614bc1t[35] = "(({})(-9223372036854775807LL - 1))";
const uint8_t gm_sti61120eur38[59] = "` must be a table: `{ path = \"\342\200\246\" }` or `{ git = \"\342\200\246\" }`";
const uint8_t gm_stingg155o3k5[8] = "std/net";
const uint8_t gm_stoicv7ns2elf[14] = ".len != 0 && ";
const uint8_t gm_sttjufsdc5704[7] = "({}).p";
const uint8_t gm_stuutd7nfq21h[3] = "; ";
const uint8_t gm_stvspp709ordv[3] = "</";
const uint8_t gm_su036f1aq9858[23] = "gm_safe_atomic_cas_ptr";
const uint8_t gm_su22guvkav5b5[21] = "the operands of `in`";
const uint8_t gm_su2flp9mbv542[38] = "invalid unicode escape `\\u{{{}}}`: {}";
const uint8_t gm_su6n29b7mlgqj[11] = "(void *)sp";
const uint8_t gm_su8bu9ae1ds2f[19] = "method not found: ";
const uint8_t gm_sua08g8f9l2h5[12] = " parameters";
const uint8_t gm_sudnegb3umvac[12] = "gm_format(&";
const uint8_t gm_suekibjsm2ees[34] = "this `match` is not exhaustive: `";
const uint8_t gm_sugv53k5dm8d7[24] = "(~(unsigned __int128)0)";
const uint8_t gm_suitv8mjj9ki7[3] = "vp";
const uint8_t gm_sukjjfkvr8401[40] = "dependency `{}` has an unknown key `{}`";
const uint8_t gm_sumgmkmso5sgi[8] = "add_sym";
const uint8_t gm_sun80ccb875r1[13] = ",\"severity\":";
const uint8_t gm_suncgsc2jc1to[16] = "{}gamma\012{}\012{}\012\012";
const uint8_t gm_suntqnp3vfhar[16] = "pat-fields : {}";
const uint8_t gm_suornq817q1pp[40] = "invalid value `{}` for {} (expected {})";
const uint8_t gm_supnh5d0f56vu[8] = "bool {}";
const uint8_t gm_suptd32i8k1qp[26] = "if (GM_PTR_TAGGED({})) {{";
const uint8_t gm_suq3bgh3anb87[58] = "`--tag`, `--branch`, `--rev` and `--version` need `--git`";
const uint8_t gm_suro6ues1f2m7[47] = "`p\077` matches a present optional, but this is `";
const uint8_t gm_sv02k1ik556bb[28] = " = (size_t)__builtin_ctzll(";
const uint8_t gm_sv3b9otfi5rpg[24] = "compiler/native/emit.gm";
const uint8_t gm_svf6c78u0jfvo[18] = "gm_sview {} = {};";
const uint8_t gm_svokmu75u5n0c[14] = " && _Alignof(";
const uint8_t gm_svr1ohtrtj17p[64] = "invalid memory access: address {:#x} is not aligned to {} bytes";
const uint8_t gm_svrv9jmovu8v4[20] = "spread_generic_args";
const uint8_t gm_svsm5u96riots[18] = "this address of `";
const uint8_t gm_svt8aldhoetro[3] = " a";
const uint8_t gm_svubtddeidu1d[2] = "1";
const uint8_t gm_svv8ekm8mbf1b[7] = "gamma\000";
void *const gm_hd365sua5c99[] = {(void *)gm_dt365sua5c99_0};
void *const gm_hdjacf2443bu[] = {(void *)gm_dtjacf2443bu_0, (void *)gm_dtjacf2443bu_1};
void *const gm_hl3eohg13ts7[] = {(void *)gm_f_for_body_bqaplsh};
void *const gm_hl8ubgvihbvs[] = {(void *)gm_f_for_body_36hlp7s};
void *const gm_hll2fv6gi8g7[] = {(void *)gm_f_for_body_d2m8p9l};
void *const gm_hllmhv56ppkl[] = {(void *)gm_f_for_body_gc90qnl};
void *const gm_hlp3rmob15g9[] = {(void *)gm_f_for_body_odkkn1s};
void *const gm_hlusqsd00u9k[] = {(void *)gm_f_for_body_ukps8ob};
void *const gm_hlv7g8lirbs2[] = {(void *)gm_f_for_body_h01bk8b};
