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
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t p3[3]; uint32_t f3; } gm_t37c2jujtiadn;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; } gm_tm0qiisklbpmb;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; gm_b16_8 f3; } gm_t2b8bn9g6c03m;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; } gm_t2p74ki8sl4an;
_Static_assert(sizeof(gm_t37c2jujtiadn) == 16 && _Alignof(gm_t37c2jujtiadn) == 4 && offsetof(gm_t37c2jujtiadn, f0) == 0 && offsetof(gm_t37c2jujtiadn, f1) == 4 && offsetof(gm_t37c2jujtiadn, f2) == 8 && offsetof(gm_t37c2jujtiadn, f3) == 12, "layout of `(u32, u32, bool, u32)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tl874t2atnlh3 f0; uint32_t f1; } gm_t4p2m3in7evmc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tm0qiisklbpmb) == 12 && _Alignof(gm_tm0qiisklbpmb) == 4 && offsetof(gm_tm0qiisklbpmb, f0) == 0 && offsetof(gm_tm0qiisklbpmb, f1) == 4 && offsetof(gm_tm0qiisklbpmb, f2) == 8, "layout of `(u32, bool, u32)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_t2b8bn9g6c03m) == 48 && _Alignof(gm_t2b8bn9g6c03m) == 8 && offsetof(gm_t2b8bn9g6c03m, f0) == 0 && offsetof(gm_t2b8bn9g6c03m, f1) == 8 && offsetof(gm_t2b8bn9g6c03m, f2) == 24 && offsetof(gm_t2b8bn9g6c03m, f3) == 32, "layout of `(usize, string, Ty, []const u32)`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t2p74ki8sl4an) == 24 && _Alignof(gm_t2p74ki8sl4an) == 4 && offsetof(gm_t2p74ki8sl4an, f0) == 0 && offsetof(gm_t2p74ki8sl4an, f1) == 12, "layout of `(Span, Span)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4p2m3in7evmc) == 16 && _Alignof(gm_t4p2m3in7evmc) == 4 && offsetof(gm_t4p2m3in7evmc, f0) == 0 && offsetof(gm_t4p2m3in7evmc, f1) == 12, "layout of `(Span, u32)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_ctrl_offset_tk909k8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_exhausted_aeki4qe {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_n2s32h4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_r0oncnm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_10 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_11 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_12 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_13 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_14 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_15 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_16 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_17 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_18 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_19 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_20 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_21 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_22 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_23 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_24 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_25 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_26 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_27 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_28 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_29 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_3 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_30 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_31 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_32 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_33 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_34 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_35 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_36 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_37 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_38 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_39 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_40 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_41 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_42 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_43 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_44 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_45 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_46 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_47 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_48 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_49 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_50 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_51 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_52 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_53 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_54 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_55 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_56 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_57 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_58 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_59 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_60 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_61 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_62 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_63 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_64 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_65 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_66 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_67 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_68 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_69 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_7 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_70 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_71 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_72 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_73 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_74 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_75 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_76 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_77 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_78 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_79 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_80 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_81 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_82 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_free_table_r4iacrc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_raw_qa22e5v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_hash_0c6d40o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_0g8r1de {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_4r9ue8o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_66ho65k {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_7bps17u {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_8fkqo51 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_9mr9j1u {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_a3h40i4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_a8a5e8m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_bppd0ek {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_cbblgi7 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_ckite1s {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_futbl4l {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_hebjkbg {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_hj5j24t {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_jg6ebdi {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_kucc036 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_qa443hf {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_rs1hm95 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_tdeuuks {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_table_bytes_tjlmgh5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ctrl_offset_tk909k8(uint64_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_aeki4qe(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_aeki4qe_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_aeki4qe_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_r0oncnm(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_10(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_11(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_12(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_13(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_14(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_15(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_17(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_18(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_19(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_2(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_20(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_21(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_22(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_23(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_24(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_25(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_26(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_28(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_29(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_3(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_30(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_31(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_32(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_33(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_34(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_35(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_36(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_37(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_38(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_39(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_40(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_41(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_42(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_43(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_44(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_45(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_46(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_47(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_48(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_49(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_50(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_51(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_52(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_53(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_54(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_55(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_56(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_57(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_58(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_59(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_6(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_60(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_61(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_62(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_63(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_64(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_65(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_66(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_67(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_68(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_69(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_7(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_70(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_71(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_72(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_73(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_74(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_75(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_76(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_77(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_78(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_79(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_80(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_81(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_82(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_free_table_r4iacrc(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sj8os3n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_0c6d40o(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_0g8r1de(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_4r9ue8o(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_66ho65k(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_7bps17u(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_8fkqo51(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_9mr9j1u(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a3h40i4(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a8a5e8m(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_bppd0ek(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_cbblgi7(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_ckite1s(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_futbl4l(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hebjkbg(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hj5j24t(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_jg6ebdi(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_kucc036(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_rs1hm95(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_tdeuuks(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_table_bytes_tjlmgh5(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash454mmfkqbo(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash5fa9p0k4f5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash988v99hgkn(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash9opt703bs7(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashd51a3jaaa0(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashf8lvnv0fhh(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashfavatugqhv(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashi1jkm8p1sd(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashir8j0sbh1r(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashj8l93j9lm3(const uint8_t *v, uint64_t h);
uint64_t gm_hashk8j2lmau4l(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashnmk45aqqj5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashnolg5khvd7(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashqar16dk5lb(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashrdgmlnt5m2(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashrmvoa03cpj(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashsqt22rph28(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashssuf05leel(const uint8_t *v, uint64_t h);
extern const uint8_t gm_sidpdvffdra02[14];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcip69en21ht7v[];
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ctrl_offset_tk909k8(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ctrl_offset_tk909k8 F;
    uint64_t gm_l0; /* size */
    uint64_t gm_l1; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint64_t r4; bool o5 = __builtin_mul_overflow(t2, t3, &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 145, 48);
    uint64_t t6 = r4;
    uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)7ULL), &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 145, 48);
    uint64_t t9 = r7;
    uint64_t t10 = (uint64_t)~((uint64_t)7ULL);
    uint64_t t11 = (uint64_t)(t9 & t10);
    F.ret = t11;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_aeki4qe_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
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
    gm_f_exhausted_aeki4qe_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_aeki4qe_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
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
    gm_f_exhausted_aeki4qe(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_n2s32h4 F;
    void * gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_node *pn4 = gm_find(cx, 587034433);
    if (!pn4) gm_trap("no handler installed for effect `Alloc`", gm_srcip69en21ht7v, 52, 37);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_n2s32h4 F;
    void * gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_n2s32h4(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_n2s32h4 F;
    void * gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_n2s32h4_sso7d0d(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_n2s32h4 F;
    void * gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_n2s32h4_seekqe9(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_n2s32h4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_n2s32h4 F;
    void * gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_aeki4qe(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t2, t3);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fill_abmf5g5 F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* x */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    gm_l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = gm_l3;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l4;
                        gm_l5 = t12;
                        void * t13 = gm_l2;
                        uint64_t t14 = gm_l5;
                        uint8_t t15 = gm_l1;
                        GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcc24pnihhgkug, 18, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l4;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t17;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_10(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_10 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_11(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_11 F;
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
    uint64_t t6 = gm_f_key_hash_kucc036(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_12(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_12 F;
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
    uint64_t t6 = gm_f_key_hash_hebjkbg(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_13(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_13 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_14(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_14 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_16 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_17(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_17 F;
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
    uint64_t t6 = gm_f_key_hash_0g8r1de(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_18(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_18 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_19(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_19 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_2(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_2 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_20(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_20 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_21(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_21 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_22(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_22 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_23(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_23 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_24(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_24 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_25(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_25 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_26(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_26 F;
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
    uint64_t t6 = gm_f_key_hash_8fkqo51(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_27 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_28(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_28 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_29(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_29 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_3(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_3 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_30(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_30 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_31(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_31 F;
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
    uint64_t t6 = gm_f_key_hash_rs1hm95(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_32(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_32 F;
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
    uint64_t t6 = gm_f_key_hash_cbblgi7(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_33(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_33 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_34(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_34 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_35(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_35 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_36(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_36 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_37(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_37 F;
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
    uint64_t t6 = gm_f_key_hash_futbl4l(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_38(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_38 F;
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
    uint64_t t6 = gm_f_key_hash_ckite1s(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_39(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_39 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_4 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_40(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_40 F;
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
    uint64_t t6 = gm_f_key_hash_qa443hf(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_41(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_41 F;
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
    uint64_t t6 = gm_f_key_hash_0c6d40o(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_42(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_42 F;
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
    uint64_t t6 = gm_f_key_hash_66ho65k(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_43(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_43 F;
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
    uint64_t t6 = gm_f_key_hash_ckite1s(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_44(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_44 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_45(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_45 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_46(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_46 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_47(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_47 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_48(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_48 F;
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
    uint64_t t6 = gm_f_key_hash_jg6ebdi(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_49(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_49 F;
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
    uint64_t t6 = gm_f_key_hash_4r9ue8o(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_5 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_50(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_50 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_51(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_51 F;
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
    uint64_t t6 = gm_f_key_hash_tdeuuks(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_52(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_52 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_53(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_53 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_54(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_54 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_55(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_55 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_56(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_56 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_57(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_57 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_58(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_58 F;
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
    uint64_t t6 = gm_f_key_hash_hebjkbg(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_59(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_59 F;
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
    uint64_t t6 = gm_f_key_hash_hebjkbg(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_6(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_6 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_60(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_60 F;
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
    uint64_t t6 = gm_f_key_hash_4r9ue8o(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_61(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_61 F;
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
    uint64_t t6 = gm_f_key_hash_ckite1s(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_62(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_62 F;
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
    uint64_t t6 = gm_f_key_hash_9mr9j1u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_63(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_63 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_64(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_64 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_66(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_66 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_67(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_67 F;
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
    uint64_t t6 = gm_f_key_hash_futbl4l(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_68(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_68 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_69(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_69 F;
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
    uint64_t t6 = gm_f_key_hash_hebjkbg(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_7(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_7 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_70(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_70 F;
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
    uint64_t t6 = gm_f_key_hash_hebjkbg(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_71(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_71 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_72(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_72 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_73(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_73 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_74(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_74 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_75(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_75 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_76(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_76 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_77(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_77 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_78(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_78 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_79(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_79 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_80(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_80 F;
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
    uint64_t t6 = gm_f_key_hash_a3h40i4(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_81(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_81 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_82(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_82 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_9(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_9 F;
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
inline __attribute__((aligned(4))) void gm_f_free_table_r4iacrc(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_free_table_r4iacrc F;
    void * gm_l0; /* alloc */
    void * gm_l1; /* slots */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 16));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = gm_l1;
    uint64_t t8 = gm_l2;
    uint64_t t9 = gm_l4;
    uint64_t t10 = gm_f_table_bytes_tjlmgh5(t8, t9);
    uint64_t t11 = gm_l3;
    uint64_t t12 = (t11 > ((uint64_t)8ULL) ? t11 : ((uint64_t)8ULL));
    void * t13 = t4;
    gm_b0_1 t14;
    ((void (*)(void *, void *, uint64_t, uint64_t))t13)(t6, t7, t10, t12);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_0c6d40o(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_0c6d40o F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 153u);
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
    uint64_t t12 = gm_l1;
    gm_t428ue2u3hf5g t13 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)t11));
    uint64_t t14 = gm_hashfavatugqhv(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_0g8r1de(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_0g8r1de F;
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
    gm_tm0qiisklbpmb t12 = GM_LD(gm_tm0qiisklbpmb, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashd51a3jaaa0(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_4r9ue8o(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_4r9ue8o F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 145u);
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
    uint64_t t12 = gm_l1;
    gm_tiilmfd16v3fc t13 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t11));
    uint64_t t14 = gm_hashi1jkm8p1sd(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_66ho65k(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_66ho65k F;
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
    gm_t4p2m3in7evmc t12 = GM_LD(gm_t4p2m3in7evmc, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashnmk45aqqj5(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_7bps17u(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_7bps17u F;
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
    int64_t t12 = GM_LD(int64_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashsqt22rph28(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_8fkqo51(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_8fkqo51 F;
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
    gm_t913bb735pvt5 t12 = GM_LD(gm_t913bb735pvt5, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash5fa9p0k4f5(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_9mr9j1u(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_9mr9j1u F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 169u);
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
    uint64_t t12 = gm_l1;
    gm_t2b8bn9g6c03m t13 = GM_LD(gm_t2b8bn9g6c03m, ((uint8_t *)t11));
    uint64_t t14 = gm_hashj8l93j9lm3(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a3h40i4(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_a3h40i4 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 153u);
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
    uint64_t t12 = gm_l1;
    gm_t6j6smj7qoctu t13 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)t11));
    uint64_t t14 = gm_hashqar16dk5lb(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_bppd0ek(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_bppd0ek F;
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
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash6groq37ram(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_cbblgi7(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_cbblgi7 F;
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
    gm_t37c2jujtiadn t12 = GM_LD(gm_t37c2jujtiadn, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashnolg5khvd7(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_ckite1s(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_ckite1s F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 145u);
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
    uint64_t t12 = gm_l1;
    gm_tiilmfd16v3fc t13 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t11));
    uint64_t t14 = gm_hashf8lvnv0fhh(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_futbl4l(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_futbl4l F;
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
    gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash9m6mvtmgde(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hebjkbg(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_hebjkbg F;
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
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashb2nno7n67r(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_jg6ebdi(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_jg6ebdi F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 145u);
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
    uint64_t t12 = gm_l1;
    gm_t2p74ki8sl4an t13 = GM_LD(gm_t2p74ki8sl4an, ((uint8_t *)t11));
    uint64_t t14 = gm_hash9opt703bs7(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_kucc036(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_kucc036 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 177u);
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
    uint64_t t12 = gm_l1;
    gm_tlehlk3mrhb8h t13 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)t11));
    uint64_t t14 = gm_hashk8j2lmau4l(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_qa443hf F;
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash1r633cskta(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_rs1hm95(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_rs1hm95 F;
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
    gm_ttovhfee8mf28 t12 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashir8j0sbh1r(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_tdeuuks(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_tdeuuks F;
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
    gm_tn68el8d14vku t12 = GM_LD(gm_tn68el8d14vku, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashrdgmlnt5m2(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_table_bytes_tjlmgh5(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_table_bytes_tjlmgh5 F;
    uint64_t gm_l0; /* size */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint64_t t4 = gm_f_ctrl_offset_tk909k8(t2, t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = (t5 > ((uint64_t)16ULL) ? t5 : ((uint64_t)16ULL));
    uint64_t r7; bool o8 = __builtin_add_overflow(t4, t6, &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 149, 47);
    uint64_t t9 = r7;
    F.ret = t9;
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h) {
    h = gm_hashff85ac10o3(v + 0, h);
    h = gm_hash9m6mvtmgde(v + 12, h);
    return h;
}
inline uint64_t gm_hash454mmfkqbo(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    for (uint64_t i = 0; i < n; i++) h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, d + i * 4));
    return h;
}
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline uint64_t gm_hash5fa9p0k4f5(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)(int64_t)GM_LD(int64_t, v + 0));
    h = gm_mix64(h, (v + 8)[0] != 0);
    return h;
}
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    return h;
}
inline uint64_t gm_hash988v99hgkn(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_hash0iqiubfm7e(v + 8, h);
    return h;
}
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    return h;
}
inline uint64_t gm_hash9opt703bs7(const uint8_t *v, uint64_t h) {
    h = gm_hashff85ac10o3(v + 0, h);
    h = gm_hashff85ac10o3(v + 12, h);
    return h;
}
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
inline uint64_t gm_hashd51a3jaaa0(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (v + 4)[0] != 0);
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
inline uint64_t gm_hashf8lvnv0fhh(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_hashrmvoa03cpj(v + 8, h);
    return h;
}
inline uint64_t gm_hashfavatugqhv(const uint8_t *v, uint64_t h) {
    uint8_t tg = GM_LD(uint8_t, v + 0);
    if (tg == (uint8_t)0) {
        h = gm_mix64(h, 0);
        h = gm_hashssuf05leel(v + 8, h);
        return h;
    }
    if (tg == (uint8_t)1) {
        h = gm_mix64(h, 1);
        h = gm_hash988v99hgkn(v + 8, h);
        return h;
    }
    if (tg == (uint8_t)2) {
        h = gm_mix64(h, 2);
        return h;
    }
    if (tg == (uint8_t)3) {
        h = gm_mix64(h, 3);
        h = gm_hash0iqiubfm7e(v + 8, h);
        return h;
    }
    return h;
}
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
inline uint64_t gm_hashi1jkm8p1sd(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_hash0iqiubfm7e(v + 8, h);
    return h;
}
inline uint64_t gm_hashir8j0sbh1r(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint8_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    return h;
}
inline uint64_t gm_hashj8l93j9lm3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint64_t, v + 0));
    h = gm_hash0iqiubfm7e(v + 8, h);
    h = gm_hash9m6mvtmgde(v + 24, h);
    h = gm_hash454mmfkqbo(v + 32, h);
    return h;
}
inline uint64_t gm_hashnmk45aqqj5(const uint8_t *v, uint64_t h) {
    h = gm_hashff85ac10o3(v + 0, h);
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 12));
    return h;
}
inline uint64_t gm_hashnolg5khvd7(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (v + 8)[0] != 0);
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 12));
    return h;
}
inline uint64_t gm_hashqar16dk5lb(const uint8_t *v, uint64_t h) {
    h = gm_hash0iqiubfm7e(v + 0, h);
    h = gm_hash0iqiubfm7e(v + 16, h);
    return h;
}
inline uint64_t gm_hashrdgmlnt5m2(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint64_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
inline uint64_t gm_hashrmvoa03cpj(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    for (uint64_t i = 0; i < n; i++) h = gm_hash9m6mvtmgde(d + i * 4, h);
    return h;
}
inline uint64_t gm_hashsqt22rph28(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)(int64_t)GM_LD(int64_t, v));
}
inline uint64_t gm_hashssuf05leel(const uint8_t *v, uint64_t h) {
    h = gm_hash9m6mvtmgde(v + 0, h);
    h = gm_hash0iqiubfm7e(v + 8, h);
    return h;
}
extern __attribute__((aligned(4))) uint64_t gm_f_ctrl_offset_tk909k8(uint64_t a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_10(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_11(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_12(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_13(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_14(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_15(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_17(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_18(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_19(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_2(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_20(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_21(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_22(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_23(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_24(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_25(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_26(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_28(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_29(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_3(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_30(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_31(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_32(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_33(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_34(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_35(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_36(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_37(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_38(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_39(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_40(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_41(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_42(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_43(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_44(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_45(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_46(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_47(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_48(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_49(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_50(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_51(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_52(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_53(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_54(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_55(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_56(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_57(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_58(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_59(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_6(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_60(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_61(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_62(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_63(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_64(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_65(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_66(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_67(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_68(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_69(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_7(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_70(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_71(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_72(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_73(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_74(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_75(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_76(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_77(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_78(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_79(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_8(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_80(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_81(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_82(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_9(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_free_table_r4iacrc(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
extern __attribute__((aligned(4))) gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_node *pn55 = gm_find(cx, 587034433);
            if (!pn55) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 161, 67);
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn55->clauses[1])(pn55->env, pn55->hctx, pn55, t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t56 = gm_l7;
        uint64_t t57 = gm_l1;
        uint64_t t58 = gm_l5;
        uint64_t t59 = gm_f_ctrl_offset_tk909k8(t57, t58);
        uint64_t t60 = gm_l6;
        uint64_t t61 = ((uintptr_t)t60) - (uintptr_t)t59;
        gm_b16_8 t62;
        GM_ST(void *, (uint8_t *)&t62, (void *)(((uint8_t *)t56 + (uintptr_t)t59 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(t61));
        gm_l8 = t62;
        gm_b16_8 t63 = gm_l8;
        gm_f_fill_abmf5g5(t63, ((uint8_t)255ULL));
        uint64_t t64 = gm_l5;
        uint64_t x67 = t64;
        uint64_t r65 = (uint64_t)(x67 - ((uint64_t)1ULL)); bool o66 = r65 > x67;
        if (o66) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t68 = r65;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t69 = (uint64_t)(t68 / ((uint64_t)16ULL));
        gm_l9 = t69;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t70;
        {
            for (;;) {
                uint64_t t71 = gm_l11;
                uint64_t t72 = gm_l10;
                uint8_t t73 = (t71 < t72);
                if (!t73) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t74 = gm_l11;
                            gm_l12 = t74;
                            void * t75 = gm_l0;
                            void * t76 = GM_LD(void *, (((uint8_t *)t75) + 16));
                            uint64_t t77 = gm_l12;
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t76) + (uintptr_t)t77 * 1));
                            uint8_t t79 = (t78 >= ((uint8_t)128ULL));
                            if (t79) {
                                goto gm_lb3;
                            }
                            void * t80 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t81 = gm_l12;
                            uint64_t t82 = gm_l1;
                            uint64_t r83; bool o84 = __builtin_mul_overflow(t81, t82, &r83);
                            if (o84) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t85 = r83;
                            uint64_t t86 = gm_l12;
                            uint64_t r87; bool o88 = __builtin_add_overflow(t86, ((uint64_t)1ULL), &r87);
                            if (o88) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t89 = r87;
                            uint64_t t90 = gm_l1;
                            uint64_t r91; bool o92 = __builtin_mul_overflow(t89, t90, &r91);
                            if (o92) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t93 = r91;
                            uint64_t t94 = ((uintptr_t)t93) - (uintptr_t)t85;
                            gm_b16_8 t95;
                            GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t80 + (uintptr_t)t85 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
                            gm_l13 = t95;
                            void * t96 = gm_l3;
                            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t98 = gm_l0;
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)t98) + 40));
                            void * t100 = t96;
                            uint64_t t101;
                            t101 = ((uint64_t (*)(void *, uint64_t))t100)(t97, t99);
                            gm_l14 = t101;
                            uint64_t t102 = gm_l14;
                            uint64_t t103 = (uint64_t)t102;
                            uint64_t t104 = gm_l9;
                            uint64_t t105 = (uint64_t)(t103 & t104);
                            gm_l15 = t105;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t106 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t108 = gm_l15;
                                    uint64_t r109; bool o110 = __builtin_mul_overflow(t108, ((uint64_t)16ULL), &r109);
                                    if (o110) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t111 = r109;
                                    uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)16ULL), &r112);
                                    if (o113) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t114 = r112;
                                    uint64_t x117 = t114;
                                    uint64_t r115 = (uint64_t)(x117 - ((uint64_t)1ULL)); bool o116 = r115 > x117;
                                    if (o116) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t118 = r115;
                                    if ((uintptr_t)t118 >= (uintptr_t)(t107)) gm_trap_index((uintptr_t)t118, t107, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)t106) + (uintptr_t)t118 * 1));
                                    uint8_t t120 = (t119 < ((uint8_t)128ULL));
                                    if (!t120) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t121 = gm_l16;
                                        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                                        if (o123) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t124 = r122;
                                        gm_l16 = t124;
                                        uint64_t t125 = gm_l15;
                                        uint64_t t126 = gm_l16;
                                        uint64_t r127; bool o128 = __builtin_add_overflow(t125, t126, &r127);
                                        if (o128) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t129 = r127;
                                        uint64_t t130 = gm_l9;
                                        uint64_t t131 = (uint64_t)(t129 & t130);
                                        gm_l15 = t131;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t132 = gm_l15;
                            uint64_t r133; bool o134 = __builtin_mul_overflow(t132, ((uint64_t)16ULL), &r133);
                            if (o134) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t135 = r133;
                            uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)16ULL), &r136);
                            if (o137) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t138 = r136;
                            uint64_t x141 = t138;
                            uint64_t r139 = (uint64_t)(x141 - ((uint64_t)1ULL)); bool o140 = r139 > x141;
                            if (o140) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t142 = r139;
                            gm_l17 = t142;
                            uint64_t t143 = gm_l15;
                            uint64_t r144; bool o145 = __builtin_mul_overflow(t143, ((uint64_t)16ULL), &r144);
                            if (o145) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t146 = r144;
                            void * t147 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t149 = gm_l17;
                            if ((uintptr_t)t149 >= (uintptr_t)(t148)) gm_trap_index((uintptr_t)t149, t148, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t147) + (uintptr_t)t149 * 1));
                            uint8_t x153 = ((uint8_t)255ULL);
                            uint8_t r151 = (uint8_t)(x153 - t150); bool o152 = r151 > x153;
                            if (o152) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t154 = r151;
                            uint64_t t155 = (uint64_t)t154;
                            uint64_t r156; bool o157 = __builtin_add_overflow(t146, t155, &r156);
                            if (o157) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t158 = r156;
                            gm_l18 = t158;
                            void * t159 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t161 = gm_l17;
                            if ((uintptr_t)t161 >= (uintptr_t)(t160)) gm_trap_index((uintptr_t)t161, t160, gm_srcbsc23is03ttm, 180, 9);
                            void * t162 = (void *)(((uint8_t *)t159) + (uintptr_t)t161 * 1);
                            gm_l19 = t162;
                            void * t163 = gm_l19;
                            void * t164 = gm_l19;
                            uint8_t t165 = GM_LD(uint8_t, ((uint8_t *)t164));
                            uint8_t x168 = t165;
                            uint8_t r166 = (uint8_t)(x168 - ((uint8_t)1ULL)); bool o167 = r166 > x168;
                            if (o167) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t169 = r166;
                            GM_ST(uint8_t, ((uint8_t *)t163), t169);
                            void * t170 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t172 = gm_l18;
                            if ((uintptr_t)t172 >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)t172, t171, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t173 = gm_l14;
                            uint8_t t174 = gm_f_tag_qu2qu29(t173);
                            GM_ST(uint8_t, (((uint8_t *)t170) + (uintptr_t)t172 * 1), t174);
                            void * t175 = gm_l7;
                            uint64_t t176 = gm_l18;
                            uint64_t t177 = gm_l1;
                            uint64_t r178; bool o179 = __builtin_mul_overflow(t176, t177, &r178);
                            if (o179) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t180 = r178;
                            uint64_t t181 = gm_l18;
                            uint64_t r182; bool o183 = __builtin_add_overflow(t181, ((uint64_t)1ULL), &r182);
                            if (o183) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t184 = r182;
                            uint64_t t185 = gm_l1;
                            uint64_t r186; bool o187 = __builtin_mul_overflow(t184, t185, &r186);
                            if (o187) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t188 = r186;
                            uint64_t t189 = ((uintptr_t)t188) - (uintptr_t)t180;
                            gm_b16_8 t190;
                            GM_ST(void *, (uint8_t *)&t190, (void *)(((uint8_t *)t175 + (uintptr_t)t180 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(t189));
                            gm_b16_8 t191 = gm_l13;
                            gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t190) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t190)), GM_LD(void *, ((uint8_t *)&t192)), GM_LD(uintptr_t, ((uint8_t *)&t190) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t193 = gm_l11;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t194;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t195 = gm_l9;
        uint64_t r196; bool o197 = __builtin_add_overflow(t195, ((uint64_t)1ULL), &r196);
        if (o197) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t198 = r196;
        gm_l20 = t198;
        {
            {
                uint64_t t199 = gm_l21;
                uint64_t t200 = gm_l20;
                uint8_t t201 = (t199 < t200);
                if (!t201) {
                    goto gm_lb14;
                }
                uint64_t t202 = (uint64_t)((uint64_t)t200 - (uint64_t)((uint64_t)1ULL));
                uint8_t t203 = (t202 <= ((uint64_t)1152921504606846975ULL));
                if (!t203) {
                    goto gm_lb14;
                }
                uint64_t t204 = (uint64_t)((uint64_t)t202 * (uint64_t)((uint64_t)16ULL));
                uint64_t t205 = (uint64_t)((uint64_t)t204 + (uint64_t)((uint64_t)16ULL));
                uint8_t t206 = (t205 >= t204);
                if (!t206) {
                    goto gm_lb14;
                }
                uint64_t t207 = (uint64_t)((uint64_t)t199 * (uint64_t)((uint64_t)16ULL));
                uint64_t t208 = (uint64_t)((uint64_t)t207 + (uint64_t)((uint64_t)16ULL));
                uint8_t t209 = (((uint64_t)1ULL) <= t208);
                if (!t209) {
                    goto gm_lb14;
                }
                uint64_t t210 = (uint64_t)((uint64_t)t205 - (uint64_t)((uint64_t)1ULL));
                uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t212 = (t210 < t211);
                if (!t212) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t213 = gm_l21;
                    uint64_t t214 = gm_l20;
                    uint8_t t215 = (t213 < t214);
                    if (!t215) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t216 = gm_l21;
                                gm_l22 = t216;
                                uint64_t t217 = gm_l22;
                                uint64_t t218 = (uint64_t)((uint64_t)t217 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t220 = (uint64_t)((uint64_t)t219 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t220;
                                void * t221 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t223 = gm_l23;
                                uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)t221) + (uintptr_t)t223 * 1));
                                uint8_t t225 = (t224 >= ((uint8_t)128ULL));
                                if (t225) {
                                    void * t226 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t228 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t226) + (uintptr_t)t228 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t229 = gm_l21;
                    uint64_t t230 = (uint64_t)((uint64_t)t229 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t230;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t231 = gm_l21;
                uint64_t t232 = gm_l20;
                uint8_t t233 = (t231 < t232);
                if (!t233) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t234 = gm_l21;
                            gm_l22 = t234;
                            uint64_t t235 = gm_l22;
                            uint64_t r236; bool o237 = __builtin_mul_overflow(t235, ((uint64_t)16ULL), &r236);
                            if (o237) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t238 = r236;
                            uint64_t r239; bool o240 = __builtin_add_overflow(t238, ((uint64_t)16ULL), &r239);
                            if (o240) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t241 = r239;
                            uint64_t x244 = t241;
                            uint64_t r242 = (uint64_t)(x244 - ((uint64_t)1ULL)); bool o243 = r242 > x244;
                            if (o243) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t245 = r242;
                            gm_l23 = t245;
                            void * t246 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t248 = gm_l23;
                            if ((uintptr_t)t248 >= (uintptr_t)(t247)) gm_trap_index((uintptr_t)t248, t247, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t249 = GM_LD(uint8_t, (((uint8_t *)t246) + (uintptr_t)t248 * 1));
                            uint8_t t250 = (t249 >= ((uint8_t)128ULL));
                            if (t250) {
                                void * t251 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t253 = gm_l23;
                                if ((uintptr_t)t253 >= (uintptr_t)(t252)) gm_trap_index((uintptr_t)t253, t252, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t251) + (uintptr_t)t253 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t254 = gm_l21;
                uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t255;
            }
        }
gm_lb9:;
    }
    {
        void * t256 = gm_l0;
        void * t257 = gm_l7;
        uint64_t t258 = gm_l5;
        uint64_t t259 = ((uintptr_t)t258) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t260;
        GM_ST(void *, (uint8_t *)&t260, (void *)(((uint8_t *)t257 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t260 + 8, (uintptr_t)(t259));
        GM_ST(gm_b16_8, ((uint8_t *)t256), t260);
        void * t261 = gm_l0;
        void * t262 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t261) + 16), t262);
        void * t263 = gm_l0;
        void * t264 = gm_l0;
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)t264) + 24));
        GM_ST(uint64_t, (((uint8_t *)t263) + 32), t265);
        uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t267 = (t266 > ((uint64_t)0ULL));
        if (t267) {
            void * t268 = gm_l0;
            void * t269 = (void *)(((uint8_t *)t268) + 48);
            void * t270 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t271 = gm_l1;
            uint64_t t272 = gm_l2;
            uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t269, t270, t271, t272, t273);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_aeki4qe_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_aeki4qe_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_n2s32h4_sjsa68r(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_n2s32h4(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_n2s32h4_sso7d0d(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sj8os3n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_r0oncnm(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env), t52, t54);
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_n2s32h4_seekqe9(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_n2s32h4_sihmrkv(NULL, cx->hctx, cx, GM_LD(void *, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3) {
    struct gm_fr_grow_raw_qa22e5v F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* hash_slot */
    gm_b16_8 gm_l4; /* old */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* bytes */
    void * gm_l7; /* raw */
    gm_b16_8 gm_l8; /* ctrl */
    uint64_t gm_l9; /* mask */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l13; /* s */
    uint64_t gm_l14; /* h */
    uint64_t gm_l15; /* g */
    uint64_t gm_l16; /* step */
    uint64_t gm_l17; /* last */
    uint64_t gm_l18; /* j */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* g */
    uint64_t gm_l23; /* last */
    GM_STACK_CHECK(&F, 1697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l24;
    void * gm_l25;
    {
        void * t20 = gm_l0;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
        gm_l4 = t21;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        if (t23) {
            gm_l5 = ((uint64_t)8ULL);
        } else {
            void * t24 = gm_l0;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
            uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)2ULL), &r26);
            if (o27) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 40);
            uint64_t t28 = r26;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 <= t29);
            if (t30) {
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l24 = t31;
            } else {
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)2ULL), &r33);
                if (o34) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 159, 82);
                uint64_t t35 = r33;
                gm_l24 = t35;
            }
            uint64_t t36 = gm_l24;
            gm_l5 = t36;
        }
        uint64_t t37 = gm_l1;
        uint64_t t38 = gm_l5;
        uint64_t t39 = gm_f_table_bytes_tjlmgh5(t37, t38);
        gm_l6 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((((uint8_t *)t40) + 48) + 8));
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 48));
        uint64_t t45 = gm_l6;
        uint64_t t46 = gm_l2;
        uint64_t t47 = (t46 > ((uint64_t)8ULL) ? t46 : ((uint64_t)8ULL));
        void * t48 = t42;
        void * t49;
        t49 = ((void * (*)(void *, uint64_t, uint64_t))t48)(t44, t45, t47);
        gm_l25 = t49;
        uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l25)) != 0);
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l25));
            gm_l7 = t51;
        } else {
            uint64_t t52 = gm_l6;
            uint64_t t53 = gm_l2;
            uint64_t t54 = (t53 > ((uint64_t)8ULL) ? t53 : ((uint64_t)8ULL));
            gm_f_exhausted_aeki4qe(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t55 = gm_l7;
        uint64_t t56 = gm_l1;
        uint64_t t57 = gm_l5;
        uint64_t t58 = gm_f_ctrl_offset_tk909k8(t56, t57);
        uint64_t t59 = gm_l6;
        uint64_t t60 = ((uintptr_t)t59) - (uintptr_t)t58;
        gm_b16_8 t61;
        GM_ST(void *, (uint8_t *)&t61, (void *)(((uint8_t *)t55 + (uintptr_t)t58 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(t60));
        gm_l8 = t61;
        gm_b16_8 t62 = gm_l8;
        gm_f_fill_abmf5g5(t62, ((uint8_t)255ULL));
        uint64_t t63 = gm_l5;
        uint64_t x66 = t63;
        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
        if (o65) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 164, 14);
        uint64_t t67 = r64;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 164, 13);
        uint64_t t68 = (uint64_t)(t67 / ((uint64_t)16ULL));
        gm_l9 = t68;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l10 = t69;
        {
            for (;;) {
                uint64_t t70 = gm_l11;
                uint64_t t71 = gm_l10;
                uint8_t t72 = (t70 < t71);
                if (!t72) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t73 = gm_l11;
                            gm_l12 = t73;
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 16));
                            uint64_t t76 = gm_l12;
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)t76 * 1));
                            uint8_t t78 = (t77 >= ((uint8_t)128ULL));
                            if (t78) {
                                goto gm_lb3;
                            }
                            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t80 = gm_l12;
                            uint64_t t81 = gm_l1;
                            uint64_t r82; bool o83 = __builtin_mul_overflow(t80, t81, &r82);
                            if (o83) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 22);
                            uint64_t t84 = r82;
                            uint64_t t85 = gm_l12;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            if (o87) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 167, 33);
                            uint64_t t88 = r86;
                            uint64_t t89 = gm_l1;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 167, 32);
                            uint64_t t92 = r90;
                            uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)t84;
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t79 + (uintptr_t)t84 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                            gm_l13 = t94;
                            void * t95 = gm_l3;
                            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l13));
                            void * t97 = gm_l0;
                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 40));
                            void * t99 = t95;
                            uint64_t t100;
                            t100 = ((uint64_t (*)(void *, uint64_t))t99)(t96, t98);
                            gm_l14 = t100;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)t101;
                            uint64_t t103 = gm_l9;
                            uint64_t t104 = (uint64_t)(t102 & t103);
                            gm_l15 = t104;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t107 = gm_l15;
                                    uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)16ULL), &r108);
                                    if (o109) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t110 = r108;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)16ULL), &r111);
                                    if (o112) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t113 = r111;
                                    uint64_t x116 = t113;
                                    uint64_t r114 = (uint64_t)(x116 - ((uint64_t)1ULL)); bool o115 = r114 > x116;
                                    if (o115) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 174, 20);
                                    uint64_t t117 = r114;
                                    if ((uintptr_t)t117 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t117, t106, gm_srcbsc23is03ttm, 174, 15);
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t117 * 1));
                                    uint8_t t119 = (t118 < ((uint8_t)128ULL));
                                    if (!t119) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t120 = gm_l16;
                                        uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
                                        if (o122) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 175, 13);
                                        uint64_t t123 = r121;
                                        gm_l16 = t123;
                                        uint64_t t124 = gm_l15;
                                        uint64_t t125 = gm_l16;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t124, t125, &r126);
                                        if (o127) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 176, 18);
                                        uint64_t t128 = r126;
                                        uint64_t t129 = gm_l9;
                                        uint64_t t130 = (uint64_t)(t128 & t129);
                                        gm_l15 = t130;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            uint64_t t131 = gm_l15;
                            uint64_t r132; bool o133 = __builtin_mul_overflow(t131, ((uint64_t)16ULL), &r132);
                            if (o133) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t134 = r132;
                            uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)16ULL), &r135);
                            if (o136) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t137 = r135;
                            uint64_t x140 = t137;
                            uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                            if (o139) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 178, 17);
                            uint64_t t141 = r138;
                            gm_l17 = t141;
                            uint64_t t142 = gm_l15;
                            uint64_t r143; bool o144 = __builtin_mul_overflow(t142, ((uint64_t)16ULL), &r143);
                            if (o144) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t145 = r143;
                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t148 = gm_l17;
                            if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbsc23is03ttm, 179, 40);
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t146) + (uintptr_t)t148 * 1));
                            uint8_t x152 = ((uint8_t)255ULL);
                            uint8_t r150 = (uint8_t)(x152 - t149); bool o151 = r150 > x152;
                            if (o151) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 179, 32);
                            uint8_t t153 = r150;
                            uint64_t t154 = (uint64_t)t153;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t145, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 179, 14);
                            uint64_t t157 = r155;
                            gm_l18 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t160 = gm_l17;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srcbsc23is03ttm, 180, 9);
                            void * t161 = (void *)(((uint8_t *)t158) + (uintptr_t)t160 * 1);
                            gm_l19 = t161;
                            void * t162 = gm_l19;
                            void * t163 = gm_l19;
                            uint8_t t164 = GM_LD(uint8_t, ((uint8_t *)t163));
                            uint8_t x167 = t164;
                            uint8_t r165 = (uint8_t)(x167 - ((uint8_t)1ULL)); bool o166 = r165 > x167;
                            if (o166) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 180, 9);
                            uint8_t t168 = r165;
                            GM_ST(uint8_t, ((uint8_t *)t162), t168);
                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t171 = gm_l18;
                            if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbsc23is03ttm, 181, 9);
                            uint64_t t172 = gm_l14;
                            uint8_t t173 = gm_f_tag_qu2qu29(t172);
                            GM_ST(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1), t173);
                            void * t174 = gm_l7;
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l1;
                            uint64_t r177; bool o178 = __builtin_mul_overflow(t175, t176, &r177);
                            if (o178) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 25);
                            uint64_t t179 = r177;
                            uint64_t t180 = gm_l18;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            if (o182) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 182, 36);
                            uint64_t t183 = r181;
                            uint64_t t184 = gm_l1;
                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                            if (o186) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 182, 35);
                            uint64_t t187 = r185;
                            uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)t179;
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t174 + (uintptr_t)t179 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                            gm_b16_8 t190 = gm_l13;
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                            if (GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t189)), GM_LD(void *, ((uint8_t *)&t191)), GM_LD(uintptr_t, ((uint8_t *)&t189) + 8) * 1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 165, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t192 = gm_l11;
                uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t193;
            }
        }
gm_lb1:;
    }
    {
        gm_l21 = ((uint64_t)0ULL);
        uint64_t t194 = gm_l9;
        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
        if (o196) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 184, 17);
        uint64_t t197 = r195;
        gm_l20 = t197;
        {
            {
                uint64_t t198 = gm_l21;
                uint64_t t199 = gm_l20;
                uint8_t t200 = (t198 < t199);
                if (!t200) {
                    goto gm_lb14;
                }
                uint64_t t201 = (uint64_t)((uint64_t)t199 - (uint64_t)((uint64_t)1ULL));
                uint8_t t202 = (t201 <= ((uint64_t)1152921504606846975ULL));
                if (!t202) {
                    goto gm_lb14;
                }
                uint64_t t203 = (uint64_t)((uint64_t)t201 * (uint64_t)((uint64_t)16ULL));
                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)16ULL));
                uint8_t t205 = (t204 >= t203);
                if (!t205) {
                    goto gm_lb14;
                }
                uint64_t t206 = (uint64_t)((uint64_t)t198 * (uint64_t)((uint64_t)16ULL));
                uint64_t t207 = (uint64_t)((uint64_t)t206 + (uint64_t)((uint64_t)16ULL));
                uint8_t t208 = (((uint64_t)1ULL) <= t207);
                if (!t208) {
                    goto gm_lb14;
                }
                uint64_t t209 = (uint64_t)((uint64_t)t204 - (uint64_t)((uint64_t)1ULL));
                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb14;
                }
                for (;;) {
                    uint64_t t212 = gm_l21;
                    uint64_t t213 = gm_l20;
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                uint64_t t215 = gm_l21;
                                gm_l22 = t215;
                                uint64_t t216 = gm_l22;
                                uint64_t t217 = (uint64_t)((uint64_t)t216 * (uint64_t)((uint64_t)16ULL));
                                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)16ULL));
                                uint64_t t219 = (uint64_t)((uint64_t)t218 - (uint64_t)((uint64_t)1ULL));
                                gm_l23 = t219;
                                void * t220 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t222 = gm_l23;
                                uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t220) + (uintptr_t)t222 * 1));
                                uint8_t t224 = (t223 >= ((uint8_t)128ULL));
                                if (t224) {
                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t227 = gm_l23;
                                    GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), ((uint8_t)255ULL));
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t228 = gm_l21;
                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                    gm_l21 = t229;
                }
            }
gm_lb14:;
            for (;;) {
                uint64_t t230 = gm_l21;
                uint64_t t231 = gm_l20;
                uint8_t t232 = (t230 < t231);
                if (!t232) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t233 = gm_l21;
                            gm_l22 = t233;
                            uint64_t t234 = gm_l22;
                            uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                            if (o236) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t237 = r235;
                            uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)16ULL), &r238);
                            if (o239) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t240 = r238;
                            uint64_t x243 = t240;
                            uint64_t r241 = (uint64_t)(x243 - ((uint64_t)1ULL)); bool o242 = r241 > x243;
                            if (o242) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 185, 17);
                            uint64_t t244 = r241;
                            gm_l23 = t244;
                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t247 = gm_l23;
                            if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_srcbsc23is03ttm, 186, 12);
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                            uint8_t t249 = (t248 >= ((uint8_t)128ULL));
                            if (t249) {
                                void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t252 = gm_l23;
                                if ((uintptr_t)t252 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t252, t251, gm_srcbsc23is03ttm, 186, 33);
                                GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t252 * 1), ((uint8_t)255ULL));
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 184, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t253 = gm_l21;
                uint64_t t254 = (uint64_t)((uint64_t)t253 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t254;
            }
        }
gm_lb9:;
    }
    {
        void * t255 = gm_l0;
        void * t256 = gm_l7;
        uint64_t t257 = gm_l5;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        GM_ST(gm_b16_8, ((uint8_t *)t255), t259);
        void * t260 = gm_l0;
        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(void *, (((uint8_t *)t260) + 16), t261);
        void * t262 = gm_l0;
        void * t263 = gm_l0;
        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t263) + 24));
        GM_ST(uint64_t, (((uint8_t *)t262) + 32), t264);
        uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t266 = (t265 > ((uint64_t)0ULL));
        if (t266) {
            void * t267 = gm_l0;
            void * t268 = (void *)(((uint8_t *)t267) + 48);
            void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t270 = gm_l1;
            uint64_t t271 = gm_l2;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_f_free_table_r4iacrc(t268, t269, t270, t271, t272);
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
extern __attribute__((aligned(4))) uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
extern __attribute__((aligned(4))) uint64_t gm_f_table_bytes_tjlmgh5(uint64_t a0, uint64_t a1);
extern __attribute__((aligned(4))) uint8_t gm_f_tag_qu2qu29(uint64_t a0);
extern __attribute__((aligned(4))) uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
