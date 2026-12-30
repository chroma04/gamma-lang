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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[16]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[16]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[16]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[16]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[16]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[16]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[16]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[16]; } gm_c3hrssuef1h_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c4h9gubvsld_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c9e8ns5bad4_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cbms0bo4q1a_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cfhksknhucl_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgopk5hprtb_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_19_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; } gm_ch3cqe8ijcl_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cii3u4ppm6k_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; } gm_ck4oquodkp3_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_clp0sh2cgr2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k10voes590i_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1p1gtcfi7g_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1sglddf0ks_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2ic2h6pvkl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2r99k1gv6d_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3fnlg24vjd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3haciddsd0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3pqdt4g89k_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7100pl0m6j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7av5nr6efq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7h6ruia03c_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8d3up6q2c1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9mdkfmp2n5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka9fmtg901n_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kaejseosuce_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kav3reoss9d_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kb1a8dku5fe_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc8c53d0lj2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kccmg37mati_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcffn65v9u5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdtfsvat7kf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kesfr4aoiaq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfjkh3t2qbp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfrjgnet54l_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgbld7ssi0e_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh7kpecsvat_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjgls74n7fk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjnp2i2crqo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjpj62299c3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkmrp142o81_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km2h9cfigrc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km5ch4e1ot0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmdlrbapk84_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmmldkuarq6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmu1g9o81cs_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knjsqqlgqbb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpd3g2phao3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqljs3rcgho_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krega2g0qoa_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krsl02idpsp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kt94m86uiu0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ku0gndq25m1_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
typedef struct { gm_b16_8 a[3]; } gm_t9bmh80edou9c;
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_ta606rss5bi4r;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_b16_8 a[7]; } gm_tdv3dkjvo1l7t;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tipro5npl6rd8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; int64_t f1; gm_b16_8 f2; } gm_tqj9esv5ukti3;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
_Static_assert(sizeof(gm_t9bmh80edou9c) == 48 && _Alignof(gm_t9bmh80edou9c) == 8 && offsetof(gm_t9bmh80edou9c, a) == 0, "layout of `[3]string`");
_Static_assert(sizeof(gm_ta606rss5bi4r) == 64 && _Alignof(gm_ta606rss5bi4r) == 8 && offsetof(gm_ta606rss5bi4r, f0) == 0 && offsetof(gm_ta606rss5bi4r, f1) == 8 && offsetof(gm_ta606rss5bi4r, f2) == 16 && offsetof(gm_ta606rss5bi4r, f3) == 24 && offsetof(gm_ta606rss5bi4r, f4) == 40 && offsetof(gm_ta606rss5bi4r, f5) == 56, "layout of `Target`");
_Static_assert(sizeof(gm_tdv3dkjvo1l7t) == 112 && _Alignof(gm_tdv3dkjvo1l7t) == 8 && offsetof(gm_tdv3dkjvo1l7t, a) == 0, "layout of `[7]string`");
typedef struct { gm_ti1pf1a08scv7 f0; } gm_tfelsjno68fuc;
typedef struct { gm_b16_8 f0; gm_tqj9esv5ukti3 f1; } gm_tggvvh3lncvcg;
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tipro5npl6rd8) == 40 && _Alignof(gm_tipro5npl6rd8) == 8 && offsetof(gm_tipro5npl6rd8, f0) == 0 && offsetof(gm_tipro5npl6rd8, f1) == 4 && offsetof(gm_tipro5npl6rd8, f2) == 8 && offsetof(gm_tipro5npl6rd8, f3) == 24, "layout of `Ran`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tqj9esv5ukti3) == 40 && _Alignof(gm_tqj9esv5ukti3) == 8 && offsetof(gm_tqj9esv5ukti3, f0) == 0 && offsetof(gm_tqj9esv5ukti3, f1) == 16 && offsetof(gm_tqj9esv5ukti3, f2) == 24, "layout of `Doc`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tfelsjno68fuc) == 64 && _Alignof(gm_tfelsjno68fuc) == 8 && offsetof(gm_tfelsjno68fuc, f0) == 0, "layout of `Namer`");
_Static_assert(sizeof(gm_tggvvh3lncvcg) == 56 && _Alignof(gm_tggvvh3lncvcg) == 8 && offsetof(gm_tggvvh3lncvcg, f0) == 0 && offsetof(gm_tggvvh3lncvcg, f1) == 16, "layout of `Slot(string, Doc)`");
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
struct gm_fr_entry_ciraui2 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_lj1vtrd {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_for_body_4kveanr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_5cm46k3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_6bf34in {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_7vg4st5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_rhel1l8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_t2f66rb {
    gm_frame h;
    gm_tggvvh3lncvcg l0; /* <item> */
    gm_tggvvh3lncvcg l1; /* kv */
    gm_b0_1 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_sqv0tvs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_7shfu9u {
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
struct gm_fr_squash_2iiihih {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
    gm_b0_1 w0;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_unpack_into_kqij1d2 {
    gm_frame h;
    gm_t9bmh80edou9c l6; /* names_args */
    gm_tipro5npl6rd8 l7; /* names_run */
    gm_t9bmh80edou9c l8; /* types_args */
    gm_tipro5npl6rd8 l9; /* types_run */
    gm_trqfvmjtt4sij l10; /* names */
    gm_trqfvmjtt4sij l12; /* types */
    gm_tdv3dkjvo1l7t l21; /* args */
    gm_tipro5npl6rd8 l22; /* r */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
    gm_b0_1 w1;
};
struct gm_fr_uri_map_mhud6ak {
    gm_frame h;
    gm_tfelsjno68fuc l1; /* m */
    gm_tfelsjno68fuc ret;
    gm_b0_1 w0;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_words_eeicdvm {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
};
gm_t3mf58gv9kf3n gm_dt3t1u951rul_s8bq5vr_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_s8bq5vr_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_b0_1 gm_dtdfeetqn95b_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_t736djc66po0l gm_dtdfeetqn95b_1(void *env, gm_node *cx, gm_node *inst);
gm_t4ce0jd3tdro4 gm_dtiro1akhbi4_0(void *env, gm_node *cx, gm_node *inst);
int64_t gm_dtiro1akhbi4_1(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtiro1akhbi4_2(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a1);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_ciraui2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_lj1vtrd(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4kveanr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cm46k3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6bf34in(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7vg4st5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_984tep0(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jekuls6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_k1ice0u(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_m8t719h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rhel1l8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_t2f66rb(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_sqv0tvs(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7shfu9u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const uint8_t gm_c00a8blamb0[7] __attribute__((aligned(1)));
extern const uint8_t gm_c02l533ecga[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0jop802ohc[344] __attribute__((aligned(8)));
extern const uint8_t gm_c0lqc5l8usq[6] __attribute__((aligned(1)));
extern const uint8_t gm_c0ts7tflhuk[6] __attribute__((aligned(1)));
extern const uint8_t gm_c11rbgf33oe[17] __attribute__((aligned(1)));
extern const uint8_t gm_c15htbe5al4[7] __attribute__((aligned(1)));
extern const uint8_t gm_c19umjpmhmi[12] __attribute__((aligned(1)));
extern const uint8_t gm_c23ubrpmonq[5] __attribute__((aligned(1)));
extern const uint8_t gm_c247cv1ndv3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2egljd9dm3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2f51t02o8r[7] __attribute__((aligned(1)));
extern const uint8_t gm_c2gnvqjl56t[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2m8q0r7mt4[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2q42k8cm58[10] __attribute__((aligned(1)));
extern const uint8_t gm_c308fdblksr[1] __attribute__((aligned(1)));
extern const uint8_t gm_c30vu5r76dh[18] __attribute__((aligned(1)));
extern const gm_c3hrssuef1h_t gm_c3hrssuef1h[1] __attribute__((aligned(8)));
extern const uint8_t gm_c3ml6n48reu[6] __attribute__((aligned(1)));
extern const uint8_t gm_c3sudq16hqt[18] __attribute__((aligned(1)));
extern const uint8_t gm_c3t9j4os74u[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4ed3cksrg6[11] __attribute__((aligned(1)));
extern const gm_c4h9gubvsld_t gm_c4h9gubvsld[1] __attribute__((aligned(8)));
extern const uint8_t gm_c52r1if5c0d[9] __attribute__((aligned(1)));
extern const uint8_t gm_c5666olbhu1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c5c4j291k0n[1] __attribute__((aligned(1)));
extern const uint8_t gm_c5led8t7730[39] __attribute__((aligned(1)));
extern const uint8_t gm_c5meimlb088[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5uc9q8kcdk[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6ej7jdmrtl[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6eps4mul7s[1] __attribute__((aligned(1)));
extern const uint8_t gm_c6ju8nvrgpr[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6m8tnj6ja2[3] __attribute__((aligned(1)));
extern const uint8_t gm_c6n61r2qptc[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6u85efse84[11] __attribute__((aligned(1)));
extern const uint8_t gm_c78tgi0epnk[2] __attribute__((aligned(1)));
extern const uint8_t gm_c7gbd176fal[14] __attribute__((aligned(1)));
extern const uint8_t gm_c7i03oksk2s[6] __attribute__((aligned(1)));
extern const uint8_t gm_c80ssr16s6a[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8md0vijr66[9] __attribute__((aligned(1)));
extern const uint8_t gm_c8nfq84m99e[8] __attribute__((aligned(1)));
extern const uint8_t gm_c8oatsru1jm[2] __attribute__((aligned(1)));
extern const uint8_t gm_c8src9a6h03[15] __attribute__((aligned(1)));
extern const uint8_t gm_c8umbcba0h7[5] __attribute__((aligned(1)));
extern const uint8_t gm_c9bq2l695cq[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9dl546kbus[29] __attribute__((aligned(1)));
extern const gm_c9e8ns5bad4_t gm_c9e8ns5bad4[1] __attribute__((aligned(8)));
extern const uint8_t gm_c9k7pdapm45[18] __attribute__((aligned(1)));
extern const uint8_t gm_c9roadi5s37[18] __attribute__((aligned(1)));
extern const uint8_t gm_ca1i0k08hoj[9] __attribute__((aligned(1)));
extern const uint8_t gm_ca35snn50g6[4] __attribute__((aligned(1)));
extern const uint8_t gm_ca7t0me9voh[6] __attribute__((aligned(1)));
extern const uint8_t gm_ca9vfdvfijq[6] __attribute__((aligned(1)));
extern const uint8_t gm_cadtqbi5abt[4] __attribute__((aligned(1)));
extern const uint8_t gm_carh2qrvqe0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cav8uu84mdt[6] __attribute__((aligned(1)));
extern const uint8_t gm_cb0ipsu9omv[3] __attribute__((aligned(1)));
extern const uint8_t gm_cb7ihqmtvp8[1] __attribute__((aligned(1)));
extern const uint8_t gm_cbd29a4ru9k[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbg49j387l1[6] __attribute__((aligned(1)));
extern const uint8_t gm_cbhpedmuvm2[12] __attribute__((aligned(1)));
extern const uint8_t gm_cbl863mvqt1[3] __attribute__((aligned(1)));
extern const gm_cbms0bo4q1a_t gm_cbms0bo4q1a[1] __attribute__((aligned(8)));
extern const uint8_t gm_cbtnl6c752m[6] __attribute__((aligned(1)));
extern const uint8_t gm_ccceq61ke3a[3] __attribute__((aligned(1)));
extern const uint8_t gm_ccea1cu3evr[8] __attribute__((aligned(1)));
extern const uint8_t gm_cceqph0g3ub[4] __attribute__((aligned(1)));
extern const uint8_t gm_ccg980jkcrh[1307] __attribute__((aligned(1)));
extern const uint8_t gm_ccgku84rt4a[6] __attribute__((aligned(1)));
extern const uint8_t gm_cch8089nqrk[9] __attribute__((aligned(1)));
extern const uint8_t gm_ccifdahc2t8[12] __attribute__((aligned(1)));
extern const uint8_t gm_cd08h1gi9e5[7] __attribute__((aligned(1)));
extern const uint8_t gm_cd6tl8qscvm[3] __attribute__((aligned(1)));
extern const uint8_t gm_cde2jmdok3i[1] __attribute__((aligned(4)));
extern const uint8_t gm_cdsa8aag77r[112] __attribute__((aligned(8)));
extern const uint8_t gm_cdverrur9p8[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdvttr1pvnr[15] __attribute__((aligned(1)));
extern const uint8_t gm_ce15qpuur9d[36] __attribute__((aligned(1)));
extern const uint8_t gm_ce6gqj54cdh[5] __attribute__((aligned(1)));
extern const uint8_t gm_ce8j7k5qeii[15] __attribute__((aligned(1)));
extern const uint8_t gm_ceioj7d3509[2] __attribute__((aligned(1)));
extern const uint8_t gm_cf6f75ea3k4[11] __attribute__((aligned(1)));
extern const uint8_t gm_cf71m93allv[3] __attribute__((aligned(1)));
extern const uint8_t gm_cf8rlg1sffj[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfa76gofdfm[20] __attribute__((aligned(1)));
extern const gm_cfhksknhucl_t gm_cfhksknhucl[1] __attribute__((aligned(8)));
extern const uint8_t gm_cg5rorg41qf[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgitgsnqrjd[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgjpn6e7l3d[14] __attribute__((aligned(1)));
extern const gm_cgopk5hprtb_t gm_cgopk5hprtb[1] __attribute__((aligned(8)));
extern const uint8_t gm_cgqf9ts1s3v[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgr575a6n02[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgrsc4flhc5[14] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_19_t gm_cgsmfcq937e_19[1] __attribute__((aligned(8)));
extern const gm_ch3cqe8ijcl_t gm_ch3cqe8ijcl[1] __attribute__((aligned(8)));
extern const uint8_t gm_ch57q7ijotu[9] __attribute__((aligned(1)));
extern const uint8_t gm_ch70o9r96kg[16] __attribute__((aligned(1)));
extern const uint8_t gm_chaen6eif0o[15] __attribute__((aligned(1)));
extern const uint8_t gm_chdh1lijjjk[10] __attribute__((aligned(1)));
extern const uint8_t gm_chervktld22[8] __attribute__((aligned(1)));
extern const uint8_t gm_chpo8tfjean[8] __attribute__((aligned(1)));
extern const uint8_t gm_chvcqtskbjs[15] __attribute__((aligned(1)));
extern const uint8_t gm_ci0uc4kk6nj[5] __attribute__((aligned(1)));
extern const uint8_t gm_ci7l5qvf9jm[9] __attribute__((aligned(1)));
extern const uint8_t gm_cib7tkhkuf6[3] __attribute__((aligned(1)));
extern const uint8_t gm_cift5pqfpf8[5] __attribute__((aligned(1)));
extern const gm_cii3u4ppm6k_t gm_cii3u4ppm6k[1] __attribute__((aligned(8)));
extern const uint8_t gm_cjafjj2b83a[2] __attribute__((aligned(1)));
extern const uint8_t gm_cjanhpmkq8u[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjcccc291m9[11] __attribute__((aligned(1)));
extern const uint8_t gm_cjrit27tvl5[10] __attribute__((aligned(1)));
extern const gm_ck4oquodkp3_t gm_ck4oquodkp3[1] __attribute__((aligned(8)));
extern const uint8_t gm_ck5m2h3unvq[6] __attribute__((aligned(1)));
extern const uint8_t gm_ck7v81j6tat[15] __attribute__((aligned(1)));
extern const uint8_t gm_ckunbsrn0q4[4] __attribute__((aligned(1)));
extern const uint8_t gm_cli8of4ncm6[20] __attribute__((aligned(1)));
extern const uint8_t gm_cljf4bljp9i[7] __attribute__((aligned(1)));
extern const gm_clp0sh2cgr2_t gm_clp0sh2cgr2[1] __attribute__((aligned(8)));
extern const uint8_t gm_cm3o5mqhcim[3] __attribute__((aligned(1)));
extern const uint8_t gm_cma9i0uq4o4[4] __attribute__((aligned(1)));
extern const uint8_t gm_cmtmlt088hg[16] __attribute__((aligned(1)));
extern const uint8_t gm_cn23st18ple[6] __attribute__((aligned(1)));
extern const uint8_t gm_cn39aftubvb[14] __attribute__((aligned(1)));
extern const uint8_t gm_cnh2d0nosf9[2] __attribute__((aligned(1)));
extern const uint8_t gm_cnukgoieaaa[7] __attribute__((aligned(1)));
extern const uint8_t gm_cnupg9tkv4t[4] __attribute__((aligned(1)));
extern const uint8_t gm_cnv5thfiqas[49] __attribute__((aligned(1)));
extern const uint8_t gm_co01orc0te1[8] __attribute__((aligned(1)));
extern const uint8_t gm_co5512dcj7i[9] __attribute__((aligned(1)));
extern const uint8_t gm_co97t3bmqf8[6] __attribute__((aligned(1)));
extern const uint8_t gm_coch9gnvmep[11] __attribute__((aligned(1)));
extern const uint8_t gm_cofcoj2h5tm[3] __attribute__((aligned(1)));
extern const uint8_t gm_cojub4vl0oh[5] __attribute__((aligned(1)));
extern const uint8_t gm_cokaqjqq180[13] __attribute__((aligned(1)));
extern const uint8_t gm_conehssetjv[6] __attribute__((aligned(1)));
extern const uint8_t gm_cp8396oggrg[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpkd7s1srcc[4933] __attribute__((aligned(1)));
extern const uint8_t gm_cqb0f1v7r3d[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqbek55cllf[10] __attribute__((aligned(1)));
extern const uint8_t gm_cqprlc7933k[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqqk9kt7ok7[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqqto88k0f1[7] __attribute__((aligned(1)));
extern const uint8_t gm_cr23ncq1ref[9] __attribute__((aligned(1)));
extern const uint8_t gm_cr3n78hm3bn[50] __attribute__((aligned(1)));
extern const uint8_t gm_crb7nv9i4lj[2] __attribute__((aligned(1)));
extern const uint8_t gm_crmhomsqkn5[5] __attribute__((aligned(1)));
extern const uint8_t gm_crqtf8q1q5l[13] __attribute__((aligned(1)));
extern const uint8_t gm_crri3fcfba6[86] __attribute__((aligned(1)));
extern const uint8_t gm_cs3r3u3eelc[6] __attribute__((aligned(1)));
extern const uint8_t gm_cs6s7v639a0[14] __attribute__((aligned(1)));
extern const uint8_t gm_csa6iplph6u[7] __attribute__((aligned(1)));
extern const uint8_t gm_cscdkaq27uu[10] __attribute__((aligned(1)));
extern const uint8_t gm_csu0hul0e35[1] __attribute__((aligned(1)));
extern const uint8_t gm_ct2qpf08s2e[7] __attribute__((aligned(1)));
extern const uint8_t gm_ct5sieiem9d[11] __attribute__((aligned(1)));
extern const uint8_t gm_ctl0ioljsaq[2] __attribute__((aligned(1)));
extern const uint8_t gm_ctl5roav6p4[8] __attribute__((aligned(1)));
extern const uint8_t gm_ctmi68o75hk[26] __attribute__((aligned(1)));
extern const uint8_t gm_ctn4tma3bl7[6] __attribute__((aligned(1)));
extern const uint8_t gm_ctrudjfeksb[6] __attribute__((aligned(1)));
extern const uint8_t gm_cts0mdk4d1m[2] __attribute__((aligned(1)));
extern const uint8_t gm_cu5dsn94a9p[3] __attribute__((aligned(1)));
extern const uint8_t gm_cubag6f94i3[14] __attribute__((aligned(1)));
extern const uint8_t gm_cukkfcs8q9h[12] __attribute__((aligned(1)));
extern const uint8_t gm_cun229g6qqk[1] __attribute__((aligned(1)));
extern const uint8_t gm_cuni1h6ldi5[12] __attribute__((aligned(1)));
extern const uint8_t gm_cusus037nj0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cv2uu36470m[4] __attribute__((aligned(1)));
extern const uint8_t gm_cv6gvib231r[6] __attribute__((aligned(1)));
extern const uint8_t gm_cvaongd3r16[21] __attribute__((aligned(1)));
extern const uint8_t gm_cvd1gf9h4ol[6] __attribute__((aligned(1)));
extern const uint8_t gm_cvo7eq5o8ji[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvq850514fh[23] __attribute__((aligned(1)));
extern const uint8_t gm_cvs3lg2tirg[9] __attribute__((aligned(1)));
extern void *const gm_hd3t1u951rul_s8bq5vr[];
extern void *const gm_hddfeetqn95b[];
extern void *const gm_hdiro1akhbi4[];
extern void *const gm_hl6mt1g6h92o[];
extern void *const gm_hl768apdfo08[];
extern void *const gm_hl8utcd5o3ns[];
extern void *const gm_hl9mmiqnlj0i_sso7d0d[];
extern void *const gm_hligbpsua95j[];
extern void *const gm_hlih7qr8m3nf[];
extern void *const gm_hlkh6elnidvb[];
extern void *const gm_hlrpdhe6kjfr[];
extern void *const gm_hlsh56m100b0_sso7d0d[];
extern void *const gm_hlt1v4rb6btd[];
extern const gm_k10voes590i_t gm_k10voes590i[1] __attribute__((aligned(8)));
extern const gm_k1p1gtcfi7g_t gm_k1p1gtcfi7g[1] __attribute__((aligned(8)));
extern const gm_k1sglddf0ks_t gm_k1sglddf0ks[1] __attribute__((aligned(8)));
extern const gm_k2ic2h6pvkl_t gm_k2ic2h6pvkl[1] __attribute__((aligned(8)));
extern const gm_k2r99k1gv6d_t gm_k2r99k1gv6d[1] __attribute__((aligned(8)));
extern const gm_k3fnlg24vjd_t gm_k3fnlg24vjd[1] __attribute__((aligned(8)));
extern const gm_k3haciddsd0_t gm_k3haciddsd0[1] __attribute__((aligned(8)));
extern const gm_k3pqdt4g89k_t gm_k3pqdt4g89k[1] __attribute__((aligned(8)));
extern const gm_k7100pl0m6j_t gm_k7100pl0m6j[1] __attribute__((aligned(8)));
extern const gm_k7av5nr6efq_t gm_k7av5nr6efq[1] __attribute__((aligned(8)));
extern const gm_k7h6ruia03c_t gm_k7h6ruia03c[1] __attribute__((aligned(8)));
extern const gm_k8d3up6q2c1_t gm_k8d3up6q2c1[1] __attribute__((aligned(8)));
extern const gm_k9mdkfmp2n5_t gm_k9mdkfmp2n5[1] __attribute__((aligned(8)));
extern const gm_ka9fmtg901n_t gm_ka9fmtg901n[1] __attribute__((aligned(8)));
extern const gm_kaejseosuce_t gm_kaejseosuce[1] __attribute__((aligned(8)));
extern const gm_kav3reoss9d_t gm_kav3reoss9d[1] __attribute__((aligned(8)));
extern const gm_kb1a8dku5fe_t gm_kb1a8dku5fe[1] __attribute__((aligned(8)));
extern const gm_kc8c53d0lj2_t gm_kc8c53d0lj2[1] __attribute__((aligned(8)));
extern const gm_kccmg37mati_t gm_kccmg37mati[1] __attribute__((aligned(8)));
extern const gm_kcffn65v9u5_t gm_kcffn65v9u5[1] __attribute__((aligned(8)));
extern const gm_kdtfsvat7kf_t gm_kdtfsvat7kf[1] __attribute__((aligned(8)));
extern const gm_kesfr4aoiaq_t gm_kesfr4aoiaq[1] __attribute__((aligned(8)));
extern const gm_kfjkh3t2qbp_t gm_kfjkh3t2qbp[1] __attribute__((aligned(8)));
extern const gm_kfrjgnet54l_t gm_kfrjgnet54l[1] __attribute__((aligned(8)));
extern const gm_kgbld7ssi0e_t gm_kgbld7ssi0e[1] __attribute__((aligned(8)));
extern const uint8_t gm_kgpjjm31s7h[20] __attribute__((aligned(4)));
extern const gm_kh7kpecsvat_t gm_kh7kpecsvat[1] __attribute__((aligned(8)));
extern const gm_kjgls74n7fk_t gm_kjgls74n7fk[1] __attribute__((aligned(8)));
extern const gm_kjnp2i2crqo_t gm_kjnp2i2crqo[1] __attribute__((aligned(8)));
extern const gm_kjpj62299c3_t gm_kjpj62299c3[1] __attribute__((aligned(8)));
extern const gm_kkmrp142o81_t gm_kkmrp142o81[1] __attribute__((aligned(8)));
extern const gm_km2h9cfigrc_t gm_km2h9cfigrc[1] __attribute__((aligned(8)));
extern const gm_km5ch4e1ot0_t gm_km5ch4e1ot0[1] __attribute__((aligned(8)));
extern const gm_kmdlrbapk84_t gm_kmdlrbapk84[1] __attribute__((aligned(8)));
extern const gm_kmmldkuarq6_t gm_kmmldkuarq6[1] __attribute__((aligned(8)));
extern const gm_kmu1g9o81cs_t gm_kmu1g9o81cs[1] __attribute__((aligned(8)));
extern const gm_knjsqqlgqbb_t gm_knjsqqlgqbb[1] __attribute__((aligned(8)));
extern const gm_kpd3g2phao3_t gm_kpd3g2phao3[1] __attribute__((aligned(8)));
extern const gm_kqljs3rcgho_t gm_kqljs3rcgho[1] __attribute__((aligned(8)));
extern const gm_krega2g0qoa_t gm_krega2g0qoa[1] __attribute__((aligned(8)));
extern const gm_krsl02idpsp_t gm_krsl02idpsp[1] __attribute__((aligned(8)));
extern const gm_kt94m86uiu0_t gm_kt94m86uiu0[1] __attribute__((aligned(8)));
extern const gm_ku0gndq25m1_t gm_ku0gndq25m1[1] __attribute__((aligned(8)));
extern const uint8_t gm_s01tfkbjoijgc[23];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s078u1763sqk3[11];
extern const uint8_t gm_s089if5c0b668[6];
extern const uint8_t gm_s08olofbep0dd[14];
extern const uint8_t gm_s08sdh8q6l3vj[49];
extern const uint8_t gm_s09fhtm8l4rep[4];
extern const uint8_t gm_s09kb7r6d0v39[103];
extern const uint8_t gm_s0adesbq24e9u[6];
extern const uint8_t gm_s0b795193rvs2[7];
extern const uint8_t gm_s0c4i5le3mc2l[23];
extern const uint8_t gm_s0fdurfqutrtc[28];
extern const uint8_t gm_s0fim1krogkdi[18];
extern const uint8_t gm_s0ghv8aql4j5t[19];
extern const uint8_t gm_s0h2dl2t3n8dh[25];
extern const uint8_t gm_s0kbmt1jdfkkg[14];
extern const uint8_t gm_s0kc1hjsjf2hu[11];
extern const uint8_t gm_s0ku6rqnajsui[24];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m7e0jf69c0n[30];
extern const uint8_t gm_s0m9d22aen6f8[2];
extern const uint8_t gm_s0nnk79up541r[32];
extern const uint8_t gm_s0o7vd7c4v5il[11];
extern const uint8_t gm_s0of2eragnise[6];
extern const uint8_t gm_s0oocf03eil44[6];
extern const uint8_t gm_s0pi0emdqd3vb[2];
extern const uint8_t gm_s0s45q9kur545[15];
extern const uint8_t gm_s0sgp82v8se7l[11];
extern const uint8_t gm_s0tnnm2dhgmh2[25];
extern const uint8_t gm_s0uf57646drba[14];
extern const uint8_t gm_s10c6kdop6107[76];
extern const uint8_t gm_s10l07v2dk5hf[33];
extern const uint8_t gm_s11aakm4d1c2s[19];
extern const uint8_t gm_s11b339fv56g1[13];
extern const uint8_t gm_s11md0m8iil36[10];
extern const uint8_t gm_s13hosdv3k3g6[21];
extern const uint8_t gm_s18773ijuej6p[26];
extern const uint8_t gm_s197lbpp098pv[9];
extern const uint8_t gm_s19b1clm86vfo[100];
extern const uint8_t gm_s19jg4ct3aq11[6];
extern const uint8_t gm_s1ao1bhvv2j2o[12];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1crsce68cmnd[20];
extern const uint8_t gm_s1dbalh500fhn[7];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1faagcukkgns[10];
extern const uint8_t gm_s1gm43jp1jqr0[89];
extern const uint8_t gm_s1hud20mvj11b[37];
extern const uint8_t gm_s1i48s61oiget[34];
extern const uint8_t gm_s1ifsll95v5t9[6];
extern const uint8_t gm_s1jim1okq5o2b[192];
extern const uint8_t gm_s1k6hjlk39gcr[77];
extern const uint8_t gm_s1k6vrpuaktdj[13];
extern const uint8_t gm_s1karb2397v3p[20];
extern const uint8_t gm_s1lvtjpshteb3[11];
extern const uint8_t gm_s1ovafc1al0fu[58];
extern const uint8_t gm_s1p9digtc20ub[7];
extern const uint8_t gm_s1q9ms0kviddj[4];
extern const uint8_t gm_s1qa92o15tnkc[61];
extern const uint8_t gm_s1tdsk62jj75n[8];
extern const uint8_t gm_s1u0m6lm5u1su[7];
extern const uint8_t gm_s1u3jp3kbt7m6[81];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s22tv9c5r20tl[4];
extern const uint8_t gm_s23ifilt9knnp[18];
extern const uint8_t gm_s23lfljk9icjn[9];
extern const uint8_t gm_s2431f6f423u2[21];
extern const uint8_t gm_s24qpbg6rctcd[17];
extern const uint8_t gm_s26219ruuua5s[19];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s276s8986o4r3[23];
extern const uint8_t gm_s288c9ppq3g1d[8];
extern const uint8_t gm_s28fmt6o4roj7[10];
extern const uint8_t gm_s297r0ooe1bmq[29];
extern const uint8_t gm_s2aj4fqmgmn1n[67];
extern const uint8_t gm_s2b7lcpvalpdu[14];
extern const uint8_t gm_s2e8f3kbqd64n[34];
extern const uint8_t gm_s2jg45h85jjgj[37];
extern const uint8_t gm_s2jvv6mjt9vs3[13];
extern const uint8_t gm_s2k1ajrnodb02[23];
extern const uint8_t gm_s2ke5iso9cho7[18];
extern const uint8_t gm_s2keeidsqic9l[41];
extern const uint8_t gm_s2kieedtscsk1[12];
extern const uint8_t gm_s2lhokjucfplm[10];
extern const uint8_t gm_s2mvbldeg43ph[9];
extern const uint8_t gm_s2n2ugogq2cq2[24];
extern const uint8_t gm_s2ndavmvvcoki[8];
extern const uint8_t gm_s2qk17n09116b[14];
extern const uint8_t gm_s2rbapbbig1pe[19];
extern const uint8_t gm_s2s2hv5oav6fb[29];
extern const uint8_t gm_s2t6ld4n1pdgu[5];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s2upl3ge3hsl1[141];
extern const uint8_t gm_s2v5amvfkfoll[3];
extern const uint8_t gm_s2vme195ddtm7[25];
extern const uint8_t gm_s32l7kj5l0sls[7];
extern const uint8_t gm_s32vm0u5vgiu5[18];
extern const uint8_t gm_s338jbcmhh92n[20];
extern const uint8_t gm_s33esn1pg9lma[12];
extern const uint8_t gm_s34hhp1ucrags[12];
extern const uint8_t gm_s37otbiaffdaa[25];
extern const uint8_t gm_s38cjdjl7n99k[10];
extern const uint8_t gm_s38n4b5q0dbil[45];
extern const uint8_t gm_s38t0si42sbdd[49];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3a91i4ku76eo[81];
extern const uint8_t gm_s3bfo4sq48nsb[5];
extern const uint8_t gm_s3bgi1rlb5ne1[8];
extern const uint8_t gm_s3c7ikv4cpqg1[13];
extern const uint8_t gm_s3ctc5s6dfd88[138];
extern const uint8_t gm_s3cub60pav1m9[9];
extern const uint8_t gm_s3d91jdjen8gc[8];
extern const uint8_t gm_s3dhhc4laniae[22];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3h0nu57fkvj0[83];
extern const uint8_t gm_s3h586tvdle6o[31];
extern const uint8_t gm_s3ia9jm7npe6t[10];
extern const uint8_t gm_s3iij9a939gcv[15];
extern const uint8_t gm_s3jsp2rrpele3[27];
extern const uint8_t gm_s3kl1k5emjcbr[11];
extern const uint8_t gm_s3ks2qlmjeh74[11];
extern const uint8_t gm_s3mmpurhmitlr[46];
extern const uint8_t gm_s3nauht3nggr8[13];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p4vlg0qjpu0[46];
extern const uint8_t gm_s3p65h6c1goi8[8];
extern const uint8_t gm_s3p7j3gd0dpvd[56];
extern const uint8_t gm_s3pmm119d0kjq[16];
extern const uint8_t gm_s3r30is28j603[29];
extern const uint8_t gm_s3s3f51deldvl[16];
extern const uint8_t gm_s3sfk8t93kgsv[13];
extern const uint8_t gm_s3tpa8q2q7llg[17];
extern const uint8_t gm_s3ukoldgd7ran[24];
extern const uint8_t gm_s416f45d95c6h[14];
extern const uint8_t gm_s41hgnc3bjqnb[10];
extern const uint8_t gm_s42bvs5l5hcla[4];
extern const uint8_t gm_s42pvrkgmckub[58];
extern const uint8_t gm_s43j3q24pq7de[26];
extern const uint8_t gm_s472t5rs14ilt[6];
extern const uint8_t gm_s476hgsnn8633[47];
extern const uint8_t gm_s48ncm4g2ta6d[21];
extern const uint8_t gm_s4a1r52bl6d5j[87];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4aqikl44lhv8[4];
extern const uint8_t gm_s4cm3nbv0nhtk[21];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4hp8mhves75a[41];
extern const uint8_t gm_s4j8b9h5ufqto[21];
extern const uint8_t gm_s4k2ktjht9l4a[13];
extern const uint8_t gm_s4k7tmsh4glbh[77];
extern const uint8_t gm_s4minps7q6ask[13];
extern const uint8_t gm_s4nquq7iq8v5h[29];
extern const uint8_t gm_s4oe0saj3kisl[14];
extern const uint8_t gm_s4ou57tmjn6c7[39];
extern const uint8_t gm_s4s2jmdaisbov[7];
extern const uint8_t gm_s4srjt2tusqhn[30];
extern const uint8_t gm_s4u8fr1tm8vl7[40];
extern const uint8_t gm_s4v79i9dr6g9q[62];
extern const uint8_t gm_s50l7uhgcnu1t[7];
extern const uint8_t gm_s50pmptf3idds[2];
extern const uint8_t gm_s50qkjucptpgl[8];
extern const uint8_t gm_s50se4flik7p8[108];
extern const uint8_t gm_s50uau4el7or4[17];
extern const uint8_t gm_s514u4evks75f[21];
extern const uint8_t gm_s54fgk81cum2e[18];
extern const uint8_t gm_s557bv2sfqcom[6];
extern const uint8_t gm_s55r3h2o81vet[40];
extern const uint8_t gm_s56ntjkdhhepu[4];
extern const uint8_t gm_s579fb7l5l6df[3];
extern const uint8_t gm_s584medjf11u9[20];
extern const uint8_t gm_s58ndvsqjhesf[6];
extern const uint8_t gm_s5a75jn8pgi3q[115];
extern const uint8_t gm_s5aibq2lvbrkq[5];
extern const uint8_t gm_s5am6q24h0f63[11];
extern const uint8_t gm_s5bfofp3bg4br[9];
extern const uint8_t gm_s5c2dq7jchqnm[9];
extern const uint8_t gm_s5canj68rh06r[18];
extern const uint8_t gm_s5dbqnns2epkg[6];
extern const uint8_t gm_s5el4up5fp2qc[45];
extern const uint8_t gm_s5gff7p92h71s[16];
extern const uint8_t gm_s5herb5iq95im[5];
extern const uint8_t gm_s5hp4n46rtp6j[15];
extern const uint8_t gm_s5ig1palheijd[75];
extern const uint8_t gm_s5j185b1e4leb[89];
extern const uint8_t gm_s5k4jvr23rbdi[11];
extern const uint8_t gm_s5ke7eq8tl5gm[427];
extern const uint8_t gm_s5kvaetfehsvi[13];
extern const uint8_t gm_s5m9qimbv7e8k[3];
extern const uint8_t gm_s5nevcp0esjvp[5];
extern const uint8_t gm_s5oj5tt98lg5o[17];
extern const uint8_t gm_s5r4lidhg0cfv[64];
extern const uint8_t gm_s5s0ahr8bl55p[12];
extern const uint8_t gm_s5ve9r6iab8ga[26];
extern const uint8_t gm_s60adpphft7s5[5];
extern const uint8_t gm_s60bni5maq4df[12];
extern const uint8_t gm_s61h006kvv5be[72];
extern const uint8_t gm_s61upj6a9rej6[22];
extern const uint8_t gm_s62k5o20indcj[12];
extern const uint8_t gm_s63vjuo83pn20[15];
extern const uint8_t gm_s64s5a4ht3148[69];
extern const uint8_t gm_s65abge0a786m[10];
extern const uint8_t gm_s65fsr1v7i389[135];
extern const uint8_t gm_s65pat8dude50[6];
extern const uint8_t gm_s665egn7knigb[34];
extern const uint8_t gm_s66f1c3vfs9g1[87];
extern const uint8_t gm_s66k76ki3e7an[22];
extern const uint8_t gm_s66uvortgrtsg[4];
extern const uint8_t gm_s670np414hdkp[8];
extern const uint8_t gm_s67ageh0k9eft[13];
extern const uint8_t gm_s67u0doc4hbec[7];
extern const uint8_t gm_s68avpqal8nbc[12];
extern const uint8_t gm_s68rktnu8slfa[25];
extern const uint8_t gm_s698sbcv3nmjk[69];
extern const uint8_t gm_s69k18vq2gid8[12];
extern const uint8_t gm_s6b2qpq3tgsj8[12];
extern const uint8_t gm_s6bmkes68nfio[5];
extern const uint8_t gm_s6btsj90mfdi5[35];
extern const uint8_t gm_s6d57grm686e3[27];
extern const uint8_t gm_s6fmmm148r6o3[12];
extern const uint8_t gm_s6gnskloov1dv[15];
extern const uint8_t gm_s6i2cgc2057sp[5];
extern const uint8_t gm_s6kdg7lm3oo3m[51];
extern const uint8_t gm_s6kdguemseq5l[13];
extern const uint8_t gm_s6l0iqp1ptptl[17];
extern const uint8_t gm_s6onaq2s55ppu[13];
extern const uint8_t gm_s6peoato8pau5[13];
extern const uint8_t gm_s6r46262afe2h[7];
extern const uint8_t gm_s6s96daqmhcs9[2];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6vfshjjhk2g7[19];
extern const uint8_t gm_s6vtoqhgjb0nd[6];
extern const uint8_t gm_s70j71mp70pdq[14];
extern const uint8_t gm_s70nlbtnmugoc[10];
extern const uint8_t gm_s73cunn109dv3[36];
extern const uint8_t gm_s78lhtg84qh95[9];
extern const uint8_t gm_s797e8kr2a9qh[14];
extern const uint8_t gm_s79dkmc2rhan7[12];
extern const uint8_t gm_s7ch91qn11t34[25];
extern const uint8_t gm_s7cu46p71mpq7[19];
extern const uint8_t gm_s7f3pdsji9g3a[9];
extern const uint8_t gm_s7f5nb5ejt9b5[8];
extern const uint8_t gm_s7hndfpk1u0p0[7];
extern const uint8_t gm_s7i24voprblej[7];
extern const uint8_t gm_s7ilf06vf0fi1[22];
extern const uint8_t gm_s7im9k37lc87k[52];
extern const uint8_t gm_s7l5ja8irjnif[53];
extern const uint8_t gm_s7mq585fepqnh[6];
extern const uint8_t gm_s7nelggmsos42[27];
extern const uint8_t gm_s7nt72u848oha[28];
extern const uint8_t gm_s7rco5oqv70vi[13];
extern const uint8_t gm_s7st0fkehmujt[69];
extern const uint8_t gm_s805anh9k3rr5[7];
extern const uint8_t gm_s80bjhkp33t2a[5];
extern const uint8_t gm_s80tqs0e3u7de[11];
extern const uint8_t gm_s823123ng02vo[44];
extern const uint8_t gm_s86bd4orcs15b[7];
extern const uint8_t gm_s87c4jti7ujk5[31];
extern const uint8_t gm_s87g1ufoaqi74[8];
extern const uint8_t gm_s894fmp947sfb[22];
extern const uint8_t gm_s89ntm9oqg9m0[12];
extern const uint8_t gm_s8av0350tfnk3[20];
extern const uint8_t gm_s8av3ru5o85v4[6];
extern const uint8_t gm_s8becutukvgrh[17];
extern const uint8_t gm_s8dbdqj1sqibj[3];
extern const uint8_t gm_s8e72gdumihb1[7];
extern const uint8_t gm_s8f79vro3364s[15];
extern const uint8_t gm_s8fhmkhb94g4l[8];
extern const uint8_t gm_s8hpuukc6o9qu[9];
extern const uint8_t gm_s8i9bf0gcovf8[10];
extern const uint8_t gm_s8kki44ucv73v[11];
extern const uint8_t gm_s8lpasdulkmbv[28];
extern const uint8_t gm_s8n08u0jdt15m[14];
extern const uint8_t gm_s8ovik98r39ct[13];
extern const uint8_t gm_s8p032eorpf80[3];
extern const uint8_t gm_s8p6h6db1ftub[32];
extern const uint8_t gm_s8qfjbcmma6kj[11];
extern const uint8_t gm_s8tcfoh4csv95[21];
extern const uint8_t gm_s8uchl9nh4d11[33];
extern const uint8_t gm_s8uplmiglsqkm[15];
extern const uint8_t gm_s8vc2vnteckpm[21];
extern const uint8_t gm_s94n39ltlvmhe[36];
extern const uint8_t gm_s95g98ft0cnt1[155];
extern const uint8_t gm_s96uiluq5ufvd[66];
extern const uint8_t gm_s9b7nekk74u38[3];
extern const uint8_t gm_s9c940lbo8hk3[53];
extern const uint8_t gm_s9cb55ipdnrli[15];
extern const uint8_t gm_s9f64e3btnh0a[118];
extern const uint8_t gm_s9fseescjm8u4[25];
extern const uint8_t gm_s9g30d9lksra5[3];
extern const uint8_t gm_s9hst152mpfjl[42];
extern const uint8_t gm_s9j65lfldjn8j[20];
extern const uint8_t gm_s9jmloct2mk5m[11];
extern const uint8_t gm_s9jrvf2ogt807[17];
extern const uint8_t gm_s9kj8vgi6430a[6];
extern const uint8_t gm_s9krd4pni7gv1[6];
extern const uint8_t gm_s9lpec5ab0tsm[111];
extern const uint8_t gm_s9ocqto6ckbos[58];
extern const uint8_t gm_s9omga3p3drmu[51];
extern const uint8_t gm_s9r72jgd5hb05[5];
extern const uint8_t gm_s9rkpo2ljmui9[50];
extern const uint8_t gm_s9sif80bjh9f7[12];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa0v8gm4bta6i[41];
extern const uint8_t gm_sa29n3fkrpbdt[24];
extern const uint8_t gm_sa2pnk1jujp5p[23];
extern const uint8_t gm_sa39uag0oed9a[16];
extern const uint8_t gm_sa5kad76tohle[3];
extern const uint8_t gm_sa5t0l8iu2ukd[3];
extern const uint8_t gm_sa68th8jv179j[9];
extern const uint8_t gm_sa70lf0p32gn5[28];
extern const uint8_t gm_sa7fm83sqt8aa[16];
extern const uint8_t gm_sa8dse4jk5ibv[10];
extern const uint8_t gm_sa9kmm3ih11r5[28];
extern const uint8_t gm_sa9sfrgc5vaao[5];
extern const uint8_t gm_saab9e9ochkfq[56];
extern const uint8_t gm_saboia5lj6k59[43];
extern const uint8_t gm_sacrl98mg5g43[121];
extern const uint8_t gm_sagh6he4teq7l[9];
extern const uint8_t gm_saicih5tjo4fl[43];
extern const uint8_t gm_saimepa8bfkkm[3];
extern const uint8_t gm_saja5hcbljm83[5];
extern const uint8_t gm_sajefbn69vf76[12];
extern const uint8_t gm_sajv8cd7k86pe[3];
extern const uint8_t gm_san3q9ul7snd0[22];
extern const uint8_t gm_sanq51h4cqdch[36];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saojtqmfeak72[8];
extern const uint8_t gm_sarl8beoguiit[20];
extern const uint8_t gm_sasea0sobfkrs[8];
extern const uint8_t gm_sasnane8pan26[33];
extern const uint8_t gm_savb5oasie77f[37];
extern const uint8_t gm_sb02cov56i977[8];
extern const uint8_t gm_sb03flnhs22vb[3];
extern const uint8_t gm_sb1t57j9241lh[74];
extern const uint8_t gm_sb23l4chfnd3f[10];
extern const uint8_t gm_sb26s4qotngkv[27];
extern const uint8_t gm_sb33sthvnbnb9[23];
extern const uint8_t gm_sb36bkunl16pp[22];
extern const uint8_t gm_sb4m5qm2daehm[22];
extern const uint8_t gm_sb5avtmeu66m7[144];
extern const uint8_t gm_sb5j6apm5mfoq[31];
extern const uint8_t gm_sb5s85si25i3o[24];
extern const uint8_t gm_sb6bik10m4ppo[74];
extern const uint8_t gm_sb77prkml0t3e[15];
extern const uint8_t gm_sb9ccvcdlp6nm[25];
extern const uint8_t gm_sbc0kjtg5aiab[5];
extern const uint8_t gm_sbdfikdtgvq9q[28];
extern const uint8_t gm_sbdp6ovojv1tg[10];
extern const uint8_t gm_sbe7dr7t400bh[16];
extern const uint8_t gm_sbfrljd432t1u[18];
extern const uint8_t gm_sbg7brok07hu6[26];
extern const uint8_t gm_sbgcf6rjaqh5h[8];
extern const uint8_t gm_sbgdbpkf33nsc[30];
extern const uint8_t gm_sbj0273u8beka[7];
extern const uint8_t gm_sbkvg92fcs669[45];
extern const uint8_t gm_sblc8khk4n1ob[24];
extern const uint8_t gm_sbnl5kqr464tc[21];
extern const uint8_t gm_sbo7sr73hvg7d[10];
extern const uint8_t gm_sbqk0qmd2ampu[37];
extern const uint8_t gm_sc4hsc9atc69r[33];
extern const uint8_t gm_sc4uc8von90he[6];
extern const uint8_t gm_sc6celu0e642t[6];
extern const uint8_t gm_sc6gojr5sjib4[21];
extern const uint8_t gm_sc6nsutadoi3n[11];
extern const uint8_t gm_sc8obklajb0e7[40];
extern const uint8_t gm_sc9hsbhe0l538[7];
extern const uint8_t gm_scar79rh7pbib[5];
extern const uint8_t gm_scdj734mhh9f0[17];
extern const uint8_t gm_scffrkp2h220o[5];
extern const uint8_t gm_schmp66oj2del[6];
extern const uint8_t gm_schoa5c6an89v[9];
extern const uint8_t gm_sciq0a78hirud[25];
extern const uint8_t gm_scj0sm2kpivk4[9];
extern const uint8_t gm_scm8bbesu239t[5];
extern const uint8_t gm_scmaavulfehmr[5];
extern const uint8_t gm_sco971hnpq7nk[49];
extern const uint8_t gm_scq4euv50rrhr[61];
extern const uint8_t gm_scs1evojsik8q[4];
extern const uint8_t gm_scsdqfqbhsgef[11];
extern const uint8_t gm_scse5dtccd9vf[51];
extern const uint8_t gm_sct8p36kk9r5q[5];
extern const uint8_t gm_sctncmc9osip3[47];
extern const uint8_t gm_scv3jvaidk3vn[21];
extern const uint8_t gm_scv8i3jrgh2rk[65];
extern const uint8_t gm_scvj6up3gbolp[25];
extern const uint8_t gm_sd00cc6js4td5[7];
extern const uint8_t gm_sd0tq5rd4pqro[64];
extern const uint8_t gm_sd2g8d0vbj98u[7];
extern const uint8_t gm_sd6a57g2jmtks[11];
extern const uint8_t gm_sd6gna8nkqir4[4];
extern const uint8_t gm_sd7spmqdlcohl[25];
extern const uint8_t gm_sd9i4iia5r4dp[72];
extern const uint8_t gm_sd9ri1vmgds82[9];
extern const uint8_t gm_sdb0r861se9vc[6];
extern const uint8_t gm_sdbekdpro29kh[39];
extern const uint8_t gm_sdd3tgfm6qqms[22];
extern const uint8_t gm_sdealia24icjj[40];
extern const uint8_t gm_sdgvv61taqc3d[11];
extern const uint8_t gm_sdhelph0q09tv[5];
extern const uint8_t gm_sdl557c0gjrbv[10];
extern const uint8_t gm_sdl8tumkl2cie[24];
extern const uint8_t gm_sdmle2qsm85vh[11];
extern const uint8_t gm_sdn29sm6otltb[53];
extern const uint8_t gm_sdnc8nilmmql1[23];
extern const uint8_t gm_sdpmg51hc7l8e[13];
extern const uint8_t gm_sdrh6rlrqbvvo[17];
extern const uint8_t gm_sds0tnbefk9cl[20];
extern const uint8_t gm_sds1asc07m30k[16];
extern const uint8_t gm_sdt2alvv2h6jh[48];
extern const uint8_t gm_sdupocj1qjnur[7];
extern const uint8_t gm_sdvuu27hpddqp[11];
extern const uint8_t gm_se01en57ticrr[33];
extern const uint8_t gm_se065qepctbj3[12];
extern const uint8_t gm_se0ivu8cf46o8[12];
extern const uint8_t gm_se4629k8oa1uo[2];
extern const uint8_t gm_se48mcej0nimj[16];
extern const uint8_t gm_se4kub9a3omhd[5];
extern const uint8_t gm_se5118fq98e06[88];
extern const uint8_t gm_se62a9dc1ni8g[16];
extern const uint8_t gm_seaesh4v4toj4[76];
extern const uint8_t gm_seb76g152eseg[4];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_see8vnu57d7bv[62];
extern const uint8_t gm_sefndhhn10fqn[15];
extern const uint8_t gm_seftt830rf80r[30];
extern const uint8_t gm_segi0grro9d8j[76];
extern const uint8_t gm_sej7fch3vkla7[24];
extern const uint8_t gm_sejhkdc432rod[11];
extern const uint8_t gm_semf7otcecc6i[5];
extern const uint8_t gm_semhbv8seph85[21];
extern const uint8_t gm_seo41mk3n3ro5[13];
extern const uint8_t gm_seohfka1b0c2g[47];
extern const uint8_t gm_seosa3iobfc09[35];
extern const uint8_t gm_seqrg7cf0sejb[33];
extern const uint8_t gm_sesj9tqqcsas0[6];
extern const uint8_t gm_seuvbccnpe8q7[9];
extern const uint8_t gm_sf00qdbn1q8j8[9];
extern const uint8_t gm_sf3f9da3960bu[6];
extern const uint8_t gm_sf6ug774thos9[15];
extern const uint8_t gm_sf76hs71uqrav[11];
extern const uint8_t gm_sf8bp31mrq32l[19];
extern const uint8_t gm_sf9a2kg3eo1gs[2];
extern const uint8_t gm_sfbtgpom3l6k2[5];
extern const uint8_t gm_sfd839bbgsa7s[63];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfde9lsgge1ld[26];
extern const uint8_t gm_sfedli7gcvnhg[13];
extern const uint8_t gm_sffaaft3ajevm[14];
extern const uint8_t gm_sffcmqsfdatal[47];
extern const uint8_t gm_sfht1gt5dn60n[11];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_sfir6p8a22i6s[31];
extern const uint8_t gm_sfjsmf1lebgp7[14];
extern const uint8_t gm_sfkqvfksmp538[15];
extern const uint8_t gm_sfm8ps2e26dh1[3];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfms0h2mph067[11];
extern const uint8_t gm_sfpnp190uvmtl[59];
extern const uint8_t gm_sfq37b3iv0k5h[27];
extern const uint8_t gm_sfq7jo2sems7g[7];
extern const uint8_t gm_sfurr787jvkcg[6];
extern const uint8_t gm_sfvnlkgl40moh[72];
extern const uint8_t gm_sg027ftm3ja87[33];
extern const uint8_t gm_sg0bllfnuem4g[7];
extern const uint8_t gm_sg26if17vtome[23];
extern const uint8_t gm_sg2vbd3ovv0d3[5];
extern const uint8_t gm_sg3453glm1u32[14];
extern const uint8_t gm_sg398rgmck67b[4];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg6dkeojalp6f[14];
extern const uint8_t gm_sg71mqv9mtu78[33];
extern const uint8_t gm_sg87p4r5apham[36];
extern const uint8_t gm_sg90vqvamkjbo[11];
extern const uint8_t gm_sgaj4glha8q4e[3];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgde423clem3e[48];
extern const uint8_t gm_sgdk0atob5av0[6];
extern const uint8_t gm_sgetvvdiqkhsm[18];
extern const uint8_t gm_sggtjelvr2g5r[36];
extern const uint8_t gm_sghhr4l4ghq7g[11];
extern const uint8_t gm_sgigddulmkc6c[7];
extern const uint8_t gm_sgiqpj781s1a9[36];
extern const uint8_t gm_sgjc0ebf56hf4[8];
extern const uint8_t gm_sgksioc7kn741[22];
extern const uint8_t gm_sgktm44r9e4ua[6];
extern const uint8_t gm_sgmcjv273u32m[11];
extern const uint8_t gm_sgmt0q35kl6hc[5];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgo9an2jqt4mr[13];
extern const uint8_t gm_sgosg5fctcl72[17];
extern const uint8_t gm_sgpp0p44ddknc[76];
extern const uint8_t gm_sgqiqbh7crlc5[30];
extern const uint8_t gm_sgrd6s4kl4dhp[29];
extern const uint8_t gm_sgtu622jht4g2[51];
extern const uint8_t gm_sgva3apqq9jo2[68];
extern const uint8_t gm_sh4ufq9bak51r[13];
extern const uint8_t gm_sh5ra2kp19n42[19];
extern const uint8_t gm_sh73qi8la90tp[15];
extern const uint8_t gm_sh7j5igqqg1id[10];
extern const uint8_t gm_sh8fu37sl1p5b[9];
extern const uint8_t gm_sh8l62ma11hq5[70];
extern const uint8_t gm_sh90fjlgqrlfc[7];
extern const uint8_t gm_shbfu7hj4uhkt[16];
extern const uint8_t gm_shc54lihdjk4k[7];
extern const uint8_t gm_shcail1g86pp0[26];
extern const uint8_t gm_shegjaqlm0lfo[7];
extern const uint8_t gm_shem79vgdue54[5];
extern const uint8_t gm_shfckrpors679[49];
extern const uint8_t gm_shfvspt8ngibo[19];
extern const uint8_t gm_shh1o4s8a63l8[59];
extern const uint8_t gm_shhn92c601tgo[29];
extern const uint8_t gm_shhr1hlq1ethc[4];
extern const uint8_t gm_shi1s7rq8m35t[40];
extern const uint8_t gm_shiou53sllrls[29];
extern const uint8_t gm_shq1mm68lo6j8[15];
extern const uint8_t gm_shqo0ddctipkm[128];
extern const uint8_t gm_shr4oir69c7p9[28];
extern const uint8_t gm_shs3h5luaen9l[4];
extern const uint8_t gm_shsejn3970c4p[10];
extern const uint8_t gm_sht50491g5jgu[31];
extern const uint8_t gm_si1b582k23708[50];
extern const uint8_t gm_si2ih874n1gou[10];
extern const uint8_t gm_si3r4kcu7q6os[8];
extern const uint8_t gm_si4l87dl4tpkq[8];
extern const uint8_t gm_si7qr0n937hiq[7];
extern const uint8_t gm_si8s9ids0otre[44];
extern const uint8_t gm_si9au686nglna[8];
extern const uint8_t gm_si9mfda4b719e[63];
extern const uint8_t gm_siabpto2siqmj[7];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sibidb2jab0ss[14];
extern const uint8_t gm_siddm9qkt382a[15];
extern const uint8_t gm_sie82oc0ua5dm[3];
extern const uint8_t gm_sifiecpi6vdsm[11];
extern const uint8_t gm_sigac1ehmei1f[69];
extern const uint8_t gm_sigmhs8muccg1[28];
extern const uint8_t gm_sihclrdudbhkh[9];
extern const uint8_t gm_sijc9cvc14bto[9];
extern const uint8_t gm_sijukd7vsocnt[68];
extern const uint8_t gm_sikqkdam858o0[42];
extern const uint8_t gm_sinve1cmean4f[24];
extern const uint8_t gm_sio9tu2ig98ap[21];
extern const uint8_t gm_siph7o6oug1g2[14];
extern const uint8_t gm_sir0litoa3fk0[18];
extern const uint8_t gm_sisa53plcfedi[14];
extern const uint8_t gm_siscc5ella8ma[4];
extern const uint8_t gm_sisjhd4gebqhp[25];
extern const uint8_t gm_sispshg9ka3u6[9];
extern const uint8_t gm_sit3l66j8oc1f[47];
extern const uint8_t gm_sitmblfjqgruh[9];
extern const uint8_t gm_siutthg031g03[63];
extern const uint8_t gm_sivm2ee5886a0[8];
extern const uint8_t gm_sj1gcl0qo4i9p[7];
extern const uint8_t gm_sj2a9rjbqmk4h[8];
extern const uint8_t gm_sj3hbujq15pbp[26];
extern const uint8_t gm_sj5fh226119gq[14];
extern const uint8_t gm_sj6enltl2qi3c[21];
extern const uint8_t gm_sj6ih18t5qqaf[36];
extern const uint8_t gm_sj7kfef17i9q2[9];
extern const uint8_t gm_sj9gifktk2hlk[64];
extern const uint8_t gm_sj9krj49k3580[10];
extern const uint8_t gm_sjaeqf6f3s51a[45];
extern const uint8_t gm_sjbb259gf4uuc[8];
extern const uint8_t gm_sjbl17pjsjm48[5];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdmecn43mg7g[5];
extern const uint8_t gm_sjegrp8u9r3n3[8];
extern const uint8_t gm_sjg14535b6ovp[41];
extern const uint8_t gm_sjgthhe77q9kr[41];
extern const uint8_t gm_sjhccr3h0np2l[15];
extern const uint8_t gm_sjhhuab713r3m[34];
extern const uint8_t gm_sjibpf3glbc54[9];
extern const uint8_t gm_sjifgfpiu6k52[6];
extern const uint8_t gm_sjj9tpks5ph4n[9];
extern const uint8_t gm_sjjcm6bafumir[47];
extern const uint8_t gm_sjjehkhgpkn3v[10];
extern const uint8_t gm_sjltai3b82h79[4];
extern const uint8_t gm_sjm9r4dj90vdb[13];
extern const uint8_t gm_sjmqausipumva[26];
extern const uint8_t gm_sjnvtll1pqkj7[11];
extern const uint8_t gm_sjoj5mss14s83[6];
extern const uint8_t gm_sjpvc4ek9dber[39];
extern const uint8_t gm_sjr44k79a48mq[4];
extern const uint8_t gm_sjss7bbpj9st7[13];
extern const uint8_t gm_sjt80svms9hb2[5];
extern const uint8_t gm_sjviirpelj2et[26];
extern const uint8_t gm_sk024chguo1g1[9];
extern const uint8_t gm_sk2jetusccfle[14];
extern const uint8_t gm_sk3630dksnfoh[24];
extern const uint8_t gm_sk4o1ubsubhl4[56];
extern const uint8_t gm_sk50arqpf74k6[6];
extern const uint8_t gm_sk6qei8r889uh[25];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk7tgk6pi62vu[14];
extern const uint8_t gm_skarrfopl04v8[23];
extern const uint8_t gm_skbblqa84g6pp[57];
extern const uint8_t gm_skbosgm06mmhc[57];
extern const uint8_t gm_skedh3k15mgd3[18];
extern const uint8_t gm_skf4sa94bu0sl[37];
extern const uint8_t gm_skhd03cqcl7er[28];
extern const uint8_t gm_ski6lj2hn0gg4[35];
extern const uint8_t gm_skiqr6ckq7kq3[12];
extern const uint8_t gm_skjltb6l69n5p[11];
extern const uint8_t gm_skk7g47ab1g54[20];
extern const uint8_t gm_skkpbu0t25nrh[28];
extern const uint8_t gm_skm4ndn7op5l5[14];
extern const uint8_t gm_skmddjugniqo1[51];
extern const uint8_t gm_skmh83q8fkhmc[29];
extern const uint8_t gm_skmtrg4599fcv[7];
extern const uint8_t gm_sknjdrfem70s1[15];
extern const uint8_t gm_skocj074p3r97[9];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_skp6qpvju2t5u[19];
extern const uint8_t gm_skpgi6v1lj8m9[19];
extern const uint8_t gm_skriisqpofdin[3];
extern const uint8_t gm_sktovpoobab1h[23];
extern const uint8_t gm_skuep04u7v7qb[35];
extern const uint8_t gm_sl02tfafo85hr[29];
extern const uint8_t gm_sl0eq2rejro5l[18];
extern const uint8_t gm_sl1vagqmpr8d7[42];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl4p6vo2bm2sl[15];
extern const uint8_t gm_sl52kab9m437h[74];
extern const uint8_t gm_sl5g3dl3mq5ih[48];
extern const uint8_t gm_sl69n28ucapfg[21];
extern const uint8_t gm_sl6pi8la5phb6[20];
extern const uint8_t gm_sl85qrve5cdud[31];
extern const uint8_t gm_sl9jmb4urj4ud[13];
extern const uint8_t gm_slasd9g26mfnt[12];
extern const uint8_t gm_slbgk65sat4bm[8];
extern const uint8_t gm_sld7tlsq8opg9[15];
extern const uint8_t gm_sldd44oagbb0a[10];
extern const uint8_t gm_slesj9fnpbent[24];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slh6d6uosdbkg[35];
extern const uint8_t gm_sljn8aau5qd4v[23];
extern const uint8_t gm_slkhlou8kve8h[32];
extern const uint8_t gm_slkoo2ifkem47[62];
extern const uint8_t gm_slp04vsc9cddi[49];
extern const uint8_t gm_slp60pbhoot2j[15];
extern const uint8_t gm_slpd42s8rcbm0[8];
extern const uint8_t gm_slqcnmv24s6o9[74];
extern const uint8_t gm_slqkungvid762[15];
extern const uint8_t gm_slrd70lo3b6iq[15];
extern const uint8_t gm_slsjbc1d3p61j[12];
extern const uint8_t gm_sltao39ib9870[6];
extern const uint8_t gm_sltjg0sbhbo73[13];
extern const uint8_t gm_sltvces0c7l80[14];
extern const uint8_t gm_slu92ianijdhp[7];
extern const uint8_t gm_sluaq8lcmp31d[68];
extern const uint8_t gm_sluu18b538ndr[12];
extern const uint8_t gm_sluvntf7gk99f[3];
extern const uint8_t gm_sm04823lipega[10];
extern const uint8_t gm_sm08k35r8tv0e[26];
extern const uint8_t gm_sm098sgesbjrq[55];
extern const uint8_t gm_sm0gs6tv176le[8];
extern const uint8_t gm_sm2k5tp7dtg07[4];
extern const uint8_t gm_sm2qh69a2gq0m[51];
extern const uint8_t gm_sm5ffrmin8340[10];
extern const uint8_t gm_sm7cboss659pv[51];
extern const uint8_t gm_sm7p819bg8637[13];
extern const uint8_t gm_sm9cv8e73t8v3[14];
extern const uint8_t gm_sm9e3sucstgal[9];
extern const uint8_t gm_smbbaf3n1gml2[8];
extern const uint8_t gm_smddipuf83u9j[3];
extern const uint8_t gm_smdiuajagl2mn[5];
extern const uint8_t gm_sme977fiiha9g[56];
extern const uint8_t gm_smeedfgq03cpi[3];
extern const uint8_t gm_smga32pj96fal[11];
extern const uint8_t gm_smit2phoauonm[61];
extern const uint8_t gm_smjr08rujacsf[9];
extern const uint8_t gm_smkjt85hud8qu[30];
extern const uint8_t gm_smn8ri8lgliej[29];
extern const uint8_t gm_smnk1cmb990al[7];
extern const uint8_t gm_smoo7vq99dode[9];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smqvj9ql7514n[14];
extern const uint8_t gm_smr3sbhcj1goc[7];
extern const uint8_t gm_sms4ogdvf6doh[3];
extern const uint8_t gm_smt0v9p72f507[42];
extern const uint8_t gm_smvhngj8mlfjc[13];
extern const uint8_t gm_sn06hdjl3nknj[87];
extern const uint8_t gm_sn0il8abv9oq3[8];
extern const uint8_t gm_sn2t7jm5mf8pm[5];
extern const uint8_t gm_sn4gb2qts08ck[14];
extern const uint8_t gm_sn57nkh1rblgd[62];
extern const uint8_t gm_sn5sdd3ulbsoo[13];
extern const uint8_t gm_sn5sjb95plsev[27];
extern const uint8_t gm_sn6ucl67nc68t[56];
extern const uint8_t gm_sn7pt9tc6jsgk[19];
extern const uint8_t gm_sn88c2jg5b9gv[4];
extern const uint8_t gm_sn8rsfehl79d6[52];
extern const uint8_t gm_snbhl8dsqq3ln[7];
extern const uint8_t gm_snccvgkvg2rbv[66];
extern const uint8_t gm_snf4ams51ofsv[81];
extern const uint8_t gm_snhr2rebnnkc2[22];
extern const uint8_t gm_snk5sdi9p8rv7[5];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snl38trih7qf5[19];
extern const uint8_t gm_snoer6skhrk0i[7];
extern const uint8_t gm_snp2p4l49vl56[85];
extern const uint8_t gm_snq7nu9102jlh[80];
extern const uint8_t gm_snqevmbeuqcmu[10];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_snrndjerbtt58[6];
extern const uint8_t gm_snrp4gafesl8r[26];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snset5tb694as[15];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snvn3bog96650[22];
extern const uint8_t gm_so0ilvhoi1hom[5];
extern const uint8_t gm_so1jvf7g8en80[26];
extern const uint8_t gm_so1u9tqjfpsmc[9];
extern const uint8_t gm_so1us53sh0cre[44];
extern const uint8_t gm_so3hcc3nm7078[40];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so52kt3fm9a5k[187];
extern const uint8_t gm_so7oqi7vob9ku[17];
extern const uint8_t gm_so7pbnda42pgd[9];
extern const uint8_t gm_so8aucu8dsqis[33];
extern const uint8_t gm_so8nd6coab9o7[139];
extern const uint8_t gm_so9dv7ocujp0b[15];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_sod98slk3vnra[20];
extern const uint8_t gm_soe2dc3g7da4r[14];
extern const uint8_t gm_soe4gvhg9ei97[4];
extern const uint8_t gm_soekcc5voj24d[18];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_soibsbms7vaeh[27];
extern const uint8_t gm_sojaiddkilno8[7];
extern const uint8_t gm_sokol7c4qt12p[6];
extern const uint8_t gm_solc3c2i5ui1b[18];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_soogmlptfncs1[12];
extern const uint8_t gm_sopln0aep28du[47];
extern const uint8_t gm_soqhrfmr1feii[7];
extern const uint8_t gm_soqpbc95nno1l[7];
extern const uint8_t gm_sovel03lmfl8u[9];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp1frir5agceh[99];
extern const uint8_t gm_sp2m434o2c1ha[3];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp3k6emq42nh4[10];
extern const uint8_t gm_sp4k79fckmgju[8];
extern const uint8_t gm_sp55ov14fpupk[28];
extern const uint8_t gm_sp5b2hbslij9l[5];
extern const uint8_t gm_sp5lvq92b4in0[11];
extern const uint8_t gm_sp77et3djoa12[12];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp8vnj37dd7ds[7];
extern const uint8_t gm_spaflckd9bou5[29];
extern const uint8_t gm_spfe58u39phsl[21];
extern const uint8_t gm_spffvcegd6os6[6];
extern const uint8_t gm_spg721466o4nu[108];
extern const uint8_t gm_spgdn9lqvbb1r[28];
extern const uint8_t gm_spgfhj218uj9k[8];
extern const uint8_t gm_spic5gjomd7lu[62];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spjohm68l6glq[22];
extern const uint8_t gm_spjtdqv5443th[17];
extern const uint8_t gm_spki3o9t7n682[4];
extern const uint8_t gm_spljblud8deko[66];
extern const uint8_t gm_spmhbt07q6beu[9];
extern const uint8_t gm_spmlh93537vbl[26];
extern const uint8_t gm_spn26bfbaqp3j[32];
extern const uint8_t gm_spn8bpm132g2m[19];
extern const uint8_t gm_spnj5dv4ipcud[14];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spp2t9pj35hcq[7];
extern const uint8_t gm_sppdecfevt4e8[144];
extern const uint8_t gm_sppi3p46qtdlg[16];
extern const uint8_t gm_spq5ja4c7ciga[11];
extern const uint8_t gm_sprjap6m25asa[7];
extern const uint8_t gm_spti3fu1uo0uf[17];
extern const uint8_t gm_sq1tjja67rcah[17];
extern const uint8_t gm_sq2e6tj3vu7de[10];
extern const uint8_t gm_sq2er1b8canor[13];
extern const uint8_t gm_sq2qrq8ir5ihu[8];
extern const uint8_t gm_sq68mfjf87n5h[16];
extern const uint8_t gm_sq87o4fbigdsl[17];
extern const uint8_t gm_sq8839lqmgrd7[11];
extern const uint8_t gm_sq8i3jjo6d6qr[5];
extern const uint8_t gm_sqbhgmmp8kn4m[3];
extern const uint8_t gm_sqbq94vn3heqs[49];
extern const uint8_t gm_sqd102436v4lo[9];
extern const uint8_t gm_sqjv937j0ot9s[5];
extern const uint8_t gm_sqk2n9kn6vnik[25];
extern const uint8_t gm_sqn4031c223rk[13];
extern const uint8_t gm_sqo53qdk8p225[8];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqqkkj50acup3[36];
extern const uint8_t gm_squbucrq6qmns[5];
extern const uint8_t gm_sqvb27hiolbh8[11];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr0ptel0por0o[118];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr26j6lp0gfqo[11];
extern const uint8_t gm_sr31o7m0aohvd[9];
extern const uint8_t gm_sr3kfc5vno0ft[15];
extern const uint8_t gm_sr4magk9naq4q[23];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr5dv5eplgm5r[13];
extern const uint8_t gm_sr5or4g6pm2gc[26];
extern const uint8_t gm_sr96sotfab94c[58];
extern const char gm_src08qu1nakvept[];
extern const char gm_src0o39b1dtkr0r[];
extern const char gm_src276s8986o4r3[];
extern const char gm_src2i0hs7cl3u6n[];
extern const char gm_src2j6ljeja7ilp[];
extern const char gm_src3s76fqo1a9jk[];
extern const char gm_src4a8lk7fnr77f[];
extern const char gm_src4mnsbede6fos[];
extern const char gm_src8os28n25rsa4[];
extern const char gm_src8pvk8vd1qnr1[];
extern const char gm_src93pm6ie34ftr[];
extern const char gm_srcbq9k9kvdokbf[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srccmj31cpdavh3[];
extern const char gm_srcdjp1iiokf034[];
extern const char gm_srcevv4ajdr5s4e[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfpg6jsb3cfp6[];
extern const char gm_srcfsgd7am8l08o[];
extern const char gm_srci5ni72s6oj5f[];
extern const char gm_srcj2p0e46c0b51[];
extern const char gm_srcjaa834k3ab73[];
extern const char gm_srcjeqrqq5omjoo[];
extern const char gm_srckg9scnip7e8g[];
extern const char gm_srcmi6k1ff8buo5[];
extern const char gm_srcmm27gepldtcm[];
extern const char gm_srcn623bb2dv5no[];
extern const char gm_srcne58m9cqp42d[];
extern const char gm_srcoolrp2h5hhk8[];
extern const char gm_srcq7ohh8h77bn7[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcrsgf2gf2b1dq[];
extern const char gm_srct41kcig385p4[];
extern const char gm_srct4i4cmesm57g[];
extern const char gm_srctrl6ohb62ppq[];
extern const char gm_srcv5fdu116dh4c[];
extern const uint8_t gm_srd2ukct5o1qh[6];
extern const uint8_t gm_srffcdgl461h6[15];
extern const uint8_t gm_srgomhqckrjuc[10];
extern const uint8_t gm_sric20bq77i34[31];
extern const uint8_t gm_srjcgu24i74p9[48];
extern const uint8_t gm_srjd0sq8k3d7s[11];
extern const uint8_t gm_srkn4fhfje3di[66];
extern const uint8_t gm_srlt3o2lbc7u6[10];
extern const uint8_t gm_srnee0q49ttns[32];
extern const uint8_t gm_srpbccplcv3s2[8];
extern const uint8_t gm_srq9bjb7d7qo7[15];
extern const uint8_t gm_srqlea3g58va7[25];
extern const uint8_t gm_srr32ppg6tq7b[10];
extern const uint8_t gm_srsiesc4al3v4[50];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_srvi01p0as8h9[15];
extern const uint8_t gm_srvn31r258t3t[16];
extern const uint8_t gm_ss0g40l133d39[13];
extern const uint8_t gm_ss0lfp5dp4qgs[25];
extern const uint8_t gm_ss1mi142k161m[41];
extern const uint8_t gm_ss226ibsv86g3[15];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_ss5c184rv03vi[18];
extern const uint8_t gm_ss6k80g3hocsv[6];
extern const uint8_t gm_ss77f3h3rt6l8[30];
extern const uint8_t gm_ss9d6rvgfqq53[13];
extern const uint8_t gm_ssac51i2hapg3[12];
extern const uint8_t gm_sscfkpmei7e4o[29];
extern const uint8_t gm_ssdi9g220if8h[2];
extern const uint8_t gm_ssernqr4cfhok[32];
extern const uint8_t gm_ssffver18si54[25];
extern const uint8_t gm_sshprkvgdnvlb[48];
extern const uint8_t gm_sshsc0rntmu8u[31];
extern const uint8_t gm_ssj9ulrs1osk7[9];
extern const uint8_t gm_ssjbg3vbpsevf[26];
extern const uint8_t gm_ssjhh9bdn23jf[17];
extern const uint8_t gm_ssjpne8pvea7e[23];
extern const uint8_t gm_ssk4a01soguqj[7];
extern const uint8_t gm_ssks316g4asgj[11];
extern const uint8_t gm_sslqgc2m7ch00[27];
extern const uint8_t gm_ssmrcd4t8h50s[7];
extern const uint8_t gm_ssn0mcgg0ff1i[75];
extern const uint8_t gm_ssnts74n1eeq5[40];
extern const uint8_t gm_sso4tmqr8gin2[20];
extern const uint8_t gm_ssop3uk516o5c[27];
extern const uint8_t gm_sspbbn4skfqau[8];
extern const uint8_t gm_sspjpttikh668[27];
extern const uint8_t gm_ssqciuageol45[23];
extern const uint8_t gm_ssql9980vrfs8[21];
extern const uint8_t gm_ssrs43uiql4p0[7];
extern const uint8_t gm_sssursgo48qb3[8];
extern const uint8_t gm_sstmd1b5da98l[25];
extern const uint8_t gm_st0jtdoe1b7a6[15];
extern const uint8_t gm_st1c10ieohbb4[34];
extern const uint8_t gm_st2nalgsno4e5[19];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st562h9so873c[14];
extern const uint8_t gm_st5l3qgm06gag[18];
extern const uint8_t gm_st6n77dlur51m[20];
extern const uint8_t gm_st87qih3spnnu[15];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_st9bd6l6qk9pk[33];
extern const uint8_t gm_sta91ot91ebrb[11];
extern const uint8_t gm_stapr01ok9a4h[30];
extern const uint8_t gm_stb42390ups9k[6];
extern const uint8_t gm_stb6fe3d6kn09[79];
extern const uint8_t gm_stc3e0j0moc2h[5];
extern const uint8_t gm_stf7lvoc7oe54[16];
extern const uint8_t gm_stgdc102al061[15];
extern const uint8_t gm_stgkc10r35tri[18];
extern const uint8_t gm_sth0p0t3b0nta[24];
extern const uint8_t gm_sthtklncdroln[3];
extern const uint8_t gm_sti4tkgslrkgo[26];
extern const uint8_t gm_stkqau5o4elnq[15];
extern const uint8_t gm_stkqor0e327e6[4];
extern const uint8_t gm_stlsa04akhsc6[521];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_stnjpg4utfks2[31];
extern const uint8_t gm_strgd2gv69pbj[18];
extern const uint8_t gm_stsk5ch7ehebo[5];
extern const uint8_t gm_sttopppkehb8k[20];
extern const uint8_t gm_stvspp709ordv[3];
extern const uint8_t gm_su0hvb2ne02u0[17];
extern const uint8_t gm_su0q4q446mvpj[30];
extern const uint8_t gm_su4gcaqk5i507[44];
extern const uint8_t gm_su4op6lvvdiua[16];
extern const uint8_t gm_su7f9sbon2vv7[6];
extern const uint8_t gm_sub9t1fj6sv37[6];
extern const uint8_t gm_subcm6amchfvv[5];
extern const uint8_t gm_suc4jg0r7eog6[59];
extern const uint8_t gm_suchjkpnapepi[5];
extern const uint8_t gm_suff456m9tthn[6];
extern const uint8_t gm_sug1rl2kq22u3[9];
extern const uint8_t gm_sugpcrt47sgru[12];
extern const uint8_t gm_sugq7dl55ocon[7];
extern const uint8_t gm_suhbskqupk9jm[15];
extern const uint8_t gm_suidg89j7tg2d[5];
extern const uint8_t gm_suitv8mjj9ki7[3];
extern const uint8_t gm_suk88n3of3t2l[6];
extern const uint8_t gm_sunu1gosuevl4[15];
extern const uint8_t gm_supf808555d3d[13];
extern const uint8_t gm_supvu1ruutbov[9];
extern const uint8_t gm_suq81kgcl2c91[19];
extern const uint8_t gm_sura2ofp16u7l[16];
extern const uint8_t gm_surog9s0b8r6p[20];
extern const uint8_t gm_surrjo1qo53mh[3];
extern const uint8_t gm_sutk9gh8f6gmt[53];
extern const uint8_t gm_sutmkmalrac6l[45];
extern const uint8_t gm_suv79odpsscph[8];
extern const uint8_t gm_sv0285a7k6k1l[13];
extern const uint8_t gm_svgje5djlutuu[25];
extern const uint8_t gm_sviu2hfr78esg[6];
extern const uint8_t gm_svkdb6kaja59r[7];
extern const uint8_t gm_svn5ml3afd65j[18];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svpi81lkmjsgl[7];
extern const uint8_t gm_svr1kffiohqd7[11];
extern const uint8_t gm_svsv4gr4pk5aj[8];
extern const uint8_t gm_svth7kg659g2i[13];
extern const uint8_t gm_svu0pqir618v4[39];
extern const uint32_t gm_tpl00eps1l57c5a_i[];
extern const gm_spec *const gm_tpl00eps1l57c5a_s[];
extern const gm_spec *const gm_tpl051t251mssfu_s[];
extern const gm_tmpl gm_tpl06vq09a1bq44;
extern const uint32_t gm_tpl06vq09a1bq44_i[];
extern const gm_tmpl_piece gm_tpl06vq09a1bq44_p[];
extern const gm_spec *const gm_tpl06vq09a1bq44_s[];
extern const uint32_t gm_tpl09i91qe7df8d_i[];
extern const gm_spec *const gm_tpl09i91qe7df8d_s[];
extern const gm_tmpl_piece gm_tpl0aluqdlmv333_p[];
extern const gm_tmpl_piece gm_tpl0c6dqa77t4d7_p[];
extern const uint32_t gm_tpl0cgce8migcnp_i[];
extern const gm_spec *const gm_tpl0dd4lq7ke94q_s[];
extern const gm_tmpl gm_tpl0e782j7cr191;
extern const uint32_t gm_tpl0e782j7cr191_i[];
extern const gm_tmpl_piece gm_tpl0e782j7cr191_p[];
extern const gm_spec *const gm_tpl0e782j7cr191_s[];
extern const gm_spec *const gm_tpl0e9lsd9cbqaf_s[];
extern const gm_tmpl_piece gm_tpl0epjr4745p10_p[];
extern const gm_tmpl gm_tpl0fdke0kkivcj;
extern const uint32_t gm_tpl0fdke0kkivcj_i[];
extern const gm_tmpl_piece gm_tpl0fdke0kkivcj_p[];
extern const gm_spec *const gm_tpl0fdke0kkivcj_s[];
extern const uint32_t gm_tpl0fpifsdum8e8_i[];
extern const gm_tmpl gm_tpl0hj8n522c0jr;
extern const uint32_t gm_tpl0hj8n522c0jr_i[];
extern const gm_tmpl_piece gm_tpl0hj8n522c0jr_p[];
extern const gm_spec *const gm_tpl0hj8n522c0jr_s[];
extern const uint32_t gm_tpl0hnhi2vu03lm_i[];
extern const uint32_t gm_tpl0jqr8rur2t1a_i[];
extern const gm_tmpl_piece gm_tpl0jqr8rur2t1a_p[];
extern const gm_tmpl gm_tpl0ke3r8fiia4r;
extern const uint32_t gm_tpl0ke3r8fiia4r_i[];
extern const gm_tmpl_piece gm_tpl0ke3r8fiia4r_p[];
extern const gm_spec *const gm_tpl0ke3r8fiia4r_s[];
extern const gm_spec *const gm_tpl0o80ilivc5vg_s[];
extern const gm_tmpl gm_tpl0oli8trq10sp;
extern const uint32_t gm_tpl0oli8trq10sp_i[];
extern const gm_tmpl_piece gm_tpl0oli8trq10sp_p[];
extern const gm_spec *const gm_tpl0oli8trq10sp_s[];
extern const uint32_t gm_tpl0q3rsndpu857_i[];
extern const gm_spec *const gm_tpl0qht8d5me9ih_s[];
extern const gm_tmpl_piece gm_tpl0rcpsn4p91ap_p[];
extern const gm_spec *const gm_tpl0tljhf3n7k2p_s[];
extern const gm_tmpl gm_tpl0u0hke6b77dt;
extern const uint32_t gm_tpl0u0hke6b77dt_i[];
extern const gm_tmpl_piece gm_tpl0u0hke6b77dt_p[];
extern const gm_spec *const gm_tpl0u0hke6b77dt_s[];
extern const gm_spec *const gm_tpl0v2pofusugn6_s[];
extern const gm_tmpl gm_tpl16gsv91msflc;
extern const uint32_t gm_tpl16gsv91msflc_i[];
extern const gm_tmpl_piece gm_tpl16gsv91msflc_p[];
extern const gm_spec *const gm_tpl16gsv91msflc_s[];
extern const gm_spec *const gm_tpl17l9mok2be4a_s[];
extern const gm_tmpl_piece gm_tpl17v0tkf1pke1_p[];
extern const uint32_t gm_tpl1bh0s5ll1m9j_i[];
extern const gm_tmpl_piece gm_tpl1f1njss89nj4_p[];
extern const gm_tmpl gm_tpl1hek9uhvdtmo;
extern const uint32_t gm_tpl1hek9uhvdtmo_i[];
extern const gm_tmpl_piece gm_tpl1hek9uhvdtmo_p[];
extern const gm_spec *const gm_tpl1hek9uhvdtmo_s[];
extern const gm_tmpl_piece gm_tpl1iblbr9u646o_p[];
extern const uint32_t gm_tpl1in0d1s2ofai_i[];
extern const gm_spec *const gm_tpl1jgkoe8u9299_s[];
extern const gm_spec *const gm_tpl1na3pd9egd42_s[];
extern const gm_tmpl gm_tpl1nqa0en23gvp;
extern const uint32_t gm_tpl1nqa0en23gvp_i[];
extern const gm_tmpl_piece gm_tpl1nqa0en23gvp_p[];
extern const gm_spec *const gm_tpl1nqa0en23gvp_s[];
extern const gm_tmpl gm_tpl1o8uodh0pvjc;
extern const uint32_t gm_tpl1o8uodh0pvjc_i[];
extern const gm_tmpl_piece gm_tpl1o8uodh0pvjc_p[];
extern const gm_spec *const gm_tpl1o8uodh0pvjc_s[];
extern const uint32_t gm_tpl1okik3clcoee_i[];
extern const gm_tmpl gm_tpl1pfe6dsac6dr;
extern const uint32_t gm_tpl1pfe6dsac6dr_i[];
extern const gm_tmpl_piece gm_tpl1pfe6dsac6dr_p[];
extern const gm_spec *const gm_tpl1pfe6dsac6dr_s[];
extern const gm_tmpl gm_tpl1ut7q7afn48u;
extern const uint32_t gm_tpl1ut7q7afn48u_i[];
extern const gm_tmpl_piece gm_tpl1ut7q7afn48u_p[];
extern const gm_spec *const gm_tpl1ut7q7afn48u_s[];
extern const uint32_t gm_tpl20lquokhrvrc_i[];
extern const uint32_t gm_tpl23tf2r4e24qa_i[];
extern const uint32_t gm_tpl25kthbf516e6_i[];
extern const gm_spec *const gm_tpl25kthbf516e6_s[];
extern const uint32_t gm_tpl265m7jpg5oed_i[];
extern const gm_tmpl gm_tpl2a7pmi7aq67m;
extern const uint32_t gm_tpl2a7pmi7aq67m_i[];
extern const gm_tmpl_piece gm_tpl2a7pmi7aq67m_p[];
extern const gm_spec *const gm_tpl2a7pmi7aq67m_s[];
extern const gm_tmpl gm_tpl2aofg9dsfuds;
extern const uint32_t gm_tpl2aofg9dsfuds_i[];
extern const gm_tmpl_piece gm_tpl2aofg9dsfuds_p[];
extern const gm_spec *const gm_tpl2aofg9dsfuds_s[];
extern const gm_spec *const gm_tpl2dia2gbnfh9l_s[];
extern const uint32_t gm_tpl2dnrl9bvc2hf_i[];
extern const gm_spec *const gm_tpl2dnrl9bvc2hf_s[];
extern const uint32_t gm_tpl2n8jqp2rhn52_i[];
extern const gm_spec *const gm_tpl3052vn0bjbcl_s[];
extern const gm_tmpl gm_tpl352s0p85j412;
extern const uint32_t gm_tpl352s0p85j412_i[];
extern const gm_tmpl_piece gm_tpl352s0p85j412_p[];
extern const gm_spec *const gm_tpl352s0p85j412_s[];
extern const gm_spec *const gm_tpl355ags9581ob_s[];
extern const gm_spec *const gm_tpl37q9cimrglbm_s[];
extern const uint32_t gm_tpl37tn8qet01om_i[];
extern const uint32_t gm_tpl37uc86rluksa_i[];
extern const gm_spec *const gm_tpl3cldid2v21cr_s[];
extern const gm_tmpl_piece gm_tpl3dk57j0u1551_p[];
extern const uint32_t gm_tpl3gep2a57gf23_i[];
extern const gm_tmpl gm_tpl3kfnv3qa5itp;
extern const uint32_t gm_tpl3kfnv3qa5itp_i[];
extern const gm_tmpl_piece gm_tpl3kfnv3qa5itp_p[];
extern const gm_spec *const gm_tpl3kfnv3qa5itp_s[];
extern const uint32_t gm_tpl3l3u367o9nte_i[];
extern const gm_tmpl_piece gm_tpl3l3u367o9nte_p[];
extern const gm_tmpl_piece gm_tpl3qt6ss8l9cgf_p[];
extern const uint32_t gm_tpl3v2bn2jpabsf_i[];
extern const gm_spec *const gm_tpl3v2bn2jpabsf_s[];
extern const gm_spec *const gm_tpl43224j8old0s_s[];
extern const gm_tmpl gm_tpl444untmuvpno;
extern const uint32_t gm_tpl444untmuvpno_i[];
extern const gm_tmpl_piece gm_tpl444untmuvpno_p[];
extern const gm_spec *const gm_tpl444untmuvpno_s[];
extern const gm_tmpl_piece gm_tpl44lhnt293q4f_p[];
extern const gm_tmpl_piece gm_tpl4524ekle00ud_p[];
extern const uint32_t gm_tpl48fg75b976dc_i[];
extern const uint32_t gm_tpl4e4n6ul1t53g_i[];
extern const gm_tmpl_piece gm_tpl4e4n6ul1t53g_p[];
extern const gm_tmpl_piece gm_tpl4egrmgrt7crq_p[];
extern const gm_tmpl gm_tpl4fm7lnhj31fn;
extern const uint32_t gm_tpl4fm7lnhj31fn_i[];
extern const gm_tmpl_piece gm_tpl4fm7lnhj31fn_p[];
extern const gm_spec *const gm_tpl4fm7lnhj31fn_s[];
extern const uint32_t gm_tpl4g6bpqlb10dt_i[];
extern const gm_tmpl gm_tpl4isjs1bg9fhg;
extern const uint32_t gm_tpl4isjs1bg9fhg_i[];
extern const gm_tmpl_piece gm_tpl4isjs1bg9fhg_p[];
extern const gm_spec *const gm_tpl4isjs1bg9fhg_s[];
extern const gm_spec *const gm_tpl4j60geuv9mvj_s[];
extern const gm_spec *const gm_tpl4q85bhnvebi6_s[];
extern const gm_tmpl_piece gm_tpl4qnmv5o1ceod_p[];
extern const gm_tmpl_piece gm_tpl4s6jv60d1ova_p[];
extern const uint32_t gm_tpl4slc3so8u8pa_i[];
extern const gm_spec *const gm_tpl4upfck3qu2er_s[];
extern const gm_tmpl gm_tpl4vjhulqo9e1j;
extern const uint32_t gm_tpl4vjhulqo9e1j_i[];
extern const gm_tmpl_piece gm_tpl4vjhulqo9e1j_p[];
extern const gm_spec *const gm_tpl4vjhulqo9e1j_s[];
extern const gm_spec *const gm_tpl51qtie2a1sci_s[];
extern const gm_tmpl_piece gm_tpl52abrhccsn8n_p[];
extern const gm_tmpl gm_tpl52cv2e94esne;
extern const uint32_t gm_tpl52cv2e94esne_i[];
extern const gm_tmpl_piece gm_tpl52cv2e94esne_p[];
extern const gm_spec *const gm_tpl52cv2e94esne_s[];
extern const gm_spec *const gm_tpl56vg2jjplgvg_s[];
extern const gm_tmpl gm_tpl56vmcuv96cg9;
extern const uint32_t gm_tpl56vmcuv96cg9_i[];
extern const gm_tmpl_piece gm_tpl56vmcuv96cg9_p[];
extern const gm_spec *const gm_tpl56vmcuv96cg9_s[];
extern const gm_spec *const gm_tpl570sljg0ivt5_s[];
extern const gm_tmpl_piece gm_tpl57885m6mq8et_p[];
extern const gm_tmpl_piece gm_tpl586jbfqm7ens_p[];
extern const gm_tmpl_piece gm_tpl58k6ai39p40h_p[];
extern const gm_spec *const gm_tpl58k6ai39p40h_s[];
extern const gm_spec *const gm_tpl5c6n9e2iidjc_s[];
extern const uint32_t gm_tpl5cbugllfe764_i[];
extern const gm_tmpl gm_tpl5cgoa6ddohcv;
extern const uint32_t gm_tpl5cgoa6ddohcv_i[];
extern const gm_tmpl_piece gm_tpl5cgoa6ddohcv_p[];
extern const gm_spec *const gm_tpl5cgoa6ddohcv_s[];
extern const uint32_t gm_tpl5g8f9c4f30p4_i[];
extern const uint32_t gm_tpl5gi69k0u6g2j_i[];
extern const gm_tmpl gm_tpl5h4mc65ti3jt;
extern const uint32_t gm_tpl5h4mc65ti3jt_i[];
extern const gm_tmpl_piece gm_tpl5h4mc65ti3jt_p[];
extern const gm_spec *const gm_tpl5h4mc65ti3jt_s[];
extern const uint32_t gm_tpl5idbni8n88m7_i[];
extern const uint32_t gm_tpl5ikuibflsuu2_i[];
extern const gm_tmpl_piece gm_tpl5jffirbo3a3v_p[];
extern const uint32_t gm_tpl5jhqvjrqbu80_i[];
extern const gm_tmpl_piece gm_tpl5jhqvjrqbu80_p[];
extern const gm_spec *const gm_tpl5m0ku1mi16i0_s[];
extern const gm_spec *const gm_tpl5n5ddjmjlhjb_s[];
extern const uint32_t gm_tpl5pglutm4vnbh_i[];
extern const uint32_t gm_tpl5qgrl10qvakk_i[];
extern const gm_spec *const gm_tpl5qm9nkkj1gjg_s[];
extern const gm_tmpl_piece gm_tpl5r25bpo8hobt_p[];
extern const gm_tmpl gm_tpl5st0uuf0quab;
extern const uint32_t gm_tpl5st0uuf0quab_i[];
extern const gm_tmpl_piece gm_tpl5st0uuf0quab_p[];
extern const gm_spec *const gm_tpl5st0uuf0quab_s[];
extern const gm_tmpl_piece gm_tpl5sv1c5aseav3_p[];
extern const gm_spec *const gm_tpl5utcgga3g5km_s[];
extern const gm_tmpl gm_tpl5vfcnh2qs08h;
extern const uint32_t gm_tpl5vfcnh2qs08h_i[];
extern const gm_tmpl_piece gm_tpl5vfcnh2qs08h_p[];
extern const gm_spec *const gm_tpl5vfcnh2qs08h_s[];
extern const gm_spec *const gm_tpl606t7k5n88ss_s[];
extern const uint32_t gm_tpl60i3afd6fgrq_i[];
extern const gm_spec *const gm_tpl63djfct0mcad_s[];
extern const gm_tmpl gm_tpl64qrh372lslh;
extern const uint32_t gm_tpl64qrh372lslh_i[];
extern const gm_tmpl_piece gm_tpl64qrh372lslh_p[];
extern const gm_spec *const gm_tpl64qrh372lslh_s[];
extern const uint32_t gm_tpl679meuua0qeo_i[];
extern const gm_tmpl gm_tpl68oh02lfq7s5;
extern const uint32_t gm_tpl68oh02lfq7s5_i[];
extern const gm_tmpl_piece gm_tpl68oh02lfq7s5_p[];
extern const gm_spec *const gm_tpl68oh02lfq7s5_s[];
extern const uint32_t gm_tpl6a59mrfvoo09_i[];
extern const gm_spec *const gm_tpl6bbk9j7tkvf7_s[];
extern const gm_tmpl_piece gm_tpl6f612gert49l_p[];
extern const gm_spec *const gm_tpl6gc9e2atg845_s[];
extern const uint32_t gm_tpl6getk9kgh5bo_i[];
extern const gm_tmpl_piece gm_tpl6gmot6d7lh6n_p[];
extern const gm_spec *const gm_tpl6gmot6d7lh6n_s[];
extern const uint32_t gm_tpl6jvp14b95poe_i[];
extern const gm_tmpl gm_tpl6lldue1mm65c;
extern const uint32_t gm_tpl6lldue1mm65c_i[];
extern const gm_tmpl_piece gm_tpl6lldue1mm65c_p[];
extern const gm_spec *const gm_tpl6lldue1mm65c_s[];
extern const gm_tmpl_piece gm_tpl6m8ee83kb2vt_p[];
extern const gm_tmpl gm_tpl6nogrqoer8f6;
extern const uint32_t gm_tpl6nogrqoer8f6_i[];
extern const gm_tmpl_piece gm_tpl6nogrqoer8f6_p[];
extern const gm_spec *const gm_tpl6nogrqoer8f6_s[];
extern const uint32_t gm_tpl6puhq0j0f4ro_i[];
extern const gm_tmpl_piece gm_tpl6puhq0j0f4ro_p[];
extern const gm_spec *const gm_tpl6rgl0akrj87c_s[];
extern const gm_tmpl_piece gm_tpl6rsespo9a6nq_p[];
extern const gm_tmpl_piece gm_tpl6tarij4067fr_p[];
extern const gm_tmpl gm_tpl6tu8f1h1mg85;
extern const uint32_t gm_tpl6tu8f1h1mg85_i[];
extern const gm_tmpl_piece gm_tpl6tu8f1h1mg85_p[];
extern const gm_spec *const gm_tpl6tu8f1h1mg85_s[];
extern const gm_spec *const gm_tpl6u21hsinpli4_s[];
extern const gm_spec *const gm_tpl6vpun0o009om_s[];
extern const uint32_t gm_tpl7077ik6tacjs_i[];
extern const gm_spec *const gm_tpl725frec6ncea_s[];
extern const uint32_t gm_tpl726l5jbs5bmh_i[];
extern const gm_tmpl_piece gm_tpl726l5jbs5bmh_p[];
extern const uint32_t gm_tpl74mr52kbqst5_i[];
extern const gm_tmpl gm_tpl75bcbum1ntsg;
extern const uint32_t gm_tpl75bcbum1ntsg_i[];
extern const gm_tmpl_piece gm_tpl75bcbum1ntsg_p[];
extern const gm_spec *const gm_tpl75bcbum1ntsg_s[];
extern const gm_tmpl_piece gm_tpl79nismitt9uh_p[];
extern const gm_spec *const gm_tpl79nismitt9uh_s[];
extern const gm_tmpl_piece gm_tpl7avuc618ph2c_p[];
extern const uint32_t gm_tpl7b4l0929mgk1_i[];
extern const gm_tmpl_piece gm_tpl7b4l0929mgk1_p[];
extern const gm_tmpl_piece gm_tpl7e5tr64a0u6e_p[];
extern const gm_tmpl gm_tpl7g7g3h6bn28m;
extern const uint32_t gm_tpl7g7g3h6bn28m_i[];
extern const gm_tmpl_piece gm_tpl7g7g3h6bn28m_p[];
extern const gm_spec *const gm_tpl7g7g3h6bn28m_s[];
extern const gm_tmpl_piece gm_tpl7gc0eivell79_p[];
extern const uint32_t gm_tpl7jm92eald8b2_i[];
extern const uint32_t gm_tpl7kgo5i3aumd2_i[];
extern const uint32_t gm_tpl7kmb2inm0gau_i[];
extern const gm_spec *const gm_tpl7meurf74nbc1_s[];
extern const gm_tmpl_piece gm_tpl7qhjt2sh6hk9_p[];
extern const gm_spec *const gm_tpl7qhjt2sh6hk9_s[];
extern const uint32_t gm_tpl7vtkjsp2pa8b_i[];
extern const uint32_t gm_tpl80egqk8smgev_i[];
extern const gm_tmpl_piece gm_tpl810t9tkid6i2_p[];
extern const gm_tmpl_piece gm_tpl83rrg6kuoi28_p[];
extern const gm_tmpl gm_tpl84co505h34ud;
extern const uint32_t gm_tpl84co505h34ud_i[];
extern const gm_tmpl_piece gm_tpl84co505h34ud_p[];
extern const gm_spec *const gm_tpl84co505h34ud_s[];
extern const gm_spec *const gm_tpl88ij4e6nvk4u_s[];
extern const uint32_t gm_tpl8f6cfe0d46ku_i[];
extern const gm_spec *const gm_tpl8g9lchslmbjf_s[];
extern const uint32_t gm_tpl8gtkip9ins8o_i[];
extern const gm_tmpl gm_tpl8n8tqc0am7tv;
extern const uint32_t gm_tpl8n8tqc0am7tv_i[];
extern const gm_tmpl_piece gm_tpl8n8tqc0am7tv_p[];
extern const gm_spec *const gm_tpl8n8tqc0am7tv_s[];
extern const gm_tmpl_piece gm_tpl8qng452btr2a_p[];
extern const gm_tmpl gm_tpl8urde81v7030;
extern const uint32_t gm_tpl8urde81v7030_i[];
extern const gm_tmpl_piece gm_tpl8urde81v7030_p[];
extern const gm_spec *const gm_tpl8urde81v7030_s[];
extern const gm_tmpl gm_tpl90il9jd672g8;
extern const uint32_t gm_tpl90il9jd672g8_i[];
extern const gm_tmpl_piece gm_tpl90il9jd672g8_p[];
extern const gm_spec *const gm_tpl90il9jd672g8_s[];
extern const gm_tmpl gm_tpl94ei7rae9si2;
extern const uint32_t gm_tpl94ei7rae9si2_i[];
extern const gm_tmpl_piece gm_tpl94ei7rae9si2_p[];
extern const gm_spec *const gm_tpl94ei7rae9si2_s[];
extern const uint32_t gm_tpl9aq9a9o4f6b1_i[];
extern const gm_tmpl gm_tpl9bim66fl3b37;
extern const uint32_t gm_tpl9bim66fl3b37_i[];
extern const gm_tmpl_piece gm_tpl9bim66fl3b37_p[];
extern const gm_spec *const gm_tpl9bim66fl3b37_s[];
extern const gm_tmpl_piece gm_tpl9iaqf5bbsv8o_p[];
extern const gm_tmpl_piece gm_tpl9ibjmfjq0iar_p[];
extern const gm_tmpl_piece gm_tpl9ladvghiqr2c_p[];
extern const gm_tmpl gm_tpl9ljuo8s7738q;
extern const uint32_t gm_tpl9ljuo8s7738q_i[];
extern const gm_tmpl_piece gm_tpl9ljuo8s7738q_p[];
extern const gm_spec *const gm_tpl9ljuo8s7738q_s[];
extern const uint32_t gm_tpl9pelssvuodft_i[];
extern const gm_spec *const gm_tpl9pelssvuodft_s[];
extern const uint32_t gm_tpl9qc0voknsp7g_i[];
extern const gm_tmpl gm_tpl9qc9gsejh10d;
extern const uint32_t gm_tpl9qc9gsejh10d_i[];
extern const gm_tmpl_piece gm_tpl9qc9gsejh10d_p[];
extern const gm_spec *const gm_tpl9qc9gsejh10d_s[];
extern const gm_tmpl gm_tpl9uslg4i3oo2s;
extern const uint32_t gm_tpl9uslg4i3oo2s_i[];
extern const gm_tmpl_piece gm_tpl9uslg4i3oo2s_p[];
extern const gm_spec *const gm_tpl9uslg4i3oo2s_s[];
extern const gm_tmpl gm_tpla15qb3qedeuc;
extern const uint32_t gm_tpla15qb3qedeuc_i[];
extern const gm_tmpl_piece gm_tpla15qb3qedeuc_p[];
extern const gm_spec *const gm_tpla15qb3qedeuc_s[];
extern const gm_tmpl gm_tpla40c8v3ugupi;
extern const uint32_t gm_tpla40c8v3ugupi_i[];
extern const gm_tmpl_piece gm_tpla40c8v3ugupi_p[];
extern const gm_spec *const gm_tpla40c8v3ugupi_s[];
extern const gm_tmpl_piece gm_tpla6b7o385jo3o_p[];
extern const gm_tmpl gm_tpla6bh7vggjpkn;
extern const uint32_t gm_tpla6bh7vggjpkn_i[];
extern const gm_tmpl_piece gm_tpla6bh7vggjpkn_p[];
extern const gm_spec *const gm_tpla6bh7vggjpkn_s[];
extern const gm_tmpl_piece gm_tpla8ot4g3krbve_p[];
extern const gm_tmpl_piece gm_tplacjkb64s2e83_p[];
extern const gm_tmpl gm_tplad75mid9f0qe;
extern const uint32_t gm_tplad75mid9f0qe_i[];
extern const gm_tmpl_piece gm_tplad75mid9f0qe_p[];
extern const gm_spec *const gm_tplad75mid9f0qe_s[];
extern const gm_tmpl gm_tplaemahh05v026;
extern const uint32_t gm_tplaemahh05v026_i[];
extern const gm_tmpl_piece gm_tplaemahh05v026_p[];
extern const gm_spec *const gm_tplaemahh05v026_s[];
extern const uint32_t gm_tplagt25ql42kpb_i[];
extern const gm_spec *const gm_tplagt25ql42kpb_s[];
extern const gm_tmpl_piece gm_tplai4t67ppan77_p[];
extern const gm_tmpl gm_tplamv2e4uailq7;
extern const uint32_t gm_tplamv2e4uailq7_i[];
extern const gm_tmpl_piece gm_tplamv2e4uailq7_p[];
extern const gm_spec *const gm_tplamv2e4uailq7_s[];
extern const gm_spec *const gm_tplaoelja80vfud_s[];
extern const gm_tmpl_piece gm_tplaos6tmpdtrie_p[];
extern const gm_tmpl gm_tplauovau02a1mp;
extern const uint32_t gm_tplauovau02a1mp_i[];
extern const gm_tmpl_piece gm_tplauovau02a1mp_p[];
extern const gm_spec *const gm_tplauovau02a1mp_s[];
extern const gm_tmpl gm_tplb1gestv9ofck;
extern const uint32_t gm_tplb1gestv9ofck_i[];
extern const gm_tmpl_piece gm_tplb1gestv9ofck_p[];
extern const gm_spec *const gm_tplb1gestv9ofck_s[];
extern const uint32_t gm_tplb65vbfi8ip90_i[];
extern const gm_spec *const gm_tplb65vbfi8ip90_s[];
extern const uint32_t gm_tplb8kabsvo7ffq_i[];
extern const gm_spec *const gm_tplba0kefu5gu2c_s[];
extern const uint32_t gm_tplbathm90qd36n_i[];
extern const uint32_t gm_tplbbopfj3f21eb_i[];
extern const uint32_t gm_tplbbsc15j8h2ga_i[];
extern const gm_spec *const gm_tplbckos3fl05qe_s[];
extern const gm_spec *const gm_tplbgu1ah9e6d87_s[];
extern const gm_tmpl gm_tplbhr53qk9g6ch;
extern const uint32_t gm_tplbhr53qk9g6ch_i[];
extern const gm_tmpl_piece gm_tplbhr53qk9g6ch_p[];
extern const gm_spec *const gm_tplbhr53qk9g6ch_s[];
extern const gm_tmpl gm_tplbj3gvifc61li;
extern const uint32_t gm_tplbj3gvifc61li_i[];
extern const gm_tmpl_piece gm_tplbj3gvifc61li_p[];
extern const gm_spec *const gm_tplbj3gvifc61li_s[];
extern const uint32_t gm_tplbk0b4mqvvcga_i[];
extern const gm_tmpl gm_tplblsk2k5t46dn;
extern const uint32_t gm_tplblsk2k5t46dn_i[];
extern const gm_tmpl_piece gm_tplblsk2k5t46dn_p[];
extern const gm_spec *const gm_tplblsk2k5t46dn_s[];
extern const gm_tmpl gm_tplbndaeg2jut2s;
extern const uint32_t gm_tplbndaeg2jut2s_i[];
extern const gm_tmpl_piece gm_tplbndaeg2jut2s_p[];
extern const gm_spec *const gm_tplbndaeg2jut2s_s[];
extern const gm_tmpl gm_tplbne5c6lug6q5;
extern const uint32_t gm_tplbne5c6lug6q5_i[];
extern const gm_tmpl_piece gm_tplbne5c6lug6q5_p[];
extern const gm_spec *const gm_tplbne5c6lug6q5_s[];
extern const gm_tmpl_piece gm_tplbnm8984s77af_p[];
extern const uint32_t gm_tplbpcqejou2sao_i[];
extern const uint32_t gm_tplbqqnfekph537_i[];
extern const gm_tmpl_piece gm_tplbtbg1u9fmcqq_p[];
extern const gm_spec *const gm_tplbuqsocd18odl_s[];
extern const gm_tmpl_piece gm_tplbvvstq0buplr_p[];
extern const gm_tmpl gm_tplc0jhs849b438;
extern const uint32_t gm_tplc0jhs849b438_i[];
extern const gm_tmpl_piece gm_tplc0jhs849b438_p[];
extern const gm_spec *const gm_tplc0jhs849b438_s[];
extern const uint32_t gm_tplc1emmpcosf7b_i[];
extern const gm_tmpl gm_tplc2ir650ohv3d;
extern const uint32_t gm_tplc2ir650ohv3d_i[];
extern const gm_tmpl_piece gm_tplc2ir650ohv3d_p[];
extern const gm_spec *const gm_tplc2ir650ohv3d_s[];
extern const gm_tmpl_piece gm_tplc9e3pb6cfpe5_p[];
extern const uint32_t gm_tplc9nrcb798jhl_i[];
extern const gm_tmpl_piece gm_tplc9tp23qd34hn_p[];
extern const gm_tmpl_piece gm_tplcb5rgmp3lpr2_p[];
extern const gm_tmpl gm_tplcbc0rm8gc6d9;
extern const uint32_t gm_tplcbc0rm8gc6d9_i[];
extern const gm_tmpl_piece gm_tplcbc0rm8gc6d9_p[];
extern const gm_spec *const gm_tplcbc0rm8gc6d9_s[];
extern const gm_tmpl gm_tplccs2j0kgin1q;
extern const uint32_t gm_tplccs2j0kgin1q_i[];
extern const gm_tmpl_piece gm_tplccs2j0kgin1q_p[];
extern const gm_spec *const gm_tplccs2j0kgin1q_s[];
extern const gm_spec *const gm_tplcd6nl7u265qf_s[];
extern const gm_tmpl_piece gm_tplcds5gqa95rss_p[];
extern const uint32_t gm_tplchsi5ghu9772_i[];
extern const gm_tmpl_piece gm_tplcic56vj3l629_p[];
extern const gm_tmpl gm_tplcjeg5mjcrb8d;
extern const uint32_t gm_tplcjeg5mjcrb8d_i[];
extern const gm_tmpl_piece gm_tplcjeg5mjcrb8d_p[];
extern const gm_spec *const gm_tplcjeg5mjcrb8d_s[];
extern const gm_tmpl gm_tplcl8es85s6qrs;
extern const uint32_t gm_tplcl8es85s6qrs_i[];
extern const gm_tmpl_piece gm_tplcl8es85s6qrs_p[];
extern const gm_spec *const gm_tplcl8es85s6qrs_s[];
extern const gm_tmpl_piece gm_tplcnvlhj00qs0h_p[];
extern const gm_tmpl_piece gm_tplcpa735d0vjnu_p[];
extern const gm_tmpl gm_tplcqfaq9vjn7hh;
extern const uint32_t gm_tplcqfaq9vjn7hh_i[];
extern const gm_tmpl_piece gm_tplcqfaq9vjn7hh_p[];
extern const gm_spec *const gm_tplcqfaq9vjn7hh_s[];
extern const uint32_t gm_tplcu4ld9ff7fqv_i[];
extern const gm_tmpl gm_tplcudcaj1iluqd;
extern const uint32_t gm_tplcudcaj1iluqd_i[];
extern const gm_tmpl_piece gm_tplcudcaj1iluqd_p[];
extern const gm_spec *const gm_tplcudcaj1iluqd_s[];
extern const gm_spec *const gm_tpld3o5iqghffqq_s[];
extern const gm_tmpl_piece gm_tpld47p9te8ar36_p[];
extern const uint32_t gm_tpld6a9rk5r1ghn_i[];
extern const gm_spec *const gm_tpld6a9rk5r1ghn_s[];
extern const gm_spec *const gm_tplda38mm1025ge_s[];
extern const gm_tmpl gm_tpldm0f92v61rgi;
extern const uint32_t gm_tpldm0f92v61rgi_i[];
extern const gm_tmpl_piece gm_tpldm0f92v61rgi_p[];
extern const gm_spec *const gm_tpldm0f92v61rgi_s[];
extern const gm_tmpl gm_tpldn0f5pu1hnuj;
extern const uint32_t gm_tpldn0f5pu1hnuj_i[];
extern const gm_tmpl_piece gm_tpldn0f5pu1hnuj_p[];
extern const gm_spec *const gm_tpldn0f5pu1hnuj_s[];
extern const gm_tmpl gm_tpldnca4vvdfaim;
extern const uint32_t gm_tpldnca4vvdfaim_i[];
extern const gm_tmpl_piece gm_tpldnca4vvdfaim_p[];
extern const gm_spec *const gm_tpldnca4vvdfaim_s[];
extern const gm_tmpl gm_tpldpi521pvp06p;
extern const uint32_t gm_tpldpi521pvp06p_i[];
extern const gm_tmpl_piece gm_tpldpi521pvp06p_p[];
extern const gm_spec *const gm_tpldpi521pvp06p_s[];
extern const gm_tmpl_piece gm_tpldsg332pn89g6_p[];
extern const gm_tmpl gm_tpldsui47p71ms3;
extern const uint32_t gm_tpldsui47p71ms3_i[];
extern const gm_tmpl_piece gm_tpldsui47p71ms3_p[];
extern const gm_spec *const gm_tpldsui47p71ms3_s[];
extern const gm_tmpl gm_tpldtv4ooqtkvgm;
extern const uint32_t gm_tpldtv4ooqtkvgm_i[];
extern const gm_tmpl_piece gm_tpldtv4ooqtkvgm_p[];
extern const gm_spec *const gm_tpldtv4ooqtkvgm_s[];
extern const gm_tmpl gm_tpldunbbu9dpisn;
extern const uint32_t gm_tpldunbbu9dpisn_i[];
extern const gm_tmpl_piece gm_tpldunbbu9dpisn_p[];
extern const gm_spec *const gm_tpldunbbu9dpisn_s[];
extern const uint32_t gm_tple0332mlih7si_i[];
extern const gm_tmpl_piece gm_tple377dkn6pj7u_p[];
extern const gm_spec *const gm_tple377dkn6pj7u_s[];
extern const gm_tmpl gm_tple59d4hgjgp3n;
extern const uint32_t gm_tple59d4hgjgp3n_i[];
extern const gm_tmpl_piece gm_tple59d4hgjgp3n_p[];
extern const gm_spec *const gm_tple59d4hgjgp3n_s[];
extern const gm_tmpl_piece gm_tple6e96jcr39fk_p[];
extern const gm_tmpl gm_tple75bobdc6q0g;
extern const uint32_t gm_tple75bobdc6q0g_i[];
extern const gm_tmpl_piece gm_tple75bobdc6q0g_p[];
extern const gm_spec *const gm_tple75bobdc6q0g_s[];
extern const uint32_t gm_tple7ukme0qchh6_i[];
extern const gm_tmpl gm_tple9knq1gkrpqp;
extern const uint32_t gm_tple9knq1gkrpqp_i[];
extern const gm_tmpl_piece gm_tple9knq1gkrpqp_p[];
extern const gm_spec *const gm_tple9knq1gkrpqp_s[];
extern const uint32_t gm_tpleb7ph7fjnlbm_i[];
extern const gm_spec *const gm_tpleb7ph7fjnlbm_s[];
extern const gm_tmpl gm_tpleg5aqdp4emfg;
extern const uint32_t gm_tpleg5aqdp4emfg_i[];
extern const gm_tmpl_piece gm_tpleg5aqdp4emfg_p[];
extern const gm_spec *const gm_tpleg5aqdp4emfg_s[];
extern const gm_spec *const gm_tpleg5u95laqcd0_s[];
extern const gm_tmpl gm_tplehc5f52ftol1;
extern const uint32_t gm_tplehc5f52ftol1_i[];
extern const gm_tmpl_piece gm_tplehc5f52ftol1_p[];
extern const gm_spec *const gm_tplehc5f52ftol1_s[];
extern const gm_spec *const gm_tplehdlhcjrkpdu_s[];
extern const gm_tmpl_piece gm_tpleiompgmn2730_p[];
extern const gm_spec *const gm_tplej21mtlj140h_s[];
extern const uint32_t gm_tplejlojqust5va_i[];
extern const gm_tmpl_piece gm_tplejlojqust5va_p[];
extern const gm_tmpl gm_tplekdseqnnupsj;
extern const uint32_t gm_tplekdseqnnupsj_i[];
extern const gm_tmpl_piece gm_tplekdseqnnupsj_p[];
extern const gm_spec *const gm_tplekdseqnnupsj_s[];
extern const uint32_t gm_tplend28usp6tsd_i[];
extern const gm_spec *const gm_tplend28usp6tsd_s[];
extern const gm_tmpl_piece gm_tplengfdkso35ua_p[];
extern const gm_spec *const gm_tplepdvp8ofjal7_s[];
extern const gm_tmpl gm_tplesgpqhoblugj;
extern const uint32_t gm_tplesgpqhoblugj_i[];
extern const gm_tmpl_piece gm_tplesgpqhoblugj_p[];
extern const gm_spec *const gm_tplesgpqhoblugj_s[];
extern const gm_tmpl_piece gm_tpleugrd3m4ci89_p[];
extern const gm_tmpl_piece gm_tplf11rsbkg9afs_p[];
extern const uint32_t gm_tplf6770ieb5fa8_i[];
extern const gm_tmpl gm_tplf6hbp7abojsd;
extern const uint32_t gm_tplf6hbp7abojsd_i[];
extern const gm_tmpl_piece gm_tplf6hbp7abojsd_p[];
extern const gm_spec *const gm_tplf6hbp7abojsd_s[];
extern const gm_spec *const gm_tplf9crpl3nv17l_s[];
extern const uint32_t gm_tplfbtlvu2isf2h_i[];
extern const gm_spec *const gm_tplfc08pcq9dhq6_s[];
extern const gm_tmpl gm_tplfc5euhhi8t98;
extern const uint32_t gm_tplfc5euhhi8t98_i[];
extern const gm_tmpl_piece gm_tplfc5euhhi8t98_p[];
extern const gm_spec *const gm_tplfc5euhhi8t98_s[];
extern const uint32_t gm_tplfc7pk3lpk6ih_i[];
extern const gm_tmpl_piece gm_tplfnm34ailh6k9_p[];
extern const gm_spec *const gm_tplfnm34ailh6k9_s[];
extern const uint32_t gm_tplfo19v5itil8t_i[];
extern const gm_tmpl gm_tplfrm74l83ht8l;
extern const uint32_t gm_tplfrm74l83ht8l_i[];
extern const gm_tmpl_piece gm_tplfrm74l83ht8l_p[];
extern const gm_spec *const gm_tplfrm74l83ht8l_s[];
extern const gm_tmpl gm_tplfsstr25ojml5;
extern const uint32_t gm_tplfsstr25ojml5_i[];
extern const gm_tmpl_piece gm_tplfsstr25ojml5_p[];
extern const gm_spec *const gm_tplfsstr25ojml5_s[];
extern const gm_tmpl gm_tplfuemip10iqt4;
extern const uint32_t gm_tplfuemip10iqt4_i[];
extern const gm_tmpl_piece gm_tplfuemip10iqt4_p[];
extern const gm_spec *const gm_tplfuemip10iqt4_s[];
extern const gm_tmpl_piece gm_tplfuin6hfnfo1c_p[];
extern const uint32_t gm_tplg24lfmv0pffq_i[];
extern const gm_tmpl gm_tplg91jq41nbbkt;
extern const uint32_t gm_tplg91jq41nbbkt_i[];
extern const gm_tmpl_piece gm_tplg91jq41nbbkt_p[];
extern const gm_spec *const gm_tplg91jq41nbbkt_s[];
extern const uint32_t gm_tplgavllsav46n0_i[];
extern const gm_tmpl gm_tplge1jgdcvfbq1;
extern const uint32_t gm_tplge1jgdcvfbq1_i[];
extern const gm_tmpl_piece gm_tplge1jgdcvfbq1_p[];
extern const gm_spec *const gm_tplge1jgdcvfbq1_s[];
extern const gm_tmpl gm_tplgfhhtcka09o4;
extern const uint32_t gm_tplgfhhtcka09o4_i[];
extern const gm_tmpl_piece gm_tplgfhhtcka09o4_p[];
extern const gm_spec *const gm_tplgfhhtcka09o4_s[];
extern const uint32_t gm_tplghi16hba81gr_i[];
extern const gm_tmpl gm_tplgl79fs8kklen;
extern const uint32_t gm_tplgl79fs8kklen_i[];
extern const gm_tmpl_piece gm_tplgl79fs8kklen_p[];
extern const gm_spec *const gm_tplgl79fs8kklen_s[];
extern const gm_tmpl_piece gm_tplgm3gpate6ntg_p[];
extern const gm_tmpl_piece gm_tplgm9vv1vtdqi9_p[];
extern const gm_tmpl_piece gm_tplgmvsoof1iasa_p[];
extern const gm_tmpl_piece gm_tplgnbsn2vgdohk_p[];
extern const gm_tmpl gm_tplgt8u7d5aku5b;
extern const uint32_t gm_tplgt8u7d5aku5b_i[];
extern const gm_tmpl_piece gm_tplgt8u7d5aku5b_p[];
extern const gm_spec *const gm_tplgt8u7d5aku5b_s[];
extern const gm_tmpl_piece gm_tplgursfbit7uc3_p[];
extern const gm_tmpl gm_tplgv981r1ornoo;
extern const uint32_t gm_tplgv981r1ornoo_i[];
extern const gm_tmpl_piece gm_tplgv981r1ornoo_p[];
extern const gm_spec *const gm_tplgv981r1ornoo_s[];
extern const uint32_t gm_tplgvqtt867s0f6_i[];
extern const uint32_t gm_tplh089prn6i5b5_i[];
extern const gm_tmpl_piece gm_tplh089prn6i5b5_p[];
extern const gm_tmpl gm_tplh1ftcjvggl75;
extern const uint32_t gm_tplh1ftcjvggl75_i[];
extern const gm_tmpl_piece gm_tplh1ftcjvggl75_p[];
extern const gm_spec *const gm_tplh1ftcjvggl75_s[];
extern const gm_spec *const gm_tplh77qt2i1svjd_s[];
extern const gm_tmpl gm_tplhc78l95r8lfq;
extern const uint32_t gm_tplhc78l95r8lfq_i[];
extern const gm_tmpl_piece gm_tplhc78l95r8lfq_p[];
extern const gm_spec *const gm_tplhc78l95r8lfq_s[];
extern const gm_tmpl gm_tplhdrbi5vdvbe6;
extern const uint32_t gm_tplhdrbi5vdvbe6_i[];
extern const gm_tmpl_piece gm_tplhdrbi5vdvbe6_p[];
extern const gm_spec *const gm_tplhdrbi5vdvbe6_s[];
extern const gm_tmpl_piece gm_tplhen8m8tu01kk_p[];
extern const gm_tmpl_piece gm_tplhhuh415jqli4_p[];
extern const uint32_t gm_tplhi0fd9nctd4b_i[];
extern const gm_tmpl_piece gm_tplhlt4sff0mrem_p[];
extern const gm_spec *const gm_tplhnpn03800fme_s[];
extern const gm_tmpl gm_tplhos3sjrj7v9v;
extern const uint32_t gm_tplhos3sjrj7v9v_i[];
extern const gm_tmpl_piece gm_tplhos3sjrj7v9v_p[];
extern const gm_spec *const gm_tplhos3sjrj7v9v_s[];
extern const gm_tmpl_piece gm_tplhsmbcv8t80v3_p[];
extern const gm_tmpl gm_tpli0v9k7mac3tj;
extern const uint32_t gm_tpli0v9k7mac3tj_i[];
extern const gm_tmpl_piece gm_tpli0v9k7mac3tj_p[];
extern const gm_spec *const gm_tpli0v9k7mac3tj_s[];
extern const gm_tmpl_piece gm_tpli2qk88n6tll4_p[];
extern const gm_spec *const gm_tpli2qk88n6tll4_s[];
extern const uint32_t gm_tpli6589k90khul_i[];
extern const gm_tmpl_piece gm_tpli7f4oqov8ksb_p[];
extern const gm_tmpl_piece gm_tpli8aunvo88ks7_p[];
extern const uint32_t gm_tplibsdn3f4sfh0_i[];
extern const gm_tmpl gm_tplic8gc0qdtld4;
extern const uint32_t gm_tplic8gc0qdtld4_i[];
extern const gm_tmpl_piece gm_tplic8gc0qdtld4_p[];
extern const gm_spec *const gm_tplic8gc0qdtld4_s[];
extern const uint32_t gm_tplidb7upjrao3q_i[];
extern const gm_tmpl gm_tplif9lfomksqi9;
extern const uint32_t gm_tplif9lfomksqi9_i[];
extern const gm_tmpl_piece gm_tplif9lfomksqi9_p[];
extern const gm_spec *const gm_tplif9lfomksqi9_s[];
extern const gm_tmpl gm_tpliiq04jggp7ha;
extern const uint32_t gm_tpliiq04jggp7ha_i[];
extern const gm_tmpl_piece gm_tpliiq04jggp7ha_p[];
extern const gm_spec *const gm_tpliiq04jggp7ha_s[];
extern const gm_tmpl_piece gm_tpliq0iop4ulk1g_p[];
extern const uint32_t gm_tplj0vaqlfn7orc_i[];
extern const gm_tmpl_piece gm_tplj2nt5hsf4u73_p[];
extern const uint32_t gm_tplj2qf541fmi6f_i[];
extern const gm_spec *const gm_tplj3bqjm2hv786_s[];
extern const gm_tmpl gm_tplj451rojbvr15;
extern const uint32_t gm_tplj451rojbvr15_i[];
extern const gm_tmpl_piece gm_tplj451rojbvr15_p[];
extern const gm_spec *const gm_tplj451rojbvr15_s[];
extern const uint32_t gm_tplj6imuu9dopvn_i[];
extern const gm_tmpl_piece gm_tplj6m5ttjte39q_p[];
extern const uint32_t gm_tplj78420ela1cg_i[];
extern const gm_tmpl_piece gm_tplj7a4hf9tva3v_p[];
extern const uint32_t gm_tpljbk2s8tv7r8m_i[];
extern const gm_tmpl gm_tpljcgfng3gohsk;
extern const uint32_t gm_tpljcgfng3gohsk_i[];
extern const gm_tmpl_piece gm_tpljcgfng3gohsk_p[];
extern const gm_spec *const gm_tpljcgfng3gohsk_s[];
extern const gm_spec *const gm_tpljclhasnf2sgk_s[];
extern const gm_tmpl_piece gm_tpljcso3h5g4o29_p[];
extern const uint32_t gm_tpljdnrgbsps94k_i[];
extern const gm_spec *const gm_tpljdnrgbsps94k_s[];
extern const gm_spec *const gm_tpljm6mn1j3nrs6_s[];
extern const gm_tmpl gm_tpljpjg7sv41er0;
extern const uint32_t gm_tpljpjg7sv41er0_i[];
extern const gm_tmpl_piece gm_tpljpjg7sv41er0_p[];
extern const gm_spec *const gm_tpljpjg7sv41er0_s[];
extern const gm_tmpl gm_tpljq1be78i0ptp;
extern const uint32_t gm_tpljq1be78i0ptp_i[];
extern const gm_tmpl_piece gm_tpljq1be78i0ptp_p[];
extern const gm_spec *const gm_tpljq1be78i0ptp_s[];
extern const gm_tmpl gm_tpljqhtbatb6393;
extern const uint32_t gm_tpljqhtbatb6393_i[];
extern const gm_tmpl_piece gm_tpljqhtbatb6393_p[];
extern const gm_spec *const gm_tpljqhtbatb6393_s[];
extern const gm_spec *const gm_tpljrnhpq6u2o61_s[];
extern const gm_tmpl_piece gm_tpljtaapes6rh2u_p[];
extern const gm_spec *const gm_tpljubfenqh4454_s[];
extern const uint32_t gm_tpljveker806rc6_i[];
extern const gm_tmpl gm_tpljveu49ijrgsk;
extern const uint32_t gm_tpljveu49ijrgsk_i[];
extern const gm_tmpl_piece gm_tpljveu49ijrgsk_p[];
extern const gm_spec *const gm_tpljveu49ijrgsk_s[];
extern const gm_tmpl gm_tplk27ieg1b14ol;
extern const uint32_t gm_tplk27ieg1b14ol_i[];
extern const gm_tmpl_piece gm_tplk27ieg1b14ol_p[];
extern const gm_spec *const gm_tplk27ieg1b14ol_s[];
extern const gm_tmpl gm_tplk5aa8gu60p68;
extern const uint32_t gm_tplk5aa8gu60p68_i[];
extern const gm_tmpl_piece gm_tplk5aa8gu60p68_p[];
extern const gm_spec *const gm_tplk5aa8gu60p68_s[];
extern const gm_tmpl_piece gm_tplk7f3hoqrengc_p[];
extern const uint32_t gm_tplk9e7d0kkflr5_i[];
extern const gm_tmpl_piece gm_tplk9e7d0kkflr5_p[];
extern const uint32_t gm_tplka0n288r3ccr_i[];
extern const uint32_t gm_tplkh4k0ikfsmp6_i[];
extern const gm_tmpl gm_tplkhlcq331nni9;
extern const uint32_t gm_tplkhlcq331nni9_i[];
extern const gm_tmpl_piece gm_tplkhlcq331nni9_p[];
extern const gm_spec *const gm_tplkhlcq331nni9_s[];
extern const uint32_t gm_tplkodpfg3ik1kh_i[];
extern const gm_tmpl gm_tplkpqhnfan9vel;
extern const uint32_t gm_tplkpqhnfan9vel_i[];
extern const gm_tmpl_piece gm_tplkpqhnfan9vel_p[];
extern const gm_spec *const gm_tplkpqhnfan9vel_s[];
extern const uint32_t gm_tplksrq9kcn68vt_i[];
extern const gm_spec *const gm_tplkte26oe5429d_s[];
extern const gm_tmpl_piece gm_tplkucr7969socr_p[];
extern const gm_spec *const gm_tpll1g8iua2gpdb_s[];
extern const gm_spec *const gm_tpll1t63hmppo21_s[];
extern const uint32_t gm_tpll3bcqsckmobi_i[];
extern const gm_spec *const gm_tpll3bcqsckmobi_s[];
extern const gm_spec *const gm_tpll408251sp58f_s[];
extern const gm_tmpl gm_tpll60ng9eo3ai8;
extern const uint32_t gm_tpll60ng9eo3ai8_i[];
extern const gm_tmpl_piece gm_tpll60ng9eo3ai8_p[];
extern const gm_spec *const gm_tpll60ng9eo3ai8_s[];
extern const uint32_t gm_tpll733hu18149l_i[];
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const uint32_t gm_tpll8q455cp9mhi_i[];
extern const gm_tmpl_piece gm_tpll8q455cp9mhi_p[];
extern const gm_spec *const gm_tpll8q455cp9mhi_s[];
extern const uint32_t gm_tpllcjujjfoc50t_i[];
extern const uint32_t gm_tpllcp48j1qim70_i[];
extern const gm_tmpl gm_tplld0dt78h0tum;
extern const uint32_t gm_tplld0dt78h0tum_i[];
extern const gm_tmpl_piece gm_tplld0dt78h0tum_p[];
extern const gm_spec *const gm_tplld0dt78h0tum_s[];
extern const gm_tmpl_piece gm_tpllfhth9mee4q8_p[];
extern const uint32_t gm_tpllgrg03l2v74l_i[];
extern const uint32_t gm_tplli6rlvq5vnvb_i[];
extern const gm_tmpl gm_tpllinpkb0ktkcf;
extern const uint32_t gm_tpllinpkb0ktkcf_i[];
extern const gm_tmpl_piece gm_tpllinpkb0ktkcf_p[];
extern const gm_spec *const gm_tpllinpkb0ktkcf_s[];
extern const gm_tmpl gm_tpllir4kiseuk2b;
extern const uint32_t gm_tpllir4kiseuk2b_i[];
extern const gm_tmpl_piece gm_tpllir4kiseuk2b_p[];
extern const gm_spec *const gm_tpllir4kiseuk2b_s[];
extern const gm_tmpl gm_tpllmk6lj8ru3s2;
extern const uint32_t gm_tpllmk6lj8ru3s2_i[];
extern const gm_tmpl_piece gm_tpllmk6lj8ru3s2_p[];
extern const gm_spec *const gm_tpllmk6lj8ru3s2_s[];
extern const gm_spec *const gm_tpllmofqkiu75lh_s[];
extern const gm_tmpl_piece gm_tpllni7ogbav7ln_p[];
extern const gm_tmpl gm_tpllnpq25q3a5a4;
extern const uint32_t gm_tpllnpq25q3a5a4_i[];
extern const gm_tmpl_piece gm_tpllnpq25q3a5a4_p[];
extern const gm_spec *const gm_tpllnpq25q3a5a4_s[];
extern const gm_tmpl gm_tpllp788bsiqs1r;
extern const uint32_t gm_tpllp788bsiqs1r_i[];
extern const gm_tmpl_piece gm_tpllp788bsiqs1r_p[];
extern const gm_spec *const gm_tpllp788bsiqs1r_s[];
extern const gm_tmpl gm_tpllqbinchipsao;
extern const uint32_t gm_tpllqbinchipsao_i[];
extern const gm_tmpl_piece gm_tpllqbinchipsao_p[];
extern const gm_spec *const gm_tpllqbinchipsao_s[];
extern const gm_spec *const gm_tpllqboe50ngs7g_s[];
extern const gm_tmpl_piece gm_tplls606vhvqojp_p[];
extern const gm_tmpl gm_tplm3s512rbjb67;
extern const gm_tmpl_piece gm_tplm3s512rbjb67_p[];
extern const uint32_t gm_tplm6eva47f6qld_i[];
extern const gm_spec *const gm_tplm6eva47f6qld_s[];
extern const gm_tmpl_piece gm_tplm8j5ofcfkkns_p[];
extern const uint32_t gm_tplm8s7gnb70j1j_i[];
extern const gm_tmpl_piece gm_tplmeuuf37dghpi_p[];
extern const uint32_t gm_tplmf8455dp92a3_i[];
extern const uint32_t gm_tplmh3jfplam66u_i[];
extern const gm_tmpl_piece gm_tplmkgblgbo7imb_p[];
extern const gm_spec *const gm_tplmkht37kb7gru_s[];
extern const gm_tmpl_piece gm_tplmnlel5aohei6_p[];
extern const gm_tmpl gm_tplmr9p697ovoo7;
extern const uint32_t gm_tplmr9p697ovoo7_i[];
extern const gm_tmpl_piece gm_tplmr9p697ovoo7_p[];
extern const gm_spec *const gm_tplmr9p697ovoo7_s[];
extern const gm_tmpl gm_tplmueh9mdvaqub;
extern const uint32_t gm_tplmueh9mdvaqub_i[];
extern const gm_tmpl_piece gm_tplmueh9mdvaqub_p[];
extern const gm_spec *const gm_tplmueh9mdvaqub_s[];
extern const gm_tmpl_piece gm_tpln1ol2o7bp7d9_p[];
extern const gm_tmpl_piece gm_tpln1v8trj6qtuv_p[];
extern const gm_spec *const gm_tpln2bfb96sbsnj_s[];
extern const gm_tmpl_piece gm_tpln3iqs8rl9pjm_p[];
extern const gm_spec *const gm_tpln4i290aeoim9_s[];
extern const gm_tmpl gm_tpln92q8vfbc4aq;
extern const uint32_t gm_tpln92q8vfbc4aq_i[];
extern const gm_tmpl_piece gm_tpln92q8vfbc4aq_p[];
extern const gm_spec *const gm_tpln92q8vfbc4aq_s[];
extern const gm_tmpl_piece gm_tplnb9cl2s2ukch_p[];
extern const gm_tmpl_piece gm_tplnbsaptme3355_p[];
extern const uint32_t gm_tplncm14tpa4cdg_i[];
extern const gm_tmpl gm_tplncscrjg4euhr;
extern const uint32_t gm_tplncscrjg4euhr_i[];
extern const gm_tmpl_piece gm_tplncscrjg4euhr_p[];
extern const gm_spec *const gm_tplncscrjg4euhr_s[];
extern const gm_spec *const gm_tplnd5opdv87prb_s[];
extern const gm_tmpl_piece gm_tplne0l0lciidvr_p[];
extern const gm_spec *const gm_tplnevoink17fov_s[];
extern const gm_spec *const gm_tplnh359qrng71h_s[];
extern const uint32_t gm_tplnlqa25lecq48_i[];
extern const gm_spec *const gm_tplnndmi09f8nur_s[];
extern const gm_tmpl gm_tplno0m596p67h3;
extern const uint32_t gm_tplno0m596p67h3_i[];
extern const gm_tmpl_piece gm_tplno0m596p67h3_p[];
extern const gm_spec *const gm_tplno0m596p67h3_s[];
extern const gm_spec *const gm_tplnr3ridveqobn_s[];
extern const gm_tmpl_piece gm_tplnr9pmjldkl35_p[];
extern const gm_spec *const gm_tplnrt3ito76b2v_s[];
extern const gm_spec *const gm_tplns4e3al0r331_s[];
extern const gm_tmpl_piece gm_tplnv6l3ecgreid_p[];
extern const gm_tmpl gm_tplo08f1kg3k97n;
extern const uint32_t gm_tplo08f1kg3k97n_i[];
extern const gm_tmpl_piece gm_tplo08f1kg3k97n_p[];
extern const gm_spec *const gm_tplo08f1kg3k97n_s[];
extern const gm_tmpl_piece gm_tplo203818ggfa8_p[];
extern const gm_spec *const gm_tplo2tal1e749if_s[];
extern const gm_tmpl gm_tplo867268s51oj;
extern const uint32_t gm_tplo867268s51oj_i[];
extern const gm_tmpl_piece gm_tplo867268s51oj_p[];
extern const gm_spec *const gm_tplo867268s51oj_s[];
extern const gm_tmpl gm_tplo86vjskljqn2;
extern const uint32_t gm_tplo86vjskljqn2_i[];
extern const gm_tmpl_piece gm_tplo86vjskljqn2_p[];
extern const gm_spec *const gm_tplo86vjskljqn2_s[];
extern const gm_tmpl gm_tplo9jqsuhc8mto;
extern const uint32_t gm_tplo9jqsuhc8mto_i[];
extern const gm_tmpl_piece gm_tplo9jqsuhc8mto_p[];
extern const gm_spec *const gm_tplo9jqsuhc8mto_s[];
extern const gm_tmpl gm_tploa81ch7hbsd0;
extern const uint32_t gm_tploa81ch7hbsd0_i[];
extern const gm_tmpl_piece gm_tploa81ch7hbsd0_p[];
extern const gm_spec *const gm_tploa81ch7hbsd0_s[];
extern const gm_tmpl gm_tploblcdf1g38ca;
extern const uint32_t gm_tploblcdf1g38ca_i[];
extern const gm_tmpl_piece gm_tploblcdf1g38ca_p[];
extern const gm_spec *const gm_tploblcdf1g38ca_s[];
extern const gm_tmpl gm_tplod1bbc3c9s5j;
extern const uint32_t gm_tplod1bbc3c9s5j_i[];
extern const gm_tmpl_piece gm_tplod1bbc3c9s5j_p[];
extern const gm_spec *const gm_tplod1bbc3c9s5j_s[];
extern const gm_tmpl gm_tplod6iso1fh3co;
extern const uint32_t gm_tplod6iso1fh3co_i[];
extern const gm_tmpl_piece gm_tplod6iso1fh3co_p[];
extern const gm_spec *const gm_tplod6iso1fh3co_s[];
extern const uint32_t gm_tplodl7i2apj0bs_i[];
extern const gm_tmpl_piece gm_tploergi022fu92_p[];
extern const gm_spec *const gm_tplogtdrvl783rp_s[];
extern const gm_tmpl_piece gm_tploh8l9phm91d3_p[];
extern const gm_spec *const gm_tploh8l9phm91d3_s[];
extern const gm_tmpl_piece gm_tploi209478dqb1_p[];
extern const gm_tmpl_piece gm_tploj4uaptg6qnk_p[];
extern const gm_tmpl gm_tplomf18g3j9if3;
extern const uint32_t gm_tplomf18g3j9if3_i[];
extern const gm_tmpl_piece gm_tplomf18g3j9if3_p[];
extern const gm_spec *const gm_tplomf18g3j9if3_s[];
extern const gm_tmpl gm_tplon7jjdagu30i;
extern const uint32_t gm_tplon7jjdagu30i_i[];
extern const gm_tmpl_piece gm_tplon7jjdagu30i_p[];
extern const gm_spec *const gm_tplon7jjdagu30i_s[];
extern const gm_tmpl gm_tplovk3lcsolbm9;
extern const uint32_t gm_tplovk3lcsolbm9_i[];
extern const gm_tmpl_piece gm_tplovk3lcsolbm9_p[];
extern const gm_spec *const gm_tplovk3lcsolbm9_s[];
extern const uint32_t gm_tplp0abp7005sqm_i[];
extern const uint32_t gm_tplp5mnidu5m01d_i[];
extern const gm_tmpl gm_tplp72dgv8cvduk;
extern const uint32_t gm_tplp72dgv8cvduk_i[];
extern const gm_tmpl_piece gm_tplp72dgv8cvduk_p[];
extern const gm_spec *const gm_tplp72dgv8cvduk_s[];
extern const gm_tmpl_piece gm_tplp7gdl2lerimh_p[];
extern const gm_tmpl_piece gm_tplp93m8c6u3nrp_p[];
extern const gm_tmpl gm_tplpa2ap60lqeo8;
extern const uint32_t gm_tplpa2ap60lqeo8_i[];
extern const gm_tmpl_piece gm_tplpa2ap60lqeo8_p[];
extern const gm_spec *const gm_tplpa2ap60lqeo8_s[];
extern const uint32_t gm_tplpdnopu1p8235_i[];
extern const gm_tmpl_piece gm_tplpf3jtoa0oclt_p[];
extern const uint32_t gm_tplpf7ckn15kjth_i[];
extern const gm_spec *const gm_tplpisv4chqaruo_s[];
extern const uint32_t gm_tplpkv0id9984vo_i[];
extern const gm_tmpl gm_tplpqhejpqnulcm;
extern const uint32_t gm_tplpqhejpqnulcm_i[];
extern const gm_tmpl_piece gm_tplpqhejpqnulcm_p[];
extern const gm_spec *const gm_tplpqhejpqnulcm_s[];
extern const gm_spec *const gm_tplpqtqehhhq7oj_s[];
extern const gm_tmpl gm_tplpvfl1p0n8is8;
extern const uint32_t gm_tplpvfl1p0n8is8_i[];
extern const gm_tmpl_piece gm_tplpvfl1p0n8is8_p[];
extern const gm_spec *const gm_tplpvfl1p0n8is8_s[];
extern const gm_spec *const gm_tplpvh6srii84sj_s[];
extern const gm_spec *const gm_tplq0gioeoiukeh_s[];
extern const gm_spec *const gm_tplq2990pmh4vlq_s[];
extern const gm_tmpl gm_tplq3ra7ik9ej59;
extern const uint32_t gm_tplq3ra7ik9ej59_i[];
extern const gm_tmpl_piece gm_tplq3ra7ik9ej59_p[];
extern const gm_spec *const gm_tplq3ra7ik9ej59_s[];
extern const gm_spec *const gm_tplq54tg5m6aueh_s[];
extern const gm_spec *const gm_tplq73iq4gr17op_s[];
extern const uint32_t gm_tplq7kai16vns6p_i[];
extern const gm_spec *const gm_tplqc1ev2l2fda9_s[];
extern const uint32_t gm_tplqde06emotdbi_i[];
extern const gm_tmpl gm_tplqh3e2aojp71u;
extern const uint32_t gm_tplqh3e2aojp71u_i[];
extern const gm_tmpl_piece gm_tplqh3e2aojp71u_p[];
extern const gm_spec *const gm_tplqh3e2aojp71u_s[];
extern const gm_tmpl_piece gm_tplqhkq3ve0gjdj_p[];
extern const gm_tmpl_piece gm_tplqj931pe0994k_p[];
extern const gm_spec *const gm_tplqk3ejs6j0ne5_s[];
extern const gm_spec *const gm_tplqqp2n2j62fgo_s[];
extern const gm_tmpl_piece gm_tplqrq50fficqgg_p[];
extern const uint32_t gm_tplqtueduh1r3n9_i[];
extern const gm_spec *const gm_tplr35nagqnpmad_s[];
extern const gm_tmpl_piece gm_tplr5guiqmg1mn9_p[];
extern const gm_spec *const gm_tplr7712ujh33fl_s[];
extern const gm_tmpl_piece gm_tplr9ocl0upgsti_p[];
extern const gm_spec *const gm_tplr9ocl0upgsti_s[];
extern const gm_tmpl_piece gm_tplrcqo0t095bsv_p[];
extern const gm_spec *const gm_tplrcurrnquacuf_s[];
extern const gm_tmpl_piece gm_tplrfd6gt4ivckl_p[];
extern const uint32_t gm_tplrgtnfea81qcj_i[];
extern const uint32_t gm_tplrhbup8oj2moh_i[];
extern const gm_tmpl gm_tplrk7ssmsj0nao;
extern const uint32_t gm_tplrk7ssmsj0nao_i[];
extern const gm_tmpl_piece gm_tplrk7ssmsj0nao_p[];
extern const gm_spec *const gm_tplrk7ssmsj0nao_s[];
extern const gm_tmpl gm_tplrmkc8hrdtbfh;
extern const uint32_t gm_tplrmkc8hrdtbfh_i[];
extern const gm_tmpl_piece gm_tplrmkc8hrdtbfh_p[];
extern const gm_spec *const gm_tplrmkc8hrdtbfh_s[];
extern const uint32_t gm_tplrnntb2r7ns40_i[];
extern const gm_tmpl gm_tplrof4shrhlnf8;
extern const uint32_t gm_tplrof4shrhlnf8_i[];
extern const gm_tmpl_piece gm_tplrof4shrhlnf8_p[];
extern const gm_spec *const gm_tplrof4shrhlnf8_s[];
extern const gm_tmpl gm_tplrp27aeu2njq5;
extern const uint32_t gm_tplrp27aeu2njq5_i[];
extern const gm_tmpl_piece gm_tplrp27aeu2njq5_p[];
extern const gm_spec *const gm_tplrp27aeu2njq5_s[];
extern const gm_tmpl gm_tplrp4haaemeqja;
extern const uint32_t gm_tplrp4haaemeqja_i[];
extern const gm_tmpl_piece gm_tplrp4haaemeqja_p[];
extern const gm_spec *const gm_tplrp4haaemeqja_s[];
extern const uint32_t gm_tplrpouqnnj8vo1_i[];
extern const gm_tmpl gm_tpls6cg1uub8gfo;
extern const uint32_t gm_tpls6cg1uub8gfo_i[];
extern const gm_tmpl_piece gm_tpls6cg1uub8gfo_p[];
extern const gm_spec *const gm_tpls6cg1uub8gfo_s[];
extern const uint32_t gm_tpls7559askt562_i[];
extern const uint32_t gm_tplsbqgr9k4itq0_i[];
extern const uint32_t gm_tplsfkokuc5r1td_i[];
extern const gm_spec *const gm_tplsg1jhb9vp948_s[];
extern const gm_tmpl gm_tplsgc0lnghs9b6;
extern const uint32_t gm_tplsgc0lnghs9b6_i[];
extern const gm_tmpl_piece gm_tplsgc0lnghs9b6_p[];
extern const gm_spec *const gm_tplsgc0lnghs9b6_s[];
extern const gm_tmpl_piece gm_tplsj9mr6c7bq9f_p[];
extern const gm_spec *const gm_tplsk8in0nloalf_s[];
extern const gm_tmpl gm_tplsleqso6g0tjq;
extern const uint32_t gm_tplsleqso6g0tjq_i[];
extern const gm_tmpl_piece gm_tplsleqso6g0tjq_p[];
extern const gm_spec *const gm_tplsleqso6g0tjq_s[];
extern const gm_spec *const gm_tplsns868vihk0u_s[];
extern const gm_spec *const gm_tplso413blsqnmm_s[];
extern const uint32_t gm_tplspitfnqc8il0_i[];
extern const gm_spec *const gm_tplsprcf029gsqc_s[];
extern const gm_tmpl_piece gm_tplsr04d24s66dg_p[];
extern const uint32_t gm_tplssaa10hmu9hg_i[];
extern const gm_spec *const gm_tplssaa10hmu9hg_s[];
extern const uint32_t gm_tplt129oa9ve3j7_i[];
extern const uint32_t gm_tplt1si3io9mdpe_i[];
extern const uint32_t gm_tplt3d4sltsd44m_i[];
extern const gm_tmpl gm_tplt524tdio8698;
extern const uint32_t gm_tplt524tdio8698_i[];
extern const gm_tmpl_piece gm_tplt524tdio8698_p[];
extern const gm_spec *const gm_tplt524tdio8698_s[];
extern const gm_tmpl_piece gm_tplt71r3qrvms75_p[];
extern const gm_spec *const gm_tplt9o3qfo5dqct_s[];
extern const gm_tmpl gm_tpltc1l980uvcep;
extern const uint32_t gm_tpltc1l980uvcep_i[];
extern const gm_tmpl_piece gm_tpltc1l980uvcep_p[];
extern const gm_spec *const gm_tpltc1l980uvcep_s[];
extern const gm_tmpl gm_tpltev7cklsieaq;
extern const uint32_t gm_tpltev7cklsieaq_i[];
extern const gm_tmpl_piece gm_tpltev7cklsieaq_p[];
extern const gm_spec *const gm_tpltev7cklsieaq_s[];
extern const gm_tmpl_piece gm_tpltfirffnkp263_p[];
extern const gm_tmpl_piece gm_tpltl0rfkesf8ms_p[];
extern const uint32_t gm_tpltlq1bga4cgul_i[];
extern const uint32_t gm_tplts1d4nefj5gf_i[];
extern const gm_tmpl_piece gm_tplttoavo0o7ugf_p[];
extern const gm_tmpl_piece gm_tplu03n8r1ga123_p[];
extern const gm_tmpl_piece gm_tplu1eag3nb9r8a_p[];
extern const gm_tmpl gm_tplu2g08gg1kb39;
extern const uint32_t gm_tplu2g08gg1kb39_i[];
extern const gm_tmpl_piece gm_tplu2g08gg1kb39_p[];
extern const gm_spec *const gm_tplu2g08gg1kb39_s[];
extern const uint32_t gm_tplu2tisf3oaee8_i[];
extern const gm_tmpl gm_tplu3gnb6pu4f3h;
extern const uint32_t gm_tplu3gnb6pu4f3h_i[];
extern const gm_tmpl_piece gm_tplu3gnb6pu4f3h_p[];
extern const gm_spec *const gm_tplu3gnb6pu4f3h_s[];
extern const uint32_t gm_tplu65cpe6nhlbb_i[];
extern const gm_spec *const gm_tplu7gkm8brh8s9_s[];
extern const gm_spec *const gm_tplua69gir871ue_s[];
extern const gm_spec *const gm_tplubjng587610o_s[];
extern const uint32_t gm_tplue01enectvb0_i[];
extern const gm_spec *const gm_tplue5m5sk8b446_s[];
extern const gm_tmpl_piece gm_tpluguraohl9kn4_p[];
extern const gm_tmpl gm_tpluh0hed6nj59d;
extern const uint32_t gm_tpluh0hed6nj59d_i[];
extern const gm_tmpl_piece gm_tpluh0hed6nj59d_p[];
extern const gm_spec *const gm_tpluh0hed6nj59d_s[];
extern const gm_tmpl_piece gm_tplui5jhtbi10vv_p[];
extern const gm_spec *const gm_tplukjghf5ng2te_s[];
extern const gm_tmpl_piece gm_tpluldhqdblqoav_p[];
extern const uint32_t gm_tplurkkmrij8g4f_i[];
extern const uint32_t gm_tplut5h6m1atjoq_i[];
extern const uint32_t gm_tplutkid6t0497p_i[];
extern const gm_tmpl_piece gm_tplv05t19d54qoj_p[];
extern const gm_tmpl gm_tplv1shkj7l87mc;
extern const uint32_t gm_tplv1shkj7l87mc_i[];
extern const gm_tmpl_piece gm_tplv1shkj7l87mc_p[];
extern const gm_spec *const gm_tplv1shkj7l87mc_s[];
extern const gm_tmpl_piece gm_tplv3jh8gpmh6o5_p[];
extern const gm_tmpl gm_tplv3tv8ufguj7s;
extern const uint32_t gm_tplv3tv8ufguj7s_i[];
extern const gm_tmpl_piece gm_tplv3tv8ufguj7s_p[];
extern const gm_spec *const gm_tplv3tv8ufguj7s_s[];
extern const gm_tmpl gm_tplv516qd7l6o3q;
extern const uint32_t gm_tplv516qd7l6o3q_i[];
extern const gm_tmpl_piece gm_tplv516qd7l6o3q_p[];
extern const gm_spec *const gm_tplv516qd7l6o3q_s[];
extern const gm_tmpl gm_tplv8tr74mkc11s;
extern const uint32_t gm_tplv8tr74mkc11s_i[];
extern const gm_tmpl_piece gm_tplv8tr74mkc11s_p[];
extern const gm_spec *const gm_tplv8tr74mkc11s_s[];
extern const uint32_t gm_tplv8tsq846c0lj_i[];
extern const gm_tmpl_piece gm_tplv8tsq846c0lj_p[];
extern const gm_spec *const gm_tplvflfleui9qjm_s[];
extern const gm_tmpl_piece gm_tplvi7pmohm1ihu_p[];
extern const gm_spec *const gm_tplvj9n0kinsqlj_s[];
extern const uint32_t gm_tplvkpfj3qq0aig_i[];
extern const gm_tmpl gm_tplvl1jqbb33ag2;
extern const uint32_t gm_tplvl1jqbb33ag2_i[];
extern const gm_tmpl_piece gm_tplvl1jqbb33ag2_p[];
extern const gm_spec *const gm_tplvl1jqbb33ag2_s[];
extern const uint32_t gm_tplvle6f1rmlmjh_i[];
extern const gm_tmpl_piece gm_tplvle6f1rmlmjh_p[];
extern const gm_spec *const gm_tplvm52cg2hs7v4_s[];
extern const gm_tmpl gm_tplvma8di86n64c;
extern const uint32_t gm_tplvma8di86n64c_i[];
extern const gm_tmpl_piece gm_tplvma8di86n64c_p[];
extern const gm_spec *const gm_tplvma8di86n64c_s[];
extern const gm_tmpl gm_tplvn75kjrvm9sc;
extern const uint32_t gm_tplvn75kjrvm9sc_i[];
extern const gm_tmpl_piece gm_tplvn75kjrvm9sc_p[];
extern const gm_spec *const gm_tplvn75kjrvm9sc_s[];
extern const uint32_t gm_tplvpjd91cp2l7g_i[];
extern const uint32_t gm_tplvq03d5skib28_i[];
extern const gm_tmpl gm_tplvqa6aqf5q6ij;
extern const uint32_t gm_tplvqa6aqf5q6ij_i[];
extern const gm_tmpl_piece gm_tplvqa6aqf5q6ij_p[];
extern const gm_spec *const gm_tplvqa6aqf5q6ij_s[];
extern const uint32_t gm_tplvr86go2496c7_i[];
extern const gm_spec *const gm_tplvvtt1jk959m0_s[];
extern const gm_type gm_tyskds3peaki;
extern const gm_variant gm_tyskds3peaki_v[];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_ciraui2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_entry_ciraui2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b16_8 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 589u);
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_lj1vtrd(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 32);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 32) + 16);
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
        gm_b0_1 t29 = gm_f_grow_sqv0tvs((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 32);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_b16_8 t63 = gm_l1;
        gm_b16_8 t64 = gm_l2;
        gm_t6j6smj7qoctu t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_lj1vtrd(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_lj1vtrd F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 32);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_8(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_8 F;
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
    uint64_t t6 = gm_f_key_hash_odgtuo9(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4kveanr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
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
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cm46k3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_5cm46k3 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_unpack_into_kqij1d2 *)((&F.h)->up))->l10);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src3s76fqo1a9jk, 102, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6bf34in(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_6bf34in F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* w */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_squash_2iiihih *)((&F.h)->up))->l1) + 8));
            uint8_t t6 = (t5 > ((uint64_t)0ULL));
            if (t6) {
                void * t7 = (void *)((uint8_t *)&((struct gm_fr_squash_2iiihih *)((&F.h)->up))->l1);
                gm_b0_1 t8 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t7, ((uint8_t)32ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t9 = (void *)((uint8_t *)&((struct gm_fr_squash_2iiihih *)((&F.h)->up))->l1);
            gm_b16_8 t10 = gm_l1;
            gm_b0_1 t11 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t9, t10);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 63, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7vg4st5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_7vg4st5 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* g */
    GM_STACK_CHECK(&F, 105u);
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
            uint8_t t7 = (!gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                void * t8 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l13);
                gm_b16_8 t9 = gm_l1;
                gm_b0_1 t10 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t8, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 100, 17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rhel1l8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_rhel1l8 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* w */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_words_eeicdvm *)((&F.h)->up))->l1);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcn623bb2dv5no, 332, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_t2f66rb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_t2f66rb F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            memmove(((uint8_t *)&F.l1), ((uint8_t *)&F.l0), 56);
            void * t4 = (void *)((uint8_t *)&((struct gm_fr_uri_map_mhud6ak *)((&F.h)->up))->l1);
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
            gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 16));
            gm_b0_1 t7 = gm_f_put_7shfu9u((void *)NULL, cx, NULL, t4, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfpg6jsb3cfp6, 401, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_sqv0tvs(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_sqv0tvs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)32ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_8));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7shfu9u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_put_7shfu9u F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b16_8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_entry_ciraui2((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t7 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)t6), t7);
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
const char gm_src08qu1nakvept[] = "compiler/eval/hash.gm";
const char gm_src0o39b1dtkr0r[] = "compiler/native/narrow.gm";
const char gm_src276s8986o4r3[] = "compiler/check/func.gm";
const char gm_src2i0hs7cl3u6n[] = "<core>/test_runner.gm";
const char gm_src2j6ljeja7ilp[] = "compiler/cgen/builtins.gm";
const char gm_src4a8lk7fnr77f[] = "compiler/check/effect_check.gm";
const char gm_src4mnsbede6fos[] = "compiler/testing/report.gm";
const char gm_src8os28n25rsa4[] = "compiler/ast/ast.gm";
const char gm_src93pm6ie34ftr[] = "compiler/sema/runtime_names.gm";
const char gm_srcbq9k9kvdokbf[] = "compiler/pkg/git.gm";
const char gm_srccmj31cpdavh3[] = "lib/std/time/time.gm";
const char gm_srcdjp1iiokf034[] = "compiler/check/spread.gm";
const char gm_srcevv4ajdr5s4e[] = "compiler/driver/interp.gm";
const char gm_srci5ni72s6oj5f[] = "lib/std/ascii/ascii.gm";
const char gm_srcj2p0e46c0b51[] = "compiler/native/lower_vector.gm";
const char gm_srcjaa834k3ab73[] = "compiler/load/package.gm";
const char gm_srcjeqrqq5omjoo[] = "compiler/lsp/position.gm";
const char gm_srckg9scnip7e8g[] = "compiler/cgen/helpers.gm";
const char gm_srcmi6k1ff8buo5[] = "compiler/native/lower_access.gm";
const char gm_srcne58m9cqp42d[] = "compiler/load/paths.gm";
const char gm_srcoolrp2h5hhk8[] = "lib/std/collections/heap/heap.gm";
const char gm_srcq7ohh8h77bn7[] = "compiler/interp/memory.gm";
const char gm_srcrsgf2gf2b1dq[] = "lib/std/fmt/fmt.gm";
const char gm_srct41kcig385p4[] = "compiler/sema/program.gm";
const char gm_srct4i4cmesm57g[] = "lib/std/process/process.gm";
const char gm_srctrl6ohb62ppq[] = "compiler/native/lower_asm.gm";
const char gm_srcv5fdu116dh4c[] = "compiler/lint/options.gm";
const gm_c3hrssuef1h_t gm_c3hrssuef1h[1] __attribute__((aligned(8))) = {{(const void *)(gm_co97t3bmqf8), {6,0,0,0,0,0,0,0}, (const void *)(gm_cv6gvib231r), {6,0,0,0,0,0,0,0,0,4,0,128,0,0,0,0}, (const void *)(gm_c2f51t02o8r), {7,0,0,0,0,0,0,0}, (const void *)(gm_c3ml6n48reu), {6,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_csa6iplph6u), {7,0,0,0,0,0,0,0}, (const void *)(gm_c7i03oksk2s), {6,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cvd1gf9h4ol), {6,0,0,0,0,0,0,0}, (const void *)(gm_c6ej7jdmrtl), {6,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ce6gqj54cdh), {5,0,0,0,0,0,0,0}, (const void *)(gm_cbtnl6c752m), {6,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_carh2qrvqe0), {13,0,0,0,0,0,0,0}, (const void *)(gm_ctn4tma3bl7), {6,0,0,0,0,0,0,0,17,0,0,0,0,0,0,0}, (const void *)(gm_cukkfcs8q9h), {12,0,0,0,0,0,0,0}, (const void *)(gm_cav8uu84mdt), {6,0,0,0,0,0,0,0,18,0,0,0,0,0,0,0}, (const void *)(gm_cjanhpmkq8u), {13,0,0,0,0,0,0,0}, (const void *)(gm_conehssetjv), {6,0,0,0,0,0,0,0,19,0,0,0,0,0,0,0}}};
const gm_c4h9gubvsld_t gm_c4h9gubvsld[1] __attribute__((aligned(8))) = {{(const void *)(gm_ch70o9r96kg), {16,0,0,0,0,0,0,0}}};
const gm_c9e8ns5bad4_t gm_c9e8ns5bad4[1] __attribute__((aligned(8))) = {{(const void *)(gm_cpkd7s1srcc), {69,19,0,0,0,0,0,0}}};
const gm_cbms0bo4q1a_t gm_cbms0bo4q1a[1] __attribute__((aligned(8))) = {{(const void *)(gm_c6m8tnj6ja2), {3,0,0,0,0,0,0,0}}};
const gm_cfhksknhucl_t gm_cfhksknhucl[1] __attribute__((aligned(8))) = {{(const void *)(gm_cqqto88k0f1), {7,0,0,0,0,0,0,0}}};
const gm_cgopk5hprtb_t gm_cgopk5hprtb[1] __attribute__((aligned(8))) = {{(const void *)(gm_cde2jmdok3i), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_19_t gm_cgsmfcq937e_19[1] __attribute__((aligned(8))) = {{(const void *)(gm_cun229g6qqk), {0,0,0,0,0,0,0,0}}};
const gm_ch3cqe8ijcl_t gm_ch3cqe8ijcl[1] __attribute__((aligned(8))) = {{(const void *)(gm_c6eps4mul7s), {1,0,0,0,0,0,0,0}, (const void *)(gm_cnh2d0nosf9), {2,0,0,0,0,0,0,0}, (const void *)(gm_cm3o5mqhcim), {3,0,0,0,0,0,0,0}, (const void *)(gm_ctl0ioljsaq), {2,0,0,0,0,0,0,0}, (const void *)(gm_cts0mdk4d1m), {2,0,0,0,0,0,0,0}, (const void *)(gm_cofcoj2h5tm), {3,0,0,0,0,0,0,0}, (const void *)(gm_ceioj7d3509), {2,0,0,0,0,0,0,0}, (const void *)(gm_ca35snn50g6), {4,0,0,0,0,0,0,0}, (const void *)(gm_cceqph0g3ub), {4,0,0,0,0,0,0,0}, (const void *)(gm_cv2uu36470m), {4,0,0,0,0,0,0,0}, (const void *)(gm_crb7nv9i4lj), {2,0,0,0,0,0,0,0}, (const void *)(gm_cbl863mvqt1), {3,0,0,0,0,0,0,0}, (const void *)(gm_cb7ihqmtvp8), {1,0,0,0,0,0,0,0}}};
const gm_cii3u4ppm6k_t gm_cii3u4ppm6k[1] __attribute__((aligned(8))) = {{(const void *)(gm_c5led8t7730), {39,0,0,0,0,0,0,0}}};
const gm_ck4oquodkp3_t gm_ck4oquodkp3[1] __attribute__((aligned(8))) = {{(const void *)(gm_cadtqbi5abt), {4,0,0,0,0,0,0,0}, (const void *)(gm_cma9i0uq4o4), {4,0,0,0,0,0,0,0}, (const void *)(gm_c8md0vijr66), {9,0,0,0,0,0,0,0}, (const void *)(gm_ckunbsrn0q4), {4,0,0,0,0,0,0,0}, (const void *)(gm_cljf4bljp9i), {7,0,0,0,0,0,0,0}, (const void *)(gm_ct5sieiem9d), {11,0,0,0,0,0,0,0}, (const void *)(gm_c6u85efse84), {11,0,0,0,0,0,0,0}, (const void *)(gm_cgqf9ts1s3v), {14,0,0,0,0,0,0,0}, (const void *)(gm_c3sudq16hqt), {18,0,0,0,0,0,0,0}, (const void *)(gm_chpo8tfjean), {8,0,0,0,0,0,0,0}, (const void *)(gm_c19umjpmhmi), {12,0,0,0,0,0,0,0}, (const void *)(gm_c6ju8nvrgpr), {11,0,0,0,0,0,0,0}, (const void *)(gm_cr23ncq1ref), {9,0,0,0,0,0,0,0}, (const void *)(gm_cf71m93allv), {3,0,0,0,0,0,0,0}, (const void *)(gm_cb0ipsu9omv), {3,0,0,0,0,0,0,0}, (const void *)(gm_crqtf8q1q5l), {13,0,0,0,0,0,0,0}, (const void *)(gm_coch9gnvmep), {11,0,0,0,0,0,0,0}, (const void *)(gm_cscdkaq27uu), {10,0,0,0,0,0,0,0}, (const void *)(gm_c9bq2l695cq), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnukgoieaaa), {7,0,0,0,0,0,0,0}, (const void *)(gm_c4ed3cksrg6), {11,0,0,0,0,0,0,0}, (const void *)(gm_cg5rorg41qf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cojub4vl0oh), {5,0,0,0,0,0,0,0}, (const void *)(gm_cch8089nqrk), {9,0,0,0,0,0,0,0}, (const void *)(gm_cvs3lg2tirg), {9,0,0,0,0,0,0,0}, (const void *)(gm_cqb0f1v7r3d), {12,0,0,0,0,0,0,0}, (const void *)(gm_c80ssr16s6a), {10,0,0,0,0,0,0,0}, (const void *)(gm_ca7t0me9voh), {6,0,0,0,0,0,0,0}, (const void *)(gm_cu5dsn94a9p), {3,0,0,0,0,0,0,0}}};
const gm_clp0sh2cgr2_t gm_clp0sh2cgr2[1] __attribute__((aligned(8))) = {{(const void *)(gm_crri3fcfba6), {86,0,0,0,0,0,0,0}}};
const gm_k10voes590i_t gm_k10voes590i[1] __attribute__((aligned(8))) = {{(const void *)(gm_sljn8aau5qd4v), {22,0,0,0,0,0,0,0,20,0,0,0,94,0,0,0}, (const void *)(gm_s1k6vrpuaktdj), {12,0,0,0,0,0,0,0}}};
const gm_k1p1gtcfi7g_t gm_k1p1gtcfi7g[1] __attribute__((aligned(8))) = {{(const void *)(gm_sa29n3fkrpbdt), {23,0,0,0,0,0,0,0,23,0,0,0,29,0,0,0}, (const void *)(gm_sppi3p46qtdlg), {15,0,0,0,0,0,0,0}}};
const gm_k1sglddf0ks_t gm_k1sglddf0ks[1] __attribute__((aligned(8))) = {{(const void *)(gm_spgdn9lqvbb1r), {27,0,0,0,0,0,0,0,54,0,0,0,16,0,0,0}, (const void *)(gm_s89ntm9oqg9m0), {11,0,0,0,0,0,0,0}}};
const gm_k2ic2h6pvkl_t gm_k2ic2h6pvkl[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb4m5qm2daehm), {21,0,0,0,0,0,0,0,27,2,0,0,39,0,0,0}, (const void *)(gm_sqvb27hiolbh8), {10,0,0,0,0,0,0,0}}};
const gm_k2r99k1gv6d_t gm_k2r99k1gv6d[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6d57grm686e3), {26,0,0,0,0,0,0,0,67,1,0,0,45,0,0,0}, (const void *)(gm_soogmlptfncs1), {11,0,0,0,0,0,0,0}}};
const gm_k3fnlg24vjd_t gm_k3fnlg24vjd[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssjpne8pvea7e), {22,0,0,0,0,0,0,0,90,0,0,0,15,0,0,0}, (const void *)(gm_sffaaft3ajevm), {13,0,0,0,0,0,0,0}}};
const gm_k3haciddsd0_t gm_k3haciddsd0[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssjpne8pvea7e), {22,0,0,0,0,0,0,0,84,0,0,0,14,0,0,0}, (const void *)(gm_sffaaft3ajevm), {13,0,0,0,0,0,0,0}}};
const gm_k3pqdt4g89k_t gm_k3pqdt4g89k[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,253,0,0,0,21,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_k7100pl0m6j_t gm_k7100pl0m6j[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7nelggmsos42), {26,0,0,0,0,0,0,0,13,2,0,0,29,0,0,0}, (const void *)(gm_sf76hs71uqrav), {10,0,0,0,0,0,0,0}}};
const gm_k7av5nr6efq_t gm_k7av5nr6efq[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,161,1,0,0,20,0,0,0}, (const void *)(gm_seuvbccnpe8q7), {8,0,0,0,0,0,0,0}}};
const gm_k7h6ruia03c_t gm_k7h6ruia03c[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,151,1,0,0,16,0,0,0}, (const void *)(gm_seuvbccnpe8q7), {8,0,0,0,0,0,0,0}}};
const gm_k8d3up6q2c1_t gm_k8d3up6q2c1[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,7,1,0,0,14,0,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_k9mdkfmp2n5_t gm_k9mdkfmp2n5[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkpbu0t25nrh), {27,0,0,0,0,0,0,0,151,0,0,0,14,0,0,0}, (const void *)(gm_s8tcfoh4csv95), {20,0,0,0,0,0,0,0}}};
const gm_ka9fmtg901n_t gm_ka9fmtg901n[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,44,0,0,0,77,0,0,0}, (const void *)(gm_sgc0gatbmtea3), {12,0,0,0,0,0,0,0}}};
const gm_kaejseosuce_t gm_kaejseosuce[1] __attribute__((aligned(8))) = {{(const void *)(gm_sdl8tumkl2cie), {23,0,0,0,0,0,0,0,31,0,0,0,11,0,0,0}, (const void *)(gm_s5c2dq7jchqnm), {8,0,0,0,0,0,0,0}}};
const gm_kav3reoss9d_t gm_kav3reoss9d[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3dhhc4laniae), {21,0,0,0,0,0,0,0,43,2,0,0,17,0,0,0}, (const void *)(gm_s6fmmm148r6o3), {11,0,0,0,0,0,0,0}}};
const gm_kb1a8dku5fe_t gm_kb1a8dku5fe[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgksioc7kn741), {21,0,0,0,0,0,0,0,54,0,0,0,28,0,0,0}, (const void *)(gm_s9jmloct2mk5m), {10,0,0,0,0,0,0,0}}};
const gm_kc8c53d0lj2_t gm_kc8c53d0lj2[1] __attribute__((aligned(8))) = {{(const void *)(gm_sr4magk9naq4q), {22,0,0,0,0,0,0,0,230,0,0,0,54,0,0,0}, (const void *)(gm_spki3o9t7n682), {3,0,0,0,0,0,0,0}}};
const gm_kccmg37mati_t gm_kccmg37mati[1] __attribute__((aligned(8))) = {{(const void *)(gm_spmlh93537vbl), {25,0,0,0,0,0,0,0,14,0,0,0,37,0,0,0}, (const void *)(gm_sfjsmf1lebgp7), {13,0,0,0,0,0,0,0}}};
const gm_kcffn65v9u5_t gm_kcffn65v9u5[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,14,1,0,0,22,0,0,0}, (const void *)(gm_s79dkmc2rhan7), {11,0,0,0,0,0,0,0}}};
const gm_kdtfsvat7kf_t gm_kdtfsvat7kf[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfde9lsgge1ld), {25,0,0,0,0,0,0,0,18,1,0,0,13,0,0,0}, (const void *)(gm_s5hp4n46rtp6j), {14,0,0,0,0,0,0,0}}};
const gm_kesfr4aoiaq_t gm_kesfr4aoiaq[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,186,0,0,0,38,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_kfjkh3t2qbp_t gm_kfjkh3t2qbp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sod98slk3vnra), {19,0,0,0,0,0,0,0,131,2,0,0,80,0,0,0}, (const void *)(gm_s0kbmt1jdfkkg), {13,0,0,0,0,0,0,0}}};
const gm_kfrjgnet54l_t gm_kfrjgnet54l[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7nt72u848oha), {27,0,0,0,0,0,0,0,153,1,0,0,32,0,0,0}, (const void *)(gm_sbnl5kqr464tc), {20,0,0,0,0,0,0,0}}};
const gm_kgbld7ssi0e_t gm_kgbld7ssi0e[1] __attribute__((aligned(8))) = {{(const void *)(gm_s276s8986o4r3), {22,0,0,0,0,0,0,0,197,2,0,0,24,0,0,0}, (const void *)(gm_sefndhhn10fqn), {14,0,0,0,0,0,0,0}}};
const gm_kh7kpecsvat_t gm_kh7kpecsvat[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,251,1,0,0,9,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_kjgls74n7fk_t gm_kjgls74n7fk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbg7brok07hu6), {25,0,0,0,0,0,0,0,244,0,0,0,15,0,0,0}, (const void *)(gm_sfq7jo2sems7g), {6,0,0,0,0,0,0,0}}};
const gm_kjnp2i2crqo_t gm_kjnp2i2crqo[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,12,1,0,0,27,0,0,0}, (const void *)(gm_sdl557c0gjrbv), {9,0,0,0,0,0,0,0}}};
const gm_kjpj62299c3_t gm_kjpj62299c3[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,155,1,0,0,15,0,0,0}, (const void *)(gm_seuvbccnpe8q7), {8,0,0,0,0,0,0,0}}};
const gm_kkmrp142o81_t gm_kkmrp142o81[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,159,1,0,0,13,0,0,0}, (const void *)(gm_sm7p819bg8637), {12,0,0,0,0,0,0,0}}};
const gm_km2h9cfigrc_t gm_km2h9cfigrc[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,11,1,0,0,10,1,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_km5ch4e1ot0_t gm_km5ch4e1ot0[1] __attribute__((aligned(8))) = {{(const void *)(gm_st8vis9r8b4d9), {30,0,0,0,0,0,0,0,5,1,0,0,13,0,0,0}, (const void *)(gm_sgigddulmkc6c), {6,0,0,0,0,0,0,0}}};
const gm_kmdlrbapk84_t gm_kmdlrbapk84[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,172,0,0,0,17,0,0,0}, (const void *)(gm_sq2e6tj3vu7de), {9,0,0,0,0,0,0,0}}};
const gm_kmmldkuarq6_t gm_kmmldkuarq6[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb4m5qm2daehm), {21,0,0,0,0,0,0,0,142,2,0,0,39,0,0,0}, (const void *)(gm_sqvb27hiolbh8), {10,0,0,0,0,0,0,0}}};
const gm_kmu1g9o81cs_t gm_kmu1g9o81cs[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,215,1,0,0,18,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_knjsqqlgqbb_t gm_knjsqqlgqbb[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssffver18si54), {24,0,0,0,0,0,0,0,198,3,0,0,21,0,0,0}, (const void *)(gm_sv0285a7k6k1l), {12,0,0,0,0,0,0,0}}};
const gm_kpd3g2phao3_t gm_kpd3g2phao3[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,135,0,0,0,15,0,0,0}, (const void *)(gm_s11md0m8iil36), {9,0,0,0,0,0,0,0}}};
const gm_kqljs3rcgho_t gm_kqljs3rcgho[1] __attribute__((aligned(8))) = {{(const void *)(gm_shr4oir69c7p9), {27,0,0,0,0,0,0,0,37,0,0,0,13,0,0,0}, (const void *)(gm_si9au686nglna), {7,0,0,0,0,0,0,0}}};
const gm_krega2g0qoa_t gm_krega2g0qoa[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkpbu0t25nrh), {27,0,0,0,0,0,0,0,150,0,0,0,13,0,0,0}, (const void *)(gm_s8tcfoh4csv95), {20,0,0,0,0,0,0,0}}};
const gm_krsl02idpsp_t gm_krsl02idpsp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,153,1,0,0,41,0,0,0}, (const void *)(gm_s3s3f51deldvl), {15,0,0,0,0,0,0,0}}};
const gm_kt94m86uiu0_t gm_kt94m86uiu0[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,11,1,0,0,55,1,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_ku0gndq25m1_t gm_ku0gndq25m1[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,29,1,0,0,50,0,0,0}, (const void *)(gm_srgomhqckrjuc), {9,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl00eps1l57c5a_s[] = {NULL, NULL};
const gm_spec *const gm_tpl051t251mssfu_s[] = {NULL};
const gm_spec *const gm_tpl09i91qe7df8d_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0dd4lq7ke94q_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0e9lsd9cbqaf_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0o80ilivc5vg_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0qht8d5me9ih_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0tljhf3n7k2p_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0v2pofusugn6_s[] = {NULL};
const gm_spec *const gm_tpl17l9mok2be4a_s[] = {NULL};
const gm_spec *const gm_tpl1jgkoe8u9299_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl1na3pd9egd42_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl1ut7q7afn48u_s[] = {NULL, NULL};
const gm_spec *const gm_tpl25kthbf516e6_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2a7pmi7aq67m_s[] = {NULL};
const gm_spec *const gm_tpl2dia2gbnfh9l_s[] = {&(gm_spec){32, 0, 0, 0, 0, 5, 0u, -1}};
const gm_spec *const gm_tpl2dnrl9bvc2hf_s[] = {NULL};
const gm_spec *const gm_tpl3052vn0bjbcl_s[] = {NULL, NULL};
const gm_spec *const gm_tpl355ags9581ob_s[] = {NULL, NULL};
const gm_spec *const gm_tpl37q9cimrglbm_s[] = {NULL, NULL};
const gm_spec *const gm_tpl3cldid2v21cr_s[] = {NULL, NULL};
const gm_spec *const gm_tpl3kfnv3qa5itp_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl3v2bn2jpabsf_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 1}};
const gm_spec *const gm_tpl43224j8old0s_s[] = {NULL};
const gm_spec *const gm_tpl4j60geuv9mvj_s[] = {NULL};
const gm_spec *const gm_tpl4q85bhnvebi6_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4upfck3qu2er_s[] = {NULL, NULL};
const gm_spec *const gm_tpl51qtie2a1sci_s[] = {NULL};
const gm_spec *const gm_tpl56vg2jjplgvg_s[] = {NULL};
const gm_spec *const gm_tpl570sljg0ivt5_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl58k6ai39p40h_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5c6n9e2iidjc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5m0ku1mi16i0_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5n5ddjmjlhjb_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl5qm9nkkj1gjg_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5utcgga3g5km_s[] = {NULL, NULL};
const gm_spec *const gm_tpl606t7k5n88ss_s[] = {NULL, NULL};
const gm_spec *const gm_tpl63djfct0mcad_s[] = {NULL};
const gm_spec *const gm_tpl6bbk9j7tkvf7_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl6gc9e2atg845_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl6gmot6d7lh6n_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl6lldue1mm65c_s[] = {NULL};
const gm_spec *const gm_tpl6rgl0akrj87c_s[] = {NULL};
const gm_spec *const gm_tpl6u21hsinpli4_s[] = {NULL};
const gm_spec *const gm_tpl6vpun0o009om_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl725frec6ncea_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl79nismitt9uh_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7meurf74nbc1_s[] = {NULL};
const gm_spec *const gm_tpl7qhjt2sh6hk9_s[] = {NULL, NULL};
const gm_spec *const gm_tpl88ij4e6nvk4u_s[] = {NULL};
const gm_spec *const gm_tpl8g9lchslmbjf_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9pelssvuodft_s[] = {NULL};
const gm_spec *const gm_tplagt25ql42kpb_s[] = {NULL, NULL};
const gm_spec *const gm_tplaoelja80vfud_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplb65vbfi8ip90_s[] = {NULL, NULL};
const gm_spec *const gm_tplba0kefu5gu2c_s[] = {NULL};
const gm_spec *const gm_tplbckos3fl05qe_s[] = {NULL, NULL};
const gm_spec *const gm_tplbgu1ah9e6d87_s[] = {NULL};
const gm_spec *const gm_tplbne5c6lug6q5_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbuqsocd18odl_s[] = {NULL};
const gm_spec *const gm_tplcd6nl7u265qf_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcjeg5mjcrb8d_s[] = {NULL};
const gm_spec *const gm_tpld3o5iqghffqq_s[] = {NULL, NULL};
const gm_spec *const gm_tpld6a9rk5r1ghn_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplda38mm1025ge_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tple377dkn6pj7u_s[] = {NULL};
const gm_spec *const gm_tpleb7ph7fjnlbm_s[] = {NULL, NULL};
const gm_spec *const gm_tpleg5u95laqcd0_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplehdlhcjrkpdu_s[] = {NULL, NULL};
const gm_spec *const gm_tplej21mtlj140h_s[] = {NULL, NULL};
const gm_spec *const gm_tplend28usp6tsd_s[] = {NULL};
const gm_spec *const gm_tplepdvp8ofjal7_s[] = {NULL};
const gm_spec *const gm_tplf9crpl3nv17l_s[] = {NULL};
const gm_spec *const gm_tplfc08pcq9dhq6_s[] = {NULL, NULL};
const gm_spec *const gm_tplfnm34ailh6k9_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplh77qt2i1svjd_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplhnpn03800fme_s[] = {NULL, NULL};
const gm_spec *const gm_tpli2qk88n6tll4_s[] = {NULL};
const gm_spec *const gm_tplj3bqjm2hv786_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpljclhasnf2sgk_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpljdnrgbsps94k_s[] = {NULL, NULL};
const gm_spec *const gm_tpljm6mn1j3nrs6_s[] = {NULL, NULL};
const gm_spec *const gm_tpljrnhpq6u2o61_s[] = {NULL, NULL};
const gm_spec *const gm_tpljubfenqh4454_s[] = {NULL};
const gm_spec *const gm_tplkte26oe5429d_s[] = {NULL};
const gm_spec *const gm_tpll1g8iua2gpdb_s[] = {NULL, NULL};
const gm_spec *const gm_tpll1t63hmppo21_s[] = {NULL};
const gm_spec *const gm_tpll3bcqsckmobi_s[] = {NULL};
const gm_spec *const gm_tpll408251sp58f_s[] = {NULL};
const gm_spec *const gm_tpll8q455cp9mhi_s[] = {NULL, NULL};
const gm_spec *const gm_tplld0dt78h0tum_s[] = {NULL};
const gm_spec *const gm_tpllmofqkiu75lh_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpllp788bsiqs1r_s[] = {NULL};
const gm_spec *const gm_tpllqboe50ngs7g_s[] = {NULL};
const gm_spec *const gm_tplm6eva47f6qld_s[] = {NULL};
const gm_spec *const gm_tplmkht37kb7gru_s[] = {NULL};
const gm_spec *const gm_tpln2bfb96sbsnj_s[] = {NULL};
const gm_spec *const gm_tpln4i290aeoim9_s[] = {NULL, NULL};
const gm_spec *const gm_tplnd5opdv87prb_s[] = {NULL};
const gm_spec *const gm_tplnevoink17fov_s[] = {NULL, NULL};
const gm_spec *const gm_tplnh359qrng71h_s[] = {NULL, NULL};
const gm_spec *const gm_tplnndmi09f8nur_s[] = {NULL};
const gm_spec *const gm_tplnr3ridveqobn_s[] = {NULL};
const gm_spec *const gm_tplnrt3ito76b2v_s[] = {NULL};
const gm_spec *const gm_tplns4e3al0r331_s[] = {NULL};
const gm_spec *const gm_tplo2tal1e749if_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplogtdrvl783rp_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tploh8l9phm91d3_s[] = {NULL};
const gm_spec *const gm_tplpisv4chqaruo_s[] = {NULL};
const gm_spec *const gm_tplpqtqehhhq7oj_s[] = {NULL, NULL};
const gm_spec *const gm_tplpvfl1p0n8is8_s[] = {NULL, NULL};
const gm_spec *const gm_tplpvh6srii84sj_s[] = {NULL};
const gm_spec *const gm_tplq0gioeoiukeh_s[] = {NULL, NULL};
const gm_spec *const gm_tplq2990pmh4vlq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplq54tg5m6aueh_s[] = {NULL};
const gm_spec *const gm_tplq73iq4gr17op_s[] = {NULL};
const gm_spec *const gm_tplqc1ev2l2fda9_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplqk3ejs6j0ne5_s[] = {NULL, NULL};
const gm_spec *const gm_tplqqp2n2j62fgo_s[] = {NULL, NULL};
const gm_spec *const gm_tplr35nagqnpmad_s[] = {NULL};
const gm_spec *const gm_tplr7712ujh33fl_s[] = {NULL, NULL};
const gm_spec *const gm_tplr9ocl0upgsti_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrcurrnquacuf_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplsg1jhb9vp948_s[] = {NULL, NULL};
const gm_spec *const gm_tplsk8in0nloalf_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplsns868vihk0u_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplso413blsqnmm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplsprcf029gsqc_s[] = {NULL, NULL};
const gm_spec *const gm_tplssaa10hmu9hg_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplt9o3qfo5dqct_s[] = {NULL};
const gm_spec *const gm_tplu7gkm8brh8s9_s[] = {NULL};
const gm_spec *const gm_tplua69gir871ue_s[] = {NULL};
const gm_spec *const gm_tplubjng587610o_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplue5m5sk8b446_s[] = {NULL, NULL};
const gm_spec *const gm_tplukjghf5ng2te_s[] = {NULL, NULL};
const gm_spec *const gm_tplvflfleui9qjm_s[] = {NULL};
const gm_spec *const gm_tplvj9n0kinsqlj_s[] = {NULL};
const gm_spec *const gm_tplvm52cg2hs7v4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplvvtt1jk959m0_s[] = {NULL};
const gm_tmpl gm_tpl06vq09a1bq44 = {4u, gm_tpl06vq09a1bq44_p, gm_tpl06vq09a1bq44_i, gm_tpl06vq09a1bq44_s};
const gm_tmpl gm_tpl0e782j7cr191 = {3u, gm_tpl0e782j7cr191_p, gm_tpl0e782j7cr191_i, gm_tpl0e782j7cr191_s};
const gm_tmpl gm_tpl0fdke0kkivcj = {2u, gm_tpl0fdke0kkivcj_p, gm_tpl0fdke0kkivcj_i, gm_tpl0fdke0kkivcj_s};
const gm_tmpl gm_tpl0hj8n522c0jr = {1u, gm_tpl0hj8n522c0jr_p, gm_tpl0hj8n522c0jr_i, gm_tpl0hj8n522c0jr_s};
const gm_tmpl gm_tpl0ke3r8fiia4r = {1u, gm_tpl0ke3r8fiia4r_p, gm_tpl0ke3r8fiia4r_i, gm_tpl0ke3r8fiia4r_s};
const gm_tmpl gm_tpl0oli8trq10sp = {3u, gm_tpl0oli8trq10sp_p, gm_tpl0oli8trq10sp_i, gm_tpl0oli8trq10sp_s};
const gm_tmpl gm_tpl0u0hke6b77dt = {4u, gm_tpl0u0hke6b77dt_p, gm_tpl0u0hke6b77dt_i, gm_tpl0u0hke6b77dt_s};
const gm_tmpl gm_tpl16gsv91msflc = {1u, gm_tpl16gsv91msflc_p, gm_tpl16gsv91msflc_i, gm_tpl16gsv91msflc_s};
const gm_tmpl gm_tpl1hek9uhvdtmo = {5u, gm_tpl1hek9uhvdtmo_p, gm_tpl1hek9uhvdtmo_i, gm_tpl1hek9uhvdtmo_s};
const gm_tmpl gm_tpl1nqa0en23gvp = {1u, gm_tpl1nqa0en23gvp_p, gm_tpl1nqa0en23gvp_i, gm_tpl1nqa0en23gvp_s};
const gm_tmpl gm_tpl1o8uodh0pvjc = {2u, gm_tpl1o8uodh0pvjc_p, gm_tpl1o8uodh0pvjc_i, gm_tpl1o8uodh0pvjc_s};
const gm_tmpl gm_tpl1pfe6dsac6dr = {1u, gm_tpl1pfe6dsac6dr_p, gm_tpl1pfe6dsac6dr_i, gm_tpl1pfe6dsac6dr_s};
const gm_tmpl gm_tpl1ut7q7afn48u = {2u, gm_tpl1ut7q7afn48u_p, gm_tpl1ut7q7afn48u_i, gm_tpl1ut7q7afn48u_s};
const gm_tmpl gm_tpl2a7pmi7aq67m = {1u, gm_tpl2a7pmi7aq67m_p, gm_tpl2a7pmi7aq67m_i, gm_tpl2a7pmi7aq67m_s};
const gm_tmpl gm_tpl2aofg9dsfuds = {2u, gm_tpl2aofg9dsfuds_p, gm_tpl2aofg9dsfuds_i, gm_tpl2aofg9dsfuds_s};
const gm_tmpl gm_tpl352s0p85j412 = {1u, gm_tpl352s0p85j412_p, gm_tpl352s0p85j412_i, gm_tpl352s0p85j412_s};
const gm_tmpl gm_tpl3kfnv3qa5itp = {7u, gm_tpl3kfnv3qa5itp_p, gm_tpl3kfnv3qa5itp_i, gm_tpl3kfnv3qa5itp_s};
const gm_tmpl gm_tpl444untmuvpno = {1u, gm_tpl444untmuvpno_p, gm_tpl444untmuvpno_i, gm_tpl444untmuvpno_s};
const gm_tmpl gm_tpl4fm7lnhj31fn = {1u, gm_tpl4fm7lnhj31fn_p, gm_tpl4fm7lnhj31fn_i, gm_tpl4fm7lnhj31fn_s};
const gm_tmpl gm_tpl4isjs1bg9fhg = {1u, gm_tpl4isjs1bg9fhg_p, gm_tpl4isjs1bg9fhg_i, gm_tpl4isjs1bg9fhg_s};
const gm_tmpl gm_tpl4vjhulqo9e1j = {1u, gm_tpl4vjhulqo9e1j_p, gm_tpl4vjhulqo9e1j_i, gm_tpl4vjhulqo9e1j_s};
const gm_tmpl gm_tpl52cv2e94esne = {1u, gm_tpl52cv2e94esne_p, gm_tpl52cv2e94esne_i, gm_tpl52cv2e94esne_s};
const gm_tmpl gm_tpl56vmcuv96cg9 = {2u, gm_tpl56vmcuv96cg9_p, gm_tpl56vmcuv96cg9_i, gm_tpl56vmcuv96cg9_s};
const gm_tmpl gm_tpl5cgoa6ddohcv = {1u, gm_tpl5cgoa6ddohcv_p, gm_tpl5cgoa6ddohcv_i, gm_tpl5cgoa6ddohcv_s};
const gm_tmpl gm_tpl5h4mc65ti3jt = {1u, gm_tpl5h4mc65ti3jt_p, gm_tpl5h4mc65ti3jt_i, gm_tpl5h4mc65ti3jt_s};
const gm_tmpl gm_tpl5st0uuf0quab = {1u, gm_tpl5st0uuf0quab_p, gm_tpl5st0uuf0quab_i, gm_tpl5st0uuf0quab_s};
const gm_tmpl gm_tpl5vfcnh2qs08h = {1u, gm_tpl5vfcnh2qs08h_p, gm_tpl5vfcnh2qs08h_i, gm_tpl5vfcnh2qs08h_s};
const gm_tmpl gm_tpl64qrh372lslh = {3u, gm_tpl64qrh372lslh_p, gm_tpl64qrh372lslh_i, gm_tpl64qrh372lslh_s};
const gm_tmpl gm_tpl68oh02lfq7s5 = {2u, gm_tpl68oh02lfq7s5_p, gm_tpl68oh02lfq7s5_i, gm_tpl68oh02lfq7s5_s};
const gm_tmpl gm_tpl6lldue1mm65c = {1u, gm_tpl6lldue1mm65c_p, gm_tpl6lldue1mm65c_i, gm_tpl6lldue1mm65c_s};
const gm_tmpl gm_tpl6nogrqoer8f6 = {3u, gm_tpl6nogrqoer8f6_p, gm_tpl6nogrqoer8f6_i, gm_tpl6nogrqoer8f6_s};
const gm_tmpl gm_tpl6tu8f1h1mg85 = {1u, gm_tpl6tu8f1h1mg85_p, gm_tpl6tu8f1h1mg85_i, gm_tpl6tu8f1h1mg85_s};
const gm_tmpl gm_tpl75bcbum1ntsg = {1u, gm_tpl75bcbum1ntsg_p, gm_tpl75bcbum1ntsg_i, gm_tpl75bcbum1ntsg_s};
const gm_tmpl gm_tpl7g7g3h6bn28m = {2u, gm_tpl7g7g3h6bn28m_p, gm_tpl7g7g3h6bn28m_i, gm_tpl7g7g3h6bn28m_s};
const gm_tmpl gm_tpl84co505h34ud = {1u, gm_tpl84co505h34ud_p, gm_tpl84co505h34ud_i, gm_tpl84co505h34ud_s};
const gm_tmpl gm_tpl8n8tqc0am7tv = {1u, gm_tpl8n8tqc0am7tv_p, gm_tpl8n8tqc0am7tv_i, gm_tpl8n8tqc0am7tv_s};
const gm_tmpl gm_tpl8urde81v7030 = {4u, gm_tpl8urde81v7030_p, gm_tpl8urde81v7030_i, gm_tpl8urde81v7030_s};
const gm_tmpl gm_tpl90il9jd672g8 = {1u, gm_tpl90il9jd672g8_p, gm_tpl90il9jd672g8_i, gm_tpl90il9jd672g8_s};
const gm_tmpl gm_tpl94ei7rae9si2 = {1u, gm_tpl94ei7rae9si2_p, gm_tpl94ei7rae9si2_i, gm_tpl94ei7rae9si2_s};
const gm_tmpl gm_tpl9bim66fl3b37 = {2u, gm_tpl9bim66fl3b37_p, gm_tpl9bim66fl3b37_i, gm_tpl9bim66fl3b37_s};
const gm_tmpl gm_tpl9ljuo8s7738q = {1u, gm_tpl9ljuo8s7738q_p, gm_tpl9ljuo8s7738q_i, gm_tpl9ljuo8s7738q_s};
const gm_tmpl gm_tpl9qc9gsejh10d = {6u, gm_tpl9qc9gsejh10d_p, gm_tpl9qc9gsejh10d_i, gm_tpl9qc9gsejh10d_s};
const gm_tmpl gm_tpl9uslg4i3oo2s = {1u, gm_tpl9uslg4i3oo2s_p, gm_tpl9uslg4i3oo2s_i, gm_tpl9uslg4i3oo2s_s};
const gm_tmpl gm_tpla15qb3qedeuc = {1u, gm_tpla15qb3qedeuc_p, gm_tpla15qb3qedeuc_i, gm_tpla15qb3qedeuc_s};
const gm_tmpl gm_tpla40c8v3ugupi = {1u, gm_tpla40c8v3ugupi_p, gm_tpla40c8v3ugupi_i, gm_tpla40c8v3ugupi_s};
const gm_tmpl gm_tpla6bh7vggjpkn = {1u, gm_tpla6bh7vggjpkn_p, gm_tpla6bh7vggjpkn_i, gm_tpla6bh7vggjpkn_s};
const gm_tmpl gm_tplad75mid9f0qe = {1u, gm_tplad75mid9f0qe_p, gm_tplad75mid9f0qe_i, gm_tplad75mid9f0qe_s};
const gm_tmpl gm_tplaemahh05v026 = {1u, gm_tplaemahh05v026_p, gm_tplaemahh05v026_i, gm_tplaemahh05v026_s};
const gm_tmpl gm_tplamv2e4uailq7 = {2u, gm_tplamv2e4uailq7_p, gm_tplamv2e4uailq7_i, gm_tplamv2e4uailq7_s};
const gm_tmpl gm_tplauovau02a1mp = {6u, gm_tplauovau02a1mp_p, gm_tplauovau02a1mp_i, gm_tplauovau02a1mp_s};
const gm_tmpl gm_tplb1gestv9ofck = {2u, gm_tplb1gestv9ofck_p, gm_tplb1gestv9ofck_i, gm_tplb1gestv9ofck_s};
const gm_tmpl gm_tplbhr53qk9g6ch = {4u, gm_tplbhr53qk9g6ch_p, gm_tplbhr53qk9g6ch_i, gm_tplbhr53qk9g6ch_s};
const gm_tmpl gm_tplbj3gvifc61li = {1u, gm_tplbj3gvifc61li_p, gm_tplbj3gvifc61li_i, gm_tplbj3gvifc61li_s};
const gm_tmpl gm_tplblsk2k5t46dn = {1u, gm_tplblsk2k5t46dn_p, gm_tplblsk2k5t46dn_i, gm_tplblsk2k5t46dn_s};
const gm_tmpl gm_tplbndaeg2jut2s = {4u, gm_tplbndaeg2jut2s_p, gm_tplbndaeg2jut2s_i, gm_tplbndaeg2jut2s_s};
const gm_tmpl gm_tplbne5c6lug6q5 = {3u, gm_tplbne5c6lug6q5_p, gm_tplbne5c6lug6q5_i, gm_tplbne5c6lug6q5_s};
const gm_tmpl gm_tplc0jhs849b438 = {1u, gm_tplc0jhs849b438_p, gm_tplc0jhs849b438_i, gm_tplc0jhs849b438_s};
const gm_tmpl gm_tplc2ir650ohv3d = {1u, gm_tplc2ir650ohv3d_p, gm_tplc2ir650ohv3d_i, gm_tplc2ir650ohv3d_s};
const gm_tmpl gm_tplcbc0rm8gc6d9 = {1u, gm_tplcbc0rm8gc6d9_p, gm_tplcbc0rm8gc6d9_i, gm_tplcbc0rm8gc6d9_s};
const gm_tmpl gm_tplccs2j0kgin1q = {4u, gm_tplccs2j0kgin1q_p, gm_tplccs2j0kgin1q_i, gm_tplccs2j0kgin1q_s};
const gm_tmpl gm_tplcjeg5mjcrb8d = {1u, gm_tplcjeg5mjcrb8d_p, gm_tplcjeg5mjcrb8d_i, gm_tplcjeg5mjcrb8d_s};
const gm_tmpl gm_tplcl8es85s6qrs = {1u, gm_tplcl8es85s6qrs_p, gm_tplcl8es85s6qrs_i, gm_tplcl8es85s6qrs_s};
const gm_tmpl gm_tplcqfaq9vjn7hh = {2u, gm_tplcqfaq9vjn7hh_p, gm_tplcqfaq9vjn7hh_i, gm_tplcqfaq9vjn7hh_s};
const gm_tmpl gm_tplcudcaj1iluqd = {2u, gm_tplcudcaj1iluqd_p, gm_tplcudcaj1iluqd_i, gm_tplcudcaj1iluqd_s};
const gm_tmpl gm_tpldm0f92v61rgi = {1u, gm_tpldm0f92v61rgi_p, gm_tpldm0f92v61rgi_i, gm_tpldm0f92v61rgi_s};
const gm_tmpl gm_tpldn0f5pu1hnuj = {3u, gm_tpldn0f5pu1hnuj_p, gm_tpldn0f5pu1hnuj_i, gm_tpldn0f5pu1hnuj_s};
const gm_tmpl gm_tpldnca4vvdfaim = {5u, gm_tpldnca4vvdfaim_p, gm_tpldnca4vvdfaim_i, gm_tpldnca4vvdfaim_s};
const gm_tmpl gm_tpldpi521pvp06p = {1u, gm_tpldpi521pvp06p_p, gm_tpldpi521pvp06p_i, gm_tpldpi521pvp06p_s};
const gm_tmpl gm_tpldsui47p71ms3 = {1u, gm_tpldsui47p71ms3_p, gm_tpldsui47p71ms3_i, gm_tpldsui47p71ms3_s};
const gm_tmpl gm_tpldtv4ooqtkvgm = {1u, gm_tpldtv4ooqtkvgm_p, gm_tpldtv4ooqtkvgm_i, gm_tpldtv4ooqtkvgm_s};
const gm_tmpl gm_tpldunbbu9dpisn = {1u, gm_tpldunbbu9dpisn_p, gm_tpldunbbu9dpisn_i, gm_tpldunbbu9dpisn_s};
const gm_tmpl gm_tple59d4hgjgp3n = {2u, gm_tple59d4hgjgp3n_p, gm_tple59d4hgjgp3n_i, gm_tple59d4hgjgp3n_s};
const gm_tmpl gm_tple75bobdc6q0g = {2u, gm_tple75bobdc6q0g_p, gm_tple75bobdc6q0g_i, gm_tple75bobdc6q0g_s};
const gm_tmpl gm_tple9knq1gkrpqp = {2u, gm_tple9knq1gkrpqp_p, gm_tple9knq1gkrpqp_i, gm_tple9knq1gkrpqp_s};
const gm_tmpl gm_tpleg5aqdp4emfg = {2u, gm_tpleg5aqdp4emfg_p, gm_tpleg5aqdp4emfg_i, gm_tpleg5aqdp4emfg_s};
const gm_tmpl gm_tplehc5f52ftol1 = {2u, gm_tplehc5f52ftol1_p, gm_tplehc5f52ftol1_i, gm_tplehc5f52ftol1_s};
const gm_tmpl gm_tplekdseqnnupsj = {2u, gm_tplekdseqnnupsj_p, gm_tplekdseqnnupsj_i, gm_tplekdseqnnupsj_s};
const gm_tmpl gm_tplesgpqhoblugj = {2u, gm_tplesgpqhoblugj_p, gm_tplesgpqhoblugj_i, gm_tplesgpqhoblugj_s};
const gm_tmpl gm_tplf6hbp7abojsd = {2u, gm_tplf6hbp7abojsd_p, gm_tplf6hbp7abojsd_i, gm_tplf6hbp7abojsd_s};
const gm_tmpl gm_tplfc5euhhi8t98 = {1u, gm_tplfc5euhhi8t98_p, gm_tplfc5euhhi8t98_i, gm_tplfc5euhhi8t98_s};
const gm_tmpl gm_tplfrm74l83ht8l = {3u, gm_tplfrm74l83ht8l_p, gm_tplfrm74l83ht8l_i, gm_tplfrm74l83ht8l_s};
const gm_tmpl gm_tplfsstr25ojml5 = {1u, gm_tplfsstr25ojml5_p, gm_tplfsstr25ojml5_i, gm_tplfsstr25ojml5_s};
const gm_tmpl gm_tplfuemip10iqt4 = {3u, gm_tplfuemip10iqt4_p, gm_tplfuemip10iqt4_i, gm_tplfuemip10iqt4_s};
const gm_tmpl gm_tplg91jq41nbbkt = {2u, gm_tplg91jq41nbbkt_p, gm_tplg91jq41nbbkt_i, gm_tplg91jq41nbbkt_s};
const gm_tmpl gm_tplge1jgdcvfbq1 = {1u, gm_tplge1jgdcvfbq1_p, gm_tplge1jgdcvfbq1_i, gm_tplge1jgdcvfbq1_s};
const gm_tmpl gm_tplgfhhtcka09o4 = {3u, gm_tplgfhhtcka09o4_p, gm_tplgfhhtcka09o4_i, gm_tplgfhhtcka09o4_s};
const gm_tmpl gm_tplgl79fs8kklen = {1u, gm_tplgl79fs8kklen_p, gm_tplgl79fs8kklen_i, gm_tplgl79fs8kklen_s};
const gm_tmpl gm_tplgt8u7d5aku5b = {2u, gm_tplgt8u7d5aku5b_p, gm_tplgt8u7d5aku5b_i, gm_tplgt8u7d5aku5b_s};
const gm_tmpl gm_tplgv981r1ornoo = {1u, gm_tplgv981r1ornoo_p, gm_tplgv981r1ornoo_i, gm_tplgv981r1ornoo_s};
const gm_tmpl gm_tplh1ftcjvggl75 = {3u, gm_tplh1ftcjvggl75_p, gm_tplh1ftcjvggl75_i, gm_tplh1ftcjvggl75_s};
const gm_tmpl gm_tplhc78l95r8lfq = {3u, gm_tplhc78l95r8lfq_p, gm_tplhc78l95r8lfq_i, gm_tplhc78l95r8lfq_s};
const gm_tmpl gm_tplhdrbi5vdvbe6 = {3u, gm_tplhdrbi5vdvbe6_p, gm_tplhdrbi5vdvbe6_i, gm_tplhdrbi5vdvbe6_s};
const gm_tmpl gm_tplhos3sjrj7v9v = {1u, gm_tplhos3sjrj7v9v_p, gm_tplhos3sjrj7v9v_i, gm_tplhos3sjrj7v9v_s};
const gm_tmpl gm_tpli0v9k7mac3tj = {5u, gm_tpli0v9k7mac3tj_p, gm_tpli0v9k7mac3tj_i, gm_tpli0v9k7mac3tj_s};
const gm_tmpl gm_tplic8gc0qdtld4 = {1u, gm_tplic8gc0qdtld4_p, gm_tplic8gc0qdtld4_i, gm_tplic8gc0qdtld4_s};
const gm_tmpl gm_tplif9lfomksqi9 = {1u, gm_tplif9lfomksqi9_p, gm_tplif9lfomksqi9_i, gm_tplif9lfomksqi9_s};
const gm_tmpl gm_tpliiq04jggp7ha = {1u, gm_tpliiq04jggp7ha_p, gm_tpliiq04jggp7ha_i, gm_tpliiq04jggp7ha_s};
const gm_tmpl gm_tplj451rojbvr15 = {1u, gm_tplj451rojbvr15_p, gm_tplj451rojbvr15_i, gm_tplj451rojbvr15_s};
const gm_tmpl gm_tpljcgfng3gohsk = {2u, gm_tpljcgfng3gohsk_p, gm_tpljcgfng3gohsk_i, gm_tpljcgfng3gohsk_s};
const gm_tmpl gm_tpljpjg7sv41er0 = {1u, gm_tpljpjg7sv41er0_p, gm_tpljpjg7sv41er0_i, gm_tpljpjg7sv41er0_s};
const gm_tmpl gm_tpljq1be78i0ptp = {1u, gm_tpljq1be78i0ptp_p, gm_tpljq1be78i0ptp_i, gm_tpljq1be78i0ptp_s};
const gm_tmpl gm_tpljqhtbatb6393 = {2u, gm_tpljqhtbatb6393_p, gm_tpljqhtbatb6393_i, gm_tpljqhtbatb6393_s};
const gm_tmpl gm_tpljveu49ijrgsk = {3u, gm_tpljveu49ijrgsk_p, gm_tpljveu49ijrgsk_i, gm_tpljveu49ijrgsk_s};
const gm_tmpl gm_tplk27ieg1b14ol = {3u, gm_tplk27ieg1b14ol_p, gm_tplk27ieg1b14ol_i, gm_tplk27ieg1b14ol_s};
const gm_tmpl gm_tplk5aa8gu60p68 = {3u, gm_tplk5aa8gu60p68_p, gm_tplk5aa8gu60p68_i, gm_tplk5aa8gu60p68_s};
const gm_tmpl gm_tplkhlcq331nni9 = {2u, gm_tplkhlcq331nni9_p, gm_tplkhlcq331nni9_i, gm_tplkhlcq331nni9_s};
const gm_tmpl gm_tplkpqhnfan9vel = {1u, gm_tplkpqhnfan9vel_p, gm_tplkpqhnfan9vel_i, gm_tplkpqhnfan9vel_s};
const gm_tmpl gm_tpll60ng9eo3ai8 = {1u, gm_tpll60ng9eo3ai8_p, gm_tpll60ng9eo3ai8_i, gm_tpll60ng9eo3ai8_s};
const gm_tmpl gm_tpll8q455cp9mhi = {2u, gm_tpll8q455cp9mhi_p, gm_tpll8q455cp9mhi_i, gm_tpll8q455cp9mhi_s};
const gm_tmpl gm_tplld0dt78h0tum = {1u, gm_tplld0dt78h0tum_p, gm_tplld0dt78h0tum_i, gm_tplld0dt78h0tum_s};
const gm_tmpl gm_tpllinpkb0ktkcf = {3u, gm_tpllinpkb0ktkcf_p, gm_tpllinpkb0ktkcf_i, gm_tpllinpkb0ktkcf_s};
const gm_tmpl gm_tpllir4kiseuk2b = {3u, gm_tpllir4kiseuk2b_p, gm_tpllir4kiseuk2b_i, gm_tpllir4kiseuk2b_s};
const gm_tmpl gm_tpllmk6lj8ru3s2 = {1u, gm_tpllmk6lj8ru3s2_p, gm_tpllmk6lj8ru3s2_i, gm_tpllmk6lj8ru3s2_s};
const gm_tmpl gm_tpllnpq25q3a5a4 = {2u, gm_tpllnpq25q3a5a4_p, gm_tpllnpq25q3a5a4_i, gm_tpllnpq25q3a5a4_s};
const gm_tmpl gm_tpllp788bsiqs1r = {1u, gm_tpllp788bsiqs1r_p, gm_tpllp788bsiqs1r_i, gm_tpllp788bsiqs1r_s};
const gm_tmpl gm_tpllqbinchipsao = {2u, gm_tpllqbinchipsao_p, gm_tpllqbinchipsao_i, gm_tpllqbinchipsao_s};
const gm_tmpl gm_tplm3s512rbjb67 = {0u, gm_tplm3s512rbjb67_p, NULL, NULL};
const gm_tmpl gm_tplmr9p697ovoo7 = {3u, gm_tplmr9p697ovoo7_p, gm_tplmr9p697ovoo7_i, gm_tplmr9p697ovoo7_s};
const gm_tmpl gm_tplmueh9mdvaqub = {1u, gm_tplmueh9mdvaqub_p, gm_tplmueh9mdvaqub_i, gm_tplmueh9mdvaqub_s};
const gm_tmpl gm_tpln92q8vfbc4aq = {1u, gm_tpln92q8vfbc4aq_p, gm_tpln92q8vfbc4aq_i, gm_tpln92q8vfbc4aq_s};
const gm_tmpl gm_tplncscrjg4euhr = {2u, gm_tplncscrjg4euhr_p, gm_tplncscrjg4euhr_i, gm_tplncscrjg4euhr_s};
const gm_tmpl gm_tplno0m596p67h3 = {1u, gm_tplno0m596p67h3_p, gm_tplno0m596p67h3_i, gm_tplno0m596p67h3_s};
const gm_tmpl gm_tplo08f1kg3k97n = {4u, gm_tplo08f1kg3k97n_p, gm_tplo08f1kg3k97n_i, gm_tplo08f1kg3k97n_s};
const gm_tmpl gm_tplo867268s51oj = {1u, gm_tplo867268s51oj_p, gm_tplo867268s51oj_i, gm_tplo867268s51oj_s};
const gm_tmpl gm_tplo86vjskljqn2 = {3u, gm_tplo86vjskljqn2_p, gm_tplo86vjskljqn2_i, gm_tplo86vjskljqn2_s};
const gm_tmpl gm_tplo9jqsuhc8mto = {3u, gm_tplo9jqsuhc8mto_p, gm_tplo9jqsuhc8mto_i, gm_tplo9jqsuhc8mto_s};
const gm_tmpl gm_tploa81ch7hbsd0 = {1u, gm_tploa81ch7hbsd0_p, gm_tploa81ch7hbsd0_i, gm_tploa81ch7hbsd0_s};
const gm_tmpl gm_tploblcdf1g38ca = {1u, gm_tploblcdf1g38ca_p, gm_tploblcdf1g38ca_i, gm_tploblcdf1g38ca_s};
const gm_tmpl gm_tplod1bbc3c9s5j = {3u, gm_tplod1bbc3c9s5j_p, gm_tplod1bbc3c9s5j_i, gm_tplod1bbc3c9s5j_s};
const gm_tmpl gm_tplod6iso1fh3co = {2u, gm_tplod6iso1fh3co_p, gm_tplod6iso1fh3co_i, gm_tplod6iso1fh3co_s};
const gm_tmpl gm_tplomf18g3j9if3 = {1u, gm_tplomf18g3j9if3_p, gm_tplomf18g3j9if3_i, gm_tplomf18g3j9if3_s};
const gm_tmpl gm_tplon7jjdagu30i = {3u, gm_tplon7jjdagu30i_p, gm_tplon7jjdagu30i_i, gm_tplon7jjdagu30i_s};
const gm_tmpl gm_tplovk3lcsolbm9 = {1u, gm_tplovk3lcsolbm9_p, gm_tplovk3lcsolbm9_i, gm_tplovk3lcsolbm9_s};
const gm_tmpl gm_tplp72dgv8cvduk = {3u, gm_tplp72dgv8cvduk_p, gm_tplp72dgv8cvduk_i, gm_tplp72dgv8cvduk_s};
const gm_tmpl gm_tplpa2ap60lqeo8 = {2u, gm_tplpa2ap60lqeo8_p, gm_tplpa2ap60lqeo8_i, gm_tplpa2ap60lqeo8_s};
const gm_tmpl gm_tplpqhejpqnulcm = {1u, gm_tplpqhejpqnulcm_p, gm_tplpqhejpqnulcm_i, gm_tplpqhejpqnulcm_s};
const gm_tmpl gm_tplpvfl1p0n8is8 = {2u, gm_tplpvfl1p0n8is8_p, gm_tplpvfl1p0n8is8_i, gm_tplpvfl1p0n8is8_s};
const gm_tmpl gm_tplq3ra7ik9ej59 = {1u, gm_tplq3ra7ik9ej59_p, gm_tplq3ra7ik9ej59_i, gm_tplq3ra7ik9ej59_s};
const gm_tmpl gm_tplqh3e2aojp71u = {1u, gm_tplqh3e2aojp71u_p, gm_tplqh3e2aojp71u_i, gm_tplqh3e2aojp71u_s};
const gm_tmpl gm_tplrk7ssmsj0nao = {5u, gm_tplrk7ssmsj0nao_p, gm_tplrk7ssmsj0nao_i, gm_tplrk7ssmsj0nao_s};
const gm_tmpl gm_tplrmkc8hrdtbfh = {1u, gm_tplrmkc8hrdtbfh_p, gm_tplrmkc8hrdtbfh_i, gm_tplrmkc8hrdtbfh_s};
const gm_tmpl gm_tplrof4shrhlnf8 = {1u, gm_tplrof4shrhlnf8_p, gm_tplrof4shrhlnf8_i, gm_tplrof4shrhlnf8_s};
const gm_tmpl gm_tplrp27aeu2njq5 = {4u, gm_tplrp27aeu2njq5_p, gm_tplrp27aeu2njq5_i, gm_tplrp27aeu2njq5_s};
const gm_tmpl gm_tplrp4haaemeqja = {3u, gm_tplrp4haaemeqja_p, gm_tplrp4haaemeqja_i, gm_tplrp4haaemeqja_s};
const gm_tmpl gm_tpls6cg1uub8gfo = {1u, gm_tpls6cg1uub8gfo_p, gm_tpls6cg1uub8gfo_i, gm_tpls6cg1uub8gfo_s};
const gm_tmpl gm_tplsgc0lnghs9b6 = {4u, gm_tplsgc0lnghs9b6_p, gm_tplsgc0lnghs9b6_i, gm_tplsgc0lnghs9b6_s};
const gm_tmpl gm_tplsleqso6g0tjq = {1u, gm_tplsleqso6g0tjq_p, gm_tplsleqso6g0tjq_i, gm_tplsleqso6g0tjq_s};
const gm_tmpl gm_tplt524tdio8698 = {1u, gm_tplt524tdio8698_p, gm_tplt524tdio8698_i, gm_tplt524tdio8698_s};
const gm_tmpl gm_tpltc1l980uvcep = {2u, gm_tpltc1l980uvcep_p, gm_tpltc1l980uvcep_i, gm_tpltc1l980uvcep_s};
const gm_tmpl gm_tpltev7cklsieaq = {3u, gm_tpltev7cklsieaq_p, gm_tpltev7cklsieaq_i, gm_tpltev7cklsieaq_s};
const gm_tmpl gm_tplu2g08gg1kb39 = {1u, gm_tplu2g08gg1kb39_p, gm_tplu2g08gg1kb39_i, gm_tplu2g08gg1kb39_s};
const gm_tmpl gm_tplu3gnb6pu4f3h = {2u, gm_tplu3gnb6pu4f3h_p, gm_tplu3gnb6pu4f3h_i, gm_tplu3gnb6pu4f3h_s};
const gm_tmpl gm_tpluh0hed6nj59d = {3u, gm_tpluh0hed6nj59d_p, gm_tpluh0hed6nj59d_i, gm_tpluh0hed6nj59d_s};
const gm_tmpl gm_tplv1shkj7l87mc = {1u, gm_tplv1shkj7l87mc_p, gm_tplv1shkj7l87mc_i, gm_tplv1shkj7l87mc_s};
const gm_tmpl gm_tplv3tv8ufguj7s = {2u, gm_tplv3tv8ufguj7s_p, gm_tplv3tv8ufguj7s_i, gm_tplv3tv8ufguj7s_s};
const gm_tmpl gm_tplv516qd7l6o3q = {3u, gm_tplv516qd7l6o3q_p, gm_tplv516qd7l6o3q_i, gm_tplv516qd7l6o3q_s};
const gm_tmpl gm_tplv8tr74mkc11s = {1u, gm_tplv8tr74mkc11s_p, gm_tplv8tr74mkc11s_i, gm_tplv8tr74mkc11s_s};
const gm_tmpl gm_tplvl1jqbb33ag2 = {1u, gm_tplvl1jqbb33ag2_p, gm_tplvl1jqbb33ag2_i, gm_tplvl1jqbb33ag2_s};
const gm_tmpl gm_tplvma8di86n64c = {2u, gm_tplvma8di86n64c_p, gm_tplvma8di86n64c_i, gm_tplvma8di86n64c_s};
const gm_tmpl gm_tplvn75kjrvm9sc = {5u, gm_tplvn75kjrvm9sc_p, gm_tplvn75kjrvm9sc_i, gm_tplvn75kjrvm9sc_s};
const gm_tmpl gm_tplvqa6aqf5q6ij = {1u, gm_tplvqa6aqf5q6ij_p, gm_tplvqa6aqf5q6ij_i, gm_tplvqa6aqf5q6ij_s};
const gm_tmpl_piece gm_tpl0aluqdlmv333_p[] = {{gm_sihclrdudbhkh, 8}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0c6dqa77t4d7_p[] = {{gm_sfi2ha42r1nr2, 1}, {gm_s2ndavmvvcoki, 7}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl0epjr4745p10_p[] = {{gm_smooaouqmm8dj, 1}, {gm_shem79vgdue54, 4}, {gm_srv4dcfccuset, 2}, {gm_sd6gna8nkqir4, 3}, {gm_s6r46262afe2h, 6}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl0jqr8rur2t1a_p[] = {{gm_sq1tjja67rcah, 16}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl0rcpsn4p91ap_p[] = {{gm_see8vnu57d7bv, 61}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl17v0tkf1pke1_p[] = {{gm_s7cu46p71mpq7, 18}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl1f1njss89nj4_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl1iblbr9u646o_p[] = {{gm_sl0eq2rejro5l, 17}, {gm_ssjhh9bdn23jf, 16}};
const gm_tmpl_piece gm_tpl3dk57j0u1551_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s50se4flik7p8, 107}};
const gm_tmpl_piece gm_tpl3l3u367o9nte_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sesj9tqqcsas0, 5}};
const gm_tmpl_piece gm_tpl3qt6ss8l9cgf_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smnk1cmb990al, 6}};
const gm_tmpl_piece gm_tpl44lhnt293q4f_p[] = {{gm_sdbekdpro29kh, 38}, {gm_ss0g40l133d39, 12}, {gm_s8n08u0jdt15m, 13}, {gm_shc54lihdjk4k, 6}, {gm_spnr89edksdqp, 3}, {gm_s0adesbq24e9u, 5}, {gm_srvi01p0as8h9, 14}};
const gm_tmpl_piece gm_tpl4524ekle00ud_p[] = {{gm_ss5c184rv03vi, 17}, {gm_so1jvf7g8en80, 25}, {gm_sp7cdd0n91vli, 7}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4e4n6ul1t53g_p[] = {{gm_sdgvv61taqc3d, 10}, {gm_sp7cdd0n91vli, 7}, {gm_sfq37b3iv0k5h, 26}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4egrmgrt7crq_p[] = {{gm_s5am6q24h0f63, 10}, {gm_sqn4031c223rk, 12}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl4fm7lnhj31fn_p[] = {{gm_sn88c2jg5b9gv, 3}, {gm_shbfu7hj4uhkt, 15}};
const gm_tmpl_piece gm_tpl4qnmv5o1ceod_p[] = {{gm_slasd9g26mfnt, 11}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl4s6jv60d1ova_p[] = {{gm_sj2a9rjbqmk4h, 7}, {gm_s3e9133b3pasn, 2}, {gm_sp7cdd0n91vli, 7}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl52abrhccsn8n_p[] = {{gm_se4629k8oa1uo, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl57885m6mq8et_p[] = {{gm_s557bv2sfqcom, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl586jbfqm7ens_p[] = {{gm_s665egn7knigb, 33}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl58k6ai39p40h_p[] = {{gm_spfe58u39phsl, 20}, {gm_skedh3k15mgd3, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5jffirbo3a3v_p[] = {{gm_sl69n28ucapfg, 20}, {gm_subcm6amchfvv, 4}};
const gm_tmpl_piece gm_tpl5jhqvjrqbu80_p[] = {{gm_secrjke11f3ph, 12}, {gm_s5ke7eq8tl5gm, 426}, {gm_s3ctc5s6dfd88, 137}};
const gm_tmpl_piece gm_tpl5r25bpo8hobt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sao4mumvadoct, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5sv1c5aseav3_p[] = {{gm_s73cunn109dv3, 35}, {gm_ssnts74n1eeq5, 39}, {gm_s1u3jp3kbt7m6, 80}};
const gm_tmpl_piece gm_tpl6f612gert49l_p[] = {{gm_sm5ffrmin8340, 9}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl6gmot6d7lh6n_p[] = {{gm_s4ou57tmjn6c7, 38}, {gm_sg71mqv9mtu78, 32}, {gm_s0m0qaokk51g0, 3}, {gm_s0s45q9kur545, 14}};
const gm_tmpl_piece gm_tpl6m8ee83kb2vt_p[] = {{gm_s0nnk79up541r, 31}, {gm_sso4tmqr8gin2, 19}, {gm_sj1gcl0qo4i9p, 6}};
const gm_tmpl_piece gm_tpl6nogrqoer8f6_p[] = {{gm_s6peoato8pau5, 12}, {gm_siddm9qkt382a, 14}, {gm_snkldl7hr4htt, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl6puhq0j0f4ro_p[] = {{gm_s50pmptf3idds, 1}, {gm_srlt3o2lbc7u6, 9}};
const gm_tmpl_piece gm_tpl6rsespo9a6nq_p[] = {{gm_scdj734mhh9f0, 16}, {gm_sds0tnbefk9cl, 19}};
const gm_tmpl_piece gm_tpl6tarij4067fr_p[] = {{gm_s48ncm4g2ta6d, 20}, {gm_smqvj9ql7514n, 13}, {gm_soibsbms7vaeh, 26}};
const gm_tmpl_piece gm_tpl726l5jbs5bmh_p[] = {{gm_sbo7sr73hvg7d, 9}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl79nismitt9uh_p[] = {{gm_s0m9d22aen6f8, 1}, {gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7avuc618ph2c_p[] = {{gm_s03c24qg7i06q, 12}, {gm_sb5j6apm5mfoq, 30}};
const gm_tmpl_piece gm_tpl7b4l0929mgk1_p[] = {{gm_sasea0sobfkrs, 7}, {gm_s8ovik98r39ct, 12}, {gm_skpgi6v1lj8m9, 18}, {gm_sdhelph0q09tv, 4}};
const gm_tmpl_piece gm_tpl7e5tr64a0u6e_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_suc4jg0r7eog6, 58}};
const gm_tmpl_piece gm_tpl7gc0eivell79_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_st3ja0nqi37bv, 1}, {gm_st3ja0nqi37bv, 1}, {gm_st3ja0nqi37bv, 1}, {gm_st3ja0nqi37bv, 1}, {gm_st3ja0nqi37bv, 1}, {gm_st3ja0nqi37bv, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7qhjt2sh6hk9_p[] = {{gm_srd2ukct5o1qh, 5}, {gm_skolmnfc0ccbd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl810t9tkid6i2_p[] = {{gm_sgmt0q35kl6hc, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl83rrg6kuoi28_p[] = {{gm_sn5sjb95plsev, 26}, {gm_sh4ufq9bak51r, 12}, {gm_slqkungvid762, 14}, {gm_s9kj8vgi6430a, 5}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl8qng452btr2a_p[] = {{gm_scdj734mhh9f0, 16}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl8urde81v7030_p[] = {{gm_shhn92c601tgo, 28}, {gm_sg5gdnrith2i6, 2}, {gm_sdupocj1qjnur, 6}, {gm_stc3e0j0moc2h, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl9iaqf5bbsv8o_p[] = {{gm_skjltb6l69n5p, 10}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl9ibjmfjq0iar_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s7st0fkehmujt, 68}};
const gm_tmpl_piece gm_tpl9ladvghiqr2c_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_sqo53qdk8p225, 7}, {gm_sspjpttikh668, 26}, {gm_s1u0m6lm5u1su, 6}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl9qc9gsejh10d_p[] = {{gm_s0sgp82v8se7l, 10}, {gm_s3jsp2rrpele3, 26}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpla6b7o385jo3o_p[] = {{gm_sq8839lqmgrd7, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpla8ot4g3krbve_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sjcm18p35o9rq, 3}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplacjkb64s2e83_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_srd2ukct5o1qh, 5}, {gm_s8p032eorpf80, 2}};
const gm_tmpl_piece gm_tplai4t67ppan77_p[] = {{gm_stvspp709ordv, 2}, {gm_sie82oc0ua5dm, 2}};
const gm_tmpl_piece gm_tplaos6tmpdtrie_p[] = {{gm_s0uf57646drba, 13}, {gm_ss77f3h3rt6l8, 29}, {gm_sb02cov56i977, 7}};
const gm_tmpl_piece gm_tplbndaeg2jut2s_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_si4l87dl4tpkq, 7}, {gm_ssk4a01soguqj, 6}, {gm_sg5gdnrith2i6, 2}};
const gm_tmpl_piece gm_tplbnm8984s77af_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s2aj4fqmgmn1n, 66}};
const gm_tmpl_piece gm_tplbtbg1u9fmcqq_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s65abge0a786m, 9}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplbvvstq0buplr_p[] = {{gm_slh6d6uosdbkg, 34}, {gm_snq7nu9102jlh, 79}};
const gm_tmpl_piece gm_tplc9e3pb6cfpe5_p[] = {{gm_srjcgu24i74p9, 47}, {gm_sfm9elkq6bn2e, 1}, {gm_so52kt3fm9a5k, 186}};
const gm_tmpl_piece gm_tplc9tp23qd34hn_p[] = {{gm_sgqiqbh7crlc5, 29}, {gm_se62a9dc1ni8g, 15}};
const gm_tmpl_piece gm_tplcb5rgmp3lpr2_p[] = {{gm_s5kvaetfehsvi, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcds5gqa95rss_p[] = {{gm_s0fim1krogkdi, 17}, {gm_svgje5djlutuu, 24}, {gm_so7oqi7vob9ku, 16}};
const gm_tmpl_piece gm_tplcic56vj3l629_p[] = {{gm_s6i2cgc2057sp, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcnvlhj00qs0h_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sbgdbpkf33nsc, 29}};
const gm_tmpl_piece gm_tplcpa735d0vjnu_p[] = {{gm_s6b2qpq3tgsj8, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpld47p9te8ar36_p[] = {{gm_s6s96daqmhcs9, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldsg332pn89g6_p[] = {{gm_snrndjerbtt58, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple377dkn6pj7u_p[] = {{gm_spljblud8deko, 65}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tple6e96jcr39fk_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sa7fm83sqt8aa, 15}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpleiompgmn2730_p[] = {{gm_svpi81lkmjsgl, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplejlojqust5va_p[] = {{gm_s416f45d95c6h, 13}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplengfdkso35ua_p[] = {{gm_sf6ug774thos9, 14}, {gm_sb77prkml0t3e, 14}, {gm_sg027ftm3ja87, 32}};
const gm_tmpl_piece gm_tpleugrd3m4ci89_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sc6celu0e642t, 5}};
const gm_tmpl_piece gm_tplf11rsbkg9afs_p[] = {{gm_siamquc19uikr, 1}, {gm_sao4mumvadoct, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfc5euhhi8t98_p[] = {{gm_sp5b2hbslij9l, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfnm34ailh6k9_p[] = {{gm_sj6ih18t5qqaf, 35}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplfuemip10iqt4_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sk2jetusccfle, 13}, {gm_svnpflkpvd513, 4}, {gm_s089if5c0b668, 5}};
const gm_tmpl_piece gm_tplfuin6hfnfo1c_p[] = {{gm_somhu4vltiil1, 3}, {gm_s3ks2qlmjeh74, 10}};
const gm_tmpl_piece gm_tplgm3gpate6ntg_p[] = {{gm_siamquc19uikr, 1}, {gm_sitmblfjqgruh, 8}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplgm9vv1vtdqi9_p[] = {{gm_sijc9cvc14bto, 8}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplgmvsoof1iasa_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s5canj68rh06r, 17}, {gm_soe2dc3g7da4r, 13}};
const gm_tmpl_piece gm_tplgnbsn2vgdohk_p[] = {{gm_s5aibq2lvbrkq, 4}, {gm_semf7otcecc6i, 4}};
const gm_tmpl_piece gm_tplgursfbit7uc3_p[] = {{gm_s894fmp947sfb, 21}, {gm_sfurr787jvkcg, 5}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplh089prn6i5b5_p[] = {{gm_ssks316g4asgj, 10}, {gm_sao4mumvadoct, 3}, {gm_s8f79vro3364s, 14}, {gm_sao4mumvadoct, 3}, {gm_ssj9ulrs1osk7, 8}, {gm_ssernqr4cfhok, 31}, {gm_sct8p36kk9r5q, 4}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplhc78l95r8lfq_p[] = {{gm_s3c7ikv4cpqg1, 12}, {gm_s805anh9k3rr5, 6}, {gm_sn4gb2qts08ck, 13}, {gm_s5m9qimbv7e8k, 2}};
const gm_tmpl_piece gm_tplhen8m8tu01kk_p[] = {{gm_ss9d6rvgfqq53, 12}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhhuh415jqli4_p[] = {{gm_sviu2hfr78esg, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhlt4sff0mrem_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_subcm6amchfvv, 4}};
const gm_tmpl_piece gm_tplhsmbcv8t80v3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s39mljh669qgl, 1}, {gm_sl4p6vo2bm2sl, 14}, {gm_sjg14535b6ovp, 40}};
const gm_tmpl_piece gm_tpli2qk88n6tll4_p[] = {{gm_st0jtdoe1b7a6, 14}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpli7f4oqov8ksb_p[] = {{gm_s2rbapbbig1pe, 18}, {gm_sdb0r861se9vc, 5}, {gm_sr26j6lp0gfqo, 10}, {gm_snvn3bog96650, 21}, {gm_scar79rh7pbib, 4}, {gm_sjdmecn43mg7g, 4}, {gm_smkjt85hud8qu, 29}, {gm_sdb0r861se9vc, 5}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpli8aunvo88ks7_p[] = {{gm_ssdi9g220if8h, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpliq0iop4ulk1g_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_soqhrfmr1feii, 6}, {gm_s3d91jdjen8gc, 7}};
const gm_tmpl_piece gm_tplj2nt5hsf4u73_p[] = {{gm_s78lhtg84qh95, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplj6m5ttjte39q_p[] = {{gm_suitv8mjj9ki7, 2}, {gm_sajv8cd7k86pe, 2}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tplj7a4hf9tva3v_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sgpp0p44ddknc, 75}};
const gm_tmpl_piece gm_tpljcso3h5g4o29_p[] = {{gm_spaflckd9bou5, 28}, {gm_sdnc8nilmmql1, 22}};
const gm_tmpl_piece gm_tpljtaapes6rh2u_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_skolmnfc0ccbd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplk7f3hoqrengc_p[] = {{gm_s8av0350tfnk3, 19}, {gm_s4aqikl44lhv8, 3}};
const gm_tmpl_piece gm_tplk9e7d0kkflr5_p[] = {{gm_som0q53jqvjh3, 4}, {gm_s67u0doc4hbec, 6}, {gm_sao4mumvadoct, 3}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplkucr7969socr_p[] = {{gm_sjaeqf6f3s51a, 44}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpll60ng9eo3ai8_p[] = {{gm_s23lfljk9icjn, 8}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpllfhth9mee4q8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpllmk6lj8ru3s2_p[] = {{gm_sppdecfevt4e8, 143}, {gm_s078u1763sqk3, 10}};
const gm_tmpl_piece gm_tpllni7ogbav7ln_p[] = {{gm_ssks316g4asgj, 10}, {gm_sao4mumvadoct, 3}, {gm_s8f79vro3364s, 14}, {gm_sao4mumvadoct, 3}, {gm_ssj9ulrs1osk7, 8}, {gm_ssernqr4cfhok, 31}, {gm_sct8p36kk9r5q, 4}, {gm_sr3kfc5vno0ft, 14}};
const gm_tmpl_piece gm_tplls606vhvqojp_p[] = {{gm_s579fb7l5l6df, 2}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplm8j5ofcfkkns_p[] = {{gm_sktovpoobab1h, 22}, {gm_sokol7c4qt12p, 5}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplmeuuf37dghpi_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smt0v9p72f507, 41}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmkgblgbo7imb_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sigac1ehmei1f, 68}};
const gm_tmpl_piece gm_tplmnlel5aohei6_p[] = {{gm_siabpto2siqmj, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpln1ol2o7bp7d9_p[] = {{gm_s50qkjucptpgl, 7}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpln1v8trj6qtuv_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpln3iqs8rl9pjm_p[] = {{gm_st9bd6l6qk9pk, 32}, {gm_s0m0qaokk51g0, 3}, {gm_stgdc102al061, 14}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplnb9cl2s2ukch_p[] = {{gm_s0oocf03eil44, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnbsaptme3355_p[] = {{gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplne0l0lciidvr_p[] = {{gm_se065qepctbj3, 11}, {gm_spp2t9pj35hcq, 6}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplnr9pmjldkl35_p[] = {{gm_sb36bkunl16pp, 21}, {gm_s42bvs5l5hcla, 3}, {gm_s9fseescjm8u4, 24}};
const gm_tmpl_piece gm_tplnv6l3ecgreid_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplo203818ggfa8_p[] = {{gm_san3q9ul7snd0, 21}, {gm_sjhhuab713r3m, 33}};
const gm_tmpl_piece gm_tplo867268s51oj_p[] = {{gm_s2vme195ddtm7, 24}, {gm_s80tqs0e3u7de, 10}};
const gm_tmpl_piece gm_tploblcdf1g38ca_p[] = {{gm_stb42390ups9k, 5}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tploergi022fu92_p[] = {{gm_secrjke11f3ph, 12}, {gm_s1i48s61oiget, 33}, {gm_sfpnp190uvmtl, 58}, {gm_spg721466o4nu, 107}, {gm_s7l5ja8irjnif, 52}, {gm_ssjbg3vbpsevf, 25}, {gm_s9c940lbo8hk3, 52}, {gm_s70j71mp70pdq, 13}, {gm_sc8obklajb0e7, 39}};
const gm_tmpl_piece gm_tploh8l9phm91d3_p[] = {{gm_suchjkpnapepi, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tploi209478dqb1_p[] = {{gm_s3p7j3gd0dpvd, 55}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tploj4uaptg6qnk_p[] = {{gm_sa70lf0p32gn5, 27}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplp7gdl2lerimh_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s08sdh8q6l3vj, 48}};
const gm_tmpl_piece gm_tplp93m8c6u3nrp_p[] = {{gm_sjviirpelj2et, 25}, {gm_sfir6p8a22i6s, 30}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpf3jtoa0oclt_p[] = {{gm_spffvcegd6os6, 5}, {gm_sl02tfafo85hr, 28}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplqhkq3ve0gjdj_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_somhu4vltiil1, 3}, {gm_spjtdqv5443th, 16}, {gm_sa5kad76tohle, 2}};
const gm_tmpl_piece gm_tplqj931pe0994k_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sao4mumvadoct, 3}, {gm_sa9sfrgc5vaao, 4}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplqrq50fficqgg_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s3r30is28j603, 28}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tplr5guiqmg1mn9_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s1crsce68cmnd, 19}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplr9ocl0upgsti_p[] = {{gm_secrjke11f3ph, 12}, {gm_sbgcf6rjaqh5h, 7}, {gm_s1gm43jp1jqr0, 88}, {gm_s38t0si42sbdd, 48}, {gm_si3r4kcu7q6os, 7}, {gm_st1c10ieohbb4, 33}};
const gm_tmpl_piece gm_tplrcqo0t095bsv_p[] = {{gm_sb33sthvnbnb9, 22}, {gm_sjj9tpks5ph4n, 8}, {gm_sg398rgmck67b, 3}};
const gm_tmpl_piece gm_tplrfd6gt4ivckl_p[] = {{gm_sbkvg92fcs669, 44}, {gm_sn5sdd3ulbsoo, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrk7ssmsj0nao_p[] = {{gm_sd9ri1vmgds82, 8}, {gm_svth7kg659g2i, 12}, {gm_sejhkdc432rod, 10}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplsj9mr6c7bq9f_p[] = {{gm_stmsadvf54k73, 2}, {gm_sa0v8gm4bta6i, 40}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplsr04d24s66dg_p[] = {{gm_sa5t0l8iu2ukd, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt71r3qrvms75_p[] = {{gm_schoa5c6an89v, 8}, {gm_s2ndavmvvcoki, 7}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tpltfirffnkp263_p[] = {{gm_s38cjdjl7n99k, 9}, {gm_sk754mj3p1el6, 1}, {gm_sfm8ps2e26dh1, 2}};
const gm_tmpl_piece gm_tpltl0rfkesf8ms_p[] = {{gm_sp8vnj37dd7ds, 6}, {gm_s2u5posfkbgnq, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplttoavo0o7ugf_p[] = {{gm_smooaouqmm8dj, 1}, {gm_srv4dcfccuset, 2}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplu03n8r1ga123_p[] = {{gm_s55r3h2o81vet, 39}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplu1eag3nb9r8a_p[] = {{gm_sltjg0sbhbo73, 12}, {gm_siutthg031g03, 62}};
const gm_tmpl_piece gm_tpluguraohl9kn4_p[] = {{gm_sigmhs8muccg1, 27}, {gm_s5ve9r6iab8ga, 25}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplui5jhtbi10vv_p[] = {{gm_sd00cc6js4td5, 6}, {gm_s8vc2vnteckpm, 20}, {gm_s0b795193rvs2, 6}, {gm_st5l3qgm06gag, 17}};
const gm_tmpl_piece gm_tpluldhqdblqoav_p[] = {{gm_sc4hsc9atc69r, 32}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplv05t19d54qoj_p[] = {{gm_sd00cc6js4td5, 6}, {gm_sslqgc2m7ch00, 26}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplv3jh8gpmh6o5_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_si8s9ids0otre, 43}};
const gm_tmpl_piece gm_tplv8tsq846c0lj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s1hud20mvj11b, 36}, {gm_sp3k6emq42nh4, 9}};
const gm_tmpl_piece gm_tplvi7pmohm1ihu_p[] = {{gm_s8uplmiglsqkm, 14}, {gm_s3mmpurhmitlr, 45}};
const gm_tmpl_piece gm_tplvle6f1rmlmjh_p[] = {{gm_s1f440st4mnkp, 1}, {gm_s2qk17n09116b, 13}};
const gm_type gm_tyskds3peaki = {.size = 1, .align = 1, .name = "Op", .kind = GM_K_UNION, .nvariants = 81, .variants = gm_tyskds3peaki_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tyskds3peaki;
const uint32_t gm_tpl00eps1l57c5a_i[] = {0u, 1u};
const uint32_t gm_tpl09i91qe7df8d_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl0cgce8migcnp_i[] = {0u};
const uint32_t gm_tpl0fpifsdum8e8_i[] = {0u, 1u};
const uint32_t gm_tpl0hnhi2vu03lm_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0jqr8rur2t1a_i[] = {0u};
const uint32_t gm_tpl0q3rsndpu857_i[] = {0u};
const uint32_t gm_tpl1bh0s5ll1m9j_i[] = {0u};
const uint32_t gm_tpl1in0d1s2ofai_i[] = {0u, 1u};
const uint32_t gm_tpl1okik3clcoee_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl20lquokhrvrc_i[] = {0u};
const uint32_t gm_tpl23tf2r4e24qa_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl25kthbf516e6_i[] = {0u, 1u};
const uint32_t gm_tpl265m7jpg5oed_i[] = {0u};
const uint32_t gm_tpl2dnrl9bvc2hf_i[] = {0u};
const uint32_t gm_tpl2n8jqp2rhn52_i[] = {0u, 1u};
const uint32_t gm_tpl37tn8qet01om_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl37uc86rluksa_i[] = {0u};
const uint32_t gm_tpl3gep2a57gf23_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl3kfnv3qa5itp_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpl3l3u367o9nte_i[] = {0u};
const uint32_t gm_tpl3v2bn2jpabsf_i[] = {0u};
const uint32_t gm_tpl48fg75b976dc_i[] = {0u};
const uint32_t gm_tpl4e4n6ul1t53g_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl4fm7lnhj31fn_i[] = {0u};
const uint32_t gm_tpl4g6bpqlb10dt_i[] = {0u};
const uint32_t gm_tpl4slc3so8u8pa_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5cbugllfe764_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5g8f9c4f30p4_i[] = {0u};
const uint32_t gm_tpl5gi69k0u6g2j_i[] = {0u, 1u};
const uint32_t gm_tpl5idbni8n88m7_i[] = {0u, 1u};
const uint32_t gm_tpl5ikuibflsuu2_i[] = {0u};
const uint32_t gm_tpl5jhqvjrqbu80_i[] = {0u, 1u};
const uint32_t gm_tpl5pglutm4vnbh_i[] = {0u};
const uint32_t gm_tpl5qgrl10qvakk_i[] = {0u};
const uint32_t gm_tpl60i3afd6fgrq_i[] = {0u};
const uint32_t gm_tpl679meuua0qeo_i[] = {0u};
const uint32_t gm_tpl6a59mrfvoo09_i[] = {0u};
const uint32_t gm_tpl6getk9kgh5bo_i[] = {0u, 1u};
const uint32_t gm_tpl6jvp14b95poe_i[] = {0u, 1u};
const uint32_t gm_tpl6puhq0j0f4ro_i[] = {0u};
const uint32_t gm_tpl7077ik6tacjs_i[] = {0u};
const uint32_t gm_tpl726l5jbs5bmh_i[] = {0u};
const uint32_t gm_tpl74mr52kbqst5_i[] = {0u};
const uint32_t gm_tpl7b4l0929mgk1_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl7jm92eald8b2_i[] = {0u, 1u};
const uint32_t gm_tpl7kgo5i3aumd2_i[] = {0u, 1u};
const uint32_t gm_tpl7kmb2inm0gau_i[] = {0u};
const uint32_t gm_tpl7vtkjsp2pa8b_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl80egqk8smgev_i[] = {0u};
const uint32_t gm_tpl8f6cfe0d46ku_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl8gtkip9ins8o_i[] = {0u};
const uint32_t gm_tpl8urde81v7030_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl9aq9a9o4f6b1_i[] = {0u};
const uint32_t gm_tpl9pelssvuodft_i[] = {0u};
const uint32_t gm_tpl9qc0voknsp7g_i[] = {0u};
const uint32_t gm_tplagt25ql42kpb_i[] = {0u, 1u};
const uint32_t gm_tplb65vbfi8ip90_i[] = {0u, 1u};
const uint32_t gm_tplb8kabsvo7ffq_i[] = {0u};
const uint32_t gm_tplbathm90qd36n_i[] = {0u, 1u};
const uint32_t gm_tplbbopfj3f21eb_i[] = {0u};
const uint32_t gm_tplbbsc15j8h2ga_i[] = {0u};
const uint32_t gm_tplbk0b4mqvvcga_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplblsk2k5t46dn_i[] = {0u};
const uint32_t gm_tplbpcqejou2sao_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbqqnfekph537_i[] = {0u, 1u};
const uint32_t gm_tplc1emmpcosf7b_i[] = {0u, 1u};
const uint32_t gm_tplc9nrcb798jhl_i[] = {0u, 1u, 2u};
const uint32_t gm_tplchsi5ghu9772_i[] = {0u, 1u};
const uint32_t gm_tplcu4ld9ff7fqv_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpld6a9rk5r1ghn_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tple0332mlih7si_i[] = {0u};
const uint32_t gm_tple59d4hgjgp3n_i[] = {0u, 1u};
const uint32_t gm_tple7ukme0qchh6_i[] = {0u};
const uint32_t gm_tpleb7ph7fjnlbm_i[] = {0u, 1u};
const uint32_t gm_tplejlojqust5va_i[] = {0u, 1u};
const uint32_t gm_tplend28usp6tsd_i[] = {0u};
const uint32_t gm_tplf6770ieb5fa8_i[] = {0u};
const uint32_t gm_tplfbtlvu2isf2h_i[] = {0u, 1u};
const uint32_t gm_tplfc7pk3lpk6ih_i[] = {0u, 1u};
const uint32_t gm_tplfo19v5itil8t_i[] = {0u, 1u};
const uint32_t gm_tplg24lfmv0pffq_i[] = {0u, 1u};
const uint32_t gm_tplgavllsav46n0_i[] = {0u};
const uint32_t gm_tplghi16hba81gr_i[] = {0u};
const uint32_t gm_tplgvqtt867s0f6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplh089prn6i5b5_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplhi0fd9nctd4b_i[] = {0u, 1u};
const uint32_t gm_tpli6589k90khul_i[] = {0u};
const uint32_t gm_tplibsdn3f4sfh0_i[] = {0u};
const uint32_t gm_tplidb7upjrao3q_i[] = {0u, 1u};
const uint32_t gm_tplj0vaqlfn7orc_i[] = {0u, 1u};
const uint32_t gm_tplj2qf541fmi6f_i[] = {0u};
const uint32_t gm_tplj6imuu9dopvn_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplj78420ela1cg_i[] = {0u};
const uint32_t gm_tpljbk2s8tv7r8m_i[] = {0u, 1u};
const uint32_t gm_tpljdnrgbsps94k_i[] = {0u, 1u};
const uint32_t gm_tpljveker806rc6_i[] = {0u, 1u};
const uint32_t gm_tplk9e7d0kkflr5_i[] = {0u, 1u, 2u};
const uint32_t gm_tplka0n288r3ccr_i[] = {0u};
const uint32_t gm_tplkh4k0ikfsmp6_i[] = {0u};
const uint32_t gm_tplkodpfg3ik1kh_i[] = {0u};
const uint32_t gm_tplksrq9kcn68vt_i[] = {0u};
const uint32_t gm_tpll3bcqsckmobi_i[] = {0u};
const uint32_t gm_tpll733hu18149l_i[] = {0u, 1u};
const uint32_t gm_tpllcjujjfoc50t_i[] = {0u};
const uint32_t gm_tpllcp48j1qim70_i[] = {0u};
const uint32_t gm_tpllgrg03l2v74l_i[] = {0u, 1u, 2u};
const uint32_t gm_tplli6rlvq5vnvb_i[] = {0u, 1u, 2u};
const uint32_t gm_tplm6eva47f6qld_i[] = {0u};
const uint32_t gm_tplm8s7gnb70j1j_i[] = {0u};
const uint32_t gm_tplmf8455dp92a3_i[] = {0u};
const uint32_t gm_tplmh3jfplam66u_i[] = {0u, 1u};
const uint32_t gm_tplncm14tpa4cdg_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnlqa25lecq48_i[] = {0u, 1u};
const uint32_t gm_tplodl7i2apj0bs_i[] = {0u};
const uint32_t gm_tplp0abp7005sqm_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplp5mnidu5m01d_i[] = {0u};
const uint32_t gm_tplpdnopu1p8235_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplpf7ckn15kjth_i[] = {0u};
const uint32_t gm_tplpkv0id9984vo_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplq7kai16vns6p_i[] = {0u, 1u, 2u};
const uint32_t gm_tplqde06emotdbi_i[] = {0u};
const uint32_t gm_tplqtueduh1r3n9_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplrgtnfea81qcj_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplrhbup8oj2moh_i[] = {0u};
const uint32_t gm_tplrmkc8hrdtbfh_i[] = {0u};
const uint32_t gm_tplrnntb2r7ns40_i[] = {0u};
const uint32_t gm_tplrpouqnnj8vo1_i[] = {0u};
const uint32_t gm_tpls7559askt562_i[] = {0u, 1u};
const uint32_t gm_tplsbqgr9k4itq0_i[] = {0u};
const uint32_t gm_tplsfkokuc5r1td_i[] = {0u};
const uint32_t gm_tplsgc0lnghs9b6_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplspitfnqc8il0_i[] = {0u};
const uint32_t gm_tplssaa10hmu9hg_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplt129oa9ve3j7_i[] = {0u};
const uint32_t gm_tplt1si3io9mdpe_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplt3d4sltsd44m_i[] = {0u, 1u};
const uint32_t gm_tpltlq1bga4cgul_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplts1d4nefj5gf_i[] = {0u, 1u};
const uint32_t gm_tplu2tisf3oaee8_i[] = {0u};
const uint32_t gm_tplu65cpe6nhlbb_i[] = {0u};
const uint32_t gm_tplue01enectvb0_i[] = {0u};
const uint32_t gm_tplurkkmrij8g4f_i[] = {0u, 1u};
const uint32_t gm_tplut5h6m1atjoq_i[] = {0u};
const uint32_t gm_tplutkid6t0497p_i[] = {0u};
const uint32_t gm_tplv8tsq846c0lj_i[] = {0u, 1u};
const uint32_t gm_tplvkpfj3qq0aig_i[] = {0u};
const uint32_t gm_tplvle6f1rmlmjh_i[] = {0u};
const uint32_t gm_tplvpjd91cp2l7g_i[] = {0u, 1u};
const uint32_t gm_tplvq03d5skib28_i[] = {0u};
const uint32_t gm_tplvr86go2496c7_i[] = {0u};
const uint8_t gm_c00a8blamb0[7] __attribute__((aligned(1))) = {103,109,95,115,101,103,118};
const uint8_t gm_c02l533ecga[14] __attribute__((aligned(1))) = {114,117,110,32,116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_c0jop802ohc[344] __attribute__((aligned(8))) = {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0,12,0,0,0,0,0,0,0,13,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0,12,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,20,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0,28,0,0,0,0,0,0,0,32,0,0,0,0,0,0,0,36,0,0,0,0,0,0,0,40,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0,12,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,20,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,20,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0,28,0,0,0,0,0,0,0,32,0,0,0,0,0,0,0,60,0,0,0,0,0,0,0,64,0,0,0,0,0,0,0,68,0,0,0,0,0,0,0,72,0,0,0,0,0,0,0,76,0,0,0,0,0,0,0,80,0,0,0,0,0,0,0,48,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,20,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0,32,0,0,0,0,0,0,0,48,1,0,0,0,0,0,0};
const uint8_t gm_c0lqc5l8usq[6] __attribute__((aligned(1))) = {114,101,115,117,109,101};
const uint8_t gm_c0ts7tflhuk[6] __attribute__((aligned(1))) = {103,109,95,105,98,112};
const uint8_t gm_c11rbgf33oe[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116};
const uint8_t gm_c15htbe5al4[7] __attribute__((aligned(1))) = {116,101,115,116,95,102,115};
const uint8_t gm_c23ubrpmonq[5] __attribute__((aligned(1))) = {102,108,111,111,114};
const uint8_t gm_c247cv1ndv3[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,98,121,116,101,115};
const uint8_t gm_c2egljd9dm3[13] __attribute__((aligned(1))) = {103,109,95,99,114,99,51,50,95,102,111,108,100};
const uint8_t gm_c2f51t02o8r[7] __attribute__((aligned(1))) = {95,95,99,111,110,115,116};
const uint8_t gm_c2gnvqjl56t[4] __attribute__((aligned(1))) = {108,97,115,116};
const uint8_t gm_c2m8q0r7mt4[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,112,116,114,95,116,97,103};
const uint8_t gm_c2q42k8cm58[10] __attribute__((aligned(1))) = {103,109,95,99,104,95,102,105,110,100};
const uint8_t gm_c308fdblksr[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c30vu5r76dh[18] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,109,105,115,97,108,105,103,110,101,100};
const uint8_t gm_c3t9j4os74u[13] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,101,120,112,111,114,116};
const uint8_t gm_c52r1if5c0d[9] __attribute__((aligned(1))) = {112,97,114,116,105,116,105,111,110};
const uint8_t gm_c5666olbhu1[10] __attribute__((aligned(1))) = {103,109,95,117,54,52,95,100,101,99};
const uint8_t gm_c5c4j291k0n[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c5meimlb088[15] __attribute__((aligned(1))) = {32,33,34,35,36,38,39,40,41,42,43,44,45,46,47};
const uint8_t gm_c5uc9q8kcdk[12] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,107,101,121};
const uint8_t gm_c6ej7jdmrtl[6] __attribute__((aligned(1))) = {95,95,68,65,84,65};
const uint8_t gm_c6n61r2qptc[14] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,118,97,108,108,111,99};
const uint8_t gm_c78tgi0epnk[2] __attribute__((aligned(1))) = {105,56};
const uint8_t gm_c7gbd176fal[14] __attribute__((aligned(1))) = {103,109,95,114,116,95,97,114,103,115,95,99,97,112};
const uint8_t gm_c80ssr16s6a[10] __attribute__((aligned(1))) = {117,116,102,56,95,118,97,108,105,100};
const uint8_t gm_c8nfq84m99e[8] __attribute__((aligned(1))) = {110,111,114,101,116,117,114,110};
const uint8_t gm_c8oatsru1jm[2] __attribute__((aligned(1))) = {105,58};
const uint8_t gm_c8src9a6h03[15] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,100,101,102,97,117,108,116};
const uint8_t gm_c8umbcba0h7[5] __attribute__((aligned(1))) = {117,115,105,110,103};
const uint8_t gm_c9dl546kbus[29] __attribute__((aligned(1))) = {103,101,110,101,114,105,99,32,116,101,109,112,108,97,116,101,32,112,111,108,121,109,111,114,112,104,105,115,109};
const uint8_t gm_c9k7pdapm45[18] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,108,105,103,104,116,95,99,108,101,97,114};
const uint8_t gm_c9roadi5s37[18] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,105,110,116,114,111,115,112,101,99,116};
const uint8_t gm_ca1i0k08hoj[9] __attribute__((aligned(1))) = {108,101,120,32,112,97,114,115,101};
const uint8_t gm_ca9vfdvfijq[6] __attribute__((aligned(1))) = {85,110,105,111,110,115};
const uint8_t gm_cbd29a4ru9k[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,98,115,119,97,112};
const uint8_t gm_cbg49j387l1[6] __attribute__((aligned(1))) = {114,101,116,117,114,110};
const uint8_t gm_cbhpedmuvm2[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,105,110,105,115,104};
const uint8_t gm_ccceq61ke3a[3] __attribute__((aligned(1))) = {105,58,105};
const uint8_t gm_ccea1cu3evr[8] __attribute__((aligned(1))) = {103,109,95,100,101,98,117,103};
const uint8_t gm_ccg980jkcrh[1307] __attribute__((aligned(1))) = {58,114,111,111,116,32,123,32,99,111,108,111,114,45,115,99,104,101,109,101,58,32,108,105,103,104,116,32,100,97,114,107,59,32,45,45,102,103,58,32,35,49,102,50,51,50,56,59,32,45,45,98,103,58,32,35,102,102,102,102,102,102,59,32,45,45,109,117,116,101,100,58,32,35,53,57,54,51,54,101,59,32,45,45,99,111,100,101,45,98,103,58,32,35,102,51,102,52,102,54,59,32,45,45,114,117,108,101,58,32,35,100,49,100,57,101,48,59,32,45,45,108,105,110,107,58,32,35,48,53,53,48,97,101,59,32,125,10,64,109,101,100,105,97,32,40,112,114,101,102,101,114,115,45,99,111,108,111,114,45,115,99,104,101,109,101,58,32,100,97,114,107,41,32,123,32,58,114,111,111,116,32,123,32,45,45,102,103,58,32,35,101,54,101,100,102,51,59,32,45,45,98,103,58,32,35,48,100,49,49,49,55,59,32,45,45,109,117,116,101,100,58,32,35,57,49,57,56,97,49,59,32,45,45,99,111,100,101,45,98,103,58,32,35,49,54,49,98,50,50,59,32,45,45,114,117,108,101,58,32,35,51,48,51,54,51,100,59,32,45,45,108,105,110,107,58,32,35,53,56,97,54,102,102,59,32,125,32,125,10,98,111,100,121,32,123,32,109,97,114,103,105,110,58,32,48,32,97,117,116,111,59,32,109,97,120,45,119,105,100,116,104,58,32,53,50,114,101,109,59,32,112,97,100,100,105,110,103,58,32,49,46,53,114,101,109,32,49,114,101,109,32,52,114,101,109,59,32,98,97,99,107,103,114,111,117,110,100,58,32,118,97,114,40,45,45,98,103,41,59,32,99,111,108,111,114,58,32,118,97,114,40,45,45,102,103,41,59,32,102,111,110,116,58,32,49,54,112,120,47,49,46,53,53,32,115,121,115,116,101,109,45,117,105,44,32,115,97,110,115,45,115,101,114,105,102,59,32,125,10,97,32,123,32,99,111,108,111,114,58,32,118,97,114,40,45,45,108,105,110,107,41,59,32,125,10,104,49,44,32,104,50,44,32,104,51,32,123,32,108,105,110,101,45,104,101,105,103,104,116,58,32,49,46,50,53,59,32,125,10,104,50,32,123,32,109,97,114,103,105,110,45,116,111,112,58,32,50,46,53,114,101,109,59,32,112,97,100,100,105,110,103,45,98,111,116,116,111,109,58,32,46,51,114,101,109,59,32,98,111,114,100,101,114,45,98,111,116,116,111,109,58,32,49,112,120,32,115,111,108,105,100,32,118,97,114,40,45,45,114,117,108,101,41,59,32,125,10,104,51,32,123,32,109,97,114,103,105,110,45,116,111,112,58,32,50,114,101,109,59,32,125,10,99,111,100,101,44,32,112,114,101,32,123,32,102,111,110,116,58,32,49,52,112,120,47,49,46,52,53,32,117,105,45,109,111,110,111,115,112,97,99,101,44,32,83,70,77,111,110,111,45,82,101,103,117,108,97,114,44,32,77,101,110,108,111,44,32,67,111,110,115,111,108,97,115,44,32,109,111,110,111,115,112,97,99,101,59,32,125,10,99,111,100,101,32,123,32,98,97,99,107,103,114,111,117,110,100,58,32,118,97,114,40,45,45,99,111,100,101,45,98,103,41,59,32,112,97,100,100,105,110,103,58,32,46,49,101,109,32,46,51,101,109,59,32,98,111,114,100,101,114,45,114,97,100,105,117,115,58,32,52,112,120,59,32,125,10,112,114,101,32,123,32,98,97,99,107,103,114,111,117,110,100,58,32,118,97,114,40,45,45,99,111,100,101,45,98,103,41,59,32,112,97,100,100,105,110,103,58,32,46,55,53,114,101,109,32,49,114,101,109,59,32,98,111,114,100,101,114,45,114,97,100,105,117,115,58,32,54,112,120,59,32,111,118,101,114,102,108,111,119,45,120,58,32,97,117,116,111,59,32,125,10,112,114,101,32,99,111,100,101,32,123,32,98,97,99,107,103,114,111,117,110,100,58,32,110,111,110,101,59,32,112,97,100,100,105,110,103,58,32,48,59,32,125,10,116,97,98,108,101,32,123,32,98,111,114,100,101,114,45,99,111,108,108,97,112,115,101,58,32,99,111,108,108,97,112,115,101,59,32,125,10,116,104,44,32,116,100,32,123,32,98,111,114,100,101,114,58,32,49,112,120,32,115,111,108,105,100,32,118,97,114,40,45,45,114,117,108,101,41,59,32,112,97,100,100,105,110,103,58,32,46,51,114,101,109,32,46,54,114,101,109,59,32,116,101,120,116,45,97,108,105,103,110,58,32,108,101,102,116,59,32,118,101,114,116,105,99,97,108,45,97,108,105,103,110,58,32,116,111,112,59,32,125,10,98,108,111,99,107,113,117,111,116,101,32,123,32,109,97,114,103,105,110,45,108,101,102,116,58,32,48,59,32,112,97,100,100,105,110,103,45,108,101,102,116,58,32,49,114,101,109,59,32,98,111,114,100,101,114,45,108,101,102,116,58,32,51,112,120,32,115,111,108,105,100,32,118,97,114,40,45,45,114,117,108,101,41,59,32,99,111,108,111,114,58,32,118,97,114,40,45,45,109,117,116,101,100,41,59,32,125,10,46,99,111,110,116,101,110,116,115,32,123,32,99,111,108,117,109,110,115,58,32,49,52,114,101,109,59,32,99,111,108,117,109,110,45,103,97,112,58,32,50,114,101,109,59,32,112,97,100,100,105,110,103,45,108,101,102,116,58,32,49,46,50,114,101,109,59,32,125,10,46,109,101,109,98,101,114,115,32,100,116,32,123,32,109,97,114,103,105,110,45,116,111,112,58,32,46,53,114,101,109,59,32,125,10,46,109,101,109,98,101,114,115,32,100,100,32,123,32,109,97,114,103,105,110,45,108,101,102,116,58,32,49,46,53,114,101,109,59,32,125,10};
const uint8_t gm_ccgku84rt4a[6] __attribute__((aligned(1))) = {103,109,95,99,108,95};
const uint8_t gm_ccifdahc2t8[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,97,115,115,101,114,116};
const uint8_t gm_cd08h1gi9e5[7] __attribute__((aligned(1))) = {97,108,105,103,110,97,115};
const uint8_t gm_cd6tl8qscvm[3] __attribute__((aligned(1))) = {102,51,50};
const uint8_t gm_cdsa8aag77r[112] __attribute__((aligned(8))) = {1,0,0,0,0,0,0,0,6,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,3,4,0,0,0,0,0,0,8,0,0,0,0,0,0,0,3,4,0,0,0,0,0,0};
const uint8_t gm_cdverrur9p8[13] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,99,104,101,99,107};
const uint8_t gm_cdvttr1pvnr[15] __attribute__((aligned(1))) = {103,109,95,99,114,99,51,50,95,98,108,111,99,107,115};
const uint8_t gm_ce15qpuur9d[36] __attribute__((aligned(1))) = {48,49,50,51,52,53,54,55,56,57,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122};
const uint8_t gm_ce6gqj54cdh[5] __attribute__((aligned(1))) = {95,95,98,115,115};
const uint8_t gm_ce8j7k5qeii[15] __attribute__((aligned(1))) = {103,109,95,97,108,116,115,116,97,99,107,95,107,101,121};
const uint8_t gm_cf6f75ea3k4[11] __attribute__((aligned(1))) = {103,109,95,102,115,95,119,114,105,116,101};
const uint8_t gm_cf8rlg1sffj[14] __attribute__((aligned(1))) = {103,109,95,99,97,110,99,101,108,95,99,111,110,116};
const uint8_t gm_cfa76gofdfm[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,108,111,99,107,115};
const uint8_t gm_cgitgsnqrjd[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,121,115,95,98,101,103,105,110};
const uint8_t gm_cgjpn6e7l3d[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,101,120,112,111,115,101};
const uint8_t gm_cgr575a6n02[12] __attribute__((aligned(1))) = {103,109,95,115,112,97,110,95,108,105,110,107};
const uint8_t gm_cgrsc4flhc5[14] __attribute__((aligned(1))) = {97,32,112,114,111,102,105,108,101,32,110,97,109,101};
const uint8_t gm_ch57q7ijotu[9] __attribute__((aligned(1))) = {115,121,115,116,101,109,95,105,111};
const uint8_t gm_chaen6eif0o[15] __attribute__((aligned(1))) = {117,110,117,115,101,100,45,118,97,114,105,97,98,108,101};
const uint8_t gm_chdh1lijjjk[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,99,97,112,115};
const uint8_t gm_chervktld22[8] __attribute__((aligned(1))) = {105,105,105,105,105,105,105,58};
const uint8_t gm_chvcqtskbjs[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,105,110,95,118,105,101,119};
const uint8_t gm_ci0uc4kk6nj[5] __attribute__((aligned(1))) = {67,104,117,110,107};
const uint8_t gm_ci7l5qvf9jm[9] __attribute__((aligned(1))) = {103,109,95,99,104,95,101,110,100};
const uint8_t gm_cib7tkhkuf6[3] __attribute__((aligned(1))) = {117,51,50};
const uint8_t gm_cift5pqfpf8[5] __attribute__((aligned(1))) = {48,46,56,46,48};
const uint8_t gm_cjafjj2b83a[2] __attribute__((aligned(1))) = {45,87};
const uint8_t gm_cjcccc291m9[11] __attribute__((aligned(1))) = {103,109,95,115,104,111,114,116,101,115,116};
const uint8_t gm_cjrit27tvl5[10] __attribute__((aligned(1))) = {116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_ck5m2h3unvq[6] __attribute__((aligned(1))) = {115,116,97,116,105,99};
const uint8_t gm_ck7v81j6tat[15] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,114,101,102,105,108,108};
const uint8_t gm_cli8of4ncm6[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,104,114,101,97,100,95,98,101,103,105,110};
const uint8_t gm_cljf4bljp9i[7] __attribute__((aligned(1))) = {115,111,114,116,95,98,121};
const uint8_t gm_cmtmlt088hg[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,115,116,114,95,108,101,110};
const uint8_t gm_cn23st18ple[6] __attribute__((aligned(1))) = {115,116,114,117,99,116};
const uint8_t gm_cn39aftubvb[14] __attribute__((aligned(1))) = {103,109,95,97,116,111,109,105,99,95,108,111,99,107};
const uint8_t gm_cnukgoieaaa[7] __attribute__((aligned(1))) = {114,101,118,101,114,115,101};
const uint8_t gm_cnupg9tkv4t[4] __attribute__((aligned(1))) = {114,117,110,101};
const uint8_t gm_cnv5thfiqas[49] __attribute__((aligned(1))) = {97,32,99,97,114,114,105,97,103,101,32,114,101,116,117,114,110,32,109,117,115,116,32,98,101,32,102,111,108,108,111,119,101,100,32,98,121,32,97,32,108,105,110,101,32,102,101,101,100};
const uint8_t gm_co01orc0te1[8] __attribute__((aligned(1))) = {105,108,108,108,105,105,58,108};
const uint8_t gm_co5512dcj7i[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,112,111,119};
const uint8_t gm_co97t3bmqf8[6] __attribute__((aligned(1))) = {95,95,116,101,120,116};
const uint8_t gm_cokaqjqq180[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,105,110,116,95,102,51,50};
const uint8_t gm_conehssetjv[6] __attribute__((aligned(1))) = {95,95,68,65,84,65};
const uint8_t gm_cp8396oggrg[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,114,111,111,109};
const uint8_t gm_cqbek55cllf[10] __attribute__((aligned(1))) = {103,109,95,105,110,116,95,100,101,99};
const uint8_t gm_cqprlc7933k[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,108,105,118,101};
const uint8_t gm_cqqk9kt7ok7[11] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,109,97,105,110};
const uint8_t gm_cr3n78hm3bn[50] __attribute__((aligned(1))) = {97,32,112,97,114,97,109,101,116,101,114,32,111,102,32,97,32,102,117,110,99,116,105,111,110,32,116,104,97,116,32,105,116,115,32,98,111,100,121,32,110,101,118,101,114,32,117,115,101,115};
const uint8_t gm_crmhomsqkn5[5] __attribute__((aligned(1))) = {65,108,108,111,99};
const uint8_t gm_cs3r3u3eelc[6] __attribute__((aligned(1))) = {100,111,117,98,108,101};
const uint8_t gm_cs6s7v639a0[14] __attribute__((aligned(1))) = {103,109,95,99,108,111,99,107,95,115,108,101,101,112};
const uint8_t gm_csu0hul0e35[1] __attribute__((aligned(1))) = {7};
const uint8_t gm_ct2qpf08s2e[7] __attribute__((aligned(1))) = {103,109,95,104,118,97,108};
const uint8_t gm_ctl5roav6p4[8] __attribute__((aligned(1))) = {45,45,116,97,114,103,101,116};
const uint8_t gm_ctmi68o75hk[26] __attribute__((aligned(1))) = {64,64,103,97,109,109,97,45,114,101,112,108,45,114,101,112,108,97,121,45,100,111,110,101,64,64};
const uint8_t gm_ctrudjfeksb[6] __attribute__((aligned(1))) = {115,105,122,101,111,102};
const uint8_t gm_cubag6f94i3[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,115,95,99,97,112};
const uint8_t gm_cuni1h6ldi5[12] __attribute__((aligned(1))) = {103,109,95,112,97,116,104,95,99,97,108,108};
const uint8_t gm_cusus037nj0[13] __attribute__((aligned(1))) = {103,109,95,102,114,101,101,95,99,115,116,114,115};
const uint8_t gm_cvaongd3r16[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,100,111,112,116,95,111,114,112,104,97,110,115};
const uint8_t gm_cvo7eq5o8ji[13] __attribute__((aligned(1))) = {117,110,117,115,101,100,45,105,109,112,111,114,116};
const uint8_t gm_cvq850514fh[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,115,119,97,112,95,112,116,114};
const uint8_t gm_kgpjjm31s7h[20] __attribute__((aligned(4))) = {255,255,255,255,255,255,255,255,255,255,255,255,1,0,0,0,255,255,255,255};
const uint8_t gm_s01tfkbjoijgc[23] = "(void *req, gm_cont k)";
const uint8_t gm_s08olofbep0dd[14] = "pat-fields : ";
const uint8_t gm_s09fhtm8l4rep[4] = " */";
const uint8_t gm_s09kb7r6d0v39[103] = "static inline gm_sptr gm_ga{}(void) {{ return (gm_sptr){{(uintptr_t)&errno, GM_SAFE_FOREIGN_CAP}}; }}\012";
const uint8_t gm_s0c4i5le3mc2l[23] = "</tr></thead>\012<tbody>\012";
const uint8_t gm_s0fdurfqutrtc[28] = "an enclosing `with` handles";
const uint8_t gm_s0ghv8aql4j5t[19] = "two handlers for `";
const uint8_t gm_s0h2dl2t3n8dh[25] = "recursion limit exceeded";
const uint8_t gm_s0kc1hjsjf2hu[11] = " = false; ";
const uint8_t gm_s0ku6rqnajsui[24] = "({})gm_rotl({}, {}, {})";
const uint8_t gm_s0m7e0jf69c0n[30] = "missing Content-Length header";
const uint8_t gm_s0o7vd7c4v5il[11] = "sizeof({})";
const uint8_t gm_s0of2eragnise[6] = ":type";
const uint8_t gm_s0pi0emdqd3vb[2] = "\000";
const uint8_t gm_s0sgp82v8se7l[11] = "gm_fiber *";
const uint8_t gm_s0tnnm2dhgmh2[25] = "+refs/tags/*:refs/tags/*";
const uint8_t gm_s10c6kdop6107[76] = "` is declared by `std/collections/hash_map`: import it and write `hash_map.";
const uint8_t gm_s10l07v2dk5hf[33] = "expected a digit in the exponent";
const uint8_t gm_s11aakm4d1c2s[19] = " cannot be ordered";
const uint8_t gm_s11b339fv56g1[13] = "when-members";
const uint8_t gm_s13hosdv3k3g6[21] = "assertion failed: {}";
const uint8_t gm_s18773ijuej6p[26] = "a store outside an object";
const uint8_t gm_s197lbpp098pv[9] = "align_of";
const uint8_t gm_s19b1clm86vfo[100] = "an anonymous struct cannot be generic; bind it to a name: `S :: struct(T: type) { \342\200\246 }` (\302\2475.10.1)";
const uint8_t gm_s19jg4ct3aq11[6] = "gamma";
const uint8_t gm_s1ao1bhvv2j2o[12] = ".payload@{}";
const uint8_t gm_s1dbalh500fhn[7] = "Spread";
const uint8_t gm_s1faagcukkgns[10] = "((double)";
const uint8_t gm_s1i48s61oiget[34] = " {\012    gm_node *pn = gm_find(cx, ";
const uint8_t gm_s1ifsll95v5t9[6] = ".text";
const uint8_t gm_s1jim1okq5o2b[192] = "this program switches fibers, which on WASI needs Binaryen's `wasm-opt` (https://github.com/WebAssembly/binaryen), but `{}` cannot be run: {}; install Binaryen or set WASM_OPT to its wasm-opt";
const uint8_t gm_s1k6hjlk39gcr[77] = "to give the value only when the condition holds, write `if c => x else null`";
const uint8_t gm_s1karb2397v3p[20] = "` that applies to `";
const uint8_t gm_s1lvtjpshteb3[11] = "gm_with_go";
const uint8_t gm_s1ovafc1al0fu[58] = "`@variant_name` takes a value of an enum type, not `{}`{}";
const uint8_t gm_s1p9digtc20ub[7] = ") | ((";
const uint8_t gm_s1q9ms0kviddj[4] = "Fma";
const uint8_t gm_s1qa92o15tnkc[61] = "((void (*)({}))gm_safe_check_fn(code, {}ULL, NULL, 0, 0))(a)";
const uint8_t gm_s1tdsk62jj75n[8] = "int{}_t";
const uint8_t gm_s22g482qk7a40[3] = "\\t";
const uint8_t gm_s22tv9c5r20tl[4] = " - ";
const uint8_t gm_s23ifilt9knnp[18] = "{}.{} :: {}({}){}";
const uint8_t gm_s2431f6f423u2[21] = "textDocument/didOpen";
const uint8_t gm_s24qpbg6rctcd[17] = "=http,https,file";
const uint8_t gm_s26219ruuua5s[19] = "__FLT16_MANT_DIG__";
const uint8_t gm_s2737i1iq57nf[5] = "type";
const uint8_t gm_s288c9ppq3g1d[8] = "__DWARF";
const uint8_t gm_s28fmt6o4roj7[10] = "character";
const uint8_t gm_s297r0ooe1bmq[29] = "match any payload with `(_)`";
const uint8_t gm_s2b7lcpvalpdu[14] = "     Locking ";
const uint8_t gm_s2e8f3kbqd64n[34] = " = gm_env_var((const uint8_t *)np";
const uint8_t gm_s2jg45h85jjgj[37] = "and an operation kind after the name";
const uint8_t gm_s2jvv6mjt9vs3[13] = "fs_read_link";
const uint8_t gm_s2k1ajrnodb02[23] = "->kind == GM_NATIVE) {";
const uint8_t gm_s2ke5iso9cho7[18] = "duplicate field `";
const uint8_t gm_s2keeidsqic9l[41] = "unexpected end of input while parsing {}";
const uint8_t gm_s2kieedtscsk1[12] = " >> (int)((";
const uint8_t gm_s2lhokjucfplm[10] = "` (\302\2474.5)";
const uint8_t gm_s2mvbldeg43ph[9] = "archive ";
const uint8_t gm_s2n2ugogq2cq2[24] = "compiler/repl/report.gm";
const uint8_t gm_s2s2hv5oav6fb[29] = "(uint8_t)__builtin_isfinite(";
const uint8_t gm_s2t6ld4n1pdgu[5] = "http";
const uint8_t gm_s2upl3ge3hsl1[141] = "an optional is not an enum: match absence with `null` and the present value with a plain pattern, as in `null => \342\200\246` and `v => \342\200\246` (\302\2479.3)";
const uint8_t gm_s2v5amvfkfoll[3] = "\\0";
const uint8_t gm_s32l7kj5l0sls[7] = "//! {}";
const uint8_t gm_s32vm0u5vgiu5[18] = "it is a surrogate";
const uint8_t gm_s338jbcmhh92n[20] = ")__builtin_nan(\"\"))";
const uint8_t gm_s33esn1pg9lma[12] = "this `else`";
const uint8_t gm_s34hhp1ucrags[12] = "*(volatile ";
const uint8_t gm_s37otbiaffdaa[25] = "{} \077 {} : ({} \077 {} : {})";
const uint8_t gm_s38n4b5q0dbil[45] = "` does not apply to a local binding (\302\24720.2)";
const uint8_t gm_s3a91i4ku76eo[81] = "invalid memory access: {} byte(s) at address {:#x} are not inside any allocation";
const uint8_t gm_s3bfo4sq48nsb[5] = "pub ";
const uint8_t gm_s3bgi1rlb5ne1[8] = "name = ";
const uint8_t gm_s3cub60pav1m9[9] = "NeverErr";
const uint8_t gm_s3h0nu57fkvj0[83] = "if (!gm_unw.kind) gm_trap(\"internal error: a `ctl` clause finished normally\", {});";
const uint8_t gm_s3h586tvdle6o[31] = "    // private fields omitted\012";
const uint8_t gm_s3ia9jm7npe6t[10] = "inclusive";
const uint8_t gm_s3iij9a939gcv[15] = " *r = (struct ";
const uint8_t gm_s3kl1k5emjcbr[11] = " { \342\200\246 })`";
const uint8_t gm_s3nauht3nggr8[13] = "this pointer";
const uint8_t gm_s3p4vlg0qjpu0[46] = "internal error: a function value without code";
const uint8_t gm_s3p65h6c1goi8[8] = " label ";
const uint8_t gm_s3pmm119d0kjq[16] = "\012end_of_record\012";
const uint8_t gm_s3r30is28j603[29] = "` is declared `#invalidates(";
const uint8_t gm_s3sfk8t93kgsv[13] = "{} warning{}";
const uint8_t gm_s3tpa8q2q7llg[17] = "an argument name";
const uint8_t gm_s3ukoldgd7ran[24] = "compiler/parse/items.gm";
const uint8_t gm_s41hgnc3bjqnb[10] = "extern {}";
const uint8_t gm_s42pvrkgmckub[58] = "a declaration in the namespace of a type is a function: `";
const uint8_t gm_s43j3q24pq7de[26] = "`{}` takes {} argument(s)";
const uint8_t gm_s472t5rs14ilt[6] = "{}={}";
const uint8_t gm_s476hgsnn8633[47] = "attributes cannot be applied to a `when` block";
const uint8_t gm_s4a1r52bl6d5j[87] = "gamma.lock is missing, but --locked was given; run `gamma fetch` and commit gamma.lock";
const uint8_t gm_s4aqikl44lhv8[4] = "\")\012";
const uint8_t gm_s4cm3nbv0nhtk[21] = "#pragma push_macro(\"";
const uint8_t gm_s4hp8mhves75a[41] = "` performed here is not known statically";
const uint8_t gm_s4j8b9h5ufqto[21] = "((uintptr_t){} * {})";
const uint8_t gm_s4k2ktjht9l4a[13] = "],\"labels\":[";
const uint8_t gm_s4k7tmsh4glbh[77] = "dependency `{}` must be a table: `{{ path = \"\342\200\246\" }}` or `{{ git = \"\342\200\246\" }}`";
const uint8_t gm_s4minps7q6ask[13] = " = template ";
const uint8_t gm_s4nquq7iq8v5h[29] = "error: `:load` needs a file\012";
const uint8_t gm_s4oe0saj3kisl[14] = "this constant";
const uint8_t gm_s4s2jmdaisbov[7] = ") >= 0";
const uint8_t gm_s4srjt2tusqhn[30] = "`_` cannot be used as a value";
const uint8_t gm_s4u8fr1tm8vl7[40] = "unknown --vcs `{}`: use `git` or `none`";
const uint8_t gm_s4v79i9dr6g9q[62] = "`{}` may free or move what `{}` owns, but does not declare it";
const uint8_t gm_s50l7uhgcnu1t[7] = "_ = {}";
const uint8_t gm_s50uau4el7or4[17] = ")` required by `";
const uint8_t gm_s514u4evks75f[21] = "gm_run_export_fibers";
const uint8_t gm_s54fgk81cum2e[18] = "\012pub ptr_bits :: ";
const uint8_t gm_s56ntjkdhhepu[4] = "GiB";
const uint8_t gm_s584medjf11u9[20] = "an integer, for `d`";
const uint8_t gm_s58ndvsqjhesf[6] = "` (U+";
const uint8_t gm_s5a75jn8pgi3q[115] = "    gm_sview va = gm_safe_mem_view(gm_safe_val_load_ptr(a.p, a.c, a.c_len, 0), gm_safe_bytes(n, {}), NULL, 0, 0);\012";
const uint8_t gm_s5bfofp3bg4br[9] = " < 0 \077 -";
const uint8_t gm_s5dbqnns2epkg[6] = "index";
const uint8_t gm_s5el4up5fp2qc[45] = ") gm_trap(\"no handler installed for effect `";
const uint8_t gm_s5gff7p92h71s[16] = "gm_fiber_finish";
const uint8_t gm_s5herb5iq95im[5] = "edit";
const uint8_t gm_s5ig1palheijd[75] = "gm_safe_frame_cap *gm_bm{} = gm_safe_stack_top; gm_safe_frame_cap gm_bf{};";
const uint8_t gm_s5j185b1e4leb[89] = "revision {} of `{}` ({}) is not in the cache, and --offline was given; run `gamma fetch`";
const uint8_t gm_s5k4jvr23rbdi[11] = "this store";
const uint8_t gm_s5ke7eq8tl5gm[427] = " {\012    gm_buf b = {0};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *d;\012    size_t n;\012    uint64_t dc = 0;\012    if (s) { gm_format_spec(&b, t, v, s); d = b.data; n = b.len; } else n = gm_format_view(&b, sb, t, v, &d, &dc);\012    bool u = false;\012    if (n != 0) {\012        gm_safe_frame_cap *mark = gm_safe_stack_top; gm_safe_frame_cap fc;\012        uint64_t ch = dc != 0 \077 dc : gm_safe_stack_push(&fc, (void *)d, n);\012        u = ";
const uint8_t gm_s5nevcp0esjvp[5] = "cv{}";
const uint8_t gm_s5oj5tt98lg5o[17] = ", gm_safe_bytes(";
const uint8_t gm_s5r4lidhg0cfv[64] = "a literal is too large for `{}` (in an instantiation used here)";
const uint8_t gm_s5s0ahr8bl55p[12] = "} else if (";
const uint8_t gm_s60adpphft7s5[5] = "evok";
const uint8_t gm_s60bni5maq4df[12] = "` use `.to(";
const uint8_t gm_s61h006kvv5be[72] = "    {{ void *p = (uint8_t *){} + {}; memcpy({} + {}, &p, sizeof p); }}\012";
const uint8_t gm_s61upj6a9rej6[22] = "--is-inside-work-tree";
const uint8_t gm_s62k5o20indcj[12] = "    if (s) ";
const uint8_t gm_s63vjuo83pn20[15] = "`{}=` needs {}";
const uint8_t gm_s64s5a4ht3148[69] = "`; they have `dot`, `cross`, `norm`, `min`, `max` and `abs` (\302\24721.3)";
const uint8_t gm_s65fsr1v7i389[135] = "this compile-time evaluation calls `{}`, which is nested in the function being checked; it cannot run before that function is complete";
const uint8_t gm_s65pat8dude50[6] = "if (k";
const uint8_t gm_s66f1c3vfs9g1[87] = "a pattern binding with `else` is written with `=`: `.V(x) = e else return \342\200\246` (\302\2474.5)";
const uint8_t gm_s66k76ki3e7an[22] = "` (it has no default)";
const uint8_t gm_s66uvortgrtsg[4] = "ctl";
const uint8_t gm_s670np414hdkp[8] = "#soa []";
const uint8_t gm_s67ageh0k9eft[13] = ".debug_frame";
const uint8_t gm_s68avpqal8nbc[12] = "unresolved\012";
const uint8_t gm_s68rktnu8slfa[25] = "    h = gm_mix_bytes(h, ";
const uint8_t gm_s698sbcv3nmjk[69] = "    if (gm_unw.kind == GM_EXIT) { gm_flush(); return gm_unw.code; }\012";
const uint8_t gm_s69k18vq2gid8[12] = " = closure ";
const uint8_t gm_s6bmkes68nfio[5] = "Safe";
const uint8_t gm_s6btsj90mfdi5[35] = "    union {{ {} l{}; {} {}{}; }};\012";
const uint8_t gm_s6gnskloov1dv[15] = "the function `";
const uint8_t gm_s6kdg7lm3oo3m[51] = "unsigned __int128 {} = (unsigned __int128){} % {};";
const uint8_t gm_s6kdguemseq5l[13] = "<h2>{}</h2>\012";
const uint8_t gm_s6l0iqp1ptptl[17] = "struct gm_dv{}{}";
const uint8_t gm_s6onaq2s55ppu[13] = "    return !";
const uint8_t gm_s6s96daqmhcs9[2] = "*";
const uint8_t gm_s6vfshjjhk2g7[19] = "remove the capture";
const uint8_t gm_s6vtoqhgjb0nd[6] = "dylib";
const uint8_t gm_s70nlbtnmugoc[10] = "the field";
const uint8_t gm_s797e8kr2a9qh[14] = "make_analysis";
const uint8_t gm_s79dkmc2rhan7[12] = "parse_match";
const uint8_t gm_s7ch91qn11t34[25] = "`--sha256` needs `--url`";
const uint8_t gm_s7f3pdsji9g3a[9] = "noinline";
const uint8_t gm_s7f5nb5ejt9b5[8] = ").cap;\012";
const uint8_t gm_s7hndfpk1u0p0[7] = "index.";
const uint8_t gm_s7i24voprblej[7] = ".{}@{}";
const uint8_t gm_s7ilf06vf0fi1[22] = "integer overflow in `";
const uint8_t gm_s7im9k37lc87k[52] = "native: an instruction without code for WebAssembly";
const uint8_t gm_s7mq585fepqnh[6] = "start";
const uint8_t gm_s7rco5oqv70vi[13] = "`, of type `";
const uint8_t gm_s80bjhkp33t2a[5] = ".bss";
const uint8_t gm_s823123ng02vo[44] = "`#soa` stores the fields of a struct, and `";
const uint8_t gm_s86bd4orcs15b[7] = "{}-gcc";
const uint8_t gm_s87c4jti7ujk5[31] = "({})((({})({} ^ {})) - ({}){})";
const uint8_t gm_s87g1ufoaqi74[8] = "Sub({})";
const uint8_t gm_s8av3ru5o85v4[6] = "break";
const uint8_t gm_s8becutukvgrh[17] = "memmove(gm_out, ";
const uint8_t gm_s8dbdqj1sqibj[3] = "\012\012";
const uint8_t gm_s8e72gdumihb1[7] = "binary";
const uint8_t gm_s8fhmkhb94g4l[8] = "gm_ls{}";
const uint8_t gm_s8hpuukc6o9qu[9] = "std/time";
const uint8_t gm_s8i9bf0gcovf8[10] = ": {} : {}";
const uint8_t gm_s8kki44ucv73v[11] = "(uint8_t)!";
const uint8_t gm_s8lpasdulkmbv[28] = "insert: index out of bounds";
const uint8_t gm_s8p6h6db1ftub[32] = "operation parameters need types";
const uint8_t gm_s8qfjbcmma6kj[11] = "reloc.DATA";
const uint8_t gm_s8uchl9nh4d11[33] = "the parameter `{}` is never used";
const uint8_t gm_s94n39ltlvmhe[36] = "`bits` of this type at compile time";
const uint8_t gm_s95g98ft0cnt1[155] = "`{}` is not available on vectors of `{}`: targets have no instruction that divides integer lanes, so the cost would be hidden; divide the lanes one by one";
const uint8_t gm_s96uiluq5ufvd[66] = "the package in {} has no dependency `{}`; its dependencies are {}";
const uint8_t gm_s9b7nekk74u38[3] = " \"";
const uint8_t gm_s9cb55ipdnrli[15] = "volatile_store";
const uint8_t gm_s9f64e3btnh0a[118] = "this handler passes `{}` on to the handler outside its `with`, which the function does not declare (add `needs {}`){}";
const uint8_t gm_s9g30d9lksra5[3] = ".p";
const uint8_t gm_s9hst152mpfjl[42] = "` is declared twice in this foreign block";
const uint8_t gm_s9j65lfldjn8j[20] = "` depends on itself";
const uint8_t gm_s9jrvf2ogt807[17] = "; use {} (\302\2476.6)";
const uint8_t gm_s9kj8vgi6430a[6] = "]; } ";
const uint8_t gm_s9krd4pni7gv1[6] = " (*)(";
const uint8_t gm_s9lpec5ab0tsm[111] = "static void gm_start(void) {\012    static int started;\012    if (started) return;\012    started = 1;\012    gm_debug = ";
const uint8_t gm_s9ocqto6ckbos[58] = "a named effect set cannot contain an effect-set parameter";
const uint8_t gm_s9omga3p3drmu[51] = "a boolean pattern needs a `bool`, but this is `{}`";
const uint8_t gm_s9r72jgd5hb05[5] = "'{}'";
const uint8_t gm_s9rkpo2ljmui9[50] = "array lengths that are typed constant expressions";
const uint8_t gm_s9sif80bjh9f7[12] = "isPreferred";
const uint8_t gm_sa2pnk1jujp5p[23] = "unknown container type";
const uint8_t gm_sa39uag0oed9a[16] = "` of the module";
const uint8_t gm_sa68th8jv179j[9] = "gm_with ";
const uint8_t gm_sa8dse4jk5ibv[10] = "ClockWall";
const uint8_t gm_sa9kmm3ih11r5[28] = "file or directory not found";
const uint8_t gm_saab9e9ochkfq[56] = "type parameters must be named and typed, like `T: type`";
const uint8_t gm_saboia5lj6k59[43] = "    return GM_LD({}, {}) < GM_LD({}, {});\012";
const uint8_t gm_sacrl98mg5g43[121] = "to write its result, call it: `{}(\342\200\246)`; to write its address, give it a function pointer type first: `p: ^fn(\342\200\246) = {}`";
const uint8_t gm_sagh6he4teq7l[9] = "\302\247{} {}\012";
const uint8_t gm_saicih5tjo4fl[43] = "`remove` needs exactly one dependency name";
const uint8_t gm_saimepa8bfkkm[3] = "|=";
const uint8_t gm_saja5hcbljm83[5] = "gw{}";
const uint8_t gm_sajefbn69vf76[12] = " lanes of `";
const uint8_t gm_sanq51h4cqdch[36] = "#define gm_g{} ((uint8_t *)&errno)\012";
const uint8_t gm_sao4mumvadoct[4] = " = ";
const uint8_t gm_saojtqmfeak72[8] = "a block";
const uint8_t gm_sarl8beoguiit[20] = "    gm_debug = {};\012";
const uint8_t gm_sasnane8pan26[33] = "{} of a {} at a place of type {}";
const uint8_t gm_savb5oasie77f[37] = "expected one payload value of type `";
const uint8_t gm_sb03flnhs22vb[3] = "Ok";
const uint8_t gm_sb1t57j9241lh[74] = "` is already declared; a type may match only one declaration of an effect";
const uint8_t gm_sb23l4chfnd3f[10] = "    goto ";
const uint8_t gm_sb26s4qotngkv[27] = "the `path` of dependency `";
const uint8_t gm_sb5avtmeu66m7[144] = "a block body's last expression is not its value: write `return \342\200\246`, or `=> \342\200\246` for a body that is one expression (this function returns `{}`)";
const uint8_t gm_sb5s85si25i3o[24] = "compiler/check/share.gm";
const uint8_t gm_sb6bik10m4ppo[74] = "this address of `{}` is passed to a call that may keep it after `{}` ends";
const uint8_t gm_sbc0kjtg5aiab[5] = "WASI";
const uint8_t gm_sbdfikdtgvq9q[28] = ": the heap block there has ";
const uint8_t gm_sbdp6ovojv1tg[10] = "__sparc__";
const uint8_t gm_sbe7dr7t400bh[16] = "first used here";
const uint8_t gm_sbfrljd432t1u[18] = "gm_safe_heap_part";
const uint8_t gm_sbj0273u8beka[7] = "field ";
const uint8_t gm_sbkvg92fcs669[45] = "`..` includes the variants of an enum, and `";
const uint8_t gm_sblc8khk4n1ob[24] = "if (gm_safe_is_foreign(";
const uint8_t gm_sbo7sr73hvg7d[10] = "version `";
const uint8_t gm_sbqk0qmd2ampu[37] = "gamma: {}: no such file or directory";
const uint8_t gm_sc4uc8von90he[6] = "gm_lb";
const uint8_t gm_sc6gojr5sjib4[21] = ".byte 0\012.popsection\012";
const uint8_t gm_sc6nsutadoi3n[11] = "` handles ";
const uint8_t gm_sc9hsbhe0l538[7] = " on {}";
const uint8_t gm_scffrkp2h220o[5] = "join";
const uint8_t gm_schmp66oj2del[6] = "{:#x}";
const uint8_t gm_sciq0a78hirud[25] = "        return h;\012    }\012";
const uint8_t gm_scj0sm2kpivk4[9] = "_Float16";
const uint8_t gm_scm8bbesu239t[5] = ".tag";
const uint8_t gm_scmaavulfehmr[5] = "text";
const uint8_t gm_sco971hnpq7nk[49] = "internal error: upvar without an enclosing frame";
const uint8_t gm_scq4euv50rrhr[61] = "{}->frame = &F; {}->env = env; {}->inst = inst; {}->cx = {};";
const uint8_t gm_scs1evojsik8q[4] = " \077 ";
const uint8_t gm_scsdqfqbhsgef[11] = "no_address";
const uint8_t gm_scse5dtccd9vf[51] = "native back end: something that must hold does not";
const uint8_t gm_sctncmc9osip3[47] = "internal error: a write of an unknown template";
const uint8_t gm_scv3jvaidk3vn[21] = "</code></a></td><td>";
const uint8_t gm_scv8i3jrgh2rk[65] = "(\342\200\246)`) or pass it to a function that runs it, such as `collect(";
const uint8_t gm_scvj6up3gbolp[25] = "compiler/sema/foreign.gm";
const uint8_t gm_sd0tq5rd4pqro[64] = "    {} gm_cr = {};\012    gm_safe_leave(gm_en);\012    return gm_cr;\012";
const uint8_t gm_sd2g8d0vbj98u[7] = "float ";
const uint8_t gm_sd6a57g2jmtks[11] = "parameters";
const uint8_t gm_sd7spmqdlcohl[25] = "({} >> (int)(({}) & {}))";
const uint8_t gm_sd9i4iia5r4dp[72] = ", !(gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == ";
const uint8_t gm_sd9ri1vmgds82[9] = "memset(&";
const uint8_t gm_sdd3tgfm6qqms[22] = " :: fn(\342\200\246)` (\302\2477.10)";
const uint8_t gm_sdealia24icjj[40] = "` cannot appear in a deferred statement";
const uint8_t gm_sdmle2qsm85vh[11] = "version = ";
const uint8_t gm_sdn29sm6otltb[53] = "((gm_sview){{(const uint8_t *)&{}.ptr, &{}.cap, 1}})";
const uint8_t gm_sdnc8nilmmql1[23] = "` does not apply to it";
const uint8_t gm_sdpmg51hc7l8e[13] = "assert-fail ";
const uint8_t gm_sdrh6rlrqbvvo[17] = "%{} = handler {}";
const uint8_t gm_sds1asc07m30k[16] = "the package in ";
const uint8_t gm_sdt2alvv2h6jh[48] = "main :: fn() needs Out {\012    print(\"hello from ";
const uint8_t gm_sdvuu27hpddqp[11] = "they take ";
const uint8_t gm_se01en57ticrr[33] = "the Gamma language server {}:\012{}";
const uint8_t gm_se0ivu8cf46o8[12] = "TupleRename";
const uint8_t gm_se4629k8oa1uo[2] = "x";
const uint8_t gm_se48mcej0nimj[16] = "        Note: `";
const uint8_t gm_se4kub9a3omhd[5] = "wasi";
const uint8_t gm_se5118fq98e06[88] = "an array length is a constant `usize` or an enum type (`[E]T`), and `{}` is not an enum";
const uint8_t gm_seaesh4v4toj4[76] = "cannot rename `{}` to `{}`: `{}` is a local name where `{}` is used ({}:{})";
const uint8_t gm_seb76g152eseg[4] = "neg";
const uint8_t gm_seftt830rf80r[30] = "if ({}->kind == GM_NATIVE) {{";
const uint8_t gm_segi0grro9d8j[76] = "an anonymous struct has no conditional fields; bind it to a name (\302\2475.10.1)";
const uint8_t gm_sej7fch3vkla7[24] = "] != 0)) return false;\012";
const uint8_t gm_semhbv8seph85[21] = "(unsigned __int128)(";
const uint8_t gm_seo41mk3n3ro5[13] = "` (\302\24712.7.1)";
const uint8_t gm_seohfka1b0c2g[47] = "`main` must return `()`, `u8` or `E!()`, not `";
const uint8_t gm_seosa3iobfc09[35] = "int main(int argc, char **argv) {\012";
const uint8_t gm_seqrg7cf0sejb[33] = ") gm_trap_pow((const uint8_t *)&";
const uint8_t gm_sf00qdbn1q8j8[9] = ".ascii \"";
const uint8_t gm_sf3f9da3960bu[6] = "call ";
const uint8_t gm_sf8bp31mrq32l[19] = "__asm__ volatile (";
const uint8_t gm_sf9a2kg3eo1gs[2] = "!";
const uint8_t gm_sfbtgpom3l6k2[5] = "unit";
const uint8_t gm_sfd839bbgsa7s[63] = "decimal literals may not have a leading zero; use 0o for octal";
const uint8_t gm_sfdbfrv46lihd[2] = "_";
const uint8_t gm_sfedli7gcvnhg[13] = "missing-tied";
const uint8_t gm_sffcmqsfdatal[47] = "`.cross` needs three elements, and `{}` has {}";
const uint8_t gm_sfht1gt5dn60n[11] = "stack_size";
const uint8_t gm_sfkqvfksmp538[15] = " = (unsigned)(";
const uint8_t gm_sfms0h2mph067[11] = "(({} *){})";
const uint8_t gm_sfvnlkgl40moh[72] = "this call yields more than one type; `for` needs exactly one `Yield(T)`";
const uint8_t gm_sg0bllfnuem4g[7] = ".len))";
const uint8_t gm_sg26if17vtome[23] = " needs the fields of `";
const uint8_t gm_sg2vbd3ovv0d3[5] = "//! ";
const uint8_t gm_sg3453glm1u32[14] = "vm_value_site";
const uint8_t gm_sg5gdnrith2i6[3] = ", ";
const uint8_t gm_sg6dkeojalp6f[14] = "declared here";
const uint8_t gm_sg87p4r5apham[36] = "gamma: cannot read the runtime in `";
const uint8_t gm_sg90vqvamkjbo[11] = "aarch64_be";
const uint8_t gm_sgaj4glha8q4e[3] = "<h";
const uint8_t gm_sgde423clem3e[48] = "internal error in the Gamma language server: {}";
const uint8_t gm_sgdk0atob5av0[6] = "->up)";
const uint8_t gm_sgetvvdiqkhsm[18] = "bad checkout path";
const uint8_t gm_sggtjelvr2g5r[36] = "unsigned {} = (unsigned)({}) & {}u;";
const uint8_t gm_sghhr4l4ghq7g[11] = "reloc.CODE";
const uint8_t gm_sgigddulmkc6c[7] = "lc_sub";
const uint8_t gm_sgiqpj781s1a9[36] = "a compile-time pointer of this type";
const uint8_t gm_sgjc0ebf56hf4[8] = "gm_fmax";
const uint8_t gm_sgktm44r9e4ua[6] = "--all";
const uint8_t gm_sgmcjv273u32m[11] = "when-items";
const uint8_t gm_sgo9an2jqt4mr[13] = "expect_false";
const uint8_t gm_sgosg5fctcl72[17] = "(gm_fiber *fb);\012";
const uint8_t gm_sgrd6s4kl4dhp[29] = "discard the value with `_ =`";
const uint8_t gm_sgtu622jht4g2[51] = "`@hash` is defined only for types with `is`, and `";
const uint8_t gm_sgva3apqq9jo2[68] = "`^const fn` is not a type; function pointers are written `^fn(\342\200\246)`";
const uint8_t gm_sh5ra2kp19n42[19] = "%{} = variant {}{}";
const uint8_t gm_sh73qi8la90tp[15] = "attribute #{}\012";
const uint8_t gm_sh7j5igqqg1id[10] = "min_stack";
const uint8_t gm_sh8fu37sl1p5b[9] = "` after ";
const uint8_t gm_sh8l62ma11hq5[70] = "-gcc` and `clang` are not on PATH; install a cross compiler or set CC";
const uint8_t gm_sh90fjlgqrlfc[7] = "test \"";
const uint8_t gm_shcail1g86pp0[26] = "in the instance used here";
const uint8_t gm_shegjaqlm0lfo[7] = "self, ";
const uint8_t gm_shfckrpors679[49] = ") must be the only comparator in the version req";
const uint8_t gm_shfvspt8ngibo[19] = "the iterated value";
const uint8_t gm_shh1o4s8a63l8[59] = "a rest parameter is a run-time tuple; it cannot be `const`";
const uint8_t gm_shhr1hlq1ethc[4] = "err";
const uint8_t gm_shi1s7rq8m35t[40] = "expected one payload value of type `{}`";
const uint8_t gm_shiou53sllrls[29] = " is gone to but was not made";
const uint8_t gm_shq1mm68lo6j8[15] = "gm_safe_write(";
const uint8_t gm_shqo0ddctipkm[128] = "` is not a type of this module: a function is declared in the namespace of a type in the module that declares the type (\302\2477.10)";
const uint8_t gm_shs3h5luaen9l[4] = " vp";
const uint8_t gm_shsejn3970c4p[10] = "{} (with)";
const uint8_t gm_sht50491g5jgu[31] = "{} = {} || {} < {} || {} > {};";
const uint8_t gm_si1b582k23708[50] = "variants `{}` and `{}` have the same tag value {}";
const uint8_t gm_si2ih874n1gou[10] = " (\302\24716.5)";
const uint8_t gm_si7qr0n937hiq[7] = "{}:{} ";
const uint8_t gm_si9mfda4b719e[63] = "); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, ";
const uint8_t gm_sibidb2jab0ss[14] = "__loongarch64";
const uint8_t gm_sifiecpi6vdsm[11] = " = tag-is ";
const uint8_t gm_sijukd7vsocnt[68] = "`print` takes a template string and the values for its placeholders";
const uint8_t gm_sikqkdam858o0[42] = "gm_safe_atomic_store_ptr({}, {}, {}, {});";
const uint8_t gm_sinve1cmean4f[24] = "{} at line {} column {}";
const uint8_t gm_sio9tu2ig98ap[21] = "    gm_with_clause(&";
const uint8_t gm_siph7o6oug1g2[14] = "fs_remove_dir";
const uint8_t gm_sir0litoa3fk0[18] = "-lsynchronization";
const uint8_t gm_sisa53plcfedi[14] = "StaticAssert(";
const uint8_t gm_siscc5ella8ma[4] = ") {";
const uint8_t gm_sisjhd4gebqhp[25] = "`--format` needs a value";
const uint8_t gm_sispshg9ka3u6[9] = "dispatch";
const uint8_t gm_sit3l66j8oc1f[47] = "`@asm` with pointer-bearing input in Safe mode";
const uint8_t gm_sivm2ee5886a0[8] = ".md) | ";
const uint8_t gm_sj3hbujq15pbp[26] = "a conversion to this type";
const uint8_t gm_sj5fh226119gq[14] = "`{}` needs {}";
const uint8_t gm_sj6enltl2qi3c[21] = "` is not written in ";
const uint8_t gm_sj9gifktk2hlk[64] = "`{}` has no variant carrying `{}`, so it does not lift (\302\24710.6)";
const uint8_t gm_sj9krj49k3580[10] = "package `";
const uint8_t gm_sjbb259gf4uuc[8] = "\"code\":";
const uint8_t gm_sjbl17pjsjm48[5] = "Rotr";
const uint8_t gm_sjegrp8u9r3n3[8] = "size-of";
const uint8_t gm_sjgthhe77q9kr[41] = "native: an unknown comparison of vectors";
const uint8_t gm_sjhccr3h0np2l[15] = "signature_help";
const uint8_t gm_sjibpf3glbc54[9] = "gm_fprop";
const uint8_t gm_sjifgfpiu6k52[6] = "` is ";
const uint8_t gm_sjjcm6bafumir[47] = "`{}` = {} is a `usize`, but `{}` has type `{}`";
const uint8_t gm_sjjehkhgpkn3v[10] = " needs {}";
const uint8_t gm_sjltai3b82h79[4] = " % ";
const uint8_t gm_sjm9r4dj90vdb[13] = "    union { ";
const uint8_t gm_sjmqausipumva[26] = "(uint8_t)__builtin_isinf(";
const uint8_t gm_sjnvtll1pqkj7[11] = "this bound";
const uint8_t gm_sjoj5mss14s83[6] = ", 0);";
const uint8_t gm_sjpvc4ek9dber[39] = "a deferred statement may not perform `";
const uint8_t gm_sjr44k79a48mq[4] = "r{}";
const uint8_t gm_sjss7bbpj9st7[13] = "gm_safe_to_c";
const uint8_t gm_sjt80svms9hb2[5] = " + i";
const uint8_t gm_sk024chguo1g1[9] = "add_coro";
const uint8_t gm_sk3630dksnfoh[24] = "` needs the layout of `";
const uint8_t gm_sk4o1ubsubhl4[56] = "a type parameter cannot be inferred from the function `";
const uint8_t gm_sk50arqpf74k6[6] = "amd64";
const uint8_t gm_sk6qei8r889uh[25] = "{} += {} != UINTPTR_MAX;";
const uint8_t gm_sk7tgk6pi62vu[14] = "this variable";
const uint8_t gm_skarrfopl04v8[23] = "; const uint8_t *mp = ";
const uint8_t gm_skbblqa84g6pp[57] = "    for (uintptr_t i = 0; i < na && i < nb; i++) { if (!";
const uint8_t gm_skbosgm06mmhc[57] = "`rev` of dependency `{}` must be a hexadecimal commit id";
const uint8_t gm_skf4sa94bu0sl[37] = "((uint8_t *){} + (uintptr_t){} * {})";
const uint8_t gm_skhd03cqcl7er[28] = "{} more calls are not shown";
const uint8_t gm_ski6lj2hn0gg4[35] = "a second-class function cannot be ";
const uint8_t gm_skiqr6ckq7kq3[12] = "ctl_perform";
const uint8_t gm_skk7g47ab1g54[20] = "memset({}, {}, {});";
const uint8_t gm_skm4ndn7op5l5[14] = "proc_try_wait";
const uint8_t gm_skmddjugniqo1[51] = "if (gm_unw.frame == &F.h && gm_unw.label == {}) {{";
const uint8_t gm_skmh83q8fkhmc[29] = "not supported on this system";
const uint8_t gm_skmtrg4599fcv[7] = ".exe\012/";
const uint8_t gm_sknjdrfem70s1[15] = "write `\077{}(x)`";
const uint8_t gm_skocj074p3r97[9] = "builtin ";
const uint8_t gm_skp6qpvju2t5u[19] = "lldb_formatters.py";
const uint8_t gm_skriisqpofdin[3] = "+%";
const uint8_t gm_skuep04u7v7qb[35] = "this atomic operation on a pointer";
const uint8_t gm_sl1vagqmpr8d7[42] = "gm_cont {} = gm_fiber_cont(inst->fw, {});";
const uint8_t gm_sl52kab9m437h[74] = "a fiber stack needs at least {} bytes (`@min_stack`), but this one has {}";
const uint8_t gm_sl5g3dl3mq5ih[48] = "calls of core library functions at compile time";
const uint8_t gm_sl6pi8la5phb6[20] = "(uint64_t)(int64_t)";
const uint8_t gm_sl85qrve5cdud[31] = "`main` must take no parameters";
const uint8_t gm_sl9jmb4urj4ud[13] = "with {} : {}";
const uint8_t gm_slbgk65sat4bm[8] = "type_of";
const uint8_t gm_sld7tlsq8opg9[15] = "</code></pre>\012";
const uint8_t gm_sldd44oagbb0a[10] = "\"column\":";
const uint8_t gm_slesj9fnpbent[24] = "(({})__builtin_nan(\"\"))";
const uint8_t gm_sljn8aau5qd4v[23] = "compiler/lir/checks.gm";
const uint8_t gm_slkhlou8kve8h[32] = "`@{}({})` needs `where Int({})`";
const uint8_t gm_slkoo2ifkem47[62] = "{}:{}: dependency `{}` is a git dependency; run `gamma fetch`";
const uint8_t gm_slp04vsc9cddi[49] = "`try` cannot be an operand here; parenthesize it";
const uint8_t gm_slp60pbhoot2j[15] = " = 1; gm_ginit";
const uint8_t gm_slpd42s8rcbm0[8] = "uninit:";
const uint8_t gm_slqcnmv24s6o9[74] = "` may free or move the memory it points into when the block ends (\302\24715.7)";
const uint8_t gm_slrd70lo3b6iq[15] = " (finished in ";
const uint8_t gm_slsjbc1d3p61j[12] = "`, which `x";
const uint8_t gm_sltao39ib9870[6] = "Some(";
const uint8_t gm_sltvces0c7l80[14] = "AtomicRmw({})";
const uint8_t gm_sluaq8lcmp31d[68] = "package `{}`: `archive` must be `sha256:` and 64 hexadecimal digits";
const uint8_t gm_sluu18b538ndr[12] = ", read by v";
const uint8_t gm_sluvntf7gk99f[3] = "-I";
const uint8_t gm_sm04823lipega[10] = "gm_nt_set";
const uint8_t gm_sm08k35r8tv0e[26] = "the `url` of dependency `";
const uint8_t gm_sm098sgesbjrq[55] = "`{}` unwraps an optional or a result, but this is `{}`";
const uint8_t gm_sm0gs6tv176le[8] = "NetPeer";
const uint8_t gm_sm2k5tp7dtg07[4] = "len";
const uint8_t gm_sm2qh69a2gq0m[51] = "{} has no default branch to use (required by `{}`)";
const uint8_t gm_sm7cboss659pv[51] = "a thread started from an invalid function pointer ";
const uint8_t gm_sm9cv8e73t8v3[14] = "<blockquote>\012";
const uint8_t gm_sm9e3sucstgal[9] = "_s[] = {";
const uint8_t gm_smbbaf3n1gml2[8] = "return ";
const uint8_t gm_smddipuf83u9j[3] = "\"\012";
const uint8_t gm_smdiuajagl2mn[5] = "();\012";
const uint8_t gm_sme977fiiha9g[56] = "` writes through the pointer, so it needs a `^T`, not `";
const uint8_t gm_smeedfgq03cpi[3] = ".b";
const uint8_t gm_smga32pj96fal[11] = "initialize";
const uint8_t gm_smit2phoauonm[61] = "invalid `\\x` escape: expected exactly two hexadecimal digits";
const uint8_t gm_smjr08rujacsf[9] = "<format>";
const uint8_t gm_smn8ri8lgliej[29] = "b{} is no predecessor of b{}";
const uint8_t gm_smoo7vq99dode[9] = "dsymutil";
const uint8_t gm_smr3sbhcj1goc[7] = "source";
const uint8_t gm_sms4ogdvf6doh[3] = "! ";
const uint8_t gm_smvhngj8mlfjc[13] = "fs_canonical";
const uint8_t gm_sn06hdjl3nknj[87] = "`{}` cannot be spread: its elements are named by its variants, not positions (\302\2475.6.1)";
const uint8_t gm_sn0il8abv9oq3[8] = "Pow({})";
const uint8_t gm_sn2t7jm5mf8pm[5] = "tag=";
const uint8_t gm_sn57nkh1rblgd[62] = "the level of `{}` in [lint] must be \"allow\", \"warn\" or \"deny\"";
const uint8_t gm_sn6ucl67nc68t[56] = "` already has an unsigned type, which an index may have";
const uint8_t gm_sn7pt9tc6jsgk[19] = "install handler {}";
const uint8_t gm_sn8rsfehl79d6[52] = "` converts a float to an integer; for the nearest `";
const uint8_t gm_snbhl8dsqq3ln[7] = "BitAnd";
const uint8_t gm_snccvgkvg2rbv[66] = " a temporary array, which dies when the function returns (\302\24715.1)";
const uint8_t gm_snf4ams51ofsv[81] = "`{}` has no method `.{}`; its columns, `a.f`, are arrays and slices with methods";
const uint8_t gm_snhr2rebnnkc2[22] = "--no-same-permissions";
const uint8_t gm_snk5sdi9p8rv7[5] = "<arg";
const uint8_t gm_snl38trih7qf5[19] = "`--{}` given twice";
const uint8_t gm_snoer6skhrk0i[7] = "{}.tag";
const uint8_t gm_snp2p4l49vl56[85] = "the function `{}` of C with other types than elsewhere in the program or its runtime";
const uint8_t gm_snqevmbeuqcmu[10] = "^{commit}";
const uint8_t gm_snrp4gafesl8r[26] = "gm_safe_local_end(&gm_fc_";
const uint8_t gm_snset5tb694as[15] = " - (uintptr_t)";
const uint8_t gm_so0ilvhoi1hom[5] = "pats";
const uint8_t gm_so1u9tqjfpsmc[9] = "ProcWait";
const uint8_t gm_so1us53sh0cre[44] = "too many arguments: the function takes {}{}";
const uint8_t gm_so3hcc3nm7078[40] = ") gm_trap(\"integer overflow in `abs`\", ";
const uint8_t gm_so7pbnda42pgd[9] = "_p[] = {";
const uint8_t gm_so8aucu8dsqis[33] = "missing argument for parameter `";
const uint8_t gm_so8nd6coab9o7[139] = "a `with` cannot give a second-class value, which may use what ends with it; bind it outside, or use a function pointer `^fn(\342\200\246)` (\302\24711.6)";
const uint8_t gm_so9dv7ocujp0b[15] = "share_instance";
const uint8_t gm_soe4gvhg9ei97[4] = "Not";
const uint8_t gm_soekcc5voj24d[18] = " does not exist: ";
const uint8_t gm_sog4rksrmsqd2[5] = "main";
const uint8_t gm_sojaiddkilno8[7] = "&gm_ga";
const uint8_t gm_solc3c2i5ui1b[18] = "gm_safe_heap_free";
const uint8_t gm_sopln0aep28du[47] = "gm_mix128(h, (unsigned __int128)GM_LD({}, {}))";
const uint8_t gm_soqpbc95nno1l[7] = "url+{}";
const uint8_t gm_sovel03lmfl8u[9] = "pat-null";
const uint8_t gm_sp1frir5agceh[99] = "    if (gm_unw.kind == GM_RESUME) {{ gm_unw.kind = GM_NONE; gm_with_go(&{}, {}.next); continue; }}";
const uint8_t gm_sp2m434o2c1ha[3] = "eq";
const uint8_t gm_sp4k79fckmgju[8] = " second";
const uint8_t gm_sp5lvq92b4in0[11] = "NULL, 0, 0";
const uint8_t gm_sp77et3djoa12[12] = " ... FAILED";
const uint8_t gm_spgfhj218uj9k[8] = ") & (((";
const uint8_t gm_spic5gjomd7lu[62] = "internal error: an expression left over from generic checking";
const uint8_t gm_spjohm68l6glq[22] = "` needs a payload: `.";
const uint8_t gm_spjtdqv5443th[17] = " *)(uintptr_t)a[";
const uint8_t gm_spljblud8deko[66] = "`try` needs the function to return an optional or a result, not `";
const uint8_t gm_spmhbt07q6beu[9] = "__asm__(";
const uint8_t gm_spn26bfbaqp3j[32] = "operation `{}` is handled twice";
const uint8_t gm_spn8bpm132g2m[19] = "unused-declaration";
const uint8_t gm_spnj5dv4ipcud[14] = "gm_nt_f16_get";
const uint8_t gm_spq5ja4c7ciga[11] = "write `::`";
const uint8_t gm_sprjap6m25asa[7] = "gm_fw_";
const uint8_t gm_spti3fu1uo0uf[17] = "    uint8_t e = ";
const uint8_t gm_sq2er1b8canor[13] = "continuation";
const uint8_t gm_sq2qrq8ir5ihu[8] = "&r->a{}";
const uint8_t gm_sq68mfjf87n5h[16] = "` declaration `";
const uint8_t gm_sq87o4fbigdsl[17] = "the builtin `{}`";
const uint8_t gm_sq8i3jjo6d6qr[5] = "{}.b";
const uint8_t gm_sqbhgmmp8kn4m[3] = "ty";
const uint8_t gm_sqbq94vn3heqs[49] = "(({}){}->clauses[{}])({}{}->env, {}->hctx, {}{})";
const uint8_t gm_sqd102436v4lo[9] = "-lbcrypt";
const uint8_t gm_sqjv937j0ot9s[5] = ", sp";
const uint8_t gm_sqk2n9kn6vnik[25] = "{} \077 ({} \077 {} : {}) : {}";
const uint8_t gm_sqqkkj50acup3[36] = "fmt: a prefix needs base 2, 8 or 16";
const uint8_t gm_squbucrq6qmns[5] = "\\u00";
const uint8_t gm_sr0ptel0por0o[118] = "an effect is declared at top level; inside a function only aliases, structs, enums and unions can be declared (\302\2473.5)";
const uint8_t gm_sr31o7m0aohvd[9] = "continue";
const uint8_t gm_sr5or4g6pm2gc[26] = "an immutable `#soa` array";
const uint8_t gm_sr96sotfab94c[58] = "` is internal to the core and standard libraries (\302\24720.1)";
const uint8_t gm_srffcdgl461h6[15] = "this hash seed";
const uint8_t gm_sric20bq77i34[31] = "((gm_sview){(const uint8_t *)&";
const uint8_t gm_srjd0sq8k3d7s[11] = "AtomicLoad";
const uint8_t gm_srkn4fhfje3di[66] = "static const void *const {}[{}] __attribute__((aligned({}))) = {{";
const uint8_t gm_srnee0q49ttns[32] = "unterminated raw string literal";
const uint8_t gm_srpbccplcv3s2[8] = "destroy";
const uint8_t gm_srq9bjb7d7qo7[15] = "trailing-comma";
const uint8_t gm_srqlea3g58va7[25] = "{} |= (({}) & {}) << {};";
const uint8_t gm_srr32ppg6tq7b[10] = "|{}:{}+{}";
const uint8_t gm_srsiesc4al3v4[50] = "`#export` takes the symbol name: `#export(\"sym\")`";
const uint8_t gm_srvi01p0as8h9[15] = " = 1; break; }";
const uint8_t gm_srvn31r258t3t[16] = "bool-comparison";
const uint8_t gm_ss0lfp5dp4qgs[25] = "compiler/lint/command.gm";
const uint8_t gm_ss1mi142k161m[41] = "call through an invalid function pointer";
const uint8_t gm_ss226ibsv86g3[15] = "range_incl_len";
const uint8_t gm_ss496b65r9omj[6] = "slice";
const uint8_t gm_ss5c184rv03vi[18] = "the operands of `";
const uint8_t gm_ss6k80g3hocsv[6] = "`git ";
const uint8_t gm_ssac51i2hapg3[12] = "bind_module";
const uint8_t gm_sscfkpmei7e4o[29] = "this `break` leaves the loop";
const uint8_t gm_sshprkvgdnvlb[48] = "the element of `in` already has this type, so `";
const uint8_t gm_sshsc0rntmu8u[31] = "if (gm_unw.kind == GM_BREAK) {";
const uint8_t gm_ssks316g4asgj[11] = "gm_sptr np";
const uint8_t gm_ssmrcd4t8h50s[7] = "br @{}";
const uint8_t gm_ssn0mcgg0ff1i[75] = "`{}` handles {}: name the effects this `with` installs, `{}: \342\200\246` (\302\24712.7)";
const uint8_t gm_ssop3uk516o5c[27] = "LF:{}\012LH:{}\012end_of_record\012";
const uint8_t gm_sspbbn4skfqau[8] = ")GM_LD(";
const uint8_t gm_ssqciuageol45[23] = "gm_ord[GM_LD(uint8_t, ";
const uint8_t gm_ssql9980vrfs8[21] = "the rest parameter `";
const uint8_t gm_ssrs43uiql4p0[7] = "&gm_vw";
const uint8_t gm_sssursgo48qb3[8] = "Release";
const uint8_t gm_sstmd1b5da98l[25] = "compiler/check/consts.gm";
const uint8_t gm_st2nalgsno4e5[19] = ": the dependency `";
const uint8_t gm_st562h9so873c[14] = "{}gamma\012{}\012{}";
const uint8_t gm_st6n77dlur51m[20] = "declare `#tied({})`";
const uint8_t gm_st87qih3spnnu[15] = "gm_trap_bytes(";
const uint8_t gm_sta91ot91ebrb[11] = "constant `";
const uint8_t gm_stapr01ok9a4h[30] = "gm_safe_local_end(&gm_fc_{});";
const uint8_t gm_stb6fe3d6kn09[79] = "`{}` cannot be spread: its length depends on a compile-time parameter (\302\24711.4)";
const uint8_t gm_stf7lvoc7oe54[16] = "GM_CONV({}, {})";
const uint8_t gm_stgkc10r35tri[18] = "dsymutil failed:\012";
const uint8_t gm_sth0p0t3b0nta[24] = "`: use `dir` or `clean`";
const uint8_t gm_sthtklncdroln[3] = "tp";
const uint8_t gm_sti4tkgslrkgo[26] = "rotation by a non-integer";
const uint8_t gm_stkqau5o4elnq[15] = "(gm_fiber *fb)";
const uint8_t gm_stkqor0e327e6[4] = "]}\012";
const uint8_t gm_stlsa04akhsc6[521] = " is a Gamma package (`gamma.toml`). Gamma's rules differ from other languages (effects after\012`needs`, `is` for equality, no shadowing, no implicit conversions), so read `gamma primer` before\012writing code, and look up a rule a diagnostic cites (\302\247N.M) with `gamma spec N.M`.\012\012- Check after every edit: `gamma check .`\012- Run the tests: `gamma test .`\012- Format: `gamma fmt .`\012- Run: `gamma run .`\012- The API of a library module: `gamma doc std/str` (or `std/fs`, `std/io`, ...); signatures only: `gamma doc --brief std/str`\012";
const uint8_t gm_stnjpg4utfks2[31] = "({}.len != 0 && {}{}, {}.len))";
const uint8_t gm_strgd2gv69pbj[18] = "` has no member `";
const uint8_t gm_stsk5ch7ehebo[5] = "{};\012";
const uint8_t gm_sttopppkehb8k[20] = "{} gm_l{}; /* {} */";
const uint8_t gm_su0hvb2ne02u0[17] = "dependencies = [";
const uint8_t gm_su0q4q446mvpj[30] = "internal error: not a builtin";
const uint8_t gm_su4gcaqk5i507[44] = "the Gamma language server cannot be started";
const uint8_t gm_su4op6lvvdiua[16] = "dependencies.{}";
const uint8_t gm_su7f9sbon2vv7[6] = ") >> ";
const uint8_t gm_sub9t1fj6sv37[6] = "Clock";
const uint8_t gm_suff456m9tthn[6] = "if ((";
const uint8_t gm_sug1rl2kq22u3[9] = "GM_BREAK";
const uint8_t gm_sugpcrt47sgru[12] = "uri_to_path";
const uint8_t gm_sugq7dl55ocon[7] = "assign";
const uint8_t gm_suhbskqupk9jm[15] = "heap_allocator";
const uint8_t gm_suidg89j7tg2d[5] = ")));";
const uint8_t gm_suk88n3of3t2l[6] = " {{{}";
const uint8_t gm_sunu1gosuevl4[15] = "contentChanges";
const uint8_t gm_supf808555d3d[13] = "  at <repl>:";
const uint8_t gm_supvu1ruutbov[9] = "CopyFrom";
const uint8_t gm_suq81kgcl2c91[19] = "cannot read CC: {}";
const uint8_t gm_sura2ofp16u7l[16] = "gm_node *gm_hcx";
const uint8_t gm_surog9s0b8r6p[20] = "textDocument/rename";
const uint8_t gm_surrjo1qo53mh[3] = "lt";
const uint8_t gm_sutk9gh8f6gmt[53] = "the archive contains {} (`{}`), which is not allowed";
const uint8_t gm_sutmkmalrac6l[45] = "a format width or precision is at most 65536";
const uint8_t gm_suv79odpsscph[8] = ", \342\200\246)`";
const uint8_t gm_svgje5djlutuu[25] = "</style>\012</head>\012<body>\012";
const uint8_t gm_sviu2hfr78esg[6] = "gm_fs";
const uint8_t gm_svkdb6kaja59r[7] = "gamma\012";
const uint8_t gm_svn5ml3afd65j[18] = "]) return false;\012";
const uint8_t gm_svr1kffiohqd7[11] = "more than ";
const uint8_t gm_svsv4gr4pk5aj[8] = "LaneMap";
const uint8_t gm_svu0pqir618v4[39] = "internal error: not a thread operation";
void *const gm_hd3t1u951rul_s8bq5vr[] = {(void *)gm_dt3t1u951rul_s8bq5vr_0, (void *)gm_dt3t1u951rul_s8bq5vr_1};
void *const gm_hddfeetqn95b[] = {(void *)gm_dtdfeetqn95b_0, (void *)gm_dtdfeetqn95b_1};
void *const gm_hdiro1akhbi4[] = {(void *)gm_dtiro1akhbi4_0, (void *)gm_dtiro1akhbi4_1, (void *)gm_dtiro1akhbi4_2};
void *const gm_hl6mt1g6h92o[] = {(void *)gm_f_for_body_t2f66rb};
void *const gm_hl768apdfo08[] = {(void *)gm_f_for_body_4kveanr};
void *const gm_hl8utcd5o3ns[] = {(void *)gm_f_for_body_6bf34in};
void *const gm_hl9mmiqnlj0i_sso7d0d[] = {(void *)gm_f_for_body_5cm46k3_sso7d0d};
void *const gm_hligbpsua95j[] = {(void *)gm_f_for_body_rhel1l8};
void *const gm_hlih7qr8m3nf[] = {(void *)gm_f_for_body_k1ice0u};
void *const gm_hlkh6elnidvb[] = {(void *)gm_f_for_body_7vg4st5};
void *const gm_hlrpdhe6kjfr[] = {(void *)gm_f_for_body_m8t719h};
void *const gm_hlsh56m100b0_sso7d0d[] = {(void *)gm_f_for_body_jekuls6_sso7d0d};
void *const gm_hlt1v4rb6btd[] = {(void *)gm_f_for_body_984tep0};
