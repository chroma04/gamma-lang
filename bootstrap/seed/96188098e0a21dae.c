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
typedef struct { const void *f0; const void *f1; const void *f2; uint8_t f3[8]; } gm_cjlj93gp0or_t;
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_ta24rd13gupia;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint64_t a[1]; } gm_ti32ikugr0asu;
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
typedef struct gm_cssufuop7ld70p { gm_cs6mnftt383dnt f0; } gm_cssufuop7ld70p;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta24rd13gupia) == 32 && _Alignof(gm_ta24rd13gupia) == 16 && offsetof(gm_ta24rd13gupia, f0) == 0 && offsetof(gm_ta24rd13gupia, f1) == 16, "layout of `?i128`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_ti32ikugr0asu) == 8 && _Alignof(gm_ti32ikugr0asu) == 8 && offsetof(gm_ti32ikugr0asu, a) == 0, "layout of `[1]u64`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_cssufuop7ld70p) == 16 && _Alignof(gm_cssufuop7ld70p) == 8 && offsetof(gm_cssufuop7ld70p, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
struct gm_fr_abs_4us7vu2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_add_rukn8ev {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_add_signed_3mg04mr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_allocator_2ivv0j1 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_bit_and_ebcbkcq {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_bit_len_d9k8v6t {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint64_t ret;
};
struct gm_fr_bit_or_5u47fhg {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_bit_xor_t2src6o {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_bitwise_9qoc7d8 {
    gm_frame h;
    gm_tbci5ospk5nnn l2; /* b */
    gm_b0_1 ret;
};
struct gm_fr_clear_1tf0nio {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clone_miu4phj {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_current_g7df66e {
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
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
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
struct gm_fr_equal_78mfdqc {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
};
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_from_i128_h0hht4t {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* z */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u128_pgnduj3 {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* z */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_6b0rbab {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_is_even_4v1r7i5 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_zero_clc4rna {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_ldexp_tq378pd {
    gm_frame h;
    double ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_low128_j3ssqrq {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_mag_add_aj3v12j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_mag_cmp_4n5ua3o {
    gm_frame h;
    int32_t ret;
};
struct gm_fr_mag_rsub_rboks71 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_mag_sub_j2e5fv9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_neg_qphmfdv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_norm_2c73j8u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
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
struct gm_fr_set_i64_4ofi55c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_ikc6iap {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_set_magnitude_5v6iov4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shl_c49pt9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shr_n0ul07t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sign_ifheigi {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    int32_t ret;
};
struct gm_fr_sub_njblicf {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_to_f64_8igh421 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_b16_8 l6; /* l */
    double ret;
};
struct gm_fr_to_i128_4k46qfq {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_ta24rd13gupia ret;
};
struct gm_fr_to_i64_hbv6udc {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t913bb735pvt5 ret;
};
struct gm_fr_to_u128_6mpj0l5 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_to_u64_r5ea3is {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_trapping_6oah7tu {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_truncate_ab8ltaf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_word_om88he3 {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_wrap_u128_tai5qlf {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    unsigned __int128 ret;
};
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_2ivv0j1(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_and_ebcbkcq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_and_ebcbkcq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_xor_t2src6o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_xor_t2src6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_bitwise_9qoc7d8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_bitwise_9qoc7d8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_clear_1tf0nio(void * a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_o6n418e(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) void gm_f_empty_req518t(void *gm_out, gm_cs6mnftt383dnt a0);
__attribute__((aligned(4))) gm_trqfvmjtt4sij gm_f_empty_req518t_c(gm_cs6mnftt383dnt a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_4v1r7i5(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_even_4v1r7i5_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) double gm_f_ldexp_tq378pd(double a0, int32_t a1);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sj8os3n(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_low128_j3ssqrq_c(gm_tbci5ospk5nnn a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_sub_j2e5fv9(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) void gm_f_replace_kn0tjf9(void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_replace_kn0tjf9_c(void * a0, gm_trqfvmjtt4sij a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) double gm_f_scalbn_tqfrgab(double a0, int32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0);
__attribute__((aligned(4))) int32_t gm_f_sign_ifheigi_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) double gm_f_to_f64_8igh421(const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_8igh421_c(gm_tbci5ospk5nnn a0);
__attribute__((aligned(4))) void gm_f_to_i128_4k46qfq(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_ta24rd13gupia gm_f_to_i128_4k46qfq_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_hbv6udc(const void * a0);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_hbv6udc_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_to_u128_6mpj0l5_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0);
inline __attribute__((aligned(4))) void gm_f_truncate_ab8ltaf(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_word_om88he3(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf_c(gm_tbci5ospk5nnn a0);
extern const gm_cjlj93gp0or_t gm_cjlj93gp0or[1] __attribute__((aligned(8)));
extern void *const gm_hd3vv13rje3f[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_abs_4us7vu2 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t2), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_s3ehn79((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_sbtb0nb((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_seekqe9((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_sihmrkv((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_sjsa68r((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_srql3mo((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_and_ebcbkcq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_and_ebcbkcq F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)0ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_and_ebcbkcq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_and_ebcbkcq F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)0ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8_sso7d0d((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_or_5u47fhg F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_or_5u47fhg F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8_sso7d0d((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_xor_t2src6o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_xor_t2src6o F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)2ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_xor_t2src6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_xor_t2src6o F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)2ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8_sso7d0d((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_current_g7df66e F;
    void * gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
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
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_current_g7df66e F;
    void * gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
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
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_current_g7df66e F;
    void * gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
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
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_current_g7df66e F;
    void * gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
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
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_g7df66e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_current_g7df66e F;
    void * gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_sbtb0nb((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_seekqe9((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_sihmrkv((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_sjsa68r((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_srql3mo((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_s3ehn79((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_s3ehn79((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_s8bq5vr((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_s8bq5vr((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sbtb0nb((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sbtb0nb((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_seekqe9((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_seekqe9((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sihmrkv((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sihmrkv((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sjsa68r((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sjsa68r((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_srql3mo((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_srql3mo((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_s3ehn79((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_s8bq5vr((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sbtb0nb((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_seekqe9((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sihmrkv((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sjsa68r((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_srql3mo((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_4v1r7i5(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_even_4v1r7i5 F;
    GM_STACK_CHECK_SHALLOW(&F, 46u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l1;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        void * t4 = GM_LD(void *, (((uint8_t *)a0) + 8));
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t5, gm_srcoov8ipalkii5, 159, 58);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + (uintptr_t)((uint64_t)0ULL) * 8));
        uint64_t t7 = (uint64_t)(t6 & ((uint64_t)1ULL));
        uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
        gm_l1 = t8;
    }
    uint8_t t9 = gm_l1;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_clc4rna F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_ldexp_tq378pd(double a0, int32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ldexp_tq378pd F;
    double gm_l0; /* x */
    int32_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    double t2 = gm_l0;
    int32_t t3 = gm_l1;
    double t4 = gm_f_scalbn_tqfrgab(t2, t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_pi1jlgk_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_g7df66e_sjsa68r(NULL, cx->hctx, cx, GM_LD(void *, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_g7df66e(NULL, cx->hctx, cx, GM_LD(void *, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_g7df66e_sso7d0d(NULL, cx->hctx, cx, GM_LD(void *, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_g7df66e_seekqe9(NULL, cx->hctx, cx, GM_LD(void *, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_g7df66e_sihmrkv(NULL, cx->hctx, cx, GM_LD(void *, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_neg_qphmfdv F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)t3));
    uint8_t t5 = (uint8_t)!t4;
    GM_ST(uint8_t, ((uint8_t *)t2), t5);
    void * t6 = gm_l0;
    gm_f_norm_2c73j8u(t6);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sbtb0nb((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_seekqe9((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sihmrkv((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sjsa68r((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_srql3mo((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_sbtb0nb((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_seekqe9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_sihmrkv((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_sjsa68r((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_srql3mo((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sbtb0nb((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_seekqe9((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sihmrkv((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sjsa68r((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_srql3mo((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_sbtb0nb((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_seekqe9((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_sihmrkv((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_sjsa68r((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
    gm_b0_1 t17 = gm_f_regrow_hvk9f35_srql3mo((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1) {
    struct gm_fr_set_i64_4ofi55c F;
    void * gm_l0; /* z */
    int64_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t3, ((uint64_t)2ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    int64_t t6 = gm_l1;
    uint64_t t7 = (t6 > ((int64_t)0LL) ? (uint64_t)t6 - (uint64_t)((int64_t)0LL) : (uint64_t)((int64_t)0LL) - (uint64_t)t6);
    unsigned __int128 t8 = (unsigned __int128)t7;
    gm_b0_1 t9 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    int64_t t11 = gm_l1;
    uint8_t t12 = (t11 < ((int64_t)0LL));
    GM_ST(uint8_t, ((uint8_t *)t10), t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1) {
    struct gm_fr_set_i64_4ofi55c F;
    void * gm_l0; /* z */
    int64_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t3, ((uint64_t)2ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    int64_t t6 = gm_l1;
    uint64_t t7 = (t6 > ((int64_t)0LL) ? (uint64_t)t6 - (uint64_t)((int64_t)0LL) : (uint64_t)((int64_t)0LL) - (uint64_t)t6);
    unsigned __int128 t8 = (unsigned __int128)t7;
    gm_b0_1 t9 = gm_f_set_magnitude_5v6iov4_s3ehn79((void *)NULL, cx, NULL, t5, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    int64_t t11 = gm_l1;
    uint8_t t12 = (t11 < ((int64_t)0LL));
    GM_ST(uint8_t, ((uint8_t *)t10), t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1) {
    struct gm_fr_set_i64_4ofi55c F;
    void * gm_l0; /* z */
    int64_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)2ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    int64_t t6 = gm_l1;
    uint64_t t7 = (t6 > ((int64_t)0LL) ? (uint64_t)t6 - (uint64_t)((int64_t)0LL) : (uint64_t)((int64_t)0LL) - (uint64_t)t6);
    unsigned __int128 t8 = (unsigned __int128)t7;
    gm_b0_1 t9 = gm_f_set_magnitude_5v6iov4_s8bq5vr((void *)NULL, cx, NULL, t5, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    int64_t t11 = gm_l1;
    uint8_t t12 = (t11 < ((int64_t)0LL));
    GM_ST(uint8_t, ((uint8_t *)t10), t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1) {
    struct gm_fr_set_i64_4ofi55c F;
    void * gm_l0; /* z */
    int64_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)2ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    int64_t t6 = gm_l1;
    uint64_t t7 = (t6 > ((int64_t)0LL) ? (uint64_t)t6 - (uint64_t)((int64_t)0LL) : (uint64_t)((int64_t)0LL) - (uint64_t)t6);
    unsigned __int128 t8 = (unsigned __int128)t7;
    gm_b0_1 t9 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    int64_t t11 = gm_l1;
    uint8_t t12 = (t11 < ((int64_t)0LL));
    GM_ST(uint8_t, ((uint8_t *)t10), t12);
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
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sign_ifheigi F;
    GM_STACK_CHECK_SHALLOW(&F, 26u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l1;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = ((int32_t)0LL);
        goto gm_fret;
    }
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t4) {
        gm_l1 = ((int32_t)-1LL);
    } else {
        gm_l1 = ((int32_t)1LL);
    }
    int32_t t5 = gm_l1;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_s8bq5vr((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sbtb0nb((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_seekqe9((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sihmrkv((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sjsa68r((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_srql3mo((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_hbv6udc(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i64_hbv6udc F;
    __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ta24rd13gupia gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_i128_4k46qfq((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        __int128 t4 = GM_LD(__int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_t913bb735pvt5 t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    __int128 t6 = gm_l1;
    gm_t913bb735pvt5 t7;
    int64_t t8 = (int64_t)t6;
    gm_t913bb735pvt5 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(int64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_t913bb735pvt5 t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((__int128)(t6) >= ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 9223372036854775808ULL)) && ((__int128)(t6) < 0 || (unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 9223372036854775807ULL))) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u128_6mpj0l5 F;
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t2) {
        memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_low128_j3ssqrq((void *)&(*(gm_t9p38b040grms *)gm_out), &t3);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_r5ea3is F;
    unsigned __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_u128_6mpj0l5((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    unsigned __int128 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7;
    uint64_t t8 = (uint64_t)t6;
    gm_tf5srh4mp4b3i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_tf5srh4mp4b3i t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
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
inline __attribute__((aligned(4))) unsigned __int128 gm_f_word_om88he3(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_word_om88he3 F;
    uint64_t gm_l0; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 gm_l1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_to_f64_8igh421 *)((&F.h)->up))->l6) + 8));
    uint8_t t4 = (t2 < t3);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_to_f64_8igh421 *)((&F.h)->up))->l6));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_to_f64_8igh421 *)((&F.h)->up))->l6) + 8));
        uint64_t t7 = gm_l0;
        if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcoov8ipalkii5, 259, 62);
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t5) + (uintptr_t)t7 * 8));
        unsigned __int128 t9 = (unsigned __int128)t8;
        gm_l1 = t9;
    } else {
        gm_l1 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    }
    unsigned __int128 t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_s3ehn79((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_s3ehn79((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_s3ehn79((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_s8bq5vr((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_s8bq5vr((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_s8bq5vr((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_sbtb0nb((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_sbtb0nb((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_sbtb0nb((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_seekqe9((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_seekqe9((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_seekqe9((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_sihmrkv((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_sihmrkv((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_sihmrkv((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_sjsa68r((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_sjsa68r((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_sjsa68r((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_srql3mo((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_srql3mo((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_srql3mo((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_add_signed_3mg04mr F;
    void * gm_l0; /* z */
    uint8_t gm_l1; /* negative */
    gm_b16_8 gm_l2; /* b */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint8_t t7 = ((t4 == t6));
    if (t7) {
        uint8_t t8 = gm_l1;
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            gm_b0_1 t13 = gm_f_shl_c49pt9m_sso7d0d((void *)NULL, cx, NULL, t12, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_f_clear_1tf0nio(t15);
        void * t16 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t16), ((uint8_t)0));
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)t17));
    uint8_t t19 = gm_l1;
    uint8_t t20 = ((t18 == t19));
    if (t20) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l2;
        gm_b0_1 t27 = gm_f_mag_add_aj3v12j_sso7d0d((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        uint8_t t29 = gm_l1;
        GM_ST(uint8_t, ((uint8_t *)t28), t29);
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
        gm_b16_8 t33 = gm_l2;
        int32_t t34 = gm_f_mag_cmp_4n5ua3o(t32, t33);
        uint8_t t35 = (t34 >= ((int32_t)0LL));
        if (t35) {
            void * t36 = gm_l0;
            gm_b16_8 t37 = gm_l2;
            gm_f_mag_sub_j2e5fv9(t36, t37);
        } else {
            void * t38 = gm_l0;
            gm_b16_8 t39 = gm_l2;
            gm_b0_1 t40 = gm_f_mag_rsub_rboks71_sso7d0d((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t41 = gm_l0;
            uint8_t t42 = gm_l1;
            GM_ST(uint8_t, ((uint8_t *)t41), t42);
        }
    }
    void * t43 = gm_l0;
    gm_f_norm_2c73j8u(t43);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_bit_and_ebcbkcq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_bit_and_ebcbkcq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bit_len_d9k8v6t F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    gm_l1 = t2;
    uint64_t t3 = gm_l1;
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    uint64_t t5 = gm_l1;
    uint64_t r6; bool o7 = __builtin_mul_overflow(t5, ((uint64_t)64ULL), &r6);
    if (o7) gm_trap("integer overflow in `*`", gm_srcoov8ipalkii5, 195, 5);
    uint64_t t8 = r6;
    void * t9 = GM_LD(void *, (((uint8_t *)a0) + 8));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint64_t t11 = gm_l1;
    uint64_t x14 = t11;
    uint64_t r12 = (uint64_t)(x14 - ((uint64_t)1ULL)); bool o13 = r12 > x14;
    if (o13) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 195, 33);
    uint64_t t15 = r12;
    if ((uintptr_t)t15 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t15, t10, gm_srcoov8ipalkii5, 195, 25);
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t9) + (uintptr_t)t15 * 8));
    uint32_t t17 = (uint32_t)gm_clz(((unsigned __int128)(uint64_t)(t16) & (((unsigned __int128)1 << 64) - 1)), 64);
    uint64_t t18 = (uint64_t)t17;
    uint64_t x21 = t8;
    uint64_t r19 = (uint64_t)(x21 - t18); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 195, 5);
    uint64_t t22 = r19;
    F.ret = t22;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t_c(gm_tbci5ospk5nnn a0) { return gm_f_bit_len_d9k8v6t(&a0); }
extern __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_bit_xor_t2src6o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_bit_xor_t2src6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_bitwise_9qoc7d8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2) {
    struct gm_fr_bitwise_9qoc7d8 F;
    void * gm_l0; /* z */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    uint8_t gm_l3; /* zn */
    uint8_t gm_l4; /* bn */
    uint8_t gm_l5; /* negative */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l7; /* l */
    gm_b16_8 gm_l8; /* bl */
    unsigned __int128 gm_l9; /* zc */
    unsigned __int128 gm_l10; /* bc */
    unsigned __int128 gm_l11; /* rc */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint64_t gm_l15; /* x */
    unsigned __int128 gm_l16; /* t */
    uint64_t gm_l17; /* y */
    unsigned __int128 gm_l18; /* t */
    uint64_t gm_l19; /* r */
    unsigned __int128 gm_l20; /* t */
    GM_STACK_CHECK(&F, 1719u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l21;
    uint8_t gm_l22;
    {
        {
            {
                void * t29 = GM_LD(void *, (((uint8_t *)a2) + 8));
                void * t30 = gm_l0;
                void * t31 = GM_LD(void *, (((uint8_t *)t30) + 8));
                uint8_t t32 = ((t29 == t31));
                if (!t32) {
                    goto gm_lb2;
                }
                uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
                void * t34 = gm_l0;
                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
                uint8_t t36 = ((t33 == t35));
                if (!t36) {
                    goto gm_lb2;
                }
                gm_t9qkh0rsooc8d t37 = gm_l1;
                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                uint8_t t39 = (uint8_t)((t38 == ((uint8_t)2ULL)));
                gm_t9qkh0rsooc8d t40;
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)2ULL));
                if (t39) {
                    void * t41 = gm_l0;
                    void * t42 = (void *)(((uint8_t *)t41) + 8);
                    gm_f_clear_1tf0nio(t42);
                    void * t43 = gm_l0;
                    GM_ST(uint8_t, ((uint8_t *)t43), ((uint8_t)0));
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t44 = gm_l0;
        uint8_t t45 = GM_LD(uint8_t, ((uint8_t *)t44));
        gm_l3 = t45;
        uint8_t t46 = GM_LD(uint8_t, ((uint8_t *)a2));
        gm_l4 = t46;
        {
            {
                uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                uint8_t t49 = gm_l3;
                if (t49) {
                    uint8_t t50 = gm_l4;
                    gm_l21 = t50;
                } else {
                    gm_l21 = ((uint8_t)0);
                }
                uint8_t t51 = gm_l21;
                gm_l5 = t51;
                goto gm_lb3;
            }
gm_lb4:;
            {
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
                if (!t53) {
                    goto gm_lb5;
                }
                uint8_t t54 = gm_l3;
                if (t54) {
                    gm_l22 = ((uint8_t)1);
                } else {
                    uint8_t t55 = gm_l4;
                    gm_l22 = t55;
                }
                uint8_t t56 = gm_l22;
                gm_l5 = t56;
                goto gm_lb3;
            }
gm_lb5:;
            {
                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)2ULL));
                if (!t58) {
                    goto gm_lb6;
                }
                uint8_t t59 = gm_l3;
                uint8_t t60 = gm_l4;
                uint8_t t61 = (!(t59 == t60));
                gm_l5 = t61;
                goto gm_lb3;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 466, 17);
        }
gm_lb3:;
        void * t62 = gm_l0;
        uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t62) + 8) + 8));
        uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
        uint64_t t65 = (t63 > t64 ? t63 : t64);
        uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
        if (o67) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 472, 10);
        uint64_t t68 = r66;
        gm_l6 = t68;
    }
    {
        void * t69 = gm_l0;
        void * t70 = (void *)(((uint8_t *)t69) + 8);
        uint64_t t71 = gm_l6;
        void * t72 = gm_l0;
        uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t72) + 8) + 8));
        uint64_t x76 = t71;
        uint64_t r74 = (uint64_t)(x76 - t73); bool o75 = r74 > x76;
        if (o75) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 473, 21);
        uint64_t t77 = r74;
        gm_b0_1 t78 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t70, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            for (;;) {
                void * t79 = gm_l0;
                uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t79) + 8) + 8));
                uint64_t t81 = gm_l6;
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb7;
                }
                {
                    void * t83 = gm_l0;
                    void * t84 = (void *)(((uint8_t *)t83) + 8);
                    gm_b0_1 t85 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t84, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb9:;
            }
        }
gm_lb7:;
        void * t86 = gm_l0;
        gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)t86) + 8));
        gm_l7 = t87;
        gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 8));
        gm_l8 = t88;
        gm_l9 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        gm_l10 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        gm_l11 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t89 = gm_l6;
        gm_l12 = t89;
        {
            {
                uint64_t t90 = gm_l13;
                uint64_t t91 = gm_l12;
                uint8_t t92 = (t90 < t91);
                if (!t92) {
                    goto gm_lb19;
                }
                uint64_t t93 = (uint64_t)((uint64_t)t91 - (uint64_t)((uint64_t)1ULL));
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t95 = (t93 < t94);
                if (!t95) {
                    goto gm_lb19;
                }
                for (;;) {
                    uint64_t t96 = gm_l13;
                    uint64_t t97 = gm_l12;
                    uint8_t t98 = (t96 < t97);
                    if (!t98) {
                        goto gm_lb10;
                    }
                    {
                        {
                            {
                                uint64_t t99 = gm_l13;
                                gm_l14 = t99;
                                void * t100 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t102 = gm_l14;
                                uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t100) + (uintptr_t)t102 * 8));
                                gm_l15 = t103;
                                uint8_t t104 = gm_l3;
                                if (t104) {
                                    uint64_t t105 = gm_l15;
                                    uint64_t t106 = (uint64_t)~t105;
                                    unsigned __int128 t107 = (unsigned __int128)t106;
                                    unsigned __int128 t108 = gm_l9;
                                    unsigned __int128 r109; bool o110 = __builtin_add_overflow(t107, t108, &r109);
                                    if (o110) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 483, 18);
                                    unsigned __int128 t111 = r109;
                                    gm_l16 = t111;
                                    unsigned __int128 t112 = gm_l16;
                                    uint64_t t113 = (uint64_t)t112;
                                    gm_l15 = t113;
                                    unsigned __int128 t114 = gm_l16;
                                    unsigned __int128 n115 = (unsigned __int128)((uint64_t)64ULL);
                                    if (n115 >= 128) gm_trap_shift((uint64_t)n115, "u128", gm_srcoov8ipalkii5, 485, 18);
                                    unsigned __int128 t116 = (unsigned __int128)(t114 >> (int)n115);
                                    gm_l9 = t116;
                                }
                                uint64_t t117 = gm_l14;
                                uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t119 = (t117 < t118);
                                if (t119) {
                                    void * t120 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t122 = gm_l14;
                                    uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)t120) + (uintptr_t)t122 * 8));
                                    gm_l17 = t123;
                                } else {
                                    gm_l17 = ((uint64_t)0ULL);
                                }
                                uint8_t t124 = gm_l4;
                                if (t124) {
                                    uint64_t t125 = gm_l17;
                                    uint64_t t126 = (uint64_t)~t125;
                                    unsigned __int128 t127 = (unsigned __int128)t126;
                                    unsigned __int128 t128 = gm_l10;
                                    unsigned __int128 r129; bool o130 = __builtin_add_overflow(t127, t128, &r129);
                                    if (o130) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 489, 18);
                                    unsigned __int128 t131 = r129;
                                    gm_l18 = t131;
                                    unsigned __int128 t132 = gm_l18;
                                    uint64_t t133 = (uint64_t)t132;
                                    gm_l17 = t133;
                                    unsigned __int128 t134 = gm_l18;
                                    unsigned __int128 n135 = (unsigned __int128)((uint64_t)64ULL);
                                    if (n135 >= 128) gm_trap_shift((uint64_t)n135, "u128", gm_srcoov8ipalkii5, 491, 18);
                                    unsigned __int128 t136 = (unsigned __int128)(t134 >> (int)n135);
                                    gm_l10 = t136;
                                }
                                {
                                    {
                                        uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t138 = (uint8_t)(t137 == ((uint8_t)0ULL));
                                        if (!t138) {
                                            goto gm_lb24;
                                        }
                                        uint64_t t139 = gm_l15;
                                        uint64_t t140 = gm_l17;
                                        uint64_t t141 = (uint64_t)(t139 & t140);
                                        gm_l19 = t141;
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    {
                                        uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t143 = (uint8_t)(t142 == ((uint8_t)1ULL));
                                        if (!t143) {
                                            goto gm_lb25;
                                        }
                                        uint64_t t144 = gm_l15;
                                        uint64_t t145 = gm_l17;
                                        uint64_t t146 = (uint64_t)(t144 | t145);
                                        gm_l19 = t146;
                                        goto gm_lb23;
                                    }
gm_lb25:;
                                    {
                                        uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t148 = (uint8_t)(t147 == ((uint8_t)2ULL));
                                        if (!t148) {
                                            goto gm_lb26;
                                        }
                                        uint64_t t149 = gm_l15;
                                        uint64_t t150 = gm_l17;
                                        uint64_t t151 = (uint64_t)(t149 ^ t150);
                                        gm_l19 = t151;
                                        goto gm_lb23;
                                    }
gm_lb26:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 493, 14);
                                }
gm_lb23:;
                                uint8_t t152 = gm_l5;
                                if (t152) {
                                    uint64_t t153 = gm_l19;
                                    uint64_t t154 = (uint64_t)~t153;
                                    unsigned __int128 t155 = (unsigned __int128)t154;
                                    unsigned __int128 t156 = gm_l11;
                                    unsigned __int128 r157; bool o158 = __builtin_add_overflow(t155, t156, &r157);
                                    if (o158) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 499, 18);
                                    unsigned __int128 t159 = r157;
                                    gm_l20 = t159;
                                    unsigned __int128 t160 = gm_l20;
                                    uint64_t t161 = (uint64_t)t160;
                                    gm_l19 = t161;
                                    unsigned __int128 t162 = gm_l20;
                                    unsigned __int128 n163 = (unsigned __int128)((uint64_t)64ULL);
                                    if (n163 >= 128) gm_trap_shift((uint64_t)n163, "u128", gm_srcoov8ipalkii5, 501, 18);
                                    unsigned __int128 t164 = (unsigned __int128)(t162 >> (int)n163);
                                    gm_l11 = t164;
                                }
                                void * t165 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t167 = gm_l14;
                                uint64_t t168 = gm_l19;
                                GM_ST(uint64_t, (((uint8_t *)t165) + (uintptr_t)t167 * 8), t168);
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 480, 5);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t169 = gm_l13;
                    uint64_t t170 = (uint64_t)((uint64_t)t169 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t170;
                }
            }
gm_lb19:;
            for (;;) {
                uint64_t t171 = gm_l13;
                uint64_t t172 = gm_l12;
                uint8_t t173 = (t171 < t172);
                if (!t173) {
                    goto gm_lb10;
                }
                {
                    {
                        {
                            uint64_t t174 = gm_l13;
                            gm_l14 = t174;
                            void * t175 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t177 = gm_l14;
                            if ((uintptr_t)t177 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t177, t176, gm_srcoov8ipalkii5, 481, 14);
                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)t175) + (uintptr_t)t177 * 8));
                            gm_l15 = t178;
                            uint8_t t179 = gm_l3;
                            if (t179) {
                                uint64_t t180 = gm_l15;
                                uint64_t t181 = (uint64_t)~t180;
                                unsigned __int128 t182 = (unsigned __int128)t181;
                                unsigned __int128 t183 = gm_l9;
                                unsigned __int128 r184; bool o185 = __builtin_add_overflow(t182, t183, &r184);
                                if (o185) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 483, 18);
                                unsigned __int128 t186 = r184;
                                gm_l16 = t186;
                                unsigned __int128 t187 = gm_l16;
                                uint64_t t188 = (uint64_t)t187;
                                gm_l15 = t188;
                                unsigned __int128 t189 = gm_l16;
                                unsigned __int128 n190 = (unsigned __int128)((uint64_t)64ULL);
                                if (n190 >= 128) gm_trap_shift((uint64_t)n190, "u128", gm_srcoov8ipalkii5, 485, 18);
                                unsigned __int128 t191 = (unsigned __int128)(t189 >> (int)n190);
                                gm_l9 = t191;
                            }
                            uint64_t t192 = gm_l14;
                            uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t194 = (t192 < t193);
                            if (t194) {
                                void * t195 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t197 = gm_l14;
                                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t195) + (uintptr_t)t197 * 8));
                                gm_l17 = t198;
                            } else {
                                gm_l17 = ((uint64_t)0ULL);
                            }
                            uint8_t t199 = gm_l4;
                            if (t199) {
                                uint64_t t200 = gm_l17;
                                uint64_t t201 = (uint64_t)~t200;
                                unsigned __int128 t202 = (unsigned __int128)t201;
                                unsigned __int128 t203 = gm_l10;
                                unsigned __int128 r204; bool o205 = __builtin_add_overflow(t202, t203, &r204);
                                if (o205) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 489, 18);
                                unsigned __int128 t206 = r204;
                                gm_l18 = t206;
                                unsigned __int128 t207 = gm_l18;
                                uint64_t t208 = (uint64_t)t207;
                                gm_l17 = t208;
                                unsigned __int128 t209 = gm_l18;
                                unsigned __int128 n210 = (unsigned __int128)((uint64_t)64ULL);
                                if (n210 >= 128) gm_trap_shift((uint64_t)n210, "u128", gm_srcoov8ipalkii5, 491, 18);
                                unsigned __int128 t211 = (unsigned __int128)(t209 >> (int)n210);
                                gm_l10 = t211;
                            }
                            {
                                {
                                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)0ULL));
                                    if (!t213) {
                                        goto gm_lb16;
                                    }
                                    uint64_t t214 = gm_l15;
                                    uint64_t t215 = gm_l17;
                                    uint64_t t216 = (uint64_t)(t214 & t215);
                                    gm_l19 = t216;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                {
                                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)1ULL));
                                    if (!t218) {
                                        goto gm_lb17;
                                    }
                                    uint64_t t219 = gm_l15;
                                    uint64_t t220 = gm_l17;
                                    uint64_t t221 = (uint64_t)(t219 | t220);
                                    gm_l19 = t221;
                                    goto gm_lb15;
                                }
gm_lb17:;
                                {
                                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)2ULL));
                                    if (!t223) {
                                        goto gm_lb18;
                                    }
                                    uint64_t t224 = gm_l15;
                                    uint64_t t225 = gm_l17;
                                    uint64_t t226 = (uint64_t)(t224 ^ t225);
                                    gm_l19 = t226;
                                    goto gm_lb15;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 493, 14);
                            }
gm_lb15:;
                            uint8_t t227 = gm_l5;
                            if (t227) {
                                uint64_t t228 = gm_l19;
                                uint64_t t229 = (uint64_t)~t228;
                                unsigned __int128 t230 = (unsigned __int128)t229;
                                unsigned __int128 t231 = gm_l11;
                                unsigned __int128 r232; bool o233 = __builtin_add_overflow(t230, t231, &r232);
                                if (o233) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 499, 18);
                                unsigned __int128 t234 = r232;
                                gm_l20 = t234;
                                unsigned __int128 t235 = gm_l20;
                                uint64_t t236 = (uint64_t)t235;
                                gm_l19 = t236;
                                unsigned __int128 t237 = gm_l20;
                                unsigned __int128 n238 = (unsigned __int128)((uint64_t)64ULL);
                                if (n238 >= 128) gm_trap_shift((uint64_t)n238, "u128", gm_srcoov8ipalkii5, 501, 18);
                                unsigned __int128 t239 = (unsigned __int128)(t237 >> (int)n238);
                                gm_l11 = t239;
                            }
                            void * t240 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t242 = gm_l14;
                            if ((uintptr_t)t242 >= (uintptr_t)(t241)) gm_trap_index((uintptr_t)t242, t241, gm_srcoov8ipalkii5, 503, 9);
                            uint64_t t243 = gm_l19;
                            GM_ST(uint64_t, (((uint8_t *)t240) + (uintptr_t)t242 * 8), t243);
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 480, 5);
                    }
gm_lb13:;
                }
gm_lb12:;
                uint64_t t244 = gm_l13;
                uint64_t t245 = (uint64_t)((uint64_t)t244 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t245;
            }
        }
gm_lb10:;
    }
    {
        void * t246 = gm_l0;
        uint8_t t247 = gm_l5;
        GM_ST(uint8_t, ((uint8_t *)t246), t247);
        void * t248 = gm_l0;
        gm_f_norm_2c73j8u(t248);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bitwise_9qoc7d8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2) {
    struct gm_fr_bitwise_9qoc7d8 F;
    void * gm_l0; /* z */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    uint8_t gm_l3; /* zn */
    uint8_t gm_l4; /* bn */
    uint8_t gm_l5; /* negative */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l7; /* l */
    gm_b16_8 gm_l8; /* bl */
    unsigned __int128 gm_l9; /* zc */
    unsigned __int128 gm_l10; /* bc */
    unsigned __int128 gm_l11; /* rc */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint64_t gm_l15; /* x */
    unsigned __int128 gm_l16; /* t */
    uint64_t gm_l17; /* y */
    unsigned __int128 gm_l18; /* t */
    uint64_t gm_l19; /* r */
    unsigned __int128 gm_l20; /* t */
    GM_STACK_CHECK(&F, 1719u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l21;
    uint8_t gm_l22;
    {
        {
            {
                void * t29 = GM_LD(void *, (((uint8_t *)a2) + 8));
                void * t30 = gm_l0;
                void * t31 = GM_LD(void *, (((uint8_t *)t30) + 8));
                uint8_t t32 = ((t29 == t31));
                if (!t32) {
                    goto gm_lb2;
                }
                uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
                void * t34 = gm_l0;
                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
                uint8_t t36 = ((t33 == t35));
                if (!t36) {
                    goto gm_lb2;
                }
                gm_t9qkh0rsooc8d t37 = gm_l1;
                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                uint8_t t39 = (uint8_t)((t38 == ((uint8_t)2ULL)));
                gm_t9qkh0rsooc8d t40;
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)2ULL));
                if (t39) {
                    void * t41 = gm_l0;
                    void * t42 = (void *)(((uint8_t *)t41) + 8);
                    gm_f_clear_1tf0nio(t42);
                    void * t43 = gm_l0;
                    GM_ST(uint8_t, ((uint8_t *)t43), ((uint8_t)0));
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t44 = gm_l0;
        uint8_t t45 = GM_LD(uint8_t, ((uint8_t *)t44));
        gm_l3 = t45;
        uint8_t t46 = GM_LD(uint8_t, ((uint8_t *)a2));
        gm_l4 = t46;
        {
            {
                uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                uint8_t t49 = gm_l3;
                if (t49) {
                    uint8_t t50 = gm_l4;
                    gm_l21 = t50;
                } else {
                    gm_l21 = ((uint8_t)0);
                }
                uint8_t t51 = gm_l21;
                gm_l5 = t51;
                goto gm_lb3;
            }
gm_lb4:;
            {
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
                if (!t53) {
                    goto gm_lb5;
                }
                uint8_t t54 = gm_l3;
                if (t54) {
                    gm_l22 = ((uint8_t)1);
                } else {
                    uint8_t t55 = gm_l4;
                    gm_l22 = t55;
                }
                uint8_t t56 = gm_l22;
                gm_l5 = t56;
                goto gm_lb3;
            }
gm_lb5:;
            {
                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)2ULL));
                if (!t58) {
                    goto gm_lb6;
                }
                uint8_t t59 = gm_l3;
                uint8_t t60 = gm_l4;
                uint8_t t61 = (!(t59 == t60));
                gm_l5 = t61;
                goto gm_lb3;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 466, 17);
        }
gm_lb3:;
        void * t62 = gm_l0;
        uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t62) + 8) + 8));
        uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
        uint64_t t65 = (t63 > t64 ? t63 : t64);
        uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
        if (o67) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 472, 10);
        uint64_t t68 = r66;
        gm_l6 = t68;
    }
    {
        void * t69 = gm_l0;
        void * t70 = (void *)(((uint8_t *)t69) + 8);
        uint64_t t71 = gm_l6;
        void * t72 = gm_l0;
        uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t72) + 8) + 8));
        uint64_t x76 = t71;
        uint64_t r74 = (uint64_t)(x76 - t73); bool o75 = r74 > x76;
        if (o75) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 473, 21);
        uint64_t t77 = r74;
        gm_b0_1 t78 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t70, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            for (;;) {
                void * t79 = gm_l0;
                uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t79) + 8) + 8));
                uint64_t t81 = gm_l6;
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb7;
                }
                {
                    void * t83 = gm_l0;
                    void * t84 = (void *)(((uint8_t *)t83) + 8);
                    gm_b0_1 t85 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t84, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb9:;
            }
        }
gm_lb7:;
        void * t86 = gm_l0;
        gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)t86) + 8));
        gm_l7 = t87;
        gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 8));
        gm_l8 = t88;
        gm_l9 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        gm_l10 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        gm_l11 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t89 = gm_l6;
        gm_l12 = t89;
        {
            {
                uint64_t t90 = gm_l13;
                uint64_t t91 = gm_l12;
                uint8_t t92 = (t90 < t91);
                if (!t92) {
                    goto gm_lb19;
                }
                uint64_t t93 = (uint64_t)((uint64_t)t91 - (uint64_t)((uint64_t)1ULL));
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t95 = (t93 < t94);
                if (!t95) {
                    goto gm_lb19;
                }
                for (;;) {
                    uint64_t t96 = gm_l13;
                    uint64_t t97 = gm_l12;
                    uint8_t t98 = (t96 < t97);
                    if (!t98) {
                        goto gm_lb10;
                    }
                    {
                        {
                            {
                                uint64_t t99 = gm_l13;
                                gm_l14 = t99;
                                void * t100 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t102 = gm_l14;
                                uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t100) + (uintptr_t)t102 * 8));
                                gm_l15 = t103;
                                uint8_t t104 = gm_l3;
                                if (t104) {
                                    uint64_t t105 = gm_l15;
                                    uint64_t t106 = (uint64_t)~t105;
                                    unsigned __int128 t107 = (unsigned __int128)t106;
                                    unsigned __int128 t108 = gm_l9;
                                    unsigned __int128 r109; bool o110 = __builtin_add_overflow(t107, t108, &r109);
                                    if (o110) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 483, 18);
                                    unsigned __int128 t111 = r109;
                                    gm_l16 = t111;
                                    unsigned __int128 t112 = gm_l16;
                                    uint64_t t113 = (uint64_t)t112;
                                    gm_l15 = t113;
                                    unsigned __int128 t114 = gm_l16;
                                    unsigned __int128 n115 = (unsigned __int128)((uint64_t)64ULL);
                                    if (n115 >= 128) gm_trap_shift((uint64_t)n115, "u128", gm_srcoov8ipalkii5, 485, 18);
                                    unsigned __int128 t116 = (unsigned __int128)(t114 >> (int)n115);
                                    gm_l9 = t116;
                                }
                                uint64_t t117 = gm_l14;
                                uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t119 = (t117 < t118);
                                if (t119) {
                                    void * t120 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t122 = gm_l14;
                                    uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)t120) + (uintptr_t)t122 * 8));
                                    gm_l17 = t123;
                                } else {
                                    gm_l17 = ((uint64_t)0ULL);
                                }
                                uint8_t t124 = gm_l4;
                                if (t124) {
                                    uint64_t t125 = gm_l17;
                                    uint64_t t126 = (uint64_t)~t125;
                                    unsigned __int128 t127 = (unsigned __int128)t126;
                                    unsigned __int128 t128 = gm_l10;
                                    unsigned __int128 r129; bool o130 = __builtin_add_overflow(t127, t128, &r129);
                                    if (o130) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 489, 18);
                                    unsigned __int128 t131 = r129;
                                    gm_l18 = t131;
                                    unsigned __int128 t132 = gm_l18;
                                    uint64_t t133 = (uint64_t)t132;
                                    gm_l17 = t133;
                                    unsigned __int128 t134 = gm_l18;
                                    unsigned __int128 n135 = (unsigned __int128)((uint64_t)64ULL);
                                    if (n135 >= 128) gm_trap_shift((uint64_t)n135, "u128", gm_srcoov8ipalkii5, 491, 18);
                                    unsigned __int128 t136 = (unsigned __int128)(t134 >> (int)n135);
                                    gm_l10 = t136;
                                }
                                {
                                    {
                                        uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t138 = (uint8_t)(t137 == ((uint8_t)0ULL));
                                        if (!t138) {
                                            goto gm_lb24;
                                        }
                                        uint64_t t139 = gm_l15;
                                        uint64_t t140 = gm_l17;
                                        uint64_t t141 = (uint64_t)(t139 & t140);
                                        gm_l19 = t141;
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    {
                                        uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t143 = (uint8_t)(t142 == ((uint8_t)1ULL));
                                        if (!t143) {
                                            goto gm_lb25;
                                        }
                                        uint64_t t144 = gm_l15;
                                        uint64_t t145 = gm_l17;
                                        uint64_t t146 = (uint64_t)(t144 | t145);
                                        gm_l19 = t146;
                                        goto gm_lb23;
                                    }
gm_lb25:;
                                    {
                                        uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t148 = (uint8_t)(t147 == ((uint8_t)2ULL));
                                        if (!t148) {
                                            goto gm_lb26;
                                        }
                                        uint64_t t149 = gm_l15;
                                        uint64_t t150 = gm_l17;
                                        uint64_t t151 = (uint64_t)(t149 ^ t150);
                                        gm_l19 = t151;
                                        goto gm_lb23;
                                    }
gm_lb26:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 493, 14);
                                }
gm_lb23:;
                                uint8_t t152 = gm_l5;
                                if (t152) {
                                    uint64_t t153 = gm_l19;
                                    uint64_t t154 = (uint64_t)~t153;
                                    unsigned __int128 t155 = (unsigned __int128)t154;
                                    unsigned __int128 t156 = gm_l11;
                                    unsigned __int128 r157; bool o158 = __builtin_add_overflow(t155, t156, &r157);
                                    if (o158) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 499, 18);
                                    unsigned __int128 t159 = r157;
                                    gm_l20 = t159;
                                    unsigned __int128 t160 = gm_l20;
                                    uint64_t t161 = (uint64_t)t160;
                                    gm_l19 = t161;
                                    unsigned __int128 t162 = gm_l20;
                                    unsigned __int128 n163 = (unsigned __int128)((uint64_t)64ULL);
                                    if (n163 >= 128) gm_trap_shift((uint64_t)n163, "u128", gm_srcoov8ipalkii5, 501, 18);
                                    unsigned __int128 t164 = (unsigned __int128)(t162 >> (int)n163);
                                    gm_l11 = t164;
                                }
                                void * t165 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t167 = gm_l14;
                                uint64_t t168 = gm_l19;
                                GM_ST(uint64_t, (((uint8_t *)t165) + (uintptr_t)t167 * 8), t168);
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 480, 5);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t169 = gm_l13;
                    uint64_t t170 = (uint64_t)((uint64_t)t169 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t170;
                }
            }
gm_lb19:;
            for (;;) {
                uint64_t t171 = gm_l13;
                uint64_t t172 = gm_l12;
                uint8_t t173 = (t171 < t172);
                if (!t173) {
                    goto gm_lb10;
                }
                {
                    {
                        {
                            uint64_t t174 = gm_l13;
                            gm_l14 = t174;
                            void * t175 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t177 = gm_l14;
                            if ((uintptr_t)t177 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t177, t176, gm_srcoov8ipalkii5, 481, 14);
                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)t175) + (uintptr_t)t177 * 8));
                            gm_l15 = t178;
                            uint8_t t179 = gm_l3;
                            if (t179) {
                                uint64_t t180 = gm_l15;
                                uint64_t t181 = (uint64_t)~t180;
                                unsigned __int128 t182 = (unsigned __int128)t181;
                                unsigned __int128 t183 = gm_l9;
                                unsigned __int128 r184; bool o185 = __builtin_add_overflow(t182, t183, &r184);
                                if (o185) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 483, 18);
                                unsigned __int128 t186 = r184;
                                gm_l16 = t186;
                                unsigned __int128 t187 = gm_l16;
                                uint64_t t188 = (uint64_t)t187;
                                gm_l15 = t188;
                                unsigned __int128 t189 = gm_l16;
                                unsigned __int128 n190 = (unsigned __int128)((uint64_t)64ULL);
                                if (n190 >= 128) gm_trap_shift((uint64_t)n190, "u128", gm_srcoov8ipalkii5, 485, 18);
                                unsigned __int128 t191 = (unsigned __int128)(t189 >> (int)n190);
                                gm_l9 = t191;
                            }
                            uint64_t t192 = gm_l14;
                            uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t194 = (t192 < t193);
                            if (t194) {
                                void * t195 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t197 = gm_l14;
                                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t195) + (uintptr_t)t197 * 8));
                                gm_l17 = t198;
                            } else {
                                gm_l17 = ((uint64_t)0ULL);
                            }
                            uint8_t t199 = gm_l4;
                            if (t199) {
                                uint64_t t200 = gm_l17;
                                uint64_t t201 = (uint64_t)~t200;
                                unsigned __int128 t202 = (unsigned __int128)t201;
                                unsigned __int128 t203 = gm_l10;
                                unsigned __int128 r204; bool o205 = __builtin_add_overflow(t202, t203, &r204);
                                if (o205) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 489, 18);
                                unsigned __int128 t206 = r204;
                                gm_l18 = t206;
                                unsigned __int128 t207 = gm_l18;
                                uint64_t t208 = (uint64_t)t207;
                                gm_l17 = t208;
                                unsigned __int128 t209 = gm_l18;
                                unsigned __int128 n210 = (unsigned __int128)((uint64_t)64ULL);
                                if (n210 >= 128) gm_trap_shift((uint64_t)n210, "u128", gm_srcoov8ipalkii5, 491, 18);
                                unsigned __int128 t211 = (unsigned __int128)(t209 >> (int)n210);
                                gm_l10 = t211;
                            }
                            {
                                {
                                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)0ULL));
                                    if (!t213) {
                                        goto gm_lb16;
                                    }
                                    uint64_t t214 = gm_l15;
                                    uint64_t t215 = gm_l17;
                                    uint64_t t216 = (uint64_t)(t214 & t215);
                                    gm_l19 = t216;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                {
                                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)1ULL));
                                    if (!t218) {
                                        goto gm_lb17;
                                    }
                                    uint64_t t219 = gm_l15;
                                    uint64_t t220 = gm_l17;
                                    uint64_t t221 = (uint64_t)(t219 | t220);
                                    gm_l19 = t221;
                                    goto gm_lb15;
                                }
gm_lb17:;
                                {
                                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)2ULL));
                                    if (!t223) {
                                        goto gm_lb18;
                                    }
                                    uint64_t t224 = gm_l15;
                                    uint64_t t225 = gm_l17;
                                    uint64_t t226 = (uint64_t)(t224 ^ t225);
                                    gm_l19 = t226;
                                    goto gm_lb15;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 493, 14);
                            }
gm_lb15:;
                            uint8_t t227 = gm_l5;
                            if (t227) {
                                uint64_t t228 = gm_l19;
                                uint64_t t229 = (uint64_t)~t228;
                                unsigned __int128 t230 = (unsigned __int128)t229;
                                unsigned __int128 t231 = gm_l11;
                                unsigned __int128 r232; bool o233 = __builtin_add_overflow(t230, t231, &r232);
                                if (o233) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 499, 18);
                                unsigned __int128 t234 = r232;
                                gm_l20 = t234;
                                unsigned __int128 t235 = gm_l20;
                                uint64_t t236 = (uint64_t)t235;
                                gm_l19 = t236;
                                unsigned __int128 t237 = gm_l20;
                                unsigned __int128 n238 = (unsigned __int128)((uint64_t)64ULL);
                                if (n238 >= 128) gm_trap_shift((uint64_t)n238, "u128", gm_srcoov8ipalkii5, 501, 18);
                                unsigned __int128 t239 = (unsigned __int128)(t237 >> (int)n238);
                                gm_l11 = t239;
                            }
                            void * t240 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t242 = gm_l14;
                            if ((uintptr_t)t242 >= (uintptr_t)(t241)) gm_trap_index((uintptr_t)t242, t241, gm_srcoov8ipalkii5, 503, 9);
                            uint64_t t243 = gm_l19;
                            GM_ST(uint64_t, (((uint8_t *)t240) + (uintptr_t)t242 * 8), t243);
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 480, 5);
                    }
gm_lb13:;
                }
gm_lb12:;
                uint64_t t244 = gm_l13;
                uint64_t t245 = (uint64_t)((uint64_t)t244 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t245;
            }
        }
gm_lb10:;
    }
    {
        void * t246 = gm_l0;
        uint8_t t247 = gm_l5;
        GM_ST(uint8_t, ((uint8_t *)t246), t247);
        void * t248 = gm_l0;
        gm_f_norm_2c73j8u(t248);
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
inline __attribute__((aligned(4))) void gm_f_clone_miu4phj(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_clone_miu4phj F;
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            void * t4 = (void *)(((uint8_t *)&F.l0) + 8);
            gm_t3mf58gv9kf3n t5 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t4));
            gm_trqfvmjtt4sij t6;
            gm_f_empty_req518t((void *)&t6, GM_CONV(gm_cs6mnftt383dnt, t5));
            F.l1 = t6;
        }
        void * t7 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_b0_1 t10 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t7, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            gm_trqfvmjtt4sij t12 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l2 + 0), t11);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l2 + 8), t12);
        }
    }
    goto gm_ls13;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t15 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_v2ik7pl(t15);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls13:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_clone_miu4phj_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_clone_miu4phj F;
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            void * t4 = (void *)(((uint8_t *)&F.l0) + 8);
            gm_t3mf58gv9kf3n t5 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t4));
            gm_trqfvmjtt4sij t6;
            gm_f_empty_req518t((void *)&t6, GM_CONV(gm_cs6mnftt383dnt, t5));
            F.l1 = t6;
        }
        void * t7 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_b0_1 t10 = gm_f_extend_ll5819n_s3ehn79((void *)NULL, cx, NULL, t7, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            gm_trqfvmjtt4sij t12 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l2 + 0), t11);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l2 + 8), t12);
        }
    }
    goto gm_ls13;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t15 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_v2ik7pl(t15);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls13:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_clone_miu4phj_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_clone_miu4phj F;
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            void * t4 = (void *)(((uint8_t *)&F.l0) + 8);
            gm_t3mf58gv9kf3n t5 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t4));
            gm_trqfvmjtt4sij t6;
            gm_f_empty_req518t((void *)&t6, GM_CONV(gm_cs6mnftt383dnt, t5));
            F.l1 = t6;
        }
        void * t7 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_b0_1 t10 = gm_f_extend_ll5819n_s8bq5vr((void *)NULL, cx, NULL, t7, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            gm_trqfvmjtt4sij t12 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l2 + 0), t11);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l2 + 8), t12);
        }
    }
    goto gm_ls13;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t15 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_v2ik7pl(t15);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls13:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_clone_miu4phj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_clone_miu4phj F;
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            void * t4 = (void *)(((uint8_t *)&F.l0) + 8);
            gm_t3mf58gv9kf3n t5 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t4));
            gm_trqfvmjtt4sij t6;
            gm_f_empty_req518t((void *)&t6, GM_CONV(gm_cs6mnftt383dnt, t5));
            F.l1 = t6;
        }
        void * t7 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_b0_1 t10 = gm_f_extend_ll5819n_sso7d0d((void *)NULL, cx, NULL, t7, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            gm_trqfvmjtt4sij t12 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l2 + 0), t11);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l2 + 8), t12);
        }
    }
    goto gm_ls13;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t15 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_v2ik7pl(t15);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls13:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
extern __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1) { return gm_f_compare_uncu8t8(&a0, &a1); }
extern __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
extern __attribute__((aligned(4))) void gm_f_empty_req518t(void *gm_out, gm_cs6mnftt383dnt a0);
__attribute__((aligned(4))) gm_trqfvmjtt4sij gm_f_empty_req518t_c(gm_cs6mnftt383dnt a0) { gm_trqfvmjtt4sij gm_r; gm_f_empty_req518t(&gm_r, a0); return gm_r; }
extern __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1) { return gm_f_equal_78mfdqc(&a0, &a1); }
inline __attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_h0hht4t F;
    __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        __int128 t6 = gm_l0;
        unsigned __int128 t7 = (t6 > ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) ? (unsigned __int128)t6 - (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) : (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t6);
        gm_b0_1 t8 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t7);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        __int128 t9 = gm_l0;
        uint8_t t10 = (t9 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
        GM_ST(uint8_t, ((uint8_t *)&F.l1), t10);
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls11;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t13 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t13);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls11:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_h0hht4t F;
    __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        __int128 t6 = gm_l0;
        unsigned __int128 t7 = (t6 > ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) ? (unsigned __int128)t6 - (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) : (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t6);
        gm_b0_1 t8 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t7);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        __int128 t9 = gm_l0;
        uint8_t t10 = (t9 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
        GM_ST(uint8_t, ((uint8_t *)&F.l1), t10);
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls11;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t13 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t13);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls11:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) uint8_t gm_f_is_even_4v1r7i5(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_even_4v1r7i5_c(gm_tbci5ospk5nnn a0) { return gm_f_is_even_4v1r7i5(&a0); }
extern __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna_c(gm_tbci5ospk5nnn a0) { return gm_f_is_zero_clc4rna(&a0); }
inline __attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_low128_j3ssqrq F;
    GM_STACK_CHECK_SHALLOW(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l1;
    uint64_t gm_l2;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    gm_l2 = t7;
    {
        {
            uint64_t t8 = gm_l2;
            uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 24, 0);
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l1), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            ((uint8_t *)&gm_l1)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint64_t t10 = gm_l2;
            uint8_t t11 = ((t10 == ((uint64_t)1ULL)));
            if (!t11) {
                goto gm_lb3;
            }
            void * t12 = GM_LD(void *, (((uint8_t *)a0) + 8));
            uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t13, gm_srcoov8ipalkii5, 201, 15);
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t12) + (uintptr_t)((uint64_t)0ULL) * 8));
            unsigned __int128 t15 = (unsigned __int128)t14;
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 24, 0);
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l1), t15);
            ((uint8_t *)&gm_l1)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint64_t t16 = gm_l2;
            uint8_t t17 = ((t16 == ((uint64_t)2ULL)));
            if (!t17) {
                goto gm_lb4;
            }
            void * t18 = GM_LD(void *, (((uint8_t *)a0) + 8));
            uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcoov8ipalkii5, 202, 16);
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 8));
            unsigned __int128 t21 = (unsigned __int128)t20;
            unsigned __int128 n22 = (unsigned __int128)((uint64_t)64ULL);
            if (n22 >= 128) gm_trap_shift((uint64_t)n22, "u128", gm_srcoov8ipalkii5, 202, 11);
            unsigned __int128 r23 = (unsigned __int128)((unsigned __int128)t21 << (int)n22);
            bool o24 = (unsigned __int128)(r23 >> (int)n22) != t21;
            if (o24) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 202, 11);
            unsigned __int128 t25 = r23;
            void * t26 = GM_LD(void *, (((uint8_t *)a0) + 8));
            uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srcoov8ipalkii5, 202, 42);
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 8));
            unsigned __int128 t29 = (unsigned __int128)t28;
            unsigned __int128 t30 = (unsigned __int128)(t25 | t29);
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 24, 0);
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l1), t30);
            ((uint8_t *)&gm_l1)[16] = 1;
            goto gm_lb1;
        }
gm_lb4:;
        {
            memset(&gm_l1, 0, sizeof gm_l1);
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 199, 34);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l1), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_low128_j3ssqrq_c(gm_tbci5ospk5nnn a0) { gm_t9p38b040grms gm_r; gm_f_low128_j3ssqrq(&gm_r, &a0); return gm_r; }
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_sbtb0nb((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_sbtb0nb((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_sbtb0nb((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_seekqe9((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_seekqe9((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_seekqe9((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_sihmrkv((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_sihmrkv((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_sihmrkv((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_sjsa68r((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_sjsa68r((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_sjsa68r((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_srql3mo((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_srql3mo((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_srql3mo((void *)NULL, cx, NULL, t142, t144);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_aj3v12j F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* carry */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* s */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* s */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint64_t t23 = (t20 > t22 ? t20 : t22);
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t26 = r24;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
    uint64_t x31 = t26;
    uint64_t r29 = (uint64_t)(x31 - t28); bool o30 = r29 > x31;
    if (o30) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 279, 21);
    uint64_t t32 = r29;
    gm_b0_1 t33 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t19, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = gm_l0;
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_b0_1 t40 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t39, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 8));
    gm_l2 = t42;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t43;
    {
        {
            uint64_t t44 = gm_l5;
            uint64_t t45 = gm_l4;
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb12;
            }
            uint64_t t47 = (uint64_t)((uint64_t)t45 - (uint64_t)((uint64_t)1ULL));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb12;
            }
            for (;;) {
                uint64_t t50 = gm_l5;
                uint64_t t51 = gm_l4;
                uint8_t t52 = (t50 < t51);
                if (!t52) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t53 = gm_l5;
                            gm_l6 = t53;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t56 = gm_l6;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t54) + (uintptr_t)t56 * 8));
                            unsigned __int128 t58 = (unsigned __int128)t57;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            unsigned __int128 t63 = (unsigned __int128)t62;
                            unsigned __int128 r64; bool o65 = __builtin_add_overflow(t58, t63, &r64);
                            if (o65) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t66 = r64;
                            unsigned __int128 t67 = gm_l3;
                            unsigned __int128 r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                            unsigned __int128 t70 = r68;
                            gm_l7 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t73 = gm_l6;
                            unsigned __int128 t74 = gm_l7;
                            uint64_t t75 = (uint64_t)t74;
                            GM_ST(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8), t75);
                            unsigned __int128 t76 = gm_l7;
                            unsigned __int128 n77 = (unsigned __int128)((uint64_t)64ULL);
                            if (n77 >= 128) gm_trap_shift((uint64_t)n77, "u128", gm_srcoov8ipalkii5, 288, 17);
                            unsigned __int128 t78 = (unsigned __int128)(t76 >> (int)n77);
                            gm_l3 = t78;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t79 = gm_l5;
                uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t80;
            }
        }
gm_lb12:;
        for (;;) {
            uint64_t t81 = gm_l5;
            uint64_t t82 = gm_l4;
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t84 = gm_l5;
                        gm_l6 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 286, 19);
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8));
                        unsigned __int128 t89 = (unsigned __int128)t88;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t92 = gm_l6;
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t90) + (uintptr_t)t92 * 8));
                        unsigned __int128 t94 = (unsigned __int128)t93;
                        unsigned __int128 r95; bool o96 = __builtin_add_overflow(t89, t94, &r95);
                        if (o96) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t97 = r95;
                        unsigned __int128 t98 = gm_l3;
                        unsigned __int128 r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                        if (o100) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 286, 14);
                        unsigned __int128 t101 = r99;
                        gm_l7 = t101;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t104 = gm_l6;
                        if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcoov8ipalkii5, 287, 9);
                        unsigned __int128 t105 = gm_l7;
                        uint64_t t106 = (uint64_t)t105;
                        GM_ST(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8), t106);
                        unsigned __int128 t107 = gm_l7;
                        unsigned __int128 n108 = (unsigned __int128)((uint64_t)64ULL);
                        if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcoov8ipalkii5, 288, 17);
                        unsigned __int128 t109 = (unsigned __int128)(t107 >> (int)n108);
                        gm_l3 = t109;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t110 = gm_l5;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t111;
        }
    }
gm_lb4:;
    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t112;
    {
        for (;;) {
            unsigned __int128 t113 = gm_l3;
            uint8_t t114 = (t113 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t114) {
                goto gm_lb9;
            }
            uint64_t t115 = gm_l8;
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb9;
            }
            {
                void * t118 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t120 = gm_l8;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                unsigned __int128 t122 = (unsigned __int128)t121;
                unsigned __int128 t123 = gm_l3;
                unsigned __int128 r124; bool o125 = __builtin_add_overflow(t122, t123, &r124);
                if (o125) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 292, 14);
                unsigned __int128 t126 = r124;
                gm_l9 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t129 = gm_l8;
                unsigned __int128 t130 = gm_l9;
                uint64_t t131 = (uint64_t)t130;
                GM_ST(uint64_t, (((uint8_t *)t127) + (uintptr_t)t129 * 8), t131);
                unsigned __int128 t132 = gm_l9;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)64ULL);
                if (n133 >= 128) gm_trap_shift((uint64_t)n133, "u128", gm_srcoov8ipalkii5, 294, 17);
                unsigned __int128 t134 = (unsigned __int128)(t132 >> (int)n133);
                gm_l3 = t134;
                uint64_t t135 = gm_l8;
                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                if (o137) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 295, 9);
                uint64_t t138 = r136;
                gm_l8 = t138;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    unsigned __int128 t139 = gm_l3;
    uint8_t t140 = (t139 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    if (t140) {
        void * t141 = gm_l0;
        void * t142 = (void *)(((uint8_t *)t141) + 8);
        unsigned __int128 t143 = gm_l3;
        uint64_t t144 = (uint64_t)t143;
        gm_b0_1 t145 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t142, t144);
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
inline __attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mag_cmp_4n5ua3o F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 261u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int32_t gm_l3;
    int32_t gm_l4;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = (!(t5 == t6));
    if (t7) {
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t10 = (t8 < t9);
        if (t10) {
            gm_l3 = ((int32_t)-1LL);
        } else {
            gm_l3 = ((int32_t)1LL);
        }
        int32_t t11 = gm_l3;
        F.ret = t11;
        goto gm_fret;
    }
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l2;
            uint8_t t14 = (t13 > ((uint64_t)0ULL));
            if (!t14) {
                goto gm_lb1;
            }
            {
                uint64_t t15 = gm_l2;
                uint64_t x18 = t15;
                uint64_t r16 = (uint64_t)(x18 - ((uint64_t)1ULL)); bool o17 = r16 > x18;
                if (o17) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 165, 9);
                uint64_t t19 = r16;
                gm_l2 = t19;
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t22 = gm_l2;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcoov8ipalkii5, 166, 12);
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t20) + (uintptr_t)t22 * 8));
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t26 = gm_l2;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcoov8ipalkii5, 166, 24);
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t24) + (uintptr_t)t26 * 8));
                uint8_t t28 = (!(t23 == t27));
                if (t28) {
                    void * t29 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t31 = gm_l2;
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srcoov8ipalkii5, 166, 41);
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t29) + (uintptr_t)t31 * 8));
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t35 = gm_l2;
                    if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcoov8ipalkii5, 166, 48);
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t33) + (uintptr_t)t35 * 8));
                    uint8_t t37 = (t32 < t36);
                    if (t37) {
                        gm_l4 = ((int32_t)-1LL);
                    } else {
                        gm_l4 = ((int32_t)1LL);
                    }
                    int32_t t38 = gm_l4;
                    F.ret = t38;
                    goto gm_fret;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    F.ret = ((int32_t)0LL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_sbtb0nb((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_sbtb0nb((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_seekqe9((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_seekqe9((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_sihmrkv((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_sihmrkv((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_sjsa68r((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_sjsa68r((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_srql3mo((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_srql3mo((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_rsub_rboks71_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_mag_rsub_rboks71 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    uint64_t x22 = t17;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 320, 21);
    uint64_t t23 = r20;
    gm_b0_1 t24 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t16, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                gm_b0_1 t31 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 8));
    gm_l2 = t33;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t34;
    {
        {
            uint64_t t35 = gm_l5;
            uint64_t t36 = gm_l4;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb9;
            }
            uint64_t t38 = (uint64_t)((uint64_t)t36 - (uint64_t)((uint64_t)1ULL));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t41 = gm_l5;
                uint64_t t42 = gm_l4;
                uint8_t t43 = (t41 < t42);
                if (!t43) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t44 = gm_l5;
                            gm_l6 = t44;
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t47 = gm_l6;
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            unsigned __int128 t49 = (unsigned __int128)t48;
                            void * t50 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t52 = gm_l6;
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                            unsigned __int128 t54 = (unsigned __int128)t53;
                            unsigned __int128 t55 = (unsigned __int128)((unsigned __int128)t49 - (unsigned __int128)t54);
                            unsigned __int128 t56 = gm_l3;
                            unsigned __int128 t57 = (unsigned __int128)((unsigned __int128)t55 - (unsigned __int128)t56);
                            gm_l7 = t57;
                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t60 = gm_l6;
                            unsigned __int128 t61 = gm_l7;
                            uint64_t t62 = (uint64_t)t61;
                            GM_ST(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8), t62);
                            unsigned __int128 t63 = gm_l7;
                            unsigned __int128 n64 = (unsigned __int128)((uint64_t)127ULL);
                            if (n64 >= 128) gm_trap_shift((uint64_t)n64, "u128", gm_srcoov8ipalkii5, 327, 18);
                            unsigned __int128 t65 = (unsigned __int128)(t63 >> (int)n64);
                            gm_l3 = t65;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t66 = gm_l5;
                uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t67;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t68 = gm_l5;
            uint64_t t69 = gm_l4;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l5;
                        gm_l6 = t71;
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t74 = gm_l6;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                        unsigned __int128 t76 = (unsigned __int128)t75;
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t79 = gm_l6;
                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcoov8ipalkii5, 325, 33);
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                        unsigned __int128 t81 = (unsigned __int128)t80;
                        unsigned __int128 t82 = (unsigned __int128)((unsigned __int128)t76 - (unsigned __int128)t81);
                        unsigned __int128 t83 = gm_l3;
                        unsigned __int128 t84 = (unsigned __int128)((unsigned __int128)t82 - (unsigned __int128)t83);
                        gm_l7 = t84;
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t87 = gm_l6;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcoov8ipalkii5, 326, 9);
                        unsigned __int128 t88 = gm_l7;
                        uint64_t t89 = (uint64_t)t88;
                        GM_ST(uint64_t, (((uint8_t *)t85) + (uintptr_t)t87 * 8), t89);
                        unsigned __int128 t90 = gm_l7;
                        unsigned __int128 n91 = (unsigned __int128)((uint64_t)127ULL);
                        if (n91 >= 128) gm_trap_shift((uint64_t)n91, "u128", gm_srcoov8ipalkii5, 327, 18);
                        unsigned __int128 t92 = (unsigned __int128)(t90 >> (int)n91);
                        gm_l3 = t92;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 324, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t93 = gm_l5;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t94;
        }
    }
gm_lb4:;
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
__attribute__((aligned(4))) void gm_f_mag_sub_j2e5fv9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mag_sub_j2e5fv9 F;
    void * gm_l0; /* z */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* l */
    unsigned __int128 gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    unsigned __int128 gm_l7; /* d */
    uint64_t gm_l8; /* i */
    unsigned __int128 gm_l9; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 934u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l0;
    gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t15) + 8));
    gm_l2 = t16;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t17;
    {
        {
            uint64_t t18 = gm_l5;
            uint64_t t19 = gm_l4;
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb9;
            }
            uint64_t t21 = (uint64_t)((uint64_t)t19 - (uint64_t)((uint64_t)1ULL));
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb9;
            }
            for (;;) {
                uint64_t t24 = gm_l5;
                uint64_t t25 = gm_l4;
                uint8_t t26 = (t24 < t25);
                if (!t26) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t27 = gm_l5;
                            gm_l6 = t27;
                            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t30 = gm_l6;
                            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t28) + (uintptr_t)t30 * 8));
                            unsigned __int128 t32 = (unsigned __int128)t31;
                            void * t33 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t35 = gm_l6;
                            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t33) + (uintptr_t)t35 * 8));
                            unsigned __int128 t37 = (unsigned __int128)t36;
                            unsigned __int128 t38 = (unsigned __int128)((unsigned __int128)t32 - (unsigned __int128)t37);
                            unsigned __int128 t39 = gm_l3;
                            unsigned __int128 t40 = (unsigned __int128)((unsigned __int128)t38 - (unsigned __int128)t39);
                            gm_l7 = t40;
                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t43 = gm_l6;
                            unsigned __int128 t44 = gm_l7;
                            uint64_t t45 = (uint64_t)t44;
                            GM_ST(uint64_t, (((uint8_t *)t41) + (uintptr_t)t43 * 8), t45);
                            unsigned __int128 t46 = gm_l7;
                            unsigned __int128 n47 = (unsigned __int128)((uint64_t)127ULL);
                            if (n47 >= 128) gm_trap_shift((uint64_t)n47, "u128", gm_srcoov8ipalkii5, 307, 18);
                            unsigned __int128 t48 = (unsigned __int128)(t46 >> (int)n47);
                            gm_l3 = t48;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 304, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t49 = gm_l5;
                uint64_t t50 = (uint64_t)((uint64_t)t49 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t50;
            }
        }
gm_lb9:;
        for (;;) {
            uint64_t t51 = gm_l5;
            uint64_t t52 = gm_l4;
            uint8_t t53 = (t51 < t52);
            if (!t53) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t54 = gm_l5;
                        gm_l6 = t54;
                        void * t55 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t57 = gm_l6;
                        if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srcoov8ipalkii5, 305, 19);
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)t55) + (uintptr_t)t57 * 8));
                        unsigned __int128 t59 = (unsigned __int128)t58;
                        void * t60 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t62 = gm_l6;
                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t60) + (uintptr_t)t62 * 8));
                        unsigned __int128 t64 = (unsigned __int128)t63;
                        unsigned __int128 t65 = (unsigned __int128)((unsigned __int128)t59 - (unsigned __int128)t64);
                        unsigned __int128 t66 = gm_l3;
                        unsigned __int128 t67 = (unsigned __int128)((unsigned __int128)t65 - (unsigned __int128)t66);
                        gm_l7 = t67;
                        void * t68 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t70 = gm_l6;
                        if ((uintptr_t)t70 >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)t70, t69, gm_srcoov8ipalkii5, 306, 9);
                        unsigned __int128 t71 = gm_l7;
                        uint64_t t72 = (uint64_t)t71;
                        GM_ST(uint64_t, (((uint8_t *)t68) + (uintptr_t)t70 * 8), t72);
                        unsigned __int128 t73 = gm_l7;
                        unsigned __int128 n74 = (unsigned __int128)((uint64_t)127ULL);
                        if (n74 >= 128) gm_trap_shift((uint64_t)n74, "u128", gm_srcoov8ipalkii5, 307, 18);
                        unsigned __int128 t75 = (unsigned __int128)(t73 >> (int)n74);
                        gm_l3 = t75;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 304, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t76 = gm_l5;
            uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t77;
        }
    }
gm_lb1:;
    uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t78;
    {
        for (;;) {
            unsigned __int128 t79 = gm_l3;
            uint8_t t80 = (t79 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t80) {
                goto gm_lb6;
            }
            uint64_t t81 = gm_l8;
            uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb6;
            }
            {
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t86 = gm_l8;
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t84) + (uintptr_t)t86 * 8));
                unsigned __int128 t88 = (unsigned __int128)t87;
                unsigned __int128 t89 = gm_l3;
                unsigned __int128 t90 = (unsigned __int128)((unsigned __int128)t88 - (unsigned __int128)t89);
                gm_l9 = t90;
                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t93 = gm_l8;
                unsigned __int128 t94 = gm_l9;
                uint64_t t95 = (uint64_t)t94;
                GM_ST(uint64_t, (((uint8_t *)t91) + (uintptr_t)t93 * 8), t95);
                unsigned __int128 t96 = gm_l9;
                unsigned __int128 n97 = (unsigned __int128)((uint64_t)127ULL);
                if (n97 >= 128) gm_trap_shift((uint64_t)n97, "u128", gm_srcoov8ipalkii5, 313, 18);
                unsigned __int128 t98 = (unsigned __int128)(t96 >> (int)n97);
                gm_l3 = t98;
                uint64_t t99 = gm_l8;
                uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                if (o101) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 314, 9);
                uint64_t t102 = r100;
                gm_l8 = t102;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_sbtb0nb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_seekqe9(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_sihmrkv(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_sjsa68r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_srql3mo(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_norm_2c73j8u F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    gm_l1 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l1;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
            uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint64_t t12 = gm_l1;
            uint64_t x15 = t12;
            uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
            if (o14) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 61, 29);
            uint64_t t16 = r13;
            if ((uintptr_t)t16 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t16, t11, gm_srcoov8ipalkii5, 61, 21);
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t10) + (uintptr_t)t16 * 8));
            uint8_t t18 = ((t17 == ((uint64_t)0ULL)));
            if (!t18) {
                goto gm_lb1;
            }
            {
                uint64_t t19 = gm_l1;
                uint64_t x22 = t19;
                uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
                if (o21) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 61, 43);
                uint64_t t23 = r20;
                gm_l1 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t24 = gm_l0;
    void * t25 = (void *)(((uint8_t *)t24) + 8);
    uint64_t t26 = gm_l1;
    gm_f_truncate_ab8ltaf(t25, t26);
    uint64_t t27 = gm_l1;
    uint8_t t28 = ((t27 == ((uint64_t)0ULL)));
    if (t28) {
        void * t29 = gm_l0;
        GM_ST(uint8_t, ((uint8_t *)t29), ((uint8_t)0));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) void gm_f_replace_kn0tjf9(void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_replace_kn0tjf9_c(void * a0, gm_trqfvmjtt4sij a1, uint8_t a2) { gm_f_replace_kn0tjf9(a0, &a1, a2); }
extern __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_set_i64_4ofi55c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_s3ehn79((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_s8bq5vr((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_sbtb0nb((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_sbtb0nb((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_seekqe9((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_seekqe9((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_sihmrkv((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_sihmrkv((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_sjsa68r((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_sjsa68r((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_srql3mo((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_srql3mo((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_set_ikc6iap F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint64_t t11 = (t8 > t10 ? t8 : t10);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t x16 = t11;
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 132, 21);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t7, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_f_clear_1tf0nio(t20);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_b0_1 t25 = gm_f_extend_ll5819n_sso7d0d((void *)NULL, cx, NULL, t22, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l0;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    GM_ST(uint8_t, ((uint8_t *)t26), t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_sbtb0nb((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_seekqe9((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_sihmrkv((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_sjsa68r((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_srql3mo((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1) {
    struct gm_fr_set_magnitude_5v6iov4 F;
    void * gm_l0; /* z */
    unsigned __int128 gm_l1; /* m */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_f_clear_1tf0nio(t6);
    unsigned __int128 t7 = gm_l1;
    gm_l2 = t7;
    {
        for (;;) {
            unsigned __int128 t8 = gm_l2;
            uint8_t t9 = (t8 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                unsigned __int128 t12 = gm_l2;
                uint64_t t13 = (uint64_t)t12;
                gm_b0_1 t14 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 109, 9);
                unsigned __int128 t17 = (unsigned __int128)(t15 >> (int)n16);
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t18 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t18), ((uint8_t)0));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_s3ehn79((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_sbtb0nb((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_sbtb0nb((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_seekqe9((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_seekqe9((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_sihmrkv((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_sihmrkv((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_sjsa68r((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_sjsa68r((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_srql3mo((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_srql3mo((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shl_c49pt9m F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    void * gm_l4; /* l */
    uint64_t gm_l5; /* old */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* x */
    void * gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t18 = gm_l1;
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        gm_l14 = t19;
    }
    uint8_t t20 = gm_l14;
    if (t20) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 391, 14);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
    gm_l2 = t22;
    uint64_t t23 = gm_l1;
    if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 392, 14);
    uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
    uint32_t t25 = (uint32_t)t24;
    gm_l3 = t25;
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l5 = t29;
    void * t30 = gm_l4;
    uint64_t t31 = gm_l2;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 395, 15);
    uint64_t t34 = r32;
    gm_b0_1 t35 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t30, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
    if (o38) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 396, 17);
    uint64_t t39 = r37;
    gm_l6 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = gm_l6;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_b0_1 t44 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t43, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 396, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l7;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = gm_l5;
    gm_l8 = t47;
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint8_t t49 = (t48 > ((uint64_t)0ULL));
            if (!t49) {
                goto gm_lb6;
            }
            {
                uint64_t t50 = gm_l8;
                uint64_t x53 = t50;
                uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                if (o52) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 400, 9);
                uint64_t t54 = r51;
                gm_l8 = t54;
                void * t55 = gm_l4;
                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                uint64_t t58 = gm_l8;
                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcoov8ipalkii5, 401, 14);
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t58 * 8));
                gm_l9 = t59;
                uint32_t t60 = gm_l3;
                uint8_t t61 = (t60 > ((uint32_t)0ULL));
                if (t61) {
                    void * t62 = gm_l4;
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                    uint64_t t65 = gm_l8;
                    uint64_t t66 = gm_l2;
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t69 = r67;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    if (o71) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 402, 25);
                    uint64_t t72 = r70;
                    if ((uintptr_t)t72 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t72, t64, gm_srcoov8ipalkii5, 402, 23);
                    void * t73 = (void *)(((uint8_t *)t63) + (uintptr_t)t72 * 8);
                    gm_l10 = t73;
                    void * t74 = gm_l10;
                    void * t75 = gm_l10;
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)t75));
                    uint64_t t77 = gm_l9;
                    uint32_t t78 = gm_l3;
                    uint32_t x81 = ((uint32_t)64ULL);
                    uint32_t r79 = (uint32_t)(x81 - t78); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 402, 49);
                    uint32_t t82 = r79;
                    unsigned __int128 n83 = (unsigned __int128)t82;
                    if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcoov8ipalkii5, 402, 43);
                    uint64_t t84 = (uint64_t)(t77 >> (int)n83);
                    uint64_t t85 = (uint64_t)(t76 | t84);
                    GM_ST(uint64_t, ((uint8_t *)t74), t85);
                }
                void * t86 = gm_l4;
                void * t87 = GM_LD(void *, ((uint8_t *)t86));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t86) + 8));
                uint64_t t89 = gm_l8;
                uint64_t t90 = gm_l2;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 403, 11);
                uint64_t t93 = r91;
                if ((uintptr_t)t93 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t93, t88, gm_srcoov8ipalkii5, 403, 9);
                uint64_t t94 = gm_l9;
                uint32_t t95 = gm_l3;
                unsigned __int128 n96 = (unsigned __int128)t95;
                if (n96 >= 64) gm_trap_shift((uint64_t)n96, "u64", gm_srcoov8ipalkii5, 403, 24);
                uint64_t t97 = (uint64_t)((uint64_t)t94 << (int)n96);
                GM_ST(uint64_t, (((uint8_t *)t87) + (uintptr_t)t93 * 8), t97);
            }
gm_lb8:;
        }
    }
gm_lb6:;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = gm_l2;
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t102 = gm_l12;
                        gm_l13 = t102;
                        void * t103 = gm_l4;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + 8));
                        uint64_t t106 = gm_l13;
                        if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srcoov8ipalkii5, 405, 25);
                        GM_ST(uint64_t, (((uint8_t *)t104) + (uintptr_t)t106 * 8), ((uint64_t)0ULL));
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 405, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t107 = gm_l12;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t108;
        }
    }
gm_lb9:;
    void * t109 = gm_l0;
    gm_f_norm_2c73j8u(t109);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shr_n0ul07t F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    gm_b16_8 gm_l4; /* l */
    uint8_t gm_l5; /* lost */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* x */
    uint8_t gm_l13; /* negative */
    gm_ti32ikugr0asu gm_l14; /* one */
    GM_STACK_CHECK(&F, 1230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l15;
    {
        void * t28 = gm_l0;
        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
        uint8_t t30 = ((t29 == ((uint64_t)0ULL)));
        if (t30) {
            gm_l15 = ((uint8_t)1);
        } else {
            uint64_t t31 = gm_l1;
            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
            gm_l15 = t32;
        }
        uint8_t t33 = gm_l15;
        if (t33) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t34 = gm_l0;
        uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)t34));
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 8);
            gm_b0_1 t38 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t37, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint64_t t39 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 415, 14);
        uint64_t t40 = (uint64_t)(t39 / ((uint64_t)64ULL));
        gm_l2 = t40;
        uint64_t t41 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 416, 14);
        uint64_t t42 = (uint64_t)(t41 % ((uint64_t)64ULL));
        uint32_t t43 = (uint32_t)t42;
        gm_l3 = t43;
        void * t44 = gm_l0;
        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 8));
        gm_l4 = t45;
        gm_l5 = ((uint8_t)0);
        void * t46 = gm_l0;
        uint8_t t47 = GM_LD(uint8_t, ((uint8_t *)t46));
        if (t47) {
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t48 = gm_l2;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t50 = (t48 < t49 ? t48 : t49);
            gm_l6 = t50;
            {
                {
                    uint64_t t51 = gm_l7;
                    uint64_t t52 = gm_l6;
                    uint8_t t53 = (t51 < t52);
                    if (!t53) {
                        goto gm_lb15;
                    }
                    uint64_t t54 = (uint64_t)((uint64_t)t52 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb15;
                    }
                    for (;;) {
                        uint64_t t57 = gm_l7;
                        uint64_t t58 = gm_l6;
                        uint8_t t59 = (t57 < t58);
                        if (!t59) {
                            goto gm_lb1;
                        }
                        {
                            {
                                {
                                    uint64_t t60 = gm_l7;
                                    gm_l8 = t60;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t63 = gm_l8;
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t63 * 8));
                                    uint8_t t65 = (!(t64 == ((uint64_t)0ULL)));
                                    if (t65) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t66 = gm_l7;
                        uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t67;
                    }
                }
gm_lb15:;
                for (;;) {
                    uint64_t t68 = gm_l7;
                    uint64_t t69 = gm_l6;
                    uint8_t t70 = (t68 < t69);
                    if (!t70) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                uint64_t t71 = gm_l7;
                                gm_l8 = t71;
                                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t74 = gm_l8;
                                if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcoov8ipalkii5, 422, 16);
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                                uint8_t t76 = (!(t75 == ((uint64_t)0ULL)));
                                if (t76) {
                                    gm_l5 = ((uint8_t)1);
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t77 = gm_l7;
                    uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t78;
                }
            }
gm_lb1:;
            {
                {
                    uint32_t t79 = gm_l3;
                    uint8_t t80 = (t79 > ((uint32_t)0ULL));
                    if (!t80) {
                        goto gm_lb7;
                    }
                    uint64_t t81 = gm_l2;
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t83 = (t81 < t82);
                    if (!t83) {
                        goto gm_lb7;
                    }
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t86 = gm_l2;
                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t84) + (uintptr_t)t86 * 8));
                    uint32_t t88 = gm_l3;
                    unsigned __int128 n89 = (unsigned __int128)t88;
                    if (n89 >= 64) gm_trap_shift((uint64_t)n89, "u64", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t r90 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n89);
                    bool o91 = (uint64_t)(r90 >> (int)n89) != ((uint64_t)1ULL);
                    if (o91) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t t92 = r90;
                    uint64_t x95 = t92;
                    uint64_t r93 = (uint64_t)(x95 - ((uint64_t)1ULL)); bool o94 = r93 > x95;
                    if (o94) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 424, 55);
                    uint64_t t96 = r93;
                    uint64_t t97 = (uint64_t)(t87 & t96);
                    uint8_t t98 = (!(t97 == ((uint64_t)0ULL)));
                    if (!t98) {
                        goto gm_lb7;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
        }
    }
    {
        uint64_t t99 = gm_l2;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t101 = (t99 >= t100);
        if (t101) {
            void * t102 = gm_l0;
            void * t103 = (void *)(((uint8_t *)t102) + 8);
            gm_f_clear_1tf0nio(t103);
        } else {
            uint64_t t104 = gm_l2;
            gm_l10 = t104;
            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l9 = t105;
            {
                {
                    uint64_t t106 = gm_l10;
                    uint64_t t107 = gm_l9;
                    uint8_t t108 = (t106 < t107);
                    if (!t108) {
                        goto gm_lb20;
                    }
                    uint64_t t109 = (uint64_t)((uint64_t)t107 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t110 = gm_l2;
                    uint8_t t111 = (t110 <= t106);
                    if (!t111) {
                        goto gm_lb20;
                    }
                    uint64_t t112 = (uint64_t)((uint64_t)t109 - (uint64_t)t110);
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t114 = (t112 < t113);
                    if (!t114) {
                        goto gm_lb20;
                    }
                    for (;;) {
                        uint64_t t115 = gm_l10;
                        uint64_t t116 = gm_l9;
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t118 = gm_l10;
                                    gm_l11 = t118;
                                    void * t119 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t121 = gm_l11;
                                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t119) + (uintptr_t)t121 * 8));
                                    uint32_t t123 = gm_l3;
                                    unsigned __int128 n124 = (unsigned __int128)t123;
                                    if (n124 >= 64) gm_trap_shift((uint64_t)n124, "u64", gm_srcoov8ipalkii5, 430, 18);
                                    uint64_t t125 = (uint64_t)(t122 >> (int)n124);
                                    gm_l12 = t125;
                                    {
                                        {
                                            uint32_t t126 = gm_l3;
                                            uint8_t t127 = (t126 > ((uint32_t)0ULL));
                                            if (!t127) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t128 = gm_l11;
                                            uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
                                            if (o130) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                            uint64_t t131 = r129;
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint8_t t133 = (t131 < t132);
                                            if (!t133) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t134 = gm_l12;
                                            void * t135 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t137 = gm_l11;
                                            uint64_t r138; bool o139 = __builtin_add_overflow(t137, ((uint64_t)1ULL), &r138);
                                            if (o139) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                            uint64_t t140 = r138;
                                            if ((uintptr_t)t140 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t140, t136, gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t135) + (uintptr_t)t140 * 8));
                                            uint32_t t142 = gm_l3;
                                            uint32_t x145 = ((uint32_t)64ULL);
                                            uint32_t r143 = (uint32_t)(x145 - t142); bool o144 = r143 > x145;
                                            if (o144) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                            uint32_t t146 = r143;
                                            unsigned __int128 n147 = (unsigned __int128)t146;
                                            if (n147 >= 64) gm_trap_shift((uint64_t)n147, "u64", gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t148 = (uint64_t)((uint64_t)t141 << (int)n147);
                                            uint64_t t149 = (uint64_t)(t134 | t148);
                                            gm_l12 = t149;
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    void * t150 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t152 = gm_l11;
                                    uint64_t t153 = gm_l2;
                                    uint64_t t154 = (uint64_t)((uint64_t)t152 - (uint64_t)t153);
                                    uint64_t t155 = gm_l12;
                                    GM_ST(uint64_t, (((uint8_t *)t150) + (uintptr_t)t154 * 8), t155);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t156 = gm_l10;
                        uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                        gm_l10 = t157;
                    }
                }
gm_lb20:;
                for (;;) {
                    uint64_t t158 = gm_l10;
                    uint64_t t159 = gm_l9;
                    uint8_t t160 = (t158 < t159);
                    if (!t160) {
                        goto gm_lb8;
                    }
                    {
                        {
                            {
                                uint64_t t161 = gm_l10;
                                gm_l11 = t161;
                                void * t162 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t164 = gm_l11;
                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t162) + (uintptr_t)t164 * 8));
                                uint32_t t166 = gm_l3;
                                unsigned __int128 n167 = (unsigned __int128)t166;
                                if (n167 >= 64) gm_trap_shift((uint64_t)n167, "u64", gm_srcoov8ipalkii5, 430, 18);
                                uint64_t t168 = (uint64_t)(t165 >> (int)n167);
                                gm_l12 = t168;
                                {
                                    {
                                        uint32_t t169 = gm_l3;
                                        uint8_t t170 = (t169 > ((uint32_t)0ULL));
                                        if (!t170) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t171 = gm_l11;
                                        uint64_t r172; bool o173 = __builtin_add_overflow(t171, ((uint64_t)1ULL), &r172);
                                        if (o173) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                        uint64_t t174 = r172;
                                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint8_t t176 = (t174 < t175);
                                        if (!t176) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t177 = gm_l12;
                                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t180 = gm_l11;
                                        uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                                        if (o182) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                        uint64_t t183 = r181;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t183, t179, gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)t178) + (uintptr_t)t183 * 8));
                                        uint32_t t185 = gm_l3;
                                        uint32_t x188 = ((uint32_t)64ULL);
                                        uint32_t r186 = (uint32_t)(x188 - t185); bool o187 = r186 > x188;
                                        if (o187) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                        uint32_t t189 = r186;
                                        unsigned __int128 n190 = (unsigned __int128)t189;
                                        if (n190 >= 64) gm_trap_shift((uint64_t)n190, "u64", gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t191 = (uint64_t)((uint64_t)t184 << (int)n190);
                                        uint64_t t192 = (uint64_t)(t177 | t191);
                                        gm_l12 = t192;
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                void * t193 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t195 = gm_l11;
                                uint64_t t196 = gm_l2;
                                uint64_t x199 = t195;
                                uint64_t r197 = (uint64_t)(x199 - t196); bool o198 = r197 > x199;
                                if (o198) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 432, 15);
                                uint64_t t200 = r197;
                                if ((uintptr_t)t200 >= (uintptr_t)(t194)) gm_trap_index((uintptr_t)t200, t194, gm_srcoov8ipalkii5, 432, 13);
                                uint64_t t201 = gm_l12;
                                GM_ST(uint64_t, (((uint8_t *)t193) + (uintptr_t)t200 * 8), t201);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t202 = gm_l10;
                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t203;
                }
            }
gm_lb8:;
            void * t204 = gm_l0;
            void * t205 = (void *)(((uint8_t *)t204) + 8);
            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t207 = gm_l2;
            uint64_t x210 = t206;
            uint64_t r208 = (uint64_t)(x210 - t207); bool o209 = r208 > x210;
            if (o209) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 434, 26);
            uint64_t t211 = r208;
            gm_f_truncate_ab8ltaf(t205, t211);
        }
    }
    {
        void * t212 = gm_l0;
        uint8_t t213 = GM_LD(uint8_t, ((uint8_t *)t212));
        gm_l13 = t213;
        void * t214 = gm_l0;
        gm_f_norm_2c73j8u(t214);
        uint8_t t215 = gm_l5;
        if (t215) {
            void * t216 = gm_l0;
            GM_ST(uint8_t, ((uint8_t *)t216), ((uint8_t)0));
            gm_ti32ikugr0asu t217;
            GM_ST(uint64_t, ((uint8_t *)&t217 + 0), ((uint64_t)1ULL));
            gm_l14 = t217;
            void * t218 = gm_l0;
            void * t219 = (void *)((uint8_t *)&gm_l14);
            uint64_t t220 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t221;
            GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t219 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
            gm_b0_1 t223 = gm_f_mag_add_aj3v12j((void *)NULL, cx, NULL, t218, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t224 = gm_l0;
            uint8_t t225 = gm_l13;
            GM_ST(uint8_t, ((uint8_t *)t224), t225);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shr_n0ul07t F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    gm_b16_8 gm_l4; /* l */
    uint8_t gm_l5; /* lost */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* x */
    uint8_t gm_l13; /* negative */
    gm_ti32ikugr0asu gm_l14; /* one */
    GM_STACK_CHECK(&F, 1230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l15;
    {
        void * t28 = gm_l0;
        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
        uint8_t t30 = ((t29 == ((uint64_t)0ULL)));
        if (t30) {
            gm_l15 = ((uint8_t)1);
        } else {
            uint64_t t31 = gm_l1;
            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
            gm_l15 = t32;
        }
        uint8_t t33 = gm_l15;
        if (t33) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t34 = gm_l0;
        uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)t34));
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 8);
            gm_b0_1 t38 = gm_f_reserve_nfvqel3_s3ehn79((void *)NULL, cx, NULL, t37, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint64_t t39 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 415, 14);
        uint64_t t40 = (uint64_t)(t39 / ((uint64_t)64ULL));
        gm_l2 = t40;
        uint64_t t41 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 416, 14);
        uint64_t t42 = (uint64_t)(t41 % ((uint64_t)64ULL));
        uint32_t t43 = (uint32_t)t42;
        gm_l3 = t43;
        void * t44 = gm_l0;
        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 8));
        gm_l4 = t45;
        gm_l5 = ((uint8_t)0);
        void * t46 = gm_l0;
        uint8_t t47 = GM_LD(uint8_t, ((uint8_t *)t46));
        if (t47) {
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t48 = gm_l2;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t50 = (t48 < t49 ? t48 : t49);
            gm_l6 = t50;
            {
                {
                    uint64_t t51 = gm_l7;
                    uint64_t t52 = gm_l6;
                    uint8_t t53 = (t51 < t52);
                    if (!t53) {
                        goto gm_lb15;
                    }
                    uint64_t t54 = (uint64_t)((uint64_t)t52 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb15;
                    }
                    for (;;) {
                        uint64_t t57 = gm_l7;
                        uint64_t t58 = gm_l6;
                        uint8_t t59 = (t57 < t58);
                        if (!t59) {
                            goto gm_lb1;
                        }
                        {
                            {
                                {
                                    uint64_t t60 = gm_l7;
                                    gm_l8 = t60;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t63 = gm_l8;
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t63 * 8));
                                    uint8_t t65 = (!(t64 == ((uint64_t)0ULL)));
                                    if (t65) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t66 = gm_l7;
                        uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t67;
                    }
                }
gm_lb15:;
                for (;;) {
                    uint64_t t68 = gm_l7;
                    uint64_t t69 = gm_l6;
                    uint8_t t70 = (t68 < t69);
                    if (!t70) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                uint64_t t71 = gm_l7;
                                gm_l8 = t71;
                                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t74 = gm_l8;
                                if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcoov8ipalkii5, 422, 16);
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                                uint8_t t76 = (!(t75 == ((uint64_t)0ULL)));
                                if (t76) {
                                    gm_l5 = ((uint8_t)1);
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t77 = gm_l7;
                    uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t78;
                }
            }
gm_lb1:;
            {
                {
                    uint32_t t79 = gm_l3;
                    uint8_t t80 = (t79 > ((uint32_t)0ULL));
                    if (!t80) {
                        goto gm_lb7;
                    }
                    uint64_t t81 = gm_l2;
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t83 = (t81 < t82);
                    if (!t83) {
                        goto gm_lb7;
                    }
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t86 = gm_l2;
                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t84) + (uintptr_t)t86 * 8));
                    uint32_t t88 = gm_l3;
                    unsigned __int128 n89 = (unsigned __int128)t88;
                    if (n89 >= 64) gm_trap_shift((uint64_t)n89, "u64", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t r90 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n89);
                    bool o91 = (uint64_t)(r90 >> (int)n89) != ((uint64_t)1ULL);
                    if (o91) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t t92 = r90;
                    uint64_t x95 = t92;
                    uint64_t r93 = (uint64_t)(x95 - ((uint64_t)1ULL)); bool o94 = r93 > x95;
                    if (o94) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 424, 55);
                    uint64_t t96 = r93;
                    uint64_t t97 = (uint64_t)(t87 & t96);
                    uint8_t t98 = (!(t97 == ((uint64_t)0ULL)));
                    if (!t98) {
                        goto gm_lb7;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
        }
    }
    {
        uint64_t t99 = gm_l2;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t101 = (t99 >= t100);
        if (t101) {
            void * t102 = gm_l0;
            void * t103 = (void *)(((uint8_t *)t102) + 8);
            gm_f_clear_1tf0nio(t103);
        } else {
            uint64_t t104 = gm_l2;
            gm_l10 = t104;
            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l9 = t105;
            {
                {
                    uint64_t t106 = gm_l10;
                    uint64_t t107 = gm_l9;
                    uint8_t t108 = (t106 < t107);
                    if (!t108) {
                        goto gm_lb20;
                    }
                    uint64_t t109 = (uint64_t)((uint64_t)t107 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t110 = gm_l2;
                    uint8_t t111 = (t110 <= t106);
                    if (!t111) {
                        goto gm_lb20;
                    }
                    uint64_t t112 = (uint64_t)((uint64_t)t109 - (uint64_t)t110);
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t114 = (t112 < t113);
                    if (!t114) {
                        goto gm_lb20;
                    }
                    for (;;) {
                        uint64_t t115 = gm_l10;
                        uint64_t t116 = gm_l9;
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t118 = gm_l10;
                                    gm_l11 = t118;
                                    void * t119 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t121 = gm_l11;
                                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t119) + (uintptr_t)t121 * 8));
                                    uint32_t t123 = gm_l3;
                                    unsigned __int128 n124 = (unsigned __int128)t123;
                                    if (n124 >= 64) gm_trap_shift((uint64_t)n124, "u64", gm_srcoov8ipalkii5, 430, 18);
                                    uint64_t t125 = (uint64_t)(t122 >> (int)n124);
                                    gm_l12 = t125;
                                    {
                                        {
                                            uint32_t t126 = gm_l3;
                                            uint8_t t127 = (t126 > ((uint32_t)0ULL));
                                            if (!t127) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t128 = gm_l11;
                                            uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
                                            if (o130) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                            uint64_t t131 = r129;
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint8_t t133 = (t131 < t132);
                                            if (!t133) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t134 = gm_l12;
                                            void * t135 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t137 = gm_l11;
                                            uint64_t r138; bool o139 = __builtin_add_overflow(t137, ((uint64_t)1ULL), &r138);
                                            if (o139) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                            uint64_t t140 = r138;
                                            if ((uintptr_t)t140 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t140, t136, gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t135) + (uintptr_t)t140 * 8));
                                            uint32_t t142 = gm_l3;
                                            uint32_t x145 = ((uint32_t)64ULL);
                                            uint32_t r143 = (uint32_t)(x145 - t142); bool o144 = r143 > x145;
                                            if (o144) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                            uint32_t t146 = r143;
                                            unsigned __int128 n147 = (unsigned __int128)t146;
                                            if (n147 >= 64) gm_trap_shift((uint64_t)n147, "u64", gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t148 = (uint64_t)((uint64_t)t141 << (int)n147);
                                            uint64_t t149 = (uint64_t)(t134 | t148);
                                            gm_l12 = t149;
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    void * t150 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t152 = gm_l11;
                                    uint64_t t153 = gm_l2;
                                    uint64_t t154 = (uint64_t)((uint64_t)t152 - (uint64_t)t153);
                                    uint64_t t155 = gm_l12;
                                    GM_ST(uint64_t, (((uint8_t *)t150) + (uintptr_t)t154 * 8), t155);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t156 = gm_l10;
                        uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                        gm_l10 = t157;
                    }
                }
gm_lb20:;
                for (;;) {
                    uint64_t t158 = gm_l10;
                    uint64_t t159 = gm_l9;
                    uint8_t t160 = (t158 < t159);
                    if (!t160) {
                        goto gm_lb8;
                    }
                    {
                        {
                            {
                                uint64_t t161 = gm_l10;
                                gm_l11 = t161;
                                void * t162 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t164 = gm_l11;
                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t162) + (uintptr_t)t164 * 8));
                                uint32_t t166 = gm_l3;
                                unsigned __int128 n167 = (unsigned __int128)t166;
                                if (n167 >= 64) gm_trap_shift((uint64_t)n167, "u64", gm_srcoov8ipalkii5, 430, 18);
                                uint64_t t168 = (uint64_t)(t165 >> (int)n167);
                                gm_l12 = t168;
                                {
                                    {
                                        uint32_t t169 = gm_l3;
                                        uint8_t t170 = (t169 > ((uint32_t)0ULL));
                                        if (!t170) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t171 = gm_l11;
                                        uint64_t r172; bool o173 = __builtin_add_overflow(t171, ((uint64_t)1ULL), &r172);
                                        if (o173) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                        uint64_t t174 = r172;
                                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint8_t t176 = (t174 < t175);
                                        if (!t176) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t177 = gm_l12;
                                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t180 = gm_l11;
                                        uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                                        if (o182) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                        uint64_t t183 = r181;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t183, t179, gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)t178) + (uintptr_t)t183 * 8));
                                        uint32_t t185 = gm_l3;
                                        uint32_t x188 = ((uint32_t)64ULL);
                                        uint32_t r186 = (uint32_t)(x188 - t185); bool o187 = r186 > x188;
                                        if (o187) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                        uint32_t t189 = r186;
                                        unsigned __int128 n190 = (unsigned __int128)t189;
                                        if (n190 >= 64) gm_trap_shift((uint64_t)n190, "u64", gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t191 = (uint64_t)((uint64_t)t184 << (int)n190);
                                        uint64_t t192 = (uint64_t)(t177 | t191);
                                        gm_l12 = t192;
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                void * t193 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t195 = gm_l11;
                                uint64_t t196 = gm_l2;
                                uint64_t x199 = t195;
                                uint64_t r197 = (uint64_t)(x199 - t196); bool o198 = r197 > x199;
                                if (o198) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 432, 15);
                                uint64_t t200 = r197;
                                if ((uintptr_t)t200 >= (uintptr_t)(t194)) gm_trap_index((uintptr_t)t200, t194, gm_srcoov8ipalkii5, 432, 13);
                                uint64_t t201 = gm_l12;
                                GM_ST(uint64_t, (((uint8_t *)t193) + (uintptr_t)t200 * 8), t201);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t202 = gm_l10;
                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t203;
                }
            }
gm_lb8:;
            void * t204 = gm_l0;
            void * t205 = (void *)(((uint8_t *)t204) + 8);
            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t207 = gm_l2;
            uint64_t x210 = t206;
            uint64_t r208 = (uint64_t)(x210 - t207); bool o209 = r208 > x210;
            if (o209) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 434, 26);
            uint64_t t211 = r208;
            gm_f_truncate_ab8ltaf(t205, t211);
        }
    }
    {
        void * t212 = gm_l0;
        uint8_t t213 = GM_LD(uint8_t, ((uint8_t *)t212));
        gm_l13 = t213;
        void * t214 = gm_l0;
        gm_f_norm_2c73j8u(t214);
        uint8_t t215 = gm_l5;
        if (t215) {
            void * t216 = gm_l0;
            GM_ST(uint8_t, ((uint8_t *)t216), ((uint8_t)0));
            gm_ti32ikugr0asu t217;
            GM_ST(uint64_t, ((uint8_t *)&t217 + 0), ((uint64_t)1ULL));
            gm_l14 = t217;
            void * t218 = gm_l0;
            void * t219 = (void *)((uint8_t *)&gm_l14);
            uint64_t t220 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t221;
            GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t219 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
            gm_b0_1 t223 = gm_f_mag_add_aj3v12j_s3ehn79((void *)NULL, cx, NULL, t218, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t224 = gm_l0;
            uint8_t t225 = gm_l13;
            GM_ST(uint8_t, ((uint8_t *)t224), t225);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shr_n0ul07t F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    gm_b16_8 gm_l4; /* l */
    uint8_t gm_l5; /* lost */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* x */
    uint8_t gm_l13; /* negative */
    gm_ti32ikugr0asu gm_l14; /* one */
    GM_STACK_CHECK(&F, 1230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l15;
    {
        void * t28 = gm_l0;
        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
        uint8_t t30 = ((t29 == ((uint64_t)0ULL)));
        if (t30) {
            gm_l15 = ((uint8_t)1);
        } else {
            uint64_t t31 = gm_l1;
            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
            gm_l15 = t32;
        }
        uint8_t t33 = gm_l15;
        if (t33) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t34 = gm_l0;
        uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)t34));
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 8);
            gm_b0_1 t38 = gm_f_reserve_nfvqel3_s8bq5vr((void *)NULL, cx, NULL, t37, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint64_t t39 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 415, 14);
        uint64_t t40 = (uint64_t)(t39 / ((uint64_t)64ULL));
        gm_l2 = t40;
        uint64_t t41 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 416, 14);
        uint64_t t42 = (uint64_t)(t41 % ((uint64_t)64ULL));
        uint32_t t43 = (uint32_t)t42;
        gm_l3 = t43;
        void * t44 = gm_l0;
        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 8));
        gm_l4 = t45;
        gm_l5 = ((uint8_t)0);
        void * t46 = gm_l0;
        uint8_t t47 = GM_LD(uint8_t, ((uint8_t *)t46));
        if (t47) {
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t48 = gm_l2;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t50 = (t48 < t49 ? t48 : t49);
            gm_l6 = t50;
            {
                {
                    uint64_t t51 = gm_l7;
                    uint64_t t52 = gm_l6;
                    uint8_t t53 = (t51 < t52);
                    if (!t53) {
                        goto gm_lb15;
                    }
                    uint64_t t54 = (uint64_t)((uint64_t)t52 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb15;
                    }
                    for (;;) {
                        uint64_t t57 = gm_l7;
                        uint64_t t58 = gm_l6;
                        uint8_t t59 = (t57 < t58);
                        if (!t59) {
                            goto gm_lb1;
                        }
                        {
                            {
                                {
                                    uint64_t t60 = gm_l7;
                                    gm_l8 = t60;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t63 = gm_l8;
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t63 * 8));
                                    uint8_t t65 = (!(t64 == ((uint64_t)0ULL)));
                                    if (t65) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t66 = gm_l7;
                        uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t67;
                    }
                }
gm_lb15:;
                for (;;) {
                    uint64_t t68 = gm_l7;
                    uint64_t t69 = gm_l6;
                    uint8_t t70 = (t68 < t69);
                    if (!t70) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                uint64_t t71 = gm_l7;
                                gm_l8 = t71;
                                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t74 = gm_l8;
                                if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcoov8ipalkii5, 422, 16);
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                                uint8_t t76 = (!(t75 == ((uint64_t)0ULL)));
                                if (t76) {
                                    gm_l5 = ((uint8_t)1);
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t77 = gm_l7;
                    uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t78;
                }
            }
gm_lb1:;
            {
                {
                    uint32_t t79 = gm_l3;
                    uint8_t t80 = (t79 > ((uint32_t)0ULL));
                    if (!t80) {
                        goto gm_lb7;
                    }
                    uint64_t t81 = gm_l2;
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t83 = (t81 < t82);
                    if (!t83) {
                        goto gm_lb7;
                    }
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t86 = gm_l2;
                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t84) + (uintptr_t)t86 * 8));
                    uint32_t t88 = gm_l3;
                    unsigned __int128 n89 = (unsigned __int128)t88;
                    if (n89 >= 64) gm_trap_shift((uint64_t)n89, "u64", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t r90 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n89);
                    bool o91 = (uint64_t)(r90 >> (int)n89) != ((uint64_t)1ULL);
                    if (o91) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t t92 = r90;
                    uint64_t x95 = t92;
                    uint64_t r93 = (uint64_t)(x95 - ((uint64_t)1ULL)); bool o94 = r93 > x95;
                    if (o94) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 424, 55);
                    uint64_t t96 = r93;
                    uint64_t t97 = (uint64_t)(t87 & t96);
                    uint8_t t98 = (!(t97 == ((uint64_t)0ULL)));
                    if (!t98) {
                        goto gm_lb7;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
        }
    }
    {
        uint64_t t99 = gm_l2;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t101 = (t99 >= t100);
        if (t101) {
            void * t102 = gm_l0;
            void * t103 = (void *)(((uint8_t *)t102) + 8);
            gm_f_clear_1tf0nio(t103);
        } else {
            uint64_t t104 = gm_l2;
            gm_l10 = t104;
            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l9 = t105;
            {
                {
                    uint64_t t106 = gm_l10;
                    uint64_t t107 = gm_l9;
                    uint8_t t108 = (t106 < t107);
                    if (!t108) {
                        goto gm_lb20;
                    }
                    uint64_t t109 = (uint64_t)((uint64_t)t107 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t110 = gm_l2;
                    uint8_t t111 = (t110 <= t106);
                    if (!t111) {
                        goto gm_lb20;
                    }
                    uint64_t t112 = (uint64_t)((uint64_t)t109 - (uint64_t)t110);
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t114 = (t112 < t113);
                    if (!t114) {
                        goto gm_lb20;
                    }
                    for (;;) {
                        uint64_t t115 = gm_l10;
                        uint64_t t116 = gm_l9;
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t118 = gm_l10;
                                    gm_l11 = t118;
                                    void * t119 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t121 = gm_l11;
                                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t119) + (uintptr_t)t121 * 8));
                                    uint32_t t123 = gm_l3;
                                    unsigned __int128 n124 = (unsigned __int128)t123;
                                    if (n124 >= 64) gm_trap_shift((uint64_t)n124, "u64", gm_srcoov8ipalkii5, 430, 18);
                                    uint64_t t125 = (uint64_t)(t122 >> (int)n124);
                                    gm_l12 = t125;
                                    {
                                        {
                                            uint32_t t126 = gm_l3;
                                            uint8_t t127 = (t126 > ((uint32_t)0ULL));
                                            if (!t127) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t128 = gm_l11;
                                            uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
                                            if (o130) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                            uint64_t t131 = r129;
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint8_t t133 = (t131 < t132);
                                            if (!t133) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t134 = gm_l12;
                                            void * t135 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t137 = gm_l11;
                                            uint64_t r138; bool o139 = __builtin_add_overflow(t137, ((uint64_t)1ULL), &r138);
                                            if (o139) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                            uint64_t t140 = r138;
                                            if ((uintptr_t)t140 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t140, t136, gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t135) + (uintptr_t)t140 * 8));
                                            uint32_t t142 = gm_l3;
                                            uint32_t x145 = ((uint32_t)64ULL);
                                            uint32_t r143 = (uint32_t)(x145 - t142); bool o144 = r143 > x145;
                                            if (o144) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                            uint32_t t146 = r143;
                                            unsigned __int128 n147 = (unsigned __int128)t146;
                                            if (n147 >= 64) gm_trap_shift((uint64_t)n147, "u64", gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t148 = (uint64_t)((uint64_t)t141 << (int)n147);
                                            uint64_t t149 = (uint64_t)(t134 | t148);
                                            gm_l12 = t149;
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    void * t150 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t152 = gm_l11;
                                    uint64_t t153 = gm_l2;
                                    uint64_t t154 = (uint64_t)((uint64_t)t152 - (uint64_t)t153);
                                    uint64_t t155 = gm_l12;
                                    GM_ST(uint64_t, (((uint8_t *)t150) + (uintptr_t)t154 * 8), t155);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t156 = gm_l10;
                        uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                        gm_l10 = t157;
                    }
                }
gm_lb20:;
                for (;;) {
                    uint64_t t158 = gm_l10;
                    uint64_t t159 = gm_l9;
                    uint8_t t160 = (t158 < t159);
                    if (!t160) {
                        goto gm_lb8;
                    }
                    {
                        {
                            {
                                uint64_t t161 = gm_l10;
                                gm_l11 = t161;
                                void * t162 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t164 = gm_l11;
                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t162) + (uintptr_t)t164 * 8));
                                uint32_t t166 = gm_l3;
                                unsigned __int128 n167 = (unsigned __int128)t166;
                                if (n167 >= 64) gm_trap_shift((uint64_t)n167, "u64", gm_srcoov8ipalkii5, 430, 18);
                                uint64_t t168 = (uint64_t)(t165 >> (int)n167);
                                gm_l12 = t168;
                                {
                                    {
                                        uint32_t t169 = gm_l3;
                                        uint8_t t170 = (t169 > ((uint32_t)0ULL));
                                        if (!t170) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t171 = gm_l11;
                                        uint64_t r172; bool o173 = __builtin_add_overflow(t171, ((uint64_t)1ULL), &r172);
                                        if (o173) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                        uint64_t t174 = r172;
                                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint8_t t176 = (t174 < t175);
                                        if (!t176) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t177 = gm_l12;
                                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t180 = gm_l11;
                                        uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                                        if (o182) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                        uint64_t t183 = r181;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t183, t179, gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)t178) + (uintptr_t)t183 * 8));
                                        uint32_t t185 = gm_l3;
                                        uint32_t x188 = ((uint32_t)64ULL);
                                        uint32_t r186 = (uint32_t)(x188 - t185); bool o187 = r186 > x188;
                                        if (o187) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                        uint32_t t189 = r186;
                                        unsigned __int128 n190 = (unsigned __int128)t189;
                                        if (n190 >= 64) gm_trap_shift((uint64_t)n190, "u64", gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t191 = (uint64_t)((uint64_t)t184 << (int)n190);
                                        uint64_t t192 = (uint64_t)(t177 | t191);
                                        gm_l12 = t192;
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                void * t193 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t195 = gm_l11;
                                uint64_t t196 = gm_l2;
                                uint64_t x199 = t195;
                                uint64_t r197 = (uint64_t)(x199 - t196); bool o198 = r197 > x199;
                                if (o198) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 432, 15);
                                uint64_t t200 = r197;
                                if ((uintptr_t)t200 >= (uintptr_t)(t194)) gm_trap_index((uintptr_t)t200, t194, gm_srcoov8ipalkii5, 432, 13);
                                uint64_t t201 = gm_l12;
                                GM_ST(uint64_t, (((uint8_t *)t193) + (uintptr_t)t200 * 8), t201);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t202 = gm_l10;
                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t203;
                }
            }
gm_lb8:;
            void * t204 = gm_l0;
            void * t205 = (void *)(((uint8_t *)t204) + 8);
            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t207 = gm_l2;
            uint64_t x210 = t206;
            uint64_t r208 = (uint64_t)(x210 - t207); bool o209 = r208 > x210;
            if (o209) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 434, 26);
            uint64_t t211 = r208;
            gm_f_truncate_ab8ltaf(t205, t211);
        }
    }
    {
        void * t212 = gm_l0;
        uint8_t t213 = GM_LD(uint8_t, ((uint8_t *)t212));
        gm_l13 = t213;
        void * t214 = gm_l0;
        gm_f_norm_2c73j8u(t214);
        uint8_t t215 = gm_l5;
        if (t215) {
            void * t216 = gm_l0;
            GM_ST(uint8_t, ((uint8_t *)t216), ((uint8_t)0));
            gm_ti32ikugr0asu t217;
            GM_ST(uint64_t, ((uint8_t *)&t217 + 0), ((uint64_t)1ULL));
            gm_l14 = t217;
            void * t218 = gm_l0;
            void * t219 = (void *)((uint8_t *)&gm_l14);
            uint64_t t220 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t221;
            GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t219 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
            gm_b0_1 t223 = gm_f_mag_add_aj3v12j_s8bq5vr((void *)NULL, cx, NULL, t218, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t224 = gm_l0;
            uint8_t t225 = gm_l13;
            GM_ST(uint8_t, ((uint8_t *)t224), t225);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_shr_n0ul07t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_shr_n0ul07t F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint32_t gm_l3; /* bits */
    gm_b16_8 gm_l4; /* l */
    uint8_t gm_l5; /* lost */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* x */
    uint8_t gm_l13; /* negative */
    gm_ti32ikugr0asu gm_l14; /* one */
    GM_STACK_CHECK(&F, 1230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l15;
    {
        void * t28 = gm_l0;
        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
        uint8_t t30 = ((t29 == ((uint64_t)0ULL)));
        if (t30) {
            gm_l15 = ((uint8_t)1);
        } else {
            uint64_t t31 = gm_l1;
            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
            gm_l15 = t32;
        }
        uint8_t t33 = gm_l15;
        if (t33) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t34 = gm_l0;
        uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)t34));
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 8);
            gm_b0_1 t38 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t37, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint64_t t39 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 415, 14);
        uint64_t t40 = (uint64_t)(t39 / ((uint64_t)64ULL));
        gm_l2 = t40;
        uint64_t t41 = gm_l1;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 416, 14);
        uint64_t t42 = (uint64_t)(t41 % ((uint64_t)64ULL));
        uint32_t t43 = (uint32_t)t42;
        gm_l3 = t43;
        void * t44 = gm_l0;
        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 8));
        gm_l4 = t45;
        gm_l5 = ((uint8_t)0);
        void * t46 = gm_l0;
        uint8_t t47 = GM_LD(uint8_t, ((uint8_t *)t46));
        if (t47) {
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t48 = gm_l2;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t50 = (t48 < t49 ? t48 : t49);
            gm_l6 = t50;
            {
                {
                    uint64_t t51 = gm_l7;
                    uint64_t t52 = gm_l6;
                    uint8_t t53 = (t51 < t52);
                    if (!t53) {
                        goto gm_lb15;
                    }
                    uint64_t t54 = (uint64_t)((uint64_t)t52 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb15;
                    }
                    for (;;) {
                        uint64_t t57 = gm_l7;
                        uint64_t t58 = gm_l6;
                        uint8_t t59 = (t57 < t58);
                        if (!t59) {
                            goto gm_lb1;
                        }
                        {
                            {
                                {
                                    uint64_t t60 = gm_l7;
                                    gm_l8 = t60;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t63 = gm_l8;
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t63 * 8));
                                    uint8_t t65 = (!(t64 == ((uint64_t)0ULL)));
                                    if (t65) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t66 = gm_l7;
                        uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t67;
                    }
                }
gm_lb15:;
                for (;;) {
                    uint64_t t68 = gm_l7;
                    uint64_t t69 = gm_l6;
                    uint8_t t70 = (t68 < t69);
                    if (!t70) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                uint64_t t71 = gm_l7;
                                gm_l8 = t71;
                                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t74 = gm_l8;
                                if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcoov8ipalkii5, 422, 16);
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                                uint8_t t76 = (!(t75 == ((uint64_t)0ULL)));
                                if (t76) {
                                    gm_l5 = ((uint8_t)1);
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 421, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t77 = gm_l7;
                    uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t78;
                }
            }
gm_lb1:;
            {
                {
                    uint32_t t79 = gm_l3;
                    uint8_t t80 = (t79 > ((uint32_t)0ULL));
                    if (!t80) {
                        goto gm_lb7;
                    }
                    uint64_t t81 = gm_l2;
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t83 = (t81 < t82);
                    if (!t83) {
                        goto gm_lb7;
                    }
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t86 = gm_l2;
                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t84) + (uintptr_t)t86 * 8));
                    uint32_t t88 = gm_l3;
                    unsigned __int128 n89 = (unsigned __int128)t88;
                    if (n89 >= 64) gm_trap_shift((uint64_t)n89, "u64", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t r90 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n89);
                    bool o91 = (uint64_t)(r90 >> (int)n89) != ((uint64_t)1ULL);
                    if (o91) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 424, 56);
                    uint64_t t92 = r90;
                    uint64_t x95 = t92;
                    uint64_t r93 = (uint64_t)(x95 - ((uint64_t)1ULL)); bool o94 = r93 > x95;
                    if (o94) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 424, 55);
                    uint64_t t96 = r93;
                    uint64_t t97 = (uint64_t)(t87 & t96);
                    uint8_t t98 = (!(t97 == ((uint64_t)0ULL)));
                    if (!t98) {
                        goto gm_lb7;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
        }
    }
    {
        uint64_t t99 = gm_l2;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t101 = (t99 >= t100);
        if (t101) {
            void * t102 = gm_l0;
            void * t103 = (void *)(((uint8_t *)t102) + 8);
            gm_f_clear_1tf0nio(t103);
        } else {
            uint64_t t104 = gm_l2;
            gm_l10 = t104;
            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l9 = t105;
            {
                {
                    uint64_t t106 = gm_l10;
                    uint64_t t107 = gm_l9;
                    uint8_t t108 = (t106 < t107);
                    if (!t108) {
                        goto gm_lb20;
                    }
                    uint64_t t109 = (uint64_t)((uint64_t)t107 - (uint64_t)((uint64_t)1ULL));
                    uint64_t t110 = gm_l2;
                    uint8_t t111 = (t110 <= t106);
                    if (!t111) {
                        goto gm_lb20;
                    }
                    uint64_t t112 = (uint64_t)((uint64_t)t109 - (uint64_t)t110);
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t114 = (t112 < t113);
                    if (!t114) {
                        goto gm_lb20;
                    }
                    for (;;) {
                        uint64_t t115 = gm_l10;
                        uint64_t t116 = gm_l9;
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t118 = gm_l10;
                                    gm_l11 = t118;
                                    void * t119 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t121 = gm_l11;
                                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t119) + (uintptr_t)t121 * 8));
                                    uint32_t t123 = gm_l3;
                                    unsigned __int128 n124 = (unsigned __int128)t123;
                                    if (n124 >= 64) gm_trap_shift((uint64_t)n124, "u64", gm_srcoov8ipalkii5, 430, 18);
                                    uint64_t t125 = (uint64_t)(t122 >> (int)n124);
                                    gm_l12 = t125;
                                    {
                                        {
                                            uint32_t t126 = gm_l3;
                                            uint8_t t127 = (t126 > ((uint32_t)0ULL));
                                            if (!t127) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t128 = gm_l11;
                                            uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
                                            if (o130) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                            uint64_t t131 = r129;
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint8_t t133 = (t131 < t132);
                                            if (!t133) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t134 = gm_l12;
                                            void * t135 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t137 = gm_l11;
                                            uint64_t r138; bool o139 = __builtin_add_overflow(t137, ((uint64_t)1ULL), &r138);
                                            if (o139) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                            uint64_t t140 = r138;
                                            if ((uintptr_t)t140 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t140, t136, gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t135) + (uintptr_t)t140 * 8));
                                            uint32_t t142 = gm_l3;
                                            uint32_t x145 = ((uint32_t)64ULL);
                                            uint32_t r143 = (uint32_t)(x145 - t142); bool o144 = r143 > x145;
                                            if (o144) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                            uint32_t t146 = r143;
                                            unsigned __int128 n147 = (unsigned __int128)t146;
                                            if (n147 >= 64) gm_trap_shift((uint64_t)n147, "u64", gm_srcoov8ipalkii5, 431, 50);
                                            uint64_t t148 = (uint64_t)((uint64_t)t141 << (int)n147);
                                            uint64_t t149 = (uint64_t)(t134 | t148);
                                            gm_l12 = t149;
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    void * t150 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t152 = gm_l11;
                                    uint64_t t153 = gm_l2;
                                    uint64_t t154 = (uint64_t)((uint64_t)t152 - (uint64_t)t153);
                                    uint64_t t155 = gm_l12;
                                    GM_ST(uint64_t, (((uint8_t *)t150) + (uintptr_t)t154 * 8), t155);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t156 = gm_l10;
                        uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                        gm_l10 = t157;
                    }
                }
gm_lb20:;
                for (;;) {
                    uint64_t t158 = gm_l10;
                    uint64_t t159 = gm_l9;
                    uint8_t t160 = (t158 < t159);
                    if (!t160) {
                        goto gm_lb8;
                    }
                    {
                        {
                            {
                                uint64_t t161 = gm_l10;
                                gm_l11 = t161;
                                void * t162 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t164 = gm_l11;
                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t162) + (uintptr_t)t164 * 8));
                                uint32_t t166 = gm_l3;
                                unsigned __int128 n167 = (unsigned __int128)t166;
                                if (n167 >= 64) gm_trap_shift((uint64_t)n167, "u64", gm_srcoov8ipalkii5, 430, 18);
                                uint64_t t168 = (uint64_t)(t165 >> (int)n167);
                                gm_l12 = t168;
                                {
                                    {
                                        uint32_t t169 = gm_l3;
                                        uint8_t t170 = (t169 > ((uint32_t)0ULL));
                                        if (!t170) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t171 = gm_l11;
                                        uint64_t r172; bool o173 = __builtin_add_overflow(t171, ((uint64_t)1ULL), &r172);
                                        if (o173) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 29);
                                        uint64_t t174 = r172;
                                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint8_t t176 = (t174 < t175);
                                        if (!t176) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t177 = gm_l12;
                                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t180 = gm_l11;
                                        uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                                        if (o182) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 431, 52);
                                        uint64_t t183 = r181;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t183, t179, gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)t178) + (uintptr_t)t183 * 8));
                                        uint32_t t185 = gm_l3;
                                        uint32_t x188 = ((uint32_t)64ULL);
                                        uint32_t r186 = (uint32_t)(x188 - t185); bool o187 = r186 > x188;
                                        if (o187) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 431, 64);
                                        uint32_t t189 = r186;
                                        unsigned __int128 n190 = (unsigned __int128)t189;
                                        if (n190 >= 64) gm_trap_shift((uint64_t)n190, "u64", gm_srcoov8ipalkii5, 431, 50);
                                        uint64_t t191 = (uint64_t)((uint64_t)t184 << (int)n190);
                                        uint64_t t192 = (uint64_t)(t177 | t191);
                                        gm_l12 = t192;
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                void * t193 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t195 = gm_l11;
                                uint64_t t196 = gm_l2;
                                uint64_t x199 = t195;
                                uint64_t r197 = (uint64_t)(x199 - t196); bool o198 = r197 > x199;
                                if (o198) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 432, 15);
                                uint64_t t200 = r197;
                                if ((uintptr_t)t200 >= (uintptr_t)(t194)) gm_trap_index((uintptr_t)t200, t194, gm_srcoov8ipalkii5, 432, 13);
                                uint64_t t201 = gm_l12;
                                GM_ST(uint64_t, (((uint8_t *)t193) + (uintptr_t)t200 * 8), t201);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 429, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t202 = gm_l10;
                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t203;
                }
            }
gm_lb8:;
            void * t204 = gm_l0;
            void * t205 = (void *)(((uint8_t *)t204) + 8);
            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t207 = gm_l2;
            uint64_t x210 = t206;
            uint64_t r208 = (uint64_t)(x210 - t207); bool o209 = r208 > x210;
            if (o209) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 434, 26);
            uint64_t t211 = r208;
            gm_f_truncate_ab8ltaf(t205, t211);
        }
    }
    {
        void * t212 = gm_l0;
        uint8_t t213 = GM_LD(uint8_t, ((uint8_t *)t212));
        gm_l13 = t213;
        void * t214 = gm_l0;
        gm_f_norm_2c73j8u(t214);
        uint8_t t215 = gm_l5;
        if (t215) {
            void * t216 = gm_l0;
            GM_ST(uint8_t, ((uint8_t *)t216), ((uint8_t)0));
            gm_ti32ikugr0asu t217;
            GM_ST(uint64_t, ((uint8_t *)&t217 + 0), ((uint64_t)1ULL));
            gm_l14 = t217;
            void * t218 = gm_l0;
            void * t219 = (void *)((uint8_t *)&gm_l14);
            uint64_t t220 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t221;
            GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t219 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
            gm_b0_1 t223 = gm_f_mag_add_aj3v12j_sso7d0d((void *)NULL, cx, NULL, t218, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t224 = gm_l0;
            uint8_t t225 = gm_l13;
            GM_ST(uint8_t, ((uint8_t *)t224), t225);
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
extern __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0);
__attribute__((aligned(4))) int32_t gm_f_sign_ifheigi_c(gm_tbci5ospk5nnn a0) { return gm_f_sign_ifheigi(&a0); }
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sbtb0nb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_seekqe9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sihmrkv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sjsa68r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_srql3mo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) double gm_f_to_f64_8igh421(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_f64_8igh421 F;
    uint64_t gm_l1; /* bits */
    uint64_t gm_l2; /* top */
    uint64_t gm_l3; /* shift */
    uint64_t gm_l4; /* limb */
    uint32_t gm_l5; /* off */
    gm_closure gm_l7; /* word */
    unsigned __int128 gm_l8; /* wide */
    uint8_t gm_l9; /* sticky */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    double gm_l13; /* x */
    GM_STACK_CHECK(&F, 871u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l14;
    double gm_l15;
    double gm_l16;
    uint64_t t7 = gm_f_bit_len_d9k8v6t(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    gm_l1 = t7;
    uint64_t t8 = gm_l1;
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        F.ret = ((double)0e0);
        goto gm_fret;
    }
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t10 = gm_l1;
    uint8_t t11 = (t10 <= ((uint64_t)64ULL));
    if (t11) {
        {
            gm_tbci5ospk5nnn t12 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
            gm_f_low128_j3ssqrq((void *)&gm_l14, &t12);
        }
        uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
        if (!t13) gm_trap("unwrap of null", gm_srcoov8ipalkii5, 251, 15);
        unsigned __int128 t14 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l14));
        uint64_t t15 = (uint64_t)t14;
        gm_l2 = t15;
    } else {
        uint64_t t16 = gm_l1;
        uint64_t x19 = t16;
        uint64_t r17 = (uint64_t)(x19 - ((uint64_t)64ULL)); bool o18 = r17 > x19;
        if (o18) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 255, 17);
        uint64_t t20 = r17;
        gm_l3 = t20;
        uint64_t t21 = gm_l3;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 256, 17);
        uint64_t t22 = (uint64_t)(t21 / ((uint64_t)64ULL));
        gm_l4 = t22;
        uint64_t t23 = gm_l3;
        if (((uint64_t)64ULL) == 0) gm_trap("division by zero", gm_srcoov8ipalkii5, 257, 17);
        uint64_t t24 = (uint64_t)(t23 % ((uint64_t)64ULL));
        uint32_t t25 = (uint32_t)t24;
        gm_l5 = t25;
        gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
        F.l6 = t26;
        gm_closure t27 = ((gm_closure){(void *)gm_f_word_om88he3, (void *)&F.h, cx});
        gm_l7 = t27;
        gm_closure t28 = gm_l7;
        uint64_t t29 = gm_l4;
        uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
        if (o31) gm_trap("integer overflow in `+`", gm_srcoov8ipalkii5, 260, 23);
        uint64_t t32 = r30;
        gm_closure t33 = t28;
        gm_node *ccx34 = t33.cx;
        void * t35 = t33.code;
        unsigned __int128 t36;
        if (GM_PTR_TAGGED(t35)) {
            t36 = ((unsigned __int128 (*)(uint64_t))GM_PTR_UNTAG(t35))(t32);
        } else {
            t36 = ((unsigned __int128 (*)(void *, gm_node *, gm_node *, uint64_t))t35)(t33.env, ccx34, NULL, t32);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 n37 = (unsigned __int128)((uint64_t)64ULL);
        if (n37 >= 128) gm_trap_shift((uint64_t)n37, "u128", gm_srcoov8ipalkii5, 260, 18);
        unsigned __int128 r38 = (unsigned __int128)((unsigned __int128)t36 << (int)n37);
        bool o39 = (unsigned __int128)(r38 >> (int)n37) != t36;
        if (o39) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 260, 18);
        unsigned __int128 t40 = r38;
        gm_closure t41 = gm_l7;
        uint64_t t42 = gm_l4;
        gm_closure t43 = t41;
        gm_node *ccx44 = t43.cx;
        void * t45 = t43.code;
        unsigned __int128 t46;
        if (GM_PTR_TAGGED(t45)) {
            t46 = ((unsigned __int128 (*)(uint64_t))GM_PTR_UNTAG(t45))(t42);
        } else {
            t46 = ((unsigned __int128 (*)(void *, gm_node *, gm_node *, uint64_t))t45)(t43.env, ccx44, NULL, t42);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 t47 = (unsigned __int128)(t40 | t46);
        gm_l8 = t47;
        unsigned __int128 t48 = gm_l8;
        uint32_t t49 = gm_l5;
        unsigned __int128 n50 = (unsigned __int128)t49;
        if (n50 >= 128) gm_trap_shift((uint64_t)n50, "u128", gm_srcoov8ipalkii5, 261, 16);
        unsigned __int128 t51 = (unsigned __int128)(t48 >> (int)n50);
        uint64_t t52 = (uint64_t)t51;
        gm_l2 = t52;
        unsigned __int128 t53 = gm_l8;
        uint32_t t54 = gm_l5;
        unsigned __int128 n55 = (unsigned __int128)t54;
        if (n55 >= 128) gm_trap_shift((uint64_t)n55, "u128", gm_srcoov8ipalkii5, 262, 29);
        unsigned __int128 r56 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n55);
        bool o57 = (unsigned __int128)(r56 >> (int)n55) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o57) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 262, 29);
        unsigned __int128 t58 = r56;
        unsigned __int128 x61 = t58;
        unsigned __int128 r59 = (unsigned __int128)(x61 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o60 = r59 > x61;
        if (o60) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 262, 28);
        unsigned __int128 t62 = r59;
        unsigned __int128 t63 = (unsigned __int128)(t53 & t62);
        uint8_t t64 = (!(t63 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
        gm_l9 = t64;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t65 = gm_l4;
        gm_l10 = t65;
        {
            for (;;) {
                uint64_t t67 = gm_l11;
                uint64_t t68 = gm_l10;
                uint8_t t69 = (t67 < t68);
                if (!t69) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t70 = gm_l11;
                            gm_l12 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&F.l6));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                            uint64_t t73 = gm_l12;
                            if ((uintptr_t)t73 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t73, t72, gm_srcoov8ipalkii5, 264, 16);
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8));
                            uint8_t t75 = (!(t74 == ((uint64_t)0ULL)));
                            if (t75) {
                                gm_l9 = ((uint8_t)1);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoov8ipalkii5, 263, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t76 = gm_l11;
                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t77;
            }
        }
gm_lb1:;
        uint8_t t78 = gm_l9;
        if (t78) {
            uint64_t t79 = gm_l2;
            uint64_t t80 = (uint64_t)(t79 | ((uint64_t)1ULL));
            gm_l2 = t80;
        }
    }
    uint64_t t81 = gm_l3;
    uint8_t t82 = (t81 > ((uint64_t)2000ULL));
    if (t82) {
        uint8_t t83 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t83) {
            double t84 = -((double)__builtin_inf());
            gm_l15 = t84;
        } else {
            gm_l15 = ((double)__builtin_inf());
        }
        double t85 = gm_l15;
        F.ret = t85;
        goto gm_fret;
    }
    uint64_t t86 = gm_l2;
    double t87 = (double)(t86);
    uint64_t t88 = gm_l3;
    int32_t t89 = (int32_t)t88;
    double t90 = gm_f_ldexp_tq378pd(t87, t89);
    gm_l13 = t90;
    uint8_t t91 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t91) {
        double t92 = gm_l13;
        double t93 = -t92;
        gm_l16 = t93;
    } else {
        double t94 = gm_l13;
        gm_l16 = t94;
    }
    double t95 = gm_l16;
    F.ret = t95;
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
__attribute__((aligned(4))) double gm_f_to_f64_8igh421_c(gm_tbci5ospk5nnn a0) { return gm_f_to_f64_8igh421(&a0); }
inline __attribute__((aligned(4))) void gm_f_to_i128_4k46qfq(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i128_4k46qfq F;
    unsigned __int128 gm_l1; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 323u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_low128_j3ssqrq((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        memset(&(*(gm_ta24rd13gupia *)gm_out), 0, sizeof (*(gm_ta24rd13gupia *)gm_out));
        goto gm_fdone;
    }
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t5) {
        unsigned __int128 t6 = gm_l1;
        unsigned __int128 n7 = (unsigned __int128)((uint64_t)127ULL);
        if (n7 >= 128) gm_trap_shift((uint64_t)n7, "u128", gm_srcoov8ipalkii5, 222, 16);
        unsigned __int128 r8 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n7);
        bool o9 = (unsigned __int128)(r8 >> (int)n7) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o9) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 222, 16);
        unsigned __int128 t10 = r8;
        uint8_t t11 = (t6 > t10);
        if (t11) {
            memset(&(*(gm_ta24rd13gupia *)gm_out), 0, sizeof (*(gm_ta24rd13gupia *)gm_out));
            goto gm_fdone;
        }
        unsigned __int128 t12 = gm_l1;
        unsigned __int128 t13 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t12);
        __int128 t14;
        memset(&t14, 0, sizeof t14); memcpy(&t14, ((uint8_t *)&t13), sizeof t14 < 16 ? sizeof t14 : 16);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 20, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 24, 0);
        GM_ST(__int128, ((uint8_t *)&(*(gm_ta24rd13gupia *)gm_out)), t14);
        ((uint8_t *)&(*(gm_ta24rd13gupia *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        unsigned __int128 t15 = gm_l1;
        gm_ta24rd13gupia t16;
        __int128 t17 = (__int128)t15;
        gm_ta24rd13gupia t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 20, 0);
        GM_ST(uint64_t, (uint8_t *)&t18 + 24, 0);
        GM_ST(__int128, ((uint8_t *)&t18), t17);
        ((uint8_t *)&t18)[16] = 1;
        gm_ta24rd13gupia t19;
        memset(&t19, 0, sizeof t19);
        t16 = ((unsigned __int128)(t15) <= (((unsigned __int128)9223372036854775807ULL << 64) | 18446744073709551615ULL)) ? t18 : t19;
        memmove(gm_out, ((uint8_t *)&t16), 32);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_ta24rd13gupia gm_f_to_i128_4k46qfq_c(gm_tbci5ospk5nnn a0) { gm_ta24rd13gupia gm_r; gm_f_to_i128_4k46qfq(&gm_r, &a0); return gm_r; }
extern __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_hbv6udc(const void * a0);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_hbv6udc_c(gm_tbci5ospk5nnn a0) { return gm_f_to_i64_hbv6udc(&a0); }
extern __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_to_u128_6mpj0l5_c(gm_tbci5ospk5nnn a0) { gm_t9p38b040grms gm_r; gm_f_to_u128_6mpj0l5(&gm_r, &a0); return gm_r; }
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is_c(gm_tbci5ospk5nnn a0) { return gm_f_to_u64_r5ea3is(&a0); }
extern __attribute__((aligned(4))) unsigned __int128 gm_f_word_om88he3(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wrap_u128_tai5qlf F;
    gm_b16_8 gm_l1; /* l */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 307u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 gm_l3;
    gm_b16_8 t2 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_l1 = t2;
    gm_l2 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)0ULL) * 8));
        unsigned __int128 t8 = (unsigned __int128)t7;
        gm_l2 = t8;
    }
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t10 = (t9 > ((uint64_t)1ULL));
    if (t10) {
        unsigned __int128 t11 = gm_l2;
        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t12) + (uintptr_t)((uint64_t)1ULL) * 8));
        unsigned __int128 t15 = (unsigned __int128)t14;
        unsigned __int128 n16 = (unsigned __int128)((uint64_t)64ULL);
        if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srcoov8ipalkii5, 240, 25);
        unsigned __int128 r17 = (unsigned __int128)((unsigned __int128)t15 << (int)n16);
        bool o18 = (unsigned __int128)(r17 >> (int)n16) != t15;
        if (o18) gm_trap("integer overflow in `<<`", gm_srcoov8ipalkii5, 240, 25);
        unsigned __int128 t19 = r17;
        unsigned __int128 t20 = (unsigned __int128)(t11 | t19);
        gm_l2 = t20;
    }
    uint8_t t21 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t21) {
        unsigned __int128 t22 = gm_l2;
        unsigned __int128 t23 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t22);
        gm_l3 = t23;
    } else {
        unsigned __int128 t24 = gm_l2;
        gm_l3 = t24;
    }
    unsigned __int128 t25 = gm_l3;
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf_c(gm_tbci5ospk5nnn a0) { return gm_f_wrap_u128_tai5qlf(&a0); }
