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
typedef struct { uint32_t a[5]; } gm_t0e287jdve4n8;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; } gm_t4h1llua034m2;
typedef struct { uint64_t f0; uint32_t f1; uint8_t p2[4]; int64_t f2; } gm_t7gmo6pqctshj;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_ta24rd13gupia;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint8_t p1[4]; int64_t f1; } gm_tgbk6guhht10s;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
_Static_assert(sizeof(gm_t0e287jdve4n8) == 20 && _Alignof(gm_t0e287jdve4n8) == 4 && offsetof(gm_t0e287jdve4n8, a) == 0, "layout of `[5]u32`");
typedef struct { void * f0; gm_t88rcucg1b7uk f1; uint32_t f2; } gm_t138r3lctj54l;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t4h1llua034m2 f1; } gm_t3f01ndvfdivb;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4h1llua034m2) == 16 && _Alignof(gm_t4h1llua034m2) == 8 && offsetof(gm_t4h1llua034m2, f0) == 0 && offsetof(gm_t4h1llua034m2, f1) == 4 && offsetof(gm_t4h1llua034m2, f2) == 8, "layout of `(u32, u32, usize)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t7gmo6pqctshj) == 24 && _Alignof(gm_t7gmo6pqctshj) == 8 && offsetof(gm_t7gmo6pqctshj, f0) == 0 && offsetof(gm_t7gmo6pqctshj, f1) == 8 && offsetof(gm_t7gmo6pqctshj, f2) == 16, "layout of `Reloc`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta24rd13gupia) == 32 && _Alignof(gm_ta24rd13gupia) == 16 && offsetof(gm_ta24rd13gupia, f0) == 0 && offsetof(gm_ta24rd13gupia, f1) == 16, "layout of `?i128`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_tgbk6guhht10s f0; uint8_t f1; uint8_t pe[7]; } gm_tcqqnfnaj40fd;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t4h1llua034m2 f0; uint8_t f1; uint8_t pe[7]; } gm_tgajckqep8vjj;
_Static_assert(sizeof(gm_tgbk6guhht10s) == 16 && _Alignof(gm_tgbk6guhht10s) == 8 && offsetof(gm_tgbk6guhht10s, f0) == 0 && offsetof(gm_tgbk6guhht10s, f1) == 8, "layout of `(u32, i64)`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf5srh4mp4b3i v0; uint32_t v1; } f1; } gm_tuae49dkifkg0;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; uint32_t f2; } gm_tv4c1lhro13ed;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t138r3lctj54l) == 16 && _Alignof(gm_t138r3lctj54l) == 8 && offsetof(gm_t138r3lctj54l, f0) == 0 && offsetof(gm_t138r3lctj54l, f1) == 8 && offsetof(gm_t138r3lctj54l, f2) == 12, "layout of `(cell: ^Cell, ty: Ty, sym: u32)`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t08olq97rscn3 v0; unsigned __int128 v1; } f1; } gm_t3d480iurj7vi;
_Static_assert(sizeof(gm_t3f01ndvfdivb) == 24 && _Alignof(gm_t3f01ndvfdivb) == 8 && offsetof(gm_t3f01ndvfdivb, f0) == 0 && offsetof(gm_t3f01ndvfdivb, f1) == 8, "layout of `Slot(u32, (u32, u32, usize))`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcc1rq4n1avb2 v0; uint32_t v1; gm_tv4c1lhro13ed v2; gm_thpdbp3q7rdrc v3; gm_t138r3lctj54l v4; gm_tcc1rq4n1avb2 v5; } f1; } gm_t59653503skif;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_tplpbqf3duvn3 f1; } gm_tad6dhvmvan5i;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_tcqqnfnaj40fd) == 24 && _Alignof(gm_tcqqnfnaj40fd) == 8 && offsetof(gm_tcqqnfnaj40fd, f0) == 0 && offsetof(gm_tcqqnfnaj40fd, f1) == 16, "layout of `?(u32, i64)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgajckqep8vjj) == 24 && _Alignof(gm_tgajckqep8vjj) == 8 && offsetof(gm_tgajckqep8vjj, f0) == 0 && offsetof(gm_tgajckqep8vjj, f1) == 16, "layout of `?(u32, u32, usize)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_tplpbqf3duvn3 f0; uint8_t f1; uint8_t pe[3]; } gm_thdmr9qicg35r;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint8_t f3; uint8_t f4; uint8_t p5[6]; uint64_t f5; gm_trqfvmjtt4sij f6; } gm_tq7l3f0hgmam0;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; uint64_t f3; void * f4; uint8_t f5; uint8_t p6[7]; gm_th2lqbo77pvsc f6; gm_tf5srh4mp4b3i f7; void * f8; } gm_tq7qjpkmqmc5s;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; } f1; } gm_tqgtd5gtgj65s;
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tuae49dkifkg0) == 24 && _Alignof(gm_tuae49dkifkg0) == 8 && offsetof(gm_tuae49dkifkg0, f0) == 0 && offsetof(gm_tuae49dkifkg0, f1) == 8, "layout of `Side`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_tv4c1lhro13ed) == 12 && _Alignof(gm_tv4c1lhro13ed) == 4 && offsetof(gm_tv4c1lhro13ed, f0) == 0 && offsetof(gm_tv4c1lhro13ed, f1) == 4 && offsetof(gm_tv4c1lhro13ed, f2) == 8, "layout of `(kind: u8, ty: Ty, sym: u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; uint32_t v1; } f1; } gm_tva3l626rrqd5;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3d480iurj7vi) == 48 && _Alignof(gm_t3d480iurj7vi) == 16 && offsetof(gm_t3d480iurj7vi, f0) == 0 && offsetof(gm_t3d480iurj7vi, f1) == 16, "layout of `Unsup!u128`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
_Static_assert(sizeof(gm_t59653503skif) == 24 && _Alignof(gm_t59653503skif) == 8 && offsetof(gm_t59653503skif, f0) == 0 && offsetof(gm_t59653503skif, f1) == 8, "layout of `Job`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_tq7l3f0hgmam0 v1; } f1; } gm_t8rvmr21gq30n;
_Static_assert(sizeof(gm_tad6dhvmvan5i) == 16 && _Alignof(gm_tad6dhvmvan5i) == 8 && offsetof(gm_tad6dhvmvan5i, f0) == 0 && offsetof(gm_tad6dhvmvan5i, f1) == 8, "layout of `Slot(usize, (u32, Ty))`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_thdmr9qicg35r) == 12 && _Alignof(gm_thdmr9qicg35r) == 4 && offsetof(gm_thdmr9qicg35r, f0) == 0 && offsetof(gm_thdmr9qicg35r, f1) == 8, "layout of `?(u32, Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tq7l3f0hgmam0) == 112 && _Alignof(gm_tq7l3f0hgmam0) == 8 && offsetof(gm_tq7l3f0hgmam0, f0) == 0 && offsetof(gm_tq7l3f0hgmam0, f1) == 40 && offsetof(gm_tq7l3f0hgmam0, f2) == 48 && offsetof(gm_tq7l3f0hgmam0, f3) == 56 && offsetof(gm_tq7l3f0hgmam0, f4) == 57 && offsetof(gm_tq7l3f0hgmam0, f5) == 64 && offsetof(gm_tq7l3f0hgmam0, f6) == 72, "layout of `Data`");
_Static_assert(sizeof(gm_tq7qjpkmqmc5s) == 104 && _Alignof(gm_tq7qjpkmqmc5s) == 8 && offsetof(gm_tq7qjpkmqmc5s, f0) == 0 && offsetof(gm_tq7qjpkmqmc5s, f1) == 8 && offsetof(gm_tq7qjpkmqmc5s, f2) == 24 && offsetof(gm_tq7qjpkmqmc5s, f3) == 32 && offsetof(gm_tq7qjpkmqmc5s, f4) == 40 && offsetof(gm_tq7qjpkmqmc5s, f5) == 48 && offsetof(gm_tq7qjpkmqmc5s, f6) == 56 && offsetof(gm_tq7qjpkmqmc5s, f7) == 80 && offsetof(gm_tq7qjpkmqmc5s, f8) == 96, "layout of `GlobalInfo`");
_Static_assert(sizeof(gm_tqgtd5gtgj65s) == 40 && _Alignof(gm_tqgtd5gtgj65s) == 8 && offsetof(gm_tqgtd5gtgj65s, f0) == 0 && offsetof(gm_tqgtd5gtgj65s, f1) == 8, "layout of `Unsup!()`");
_Static_assert(sizeof(gm_tva3l626rrqd5) == 40 && _Alignof(gm_tva3l626rrqd5) == 8 && offsetof(gm_tva3l626rrqd5, f0) == 0 && offsetof(gm_tva3l626rrqd5, f1) == 8, "layout of `Unsup!u32`");
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t8rvmr21gq30n) == 120 && _Alignof(gm_t8rvmr21gq30n) == 8 && offsetof(gm_t8rvmr21gq30n, f0) == 0 && offsetof(gm_t8rvmr21gq30n, f1) == 8, "layout of `Unsup!Data`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_thf8as07kj3uj;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_thf8as07kj3uj) == 64 && _Alignof(gm_thf8as07kj3uj) == 16 && offsetof(gm_thf8as07kj3uj, f0) == 0 && offsetof(gm_thf8as07kj3uj, f1) == 16, "layout of `(usize, Value)`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
struct gm_fr_add_jpm83m4 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_align_of_jdv3811 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_bad_6j6g530 {
    gm_frame h;
    gm_t08olq97rscn3 ret;
};
struct gm_fr_bits_of_jialgfq {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_t6evimt84lndq l15; /* x */
    gm_t3d480iurj7vi ret;
};
struct gm_fr_cell_sym_9t0bhel {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_const_sym_ue21b12 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_count_ncci55h {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_empty_slice_8rccll4_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tn8eq1o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_33co4gr {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_o6rvvk7 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_find_3e7ao0s {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_8gjlcrm {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_72aakis {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_97pu34q {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_b63b9e0 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_29 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_33 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_mark_vbegv26 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_foreign_place_phq00oc {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_format_qoro09p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tmite0r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_0dpu8tg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_rj52v4j {
    gm_frame h;
    gm_thdmr9qicg35r ret;
};
struct gm_fr_global_addr_ottavdo {
    gm_frame h;
    gm_tq7qjpkmqmc5s l5; /* gl */
    uint32_t ret;
};
struct gm_fr_global_sym_40de1d4 {
    gm_frame h;
    gm_tq7qjpkmqmc5s l2; /* gl */
    gm_tq7l3f0hgmam0 l5; /* d */
    gm_tq7l3f0hgmam0 l10; /* v */
    gm_tq7l3f0hgmam0 l11; /* h */
    gm_tva3l626rrqd5 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_9rsebfh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_lpddbqa {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_plain_jfkjnot {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_g427kh8 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_hnl9lqh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_bppd0ek {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_qa443hf {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_of_3jjrs0s {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_new_table_86mol7v {
    gm_frame h;
    gm_tq7l3f0hgmam0 l1; /* d */
    gm_tq7l3f0hgmam0 ret;
};
struct gm_fr_object_align_uqqbd15 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_place_of_ta8gcm8 {
    gm_frame h;
    gm_tpautr4br7h3l l15; /* def */
    gm_tcqqnfnaj40fd ret;
};
struct gm_fr_point_4rgt7id {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pointer_0375rn1 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_e52p2vo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vgtfcjf_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_baj1tlp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_ead5c83 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_rlj2791 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_c672b7u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ng75pjh_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_d1qo8mf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_data_r64i678 {
    gm_frame h;
    gm_tq7l3f0hgmam0 l2; /* d */
    gm_b0_1 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_size_of_na7dscb {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_slot_bytes_lhh2p0m {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_start_0o17kvs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_thread_object_coajc89 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_to_i128_o7ud1ue {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_ta24rd13gupia ret;
};
struct gm_fr_unsupported_mmpboja {
    gm_frame h;
    gm_t08olq97rscn3 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_value_bytes_ejett7a {
    gm_frame h;
    void * l0; /* g */
    gm_t6evimt84lndq l1; /* v */
    gm_t88rcucg1b7uk l2; /* t */
    void * l3; /* d */
    gm_tn8h8p6g79tcs l21; /* x */
    gm_t6evimt84lndq l28; /* x */
    gm_t6evimt84lndq l33; /* x */
    gm_tpautr4br7h3l l35; /* def */
    gm_t6evimt84lndq l40; /* x */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_value_data_46qj6g7 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_tq7l3f0hgmam0 l5; /* d */
    gm_t8rvmr21gq30n ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint32_t gm_f_add_data_sjv48vb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_add_data_sjv48vb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_add_data_sjv48vb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_bad_6j6g530(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_of_jialgfq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_bits_of_jialgfq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_bits_of_jialgfq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_cell_sym_9t0bhel(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint32_t gm_f_cell_sym_9t0bhel_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint32_t gm_f_cell_sym_9t0bhel_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_sym_ue21b12(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_sym_ue21b12_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_sym_ue21b12_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) int64_t gm_f_data_cap_i3npfja(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) int64_t gm_f_data_cap_i3npfja_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) int64_t gm_f_data_cap_i3npfja_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) void * gm_f_data_of_6k6rs7s(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8rccll4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tn8eq1o(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_33co4gr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_33co4gr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_33co4gr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_o6rvvk7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_o6rvvk7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_o6rvvk7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2);
__attribute__((aligned(4))) uint32_t gm_f_extern_2qrpc5q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) uint32_t gm_f_extern_2qrpc5q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) uint32_t gm_f_extern_2qrpc5q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_3e7ao0s(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_97pu34q(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_b63b9e0(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_fn_addr_sym_97cceca(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_fn_addr_sym_97cceca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_fn_addr_sym_97cceca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_29(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_33(void * a0, uint64_t a1);
__attribute__((aligned(4))) int64_t gm_f_fn_cap_fdc4juu(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) int64_t gm_f_fn_cap_fdc4juu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) int64_t gm_f_fn_cap_fdc4juu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) int64_t gm_f_fn_mark_vbegv26(void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qoro09p(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tmite0r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tmite0r_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tmite0r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_get_6ot6p94(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
inline __attribute__((aligned(4))) gm_thdmr9qicg35r gm_f_get_rj52v4j(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_give_up_achk6e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_give_up_achk6e2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_give_up_achk6e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint32_t gm_f_global_addr_ottavdo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint32_t gm_f_global_addr_ottavdo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint32_t gm_f_global_addr_ottavdo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_global_index_q3mtqph(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_global_sym_40de1d4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_global_sym_40de1d4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_global_sym_40de1d4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9rsebfh(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9rsebfh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9rsebfh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_lpddbqa(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_lpddbqa_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_lpddbqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_06982jn(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_06982jn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_06982jn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_jfkjnot(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_jfkjnot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_jfkjnot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_keep_hraitlt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_keep_hraitlt_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_keep_hraitlt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_hnl9lqh(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_bppd0ek(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_data_qpu3e5p(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_new_data_qpu3e5p_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_new_data_qpu3e5p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_object_align_uqqbd15(uint64_t a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_place_of_ta8gcm8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_place_of_ta8gcm8_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_place_of_ta8gcm8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_point_4rgt7id(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, int64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_fl1avt6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_fl1avt6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_fl1avt6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgtfcjf_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_baj1tlp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_baj1tlp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_baj1tlp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_ead5c83(void *env, gm_node *cx, gm_node *inst, uint64_t a0, unsigned __int128 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rlj2791(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rlj2791_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rlj2791_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ng75pjh_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_sym_addr_mpd3avl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_sym_addr_mpd3avl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_sym_addr_mpd3avl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_thread_object_coajc89(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_thread_object_coajc89_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_thread_object_coajc89_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_tb31k5l794t7p gm_f_tls_pointers_iiiufnq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tb31k5l794t7p gm_f_tls_pointers_iiiufnq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tb31k5l794t7p gm_f_tls_pointers_iiiufnq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_to_i128_4k46qfq(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_union_of_rk4qb64(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_mmpboja(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_mmpboja_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_mmpboja_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_value_bytes_ejett7a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_value_bytes_ejett7a_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_value_bytes_ejett7a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_value_data_46qj6g7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_value_data_46qj6g7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_value_data_46qj6g7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_true_i5i48vj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_true_i5i48vj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_true_i5i48vj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_with_side_l5indmj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_with_side_l5indmj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_with_side_l5indmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const uint8_t gm_s4cess8gum6i7[6];
extern const uint8_t gm_s5qkai093c1q0[6];
extern const uint8_t gm_sbgke62lta4ku[8];
extern const uint8_t gm_scc54gv4a7k04[6];
extern const uint8_t gm_scfi9nfas054l[17];
extern const uint8_t gm_seh5nimip6vkm[15];
extern const uint8_t gm_siutkqu8g5ud8[9];
extern const uint8_t gm_sk7tgk6pi62vu[14];
extern const uint8_t gm_skq72cdqu9i8q[20];
extern const uint8_t gm_sm41p5lb3vud9[17];
extern const uint8_t gm_smkijcjdhajsg[5];
extern const uint8_t gm_smlck3hjdsj0b[30];
extern const uint8_t gm_sp5n2dq3b8jk3[31];
extern const uint8_t gm_spm7tm8a050b3[7];
extern const uint8_t gm_sq1lm36ghvsmn[7];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcb9ccvcdlp6nm[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srchibrqtpmsqd9[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcppn2t3g9eo6g[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_steedqlnueqqr[8];
extern const uint8_t gm_svscb42fu3q2v[72];
extern const gm_tmpl gm_tpla4cngvjmhtfi;
extern const gm_tmpl gm_tplehdlhcjrkpdu;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b) {
    if (a[16] != b[16]) return false;
    return !a[16] || gm_eq0iqiubfm7e(a, b);
}
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqff85ac10o3(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 12, b + 12)) return false;
    return true;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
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
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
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
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) void gm_f_bad_6j6g530(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_bad_6j6g530 F;
    gm_b16_8 gm_l0; /* what */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 t2 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    gm_b16_8 t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_value_bytes_ejett7a *)((&F.h)->up))->l0));
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 8));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_value_bytes_ejett7a *)((&F.h)->up))->l2));
    gm_b16_8 t8 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t9;
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
    gm_b16_8 t10 = gm_f_format_qoro09p((void *)NULL, cx, NULL, &t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
    gm_f_unsupported_mmpboja((void *)&(*(gm_t08olq97rscn3 *)gm_out), (void *)NULL, cx, NULL, t2, t11);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_const_id_2mlh0og F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2320);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_trlabqsjjp0ds t6;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6 + 12), t5);
    gm_t9805qtonbsag t7 = gm_f_get_pk8ncss(t3, t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_count_ncci55h F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    int64_t t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 8 ? sizeof t4 : 8);
    uint32_t t5 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_count_ncci55h F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    int64_t t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 8 ? sizeof t4 : 8);
    uint32_t t5 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_count_ncci55h F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    int64_t t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 8 ? sizeof t4 : 8);
    uint32_t t5 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8rccll4_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8rccll4_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j41rrvu F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tn8eq1o(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tn8eq1o F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_33co4gr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2) {
    struct gm_fr_entry_33co4gr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_t4h1llua034m2 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_97pu34q(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 24);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_9rsebfh((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 24);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_t4h1llua034m2 t64 = gm_l2;
        gm_t3f01ndvfdivb t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_t4h1llua034m2, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_t3f01ndvfdivb, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_33co4gr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2) {
    struct gm_fr_entry_33co4gr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_t4h1llua034m2 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_97pu34q(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 24);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_9rsebfh_s8bq5vr((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 24);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_t4h1llua034m2 t64 = gm_l2;
        gm_t3f01ndvfdivb t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_t4h1llua034m2, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_t3f01ndvfdivb, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_33co4gr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2) {
    struct gm_fr_entry_33co4gr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_t4h1llua034m2 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_97pu34q(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 24);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_9rsebfh_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 24);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_t4h1llua034m2 t64 = gm_l2;
        gm_t3f01ndvfdivb t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_t4h1llua034m2, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_t3f01ndvfdivb, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_o6rvvk7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2) {
    struct gm_fr_entry_o6rvvk7 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tplpbqf3duvn3 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_bppd0ek(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_b63b9e0(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 16);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 8);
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
        gm_b0_1 t29 = gm_f_grow_lpddbqa((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 16);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint64_t t63 = gm_l1;
    gm_tplpbqf3duvn3 t64 = gm_l2;
    gm_tad6dhvmvan5i t65;
    GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tad6dhvmvan5i, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_o6rvvk7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2) {
    struct gm_fr_entry_o6rvvk7 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tplpbqf3duvn3 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_bppd0ek(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_b63b9e0(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 16);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 8);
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
        gm_b0_1 t29 = gm_f_grow_lpddbqa_s8bq5vr((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 16);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint64_t t63 = gm_l1;
    gm_tplpbqf3duvn3 t64 = gm_l2;
    gm_tad6dhvmvan5i t65;
    GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tad6dhvmvan5i, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_o6rvvk7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2) {
    struct gm_fr_entry_o6rvvk7 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tplpbqf3duvn3 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_bppd0ek(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_b63b9e0(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 16);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 8);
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
        gm_b0_1 t29 = gm_f_grow_lpddbqa_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 16);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint64_t t63 = gm_l1;
    gm_tplpbqf3duvn3 t64 = gm_l2;
    gm_tad6dhvmvan5i t65;
    GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tad6dhvmvan5i, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_3e7ao0s(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_3e7ao0s F;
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
    uint64_t t11 = gm_f_key_hash_bppd0ek(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_b63b9e0(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_8gjlcrm F;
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
    uint64_t t11 = gm_f_key_hash_qa443hf(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_72aakis(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_72aakis F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 20);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_g427kh8(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_97pu34q(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_97pu34q F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_b63b9e0(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_b63b9e0 F;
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
                            uint8_t t62 = gm_f_key_eq_hnl9lqh(t60, t61);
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
inline __attribute__((aligned(4))) int64_t gm_f_fn_mark_vbegv26(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_mark_vbegv26 F;
    void * gm_l0; /* g */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2) + 432));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)((t4 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)2ULL));
    if (t5) {
        gm_l1 = ((int64_t)2147483648LL);
    } else {
        gm_l1 = ((int64_t)1LL);
    }
    int64_t t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_foreign_place_phq00oc F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint8_t t4 = GM_LD(uint8_t, ((((uint8_t *)t3) + 432) + 4));
    if (t4) {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l1;
        void * t7 = gm_l0;
        uint32_t t8 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t7, ((int64_t)268435457LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t9 = gm_f_pointer_0375rn1((void *)NULL, cx, NULL, t5, t6, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t9;
    } else {
        uint32_t t10 = gm_l1;
        gm_l2 = t10;
    }
    uint32_t t11 = gm_l2;
    F.ret = t11;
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
inline __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_foreign_place_phq00oc F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint8_t t4 = GM_LD(uint8_t, ((((uint8_t *)t3) + 432) + 4));
    if (t4) {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l1;
        void * t7 = gm_l0;
        uint32_t t8 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t7, ((int64_t)268435457LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t9 = gm_f_pointer_0375rn1_s8bq5vr((void *)NULL, cx, NULL, t5, t6, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t9;
    } else {
        uint32_t t10 = gm_l1;
        gm_l2 = t10;
    }
    uint32_t t11 = gm_l2;
    F.ret = t11;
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
inline __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_foreign_place_phq00oc F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint8_t t4 = GM_LD(uint8_t, ((((uint8_t *)t3) + 432) + 4));
    if (t4) {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l1;
        void * t7 = gm_l0;
        uint32_t t8 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t7, ((int64_t)268435457LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t9 = gm_f_pointer_0375rn1_sso7d0d((void *)NULL, cx, NULL, t5, t6, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t9;
    } else {
        uint32_t t10 = gm_l1;
        gm_l2 = t10;
    }
    uint32_t t11 = gm_l2;
    F.ret = t11;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qoro09p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qoro09p F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp5n2dq3b8jk3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplehdlhcjrkpdu), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tmite0r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tmite0r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svscb42fu3q2v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla4cngvjmhtfi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tmite0r_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tmite0r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svscb42fu3q2v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla4cngvjmhtfi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tmite0r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tmite0r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svscb42fu3q2v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla4cngvjmhtfi), t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_pk8ncss F;
    void * gm_l0; /* m */
    gm_trlabqsjjp0ds gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8gjlcrm(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 20) + 16));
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
inline __attribute__((aligned(4))) gm_thdmr9qicg35r gm_f_get_rj52v4j(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_rj52v4j F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_3e7ao0s(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_thdmr9qicg35r t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 206, 12);
    gm_tplpbqf3duvn3 t12 = GM_LD(gm_tplpbqf3duvn3, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
    gm_thdmr9qicg35r t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)&t13), t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9rsebfh(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_9rsebfh F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_33));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9rsebfh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_9rsebfh F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_33));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_9rsebfh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_9rsebfh F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_33));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_lpddbqa(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_lpddbqa F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_29));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_lpddbqa_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_lpddbqa F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_29));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_lpddbqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_lpddbqa F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_29));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_jfkjnot(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_plain_jfkjnot F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    uint8_t t5 = gm_f_is_plain_06982jn((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_jfkjnot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_plain_jfkjnot F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    uint8_t t5 = gm_f_is_plain_06982jn_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_jfkjnot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_plain_jfkjnot F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    uint8_t t5 = gm_f_is_plain_06982jn_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_g427kh8 F;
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_trlabqsjjp0ds t14 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq1r633cskta(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_hnl9lqh(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_hnl9lqh F;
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
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)t13));
    uint8_t t15 = ((t12 == t14));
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
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_of_3jjrs0s F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&(*(gm_tlehlk3mrhb8h *)gm_out), t4, GM_CONV(gm_csguankko4lmhd, t5));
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 347, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 347, 5);
    uint32_t t11 = (uint32_t)t10;
    F.ret = t11;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 347, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 347, 5);
    uint32_t t11 = (uint32_t)t10;
    F.ret = t11;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 347, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 347, 5);
    uint32_t t11 = (uint32_t)t10;
    F.ret = t11;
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
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_table_86mol7v F;
    void * gm_l0; /* g */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_f_new_data_qpu3e5p((void *)&F.l1, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 112);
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
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_table_86mol7v F;
    void * gm_l0; /* g */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_f_new_data_qpu3e5p_s8bq5vr((void *)&F.l1, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 112);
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
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_table_86mol7v F;
    void * gm_l0; /* g */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_f_new_data_qpu3e5p_sso7d0d((void *)&F.l1, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 112);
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
inline __attribute__((aligned(4))) uint64_t gm_f_object_align_uqqbd15(uint64_t a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_object_align_uqqbd15 F;
    uint64_t gm_l0; /* word */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* al */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l0;
    uint8_t t4 = (t2 >= t3);
    if (t4) {
        uint64_t t5 = gm_l2;
        uint64_t t6 = gm_l0;
        uint64_t t7 = (t5 > t6 ? t5 : t6);
        gm_l3 = t7;
    } else {
        uint64_t t8 = gm_l2;
        uint64_t t9 = (t8 > ((uint64_t)1ULL) ? t8 : ((uint64_t)1ULL));
        gm_l3 = t9;
    }
    uint64_t t10 = gm_l3;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_point_4rgt7id(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, int64_t a2) {
    struct gm_fr_point_4rgt7id F;
    uint64_t gm_l0; /* at */
    uint32_t gm_l1; /* sym */
    int64_t gm_l2; /* addend */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_value_bytes_ejett7a *)((&F.h)->up))->l3));
    void * t3 = (void *)(((uint8_t *)t2) + 72);
    uint64_t t4 = gm_l0;
    uint32_t t5 = gm_l1;
    int64_t t6 = gm_l2;
    gm_t7gmo6pqctshj t7;
    GM_ST(uint32_t, (uint8_t *)&t7 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t4);
    GM_ST(uint32_t, ((uint8_t *)&t7 + 8), t5);
    GM_ST(int64_t, ((uint8_t *)&t7 + 16), t6);
    gm_b0_1 t8 = gm_f_push_vgtfcjf_2((void *)NULL, cx, NULL, t3, &t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_pointer_0375rn1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_tuae49dkifkg0 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t5 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    uint32_t t6 = gm_f_with_side_l5indmj((void *)NULL, cx, NULL, t2, t3, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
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
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_pointer_0375rn1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_tuae49dkifkg0 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t5 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    uint32_t t6 = gm_f_with_side_l5indmj_s8bq5vr((void *)NULL, cx, NULL, t2, t3, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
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
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_pointer_0375rn1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_tuae49dkifkg0 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t5 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    uint32_t t6 = gm_f_with_side_l5indmj_sso7d0d((void *)NULL, cx, NULL, t2, t3, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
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
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_printer_h7jigd7 F;
    void * gm_l0; /* t */
    void * gm_l1; /* out */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    GM_ST(void *, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 8), t3);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 16), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 20), ((uint32_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e52p2vo F;
    void * gm_l0; /* l */
    gm_t59653503skif gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_tn8eq1o();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c672b7u((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e52p2vo F;
    void * gm_l0; /* l */
    gm_t59653503skif gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_tn8eq1o();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c672b7u_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e52p2vo F;
    void * gm_l0; /* l */
    gm_t59653503skif gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_tn8eq1o();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c672b7u_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgtfcjf_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vgtfcjf_2 F;
    void * gm_l0; /* l */
    gm_t7gmo6pqctshj gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_8rccll4_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ng75pjh_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_baj1tlp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2) {
    struct gm_fr_put_baj1tlp F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tplpbqf3duvn3 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_tplpbqf3duvn3 t4 = gm_l2;
    gm_f_entry_o6rvvk7((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tplpbqf3duvn3 t7 = gm_l2;
        GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_baj1tlp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2) {
    struct gm_fr_put_baj1tlp F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tplpbqf3duvn3 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_tplpbqf3duvn3 t4 = gm_l2;
    gm_f_entry_o6rvvk7_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tplpbqf3duvn3 t7 = gm_l2;
        GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_baj1tlp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tplpbqf3duvn3 a2) {
    struct gm_fr_put_baj1tlp F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tplpbqf3duvn3 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_tplpbqf3duvn3 t4 = gm_l2;
    gm_f_entry_o6rvvk7_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tplpbqf3duvn3 t7 = gm_l2;
        GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rlj2791(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2) {
    struct gm_fr_put_rlj2791 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_t4h1llua034m2 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_t4h1llua034m2 t4 = gm_l2;
    gm_f_entry_33co4gr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_t4h1llua034m2 t7 = gm_l2;
        GM_ST(gm_t4h1llua034m2, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rlj2791_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2) {
    struct gm_fr_put_rlj2791 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_t4h1llua034m2 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_t4h1llua034m2 t4 = gm_l2;
    gm_f_entry_33co4gr_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_t4h1llua034m2 t7 = gm_l2;
        GM_ST(gm_t4h1llua034m2, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_rlj2791_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t4h1llua034m2 a2) {
    struct gm_fr_put_rlj2791 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_t4h1llua034m2 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_t4h1llua034m2 t4 = gm_l2;
    gm_f_entry_33co4gr_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_t4h1llua034m2 t7 = gm_l2;
        GM_ST(gm_t4h1llua034m2, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c672b7u F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c672b7u F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c672b7u F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ng75pjh_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ng75pjh_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_data_r64i678 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* s */
    void * gm_l3; /* to */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_f_data_of_6k6rs7s(t2, t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t6;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcppn2t3g9eo6g, 149, 27);
    }
    {
        void * t7 = gm_l3;
        void * t8 = gm_l0;
        gm_tq7l3f0hgmam0 t9;
        gm_f_keep_hraitlt((void *)&t9, (void *)NULL, cx, NULL, t8, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)t7), t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_data_r64i678 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* s */
    void * gm_l3; /* to */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_f_data_of_6k6rs7s(t2, t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t6;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcppn2t3g9eo6g, 149, 27);
    }
    {
        void * t7 = gm_l3;
        void * t8 = gm_l0;
        gm_tq7l3f0hgmam0 t9;
        gm_f_keep_hraitlt_s8bq5vr((void *)&t9, (void *)NULL, cx, NULL, t8, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)t7), t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_data_r64i678 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* s */
    void * gm_l3; /* to */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_f_data_of_6k6rs7s(t2, t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t6;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcppn2t3g9eo6g, 149, 27);
    }
    {
        void * t7 = gm_l3;
        void * t8 = gm_l0;
        gm_tq7l3f0hgmam0 t9;
        gm_f_keep_hraitlt_sso7d0d((void *)&t9, (void *)NULL, cx, NULL, t8, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)t7), t9);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_kmjeh8s F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = gm_l0;
        void * t4 = (void *)((uint8_t *)&F.l2);
        gm_tmm67r2c94d5j t5;
        gm_f_printer_h7jigd7((void *)&t5, t3, t4);
        gm_l3 = t5;
    }
    void * t6 = (void *)((uint8_t *)&gm_l3);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    F.ret = t10;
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    F.ret = t5;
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc((void *)NULL, cx, NULL, t2, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t8;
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_s8bq5vr((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_s8bq5vr((void *)NULL, cx, NULL, t2, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t8;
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_sso7d0d((void *)NULL, cx, NULL, t2, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t8;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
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
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i128_o7ud1ue F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
    gm_f_to_i128_4k46qfq((void *)&(*(gm_ta24rd13gupia *)gm_out), &t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_unsupported_mmpboja(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_unsupported_mmpboja F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_tmite0r((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tl874t2atnlh3 t6 = gm_l0;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_mmpboja_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_unsupported_mmpboja F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_tmite0r_s8bq5vr((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tl874t2atnlh3 t6 = gm_l0;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_mmpboja_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_unsupported_mmpboja F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_tmite0r_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tl874t2atnlh3 t6 = gm_l0;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 16), t6);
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
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h) {
    h = gm_hashff85ac10o3(v + 0, h);
    h = gm_hash9m6mvtmgde(v + 12, h);
    return h;
}
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    return h;
}
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
extern __attribute__((aligned(4))) void gm_f_bad_6j6g530(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_bits_of_jialgfq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_bits_of_jialgfq F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* w */
    unsigned __int128 gm_l4; /* low */
    uint8_t gm_l5; /* x */
    unsigned __int128 gm_l6; /* x */
    uint32_t gm_l7; /* k */
    gm_tcmkompbl09il gm_l8; /* u */
    void * gm_l9; /* a */
    gm_tcmkompbl09il gm_l10; /* bl */
    unsigned __int128 gm_l11; /* raw */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    GM_STACK_CHECK(&F, 1225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_t3d480iurj7vi gm_l16;
    gm_t57euh612ligr gm_l17;
    __int128 gm_l18;
    gm_ta24rd13gupia gm_l19;
    gm_t57euh612ligr gm_l20;
    gm_thf8as07kj3uj gm_l21;
    gm_t3d480iurj7vi gm_l22;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
    gm_t88rcucg1b7uk t19 = gm_l2;
    uint32_t t20 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t20;
    uint32_t t21 = gm_l3;
    uint8_t t22 = (t21 >= ((uint32_t)128ULL));
    if (t22) {
        unsigned __int128 t23 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
        gm_l4 = t23;
    } else {
        uint32_t t24 = gm_l3;
        unsigned __int128 n25 = (unsigned __int128)t24;
        if (n25 >= 128) gm_trap_shift((uint64_t)n25, "u128", gm_srchibrqtpmsqd9, 213, 47);
        unsigned __int128 r26 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n25);
        bool o27 = (unsigned __int128)(r26 >> (int)n25) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o27) gm_trap("integer overflow in `<<`", gm_srchibrqtpmsqd9, 213, 47);
        unsigned __int128 t28 = r26;
        unsigned __int128 x31 = t28;
        unsigned __int128 r29 = (unsigned __int128)(x31 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o30 = r29 > x31;
        if (o30) gm_trap("integer overflow in `-`", gm_srchibrqtpmsqd9, 213, 46);
        unsigned __int128 t32 = r29;
        gm_l4 = t32;
    }
    {
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)2ULL));
            if (!t34) {
                goto gm_lb2;
            }
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)a1) + 16));
            gm_l5 = t35;
            uint8_t t36 = gm_l5;
            if (t36) {
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
                ((uint8_t *)&gm_l16)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
                ((uint8_t *)&gm_l16)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            }
            memmove(gm_out, ((uint8_t *)&gm_l16), 48);
            goto gm_fdone;
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
            if (!t38) {
                goto gm_lb3;
            }
            unsigned __int128 t39 = GM_LD(unsigned __int128, (((uint8_t *)a1) + 16));
            gm_l6 = t39;
            unsigned __int128 t40 = gm_l6;
            unsigned __int128 t41 = gm_l4;
            unsigned __int128 t42 = (unsigned __int128)(t40 & t41);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t42);
            goto gm_fdone;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)10ULL));
            if (!t44) {
                goto gm_lb4;
            }
            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l7 = t45;
            {
                {
                    {
                        void * t46 = gm_l0;
                        gm_t88rcucg1b7uk t47 = gm_l2;
                        gm_f_union_of_rk4qb64((void *)&gm_l17, t46, GM_CONV(gm_csguankko4lmhd, t47));
                    }
                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l17))[24] != 0);
                    if (!t48) {
                        goto gm_lb6;
                    }
                    {
                        memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l17), 24);
                    }
                    {
                        void * t49 = GM_LD(void *, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 8) + 8));
                        uint32_t t51 = gm_l7;
                        if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srchibrqtpmsqd9, 217, 74);
                        gm_tbil905j7kv47 t52 = GM_LD(gm_tbil905j7kv47, ((((uint8_t *)t49) + (uintptr_t)t51 * 72) + 24));
                        gm_f_to_i128_o7ud1ue((void *)&gm_l19, &t52);
                    }
                    uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (t53) {
                        __int128 t54 = GM_LD(__int128, ((uint8_t *)&gm_l19));
                        gm_l18 = t54;
                    } else {
                        gm_l18 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    }
                    {
                        __int128 t55 = gm_l18;
                        unsigned __int128 t56;
                        memset(&t56, 0, sizeof t56); memcpy(&t56, ((uint8_t *)&t55), sizeof t56 < 16 ? sizeof t56 : 16);
                        unsigned __int128 t57 = gm_l4;
                        unsigned __int128 t58 = (unsigned __int128)(t56 & t57);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t58);
                        goto gm_fdone;
                    }
                }
gm_lb6:;
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)3ULL));
            if (!t60) {
                goto gm_lb7;
            }
            void * t61 = GM_LD(void *, (((uint8_t *)a1) + 16));
            gm_l9 = t61;
            {
                {
                    {
                        void * t62 = gm_l0;
                        void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                        gm_t88rcucg1b7uk t64 = gm_l2;
                        gm_f_bits_layout_u6kkccp((void *)&gm_l20, (void *)NULL, cx, NULL, t63, t64);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t65 = (uint8_t)((((uint8_t *)&gm_l20))[24] != 0);
                    if (!t65) {
                        goto gm_lb9;
                    }
                    {
                        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l20), 24);
                    }
                    gm_l11 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    void * t66 = gm_l9;
                    gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
                    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                    gm_l12 = t68;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t69 = gm_l13;
                            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t71 = (t69 < t70);
                            if (!t71) {
                                goto gm_lb10;
                            }
                            {
                                {
                                    uint64_t t72 = gm_l13;
                                    void * t73 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t75 = gm_l13;
                                    gm_t6evimt84lndq t76 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t73) + (uintptr_t)t75 * 48));
                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t72);
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l21 + 16), t76);
                                }
                                {
                                    {
                                        uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                                        gm_l14 = t77;
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l21) + 16), 48);
                                        }
                                        {
                                            unsigned __int128 t78 = gm_l11;
                                            void * t79 = gm_l0;
                                            void * t80 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 8) + 8));
                                            uint64_t t82 = gm_l14;
                                            if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srchibrqtpmsqd9, 220, 71);
                                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t80) + (uintptr_t)t82 * 12) + 8));
                                            gm_t6evimt84lndq t84 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l15));
                                            gm_f_bits_of_jialgfq((void *)&gm_l22, (void *)NULL, cx, NULL, t79, &t84, t83);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                                            if (t85) {
                                            } else {
                                                gm_t08olq97rscn3 t86 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l22) + 16));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t86);
                                                goto gm_fdone;
                                            }
                                            unsigned __int128 t87 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l22) + 16));
                                            void * t88 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t89 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 8) + 8));
                                            uint64_t t90 = gm_l14;
                                            if ((uintptr_t)t90 >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)t90, t89, gm_srchibrqtpmsqd9, 220, 92);
                                            uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)t88) + (uintptr_t)t90 * 12));
                                            unsigned __int128 n92 = (unsigned __int128)t91;
                                            if (n92 >= 128) gm_trap_shift((uint64_t)n92, "u128", gm_srchibrqtpmsqd9, 220, 53);
                                            unsigned __int128 r93 = (unsigned __int128)((unsigned __int128)t87 << (int)n92);
                                            bool o94 = (unsigned __int128)(r93 >> (int)n92) != t87;
                                            if (o94) gm_trap("integer overflow in `<<`", gm_srchibrqtpmsqd9, 220, 53);
                                            unsigned __int128 t95 = r93;
                                            unsigned __int128 t96 = (unsigned __int128)(t78 | t95);
                                            gm_l11 = t96;
                                        }
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 220, 13);
                                }
gm_lb13:;
                            }
gm_lb12:;
                            uint64_t t97 = gm_l13;
                            uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t98;
                        }
                    }
gm_lb10:;
                    {
                        unsigned __int128 t99 = gm_l11;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t99);
                        goto gm_fdone;
                    }
                }
gm_lb9:;
            }
gm_lb8:;
            goto gm_lb1;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 214, 5);
    }
gm_lb1:;
    {
        gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        gm_b16_8 t101;
        GM_ST(void *, (uint8_t *)&t101, (void *)(gm_smlck3hjdsj0b));
        GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(29));
        gm_t08olq97rscn3 t102;
        gm_f_unsupported_mmpboja((void *)&t102, (void *)NULL, cx, NULL, t100, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t102);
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
__attribute__((aligned(4))) void gm_f_bits_of_jialgfq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_bits_of_jialgfq F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* w */
    unsigned __int128 gm_l4; /* low */
    uint8_t gm_l5; /* x */
    unsigned __int128 gm_l6; /* x */
    uint32_t gm_l7; /* k */
    gm_tcmkompbl09il gm_l8; /* u */
    void * gm_l9; /* a */
    gm_tcmkompbl09il gm_l10; /* bl */
    unsigned __int128 gm_l11; /* raw */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    GM_STACK_CHECK(&F, 1225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_t3d480iurj7vi gm_l16;
    gm_t57euh612ligr gm_l17;
    __int128 gm_l18;
    gm_ta24rd13gupia gm_l19;
    gm_t57euh612ligr gm_l20;
    gm_thf8as07kj3uj gm_l21;
    gm_t3d480iurj7vi gm_l22;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
    gm_t88rcucg1b7uk t19 = gm_l2;
    uint32_t t20 = gm_f_field_bits_2ktfm1k_s8bq5vr((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t20;
    uint32_t t21 = gm_l3;
    uint8_t t22 = (t21 >= ((uint32_t)128ULL));
    if (t22) {
        unsigned __int128 t23 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
        gm_l4 = t23;
    } else {
        uint32_t t24 = gm_l3;
        unsigned __int128 n25 = (unsigned __int128)t24;
        if (n25 >= 128) gm_trap_shift((uint64_t)n25, "u128", gm_srchibrqtpmsqd9, 213, 47);
        unsigned __int128 r26 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n25);
        bool o27 = (unsigned __int128)(r26 >> (int)n25) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o27) gm_trap("integer overflow in `<<`", gm_srchibrqtpmsqd9, 213, 47);
        unsigned __int128 t28 = r26;
        unsigned __int128 x31 = t28;
        unsigned __int128 r29 = (unsigned __int128)(x31 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o30 = r29 > x31;
        if (o30) gm_trap("integer overflow in `-`", gm_srchibrqtpmsqd9, 213, 46);
        unsigned __int128 t32 = r29;
        gm_l4 = t32;
    }
    {
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)2ULL));
            if (!t34) {
                goto gm_lb2;
            }
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)a1) + 16));
            gm_l5 = t35;
            uint8_t t36 = gm_l5;
            if (t36) {
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
                ((uint8_t *)&gm_l16)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
                ((uint8_t *)&gm_l16)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            }
            memmove(gm_out, ((uint8_t *)&gm_l16), 48);
            goto gm_fdone;
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
            if (!t38) {
                goto gm_lb3;
            }
            unsigned __int128 t39 = GM_LD(unsigned __int128, (((uint8_t *)a1) + 16));
            gm_l6 = t39;
            unsigned __int128 t40 = gm_l6;
            unsigned __int128 t41 = gm_l4;
            unsigned __int128 t42 = (unsigned __int128)(t40 & t41);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t42);
            goto gm_fdone;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)10ULL));
            if (!t44) {
                goto gm_lb4;
            }
            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l7 = t45;
            {
                {
                    {
                        void * t46 = gm_l0;
                        gm_t88rcucg1b7uk t47 = gm_l2;
                        gm_f_union_of_rk4qb64((void *)&gm_l17, t46, GM_CONV(gm_csguankko4lmhd, t47));
                    }
                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l17))[24] != 0);
                    if (!t48) {
                        goto gm_lb6;
                    }
                    {
                        memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l17), 24);
                    }
                    {
                        void * t49 = GM_LD(void *, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 8) + 8));
                        uint32_t t51 = gm_l7;
                        if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srchibrqtpmsqd9, 217, 74);
                        gm_tbil905j7kv47 t52 = GM_LD(gm_tbil905j7kv47, ((((uint8_t *)t49) + (uintptr_t)t51 * 72) + 24));
                        gm_f_to_i128_o7ud1ue((void *)&gm_l19, &t52);
                    }
                    uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (t53) {
                        __int128 t54 = GM_LD(__int128, ((uint8_t *)&gm_l19));
                        gm_l18 = t54;
                    } else {
                        gm_l18 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    }
                    {
                        __int128 t55 = gm_l18;
                        unsigned __int128 t56;
                        memset(&t56, 0, sizeof t56); memcpy(&t56, ((uint8_t *)&t55), sizeof t56 < 16 ? sizeof t56 : 16);
                        unsigned __int128 t57 = gm_l4;
                        unsigned __int128 t58 = (unsigned __int128)(t56 & t57);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t58);
                        goto gm_fdone;
                    }
                }
gm_lb6:;
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)3ULL));
            if (!t60) {
                goto gm_lb7;
            }
            void * t61 = GM_LD(void *, (((uint8_t *)a1) + 16));
            gm_l9 = t61;
            {
                {
                    {
                        void * t62 = gm_l0;
                        void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                        gm_t88rcucg1b7uk t64 = gm_l2;
                        gm_f_bits_layout_u6kkccp_s8bq5vr((void *)&gm_l20, (void *)NULL, cx, NULL, t63, t64);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t65 = (uint8_t)((((uint8_t *)&gm_l20))[24] != 0);
                    if (!t65) {
                        goto gm_lb9;
                    }
                    {
                        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l20), 24);
                    }
                    gm_l11 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    void * t66 = gm_l9;
                    gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
                    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                    gm_l12 = t68;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t69 = gm_l13;
                            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t71 = (t69 < t70);
                            if (!t71) {
                                goto gm_lb10;
                            }
                            {
                                {
                                    uint64_t t72 = gm_l13;
                                    void * t73 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t75 = gm_l13;
                                    gm_t6evimt84lndq t76 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t73) + (uintptr_t)t75 * 48));
                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t72);
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l21 + 16), t76);
                                }
                                {
                                    {
                                        uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                                        gm_l14 = t77;
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l21) + 16), 48);
                                        }
                                        {
                                            unsigned __int128 t78 = gm_l11;
                                            void * t79 = gm_l0;
                                            void * t80 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 8) + 8));
                                            uint64_t t82 = gm_l14;
                                            if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srchibrqtpmsqd9, 220, 71);
                                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t80) + (uintptr_t)t82 * 12) + 8));
                                            gm_t6evimt84lndq t84 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l15));
                                            gm_f_bits_of_jialgfq_s8bq5vr((void *)&gm_l22, (void *)NULL, cx, NULL, t79, &t84, t83);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                                            if (t85) {
                                            } else {
                                                gm_t08olq97rscn3 t86 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l22) + 16));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t86);
                                                goto gm_fdone;
                                            }
                                            unsigned __int128 t87 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l22) + 16));
                                            void * t88 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t89 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 8) + 8));
                                            uint64_t t90 = gm_l14;
                                            if ((uintptr_t)t90 >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)t90, t89, gm_srchibrqtpmsqd9, 220, 92);
                                            uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)t88) + (uintptr_t)t90 * 12));
                                            unsigned __int128 n92 = (unsigned __int128)t91;
                                            if (n92 >= 128) gm_trap_shift((uint64_t)n92, "u128", gm_srchibrqtpmsqd9, 220, 53);
                                            unsigned __int128 r93 = (unsigned __int128)((unsigned __int128)t87 << (int)n92);
                                            bool o94 = (unsigned __int128)(r93 >> (int)n92) != t87;
                                            if (o94) gm_trap("integer overflow in `<<`", gm_srchibrqtpmsqd9, 220, 53);
                                            unsigned __int128 t95 = r93;
                                            unsigned __int128 t96 = (unsigned __int128)(t78 | t95);
                                            gm_l11 = t96;
                                        }
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 220, 13);
                                }
gm_lb13:;
                            }
gm_lb12:;
                            uint64_t t97 = gm_l13;
                            uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t98;
                        }
                    }
gm_lb10:;
                    {
                        unsigned __int128 t99 = gm_l11;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t99);
                        goto gm_fdone;
                    }
                }
gm_lb9:;
            }
gm_lb8:;
            goto gm_lb1;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 214, 5);
    }
gm_lb1:;
    {
        gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        gm_b16_8 t101;
        GM_ST(void *, (uint8_t *)&t101, (void *)(gm_smlck3hjdsj0b));
        GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(29));
        gm_t08olq97rscn3 t102;
        gm_f_unsupported_mmpboja_s8bq5vr((void *)&t102, (void *)NULL, cx, NULL, t100, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t102);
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
__attribute__((aligned(4))) void gm_f_bits_of_jialgfq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_bits_of_jialgfq F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* w */
    unsigned __int128 gm_l4; /* low */
    uint8_t gm_l5; /* x */
    unsigned __int128 gm_l6; /* x */
    uint32_t gm_l7; /* k */
    gm_tcmkompbl09il gm_l8; /* u */
    void * gm_l9; /* a */
    gm_tcmkompbl09il gm_l10; /* bl */
    unsigned __int128 gm_l11; /* raw */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    GM_STACK_CHECK(&F, 1225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_t3d480iurj7vi gm_l16;
    gm_t57euh612ligr gm_l17;
    __int128 gm_l18;
    gm_ta24rd13gupia gm_l19;
    gm_t57euh612ligr gm_l20;
    gm_thf8as07kj3uj gm_l21;
    gm_t3d480iurj7vi gm_l22;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
    gm_t88rcucg1b7uk t19 = gm_l2;
    uint32_t t20 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t20;
    uint32_t t21 = gm_l3;
    uint8_t t22 = (t21 >= ((uint32_t)128ULL));
    if (t22) {
        unsigned __int128 t23 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
        gm_l4 = t23;
    } else {
        uint32_t t24 = gm_l3;
        unsigned __int128 n25 = (unsigned __int128)t24;
        if (n25 >= 128) gm_trap_shift((uint64_t)n25, "u128", gm_srchibrqtpmsqd9, 213, 47);
        unsigned __int128 r26 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n25);
        bool o27 = (unsigned __int128)(r26 >> (int)n25) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o27) gm_trap("integer overflow in `<<`", gm_srchibrqtpmsqd9, 213, 47);
        unsigned __int128 t28 = r26;
        unsigned __int128 x31 = t28;
        unsigned __int128 r29 = (unsigned __int128)(x31 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o30 = r29 > x31;
        if (o30) gm_trap("integer overflow in `-`", gm_srchibrqtpmsqd9, 213, 46);
        unsigned __int128 t32 = r29;
        gm_l4 = t32;
    }
    {
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)2ULL));
            if (!t34) {
                goto gm_lb2;
            }
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)a1) + 16));
            gm_l5 = t35;
            uint8_t t36 = gm_l5;
            if (t36) {
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
                ((uint8_t *)&gm_l16)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
                ((uint8_t *)&gm_l16)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            }
            memmove(gm_out, ((uint8_t *)&gm_l16), 48);
            goto gm_fdone;
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
            if (!t38) {
                goto gm_lb3;
            }
            unsigned __int128 t39 = GM_LD(unsigned __int128, (((uint8_t *)a1) + 16));
            gm_l6 = t39;
            unsigned __int128 t40 = gm_l6;
            unsigned __int128 t41 = gm_l4;
            unsigned __int128 t42 = (unsigned __int128)(t40 & t41);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t42);
            goto gm_fdone;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)10ULL));
            if (!t44) {
                goto gm_lb4;
            }
            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l7 = t45;
            {
                {
                    {
                        void * t46 = gm_l0;
                        gm_t88rcucg1b7uk t47 = gm_l2;
                        gm_f_union_of_rk4qb64((void *)&gm_l17, t46, GM_CONV(gm_csguankko4lmhd, t47));
                    }
                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l17))[24] != 0);
                    if (!t48) {
                        goto gm_lb6;
                    }
                    {
                        memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l17), 24);
                    }
                    {
                        void * t49 = GM_LD(void *, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 8) + 8));
                        uint32_t t51 = gm_l7;
                        if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srchibrqtpmsqd9, 217, 74);
                        gm_tbil905j7kv47 t52 = GM_LD(gm_tbil905j7kv47, ((((uint8_t *)t49) + (uintptr_t)t51 * 72) + 24));
                        gm_f_to_i128_o7ud1ue((void *)&gm_l19, &t52);
                    }
                    uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (t53) {
                        __int128 t54 = GM_LD(__int128, ((uint8_t *)&gm_l19));
                        gm_l18 = t54;
                    } else {
                        gm_l18 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    }
                    {
                        __int128 t55 = gm_l18;
                        unsigned __int128 t56;
                        memset(&t56, 0, sizeof t56); memcpy(&t56, ((uint8_t *)&t55), sizeof t56 < 16 ? sizeof t56 : 16);
                        unsigned __int128 t57 = gm_l4;
                        unsigned __int128 t58 = (unsigned __int128)(t56 & t57);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t58);
                        goto gm_fdone;
                    }
                }
gm_lb6:;
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)3ULL));
            if (!t60) {
                goto gm_lb7;
            }
            void * t61 = GM_LD(void *, (((uint8_t *)a1) + 16));
            gm_l9 = t61;
            {
                {
                    {
                        void * t62 = gm_l0;
                        void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                        gm_t88rcucg1b7uk t64 = gm_l2;
                        gm_f_bits_layout_u6kkccp_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t63, t64);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t65 = (uint8_t)((((uint8_t *)&gm_l20))[24] != 0);
                    if (!t65) {
                        goto gm_lb9;
                    }
                    {
                        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l20), 24);
                    }
                    gm_l11 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    void * t66 = gm_l9;
                    gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
                    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                    gm_l12 = t68;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t69 = gm_l13;
                            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t71 = (t69 < t70);
                            if (!t71) {
                                goto gm_lb10;
                            }
                            {
                                {
                                    uint64_t t72 = gm_l13;
                                    void * t73 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t75 = gm_l13;
                                    gm_t6evimt84lndq t76 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t73) + (uintptr_t)t75 * 48));
                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t72);
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l21 + 16), t76);
                                }
                                {
                                    {
                                        uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                                        gm_l14 = t77;
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l21) + 16), 48);
                                        }
                                        {
                                            unsigned __int128 t78 = gm_l11;
                                            void * t79 = gm_l0;
                                            void * t80 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 8) + 8));
                                            uint64_t t82 = gm_l14;
                                            if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srchibrqtpmsqd9, 220, 71);
                                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t80) + (uintptr_t)t82 * 12) + 8));
                                            gm_t6evimt84lndq t84 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l15));
                                            gm_f_bits_of_jialgfq_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t79, &t84, t83);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                                            if (t85) {
                                            } else {
                                                gm_t08olq97rscn3 t86 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l22) + 16));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t86);
                                                goto gm_fdone;
                                            }
                                            unsigned __int128 t87 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l22) + 16));
                                            void * t88 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t89 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 8) + 8));
                                            uint64_t t90 = gm_l14;
                                            if ((uintptr_t)t90 >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)t90, t89, gm_srchibrqtpmsqd9, 220, 92);
                                            uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)t88) + (uintptr_t)t90 * 12));
                                            unsigned __int128 n92 = (unsigned __int128)t91;
                                            if (n92 >= 128) gm_trap_shift((uint64_t)n92, "u128", gm_srchibrqtpmsqd9, 220, 53);
                                            unsigned __int128 r93 = (unsigned __int128)((unsigned __int128)t87 << (int)n92);
                                            bool o94 = (unsigned __int128)(r93 >> (int)n92) != t87;
                                            if (o94) gm_trap("integer overflow in `<<`", gm_srchibrqtpmsqd9, 220, 53);
                                            unsigned __int128 t95 = r93;
                                            unsigned __int128 t96 = (unsigned __int128)(t78 | t95);
                                            gm_l11 = t96;
                                        }
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 220, 13);
                                }
gm_lb13:;
                            }
gm_lb12:;
                            uint64_t t97 = gm_l13;
                            uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t98;
                        }
                    }
gm_lb10:;
                    {
                        unsigned __int128 t99 = gm_l11;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t99);
                        goto gm_fdone;
                    }
                }
gm_lb9:;
            }
gm_lb8:;
            goto gm_lb1;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 214, 5);
    }
gm_lb1:;
    {
        gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        gm_b16_8 t101;
        GM_ST(void *, (uint8_t *)&t101, (void *)(gm_smlck3hjdsj0b));
        GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(29));
        gm_t08olq97rscn3 t102;
        gm_f_unsupported_mmpboja_sso7d0d((void *)&t102, (void *)NULL, cx, NULL, t100, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t102);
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
inline __attribute__((aligned(4))) uint32_t gm_f_cell_sym_9t0bhel(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_cell_sym_9t0bhel F;
    void * gm_l0; /* g */
    void * gm_l1; /* cell */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* key */
    gm_tplpbqf3duvn3 gm_l4; /* x */
    uint32_t gm_l5; /* s */
    GM_STACK_CHECK(&F, 458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_thdmr9qicg35r gm_l6;
    void * t4 = gm_l1;
    uint64_t t5 = (uintptr_t)t4;
    gm_l3 = t5;
    {
        {
            void * t6 = gm_l0;
            void * t7 = (void *)(((uint8_t *)t6) + 2104);
            uint64_t t8 = gm_l3;
            gm_thdmr9qicg35r t9 = gm_f_get_rj52v4j(t7, t8);
            gm_l6 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_tplpbqf3duvn3 t11 = GM_LD(gm_tplpbqf3duvn3, ((uint8_t *)&gm_l6));
            gm_l4 = t11;
            uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            F.ret = t12;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 16);
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l2;
        uint64_t t18 = gm_f_align_of_jdv3811((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tq7l3f0hgmam0 t19;
        gm_f_new_data_qpu3e5p((void *)&t19, (void *)NULL, cx, NULL, t18, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t20 = gm_f_add_data_sjv48vb((void *)NULL, cx, NULL, t14, t15, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t20;
    }
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 432) + 4));
    if (t22) {
        void * t23 = gm_l0;
        uint32_t t24 = gm_l5;
        void * t25 = gm_l0;
        gm_t88rcucg1b7uk t26 = gm_l2;
        uint64_t t27 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        int64_t t28 = gm_f_data_cap_i3npfja((void *)NULL, cx, NULL, t23, t24, t27, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t29 = gm_l0;
    void * t30 = (void *)(((uint8_t *)t29) + 2104);
    uint64_t t31 = gm_l3;
    uint32_t t32 = gm_l5;
    gm_t88rcucg1b7uk t33 = gm_l2;
    gm_tplpbqf3duvn3 t34;
    GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t32);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t34 + 4), t33);
    gm_b0_1 t35 = gm_f_put_baj1tlp((void *)NULL, cx, NULL, t30, t31, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t36 = gm_l0;
        void * t37 = (void *)(((uint8_t *)t36) + 1072);
        void * t38 = gm_l1;
        gm_t88rcucg1b7uk t39 = gm_l2;
        uint32_t t40 = gm_l5;
        gm_t138r3lctj54l t41;
        GM_ST(void *, ((uint8_t *)&t41 + 0), t38);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 8), t39);
        GM_ST(uint32_t, ((uint8_t *)&t41 + 12), t40);
        gm_t59653503skif t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)4ULL));
        GM_ST(gm_t138r3lctj54l, ((uint8_t *)&t42 + 8), t41);
        gm_b0_1 t43 = gm_f_push_e52p2vo((void *)NULL, cx, NULL, t37, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t44 = gm_l5;
    F.ret = t44;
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
inline __attribute__((aligned(4))) uint32_t gm_f_cell_sym_9t0bhel_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_cell_sym_9t0bhel F;
    void * gm_l0; /* g */
    void * gm_l1; /* cell */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* key */
    gm_tplpbqf3duvn3 gm_l4; /* x */
    uint32_t gm_l5; /* s */
    GM_STACK_CHECK(&F, 458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_thdmr9qicg35r gm_l6;
    void * t4 = gm_l1;
    uint64_t t5 = (uintptr_t)t4;
    gm_l3 = t5;
    {
        {
            void * t6 = gm_l0;
            void * t7 = (void *)(((uint8_t *)t6) + 2104);
            uint64_t t8 = gm_l3;
            gm_thdmr9qicg35r t9 = gm_f_get_rj52v4j(t7, t8);
            gm_l6 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_tplpbqf3duvn3 t11 = GM_LD(gm_tplpbqf3duvn3, ((uint8_t *)&gm_l6));
            gm_l4 = t11;
            uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            F.ret = t12;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 16);
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l2;
        uint64_t t18 = gm_f_align_of_jdv3811_s8bq5vr((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tq7l3f0hgmam0 t19;
        gm_f_new_data_qpu3e5p_s8bq5vr((void *)&t19, (void *)NULL, cx, NULL, t18, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t20 = gm_f_add_data_sjv48vb_s8bq5vr((void *)NULL, cx, NULL, t14, t15, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t20;
    }
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 432) + 4));
    if (t22) {
        void * t23 = gm_l0;
        uint32_t t24 = gm_l5;
        void * t25 = gm_l0;
        gm_t88rcucg1b7uk t26 = gm_l2;
        uint64_t t27 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        int64_t t28 = gm_f_data_cap_i3npfja_s8bq5vr((void *)NULL, cx, NULL, t23, t24, t27, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t29 = gm_l0;
    void * t30 = (void *)(((uint8_t *)t29) + 2104);
    uint64_t t31 = gm_l3;
    uint32_t t32 = gm_l5;
    gm_t88rcucg1b7uk t33 = gm_l2;
    gm_tplpbqf3duvn3 t34;
    GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t32);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t34 + 4), t33);
    gm_b0_1 t35 = gm_f_put_baj1tlp_s8bq5vr((void *)NULL, cx, NULL, t30, t31, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t36 = gm_l0;
        void * t37 = (void *)(((uint8_t *)t36) + 1072);
        void * t38 = gm_l1;
        gm_t88rcucg1b7uk t39 = gm_l2;
        uint32_t t40 = gm_l5;
        gm_t138r3lctj54l t41;
        GM_ST(void *, ((uint8_t *)&t41 + 0), t38);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 8), t39);
        GM_ST(uint32_t, ((uint8_t *)&t41 + 12), t40);
        gm_t59653503skif t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)4ULL));
        GM_ST(gm_t138r3lctj54l, ((uint8_t *)&t42 + 8), t41);
        gm_b0_1 t43 = gm_f_push_e52p2vo_s8bq5vr((void *)NULL, cx, NULL, t37, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t44 = gm_l5;
    F.ret = t44;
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
inline __attribute__((aligned(4))) uint32_t gm_f_cell_sym_9t0bhel_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_cell_sym_9t0bhel F;
    void * gm_l0; /* g */
    void * gm_l1; /* cell */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* key */
    gm_tplpbqf3duvn3 gm_l4; /* x */
    uint32_t gm_l5; /* s */
    GM_STACK_CHECK(&F, 458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_thdmr9qicg35r gm_l6;
    void * t4 = gm_l1;
    uint64_t t5 = (uintptr_t)t4;
    gm_l3 = t5;
    {
        {
            void * t6 = gm_l0;
            void * t7 = (void *)(((uint8_t *)t6) + 2104);
            uint64_t t8 = gm_l3;
            gm_thdmr9qicg35r t9 = gm_f_get_rj52v4j(t7, t8);
            gm_l6 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_tplpbqf3duvn3 t11 = GM_LD(gm_tplpbqf3duvn3, ((uint8_t *)&gm_l6));
            gm_l4 = t11;
            uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            F.ret = t12;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 16);
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l2;
        uint64_t t18 = gm_f_align_of_jdv3811_sso7d0d((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tq7l3f0hgmam0 t19;
        gm_f_new_data_qpu3e5p_sso7d0d((void *)&t19, (void *)NULL, cx, NULL, t18, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t20 = gm_f_add_data_sjv48vb_sso7d0d((void *)NULL, cx, NULL, t14, t15, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t20;
    }
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 432) + 4));
    if (t22) {
        void * t23 = gm_l0;
        uint32_t t24 = gm_l5;
        void * t25 = gm_l0;
        gm_t88rcucg1b7uk t26 = gm_l2;
        uint64_t t27 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        int64_t t28 = gm_f_data_cap_i3npfja_sso7d0d((void *)NULL, cx, NULL, t23, t24, t27, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t29 = gm_l0;
    void * t30 = (void *)(((uint8_t *)t29) + 2104);
    uint64_t t31 = gm_l3;
    uint32_t t32 = gm_l5;
    gm_t88rcucg1b7uk t33 = gm_l2;
    gm_tplpbqf3duvn3 t34;
    GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t32);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t34 + 4), t33);
    gm_b0_1 t35 = gm_f_put_baj1tlp_sso7d0d((void *)NULL, cx, NULL, t30, t31, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t36 = gm_l0;
        void * t37 = (void *)(((uint8_t *)t36) + 1072);
        void * t38 = gm_l1;
        gm_t88rcucg1b7uk t39 = gm_l2;
        uint32_t t40 = gm_l5;
        gm_t138r3lctj54l t41;
        GM_ST(void *, ((uint8_t *)&t41 + 0), t38);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 8), t39);
        GM_ST(uint32_t, ((uint8_t *)&t41 + 12), t40);
        gm_t59653503skif t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)4ULL));
        GM_ST(gm_t138r3lctj54l, ((uint8_t *)&t42 + 8), t41);
        gm_b0_1 t43 = gm_f_push_e52p2vo_sso7d0d((void *)NULL, cx, NULL, t37, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t44 = gm_l5;
    F.ret = t44;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_sym_ue21b12(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_sym_ue21b12 F;
    void * gm_l0; /* g */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l5;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_t9805qtonbsag t6 = gm_f_const_id_2mlh0og(t3, GM_CONV(gm_cseahvg8v7p0vs, t4), GM_CONV(gm_csguankko4lmhd, t5));
    gm_l5 = t6;
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t7) {
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l3 = t8;
    } else {
        gm_t9805qtonbsag t9;
        memset(&t9, 0, sizeof t9);
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 8));
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 2280));
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 2280) + 8));
    uint32_t t14 = gm_l3;
    if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srchibrqtpmsqd9, 7, 13);
    uint8_t t15 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t12) + (uintptr_t)t14 * 88) + 80)) != 0);
    if (t15) {
        void * t16 = GM_LD(void *, ((((uint8_t *)t12) + (uintptr_t)t14 * 88) + 80));
        gm_l4 = t16;
    } else {
        gm_t9805qtonbsag t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    void * t19 = gm_l4;
    gm_t88rcucg1b7uk t20 = gm_l2;
    uint32_t t21 = gm_f_cell_sym_9t0bhel((void *)NULL, cx, NULL, t18, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t22), t21);
    ((uint8_t *)&t22)[4] = 1;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_sym_ue21b12_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_sym_ue21b12 F;
    void * gm_l0; /* g */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l5;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_t9805qtonbsag t6 = gm_f_const_id_2mlh0og(t3, GM_CONV(gm_cseahvg8v7p0vs, t4), GM_CONV(gm_csguankko4lmhd, t5));
    gm_l5 = t6;
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t7) {
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l3 = t8;
    } else {
        gm_t9805qtonbsag t9;
        memset(&t9, 0, sizeof t9);
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 8));
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 2280));
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 2280) + 8));
    uint32_t t14 = gm_l3;
    if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srchibrqtpmsqd9, 7, 13);
    uint8_t t15 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t12) + (uintptr_t)t14 * 88) + 80)) != 0);
    if (t15) {
        void * t16 = GM_LD(void *, ((((uint8_t *)t12) + (uintptr_t)t14 * 88) + 80));
        gm_l4 = t16;
    } else {
        gm_t9805qtonbsag t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    void * t19 = gm_l4;
    gm_t88rcucg1b7uk t20 = gm_l2;
    uint32_t t21 = gm_f_cell_sym_9t0bhel_s8bq5vr((void *)NULL, cx, NULL, t18, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t22), t21);
    ((uint8_t *)&t22)[4] = 1;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_sym_ue21b12_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_sym_ue21b12 F;
    void * gm_l0; /* g */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l5;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_t9805qtonbsag t6 = gm_f_const_id_2mlh0og(t3, GM_CONV(gm_cseahvg8v7p0vs, t4), GM_CONV(gm_csguankko4lmhd, t5));
    gm_l5 = t6;
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t7) {
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l3 = t8;
    } else {
        gm_t9805qtonbsag t9;
        memset(&t9, 0, sizeof t9);
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 8));
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 2280));
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 2280) + 8));
    uint32_t t14 = gm_l3;
    if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srchibrqtpmsqd9, 7, 13);
    uint8_t t15 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t12) + (uintptr_t)t14 * 88) + 80)) != 0);
    if (t15) {
        void * t16 = GM_LD(void *, ((((uint8_t *)t12) + (uintptr_t)t14 * 88) + 80));
        gm_l4 = t16;
    } else {
        gm_t9805qtonbsag t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    void * t19 = gm_l4;
    gm_t88rcucg1b7uk t20 = gm_l2;
    uint32_t t21 = gm_f_cell_sym_9t0bhel_sso7d0d((void *)NULL, cx, NULL, t18, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t22), t21);
    ((uint8_t *)&t22)[4] = 1;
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
extern __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_foreign_place_phq00oc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_global_addr_ottavdo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_global_addr_ottavdo F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* decl */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* g */
    uint64_t gm_l4; /* i */
    gm_t08olq97rscn3 gm_l6; /* u */
    uint32_t gm_l7; /* s */
    uint32_t gm_l8; /* a */
    GM_STACK_CHECK(&F, 902u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l9;
    gm_b16_8 gm_l10;
    gm_b16_8 gm_l11;
    gm_tva3l626rrqd5 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_l3 = t9;
    void * t10 = gm_l3;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    uint64_t t12 = gm_l1;
    gm_tf5srh4mp4b3i t13 = gm_f_global_index_q3mtqph(t11, t12);
    gm_l9 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
        gm_l4 = t15;
    } else {
        void * t16 = gm_l0;
        gm_tl874t2atnlh3 t17 = gm_l2;
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sk7tgk6pi62vu));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(13));
        gm_b0_1 t19 = gm_f_give_up_achk6e2((void *)NULL, cx, NULL, t16, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t20 = gm_l0;
        uint32_t t21 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t20, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
    }
    {
        void * t22 = gm_l3;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 1752));
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 1752) + 8));
        uint64_t t26 = gm_l4;
        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srchibrqtpmsqd9, 39, 11);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t24) + (uintptr_t)t26 * 104), 104);
    }
    {
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_scc54gv4a7k04));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
        gm_th2lqbo77pvsc t28;
        GM_ST(uint8_t, (uint8_t *)&t28 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t28 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t28 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t28), t27);
        ((uint8_t *)&t28)[16] = 1;
        gm_th2lqbo77pvsc t29 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l5) + 56));
        uint8_t t30 = (gm_eq0ogca82g1f(((uint8_t *)&t29), ((uint8_t *)&t28)));
        if (t30) {
            void * t31 = gm_l0;
            void * t32 = gm_l0;
            void * t33 = gm_l3;
            gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t33) + 432) + 1));
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&t34) + 0));
            uint8_t t36 = (uint8_t)((t35 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)2ULL));
            if (t36) {
                gm_b16_8 t38;
                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sq1lm36ghvsmn));
                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(6));
                gm_l10 = t38;
            } else {
                void * t39 = gm_l3;
                gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t39) + 432) + 1));
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&t40) + 0));
                uint8_t t42 = (uint8_t)((t41 == ((uint8_t)1ULL)));
                gm_t9qkh0rsooc8d t43;
                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)1ULL));
                if (t42) {
                    gm_b16_8 t44;
                    GM_ST(void *, (uint8_t *)&t44, (void *)(gm_steedqlnueqqr));
                    GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(7));
                    gm_l11 = t44;
                } else {
                    gm_b16_8 t45;
                    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sm41p5lb3vud9));
                    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(16));
                    gm_l11 = t45;
                }
                gm_b16_8 t46 = gm_l11;
                gm_l10 = t46;
            }
            gm_b16_8 t47 = gm_l10;
            gm_t9qkh0rsooc8d t48;
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
            gm_b16_8 t49 = gm_f_empty_slice_d914i5u();
            gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
            uint32_t t51 = gm_f_call_rt_7ejf901((void *)NULL, cx, NULL, t32, t47, t48, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t52 = gm_f_foreign_place_phq00oc((void *)NULL, cx, NULL, t31, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t52;
            goto gm_fret;
        }
    }
    {
        void * t53 = gm_l3;
        uint64_t t54 = gm_l4;
        gm_f_global_sym_40de1d4((void *)&gm_l12, (void *)NULL, cx, NULL, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t55) {
        uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 8));
        gm_l7 = t56;
    } else {
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l12) + 8), 32);
        void * t57 = gm_l0;
        {
            {
                uint8_t t58 = (uint8_t)(((((uint8_t *)t57) + 992))[32] != 0);
                if (t58) {
                    goto gm_lb2;
                }
                gm_l13 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l13 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 42, 12);
        }
gm_lb1:;
        uint8_t t59 = gm_l13;
        if (t59) {
            void * t60 = gm_l0;
            gm_t08olq97rscn3 t61 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
            gm_t1s75i08qtptd t62;
            GM_ST(uint8_t, (uint8_t *)&t62 + 33, 0);
            GM_ST(uint16_t, (uint8_t *)&t62 + 34, 0);
            GM_ST(uint32_t, (uint8_t *)&t62 + 36, 0);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t62), t61);
            ((uint8_t *)&t62)[32] = 1;
            GM_ST(gm_t1s75i08qtptd, (((uint8_t *)t60) + 992), t62);
        }
        void * t63 = gm_l0;
        uint32_t t64 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t63, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t64;
        goto gm_fret;
    }
    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
    if (t65) {
        void * t66 = gm_l0;
        gm_t9qkh0rsooc8d t67 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t68 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t70 = gm_l7;
        gm_t9qkh0rsooc8d t71;
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)5ULL));
        gm_tv02ib90236ti t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t72 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 0), t71);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 1), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 2), t68);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 3), t69);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 20), t70);
        GM_ST(uint32_t, ((uint8_t *)&t72 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t72 + 32), ((int64_t)0LL));
        uint32_t t73 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t66, &t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t73;
    } else {
        void * t74 = gm_l0;
        uint32_t t75 = gm_l7;
        uint32_t t76 = gm_f_sym_addr_mpd3avl((void *)NULL, cx, NULL, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t76;
    }
    void * t77 = gm_l3;
    uint8_t t78 = GM_LD(uint8_t, ((((uint8_t *)t77) + 432) + 4));
    uint8_t t79 = (uint8_t)!t78;
    if (t79) {
        uint32_t t80 = gm_l8;
        F.ret = t80;
        goto gm_fret;
    }
    {
        {
            uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l5) + 56))[16] != 0);
            if (t81) {
                goto gm_lb5;
            }
            gm_l14 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l14 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 47, 8);
    }
gm_lb4:;
    uint8_t t82 = gm_l14;
    if (t82) {
        void * t83 = gm_l0;
        uint32_t t84 = gm_l8;
        uint32_t t85 = gm_f_foreign_place_phq00oc((void *)NULL, cx, NULL, t83, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t85;
        goto gm_fret;
    }
    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
    if (t86) {
        void * t87 = gm_l0;
        uint32_t t88 = gm_l8;
        uint32_t t89 = gm_l7;
        void * t90 = gm_l3;
        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 24));
        uint64_t t92 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t90, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t93 = gm_f_thread_object_coajc89((void *)NULL, cx, NULL, t87, t88, t89, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t93;
        goto gm_fret;
    }
    void * t94 = gm_l0;
    uint32_t t95 = gm_l8;
    void * t96 = gm_l0;
    void * t97 = gm_l3;
    uint32_t t98 = gm_l7;
    void * t99 = gm_l3;
    gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 24));
    uint64_t t101 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t99, t100);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int64_t t102 = gm_f_data_cap_i3npfja((void *)NULL, cx, NULL, t97, t98, t101, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t103 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t96, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t104 = gm_f_pointer_0375rn1((void *)NULL, cx, NULL, t94, t95, t103);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t104;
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
__attribute__((aligned(4))) uint32_t gm_f_global_addr_ottavdo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_global_addr_ottavdo F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* decl */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* g */
    uint64_t gm_l4; /* i */
    gm_t08olq97rscn3 gm_l6; /* u */
    uint32_t gm_l7; /* s */
    uint32_t gm_l8; /* a */
    GM_STACK_CHECK(&F, 902u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l9;
    gm_b16_8 gm_l10;
    gm_b16_8 gm_l11;
    gm_tva3l626rrqd5 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_l3 = t9;
    void * t10 = gm_l3;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    uint64_t t12 = gm_l1;
    gm_tf5srh4mp4b3i t13 = gm_f_global_index_q3mtqph(t11, t12);
    gm_l9 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
        gm_l4 = t15;
    } else {
        void * t16 = gm_l0;
        gm_tl874t2atnlh3 t17 = gm_l2;
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sk7tgk6pi62vu));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(13));
        gm_b0_1 t19 = gm_f_give_up_achk6e2_s8bq5vr((void *)NULL, cx, NULL, t16, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t20 = gm_l0;
        uint32_t t21 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t20, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
    }
    {
        void * t22 = gm_l3;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 1752));
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 1752) + 8));
        uint64_t t26 = gm_l4;
        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srchibrqtpmsqd9, 39, 11);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t24) + (uintptr_t)t26 * 104), 104);
    }
    {
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_scc54gv4a7k04));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
        gm_th2lqbo77pvsc t28;
        GM_ST(uint8_t, (uint8_t *)&t28 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t28 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t28 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t28), t27);
        ((uint8_t *)&t28)[16] = 1;
        gm_th2lqbo77pvsc t29 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l5) + 56));
        uint8_t t30 = (gm_eq0ogca82g1f(((uint8_t *)&t29), ((uint8_t *)&t28)));
        if (t30) {
            void * t31 = gm_l0;
            void * t32 = gm_l0;
            void * t33 = gm_l3;
            gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t33) + 432) + 1));
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&t34) + 0));
            uint8_t t36 = (uint8_t)((t35 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)2ULL));
            if (t36) {
                gm_b16_8 t38;
                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sq1lm36ghvsmn));
                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(6));
                gm_l10 = t38;
            } else {
                void * t39 = gm_l3;
                gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t39) + 432) + 1));
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&t40) + 0));
                uint8_t t42 = (uint8_t)((t41 == ((uint8_t)1ULL)));
                gm_t9qkh0rsooc8d t43;
                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)1ULL));
                if (t42) {
                    gm_b16_8 t44;
                    GM_ST(void *, (uint8_t *)&t44, (void *)(gm_steedqlnueqqr));
                    GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(7));
                    gm_l11 = t44;
                } else {
                    gm_b16_8 t45;
                    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sm41p5lb3vud9));
                    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(16));
                    gm_l11 = t45;
                }
                gm_b16_8 t46 = gm_l11;
                gm_l10 = t46;
            }
            gm_b16_8 t47 = gm_l10;
            gm_t9qkh0rsooc8d t48;
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
            gm_b16_8 t49 = gm_f_empty_slice_d914i5u();
            gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
            uint32_t t51 = gm_f_call_rt_7ejf901_s8bq5vr((void *)NULL, cx, NULL, t32, t47, t48, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t52 = gm_f_foreign_place_phq00oc_s8bq5vr((void *)NULL, cx, NULL, t31, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t52;
            goto gm_fret;
        }
    }
    {
        void * t53 = gm_l3;
        uint64_t t54 = gm_l4;
        gm_f_global_sym_40de1d4_s8bq5vr((void *)&gm_l12, (void *)NULL, cx, NULL, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t55) {
        uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 8));
        gm_l7 = t56;
    } else {
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l12) + 8), 32);
        void * t57 = gm_l0;
        {
            {
                uint8_t t58 = (uint8_t)(((((uint8_t *)t57) + 992))[32] != 0);
                if (t58) {
                    goto gm_lb2;
                }
                gm_l13 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l13 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 42, 12);
        }
gm_lb1:;
        uint8_t t59 = gm_l13;
        if (t59) {
            void * t60 = gm_l0;
            gm_t08olq97rscn3 t61 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
            gm_t1s75i08qtptd t62;
            GM_ST(uint8_t, (uint8_t *)&t62 + 33, 0);
            GM_ST(uint16_t, (uint8_t *)&t62 + 34, 0);
            GM_ST(uint32_t, (uint8_t *)&t62 + 36, 0);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t62), t61);
            ((uint8_t *)&t62)[32] = 1;
            GM_ST(gm_t1s75i08qtptd, (((uint8_t *)t60) + 992), t62);
        }
        void * t63 = gm_l0;
        uint32_t t64 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t63, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t64;
        goto gm_fret;
    }
    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
    if (t65) {
        void * t66 = gm_l0;
        gm_t9qkh0rsooc8d t67 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t68 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t70 = gm_l7;
        gm_t9qkh0rsooc8d t71;
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)5ULL));
        gm_tv02ib90236ti t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t72 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 0), t71);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 1), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 2), t68);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 3), t69);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 20), t70);
        GM_ST(uint32_t, ((uint8_t *)&t72 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t72 + 32), ((int64_t)0LL));
        uint32_t t73 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t66, &t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t73;
    } else {
        void * t74 = gm_l0;
        uint32_t t75 = gm_l7;
        uint32_t t76 = gm_f_sym_addr_mpd3avl_s8bq5vr((void *)NULL, cx, NULL, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t76;
    }
    void * t77 = gm_l3;
    uint8_t t78 = GM_LD(uint8_t, ((((uint8_t *)t77) + 432) + 4));
    uint8_t t79 = (uint8_t)!t78;
    if (t79) {
        uint32_t t80 = gm_l8;
        F.ret = t80;
        goto gm_fret;
    }
    {
        {
            uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l5) + 56))[16] != 0);
            if (t81) {
                goto gm_lb5;
            }
            gm_l14 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l14 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 47, 8);
    }
gm_lb4:;
    uint8_t t82 = gm_l14;
    if (t82) {
        void * t83 = gm_l0;
        uint32_t t84 = gm_l8;
        uint32_t t85 = gm_f_foreign_place_phq00oc_s8bq5vr((void *)NULL, cx, NULL, t83, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t85;
        goto gm_fret;
    }
    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
    if (t86) {
        void * t87 = gm_l0;
        uint32_t t88 = gm_l8;
        uint32_t t89 = gm_l7;
        void * t90 = gm_l3;
        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 24));
        uint64_t t92 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t90, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t93 = gm_f_thread_object_coajc89_s8bq5vr((void *)NULL, cx, NULL, t87, t88, t89, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t93;
        goto gm_fret;
    }
    void * t94 = gm_l0;
    uint32_t t95 = gm_l8;
    void * t96 = gm_l0;
    void * t97 = gm_l3;
    uint32_t t98 = gm_l7;
    void * t99 = gm_l3;
    gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 24));
    uint64_t t101 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t99, t100);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int64_t t102 = gm_f_data_cap_i3npfja_s8bq5vr((void *)NULL, cx, NULL, t97, t98, t101, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t103 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t96, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t104 = gm_f_pointer_0375rn1_s8bq5vr((void *)NULL, cx, NULL, t94, t95, t103);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t104;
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
__attribute__((aligned(4))) uint32_t gm_f_global_addr_ottavdo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_global_addr_ottavdo F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* decl */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* g */
    uint64_t gm_l4; /* i */
    gm_t08olq97rscn3 gm_l6; /* u */
    uint32_t gm_l7; /* s */
    uint32_t gm_l8; /* a */
    GM_STACK_CHECK(&F, 902u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l9;
    gm_b16_8 gm_l10;
    gm_b16_8 gm_l11;
    gm_tva3l626rrqd5 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_l3 = t9;
    void * t10 = gm_l3;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    uint64_t t12 = gm_l1;
    gm_tf5srh4mp4b3i t13 = gm_f_global_index_q3mtqph(t11, t12);
    gm_l9 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
        gm_l4 = t15;
    } else {
        void * t16 = gm_l0;
        gm_tl874t2atnlh3 t17 = gm_l2;
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sk7tgk6pi62vu));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(13));
        gm_b0_1 t19 = gm_f_give_up_achk6e2_sso7d0d((void *)NULL, cx, NULL, t16, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t20 = gm_l0;
        uint32_t t21 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t20, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
    }
    {
        void * t22 = gm_l3;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 1752));
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 1752) + 8));
        uint64_t t26 = gm_l4;
        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srchibrqtpmsqd9, 39, 11);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t24) + (uintptr_t)t26 * 104), 104);
    }
    {
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_scc54gv4a7k04));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
        gm_th2lqbo77pvsc t28;
        GM_ST(uint8_t, (uint8_t *)&t28 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t28 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t28 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t28), t27);
        ((uint8_t *)&t28)[16] = 1;
        gm_th2lqbo77pvsc t29 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l5) + 56));
        uint8_t t30 = (gm_eq0ogca82g1f(((uint8_t *)&t29), ((uint8_t *)&t28)));
        if (t30) {
            void * t31 = gm_l0;
            void * t32 = gm_l0;
            void * t33 = gm_l3;
            gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t33) + 432) + 1));
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&t34) + 0));
            uint8_t t36 = (uint8_t)((t35 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)2ULL));
            if (t36) {
                gm_b16_8 t38;
                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sq1lm36ghvsmn));
                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(6));
                gm_l10 = t38;
            } else {
                void * t39 = gm_l3;
                gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t39) + 432) + 1));
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&t40) + 0));
                uint8_t t42 = (uint8_t)((t41 == ((uint8_t)1ULL)));
                gm_t9qkh0rsooc8d t43;
                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)1ULL));
                if (t42) {
                    gm_b16_8 t44;
                    GM_ST(void *, (uint8_t *)&t44, (void *)(gm_steedqlnueqqr));
                    GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(7));
                    gm_l11 = t44;
                } else {
                    gm_b16_8 t45;
                    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sm41p5lb3vud9));
                    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(16));
                    gm_l11 = t45;
                }
                gm_b16_8 t46 = gm_l11;
                gm_l10 = t46;
            }
            gm_b16_8 t47 = gm_l10;
            gm_t9qkh0rsooc8d t48;
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
            gm_b16_8 t49 = gm_f_empty_slice_d914i5u();
            gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
            uint32_t t51 = gm_f_call_rt_7ejf901_sso7d0d((void *)NULL, cx, NULL, t32, t47, t48, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t52 = gm_f_foreign_place_phq00oc_sso7d0d((void *)NULL, cx, NULL, t31, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t52;
            goto gm_fret;
        }
    }
    {
        void * t53 = gm_l3;
        uint64_t t54 = gm_l4;
        gm_f_global_sym_40de1d4_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t55) {
        uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 8));
        gm_l7 = t56;
    } else {
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l12) + 8), 32);
        void * t57 = gm_l0;
        {
            {
                uint8_t t58 = (uint8_t)(((((uint8_t *)t57) + 992))[32] != 0);
                if (t58) {
                    goto gm_lb2;
                }
                gm_l13 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l13 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 42, 12);
        }
gm_lb1:;
        uint8_t t59 = gm_l13;
        if (t59) {
            void * t60 = gm_l0;
            gm_t08olq97rscn3 t61 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
            gm_t1s75i08qtptd t62;
            GM_ST(uint8_t, (uint8_t *)&t62 + 33, 0);
            GM_ST(uint16_t, (uint8_t *)&t62 + 34, 0);
            GM_ST(uint32_t, (uint8_t *)&t62 + 36, 0);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t62), t61);
            ((uint8_t *)&t62)[32] = 1;
            GM_ST(gm_t1s75i08qtptd, (((uint8_t *)t60) + 992), t62);
        }
        void * t63 = gm_l0;
        uint32_t t64 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t63, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t64;
        goto gm_fret;
    }
    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
    if (t65) {
        void * t66 = gm_l0;
        gm_t9qkh0rsooc8d t67 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t68 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t70 = gm_l7;
        gm_t9qkh0rsooc8d t71;
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)5ULL));
        gm_tv02ib90236ti t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t72 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 0), t71);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 1), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 2), t68);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 3), t69);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t72 + 20), t70);
        GM_ST(uint32_t, ((uint8_t *)&t72 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t72 + 32), ((int64_t)0LL));
        uint32_t t73 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t66, &t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t73;
    } else {
        void * t74 = gm_l0;
        uint32_t t75 = gm_l7;
        uint32_t t76 = gm_f_sym_addr_mpd3avl_sso7d0d((void *)NULL, cx, NULL, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t76;
    }
    void * t77 = gm_l3;
    uint8_t t78 = GM_LD(uint8_t, ((((uint8_t *)t77) + 432) + 4));
    uint8_t t79 = (uint8_t)!t78;
    if (t79) {
        uint32_t t80 = gm_l8;
        F.ret = t80;
        goto gm_fret;
    }
    {
        {
            uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l5) + 56))[16] != 0);
            if (t81) {
                goto gm_lb5;
            }
            gm_l14 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l14 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 47, 8);
    }
gm_lb4:;
    uint8_t t82 = gm_l14;
    if (t82) {
        void * t83 = gm_l0;
        uint32_t t84 = gm_l8;
        uint32_t t85 = gm_f_foreign_place_phq00oc_sso7d0d((void *)NULL, cx, NULL, t83, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t85;
        goto gm_fret;
    }
    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
    if (t86) {
        void * t87 = gm_l0;
        uint32_t t88 = gm_l8;
        uint32_t t89 = gm_l7;
        void * t90 = gm_l3;
        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 24));
        uint64_t t92 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t90, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t93 = gm_f_thread_object_coajc89_sso7d0d((void *)NULL, cx, NULL, t87, t88, t89, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t93;
        goto gm_fret;
    }
    void * t94 = gm_l0;
    uint32_t t95 = gm_l8;
    void * t96 = gm_l0;
    void * t97 = gm_l3;
    uint32_t t98 = gm_l7;
    void * t99 = gm_l3;
    gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 24));
    uint64_t t101 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t99, t100);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int64_t t102 = gm_f_data_cap_i3npfja_sso7d0d((void *)NULL, cx, NULL, t97, t98, t101, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t103 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t96, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t104 = gm_f_pointer_0375rn1_sso7d0d((void *)NULL, cx, NULL, t94, t95, t103);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t104;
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
__attribute__((aligned(4))) void gm_f_global_sym_40de1d4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_global_sym_40de1d4 F;
    void * gm_l0; /* g */
    uint64_t gm_l1; /* i */
    gm_b16_8 gm_l3; /* name */
    uint64_t gm_l4; /* align */
    uint32_t gm_l6; /* s */
    uint32_t gm_l7; /* pointers */
    uint64_t gm_l8; /* n */
    void * gm_l9; /* cell */
    GM_STACK_CHECK(&F, 1214u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l12;
    gm_t8rvmr21gq30n gm_l13;
    gm_tb31k5l794t7p gm_l14;
    {
        for (;;) {
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 2064) + 8));
            uint64_t t17 = gm_l1;
            uint8_t t18 = (t16 <= t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 2064);
                gm_b0_1 t21 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t20, ((uint32_t)4294967295ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 2064));
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 2064) + 8));
    uint64_t t25 = gm_l1;
    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srchibrqtpmsqd9, 73, 8);
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
    uint8_t t27 = (!(t26 == ((uint32_t)4294967295ULL)));
    if (t27) {
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2064));
        uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2064) + 8));
        uint64_t t31 = gm_l1;
        if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srchibrqtpmsqd9, 73, 42);
        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t29) + (uintptr_t)t31 * 4));
        memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
        ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t32);
        goto gm_fdone;
    }
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
        void * t35 = GM_LD(void *, (((uint8_t *)t34) + 1752));
        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 1752) + 8));
        uint64_t t37 = gm_l1;
        if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srchibrqtpmsqd9, 74, 11);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t35) + (uintptr_t)t37 * 104), 104);
    }
    {
        {
            uint8_t t38 = (uint8_t)(((((uint8_t *)&F.l2) + 56))[16] != 0);
            if (!t38) {
                goto gm_lb5;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
            gm_l3 = t39;
            void * t40 = gm_l0;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 2064));
            uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 2064) + 8));
            uint64_t t43 = gm_l1;
            if ((uintptr_t)t43 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t43, t42, gm_srchibrqtpmsqd9, 76, 9);
            void * t44 = gm_l0;
            void * t45 = (void *)(((uint8_t *)t44) + 16);
            gm_b16_8 t46 = gm_l3;
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            uint32_t t48 = gm_f_extern_2qrpc5q((void *)NULL, cx, NULL, t45, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4), t48);
            void * t49 = gm_l0;
            void * t50 = GM_LD(void *, (((uint8_t *)t49) + 2064));
            uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 2064) + 8));
            uint64_t t52 = gm_l1;
            if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srchibrqtpmsqd9, 77, 16);
            uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
            memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
            ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
            GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t53);
            goto gm_fdone;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t54 = gm_l0;
    gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
    uint64_t t56 = gm_f_align_of_jdv3811((void *)NULL, cx, NULL, t54, t55);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t57 = (uint8_t)(((((uint8_t *)&F.l2) + 80))[8] != 0);
    if (t57) {
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 80));
        gm_l12 = t58;
    } else {
        gm_l12 = ((uint64_t)1ULL);
    }
    uint64_t t59 = gm_l12;
    uint64_t t60 = (t56 > t59 ? t56 : t59);
    gm_l4 = t60;
    void * t61 = gm_l0;
    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 432) + 4));
    if (t62) {
        void * t63 = gm_l0;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
        uint64_t t65 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t63, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t66 = gm_l4;
        uint64_t t67 = gm_f_object_align_uqqbd15(((uint64_t)8ULL), t65, t66);
        gm_l4 = t67;
    }
    {
        uint64_t t68 = gm_l4;
        gm_f_new_data_qpu3e5p((void *)&F.l5, (void *)NULL, cx, NULL, t68, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
    GM_ST(uint8_t, (((uint8_t *)&F.l5) + 57), t69);
    void * t70 = gm_l0;
    gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
    uint64_t t72 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t70, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t73 = (t72 > ((uint64_t)1ULL) ? t72 : ((uint64_t)1ULL));
    GM_ST(uint64_t, (((uint8_t *)&F.l5) + 40), t73);
    {
        void * t74 = gm_l0;
        void * t75 = (void *)(((uint8_t *)t74) + 16);
        gm_b16_8 t76;
        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(0));
        uint32_t t77 = gm_f_add_data_sjv48vb((void *)NULL, cx, NULL, t75, t76, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t77;
    }
    void * t78 = gm_l0;
    void * t79 = GM_LD(void *, (((uint8_t *)t78) + 2064));
    uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t78) + 2064) + 8));
    uint64_t t81 = gm_l1;
    if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srchibrqtpmsqd9, 86, 5);
    uint32_t t82 = gm_l6;
    GM_ST(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4), t82);
    {
        {
            void * t83 = gm_l0;
            uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t83) + 432) + 4));
            if (!t84) {
                goto gm_lb7;
            }
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            uint8_t t86 = (uint8_t)!t85;
            if (!t86) {
                goto gm_lb7;
            }
            void * t87 = gm_l0;
            uint32_t t88 = gm_l6;
            void * t89 = gm_l0;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
            uint64_t t91 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            int64_t t92 = gm_f_data_cap_i3npfja((void *)NULL, cx, NULL, t87, t88, t91, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    gm_l7 = ((uint32_t)4294967295ULL);
    gm_l8 = ((uint64_t)0ULL);
    {
        {
            uint8_t t93 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 96)) != 0);
            if (!t93) {
                goto gm_lb9;
            }
            void * t94 = GM_LD(void *, (((uint8_t *)&F.l2) + 96));
            gm_l9 = t94;
            {
                void * t95 = gm_l0;
                void * t96 = gm_l9;
                gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
                uint64_t t98 = gm_l4;
                gm_t6evimt84lndq t99 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t96));
                gm_f_value_data_46qj6g7((void *)&gm_l13, (void *)NULL, cx, NULL, t95, &t99, t97, t98, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t100 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
            if (t100) {
            } else {
                gm_t08olq97rscn3 t101 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l13) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t101);
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l13) + 8), 112);
            }
            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            GM_ST(uint8_t, (((uint8_t *)&F.l10) + 57), t102);
            void * t103 = gm_l0;
            gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
            uint64_t t105 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t106 = (t105 > ((uint64_t)1ULL) ? t105 : ((uint64_t)1ULL));
            GM_ST(uint64_t, (((uint8_t *)&F.l10) + 40), t106);
            {
                {
                    void * t107 = gm_l0;
                    uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t107) + 432) + 4));
                    if (!t108) {
                        goto gm_lb11;
                    }
                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
                    if (!t109) {
                        goto gm_lb11;
                    }
                    void * t110 = gm_l0;
                    void * t111 = (void *)((uint8_t *)&F.l10);
                    gm_tb31k5l794t7p t112 = gm_f_tls_pointers_iiiufnq((void *)NULL, cx, NULL, t110, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t112;
                    uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
                    gm_l7 = t113;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l8 = t114;
                    goto gm_lb10;
                }
gm_lb11:;
            }
gm_lb10:;
            {
                void * t115 = gm_l0;
                void * t116 = (void *)(((uint8_t *)t115) + 16);
                uint32_t t117 = gm_l6;
                gm_b0_1 t118 = gm_f_set_data_r64i678((void *)NULL, cx, NULL, t116, t117, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        {
            void * t119 = gm_l0;
            uint8_t t120 = GM_LD(uint8_t, ((((uint8_t *)t119) + 432) + 4));
            if (!t120) {
                goto gm_lb13;
            }
            uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            if (!t121) {
                goto gm_lb13;
            }
            {
                gm_f_new_data_qpu3e5p((void *)&F.l11, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            GM_ST(uint8_t, (((uint8_t *)&F.l11) + 57), ((uint8_t)1));
            GM_ST(uint64_t, (((uint8_t *)&F.l11) + 40), ((uint64_t)8ULL));
            uint32_t t122 = gm_l7;
            uint8_t t123 = ((t122 == ((uint32_t)4294967295ULL)));
            if (t123) {
                void * t124 = gm_l0;
                void * t125 = (void *)(((uint8_t *)t124) + 16);
                gm_b16_8 t126;
                GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(0));
                void * t127 = gm_l0;
                gm_tq7l3f0hgmam0 t128;
                gm_f_new_table_86mol7v((void *)&t128, (void *)NULL, cx, NULL, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t129 = gm_f_add_data_sjv48vb((void *)NULL, cx, NULL, t125, t126, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t129;
            }
            {
                void * t130 = gm_l0;
                void * t131 = (void *)(((uint8_t *)t130) + 2400);
                uint32_t t132 = gm_l6;
                void * t133 = gm_l0;
                void * t134 = (void *)(((uint8_t *)t133) + 16);
                gm_b16_8 t135;
                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(0));
                uint32_t t136 = gm_f_add_data_sjv48vb((void *)NULL, cx, NULL, t134, t135, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l11)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t137 = gm_l7;
                uint64_t t138 = gm_l8;
                gm_t4h1llua034m2 t139;
                GM_ST(uint32_t, ((uint8_t *)&t139 + 0), t136);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 4), t137);
                GM_ST(uint64_t, ((uint8_t *)&t139 + 8), t138);
                gm_b0_1 t140 = gm_f_put_rlj2791((void *)NULL, cx, NULL, t131, t132, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb12;
        }
gm_lb13:;
    }
gm_lb12:;
    {
        uint32_t t141 = gm_l6;
        memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
        ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t141);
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
__attribute__((aligned(4))) void gm_f_global_sym_40de1d4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_global_sym_40de1d4 F;
    void * gm_l0; /* g */
    uint64_t gm_l1; /* i */
    gm_b16_8 gm_l3; /* name */
    uint64_t gm_l4; /* align */
    uint32_t gm_l6; /* s */
    uint32_t gm_l7; /* pointers */
    uint64_t gm_l8; /* n */
    void * gm_l9; /* cell */
    GM_STACK_CHECK(&F, 1214u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l12;
    gm_t8rvmr21gq30n gm_l13;
    gm_tb31k5l794t7p gm_l14;
    {
        for (;;) {
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 2064) + 8));
            uint64_t t17 = gm_l1;
            uint8_t t18 = (t16 <= t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 2064);
                gm_b0_1 t21 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t20, ((uint32_t)4294967295ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 2064));
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 2064) + 8));
    uint64_t t25 = gm_l1;
    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srchibrqtpmsqd9, 73, 8);
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
    uint8_t t27 = (!(t26 == ((uint32_t)4294967295ULL)));
    if (t27) {
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2064));
        uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2064) + 8));
        uint64_t t31 = gm_l1;
        if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srchibrqtpmsqd9, 73, 42);
        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t29) + (uintptr_t)t31 * 4));
        memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
        ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t32);
        goto gm_fdone;
    }
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
        void * t35 = GM_LD(void *, (((uint8_t *)t34) + 1752));
        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 1752) + 8));
        uint64_t t37 = gm_l1;
        if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srchibrqtpmsqd9, 74, 11);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t35) + (uintptr_t)t37 * 104), 104);
    }
    {
        {
            uint8_t t38 = (uint8_t)(((((uint8_t *)&F.l2) + 56))[16] != 0);
            if (!t38) {
                goto gm_lb5;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
            gm_l3 = t39;
            void * t40 = gm_l0;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 2064));
            uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 2064) + 8));
            uint64_t t43 = gm_l1;
            if ((uintptr_t)t43 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t43, t42, gm_srchibrqtpmsqd9, 76, 9);
            void * t44 = gm_l0;
            void * t45 = (void *)(((uint8_t *)t44) + 16);
            gm_b16_8 t46 = gm_l3;
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            uint32_t t48 = gm_f_extern_2qrpc5q_s8bq5vr((void *)NULL, cx, NULL, t45, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4), t48);
            void * t49 = gm_l0;
            void * t50 = GM_LD(void *, (((uint8_t *)t49) + 2064));
            uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 2064) + 8));
            uint64_t t52 = gm_l1;
            if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srchibrqtpmsqd9, 77, 16);
            uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
            memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
            ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
            GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t53);
            goto gm_fdone;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t54 = gm_l0;
    gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
    uint64_t t56 = gm_f_align_of_jdv3811_s8bq5vr((void *)NULL, cx, NULL, t54, t55);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t57 = (uint8_t)(((((uint8_t *)&F.l2) + 80))[8] != 0);
    if (t57) {
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 80));
        gm_l12 = t58;
    } else {
        gm_l12 = ((uint64_t)1ULL);
    }
    uint64_t t59 = gm_l12;
    uint64_t t60 = (t56 > t59 ? t56 : t59);
    gm_l4 = t60;
    void * t61 = gm_l0;
    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 432) + 4));
    if (t62) {
        void * t63 = gm_l0;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
        uint64_t t65 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t63, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t66 = gm_l4;
        uint64_t t67 = gm_f_object_align_uqqbd15(((uint64_t)8ULL), t65, t66);
        gm_l4 = t67;
    }
    {
        uint64_t t68 = gm_l4;
        gm_f_new_data_qpu3e5p_s8bq5vr((void *)&F.l5, (void *)NULL, cx, NULL, t68, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
    GM_ST(uint8_t, (((uint8_t *)&F.l5) + 57), t69);
    void * t70 = gm_l0;
    gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
    uint64_t t72 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t70, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t73 = (t72 > ((uint64_t)1ULL) ? t72 : ((uint64_t)1ULL));
    GM_ST(uint64_t, (((uint8_t *)&F.l5) + 40), t73);
    {
        void * t74 = gm_l0;
        void * t75 = (void *)(((uint8_t *)t74) + 16);
        gm_b16_8 t76;
        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(0));
        uint32_t t77 = gm_f_add_data_sjv48vb_s8bq5vr((void *)NULL, cx, NULL, t75, t76, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t77;
    }
    void * t78 = gm_l0;
    void * t79 = GM_LD(void *, (((uint8_t *)t78) + 2064));
    uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t78) + 2064) + 8));
    uint64_t t81 = gm_l1;
    if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srchibrqtpmsqd9, 86, 5);
    uint32_t t82 = gm_l6;
    GM_ST(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4), t82);
    {
        {
            void * t83 = gm_l0;
            uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t83) + 432) + 4));
            if (!t84) {
                goto gm_lb7;
            }
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            uint8_t t86 = (uint8_t)!t85;
            if (!t86) {
                goto gm_lb7;
            }
            void * t87 = gm_l0;
            uint32_t t88 = gm_l6;
            void * t89 = gm_l0;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
            uint64_t t91 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            int64_t t92 = gm_f_data_cap_i3npfja_s8bq5vr((void *)NULL, cx, NULL, t87, t88, t91, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    gm_l7 = ((uint32_t)4294967295ULL);
    gm_l8 = ((uint64_t)0ULL);
    {
        {
            uint8_t t93 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 96)) != 0);
            if (!t93) {
                goto gm_lb9;
            }
            void * t94 = GM_LD(void *, (((uint8_t *)&F.l2) + 96));
            gm_l9 = t94;
            {
                void * t95 = gm_l0;
                void * t96 = gm_l9;
                gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
                uint64_t t98 = gm_l4;
                gm_t6evimt84lndq t99 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t96));
                gm_f_value_data_46qj6g7_s8bq5vr((void *)&gm_l13, (void *)NULL, cx, NULL, t95, &t99, t97, t98, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t100 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
            if (t100) {
            } else {
                gm_t08olq97rscn3 t101 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l13) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t101);
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l13) + 8), 112);
            }
            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            GM_ST(uint8_t, (((uint8_t *)&F.l10) + 57), t102);
            void * t103 = gm_l0;
            gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
            uint64_t t105 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t106 = (t105 > ((uint64_t)1ULL) ? t105 : ((uint64_t)1ULL));
            GM_ST(uint64_t, (((uint8_t *)&F.l10) + 40), t106);
            {
                {
                    void * t107 = gm_l0;
                    uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t107) + 432) + 4));
                    if (!t108) {
                        goto gm_lb11;
                    }
                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
                    if (!t109) {
                        goto gm_lb11;
                    }
                    void * t110 = gm_l0;
                    void * t111 = (void *)((uint8_t *)&F.l10);
                    gm_tb31k5l794t7p t112 = gm_f_tls_pointers_iiiufnq_s8bq5vr((void *)NULL, cx, NULL, t110, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t112;
                    uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
                    gm_l7 = t113;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l8 = t114;
                    goto gm_lb10;
                }
gm_lb11:;
            }
gm_lb10:;
            {
                void * t115 = gm_l0;
                void * t116 = (void *)(((uint8_t *)t115) + 16);
                uint32_t t117 = gm_l6;
                gm_b0_1 t118 = gm_f_set_data_r64i678_s8bq5vr((void *)NULL, cx, NULL, t116, t117, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        {
            void * t119 = gm_l0;
            uint8_t t120 = GM_LD(uint8_t, ((((uint8_t *)t119) + 432) + 4));
            if (!t120) {
                goto gm_lb13;
            }
            uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            if (!t121) {
                goto gm_lb13;
            }
            {
                gm_f_new_data_qpu3e5p_s8bq5vr((void *)&F.l11, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            GM_ST(uint8_t, (((uint8_t *)&F.l11) + 57), ((uint8_t)1));
            GM_ST(uint64_t, (((uint8_t *)&F.l11) + 40), ((uint64_t)8ULL));
            uint32_t t122 = gm_l7;
            uint8_t t123 = ((t122 == ((uint32_t)4294967295ULL)));
            if (t123) {
                void * t124 = gm_l0;
                void * t125 = (void *)(((uint8_t *)t124) + 16);
                gm_b16_8 t126;
                GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(0));
                void * t127 = gm_l0;
                gm_tq7l3f0hgmam0 t128;
                gm_f_new_table_86mol7v_s8bq5vr((void *)&t128, (void *)NULL, cx, NULL, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t129 = gm_f_add_data_sjv48vb_s8bq5vr((void *)NULL, cx, NULL, t125, t126, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t129;
            }
            {
                void * t130 = gm_l0;
                void * t131 = (void *)(((uint8_t *)t130) + 2400);
                uint32_t t132 = gm_l6;
                void * t133 = gm_l0;
                void * t134 = (void *)(((uint8_t *)t133) + 16);
                gm_b16_8 t135;
                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(0));
                uint32_t t136 = gm_f_add_data_sjv48vb_s8bq5vr((void *)NULL, cx, NULL, t134, t135, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l11)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t137 = gm_l7;
                uint64_t t138 = gm_l8;
                gm_t4h1llua034m2 t139;
                GM_ST(uint32_t, ((uint8_t *)&t139 + 0), t136);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 4), t137);
                GM_ST(uint64_t, ((uint8_t *)&t139 + 8), t138);
                gm_b0_1 t140 = gm_f_put_rlj2791_s8bq5vr((void *)NULL, cx, NULL, t131, t132, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb12;
        }
gm_lb13:;
    }
gm_lb12:;
    {
        uint32_t t141 = gm_l6;
        memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
        ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t141);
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
__attribute__((aligned(4))) void gm_f_global_sym_40de1d4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_global_sym_40de1d4 F;
    void * gm_l0; /* g */
    uint64_t gm_l1; /* i */
    gm_b16_8 gm_l3; /* name */
    uint64_t gm_l4; /* align */
    uint32_t gm_l6; /* s */
    uint32_t gm_l7; /* pointers */
    uint64_t gm_l8; /* n */
    void * gm_l9; /* cell */
    GM_STACK_CHECK(&F, 1214u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l12;
    gm_t8rvmr21gq30n gm_l13;
    gm_tb31k5l794t7p gm_l14;
    {
        for (;;) {
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 2064) + 8));
            uint64_t t17 = gm_l1;
            uint8_t t18 = (t16 <= t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 2064);
                gm_b0_1 t21 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t20, ((uint32_t)4294967295ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 2064));
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 2064) + 8));
    uint64_t t25 = gm_l1;
    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srchibrqtpmsqd9, 73, 8);
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
    uint8_t t27 = (!(t26 == ((uint32_t)4294967295ULL)));
    if (t27) {
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2064));
        uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2064) + 8));
        uint64_t t31 = gm_l1;
        if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srchibrqtpmsqd9, 73, 42);
        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t29) + (uintptr_t)t31 * 4));
        memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
        ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t32);
        goto gm_fdone;
    }
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
        void * t35 = GM_LD(void *, (((uint8_t *)t34) + 1752));
        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 1752) + 8));
        uint64_t t37 = gm_l1;
        if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srchibrqtpmsqd9, 74, 11);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t35) + (uintptr_t)t37 * 104), 104);
    }
    {
        {
            uint8_t t38 = (uint8_t)(((((uint8_t *)&F.l2) + 56))[16] != 0);
            if (!t38) {
                goto gm_lb5;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
            gm_l3 = t39;
            void * t40 = gm_l0;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 2064));
            uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 2064) + 8));
            uint64_t t43 = gm_l1;
            if ((uintptr_t)t43 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t43, t42, gm_srchibrqtpmsqd9, 76, 9);
            void * t44 = gm_l0;
            void * t45 = (void *)(((uint8_t *)t44) + 16);
            gm_b16_8 t46 = gm_l3;
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            uint32_t t48 = gm_f_extern_2qrpc5q_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4), t48);
            void * t49 = gm_l0;
            void * t50 = GM_LD(void *, (((uint8_t *)t49) + 2064));
            uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 2064) + 8));
            uint64_t t52 = gm_l1;
            if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srchibrqtpmsqd9, 77, 16);
            uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
            memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
            ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
            GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t53);
            goto gm_fdone;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t54 = gm_l0;
    gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
    uint64_t t56 = gm_f_align_of_jdv3811_sso7d0d((void *)NULL, cx, NULL, t54, t55);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t57 = (uint8_t)(((((uint8_t *)&F.l2) + 80))[8] != 0);
    if (t57) {
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 80));
        gm_l12 = t58;
    } else {
        gm_l12 = ((uint64_t)1ULL);
    }
    uint64_t t59 = gm_l12;
    uint64_t t60 = (t56 > t59 ? t56 : t59);
    gm_l4 = t60;
    void * t61 = gm_l0;
    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 432) + 4));
    if (t62) {
        void * t63 = gm_l0;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
        uint64_t t65 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t63, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t66 = gm_l4;
        uint64_t t67 = gm_f_object_align_uqqbd15(((uint64_t)8ULL), t65, t66);
        gm_l4 = t67;
    }
    {
        uint64_t t68 = gm_l4;
        gm_f_new_data_qpu3e5p_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, t68, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
    GM_ST(uint8_t, (((uint8_t *)&F.l5) + 57), t69);
    void * t70 = gm_l0;
    gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
    uint64_t t72 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t70, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t73 = (t72 > ((uint64_t)1ULL) ? t72 : ((uint64_t)1ULL));
    GM_ST(uint64_t, (((uint8_t *)&F.l5) + 40), t73);
    {
        void * t74 = gm_l0;
        void * t75 = (void *)(((uint8_t *)t74) + 16);
        gm_b16_8 t76;
        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(0));
        uint32_t t77 = gm_f_add_data_sjv48vb_sso7d0d((void *)NULL, cx, NULL, t75, t76, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t77;
    }
    void * t78 = gm_l0;
    void * t79 = GM_LD(void *, (((uint8_t *)t78) + 2064));
    uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t78) + 2064) + 8));
    uint64_t t81 = gm_l1;
    if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srchibrqtpmsqd9, 86, 5);
    uint32_t t82 = gm_l6;
    GM_ST(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4), t82);
    {
        {
            void * t83 = gm_l0;
            uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t83) + 432) + 4));
            if (!t84) {
                goto gm_lb7;
            }
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            uint8_t t86 = (uint8_t)!t85;
            if (!t86) {
                goto gm_lb7;
            }
            void * t87 = gm_l0;
            uint32_t t88 = gm_l6;
            void * t89 = gm_l0;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
            uint64_t t91 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            int64_t t92 = gm_f_data_cap_i3npfja_sso7d0d((void *)NULL, cx, NULL, t87, t88, t91, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    gm_l7 = ((uint32_t)4294967295ULL);
    gm_l8 = ((uint64_t)0ULL);
    {
        {
            uint8_t t93 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 96)) != 0);
            if (!t93) {
                goto gm_lb9;
            }
            void * t94 = GM_LD(void *, (((uint8_t *)&F.l2) + 96));
            gm_l9 = t94;
            {
                void * t95 = gm_l0;
                void * t96 = gm_l9;
                gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
                uint64_t t98 = gm_l4;
                gm_t6evimt84lndq t99 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t96));
                gm_f_value_data_46qj6g7_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t95, &t99, t97, t98, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t100 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
            if (t100) {
            } else {
                gm_t08olq97rscn3 t101 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l13) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t101);
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l13) + 8), 112);
            }
            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            GM_ST(uint8_t, (((uint8_t *)&F.l10) + 57), t102);
            void * t103 = gm_l0;
            gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 24));
            uint64_t t105 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t106 = (t105 > ((uint64_t)1ULL) ? t105 : ((uint64_t)1ULL));
            GM_ST(uint64_t, (((uint8_t *)&F.l10) + 40), t106);
            {
                {
                    void * t107 = gm_l0;
                    uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t107) + 432) + 4));
                    if (!t108) {
                        goto gm_lb11;
                    }
                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
                    if (!t109) {
                        goto gm_lb11;
                    }
                    void * t110 = gm_l0;
                    void * t111 = (void *)((uint8_t *)&F.l10);
                    gm_tb31k5l794t7p t112 = gm_f_tls_pointers_iiiufnq_sso7d0d((void *)NULL, cx, NULL, t110, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t112;
                    uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
                    gm_l7 = t113;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l8 = t114;
                    goto gm_lb10;
                }
gm_lb11:;
            }
gm_lb10:;
            {
                void * t115 = gm_l0;
                void * t116 = (void *)(((uint8_t *)t115) + 16);
                uint32_t t117 = gm_l6;
                gm_b0_1 t118 = gm_f_set_data_r64i678_sso7d0d((void *)NULL, cx, NULL, t116, t117, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        {
            void * t119 = gm_l0;
            uint8_t t120 = GM_LD(uint8_t, ((((uint8_t *)t119) + 432) + 4));
            if (!t120) {
                goto gm_lb13;
            }
            uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 48));
            if (!t121) {
                goto gm_lb13;
            }
            {
                gm_f_new_data_qpu3e5p_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            GM_ST(uint8_t, (((uint8_t *)&F.l11) + 57), ((uint8_t)1));
            GM_ST(uint64_t, (((uint8_t *)&F.l11) + 40), ((uint64_t)8ULL));
            uint32_t t122 = gm_l7;
            uint8_t t123 = ((t122 == ((uint32_t)4294967295ULL)));
            if (t123) {
                void * t124 = gm_l0;
                void * t125 = (void *)(((uint8_t *)t124) + 16);
                gm_b16_8 t126;
                GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(0));
                void * t127 = gm_l0;
                gm_tq7l3f0hgmam0 t128;
                gm_f_new_table_86mol7v_sso7d0d((void *)&t128, (void *)NULL, cx, NULL, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t129 = gm_f_add_data_sjv48vb_sso7d0d((void *)NULL, cx, NULL, t125, t126, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t129;
            }
            {
                void * t130 = gm_l0;
                void * t131 = (void *)(((uint8_t *)t130) + 2400);
                uint32_t t132 = gm_l6;
                void * t133 = gm_l0;
                void * t134 = (void *)(((uint8_t *)t133) + 16);
                gm_b16_8 t135;
                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(0));
                uint32_t t136 = gm_f_add_data_sjv48vb_sso7d0d((void *)NULL, cx, NULL, t134, t135, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l11)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t137 = gm_l7;
                uint64_t t138 = gm_l8;
                gm_t4h1llua034m2 t139;
                GM_ST(uint32_t, ((uint8_t *)&t139 + 0), t136);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 4), t137);
                GM_ST(uint64_t, ((uint8_t *)&t139 + 8), t138);
                gm_b0_1 t140 = gm_f_put_rlj2791_sso7d0d((void *)NULL, cx, NULL, t131, t132, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb12;
        }
gm_lb13:;
    }
gm_lb12:;
    {
        uint32_t t141 = gm_l6;
        memset(&(*(gm_tva3l626rrqd5 *)gm_out), 0, sizeof (*(gm_tva3l626rrqd5 *)gm_out));
        ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out))[0] = 0;
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tva3l626rrqd5 *)gm_out) + 8), t141);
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
__attribute__((aligned(4))) void gm_f_place_of_ta8gcm8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_place_of_ta8gcm8 F;
    void * gm_l0; /* g */
    gm_tkaapcii86udk gm_l1; /* pl */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    gm_tplpbqf3duvn3 gm_l3; /* x */
    void * gm_l4; /* a */
    gm_t88rcucg1b7uk gm_l5; /* root */
    uint64_t gm_l6; /* at */
    gm_t88rcucg1b7uk gm_l7; /* cur */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint64_t gm_l11; /* len */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    gm_b16_8 gm_l13; /* elems */
    uint32_t gm_l14; /* id */
    GM_STACK_CHECK(&F, 991u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_thdmr9qicg35r gm_l16;
    gm_t88rcucg1b7uk gm_l17;
    gm_t88rcucg1b7uk gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tbccvikg6b96e gm_l20;
    gm_b16_8 gm_l21;
    gm_tbccvikg6b96e gm_l22;
    gm_b16_8 gm_l23;
    {
        {
            void * t18 = gm_l0;
            void * t19 = (void *)(((uint8_t *)t18) + 2104);
            void * t20 = GM_LD(void *, ((uint8_t *)a1));
            uint64_t t21 = (uintptr_t)t20;
            gm_thdmr9qicg35r t22 = gm_f_get_rj52v4j(t19, t21);
            gm_l16 = t22;
            uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (!t23) {
                goto gm_lb2;
            }
            gm_tplpbqf3duvn3 t24 = GM_LD(gm_tplpbqf3duvn3, ((uint8_t *)&gm_l16));
            gm_l3 = t24;
            gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 4));
            gm_l5 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t27 = ((t26 == ((uint64_t)0ULL)));
        if (t27) {
            gm_t88rcucg1b7uk t28 = gm_l2;
            gm_l17 = t28;
        } else {
            {
                {
                    uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                    uint8_t t30 = ((t29 == ((uint64_t)1ULL)));
                    if (!t30) {
                        goto gm_lb4;
                    }
                    void * t31 = GM_LD(void *, ((uint8_t *)a1));
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)3ULL));
                    if (!t33) {
                        goto gm_lb4;
                    }
                    void * t34 = GM_LD(void *, (((uint8_t *)t31) + 16));
                    gm_l4 = t34;
                    void * t35 = gm_l0;
                    void * t36 = GM_LD(void *, (((uint8_t *)t35) + 8));
                    void * t37 = (void *)(((uint8_t *)t36) + 8);
                    void * t38 = gm_l4;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 8));
                    uint64_t t40 = (uint64_t)t39;
                    gm_t88rcucg1b7uk t41 = gm_l2;
                    gm_t88rcucg1b7uk t42 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t37, t40, t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t42;
                    goto gm_lb3;
                }
gm_lb4:;
                memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                goto gm_fdone;
                gm_l18 = GM_ZERO(gm_t88rcucg1b7uk);
            }
gm_lb3:;
            gm_t88rcucg1b7uk t43 = gm_l18;
            gm_l17 = t43;
        }
        gm_t88rcucg1b7uk t44 = gm_l17;
        gm_l5 = t44;
    }
gm_lb1:;
    gm_l6 = ((uint64_t)0ULL);
    gm_t88rcucg1b7uk t45 = gm_l5;
    gm_l7 = t45;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_l8 = t46;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l9;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb5;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t52 = gm_l9;
                {
                    {
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                        gm_l10 = t53;
                        void * t54 = gm_l0;
                        gm_t88rcucg1b7uk t55 = gm_l7;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l19, t54, GM_CONV(gm_csguankko4lmhd, t55));
                        {
                            {
                                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)11ULL));
                                if (!t57) {
                                    goto gm_lb11;
                                }
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l11 = t58;
                                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 8));
                                gm_l12 = t59;
                                uint64_t t60 = gm_l6;
                                uint64_t t61 = gm_l10;
                                void * t62 = gm_l0;
                                gm_t88rcucg1b7uk t63 = gm_l12;
                                uint64_t t64 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t62, t63);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r65; bool o66 = __builtin_mul_overflow(t61, t64, &r65);
                                if (o66) gm_trap("integer overflow in `*`", gm_srchibrqtpmsqd9, 192, 23);
                                uint64_t t67 = r65;
                                uint64_t r68; bool o69 = __builtin_add_overflow(t60, t67, &r68);
                                if (o69) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 192, 17);
                                uint64_t t70 = r68;
                                gm_l6 = t70;
                                uint64_t t71 = gm_l10;
                                uint64_t t72 = gm_l11;
                                uint8_t t73 = (t71 < t72);
                                if (t73) {
                                    gm_t88rcucg1b7uk t74 = gm_l12;
                                    gm_l7 = t74;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)12ULL));
                                if (!t76) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
                                gm_l13 = t77;
                                uint64_t t78 = gm_l6;
                                void * t79 = gm_l0;
                                void * t80 = GM_LD(void *, (((uint8_t *)t79) + 8));
                                gm_t88rcucg1b7uk t81 = gm_l7;
                                gm_f_layout_a5ovnrm((void *)&gm_l20, (void *)NULL, cx, NULL, t80, t81);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 16));
                                gm_l21 = t82;
                                void * t83 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                uint64_t t85 = gm_l10;
                                if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srchibrqtpmsqd9, 196, 23);
                                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)t83) + (uintptr_t)t85 * 8));
                                uint64_t r87; bool o88 = __builtin_add_overflow(t78, t86, &r87);
                                if (o88) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 196, 17);
                                uint64_t t89 = r87;
                                gm_l6 = t89;
                                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t92 = gm_l10;
                                if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srchibrqtpmsqd9, 197, 23);
                                gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t90) + (uintptr_t)t92 * 4));
                                gm_l7 = t93;
                                goto gm_lb10;
                            }
gm_lb12:;
                            {
                                uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t95 = (uint8_t)(t94 == ((uint8_t)17ULL));
                                if (!t95) {
                                    goto gm_lb13;
                                }
                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l14 = t96;
                                {
                                    {
                                        {
                                            void * t97 = gm_l0;
                                            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 8));
                                            void * t99 = GM_LD(void *, (((uint8_t *)t98) + 1200));
                                            uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t98) + 1200) + 8));
                                            uint32_t t101 = gm_l14;
                                            if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srchibrqtpmsqd9, 200, 32);
                                            uint8_t t102 = GM_LD(uint8_t, (((((uint8_t *)t99) + (uintptr_t)t101 * 208) + 24) + 0));
                                            uint8_t t103 = (uint8_t)(t102 == ((uint8_t)0ULL));
                                            if (!t103) {
                                                goto gm_lb15;
                                            }
                                            memmove(((uint8_t *)&F.l15), (((((uint8_t *)t99) + (uintptr_t)t101 * 208) + 24) + 8), 48);
                                        }
                                        {
                                            uint64_t t104 = gm_l6;
                                            void * t105 = gm_l0;
                                            void * t106 = GM_LD(void *, (((uint8_t *)t105) + 8));
                                            gm_t88rcucg1b7uk t107 = gm_l7;
                                            gm_f_layout_a5ovnrm((void *)&gm_l22, (void *)NULL, cx, NULL, t106, t107);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 16));
                                            gm_l23 = t108;
                                            void * t109 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                            uint64_t t111 = gm_l10;
                                            if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srchibrqtpmsqd9, 201, 23);
                                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t109) + (uintptr_t)t111 * 8));
                                            uint64_t r113; bool o114 = __builtin_add_overflow(t104, t112, &r113);
                                            if (o114) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 201, 17);
                                            uint64_t t115 = r113;
                                            gm_l6 = t115;
                                        }
                                        void * t116 = GM_LD(void *, ((uint8_t *)&F.l15));
                                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                        uint64_t t118 = gm_l10;
                                        if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srchibrqtpmsqd9, 202, 23);
                                        gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t116) + (uintptr_t)t118 * 40) + 16));
                                        gm_l7 = t119;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                                    goto gm_fdone;
                                }
gm_lb14:;
                                goto gm_lb10;
                            }
gm_lb13:;
                            {
                                memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                                goto gm_fdone;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 190, 9);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 189, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t120 = gm_l9;
            uint64_t t121 = (uint64_t)((uint64_t)t120 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t121;
        }
    }
gm_lb5:;
    void * t122 = gm_l0;
    void * t123 = GM_LD(void *, ((uint8_t *)a1));
    gm_t88rcucg1b7uk t124 = gm_l5;
    uint32_t t125 = gm_f_cell_sym_9t0bhel((void *)NULL, cx, NULL, t122, t123, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t126 = gm_l6;
    if (!((uint64_t)(t126) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srchibrqtpmsqd9, 207, 33);
    int64_t t127 = (int64_t)t126;
    gm_tgbk6guhht10s t128;
    GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t128 + 0), t125);
    GM_ST(int64_t, ((uint8_t *)&t128 + 8), t127);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 20, 0);
    GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out)), t128);
    ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_place_of_ta8gcm8_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_place_of_ta8gcm8 F;
    void * gm_l0; /* g */
    gm_tkaapcii86udk gm_l1; /* pl */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    gm_tplpbqf3duvn3 gm_l3; /* x */
    void * gm_l4; /* a */
    gm_t88rcucg1b7uk gm_l5; /* root */
    uint64_t gm_l6; /* at */
    gm_t88rcucg1b7uk gm_l7; /* cur */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint64_t gm_l11; /* len */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    gm_b16_8 gm_l13; /* elems */
    uint32_t gm_l14; /* id */
    GM_STACK_CHECK(&F, 991u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_thdmr9qicg35r gm_l16;
    gm_t88rcucg1b7uk gm_l17;
    gm_t88rcucg1b7uk gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tbccvikg6b96e gm_l20;
    gm_b16_8 gm_l21;
    gm_tbccvikg6b96e gm_l22;
    gm_b16_8 gm_l23;
    {
        {
            void * t18 = gm_l0;
            void * t19 = (void *)(((uint8_t *)t18) + 2104);
            void * t20 = GM_LD(void *, ((uint8_t *)a1));
            uint64_t t21 = (uintptr_t)t20;
            gm_thdmr9qicg35r t22 = gm_f_get_rj52v4j(t19, t21);
            gm_l16 = t22;
            uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (!t23) {
                goto gm_lb2;
            }
            gm_tplpbqf3duvn3 t24 = GM_LD(gm_tplpbqf3duvn3, ((uint8_t *)&gm_l16));
            gm_l3 = t24;
            gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 4));
            gm_l5 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t27 = ((t26 == ((uint64_t)0ULL)));
        if (t27) {
            gm_t88rcucg1b7uk t28 = gm_l2;
            gm_l17 = t28;
        } else {
            {
                {
                    uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                    uint8_t t30 = ((t29 == ((uint64_t)1ULL)));
                    if (!t30) {
                        goto gm_lb4;
                    }
                    void * t31 = GM_LD(void *, ((uint8_t *)a1));
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)3ULL));
                    if (!t33) {
                        goto gm_lb4;
                    }
                    void * t34 = GM_LD(void *, (((uint8_t *)t31) + 16));
                    gm_l4 = t34;
                    void * t35 = gm_l0;
                    void * t36 = GM_LD(void *, (((uint8_t *)t35) + 8));
                    void * t37 = (void *)(((uint8_t *)t36) + 8);
                    void * t38 = gm_l4;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 8));
                    uint64_t t40 = (uint64_t)t39;
                    gm_t88rcucg1b7uk t41 = gm_l2;
                    gm_t88rcucg1b7uk t42 = gm_f_array_th8sdi3_s8bq5vr((void *)NULL, cx, NULL, t37, t40, t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t42;
                    goto gm_lb3;
                }
gm_lb4:;
                memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                goto gm_fdone;
                gm_l18 = GM_ZERO(gm_t88rcucg1b7uk);
            }
gm_lb3:;
            gm_t88rcucg1b7uk t43 = gm_l18;
            gm_l17 = t43;
        }
        gm_t88rcucg1b7uk t44 = gm_l17;
        gm_l5 = t44;
    }
gm_lb1:;
    gm_l6 = ((uint64_t)0ULL);
    gm_t88rcucg1b7uk t45 = gm_l5;
    gm_l7 = t45;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_l8 = t46;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l9;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb5;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t52 = gm_l9;
                {
                    {
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                        gm_l10 = t53;
                        void * t54 = gm_l0;
                        gm_t88rcucg1b7uk t55 = gm_l7;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l19, t54, GM_CONV(gm_csguankko4lmhd, t55));
                        {
                            {
                                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)11ULL));
                                if (!t57) {
                                    goto gm_lb11;
                                }
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l11 = t58;
                                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 8));
                                gm_l12 = t59;
                                uint64_t t60 = gm_l6;
                                uint64_t t61 = gm_l10;
                                void * t62 = gm_l0;
                                gm_t88rcucg1b7uk t63 = gm_l12;
                                uint64_t t64 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t62, t63);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r65; bool o66 = __builtin_mul_overflow(t61, t64, &r65);
                                if (o66) gm_trap("integer overflow in `*`", gm_srchibrqtpmsqd9, 192, 23);
                                uint64_t t67 = r65;
                                uint64_t r68; bool o69 = __builtin_add_overflow(t60, t67, &r68);
                                if (o69) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 192, 17);
                                uint64_t t70 = r68;
                                gm_l6 = t70;
                                uint64_t t71 = gm_l10;
                                uint64_t t72 = gm_l11;
                                uint8_t t73 = (t71 < t72);
                                if (t73) {
                                    gm_t88rcucg1b7uk t74 = gm_l12;
                                    gm_l7 = t74;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)12ULL));
                                if (!t76) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
                                gm_l13 = t77;
                                uint64_t t78 = gm_l6;
                                void * t79 = gm_l0;
                                void * t80 = GM_LD(void *, (((uint8_t *)t79) + 8));
                                gm_t88rcucg1b7uk t81 = gm_l7;
                                gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l20, (void *)NULL, cx, NULL, t80, t81);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 16));
                                gm_l21 = t82;
                                void * t83 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                uint64_t t85 = gm_l10;
                                if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srchibrqtpmsqd9, 196, 23);
                                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)t83) + (uintptr_t)t85 * 8));
                                uint64_t r87; bool o88 = __builtin_add_overflow(t78, t86, &r87);
                                if (o88) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 196, 17);
                                uint64_t t89 = r87;
                                gm_l6 = t89;
                                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t92 = gm_l10;
                                if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srchibrqtpmsqd9, 197, 23);
                                gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t90) + (uintptr_t)t92 * 4));
                                gm_l7 = t93;
                                goto gm_lb10;
                            }
gm_lb12:;
                            {
                                uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t95 = (uint8_t)(t94 == ((uint8_t)17ULL));
                                if (!t95) {
                                    goto gm_lb13;
                                }
                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l14 = t96;
                                {
                                    {
                                        {
                                            void * t97 = gm_l0;
                                            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 8));
                                            void * t99 = GM_LD(void *, (((uint8_t *)t98) + 1200));
                                            uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t98) + 1200) + 8));
                                            uint32_t t101 = gm_l14;
                                            if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srchibrqtpmsqd9, 200, 32);
                                            uint8_t t102 = GM_LD(uint8_t, (((((uint8_t *)t99) + (uintptr_t)t101 * 208) + 24) + 0));
                                            uint8_t t103 = (uint8_t)(t102 == ((uint8_t)0ULL));
                                            if (!t103) {
                                                goto gm_lb15;
                                            }
                                            memmove(((uint8_t *)&F.l15), (((((uint8_t *)t99) + (uintptr_t)t101 * 208) + 24) + 8), 48);
                                        }
                                        {
                                            uint64_t t104 = gm_l6;
                                            void * t105 = gm_l0;
                                            void * t106 = GM_LD(void *, (((uint8_t *)t105) + 8));
                                            gm_t88rcucg1b7uk t107 = gm_l7;
                                            gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l22, (void *)NULL, cx, NULL, t106, t107);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 16));
                                            gm_l23 = t108;
                                            void * t109 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                            uint64_t t111 = gm_l10;
                                            if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srchibrqtpmsqd9, 201, 23);
                                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t109) + (uintptr_t)t111 * 8));
                                            uint64_t r113; bool o114 = __builtin_add_overflow(t104, t112, &r113);
                                            if (o114) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 201, 17);
                                            uint64_t t115 = r113;
                                            gm_l6 = t115;
                                        }
                                        void * t116 = GM_LD(void *, ((uint8_t *)&F.l15));
                                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                        uint64_t t118 = gm_l10;
                                        if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srchibrqtpmsqd9, 202, 23);
                                        gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t116) + (uintptr_t)t118 * 40) + 16));
                                        gm_l7 = t119;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                                    goto gm_fdone;
                                }
gm_lb14:;
                                goto gm_lb10;
                            }
gm_lb13:;
                            {
                                memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                                goto gm_fdone;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 190, 9);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 189, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t120 = gm_l9;
            uint64_t t121 = (uint64_t)((uint64_t)t120 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t121;
        }
    }
gm_lb5:;
    void * t122 = gm_l0;
    void * t123 = GM_LD(void *, ((uint8_t *)a1));
    gm_t88rcucg1b7uk t124 = gm_l5;
    uint32_t t125 = gm_f_cell_sym_9t0bhel_s8bq5vr((void *)NULL, cx, NULL, t122, t123, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t126 = gm_l6;
    if (!((uint64_t)(t126) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srchibrqtpmsqd9, 207, 33);
    int64_t t127 = (int64_t)t126;
    gm_tgbk6guhht10s t128;
    GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t128 + 0), t125);
    GM_ST(int64_t, ((uint8_t *)&t128 + 8), t127);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 20, 0);
    GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out)), t128);
    ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_place_of_ta8gcm8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_place_of_ta8gcm8 F;
    void * gm_l0; /* g */
    gm_tkaapcii86udk gm_l1; /* pl */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    gm_tplpbqf3duvn3 gm_l3; /* x */
    void * gm_l4; /* a */
    gm_t88rcucg1b7uk gm_l5; /* root */
    uint64_t gm_l6; /* at */
    gm_t88rcucg1b7uk gm_l7; /* cur */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint64_t gm_l11; /* len */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    gm_b16_8 gm_l13; /* elems */
    uint32_t gm_l14; /* id */
    GM_STACK_CHECK(&F, 991u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_thdmr9qicg35r gm_l16;
    gm_t88rcucg1b7uk gm_l17;
    gm_t88rcucg1b7uk gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tbccvikg6b96e gm_l20;
    gm_b16_8 gm_l21;
    gm_tbccvikg6b96e gm_l22;
    gm_b16_8 gm_l23;
    {
        {
            void * t18 = gm_l0;
            void * t19 = (void *)(((uint8_t *)t18) + 2104);
            void * t20 = GM_LD(void *, ((uint8_t *)a1));
            uint64_t t21 = (uintptr_t)t20;
            gm_thdmr9qicg35r t22 = gm_f_get_rj52v4j(t19, t21);
            gm_l16 = t22;
            uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (!t23) {
                goto gm_lb2;
            }
            gm_tplpbqf3duvn3 t24 = GM_LD(gm_tplpbqf3duvn3, ((uint8_t *)&gm_l16));
            gm_l3 = t24;
            gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 4));
            gm_l5 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t27 = ((t26 == ((uint64_t)0ULL)));
        if (t27) {
            gm_t88rcucg1b7uk t28 = gm_l2;
            gm_l17 = t28;
        } else {
            {
                {
                    uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                    uint8_t t30 = ((t29 == ((uint64_t)1ULL)));
                    if (!t30) {
                        goto gm_lb4;
                    }
                    void * t31 = GM_LD(void *, ((uint8_t *)a1));
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)3ULL));
                    if (!t33) {
                        goto gm_lb4;
                    }
                    void * t34 = GM_LD(void *, (((uint8_t *)t31) + 16));
                    gm_l4 = t34;
                    void * t35 = gm_l0;
                    void * t36 = GM_LD(void *, (((uint8_t *)t35) + 8));
                    void * t37 = (void *)(((uint8_t *)t36) + 8);
                    void * t38 = gm_l4;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 8));
                    uint64_t t40 = (uint64_t)t39;
                    gm_t88rcucg1b7uk t41 = gm_l2;
                    gm_t88rcucg1b7uk t42 = gm_f_array_th8sdi3_sso7d0d((void *)NULL, cx, NULL, t37, t40, t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t42;
                    goto gm_lb3;
                }
gm_lb4:;
                memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                goto gm_fdone;
                gm_l18 = GM_ZERO(gm_t88rcucg1b7uk);
            }
gm_lb3:;
            gm_t88rcucg1b7uk t43 = gm_l18;
            gm_l17 = t43;
        }
        gm_t88rcucg1b7uk t44 = gm_l17;
        gm_l5 = t44;
    }
gm_lb1:;
    gm_l6 = ((uint64_t)0ULL);
    gm_t88rcucg1b7uk t45 = gm_l5;
    gm_l7 = t45;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_l8 = t46;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l9;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb5;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t52 = gm_l9;
                {
                    {
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                        gm_l10 = t53;
                        void * t54 = gm_l0;
                        gm_t88rcucg1b7uk t55 = gm_l7;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l19, t54, GM_CONV(gm_csguankko4lmhd, t55));
                        {
                            {
                                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)11ULL));
                                if (!t57) {
                                    goto gm_lb11;
                                }
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l11 = t58;
                                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 8));
                                gm_l12 = t59;
                                uint64_t t60 = gm_l6;
                                uint64_t t61 = gm_l10;
                                void * t62 = gm_l0;
                                gm_t88rcucg1b7uk t63 = gm_l12;
                                uint64_t t64 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t62, t63);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r65; bool o66 = __builtin_mul_overflow(t61, t64, &r65);
                                if (o66) gm_trap("integer overflow in `*`", gm_srchibrqtpmsqd9, 192, 23);
                                uint64_t t67 = r65;
                                uint64_t r68; bool o69 = __builtin_add_overflow(t60, t67, &r68);
                                if (o69) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 192, 17);
                                uint64_t t70 = r68;
                                gm_l6 = t70;
                                uint64_t t71 = gm_l10;
                                uint64_t t72 = gm_l11;
                                uint8_t t73 = (t71 < t72);
                                if (t73) {
                                    gm_t88rcucg1b7uk t74 = gm_l12;
                                    gm_l7 = t74;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)12ULL));
                                if (!t76) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
                                gm_l13 = t77;
                                uint64_t t78 = gm_l6;
                                void * t79 = gm_l0;
                                void * t80 = GM_LD(void *, (((uint8_t *)t79) + 8));
                                gm_t88rcucg1b7uk t81 = gm_l7;
                                gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t80, t81);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 16));
                                gm_l21 = t82;
                                void * t83 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                uint64_t t85 = gm_l10;
                                if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srchibrqtpmsqd9, 196, 23);
                                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)t83) + (uintptr_t)t85 * 8));
                                uint64_t r87; bool o88 = __builtin_add_overflow(t78, t86, &r87);
                                if (o88) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 196, 17);
                                uint64_t t89 = r87;
                                gm_l6 = t89;
                                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t92 = gm_l10;
                                if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srchibrqtpmsqd9, 197, 23);
                                gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t90) + (uintptr_t)t92 * 4));
                                gm_l7 = t93;
                                goto gm_lb10;
                            }
gm_lb12:;
                            {
                                uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t95 = (uint8_t)(t94 == ((uint8_t)17ULL));
                                if (!t95) {
                                    goto gm_lb13;
                                }
                                uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l14 = t96;
                                {
                                    {
                                        {
                                            void * t97 = gm_l0;
                                            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 8));
                                            void * t99 = GM_LD(void *, (((uint8_t *)t98) + 1200));
                                            uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t98) + 1200) + 8));
                                            uint32_t t101 = gm_l14;
                                            if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srchibrqtpmsqd9, 200, 32);
                                            uint8_t t102 = GM_LD(uint8_t, (((((uint8_t *)t99) + (uintptr_t)t101 * 208) + 24) + 0));
                                            uint8_t t103 = (uint8_t)(t102 == ((uint8_t)0ULL));
                                            if (!t103) {
                                                goto gm_lb15;
                                            }
                                            memmove(((uint8_t *)&F.l15), (((((uint8_t *)t99) + (uintptr_t)t101 * 208) + 24) + 8), 48);
                                        }
                                        {
                                            uint64_t t104 = gm_l6;
                                            void * t105 = gm_l0;
                                            void * t106 = GM_LD(void *, (((uint8_t *)t105) + 8));
                                            gm_t88rcucg1b7uk t107 = gm_l7;
                                            gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t106, t107);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 16));
                                            gm_l23 = t108;
                                            void * t109 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                            uint64_t t111 = gm_l10;
                                            if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srchibrqtpmsqd9, 201, 23);
                                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t109) + (uintptr_t)t111 * 8));
                                            uint64_t r113; bool o114 = __builtin_add_overflow(t104, t112, &r113);
                                            if (o114) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 201, 17);
                                            uint64_t t115 = r113;
                                            gm_l6 = t115;
                                        }
                                        void * t116 = GM_LD(void *, ((uint8_t *)&F.l15));
                                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                        uint64_t t118 = gm_l10;
                                        if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srchibrqtpmsqd9, 202, 23);
                                        gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t116) + (uintptr_t)t118 * 40) + 16));
                                        gm_l7 = t119;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                                    goto gm_fdone;
                                }
gm_lb14:;
                                goto gm_lb10;
                            }
gm_lb13:;
                            {
                                memset(&(*(gm_tcqqnfnaj40fd *)gm_out), 0, sizeof (*(gm_tcqqnfnaj40fd *)gm_out));
                                goto gm_fdone;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 190, 9);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 189, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t120 = gm_l9;
            uint64_t t121 = (uint64_t)((uint64_t)t120 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t121;
        }
    }
gm_lb5:;
    void * t122 = gm_l0;
    void * t123 = GM_LD(void *, ((uint8_t *)a1));
    gm_t88rcucg1b7uk t124 = gm_l5;
    uint32_t t125 = gm_f_cell_sym_9t0bhel_sso7d0d((void *)NULL, cx, NULL, t122, t123, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t126 = gm_l6;
    if (!((uint64_t)(t126) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srchibrqtpmsqd9, 207, 33);
    int64_t t127 = (int64_t)t126;
    gm_tgbk6guhht10s t128;
    GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t128 + 0), t125);
    GM_ST(int64_t, ((uint8_t *)&t128 + 8), t127);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out) + 20, 0);
    GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out)), t128);
    ((uint8_t *)&(*(gm_tcqqnfnaj40fd *)gm_out))[16] = 1;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_point_4rgt7id(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, int64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ead5c83(void *env, gm_node *cx, gm_node *inst, uint64_t a0, unsigned __int128 a1, uint64_t a2) {
    struct gm_fr_put_ead5c83 F;
    uint64_t gm_l0; /* at */
    unsigned __int128 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 210u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = gm_l2;
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint64_t t9 = gm_l3;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l4;
                        gm_l5 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_value_bytes_ejett7a *)((&F.h)->up))->l3));
                        void * t13 = GM_LD(void *, ((uint8_t *)t12));
                        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
                        uint64_t t15 = gm_l0;
                        uint64_t t16 = gm_l5;
                        uint64_t r17; bool o18 = __builtin_add_overflow(t15, t16, &r17);
                        if (o18) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 109, 68);
                        uint64_t t19 = r17;
                        uint64_t t20 = (uint64_t)t19;
                        if ((uintptr_t)t20 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t20, t14, gm_srchibrqtpmsqd9, 109, 59);
                        unsigned __int128 t21 = gm_l1;
                        uint64_t t22 = gm_l5;
                        uint64_t r23; bool o24 = __builtin_mul_overflow(((uint64_t)8ULL), t22, &r23);
                        if (o24) gm_trap("integer overflow in `*`", gm_srchibrqtpmsqd9, 109, 96);
                        uint64_t t25 = r23;
                        unsigned __int128 n26 = (unsigned __int128)t25;
                        if (n26 >= 128) gm_trap_shift((uint64_t)n26, "u128", gm_srchibrqtpmsqd9, 109, 90);
                        unsigned __int128 t27 = (unsigned __int128)(t21 >> (int)n26);
                        uint8_t t28 = (uint8_t)t27;
                        GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t20 * 1), t28);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 109, 43);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l4;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t30;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_thread_object_coajc89(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3) {
    struct gm_fr_thread_object_coajc89 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* s */
    uint64_t gm_l3; /* size */
    uint32_t gm_l4; /* handle */
    uint32_t gm_l5; /* pointers */
    uint64_t gm_l6; /* n */
    uint32_t gm_l7; /* v */
    uint32_t gm_l8; /* has */
    gm_t0e287jdve4n8 gm_l9; /* <temporary array> */
    GM_STACK_CHECK(&F, 650u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t4h1llua034m2 gm_l10;
    gm_tgajckqep8vjj gm_l11;
    gm_t4h1llua034m2 gm_l12;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = (void *)(((uint8_t *)t3) + 2400);
        uint32_t t5 = gm_l2;
        gm_f_get_6ot6p94((void *)&gm_l11, t4, t5);
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t6) {
        gm_t4h1llua034m2 t7 = GM_LD(gm_t4h1llua034m2, ((uint8_t *)&gm_l11));
        gm_l10 = t7;
    } else {
        gm_trap("reached `@unreachable()`", gm_srchibrqtpmsqd9, 58, 53);
    }
    gm_t4h1llua034m2 t8 = gm_l10;
    gm_l12 = t8;
    uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
    gm_l4 = t9;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
    gm_l5 = t10;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
    gm_l6 = t11;
    void * t12 = gm_l0;
    uint32_t t13 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t12, ((uint64_t)8ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    void * t14 = gm_l0;
    uint32_t t15 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t15;
    {
        void * t16 = gm_l0;
        uint32_t t17 = gm_l7;
        void * t18 = gm_l0;
        gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t21 = gm_l4;
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)45ULL));
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)7ULL));
        gm_tv02ib90236ti t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 0), t22);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 1), t23);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 2), t19);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 3), t20);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 20), t21);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t24 + 32), ((int64_t)0LL));
        gm_t9qkh0rsooc8d t25;
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)7ULL));
        uint32_t t26 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t18, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t27 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t16, t25, t17, t26, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    uint32_t t30 = gm_l7;
    gm_t9qkh0rsooc8d t31;
    GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)7ULL));
    uint32_t t32 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t29, t31, t30, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t33 = gm_l8;
    gm_b0_1 t34 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t28, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 88));
    uint64_t t37 = GM_LD(uint64_t, (((((uint8_t *)t35) + 8) + 88) + 8));
    void * t38 = gm_l0;
    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t38) + 584));
    if ((uintptr_t)t39 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t39, t37, gm_srchibrqtpmsqd9, 63, 5);
    GM_ST(uint8_t, ((((uint8_t *)t36) + (uintptr_t)t39 * 88) + 80), ((uint8_t)1));
    {
        void * t40 = gm_l0;
        uint32_t t41 = gm_l7;
        void * t42 = gm_l0;
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_skq72cdqu9i8q));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(19));
        uint32_t t44 = gm_l1;
        void * t45 = gm_l0;
        uint64_t t46 = gm_l3;
        gm_t9qkh0rsooc8d t47;
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t48;
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
        uint32_t t49 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t50 = gm_l0;
        gm_t9qkh0rsooc8d t51 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t52 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t54 = gm_l4;
        gm_t9qkh0rsooc8d t55;
        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)5ULL));
        gm_tv02ib90236ti t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 0), t55);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 1), t51);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 2), t52);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 3), t53);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 20), t54);
        GM_ST(uint32_t, ((uint8_t *)&t56 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t56 + 32), ((int64_t)0LL));
        uint32_t t57 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t50, &t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t58 = gm_l0;
        uint32_t t59 = gm_l5;
        uint32_t t60 = gm_f_sym_addr_mpd3avl((void *)NULL, cx, NULL, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t61 = gm_l0;
        uint64_t t62 = gm_l6;
        uint64_t t63 = (uint64_t)t62;
        uint32_t t64 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t61, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t0e287jdve4n8 t65;
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t44);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t49);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t57);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 12), t60);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 16), t64);
        gm_l9 = t65;
        void * t66 = (void *)((uint8_t *)&gm_l9);
        uint64_t t67 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(((uint8_t *)t66 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(t67));
        uint32_t t69 = gm_f_call_rt_7ejf901((void *)NULL, cx, NULL, t42, t43, t48, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t70 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t40, t47, t41, t69, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t71 = gm_l0;
    uint32_t t72 = gm_l8;
    gm_b0_1 t73 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t71, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t74 = gm_l0;
    uint32_t t75 = gm_l8;
    gm_b0_1 t76 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = gm_l0;
    uint32_t t78 = gm_l1;
    void * t79 = gm_l0;
    uint32_t t80 = gm_l7;
    gm_t9qkh0rsooc8d t81;
    GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)7ULL));
    uint32_t t82 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t79, t81, t80, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t83 = gm_f_pointer_0375rn1((void *)NULL, cx, NULL, t77, t78, t82);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t83;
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
__attribute__((aligned(4))) uint32_t gm_f_thread_object_coajc89_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3) {
    struct gm_fr_thread_object_coajc89 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* s */
    uint64_t gm_l3; /* size */
    uint32_t gm_l4; /* handle */
    uint32_t gm_l5; /* pointers */
    uint64_t gm_l6; /* n */
    uint32_t gm_l7; /* v */
    uint32_t gm_l8; /* has */
    gm_t0e287jdve4n8 gm_l9; /* <temporary array> */
    GM_STACK_CHECK(&F, 650u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t4h1llua034m2 gm_l10;
    gm_tgajckqep8vjj gm_l11;
    gm_t4h1llua034m2 gm_l12;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = (void *)(((uint8_t *)t3) + 2400);
        uint32_t t5 = gm_l2;
        gm_f_get_6ot6p94((void *)&gm_l11, t4, t5);
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t6) {
        gm_t4h1llua034m2 t7 = GM_LD(gm_t4h1llua034m2, ((uint8_t *)&gm_l11));
        gm_l10 = t7;
    } else {
        gm_trap("reached `@unreachable()`", gm_srchibrqtpmsqd9, 58, 53);
    }
    gm_t4h1llua034m2 t8 = gm_l10;
    gm_l12 = t8;
    uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
    gm_l4 = t9;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
    gm_l5 = t10;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
    gm_l6 = t11;
    void * t12 = gm_l0;
    uint32_t t13 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t12, ((uint64_t)8ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    void * t14 = gm_l0;
    uint32_t t15 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t15;
    {
        void * t16 = gm_l0;
        uint32_t t17 = gm_l7;
        void * t18 = gm_l0;
        gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t21 = gm_l4;
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)45ULL));
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)7ULL));
        gm_tv02ib90236ti t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 0), t22);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 1), t23);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 2), t19);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 3), t20);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 20), t21);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t24 + 32), ((int64_t)0LL));
        gm_t9qkh0rsooc8d t25;
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)7ULL));
        uint32_t t26 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t18, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t27 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t16, t25, t17, t26, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    uint32_t t30 = gm_l7;
    gm_t9qkh0rsooc8d t31;
    GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)7ULL));
    uint32_t t32 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t29, t31, t30, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t33 = gm_l8;
    gm_b0_1 t34 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t28, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 88));
    uint64_t t37 = GM_LD(uint64_t, (((((uint8_t *)t35) + 8) + 88) + 8));
    void * t38 = gm_l0;
    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t38) + 584));
    if ((uintptr_t)t39 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t39, t37, gm_srchibrqtpmsqd9, 63, 5);
    GM_ST(uint8_t, ((((uint8_t *)t36) + (uintptr_t)t39 * 88) + 80), ((uint8_t)1));
    {
        void * t40 = gm_l0;
        uint32_t t41 = gm_l7;
        void * t42 = gm_l0;
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_skq72cdqu9i8q));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(19));
        uint32_t t44 = gm_l1;
        void * t45 = gm_l0;
        uint64_t t46 = gm_l3;
        gm_t9qkh0rsooc8d t47;
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t48;
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
        uint32_t t49 = gm_f_count_ncci55h_s8bq5vr((void *)NULL, cx, NULL, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t50 = gm_l0;
        gm_t9qkh0rsooc8d t51 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t52 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t54 = gm_l4;
        gm_t9qkh0rsooc8d t55;
        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)5ULL));
        gm_tv02ib90236ti t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 0), t55);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 1), t51);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 2), t52);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 3), t53);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 20), t54);
        GM_ST(uint32_t, ((uint8_t *)&t56 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t56 + 32), ((int64_t)0LL));
        uint32_t t57 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t50, &t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t58 = gm_l0;
        uint32_t t59 = gm_l5;
        uint32_t t60 = gm_f_sym_addr_mpd3avl_s8bq5vr((void *)NULL, cx, NULL, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t61 = gm_l0;
        uint64_t t62 = gm_l6;
        uint64_t t63 = (uint64_t)t62;
        uint32_t t64 = gm_f_count_ncci55h_s8bq5vr((void *)NULL, cx, NULL, t61, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t0e287jdve4n8 t65;
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t44);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t49);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t57);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 12), t60);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 16), t64);
        gm_l9 = t65;
        void * t66 = (void *)((uint8_t *)&gm_l9);
        uint64_t t67 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(((uint8_t *)t66 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(t67));
        uint32_t t69 = gm_f_call_rt_7ejf901_s8bq5vr((void *)NULL, cx, NULL, t42, t43, t48, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t70 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t40, t47, t41, t69, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t71 = gm_l0;
    uint32_t t72 = gm_l8;
    gm_b0_1 t73 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t71, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t74 = gm_l0;
    uint32_t t75 = gm_l8;
    gm_b0_1 t76 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = gm_l0;
    uint32_t t78 = gm_l1;
    void * t79 = gm_l0;
    uint32_t t80 = gm_l7;
    gm_t9qkh0rsooc8d t81;
    GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)7ULL));
    uint32_t t82 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t79, t81, t80, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t83 = gm_f_pointer_0375rn1_s8bq5vr((void *)NULL, cx, NULL, t77, t78, t82);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t83;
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
__attribute__((aligned(4))) uint32_t gm_f_thread_object_coajc89_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3) {
    struct gm_fr_thread_object_coajc89 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* s */
    uint64_t gm_l3; /* size */
    uint32_t gm_l4; /* handle */
    uint32_t gm_l5; /* pointers */
    uint64_t gm_l6; /* n */
    uint32_t gm_l7; /* v */
    uint32_t gm_l8; /* has */
    gm_t0e287jdve4n8 gm_l9; /* <temporary array> */
    GM_STACK_CHECK(&F, 650u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t4h1llua034m2 gm_l10;
    gm_tgajckqep8vjj gm_l11;
    gm_t4h1llua034m2 gm_l12;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = (void *)(((uint8_t *)t3) + 2400);
        uint32_t t5 = gm_l2;
        gm_f_get_6ot6p94((void *)&gm_l11, t4, t5);
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t6) {
        gm_t4h1llua034m2 t7 = GM_LD(gm_t4h1llua034m2, ((uint8_t *)&gm_l11));
        gm_l10 = t7;
    } else {
        gm_trap("reached `@unreachable()`", gm_srchibrqtpmsqd9, 58, 53);
    }
    gm_t4h1llua034m2 t8 = gm_l10;
    gm_l12 = t8;
    uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
    gm_l4 = t9;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
    gm_l5 = t10;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
    gm_l6 = t11;
    void * t12 = gm_l0;
    uint32_t t13 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t12, ((uint64_t)8ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    void * t14 = gm_l0;
    uint32_t t15 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t15;
    {
        void * t16 = gm_l0;
        uint32_t t17 = gm_l7;
        void * t18 = gm_l0;
        gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t21 = gm_l4;
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)45ULL));
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)7ULL));
        gm_tv02ib90236ti t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 0), t22);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 1), t23);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 2), t19);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 3), t20);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t24 + 20), t21);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t24 + 32), ((int64_t)0LL));
        gm_t9qkh0rsooc8d t25;
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)7ULL));
        uint32_t t26 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t18, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t27 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t16, t25, t17, t26, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    uint32_t t30 = gm_l7;
    gm_t9qkh0rsooc8d t31;
    GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)7ULL));
    uint32_t t32 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t29, t31, t30, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t33 = gm_l8;
    gm_b0_1 t34 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t28, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 88));
    uint64_t t37 = GM_LD(uint64_t, (((((uint8_t *)t35) + 8) + 88) + 8));
    void * t38 = gm_l0;
    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t38) + 584));
    if ((uintptr_t)t39 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t39, t37, gm_srchibrqtpmsqd9, 63, 5);
    GM_ST(uint8_t, ((((uint8_t *)t36) + (uintptr_t)t39 * 88) + 80), ((uint8_t)1));
    {
        void * t40 = gm_l0;
        uint32_t t41 = gm_l7;
        void * t42 = gm_l0;
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_skq72cdqu9i8q));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(19));
        uint32_t t44 = gm_l1;
        void * t45 = gm_l0;
        uint64_t t46 = gm_l3;
        gm_t9qkh0rsooc8d t47;
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t48;
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)7ULL));
        uint32_t t49 = gm_f_count_ncci55h_sso7d0d((void *)NULL, cx, NULL, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t50 = gm_l0;
        gm_t9qkh0rsooc8d t51 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t52 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t54 = gm_l4;
        gm_t9qkh0rsooc8d t55;
        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)5ULL));
        gm_tv02ib90236ti t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 0), t55);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 1), t51);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 2), t52);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 3), t53);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 20), t54);
        GM_ST(uint32_t, ((uint8_t *)&t56 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t56 + 32), ((int64_t)0LL));
        uint32_t t57 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t50, &t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t58 = gm_l0;
        uint32_t t59 = gm_l5;
        uint32_t t60 = gm_f_sym_addr_mpd3avl_sso7d0d((void *)NULL, cx, NULL, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t61 = gm_l0;
        uint64_t t62 = gm_l6;
        uint64_t t63 = (uint64_t)t62;
        uint32_t t64 = gm_f_count_ncci55h_sso7d0d((void *)NULL, cx, NULL, t61, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t0e287jdve4n8 t65;
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t44);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t49);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t57);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 12), t60);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 16), t64);
        gm_l9 = t65;
        void * t66 = (void *)((uint8_t *)&gm_l9);
        uint64_t t67 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(((uint8_t *)t66 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(t67));
        uint32_t t69 = gm_f_call_rt_7ejf901_sso7d0d((void *)NULL, cx, NULL, t42, t43, t48, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t70 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t40, t47, t41, t69, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t71 = gm_l0;
    uint32_t t72 = gm_l8;
    gm_b0_1 t73 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t71, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t74 = gm_l0;
    uint32_t t75 = gm_l8;
    gm_b0_1 t76 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = gm_l0;
    uint32_t t78 = gm_l1;
    void * t79 = gm_l0;
    uint32_t t80 = gm_l7;
    gm_t9qkh0rsooc8d t81;
    GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)7ULL));
    uint32_t t82 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t79, t81, t80, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t83 = gm_f_pointer_0375rn1_sso7d0d((void *)NULL, cx, NULL, t77, t78, t82);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t83;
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
__attribute__((aligned(4))) void gm_f_value_bytes_ejett7a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, uint64_t a4) {
    struct gm_fr_value_bytes_ejett7a F;
    uint64_t gm_l4; /* off */
    gm_closure gm_l5; /* put */
    gm_closure gm_l6; /* point */
    gm_closure gm_l7; /* bad */
    gm_b16_8 gm_l8; /* offs */
    unsigned __int128 gm_l9; /* bits */
    double gm_l10; /* x */
    uint8_t gm_l11; /* x */
    void * gm_l12; /* x */
    gm_t88rcucg1b7uk gm_l13; /* inner */
    void * gm_l14; /* x */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    void * gm_l16; /* x */
    gm_t88rcucg1b7uk gm_l17; /* err */
    uint32_t gm_l18; /* k */
    void * gm_l19; /* payload */
    gm_tcmkompbl09il gm_l20; /* u */
    void * gm_l22; /* y */
    void * gm_l23; /* a */
    gm_t88rcucg1b7uk gm_l24; /* elem */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    gm_b16_8 gm_l29; /* elems */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* k */
    uint32_t gm_l34; /* id */
    gm_t88rcucg1b7uk gm_l36; /* u */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* k */
    gm_tkaapcii86udk gm_l41; /* pl */
    gm_t88rcucg1b7uk gm_l42; /* p */
    gm_t88rcucg1b7uk gm_l43; /* p */
    gm_t88rcucg1b7uk gm_l44; /* inner */
    gm_t88rcucg1b7uk gm_l45; /* p */
    gm_t88rcucg1b7uk gm_l46; /* p */
    gm_t88rcucg1b7uk gm_l47; /* pointee */
    uint32_t gm_l48; /* s */
    int64_t gm_l49; /* at */
    gm_tkaapcii86udk gm_l50; /* start */
    uint64_t gm_l51; /* len */
    gm_t88rcucg1b7uk gm_l52; /* elem */
    uint32_t gm_l53; /* s */
    int64_t gm_l54; /* at */
    uint32_t gm_l55; /* f */
    GM_STACK_CHECK(&F, 7293u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    F.l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l56;
    gm_tqgtd5gtgj65s gm_l57;
    gm_tqgtd5gtgj65s gm_l58;
    gm_tlehlk3mrhb8h gm_l59;
    unsigned __int128 gm_l60;
    gm_tqgtd5gtgj65s gm_l61;
    gm_tlehlk3mrhb8h gm_l62;
    gm_tqgtd5gtgj65s gm_l63;
    gm_tqgtd5gtgj65s gm_l64;
    gm_tlehlk3mrhb8h gm_l65;
    gm_tqgtd5gtgj65s gm_l66;
    gm_tqgtd5gtgj65s gm_l67;
    gm_tlehlk3mrhb8h gm_l68;
    gm_tqgtd5gtgj65s gm_l69;
    gm_t57euh612ligr gm_l70;
    __int128 gm_l71;
    gm_ta24rd13gupia gm_l72;
    gm_t88rcucg1b7uk gm_l73;
    gm_tqgtd5gtgj65s gm_l74;
    gm_tqgtd5gtgj65s gm_l75;
    gm_tlehlk3mrhb8h gm_l76;
    gm_thf8as07kj3uj gm_l77;
    gm_tqgtd5gtgj65s gm_l78;
    gm_thf8as07kj3uj gm_l79;
    gm_tqgtd5gtgj65s gm_l80;
    gm_tqgtd5gtgj65s gm_l81;
    gm_t3d480iurj7vi gm_l82;
    gm_thf8as07kj3uj gm_l83;
    gm_tqgtd5gtgj65s gm_l84;
    gm_tlehlk3mrhb8h gm_l85;
    gm_t88rcucg1b7uk gm_l86;
    gm_tlehlk3mrhb8h gm_l87;
    gm_tgbk6guhht10s gm_l88;
    gm_tcqqnfnaj40fd gm_l89;
    gm_tgbk6guhht10s gm_l90;
    gm_tqgtd5gtgj65s gm_l91;
    gm_tlehlk3mrhb8h gm_l92;
    uint8_t gm_l93;
    gm_tgbk6guhht10s gm_l94;
    gm_tcqqnfnaj40fd gm_l95;
    gm_tgbk6guhht10s gm_l96;
    uint8_t gm_l97;
    gm_tlehlk3mrhb8h gm_l98;
    int64_t gm_l99;
    {
        gm_closure t76 = ((gm_closure){(void *)gm_f_put_ead5c83, (void *)&F.h, cx});
        gm_l5 = t76;
        gm_closure t77 = ((gm_closure){(void *)gm_f_point_4rgt7id, (void *)&F.h, cx});
        gm_l6 = t77;
        gm_closure t78 = ((gm_closure){(void *)gm_f_bad_6j6g530, (void *)&F.h, cx});
        gm_l7 = t78;
        void * t79 = F.l0;
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 8));
        gm_t88rcucg1b7uk t81 = F.l2;
        gm_f_layout_a5ovnrm((void *)&gm_l56, (void *)NULL, cx, NULL, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l56) + 16));
        gm_l8 = t82;
        {
            {
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)0ULL));
                    if (!t84) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t85 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                    gm_l9 = t85;
                    gm_closure t86 = gm_l5;
                    uint64_t t87 = gm_l4;
                    unsigned __int128 t88 = gm_l9;
                    void * t89 = F.l0;
                    gm_t88rcucg1b7uk t90 = F.l2;
                    uint64_t t91 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t89, t90);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t92 = t86;
                    gm_node *ccx93 = t92.cx;
                    void * t94 = t92.code;
                    gm_b0_1 t95;
                    if (GM_PTR_TAGGED(t94)) {
                        ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t94))(t87, t88, t91);
                    } else {
                        t95 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t94)(t92.env, ccx93, NULL, t87, t88, t91);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)1ULL));
                    if (!t97) {
                        goto gm_lb3;
                    }
                    double t98 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                    gm_l10 = t98;
                    {
                        void * t99 = F.l0;
                        gm_t88rcucg1b7uk t100 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l59, t99, GM_CONV(gm_csguankko4lmhd, t100));
                    }
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)3ULL));
                            if (!t102) {
                                goto gm_lb5;
                            }
                            uint16_t t103 = GM_LD(uint16_t, (((uint8_t *)&gm_l59) + 8));
                            uint8_t t104 = ((t103 == ((uint16_t)64ULL)));
                            if (!t104) {
                                goto gm_lb5;
                            }
                            gm_closure t105 = gm_l5;
                            uint64_t t106 = gm_l4;
                            double t107 = gm_l10;
                            uint64_t t108;
                            memset(&t108, 0, sizeof t108); memcpy(&t108, ((uint8_t *)&t107), sizeof t108 < 8 ? sizeof t108 : 8);
                            unsigned __int128 t109 = (unsigned __int128)t108;
                            gm_closure t110 = t105;
                            gm_node *ccx111 = t110.cx;
                            void * t112 = t110.code;
                            gm_b0_1 t113;
                            if (GM_PTR_TAGGED(t112)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t112))(t106, t109, ((uint64_t)8ULL));
                            } else {
                                t113 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t112)(t110.env, ccx111, NULL, t106, t109, ((uint64_t)8ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l58, 0, sizeof gm_l58);
                            ((uint8_t *)&gm_l58)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)3ULL));
                            if (!t115) {
                                goto gm_lb6;
                            }
                            uint16_t t116 = GM_LD(uint16_t, (((uint8_t *)&gm_l59) + 8));
                            uint8_t t117 = ((t116 == ((uint16_t)32ULL)));
                            if (!t117) {
                                goto gm_lb6;
                            }
                            gm_closure t118 = gm_l5;
                            uint64_t t119 = gm_l4;
                            double t120 = gm_l10;
                            float t121 = (float)((double)t120);
                            uint32_t t122;
                            memset(&t122, 0, sizeof t122); memcpy(&t122, ((uint8_t *)&t121), sizeof t122 < 4 ? sizeof t122 : 4);
                            unsigned __int128 t123 = (unsigned __int128)t122;
                            gm_closure t124 = t118;
                            gm_node *ccx125 = t124.cx;
                            void * t126 = t124.code;
                            gm_b0_1 t127;
                            if (GM_PTR_TAGGED(t126)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t126))(t119, t123, ((uint64_t)4ULL));
                            } else {
                                t127 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t126)(t124.env, ccx125, NULL, t119, t123, ((uint64_t)4ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l58, 0, sizeof gm_l58);
                            ((uint8_t *)&gm_l58)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb4;
                        }
gm_lb6:;
                        {
                            gm_closure t128 = gm_l7;
                            gm_b16_8 t129;
                            GM_ST(void *, (uint8_t *)&t129, (void *)(gm_s4cess8gum6i7));
                            GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(5));
                            gm_closure t130 = t128;
                            gm_node *ccx131 = t130.cx;
                            gm_node cn132; { gm_node *f = gm_find(cx, 587034433); if (f) { cn132 = *f; cn132.next = ccx131; ccx131 = &cn132; } }
                            void * t133 = t130.code;
                            gm_t08olq97rscn3 t134;
                            if (GM_PTR_TAGGED(t133)) {
                                t134 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t133))(t129);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t133)((void *)&t134, t130.env, ccx131, NULL, t129);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t134);
                            goto gm_fdone;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 115, 22);
                    }
gm_lb4:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l58), 40);
                    }
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t136 = (uint8_t)(t135 == ((uint8_t)2ULL));
                    if (!t136) {
                        goto gm_lb8;
                    }
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l11 = t137;
                    gm_closure t138 = gm_l5;
                    uint64_t t139 = gm_l4;
                    uint8_t t140 = gm_l11;
                    if (t140) {
                        gm_l60 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                    } else {
                        gm_l60 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    }
                    unsigned __int128 t141 = gm_l60;
                    gm_closure t142 = t138;
                    gm_node *ccx143 = t142.cx;
                    void * t144 = t142.code;
                    gm_b0_1 t145;
                    if (GM_PTR_TAGGED(t144)) {
                        ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t144))(t139, t141, ((uint64_t)1ULL));
                    } else {
                        t145 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t144)(t142.env, ccx143, NULL, t139, t141, ((uint64_t)1ULL));
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)6ULL));
                    if (!t147) {
                        goto gm_lb9;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)7ULL));
                    if (!t149) {
                        goto gm_lb10;
                    }
                    void * t150 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l12 = t150;
                    {
                        {
                            {
                                void * t151 = F.l0;
                                gm_t88rcucg1b7uk t152 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l62, t151, GM_CONV(gm_csguankko4lmhd, t152));
                            }
                            uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)13ULL));
                            if (!t154) {
                                goto gm_lb12;
                            }
                            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l62) + 8));
                            gm_l13 = t155;
                            {
                                void * t156 = F.l0;
                                void * t157 = gm_l12;
                                gm_t88rcucg1b7uk t158 = gm_l13;
                                void * t159 = F.l3;
                                uint64_t t160 = gm_l4;
                                gm_t6evimt84lndq t161 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t157));
                                gm_f_value_bytes_ejett7a((void *)&gm_l63, (void *)NULL, cx, NULL, t156, &t161, t158, t159, t160);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                            if (t162) {
                            } else {
                                gm_t08olq97rscn3 t163 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l63) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t163);
                                goto gm_fdone;
                            }
                            void * t164 = F.l0;
                            void * t165 = GM_LD(void *, (((uint8_t *)t164) + 8));
                            gm_t88rcucg1b7uk t166 = gm_l13;
                            uint8_t t167 = gm_f_is_nullable_pointer_nkie06s(t165, GM_CONV(gm_csguankko4lmhd, t166));
                            uint8_t t168 = (uint8_t)!t167;
                            if (t168) {
                                gm_closure t169 = gm_l5;
                                uint64_t t170 = gm_l4;
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t172, gm_srchibrqtpmsqd9, 125, 63);
                                uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t171) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r174; bool o175 = __builtin_add_overflow(t170, t173, &r174);
                                if (o175) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 125, 57);
                                uint64_t t176 = r174;
                                gm_closure t177 = t169;
                                gm_node *ccx178 = t177.cx;
                                void * t179 = t177.code;
                                gm_b0_1 t180;
                                if (GM_PTR_TAGGED(t179)) {
                                    ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t179))(t176, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                                } else {
                                    t180 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t179)(t177.env, ccx178, NULL, t176, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                memset(&gm_l61, 0, sizeof gm_l61);
                                ((uint8_t *)&gm_l61)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l61 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            gm_closure t181 = gm_l7;
                            gm_b16_8 t182;
                            GM_ST(void *, (uint8_t *)&t182, (void *)(gm_siutkqu8g5ud8));
                            GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(8));
                            gm_closure t183 = t181;
                            gm_node *ccx184 = t183.cx;
                            gm_node cn185; { gm_node *f = gm_find(cx, 587034433); if (f) { cn185 = *f; cn185.next = ccx184; ccx184 = &cn185; } }
                            void * t186 = t183.code;
                            gm_t08olq97rscn3 t187;
                            if (GM_PTR_TAGGED(t186)) {
                                t187 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t186))(t182);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t186)((void *)&t187, t183.env, ccx184, NULL, t182);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t187);
                            goto gm_fdone;
                        }
                        gm_l61 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb11:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l61), 40);
                    goto gm_lb1;
                }
gm_lb10:;
            }
            {
                {
                    uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t189 = (uint8_t)(t188 == ((uint8_t)8ULL));
                    if (!t189) {
                        goto gm_lb13;
                    }
                    void * t190 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l14 = t190;
                    {
                        {
                            {
                                void * t191 = F.l0;
                                gm_t88rcucg1b7uk t192 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l65, t191, GM_CONV(gm_csguankko4lmhd, t192));
                            }
                            uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                            uint8_t t194 = (uint8_t)(t193 == ((uint8_t)14ULL));
                            if (!t194) {
                                goto gm_lb15;
                            }
                            gm_t88rcucg1b7uk t195 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l65) + 8) + 4));
                            gm_l15 = t195;
                            {
                                void * t196 = F.l0;
                                void * t197 = gm_l14;
                                gm_t88rcucg1b7uk t198 = gm_l15;
                                void * t199 = F.l3;
                                uint64_t t200 = gm_l4;
                                void * t201 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t202, gm_srchibrqtpmsqd9, 129, 48);
                                uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)t201) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r204; bool o205 = __builtin_add_overflow(t200, t203, &r204);
                                if (o205) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 129, 42);
                                uint64_t t206 = r204;
                                gm_t6evimt84lndq t207 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t197));
                                gm_f_value_bytes_ejett7a((void *)&gm_l66, (void *)NULL, cx, NULL, t196, &t207, t198, t199, t206);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t208 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                            if (t208) {
                            } else {
                                gm_t08olq97rscn3 t209 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l66) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t209);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l64, 0, sizeof gm_l64);
                                ((uint8_t *)&gm_l64)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_closure t210 = gm_l7;
                            gm_b16_8 t211;
                            GM_ST(void *, (uint8_t *)&t211, (void *)(gm_spm7tm8a050b3));
                            GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(6));
                            gm_closure t212 = t210;
                            gm_node *ccx213 = t212.cx;
                            gm_node cn214; { gm_node *f = gm_find(cx, 587034433); if (f) { cn214 = *f; cn214.next = ccx213; ccx213 = &cn214; } }
                            void * t215 = t212.code;
                            gm_t08olq97rscn3 t216;
                            if (GM_PTR_TAGGED(t215)) {
                                t216 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t215))(t211);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t215)((void *)&t216, t212.env, ccx213, NULL, t211);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t216);
                            goto gm_fdone;
                        }
                        gm_l64 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb14:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l64), 40);
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)9ULL));
                    if (!t218) {
                        goto gm_lb16;
                    }
                    void * t219 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l16 = t219;
                    {
                        {
                            {
                                void * t220 = F.l0;
                                gm_t88rcucg1b7uk t221 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l68, t220, GM_CONV(gm_csguankko4lmhd, t221));
                            }
                            uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l68) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)14ULL));
                            if (!t223) {
                                goto gm_lb18;
                            }
                            gm_t88rcucg1b7uk t224 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l68) + 8));
                            gm_l17 = t224;
                            gm_closure t225 = gm_l5;
                            uint64_t t226 = gm_l4;
                            void * t227 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t228, gm_srchibrqtpmsqd9, 133, 23);
                            uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)t227) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint64_t r230; bool o231 = __builtin_add_overflow(t226, t229, &r230);
                            if (o231) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 133, 17);
                            uint64_t t232 = r230;
                            gm_closure t233 = t225;
                            gm_node *ccx234 = t233.cx;
                            void * t235 = t233.code;
                            gm_b0_1 t236;
                            if (GM_PTR_TAGGED(t235)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t235))(t232, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                            } else {
                                t236 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t235)(t233.env, ccx234, NULL, t232, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t237 = F.l0;
                                void * t238 = gm_l16;
                                gm_t88rcucg1b7uk t239 = gm_l17;
                                void * t240 = F.l3;
                                uint64_t t241 = gm_l4;
                                void * t242 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t243)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t243, gm_srchibrqtpmsqd9, 134, 49);
                                uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)t242) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r245; bool o246 = __builtin_add_overflow(t241, t244, &r245);
                                if (o246) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 134, 43);
                                uint64_t t247 = r245;
                                gm_t6evimt84lndq t248 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t238));
                                gm_f_value_bytes_ejett7a((void *)&gm_l69, (void *)NULL, cx, NULL, t237, &t248, t239, t240, t247);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t249 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                            if (t249) {
                            } else {
                                gm_t08olq97rscn3 t250 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l69) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t250);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l67, 0, sizeof gm_l67);
                                ((uint8_t *)&gm_l67)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l67 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            gm_closure t251 = gm_l7;
                            gm_b16_8 t252;
                            GM_ST(void *, (uint8_t *)&t252, (void *)(gm_spm7tm8a050b3));
                            GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(6));
                            gm_closure t253 = t251;
                            gm_node *ccx254 = t253.cx;
                            gm_node cn255; { gm_node *f = gm_find(cx, 587034433); if (f) { cn255 = *f; cn255.next = ccx254; ccx254 = &cn255; } }
                            void * t256 = t253.code;
                            gm_t08olq97rscn3 t257;
                            if (GM_PTR_TAGGED(t256)) {
                                t257 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t256))(t252);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t256)((void *)&t257, t253.env, ccx254, NULL, t252);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t257);
                            goto gm_fdone;
                        }
                        gm_l67 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb17:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l67), 40);
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)10ULL));
                    if (!t259) {
                        goto gm_lb19;
                    }
                    uint32_t t260 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l18 = t260;
                    void * t261 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                    gm_l19 = t261;
                    {
                        void * t262 = F.l0;
                        gm_t88rcucg1b7uk t263 = F.l2;
                        gm_f_union_of_rk4qb64((void *)&gm_l70, t262, GM_CONV(gm_csguankko4lmhd, t263));
                    }
                    uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l70))[24] != 0);
                    if (t264) {
                        memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l70), 24);
                    } else {
                        gm_closure t265 = gm_l7;
                        gm_b16_8 t266;
                        GM_ST(void *, (uint8_t *)&t266, (void *)(gm_smkijcjdhajsg));
                        GM_ST(uintptr_t, (uint8_t *)&t266 + 8, (uintptr_t)(4));
                        gm_closure t267 = t265;
                        gm_node *ccx268 = t267.cx;
                        gm_node cn269; { gm_node *f = gm_find(cx, 587034433); if (f) { cn269 = *f; cn269.next = ccx268; ccx268 = &cn269; } }
                        void * t270 = t267.code;
                        gm_t08olq97rscn3 t271;
                        if (GM_PTR_TAGGED(t270)) {
                            t271 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t270))(t266);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t270)((void *)&t271, t267.env, ccx268, NULL, t266);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t271);
                        goto gm_fdone;
                    }
                    {
                        void * t272 = GM_LD(void *, (((uint8_t *)&gm_l20) + 8));
                        uint64_t t273 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                        uint32_t t274 = gm_l18;
                        if ((uintptr_t)t274 >= (uintptr_t)(t273)) gm_trap_index((uintptr_t)t274, t273, gm_srchibrqtpmsqd9, 138, 18);
                        memmove(((uint8_t *)&F.l21), (((uint8_t *)t272) + (uintptr_t)t274 * 72), 72);
                    }
                    {
                        gm_closure t275 = gm_l5;
                        uint64_t t276 = gm_l4;
                        void * t277 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t278 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t278)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t278, gm_srchibrqtpmsqd9, 139, 23);
                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)t277) + (uintptr_t)((uint64_t)0ULL) * 8));
                        uint64_t r280; bool o281 = __builtin_add_overflow(t276, t279, &r280);
                        if (o281) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 139, 17);
                        uint64_t t282 = r280;
                        gm_tbil905j7kv47 t283 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l21) + 24));
                        gm_f_to_i128_o7ud1ue((void *)&gm_l72, &t283);
                        uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l72))[16] != 0);
                        if (t284) {
                            __int128 t285 = GM_LD(__int128, ((uint8_t *)&gm_l72));
                            gm_l71 = t285;
                        } else {
                            gm_l71 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                        }
                        __int128 t286 = gm_l71;
                        unsigned __int128 t287;
                        memset(&t287, 0, sizeof t287); memcpy(&t287, ((uint8_t *)&t286), sizeof t287 < 16 ? sizeof t287 : 16);
                        void * t288 = F.l0;
                        gm_t88rcucg1b7uk t289 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l20));
                        uint64_t t290 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t288, t289);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_closure t291 = t275;
                        gm_node *ccx292 = t291.cx;
                        void * t293 = t291.code;
                        gm_b0_1 t294;
                        if (GM_PTR_TAGGED(t293)) {
                            ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t293))(t282, t287, t290);
                        } else {
                            t294 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t293)(t291.env, ccx292, NULL, t282, t287, t290);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t295 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                            if (!t295) {
                                goto gm_lb21;
                            }
                            void * t296 = GM_LD(void *, ((uint8_t *)&gm_l19));
                            gm_l22 = t296;
                            {
                                void * t297 = F.l0;
                                void * t298 = gm_l22;
                                uint8_t t299 = (uint8_t)(((((uint8_t *)&F.l21) + 16))[4] != 0);
                                gm_t6evimt84lndq t300 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t298));
                                if (t299) {
                                    gm_t88rcucg1b7uk t301 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                                    gm_l73 = t301;
                                } else {
                                    gm_closure t302 = gm_l7;
                                    gm_b16_8 t303;
                                    GM_ST(void *, (uint8_t *)&t303, (void *)(gm_smkijcjdhajsg));
                                    GM_ST(uintptr_t, (uint8_t *)&t303 + 8, (uintptr_t)(4));
                                    gm_closure t304 = t302;
                                    gm_node *ccx305 = t304.cx;
                                    gm_node cn306; { gm_node *f = gm_find(cx, 587034433); if (f) { cn306 = *f; cn306.next = ccx305; ccx305 = &cn306; } }
                                    void * t307 = t304.code;
                                    gm_t08olq97rscn3 t308;
                                    if (GM_PTR_TAGGED(t307)) {
                                        t308 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t307))(t303);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t307)((void *)&t308, t304.env, ccx305, NULL, t303);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t308);
                                    goto gm_fdone;
                                }
                                gm_t88rcucg1b7uk t309 = gm_l73;
                                void * t310 = F.l3;
                                uint64_t t311 = gm_l4;
                                void * t312 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t313, gm_srchibrqtpmsqd9, 140, 96);
                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)t312) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r315; bool o316 = __builtin_add_overflow(t311, t314, &r315);
                                if (o316) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 140, 90);
                                uint64_t t317 = r315;
                                gm_f_value_bytes_ejett7a((void *)&gm_l74, (void *)NULL, cx, NULL, t297, &t300, t309, t310, t317);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t318 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                            if (t318) {
                            } else {
                                gm_t08olq97rscn3 t319 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l74) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t319);
                                goto gm_fdone;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)3ULL));
                    if (!t321) {
                        goto gm_lb22;
                    }
                    void * t322 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l23 = t322;
                    {
                        void * t323 = F.l0;
                        gm_t88rcucg1b7uk t324 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l76, t323, GM_CONV(gm_csguankko4lmhd, t324));
                    }
                    {
                        {
                            uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t326 = (uint8_t)(t325 == ((uint8_t)11ULL));
                            if (!t326) {
                                goto gm_lb24;
                            }
                            gm_t88rcucg1b7uk t327 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l76) + 8) + 8));
                            gm_l24 = t327;
                            void * t328 = gm_l23;
                            gm_b16_8 t329 = GM_LD(gm_b16_8, ((uint8_t *)t328));
                            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                            gm_l25 = t330;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t332 = gm_l26;
                                    uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t334 = (t332 < t333);
                                    if (!t334) {
                                        goto gm_lb25;
                                    }
                                    {
                                        {
                                            uint64_t t335 = gm_l26;
                                            void * t336 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint64_t t338 = gm_l26;
                                            gm_t6evimt84lndq t339 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t336) + (uintptr_t)t338 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l77 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l77 + 0), t335);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l77 + 16), t339);
                                        }
                                        {
                                            {
                                                uint64_t t340 = GM_LD(uint64_t, ((uint8_t *)&gm_l77));
                                                gm_l27 = t340;
                                                {
                                                    memmove(((uint8_t *)&F.l28), (((uint8_t *)&gm_l77) + 16), 48);
                                                }
                                                {
                                                    void * t341 = F.l0;
                                                    gm_t88rcucg1b7uk t342 = gm_l24;
                                                    void * t343 = F.l3;
                                                    uint64_t t344 = gm_l4;
                                                    uint64_t t345 = gm_l27;
                                                    gm_t6evimt84lndq t346 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l28));
                                                    uint64_t t347 = (uint64_t)t345;
                                                    void * t348 = F.l0;
                                                    gm_t88rcucg1b7uk t349 = gm_l24;
                                                    uint64_t t350 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t348, t349);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll331;
                                                    }
                                                    uint64_t r351; bool o352 = __builtin_mul_overflow(t347, t350, &r351);
                                                    if (o352) gm_trap("integer overflow in `*`", gm_srchibrqtpmsqd9, 143, 104);
                                                    uint64_t t353 = r351;
                                                    uint64_t r354; bool o355 = __builtin_add_overflow(t344, t353, &r354);
                                                    if (o355) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 143, 98);
                                                    uint64_t t356 = r354;
                                                    gm_f_value_bytes_ejett7a((void *)&gm_l78, (void *)NULL, cx, NULL, t341, &t346, t342, t343, t356);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll331;
                                                    }
                                                }
                                                uint8_t t357 = (uint8_t)!((((uint8_t *)&gm_l78))[0] != 0);
                                                if (t357) {
                                                } else {
                                                    gm_t08olq97rscn3 t358 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l78) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t358);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 143, 35);
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    uint64_t t359 = gm_l26;
                                    uint64_t t360 = (uint64_t)((uint64_t)t359 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t360;
                                }
                            }
                            goto gm_ls361;
gm_ll331:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb27; }
                            }
                            goto gm_lad;
gm_ls361:;
gm_lb25:;
                            memset(&gm_l75, 0, sizeof gm_l75);
                            ((uint8_t *)&gm_l75)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l75 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t363 = (uint8_t)(t362 == ((uint8_t)12ULL));
                            if (!t363) {
                                goto gm_lb30;
                            }
                            gm_b16_8 t364 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l76) + 8));
                            gm_l29 = t364;
                            void * t365 = gm_l23;
                            gm_b16_8 t366 = GM_LD(gm_b16_8, ((uint8_t *)t365));
                            gm_b16_8 t367 = GM_LD(gm_b16_8, ((uint8_t *)&t366));
                            gm_l30 = t367;
                            gm_l31 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t369 = gm_l31;
                                    uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint8_t t371 = (t369 < t370);
                                    if (!t371) {
                                        goto gm_lb31;
                                    }
                                    {
                                        {
                                            uint64_t t372 = gm_l31;
                                            void * t373 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            uint64_t t375 = gm_l31;
                                            gm_t6evimt84lndq t376 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t373) + (uintptr_t)t375 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l79 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l79 + 0), t372);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l79 + 16), t376);
                                        }
                                        {
                                            {
                                                uint64_t t377 = GM_LD(uint64_t, ((uint8_t *)&gm_l79));
                                                gm_l32 = t377;
                                                {
                                                    memmove(((uint8_t *)&F.l33), (((uint8_t *)&gm_l79) + 16), 48);
                                                }
                                                {
                                                    void * t378 = F.l0;
                                                    void * t379 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                    uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint64_t t381 = gm_l32;
                                                    if ((uintptr_t)t381 >= (uintptr_t)(t380)) gm_trap_index((uintptr_t)t381, t380, gm_srchibrqtpmsqd9, 144, 87);
                                                    gm_t88rcucg1b7uk t382 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t379) + (uintptr_t)t381 * 4));
                                                    void * t383 = F.l3;
                                                    uint64_t t384 = gm_l4;
                                                    void * t385 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                    uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint64_t t387 = gm_l32;
                                                    if ((uintptr_t)t387 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t387, t386, gm_srchibrqtpmsqd9, 144, 106);
                                                    uint64_t t388 = GM_LD(uint64_t, (((uint8_t *)t385) + (uintptr_t)t387 * 8));
                                                    uint64_t r389; bool o390 = __builtin_add_overflow(t384, t388, &r389);
                                                    if (o390) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 144, 100);
                                                    uint64_t t391 = r389;
                                                    gm_t6evimt84lndq t392 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l33));
                                                    gm_f_value_bytes_ejett7a((void *)&gm_l80, (void *)NULL, cx, NULL, t378, &t392, t382, t383, t391);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll368;
                                                    }
                                                }
                                                uint8_t t393 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
                                                if (t393) {
                                                } else {
                                                    gm_t08olq97rscn3 t394 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l80) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t394);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb34;
                                            }
gm_lb35:;
                                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 144, 33);
                                        }
gm_lb34:;
                                    }
gm_lb33:;
                                    uint64_t t395 = gm_l31;
                                    uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                    gm_l31 = t396;
                                }
                            }
                            goto gm_ls397;
gm_ll368:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb31; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                            }
                            goto gm_lad;
gm_ls397:;
gm_lb31:;
                            memset(&gm_l75, 0, sizeof gm_l75);
                            ((uint8_t *)&gm_l75)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l75 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb23;
                        }
gm_lb30:;
                        {
                            uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t399 = (uint8_t)(t398 == ((uint8_t)17ULL));
                            if (!t399) {
                                goto gm_lb36;
                            }
                            uint32_t t400 = GM_LD(uint32_t, (((uint8_t *)&gm_l76) + 8));
                            gm_l34 = t400;
                            {
                                {
                                    {
                                        void * t401 = F.l0;
                                        void * t402 = GM_LD(void *, (((uint8_t *)t401) + 8));
                                        void * t403 = GM_LD(void *, (((uint8_t *)t402) + 1200));
                                        uint64_t t404 = GM_LD(uint64_t, ((((uint8_t *)t402) + 1200) + 8));
                                        uint32_t t405 = gm_l34;
                                        if ((uintptr_t)t405 >= (uintptr_t)(t404)) gm_trap_index((uintptr_t)t405, t404, gm_srchibrqtpmsqd9, 146, 32);
                                        uint8_t t406 = GM_LD(uint8_t, (((((uint8_t *)t403) + (uintptr_t)t405 * 208) + 24) + 0));
                                        uint8_t t407 = (uint8_t)(t406 == ((uint8_t)0ULL));
                                        if (!t407) {
                                            goto gm_lb38;
                                        }
                                        memmove(((uint8_t *)&F.l35), (((((uint8_t *)t403) + (uintptr_t)t405 * 208) + 24) + 8), 48);
                                    }
                                    {
                                        {
                                            uint8_t t408 = (uint8_t)(((((uint8_t *)&F.l35) + 40))[4] != 0);
                                            if (!t408) {
                                                goto gm_lb40;
                                            }
                                            gm_t88rcucg1b7uk t409 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l35) + 40));
                                            gm_l36 = t409;
                                            {
                                                void * t410 = F.l0;
                                                void * t411 = F.l0;
                                                gm_t88rcucg1b7uk t412 = F.l2;
                                                gm_t6evimt84lndq t413 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                                gm_f_bits_of_jialgfq((void *)&gm_l82, (void *)NULL, cx, NULL, t411, &t413, t412);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t414 = (uint8_t)!((((uint8_t *)&gm_l82))[0] != 0);
                                                if (t414) {
                                                } else {
                                                    gm_t08olq97rscn3 t415 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l82) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t415);
                                                    goto gm_fdone;
                                                }
                                                unsigned __int128 t416 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l82) + 16));
                                                gm_t88rcucg1b7uk t417 = gm_l36;
                                                void * t418 = F.l3;
                                                uint64_t t419 = gm_l4;
                                                gm_t6evimt84lndq t420;
                                                GM_ST(uint8_t, (uint8_t *)&t420 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t420 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t420 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 8, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 32, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 40, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t420 + 0), ((uint8_t)0ULL));
                                                GM_ST(unsigned __int128, ((uint8_t *)&t420 + 16), t416);
                                                gm_f_value_bytes_ejett7a((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t410, &t420, t417, t418, t419);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_fdone;
                                            }
                                        }
gm_lb40:;
                                    }
gm_lb39:;
                                    void * t421 = gm_l23;
                                    gm_b16_8 t422 = GM_LD(gm_b16_8, ((uint8_t *)t421));
                                    gm_b16_8 t423 = GM_LD(gm_b16_8, ((uint8_t *)&t422));
                                    gm_l37 = t423;
                                    gm_l38 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t425 = gm_l38;
                                            uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint8_t t427 = (t425 < t426);
                                            if (!t427) {
                                                goto gm_lb41;
                                            }
                                            {
                                                {
                                                    uint64_t t428 = gm_l38;
                                                    void * t429 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                    uint64_t t430 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                    uint64_t t431 = gm_l38;
                                                    gm_t6evimt84lndq t432 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t429) + (uintptr_t)t431 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l83 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l83 + 0), t428);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l83 + 16), t432);
                                                }
                                                {
                                                    {
                                                        uint64_t t433 = GM_LD(uint64_t, ((uint8_t *)&gm_l83));
                                                        gm_l39 = t433;
                                                        {
                                                            memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l83) + 16), 48);
                                                        }
                                                        {
                                                            void * t434 = F.l0;
                                                            void * t435 = GM_LD(void *, ((uint8_t *)&F.l35));
                                                            uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                                            uint64_t t437 = gm_l39;
                                                            if ((uintptr_t)t437 >= (uintptr_t)(t436)) gm_trap_index((uintptr_t)t437, t436, gm_srchibrqtpmsqd9, 148, 71);
                                                            gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t435) + (uintptr_t)t437 * 40) + 16));
                                                            void * t439 = F.l3;
                                                            uint64_t t440 = gm_l4;
                                                            void * t441 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                            uint64_t t443 = gm_l39;
                                                            if ((uintptr_t)t443 >= (uintptr_t)(t442)) gm_trap_index((uintptr_t)t443, t442, gm_srchibrqtpmsqd9, 148, 98);
                                                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)t441) + (uintptr_t)t443 * 8));
                                                            uint64_t r445; bool o446 = __builtin_add_overflow(t440, t444, &r445);
                                                            if (o446) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 148, 92);
                                                            uint64_t t447 = r445;
                                                            gm_t6evimt84lndq t448 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l40));
                                                            gm_f_value_bytes_ejett7a((void *)&gm_l84, (void *)NULL, cx, NULL, t434, &t448, t438, t439, t447);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll424;
                                                            }
                                                        }
                                                        uint8_t t449 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                                                        if (t449) {
                                                        } else {
                                                            gm_t08olq97rscn3 t450 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l84) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t450);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb44;
                                                    }
gm_lb45:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 148, 17);
                                                }
gm_lb44:;
                                            }
gm_lb43:;
                                            uint64_t t451 = gm_l38;
                                            uint64_t t452 = (uint64_t)((uint64_t)t451 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t452;
                                        }
                                    }
                                    goto gm_ls453;
gm_ll424:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb41; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb43; }
                                    }
                                    goto gm_lad;
gm_ls453:;
gm_lb41:;
                                    {
                                        memset(&gm_l81, 0, sizeof gm_l81);
                                        ((uint8_t *)&gm_l81)[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                                    }
                                    goto gm_lb37;
                                }
gm_lb38:;
                                {
                                    gm_closure t454 = gm_l7;
                                    gm_b16_8 t455;
                                    GM_ST(void *, (uint8_t *)&t455, (void *)(gm_s5qkai093c1q0));
                                    GM_ST(uintptr_t, (uint8_t *)&t455 + 8, (uintptr_t)(5));
                                    gm_closure t456 = t454;
                                    gm_node *ccx457 = t456.cx;
                                    gm_node cn458; { gm_node *f = gm_find(cx, 587034433); if (f) { cn458 = *f; cn458.next = ccx457; ccx457 = &cn458; } }
                                    void * t459 = t456.code;
                                    gm_t08olq97rscn3 t460;
                                    if (GM_PTR_TAGGED(t459)) {
                                        t460 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t459))(t455);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t459)((void *)&t460, t456.env, ccx457, NULL, t455);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t460);
                                    goto gm_fdone;
                                }
                                gm_l81 = GM_ZERO(gm_tqgtd5gtgj65s);
                            }
gm_lb37:;
                            memmove(((uint8_t *)&gm_l75), ((uint8_t *)&gm_l81), 40);
                            goto gm_lb23;
                        }
gm_lb36:;
                        {
                            gm_closure t461 = gm_l7;
                            gm_b16_8 t462;
                            GM_ST(void *, (uint8_t *)&t462, (void *)(gm_s5qkai093c1q0));
                            GM_ST(uintptr_t, (uint8_t *)&t462 + 8, (uintptr_t)(5));
                            gm_closure t463 = t461;
                            gm_node *ccx464 = t463.cx;
                            gm_node cn465; { gm_node *f = gm_find(cx, 587034433); if (f) { cn465 = *f; cn465.next = ccx464; ccx464 = &cn465; } }
                            void * t466 = t463.code;
                            gm_t08olq97rscn3 t467;
                            if (GM_PTR_TAGGED(t466)) {
                                t467 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t466))(t462);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t466)((void *)&t467, t463.env, ccx464, NULL, t462);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t467);
                            goto gm_fdone;
                        }
gm_lb46:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 142, 20);
                    }
gm_lb23:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l75), 40);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t468 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t469 = (uint8_t)(t468 == ((uint8_t)4ULL));
                    if (!t469) {
                        goto gm_lb47;
                    }
                    {
                        memmove(((uint8_t *)&gm_l41), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    {
                        void * t470 = F.l0;
                        gm_t88rcucg1b7uk t471 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l85, t470, GM_CONV(gm_csguankko4lmhd, t471));
                    }
                    {
                        {
                            {
                                {
                                    uint8_t t472 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                                    uint8_t t473 = (uint8_t)(t472 == ((uint8_t)8ULL));
                                    if (!t473) {
                                        goto gm_lb51;
                                    }
                                    gm_t88rcucg1b7uk t474 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l85) + 8) + 4));
                                    gm_l42 = t474;
                                    goto gm_lb50;
                                }
gm_lb51:;
                                {
                                    uint8_t t475 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                                    uint8_t t476 = (uint8_t)(t475 == ((uint8_t)9ULL));
                                    if (!t476) {
                                        goto gm_lb52;
                                    }
                                    gm_t88rcucg1b7uk t477 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l85) + 8) + 4));
                                    gm_l42 = t477;
                                    goto gm_lb50;
                                }
gm_lb52:;
                                goto gm_lb49;
                            }
gm_lb50:;
                            gm_t88rcucg1b7uk t478 = gm_l42;
                            gm_l47 = t478;
                            goto gm_lb48;
                        }
gm_lb49:;
                        {
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                            uint8_t t480 = (uint8_t)(t479 == ((uint8_t)13ULL));
                            if (!t480) {
                                goto gm_lb53;
                            }
                            gm_t88rcucg1b7uk t481 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l85) + 8));
                            gm_l44 = t481;
                            void * t482 = F.l0;
                            gm_t88rcucg1b7uk t483 = gm_l44;
                            gm_f_kind_of_3jjrs0s((void *)&gm_l87, t482, GM_CONV(gm_csguankko4lmhd, t483));
                            {
                                {
                                    {
                                        {
                                            uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                                            uint8_t t485 = (uint8_t)(t484 == ((uint8_t)8ULL));
                                            if (!t485) {
                                                goto gm_lb57;
                                            }
                                            gm_t88rcucg1b7uk t486 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l87) + 8) + 4));
                                            gm_l45 = t486;
                                            goto gm_lb56;
                                        }
gm_lb57:;
                                        {
                                            uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)9ULL));
                                            if (!t488) {
                                                goto gm_lb58;
                                            }
                                            gm_t88rcucg1b7uk t489 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l87) + 8) + 4));
                                            gm_l45 = t489;
                                            goto gm_lb56;
                                        }
gm_lb58:;
                                        goto gm_lb55;
                                    }
gm_lb56:;
                                    gm_t88rcucg1b7uk t490 = gm_l45;
                                    gm_l86 = t490;
                                    goto gm_lb54;
                                }
gm_lb55:;
                                {
                                    gm_closure t491 = gm_l7;
                                    gm_b16_8 t492;
                                    GM_ST(void *, (uint8_t *)&t492, (void *)(gm_sbgke62lta4ku));
                                    GM_ST(uintptr_t, (uint8_t *)&t492 + 8, (uintptr_t)(7));
                                    gm_closure t493 = t491;
                                    gm_node *ccx494 = t493.cx;
                                    gm_node cn495; { gm_node *f = gm_find(cx, 587034433); if (f) { cn495 = *f; cn495.next = ccx494; ccx494 = &cn495; } }
                                    void * t496 = t493.code;
                                    gm_t08olq97rscn3 t497;
                                    if (GM_PTR_TAGGED(t496)) {
                                        t497 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t496))(t492);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t496)((void *)&t497, t493.env, ccx494, NULL, t492);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t497);
                                    goto gm_fdone;
                                }
gm_lb59:;
                                gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 155, 37);
                            }
gm_lb54:;
                            gm_t88rcucg1b7uk t498 = gm_l86;
                            gm_l47 = t498;
                            goto gm_lb48;
                        }
gm_lb53:;
                        {
                            gm_closure t499 = gm_l7;
                            gm_b16_8 t500;
                            GM_ST(void *, (uint8_t *)&t500, (void *)(gm_sbgke62lta4ku));
                            GM_ST(uintptr_t, (uint8_t *)&t500 + 8, (uintptr_t)(7));
                            gm_closure t501 = t499;
                            gm_node *ccx502 = t501.cx;
                            gm_node cn503; { gm_node *f = gm_find(cx, 587034433); if (f) { cn503 = *f; cn503.next = ccx502; ccx502 = &cn503; } }
                            void * t504 = t501.code;
                            gm_t08olq97rscn3 t505;
                            if (GM_PTR_TAGGED(t504)) {
                                t505 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t504))(t500);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t504)((void *)&t505, t501.env, ccx502, NULL, t500);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t505);
                            goto gm_fdone;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 153, 27);
                    }
gm_lb48:;
                    {
                        void * t506 = F.l0;
                        gm_t88rcucg1b7uk t507 = gm_l47;
                        gm_tkaapcii86udk t508 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l41));
                        gm_f_place_of_ta8gcm8((void *)&gm_l89, (void *)NULL, cx, NULL, t506, &t508, t507);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t509 = (uint8_t)((((uint8_t *)&gm_l89))[16] != 0);
                    if (t509) {
                        gm_tgbk6guhht10s t510 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l89));
                        gm_l88 = t510;
                    } else {
                        gm_closure t511 = gm_l7;
                        gm_b16_8 t512;
                        GM_ST(void *, (uint8_t *)&t512, (void *)(gm_sbgke62lta4ku));
                        GM_ST(uintptr_t, (uint8_t *)&t512 + 8, (uintptr_t)(7));
                        gm_closure t513 = t511;
                        gm_node *ccx514 = t513.cx;
                        gm_node cn515; { gm_node *f = gm_find(cx, 587034433); if (f) { cn515 = *f; cn515.next = ccx514; ccx514 = &cn515; } }
                        void * t516 = t513.code;
                        gm_t08olq97rscn3 t517;
                        if (GM_PTR_TAGGED(t516)) {
                            t517 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t516))(t512);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t516)((void *)&t517, t513.env, ccx514, NULL, t512);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t517);
                        goto gm_fdone;
                    }
                    gm_tgbk6guhht10s t518 = gm_l88;
                    gm_l90 = t518;
                    uint32_t t519 = GM_LD(uint32_t, ((uint8_t *)&gm_l90));
                    gm_l48 = t519;
                    int64_t t520 = GM_LD(int64_t, (((uint8_t *)&gm_l90) + 8));
                    gm_l49 = t520;
                    gm_closure t521 = gm_l6;
                    uint64_t t522 = gm_l4;
                    uint32_t t523 = gm_l48;
                    int64_t t524 = gm_l49;
                    gm_closure t525 = t521;
                    gm_node *ccx526 = t525.cx;
                    gm_node cn527; { gm_node *f = gm_find(cx, 587034433); if (f) { cn527 = *f; cn527.next = ccx526; ccx526 = &cn527; } }
                    void * t528 = t525.code;
                    gm_b0_1 t529;
                    if (GM_PTR_TAGGED(t528)) {
                        ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t528))(t522, t523, t524);
                    } else {
                        t529 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t528)(t525.env, ccx526, NULL, t522, t523, t524);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb47:;
            }
            {
                {
                    uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t531 = (uint8_t)(t530 == ((uint8_t)5ULL));
                    if (!t531) {
                        goto gm_lb61;
                    }
                    {
                        memmove(((uint8_t *)&gm_l50), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 24));
                    gm_l51 = t532;
                    {
                        {
                            {
                                void * t533 = F.l0;
                                gm_t88rcucg1b7uk t534 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l92, t533, GM_CONV(gm_csguankko4lmhd, t534));
                            }
                            uint8_t t535 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                            uint8_t t536 = (uint8_t)(t535 == ((uint8_t)10ULL));
                            if (!t536) {
                                goto gm_lb63;
                            }
                            gm_t88rcucg1b7uk t537 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l92) + 8) + 4));
                            gm_l52 = t537;
                            uint64_t t538 = gm_l51;
                            uint8_t t539 = (t538 > ((uint64_t)0ULL));
                            if (t539) {
                                gm_l93 = ((uint8_t)1);
                            } else {
                                uint64_t t540 = GM_LD(uint64_t, ((((uint8_t *)&gm_l50) + 8) + 8));
                                uint8_t t541 = (t540 > ((uint64_t)0ULL));
                                gm_l93 = t541;
                            }
                            uint8_t t542 = gm_l93;
                            if (t542) {
                                {
                                    void * t543 = F.l0;
                                    gm_t88rcucg1b7uk t544 = gm_l52;
                                    gm_tkaapcii86udk t545 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l50));
                                    gm_f_place_of_ta8gcm8((void *)&gm_l95, (void *)NULL, cx, NULL, t543, &t545, t544);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t546 = (uint8_t)((((uint8_t *)&gm_l95))[16] != 0);
                                if (t546) {
                                    gm_tgbk6guhht10s t547 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l95));
                                    gm_l94 = t547;
                                } else {
                                    gm_closure t548 = gm_l7;
                                    gm_b16_8 t549;
                                    GM_ST(void *, (uint8_t *)&t549, (void *)(gm_ss496b65r9omj));
                                    GM_ST(uintptr_t, (uint8_t *)&t549 + 8, (uintptr_t)(5));
                                    gm_closure t550 = t548;
                                    gm_node *ccx551 = t550.cx;
                                    gm_node cn552; { gm_node *f = gm_find(cx, 587034433); if (f) { cn552 = *f; cn552.next = ccx551; ccx551 = &cn552; } }
                                    void * t553 = t550.code;
                                    gm_t08olq97rscn3 t554;
                                    if (GM_PTR_TAGGED(t553)) {
                                        t554 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t553))(t549);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t553)((void *)&t554, t550.env, ccx551, NULL, t549);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t554);
                                    goto gm_fdone;
                                }
                                gm_tgbk6guhht10s t555 = gm_l94;
                                gm_l96 = t555;
                                uint32_t t556 = GM_LD(uint32_t, ((uint8_t *)&gm_l96));
                                gm_l53 = t556;
                                int64_t t557 = GM_LD(int64_t, (((uint8_t *)&gm_l96) + 8));
                                gm_l54 = t557;
                                gm_closure t558 = gm_l6;
                                uint64_t t559 = gm_l4;
                                uint32_t t560 = gm_l53;
                                int64_t t561 = gm_l54;
                                gm_closure t562 = t558;
                                gm_node *ccx563 = t562.cx;
                                gm_node cn564; { gm_node *f = gm_find(cx, 587034433); if (f) { cn564 = *f; cn564.next = ccx563; ccx563 = &cn564; } }
                                void * t565 = t562.code;
                                gm_b0_1 t566;
                                if (GM_PTR_TAGGED(t565)) {
                                    ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t565))(t559, t560, t561);
                                } else {
                                    t566 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t565)(t562.env, ccx563, NULL, t559, t560, t561);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_closure t567 = gm_l5;
                            uint64_t t568 = gm_l4;
                            void * t569 = F.l0;
                            uint64_t t570 = GM_LD(uint64_t, (((uint8_t *)t569) + 496));
                            uint64_t r571; bool o572 = __builtin_add_overflow(t568, t570, &r571);
                            if (o572) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 170, 17);
                            uint64_t t573 = r571;
                            uint64_t t574 = gm_l51;
                            unsigned __int128 t575 = (unsigned __int128)t574;
                            void * t576 = F.l0;
                            uint64_t t577 = GM_LD(uint64_t, (((uint8_t *)t576) + 496));
                            gm_closure t578 = t567;
                            gm_node *ccx579 = t578.cx;
                            void * t580 = t578.code;
                            gm_b0_1 t581;
                            if (GM_PTR_TAGGED(t580)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t580))(t573, t575, t577);
                            } else {
                                t581 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t580)(t578.env, ccx579, NULL, t573, t575, t577);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&gm_l91, 0, sizeof gm_l91);
                                ((uint8_t *)&gm_l91)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l91 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb62;
                        }
gm_lb63:;
                        {
                            gm_closure t582 = gm_l7;
                            gm_b16_8 t583;
                            GM_ST(void *, (uint8_t *)&t583, (void *)(gm_ss496b65r9omj));
                            GM_ST(uintptr_t, (uint8_t *)&t583 + 8, (uintptr_t)(5));
                            gm_closure t584 = t582;
                            gm_node *ccx585 = t584.cx;
                            gm_node cn586; { gm_node *f = gm_find(cx, 587034433); if (f) { cn586 = *f; cn586.next = ccx585; ccx585 = &cn586; } }
                            void * t587 = t584.code;
                            gm_t08olq97rscn3 t588;
                            if (GM_PTR_TAGGED(t587)) {
                                t588 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t587))(t583);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t587)((void *)&t588, t584.env, ccx585, NULL, t583);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t588);
                            goto gm_fdone;
                        }
                        gm_l91 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb62:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l91), 40);
                    }
                    goto gm_lb1;
                }
gm_lb61:;
            }
            {
                {
                    uint8_t t589 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t590 = (uint8_t)(t589 == ((uint8_t)11ULL));
                    if (!t590) {
                        goto gm_lb64;
                    }
                    uint32_t t591 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l55 = t591;
                    {
                        void * t592 = F.l0;
                        gm_t88rcucg1b7uk t593 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l98, t592, GM_CONV(gm_csguankko4lmhd, t593));
                    }
                    {
                        {
                            uint8_t t594 = GM_LD(uint8_t, (((uint8_t *)&gm_l98) + 0));
                            uint8_t t595 = (uint8_t)(t594 == ((uint8_t)16ULL));
                            if (!t595) {
                                goto gm_lb66;
                            }
                            gm_l97 = ((uint8_t)0);
                            goto gm_lb65;
                        }
gm_lb66:;
                        {
                            uint8_t t596 = GM_LD(uint8_t, (((uint8_t *)&gm_l98) + 0));
                            uint8_t t597 = (uint8_t)(t596 == ((uint8_t)13ULL));
                            if (!t597) {
                                goto gm_lb67;
                            }
                            gm_l97 = ((uint8_t)0);
                            goto gm_lb65;
                        }
gm_lb67:;
                        {
                            gm_l97 = ((uint8_t)1);
                            goto gm_lb65;
                        }
gm_lb68:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 173, 16);
                    }
gm_lb65:;
                    uint8_t t598 = gm_l97;
                    if (t598) {
                        gm_closure t599 = gm_l7;
                        gm_b16_8 t600;
                        GM_ST(void *, (uint8_t *)&t600, (void *)(gm_seh5nimip6vkm));
                        GM_ST(uintptr_t, (uint8_t *)&t600 + 8, (uintptr_t)(14));
                        gm_closure t601 = t599;
                        gm_node *ccx602 = t601.cx;
                        gm_node cn603; { gm_node *f = gm_find(cx, 587034433); if (f) { cn603 = *f; cn603.next = ccx602; ccx602 = &cn603; } }
                        void * t604 = t601.code;
                        gm_t08olq97rscn3 t605;
                        if (GM_PTR_TAGGED(t604)) {
                            t605 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t604))(t600);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t604)((void *)&t605, t601.env, ccx602, NULL, t600);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t605);
                        goto gm_fdone;
                    }
                    void * t606 = F.l0;
                    uint8_t t607 = GM_LD(uint8_t, ((((uint8_t *)t606) + 432) + 4));
                    if (t607) {
                        void * t608 = F.l0;
                        uint32_t t609 = gm_l55;
                        int64_t t610 = gm_f_fn_cap_fdc4juu((void *)NULL, cx, NULL, t608, t609);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_closure t611 = gm_l6;
                    uint64_t t612 = gm_l4;
                    void * t613 = F.l0;
                    uint32_t t614 = gm_l55;
                    uint32_t t615 = gm_f_fn_addr_sym_97cceca((void *)NULL, cx, NULL, t613, t614);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t616 = F.l0;
                            uint32_t t617 = gm_l55;
                            uint8_t t618 = gm_f_is_plain_jfkjnot((void *)NULL, cx, NULL, t616, t617);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t618) {
                                goto gm_lb70;
                            }
                            void * t619 = F.l0;
                            gm_t88rcucg1b7uk t620 = F.l2;
                            uint8_t t621 = gm_f_ptr_type_plain_fl1avt6((void *)NULL, cx, NULL, t619, t620);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t622 = (uint8_t)!t621;
                            if (!t622) {
                                goto gm_lb70;
                            }
                            void * t623 = F.l0;
                            int64_t t624 = gm_f_fn_mark_vbegv26(t623);
                            gm_l99 = t624;
                            goto gm_lb69;
                        }
gm_lb70:;
                        gm_l99 = ((int64_t)0LL);
                    }
gm_lb69:;
                    int64_t t625 = gm_l99;
                    gm_closure t626 = t611;
                    gm_node *ccx627 = t626.cx;
                    gm_node cn628; { gm_node *f = gm_find(cx, 587034433); if (f) { cn628 = *f; cn628.next = ccx627; ccx627 = &cn628; } }
                    void * t629 = t626.code;
                    gm_b0_1 t630;
                    if (GM_PTR_TAGGED(t629)) {
                        ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t629))(t612, t615, t625);
                    } else {
                        t630 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t629)(t626.env, ccx627, NULL, t612, t615, t625);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    {
                        {
                            uint8_t t631 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t632 = (uint8_t)(t631 == ((uint8_t)12ULL));
                            if (!t632) {
                                goto gm_lb73;
                            }
                            goto gm_lb72;
                        }
gm_lb73:;
                        {
                            uint8_t t633 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t634 = (uint8_t)(t633 == ((uint8_t)13ULL));
                            if (!t634) {
                                goto gm_lb74;
                            }
                            goto gm_lb72;
                        }
gm_lb74:;
                        goto gm_lb71;
                    }
gm_lb72:;
                    {
                        gm_closure t635 = gm_l7;
                        gm_b16_8 t636;
                        GM_ST(void *, (uint8_t *)&t636, (void *)(gm_scfi9nfas054l));
                        GM_ST(uintptr_t, (uint8_t *)&t636 + 8, (uintptr_t)(16));
                        gm_closure t637 = t635;
                        gm_node *ccx638 = t637.cx;
                        gm_node cn639; { gm_node *f = gm_find(cx, 587034433); if (f) { cn639 = *f; cn639.next = ccx638; ccx638 = &cn639; } }
                        void * t640 = t637.code;
                        gm_t08olq97rscn3 t641;
                        if (GM_PTR_TAGGED(t640)) {
                            t641 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t640))(t636);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t640)((void *)&t641, t637.env, ccx638, NULL, t636);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t641);
                        goto gm_fdone;
                    }
                }
gm_lb71:;
                gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 113, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l57), 40);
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
__attribute__((aligned(4))) void gm_f_value_bytes_ejett7a_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, uint64_t a4) {
    struct gm_fr_value_bytes_ejett7a F;
    uint64_t gm_l4; /* off */
    gm_closure gm_l5; /* put */
    gm_closure gm_l6; /* point */
    gm_closure gm_l7; /* bad */
    gm_b16_8 gm_l8; /* offs */
    unsigned __int128 gm_l9; /* bits */
    double gm_l10; /* x */
    uint8_t gm_l11; /* x */
    void * gm_l12; /* x */
    gm_t88rcucg1b7uk gm_l13; /* inner */
    void * gm_l14; /* x */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    void * gm_l16; /* x */
    gm_t88rcucg1b7uk gm_l17; /* err */
    uint32_t gm_l18; /* k */
    void * gm_l19; /* payload */
    gm_tcmkompbl09il gm_l20; /* u */
    void * gm_l22; /* y */
    void * gm_l23; /* a */
    gm_t88rcucg1b7uk gm_l24; /* elem */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    gm_b16_8 gm_l29; /* elems */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* k */
    uint32_t gm_l34; /* id */
    gm_t88rcucg1b7uk gm_l36; /* u */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* k */
    gm_tkaapcii86udk gm_l41; /* pl */
    gm_t88rcucg1b7uk gm_l42; /* p */
    gm_t88rcucg1b7uk gm_l43; /* p */
    gm_t88rcucg1b7uk gm_l44; /* inner */
    gm_t88rcucg1b7uk gm_l45; /* p */
    gm_t88rcucg1b7uk gm_l46; /* p */
    gm_t88rcucg1b7uk gm_l47; /* pointee */
    uint32_t gm_l48; /* s */
    int64_t gm_l49; /* at */
    gm_tkaapcii86udk gm_l50; /* start */
    uint64_t gm_l51; /* len */
    gm_t88rcucg1b7uk gm_l52; /* elem */
    uint32_t gm_l53; /* s */
    int64_t gm_l54; /* at */
    uint32_t gm_l55; /* f */
    GM_STACK_CHECK(&F, 7293u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    F.l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l56;
    gm_tqgtd5gtgj65s gm_l57;
    gm_tqgtd5gtgj65s gm_l58;
    gm_tlehlk3mrhb8h gm_l59;
    unsigned __int128 gm_l60;
    gm_tqgtd5gtgj65s gm_l61;
    gm_tlehlk3mrhb8h gm_l62;
    gm_tqgtd5gtgj65s gm_l63;
    gm_tqgtd5gtgj65s gm_l64;
    gm_tlehlk3mrhb8h gm_l65;
    gm_tqgtd5gtgj65s gm_l66;
    gm_tqgtd5gtgj65s gm_l67;
    gm_tlehlk3mrhb8h gm_l68;
    gm_tqgtd5gtgj65s gm_l69;
    gm_t57euh612ligr gm_l70;
    __int128 gm_l71;
    gm_ta24rd13gupia gm_l72;
    gm_t88rcucg1b7uk gm_l73;
    gm_tqgtd5gtgj65s gm_l74;
    gm_tqgtd5gtgj65s gm_l75;
    gm_tlehlk3mrhb8h gm_l76;
    gm_thf8as07kj3uj gm_l77;
    gm_tqgtd5gtgj65s gm_l78;
    gm_thf8as07kj3uj gm_l79;
    gm_tqgtd5gtgj65s gm_l80;
    gm_tqgtd5gtgj65s gm_l81;
    gm_t3d480iurj7vi gm_l82;
    gm_thf8as07kj3uj gm_l83;
    gm_tqgtd5gtgj65s gm_l84;
    gm_tlehlk3mrhb8h gm_l85;
    gm_t88rcucg1b7uk gm_l86;
    gm_tlehlk3mrhb8h gm_l87;
    gm_tgbk6guhht10s gm_l88;
    gm_tcqqnfnaj40fd gm_l89;
    gm_tgbk6guhht10s gm_l90;
    gm_tqgtd5gtgj65s gm_l91;
    gm_tlehlk3mrhb8h gm_l92;
    uint8_t gm_l93;
    gm_tgbk6guhht10s gm_l94;
    gm_tcqqnfnaj40fd gm_l95;
    gm_tgbk6guhht10s gm_l96;
    uint8_t gm_l97;
    gm_tlehlk3mrhb8h gm_l98;
    int64_t gm_l99;
    {
        gm_closure t76 = ((gm_closure){(void *)gm_f_put_ead5c83, (void *)&F.h, cx});
        gm_l5 = t76;
        gm_closure t77 = ((gm_closure){(void *)gm_f_point_4rgt7id, (void *)&F.h, cx});
        gm_l6 = t77;
        gm_closure t78 = ((gm_closure){(void *)gm_f_bad_6j6g530, (void *)&F.h, cx});
        gm_l7 = t78;
        void * t79 = F.l0;
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 8));
        gm_t88rcucg1b7uk t81 = F.l2;
        gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l56, (void *)NULL, cx, NULL, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l56) + 16));
        gm_l8 = t82;
        {
            {
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)0ULL));
                    if (!t84) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t85 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                    gm_l9 = t85;
                    gm_closure t86 = gm_l5;
                    uint64_t t87 = gm_l4;
                    unsigned __int128 t88 = gm_l9;
                    void * t89 = F.l0;
                    gm_t88rcucg1b7uk t90 = F.l2;
                    uint64_t t91 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t89, t90);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t92 = t86;
                    gm_node *ccx93 = t92.cx;
                    void * t94 = t92.code;
                    gm_b0_1 t95;
                    if (GM_PTR_TAGGED(t94)) {
                        ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t94))(t87, t88, t91);
                    } else {
                        t95 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t94)(t92.env, ccx93, NULL, t87, t88, t91);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)1ULL));
                    if (!t97) {
                        goto gm_lb3;
                    }
                    double t98 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                    gm_l10 = t98;
                    {
                        void * t99 = F.l0;
                        gm_t88rcucg1b7uk t100 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l59, t99, GM_CONV(gm_csguankko4lmhd, t100));
                    }
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)3ULL));
                            if (!t102) {
                                goto gm_lb5;
                            }
                            uint16_t t103 = GM_LD(uint16_t, (((uint8_t *)&gm_l59) + 8));
                            uint8_t t104 = ((t103 == ((uint16_t)64ULL)));
                            if (!t104) {
                                goto gm_lb5;
                            }
                            gm_closure t105 = gm_l5;
                            uint64_t t106 = gm_l4;
                            double t107 = gm_l10;
                            uint64_t t108;
                            memset(&t108, 0, sizeof t108); memcpy(&t108, ((uint8_t *)&t107), sizeof t108 < 8 ? sizeof t108 : 8);
                            unsigned __int128 t109 = (unsigned __int128)t108;
                            gm_closure t110 = t105;
                            gm_node *ccx111 = t110.cx;
                            void * t112 = t110.code;
                            gm_b0_1 t113;
                            if (GM_PTR_TAGGED(t112)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t112))(t106, t109, ((uint64_t)8ULL));
                            } else {
                                t113 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t112)(t110.env, ccx111, NULL, t106, t109, ((uint64_t)8ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l58, 0, sizeof gm_l58);
                            ((uint8_t *)&gm_l58)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)3ULL));
                            if (!t115) {
                                goto gm_lb6;
                            }
                            uint16_t t116 = GM_LD(uint16_t, (((uint8_t *)&gm_l59) + 8));
                            uint8_t t117 = ((t116 == ((uint16_t)32ULL)));
                            if (!t117) {
                                goto gm_lb6;
                            }
                            gm_closure t118 = gm_l5;
                            uint64_t t119 = gm_l4;
                            double t120 = gm_l10;
                            float t121 = (float)((double)t120);
                            uint32_t t122;
                            memset(&t122, 0, sizeof t122); memcpy(&t122, ((uint8_t *)&t121), sizeof t122 < 4 ? sizeof t122 : 4);
                            unsigned __int128 t123 = (unsigned __int128)t122;
                            gm_closure t124 = t118;
                            gm_node *ccx125 = t124.cx;
                            void * t126 = t124.code;
                            gm_b0_1 t127;
                            if (GM_PTR_TAGGED(t126)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t126))(t119, t123, ((uint64_t)4ULL));
                            } else {
                                t127 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t126)(t124.env, ccx125, NULL, t119, t123, ((uint64_t)4ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l58, 0, sizeof gm_l58);
                            ((uint8_t *)&gm_l58)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb4;
                        }
gm_lb6:;
                        {
                            gm_closure t128 = gm_l7;
                            gm_b16_8 t129;
                            GM_ST(void *, (uint8_t *)&t129, (void *)(gm_s4cess8gum6i7));
                            GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(5));
                            gm_closure t130 = t128;
                            gm_node *ccx131 = t130.cx;
                            gm_node cn132; { gm_node *f = gm_find(cx, 587034433); if (f) { cn132 = *f; cn132.next = ccx131; ccx131 = &cn132; } }
                            void * t133 = t130.code;
                            gm_t08olq97rscn3 t134;
                            if (GM_PTR_TAGGED(t133)) {
                                t134 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t133))(t129);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t133)((void *)&t134, t130.env, ccx131, NULL, t129);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t134);
                            goto gm_fdone;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 115, 22);
                    }
gm_lb4:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l58), 40);
                    }
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t136 = (uint8_t)(t135 == ((uint8_t)2ULL));
                    if (!t136) {
                        goto gm_lb8;
                    }
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l11 = t137;
                    gm_closure t138 = gm_l5;
                    uint64_t t139 = gm_l4;
                    uint8_t t140 = gm_l11;
                    if (t140) {
                        gm_l60 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                    } else {
                        gm_l60 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    }
                    unsigned __int128 t141 = gm_l60;
                    gm_closure t142 = t138;
                    gm_node *ccx143 = t142.cx;
                    void * t144 = t142.code;
                    gm_b0_1 t145;
                    if (GM_PTR_TAGGED(t144)) {
                        ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t144))(t139, t141, ((uint64_t)1ULL));
                    } else {
                        t145 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t144)(t142.env, ccx143, NULL, t139, t141, ((uint64_t)1ULL));
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)6ULL));
                    if (!t147) {
                        goto gm_lb9;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)7ULL));
                    if (!t149) {
                        goto gm_lb10;
                    }
                    void * t150 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l12 = t150;
                    {
                        {
                            {
                                void * t151 = F.l0;
                                gm_t88rcucg1b7uk t152 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l62, t151, GM_CONV(gm_csguankko4lmhd, t152));
                            }
                            uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)13ULL));
                            if (!t154) {
                                goto gm_lb12;
                            }
                            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l62) + 8));
                            gm_l13 = t155;
                            {
                                void * t156 = F.l0;
                                void * t157 = gm_l12;
                                gm_t88rcucg1b7uk t158 = gm_l13;
                                void * t159 = F.l3;
                                uint64_t t160 = gm_l4;
                                gm_t6evimt84lndq t161 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t157));
                                gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l63, (void *)NULL, cx, NULL, t156, &t161, t158, t159, t160);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                            if (t162) {
                            } else {
                                gm_t08olq97rscn3 t163 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l63) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t163);
                                goto gm_fdone;
                            }
                            void * t164 = F.l0;
                            void * t165 = GM_LD(void *, (((uint8_t *)t164) + 8));
                            gm_t88rcucg1b7uk t166 = gm_l13;
                            uint8_t t167 = gm_f_is_nullable_pointer_nkie06s(t165, GM_CONV(gm_csguankko4lmhd, t166));
                            uint8_t t168 = (uint8_t)!t167;
                            if (t168) {
                                gm_closure t169 = gm_l5;
                                uint64_t t170 = gm_l4;
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t172, gm_srchibrqtpmsqd9, 125, 63);
                                uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t171) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r174; bool o175 = __builtin_add_overflow(t170, t173, &r174);
                                if (o175) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 125, 57);
                                uint64_t t176 = r174;
                                gm_closure t177 = t169;
                                gm_node *ccx178 = t177.cx;
                                void * t179 = t177.code;
                                gm_b0_1 t180;
                                if (GM_PTR_TAGGED(t179)) {
                                    ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t179))(t176, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                                } else {
                                    t180 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t179)(t177.env, ccx178, NULL, t176, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                memset(&gm_l61, 0, sizeof gm_l61);
                                ((uint8_t *)&gm_l61)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l61 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            gm_closure t181 = gm_l7;
                            gm_b16_8 t182;
                            GM_ST(void *, (uint8_t *)&t182, (void *)(gm_siutkqu8g5ud8));
                            GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(8));
                            gm_closure t183 = t181;
                            gm_node *ccx184 = t183.cx;
                            gm_node cn185; { gm_node *f = gm_find(cx, 587034433); if (f) { cn185 = *f; cn185.next = ccx184; ccx184 = &cn185; } }
                            void * t186 = t183.code;
                            gm_t08olq97rscn3 t187;
                            if (GM_PTR_TAGGED(t186)) {
                                t187 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t186))(t182);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t186)((void *)&t187, t183.env, ccx184, NULL, t182);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t187);
                            goto gm_fdone;
                        }
                        gm_l61 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb11:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l61), 40);
                    goto gm_lb1;
                }
gm_lb10:;
            }
            {
                {
                    uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t189 = (uint8_t)(t188 == ((uint8_t)8ULL));
                    if (!t189) {
                        goto gm_lb13;
                    }
                    void * t190 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l14 = t190;
                    {
                        {
                            {
                                void * t191 = F.l0;
                                gm_t88rcucg1b7uk t192 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l65, t191, GM_CONV(gm_csguankko4lmhd, t192));
                            }
                            uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                            uint8_t t194 = (uint8_t)(t193 == ((uint8_t)14ULL));
                            if (!t194) {
                                goto gm_lb15;
                            }
                            gm_t88rcucg1b7uk t195 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l65) + 8) + 4));
                            gm_l15 = t195;
                            {
                                void * t196 = F.l0;
                                void * t197 = gm_l14;
                                gm_t88rcucg1b7uk t198 = gm_l15;
                                void * t199 = F.l3;
                                uint64_t t200 = gm_l4;
                                void * t201 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t202, gm_srchibrqtpmsqd9, 129, 48);
                                uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)t201) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r204; bool o205 = __builtin_add_overflow(t200, t203, &r204);
                                if (o205) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 129, 42);
                                uint64_t t206 = r204;
                                gm_t6evimt84lndq t207 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t197));
                                gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l66, (void *)NULL, cx, NULL, t196, &t207, t198, t199, t206);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t208 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                            if (t208) {
                            } else {
                                gm_t08olq97rscn3 t209 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l66) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t209);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l64, 0, sizeof gm_l64);
                                ((uint8_t *)&gm_l64)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_closure t210 = gm_l7;
                            gm_b16_8 t211;
                            GM_ST(void *, (uint8_t *)&t211, (void *)(gm_spm7tm8a050b3));
                            GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(6));
                            gm_closure t212 = t210;
                            gm_node *ccx213 = t212.cx;
                            gm_node cn214; { gm_node *f = gm_find(cx, 587034433); if (f) { cn214 = *f; cn214.next = ccx213; ccx213 = &cn214; } }
                            void * t215 = t212.code;
                            gm_t08olq97rscn3 t216;
                            if (GM_PTR_TAGGED(t215)) {
                                t216 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t215))(t211);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t215)((void *)&t216, t212.env, ccx213, NULL, t211);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t216);
                            goto gm_fdone;
                        }
                        gm_l64 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb14:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l64), 40);
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)9ULL));
                    if (!t218) {
                        goto gm_lb16;
                    }
                    void * t219 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l16 = t219;
                    {
                        {
                            {
                                void * t220 = F.l0;
                                gm_t88rcucg1b7uk t221 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l68, t220, GM_CONV(gm_csguankko4lmhd, t221));
                            }
                            uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l68) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)14ULL));
                            if (!t223) {
                                goto gm_lb18;
                            }
                            gm_t88rcucg1b7uk t224 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l68) + 8));
                            gm_l17 = t224;
                            gm_closure t225 = gm_l5;
                            uint64_t t226 = gm_l4;
                            void * t227 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t228, gm_srchibrqtpmsqd9, 133, 23);
                            uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)t227) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint64_t r230; bool o231 = __builtin_add_overflow(t226, t229, &r230);
                            if (o231) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 133, 17);
                            uint64_t t232 = r230;
                            gm_closure t233 = t225;
                            gm_node *ccx234 = t233.cx;
                            void * t235 = t233.code;
                            gm_b0_1 t236;
                            if (GM_PTR_TAGGED(t235)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t235))(t232, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                            } else {
                                t236 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t235)(t233.env, ccx234, NULL, t232, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t237 = F.l0;
                                void * t238 = gm_l16;
                                gm_t88rcucg1b7uk t239 = gm_l17;
                                void * t240 = F.l3;
                                uint64_t t241 = gm_l4;
                                void * t242 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t243)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t243, gm_srchibrqtpmsqd9, 134, 49);
                                uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)t242) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r245; bool o246 = __builtin_add_overflow(t241, t244, &r245);
                                if (o246) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 134, 43);
                                uint64_t t247 = r245;
                                gm_t6evimt84lndq t248 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t238));
                                gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l69, (void *)NULL, cx, NULL, t237, &t248, t239, t240, t247);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t249 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                            if (t249) {
                            } else {
                                gm_t08olq97rscn3 t250 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l69) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t250);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l67, 0, sizeof gm_l67);
                                ((uint8_t *)&gm_l67)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l67 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            gm_closure t251 = gm_l7;
                            gm_b16_8 t252;
                            GM_ST(void *, (uint8_t *)&t252, (void *)(gm_spm7tm8a050b3));
                            GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(6));
                            gm_closure t253 = t251;
                            gm_node *ccx254 = t253.cx;
                            gm_node cn255; { gm_node *f = gm_find(cx, 587034433); if (f) { cn255 = *f; cn255.next = ccx254; ccx254 = &cn255; } }
                            void * t256 = t253.code;
                            gm_t08olq97rscn3 t257;
                            if (GM_PTR_TAGGED(t256)) {
                                t257 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t256))(t252);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t256)((void *)&t257, t253.env, ccx254, NULL, t252);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t257);
                            goto gm_fdone;
                        }
                        gm_l67 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb17:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l67), 40);
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)10ULL));
                    if (!t259) {
                        goto gm_lb19;
                    }
                    uint32_t t260 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l18 = t260;
                    void * t261 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                    gm_l19 = t261;
                    {
                        void * t262 = F.l0;
                        gm_t88rcucg1b7uk t263 = F.l2;
                        gm_f_union_of_rk4qb64((void *)&gm_l70, t262, GM_CONV(gm_csguankko4lmhd, t263));
                    }
                    uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l70))[24] != 0);
                    if (t264) {
                        memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l70), 24);
                    } else {
                        gm_closure t265 = gm_l7;
                        gm_b16_8 t266;
                        GM_ST(void *, (uint8_t *)&t266, (void *)(gm_smkijcjdhajsg));
                        GM_ST(uintptr_t, (uint8_t *)&t266 + 8, (uintptr_t)(4));
                        gm_closure t267 = t265;
                        gm_node *ccx268 = t267.cx;
                        gm_node cn269; { gm_node *f = gm_find(cx, 587034433); if (f) { cn269 = *f; cn269.next = ccx268; ccx268 = &cn269; } }
                        void * t270 = t267.code;
                        gm_t08olq97rscn3 t271;
                        if (GM_PTR_TAGGED(t270)) {
                            t271 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t270))(t266);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t270)((void *)&t271, t267.env, ccx268, NULL, t266);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t271);
                        goto gm_fdone;
                    }
                    {
                        void * t272 = GM_LD(void *, (((uint8_t *)&gm_l20) + 8));
                        uint64_t t273 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                        uint32_t t274 = gm_l18;
                        if ((uintptr_t)t274 >= (uintptr_t)(t273)) gm_trap_index((uintptr_t)t274, t273, gm_srchibrqtpmsqd9, 138, 18);
                        memmove(((uint8_t *)&F.l21), (((uint8_t *)t272) + (uintptr_t)t274 * 72), 72);
                    }
                    {
                        gm_closure t275 = gm_l5;
                        uint64_t t276 = gm_l4;
                        void * t277 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t278 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t278)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t278, gm_srchibrqtpmsqd9, 139, 23);
                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)t277) + (uintptr_t)((uint64_t)0ULL) * 8));
                        uint64_t r280; bool o281 = __builtin_add_overflow(t276, t279, &r280);
                        if (o281) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 139, 17);
                        uint64_t t282 = r280;
                        gm_tbil905j7kv47 t283 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l21) + 24));
                        gm_f_to_i128_o7ud1ue((void *)&gm_l72, &t283);
                        uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l72))[16] != 0);
                        if (t284) {
                            __int128 t285 = GM_LD(__int128, ((uint8_t *)&gm_l72));
                            gm_l71 = t285;
                        } else {
                            gm_l71 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                        }
                        __int128 t286 = gm_l71;
                        unsigned __int128 t287;
                        memset(&t287, 0, sizeof t287); memcpy(&t287, ((uint8_t *)&t286), sizeof t287 < 16 ? sizeof t287 : 16);
                        void * t288 = F.l0;
                        gm_t88rcucg1b7uk t289 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l20));
                        uint64_t t290 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t288, t289);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_closure t291 = t275;
                        gm_node *ccx292 = t291.cx;
                        void * t293 = t291.code;
                        gm_b0_1 t294;
                        if (GM_PTR_TAGGED(t293)) {
                            ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t293))(t282, t287, t290);
                        } else {
                            t294 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t293)(t291.env, ccx292, NULL, t282, t287, t290);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t295 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                            if (!t295) {
                                goto gm_lb21;
                            }
                            void * t296 = GM_LD(void *, ((uint8_t *)&gm_l19));
                            gm_l22 = t296;
                            {
                                void * t297 = F.l0;
                                void * t298 = gm_l22;
                                uint8_t t299 = (uint8_t)(((((uint8_t *)&F.l21) + 16))[4] != 0);
                                gm_t6evimt84lndq t300 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t298));
                                if (t299) {
                                    gm_t88rcucg1b7uk t301 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                                    gm_l73 = t301;
                                } else {
                                    gm_closure t302 = gm_l7;
                                    gm_b16_8 t303;
                                    GM_ST(void *, (uint8_t *)&t303, (void *)(gm_smkijcjdhajsg));
                                    GM_ST(uintptr_t, (uint8_t *)&t303 + 8, (uintptr_t)(4));
                                    gm_closure t304 = t302;
                                    gm_node *ccx305 = t304.cx;
                                    gm_node cn306; { gm_node *f = gm_find(cx, 587034433); if (f) { cn306 = *f; cn306.next = ccx305; ccx305 = &cn306; } }
                                    void * t307 = t304.code;
                                    gm_t08olq97rscn3 t308;
                                    if (GM_PTR_TAGGED(t307)) {
                                        t308 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t307))(t303);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t307)((void *)&t308, t304.env, ccx305, NULL, t303);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t308);
                                    goto gm_fdone;
                                }
                                gm_t88rcucg1b7uk t309 = gm_l73;
                                void * t310 = F.l3;
                                uint64_t t311 = gm_l4;
                                void * t312 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t313, gm_srchibrqtpmsqd9, 140, 96);
                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)t312) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r315; bool o316 = __builtin_add_overflow(t311, t314, &r315);
                                if (o316) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 140, 90);
                                uint64_t t317 = r315;
                                gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l74, (void *)NULL, cx, NULL, t297, &t300, t309, t310, t317);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t318 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                            if (t318) {
                            } else {
                                gm_t08olq97rscn3 t319 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l74) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t319);
                                goto gm_fdone;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)3ULL));
                    if (!t321) {
                        goto gm_lb22;
                    }
                    void * t322 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l23 = t322;
                    {
                        void * t323 = F.l0;
                        gm_t88rcucg1b7uk t324 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l76, t323, GM_CONV(gm_csguankko4lmhd, t324));
                    }
                    {
                        {
                            uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t326 = (uint8_t)(t325 == ((uint8_t)11ULL));
                            if (!t326) {
                                goto gm_lb24;
                            }
                            gm_t88rcucg1b7uk t327 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l76) + 8) + 8));
                            gm_l24 = t327;
                            void * t328 = gm_l23;
                            gm_b16_8 t329 = GM_LD(gm_b16_8, ((uint8_t *)t328));
                            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                            gm_l25 = t330;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t332 = gm_l26;
                                    uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t334 = (t332 < t333);
                                    if (!t334) {
                                        goto gm_lb25;
                                    }
                                    {
                                        {
                                            uint64_t t335 = gm_l26;
                                            void * t336 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint64_t t338 = gm_l26;
                                            gm_t6evimt84lndq t339 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t336) + (uintptr_t)t338 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l77 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l77 + 0), t335);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l77 + 16), t339);
                                        }
                                        {
                                            {
                                                uint64_t t340 = GM_LD(uint64_t, ((uint8_t *)&gm_l77));
                                                gm_l27 = t340;
                                                {
                                                    memmove(((uint8_t *)&F.l28), (((uint8_t *)&gm_l77) + 16), 48);
                                                }
                                                {
                                                    void * t341 = F.l0;
                                                    gm_t88rcucg1b7uk t342 = gm_l24;
                                                    void * t343 = F.l3;
                                                    uint64_t t344 = gm_l4;
                                                    uint64_t t345 = gm_l27;
                                                    gm_t6evimt84lndq t346 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l28));
                                                    uint64_t t347 = (uint64_t)t345;
                                                    void * t348 = F.l0;
                                                    gm_t88rcucg1b7uk t349 = gm_l24;
                                                    uint64_t t350 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t348, t349);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll331;
                                                    }
                                                    uint64_t r351; bool o352 = __builtin_mul_overflow(t347, t350, &r351);
                                                    if (o352) gm_trap("integer overflow in `*`", gm_srchibrqtpmsqd9, 143, 104);
                                                    uint64_t t353 = r351;
                                                    uint64_t r354; bool o355 = __builtin_add_overflow(t344, t353, &r354);
                                                    if (o355) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 143, 98);
                                                    uint64_t t356 = r354;
                                                    gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l78, (void *)NULL, cx, NULL, t341, &t346, t342, t343, t356);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll331;
                                                    }
                                                }
                                                uint8_t t357 = (uint8_t)!((((uint8_t *)&gm_l78))[0] != 0);
                                                if (t357) {
                                                } else {
                                                    gm_t08olq97rscn3 t358 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l78) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t358);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 143, 35);
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    uint64_t t359 = gm_l26;
                                    uint64_t t360 = (uint64_t)((uint64_t)t359 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t360;
                                }
                            }
                            goto gm_ls361;
gm_ll331:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb27; }
                            }
                            goto gm_lad;
gm_ls361:;
gm_lb25:;
                            memset(&gm_l75, 0, sizeof gm_l75);
                            ((uint8_t *)&gm_l75)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l75 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t363 = (uint8_t)(t362 == ((uint8_t)12ULL));
                            if (!t363) {
                                goto gm_lb30;
                            }
                            gm_b16_8 t364 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l76) + 8));
                            gm_l29 = t364;
                            void * t365 = gm_l23;
                            gm_b16_8 t366 = GM_LD(gm_b16_8, ((uint8_t *)t365));
                            gm_b16_8 t367 = GM_LD(gm_b16_8, ((uint8_t *)&t366));
                            gm_l30 = t367;
                            gm_l31 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t369 = gm_l31;
                                    uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint8_t t371 = (t369 < t370);
                                    if (!t371) {
                                        goto gm_lb31;
                                    }
                                    {
                                        {
                                            uint64_t t372 = gm_l31;
                                            void * t373 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            uint64_t t375 = gm_l31;
                                            gm_t6evimt84lndq t376 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t373) + (uintptr_t)t375 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l79 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l79 + 0), t372);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l79 + 16), t376);
                                        }
                                        {
                                            {
                                                uint64_t t377 = GM_LD(uint64_t, ((uint8_t *)&gm_l79));
                                                gm_l32 = t377;
                                                {
                                                    memmove(((uint8_t *)&F.l33), (((uint8_t *)&gm_l79) + 16), 48);
                                                }
                                                {
                                                    void * t378 = F.l0;
                                                    void * t379 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                    uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint64_t t381 = gm_l32;
                                                    if ((uintptr_t)t381 >= (uintptr_t)(t380)) gm_trap_index((uintptr_t)t381, t380, gm_srchibrqtpmsqd9, 144, 87);
                                                    gm_t88rcucg1b7uk t382 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t379) + (uintptr_t)t381 * 4));
                                                    void * t383 = F.l3;
                                                    uint64_t t384 = gm_l4;
                                                    void * t385 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                    uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint64_t t387 = gm_l32;
                                                    if ((uintptr_t)t387 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t387, t386, gm_srchibrqtpmsqd9, 144, 106);
                                                    uint64_t t388 = GM_LD(uint64_t, (((uint8_t *)t385) + (uintptr_t)t387 * 8));
                                                    uint64_t r389; bool o390 = __builtin_add_overflow(t384, t388, &r389);
                                                    if (o390) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 144, 100);
                                                    uint64_t t391 = r389;
                                                    gm_t6evimt84lndq t392 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l33));
                                                    gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l80, (void *)NULL, cx, NULL, t378, &t392, t382, t383, t391);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll368;
                                                    }
                                                }
                                                uint8_t t393 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
                                                if (t393) {
                                                } else {
                                                    gm_t08olq97rscn3 t394 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l80) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t394);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb34;
                                            }
gm_lb35:;
                                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 144, 33);
                                        }
gm_lb34:;
                                    }
gm_lb33:;
                                    uint64_t t395 = gm_l31;
                                    uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                    gm_l31 = t396;
                                }
                            }
                            goto gm_ls397;
gm_ll368:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb31; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                            }
                            goto gm_lad;
gm_ls397:;
gm_lb31:;
                            memset(&gm_l75, 0, sizeof gm_l75);
                            ((uint8_t *)&gm_l75)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l75 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb23;
                        }
gm_lb30:;
                        {
                            uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t399 = (uint8_t)(t398 == ((uint8_t)17ULL));
                            if (!t399) {
                                goto gm_lb36;
                            }
                            uint32_t t400 = GM_LD(uint32_t, (((uint8_t *)&gm_l76) + 8));
                            gm_l34 = t400;
                            {
                                {
                                    {
                                        void * t401 = F.l0;
                                        void * t402 = GM_LD(void *, (((uint8_t *)t401) + 8));
                                        void * t403 = GM_LD(void *, (((uint8_t *)t402) + 1200));
                                        uint64_t t404 = GM_LD(uint64_t, ((((uint8_t *)t402) + 1200) + 8));
                                        uint32_t t405 = gm_l34;
                                        if ((uintptr_t)t405 >= (uintptr_t)(t404)) gm_trap_index((uintptr_t)t405, t404, gm_srchibrqtpmsqd9, 146, 32);
                                        uint8_t t406 = GM_LD(uint8_t, (((((uint8_t *)t403) + (uintptr_t)t405 * 208) + 24) + 0));
                                        uint8_t t407 = (uint8_t)(t406 == ((uint8_t)0ULL));
                                        if (!t407) {
                                            goto gm_lb38;
                                        }
                                        memmove(((uint8_t *)&F.l35), (((((uint8_t *)t403) + (uintptr_t)t405 * 208) + 24) + 8), 48);
                                    }
                                    {
                                        {
                                            uint8_t t408 = (uint8_t)(((((uint8_t *)&F.l35) + 40))[4] != 0);
                                            if (!t408) {
                                                goto gm_lb40;
                                            }
                                            gm_t88rcucg1b7uk t409 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l35) + 40));
                                            gm_l36 = t409;
                                            {
                                                void * t410 = F.l0;
                                                void * t411 = F.l0;
                                                gm_t88rcucg1b7uk t412 = F.l2;
                                                gm_t6evimt84lndq t413 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                                gm_f_bits_of_jialgfq_s8bq5vr((void *)&gm_l82, (void *)NULL, cx, NULL, t411, &t413, t412);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t414 = (uint8_t)!((((uint8_t *)&gm_l82))[0] != 0);
                                                if (t414) {
                                                } else {
                                                    gm_t08olq97rscn3 t415 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l82) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t415);
                                                    goto gm_fdone;
                                                }
                                                unsigned __int128 t416 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l82) + 16));
                                                gm_t88rcucg1b7uk t417 = gm_l36;
                                                void * t418 = F.l3;
                                                uint64_t t419 = gm_l4;
                                                gm_t6evimt84lndq t420;
                                                GM_ST(uint8_t, (uint8_t *)&t420 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t420 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t420 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 8, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 32, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 40, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t420 + 0), ((uint8_t)0ULL));
                                                GM_ST(unsigned __int128, ((uint8_t *)&t420 + 16), t416);
                                                gm_f_value_bytes_ejett7a_s8bq5vr((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t410, &t420, t417, t418, t419);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_fdone;
                                            }
                                        }
gm_lb40:;
                                    }
gm_lb39:;
                                    void * t421 = gm_l23;
                                    gm_b16_8 t422 = GM_LD(gm_b16_8, ((uint8_t *)t421));
                                    gm_b16_8 t423 = GM_LD(gm_b16_8, ((uint8_t *)&t422));
                                    gm_l37 = t423;
                                    gm_l38 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t425 = gm_l38;
                                            uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint8_t t427 = (t425 < t426);
                                            if (!t427) {
                                                goto gm_lb41;
                                            }
                                            {
                                                {
                                                    uint64_t t428 = gm_l38;
                                                    void * t429 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                    uint64_t t430 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                    uint64_t t431 = gm_l38;
                                                    gm_t6evimt84lndq t432 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t429) + (uintptr_t)t431 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l83 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l83 + 0), t428);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l83 + 16), t432);
                                                }
                                                {
                                                    {
                                                        uint64_t t433 = GM_LD(uint64_t, ((uint8_t *)&gm_l83));
                                                        gm_l39 = t433;
                                                        {
                                                            memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l83) + 16), 48);
                                                        }
                                                        {
                                                            void * t434 = F.l0;
                                                            void * t435 = GM_LD(void *, ((uint8_t *)&F.l35));
                                                            uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                                            uint64_t t437 = gm_l39;
                                                            if ((uintptr_t)t437 >= (uintptr_t)(t436)) gm_trap_index((uintptr_t)t437, t436, gm_srchibrqtpmsqd9, 148, 71);
                                                            gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t435) + (uintptr_t)t437 * 40) + 16));
                                                            void * t439 = F.l3;
                                                            uint64_t t440 = gm_l4;
                                                            void * t441 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                            uint64_t t443 = gm_l39;
                                                            if ((uintptr_t)t443 >= (uintptr_t)(t442)) gm_trap_index((uintptr_t)t443, t442, gm_srchibrqtpmsqd9, 148, 98);
                                                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)t441) + (uintptr_t)t443 * 8));
                                                            uint64_t r445; bool o446 = __builtin_add_overflow(t440, t444, &r445);
                                                            if (o446) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 148, 92);
                                                            uint64_t t447 = r445;
                                                            gm_t6evimt84lndq t448 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l40));
                                                            gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l84, (void *)NULL, cx, NULL, t434, &t448, t438, t439, t447);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll424;
                                                            }
                                                        }
                                                        uint8_t t449 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                                                        if (t449) {
                                                        } else {
                                                            gm_t08olq97rscn3 t450 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l84) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t450);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb44;
                                                    }
gm_lb45:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 148, 17);
                                                }
gm_lb44:;
                                            }
gm_lb43:;
                                            uint64_t t451 = gm_l38;
                                            uint64_t t452 = (uint64_t)((uint64_t)t451 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t452;
                                        }
                                    }
                                    goto gm_ls453;
gm_ll424:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb41; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb43; }
                                    }
                                    goto gm_lad;
gm_ls453:;
gm_lb41:;
                                    {
                                        memset(&gm_l81, 0, sizeof gm_l81);
                                        ((uint8_t *)&gm_l81)[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                                    }
                                    goto gm_lb37;
                                }
gm_lb38:;
                                {
                                    gm_closure t454 = gm_l7;
                                    gm_b16_8 t455;
                                    GM_ST(void *, (uint8_t *)&t455, (void *)(gm_s5qkai093c1q0));
                                    GM_ST(uintptr_t, (uint8_t *)&t455 + 8, (uintptr_t)(5));
                                    gm_closure t456 = t454;
                                    gm_node *ccx457 = t456.cx;
                                    gm_node cn458; { gm_node *f = gm_find(cx, 587034433); if (f) { cn458 = *f; cn458.next = ccx457; ccx457 = &cn458; } }
                                    void * t459 = t456.code;
                                    gm_t08olq97rscn3 t460;
                                    if (GM_PTR_TAGGED(t459)) {
                                        t460 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t459))(t455);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t459)((void *)&t460, t456.env, ccx457, NULL, t455);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t460);
                                    goto gm_fdone;
                                }
                                gm_l81 = GM_ZERO(gm_tqgtd5gtgj65s);
                            }
gm_lb37:;
                            memmove(((uint8_t *)&gm_l75), ((uint8_t *)&gm_l81), 40);
                            goto gm_lb23;
                        }
gm_lb36:;
                        {
                            gm_closure t461 = gm_l7;
                            gm_b16_8 t462;
                            GM_ST(void *, (uint8_t *)&t462, (void *)(gm_s5qkai093c1q0));
                            GM_ST(uintptr_t, (uint8_t *)&t462 + 8, (uintptr_t)(5));
                            gm_closure t463 = t461;
                            gm_node *ccx464 = t463.cx;
                            gm_node cn465; { gm_node *f = gm_find(cx, 587034433); if (f) { cn465 = *f; cn465.next = ccx464; ccx464 = &cn465; } }
                            void * t466 = t463.code;
                            gm_t08olq97rscn3 t467;
                            if (GM_PTR_TAGGED(t466)) {
                                t467 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t466))(t462);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t466)((void *)&t467, t463.env, ccx464, NULL, t462);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t467);
                            goto gm_fdone;
                        }
gm_lb46:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 142, 20);
                    }
gm_lb23:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l75), 40);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t468 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t469 = (uint8_t)(t468 == ((uint8_t)4ULL));
                    if (!t469) {
                        goto gm_lb47;
                    }
                    {
                        memmove(((uint8_t *)&gm_l41), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    {
                        void * t470 = F.l0;
                        gm_t88rcucg1b7uk t471 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l85, t470, GM_CONV(gm_csguankko4lmhd, t471));
                    }
                    {
                        {
                            {
                                {
                                    uint8_t t472 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                                    uint8_t t473 = (uint8_t)(t472 == ((uint8_t)8ULL));
                                    if (!t473) {
                                        goto gm_lb51;
                                    }
                                    gm_t88rcucg1b7uk t474 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l85) + 8) + 4));
                                    gm_l42 = t474;
                                    goto gm_lb50;
                                }
gm_lb51:;
                                {
                                    uint8_t t475 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                                    uint8_t t476 = (uint8_t)(t475 == ((uint8_t)9ULL));
                                    if (!t476) {
                                        goto gm_lb52;
                                    }
                                    gm_t88rcucg1b7uk t477 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l85) + 8) + 4));
                                    gm_l42 = t477;
                                    goto gm_lb50;
                                }
gm_lb52:;
                                goto gm_lb49;
                            }
gm_lb50:;
                            gm_t88rcucg1b7uk t478 = gm_l42;
                            gm_l47 = t478;
                            goto gm_lb48;
                        }
gm_lb49:;
                        {
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                            uint8_t t480 = (uint8_t)(t479 == ((uint8_t)13ULL));
                            if (!t480) {
                                goto gm_lb53;
                            }
                            gm_t88rcucg1b7uk t481 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l85) + 8));
                            gm_l44 = t481;
                            void * t482 = F.l0;
                            gm_t88rcucg1b7uk t483 = gm_l44;
                            gm_f_kind_of_3jjrs0s((void *)&gm_l87, t482, GM_CONV(gm_csguankko4lmhd, t483));
                            {
                                {
                                    {
                                        {
                                            uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                                            uint8_t t485 = (uint8_t)(t484 == ((uint8_t)8ULL));
                                            if (!t485) {
                                                goto gm_lb57;
                                            }
                                            gm_t88rcucg1b7uk t486 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l87) + 8) + 4));
                                            gm_l45 = t486;
                                            goto gm_lb56;
                                        }
gm_lb57:;
                                        {
                                            uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)9ULL));
                                            if (!t488) {
                                                goto gm_lb58;
                                            }
                                            gm_t88rcucg1b7uk t489 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l87) + 8) + 4));
                                            gm_l45 = t489;
                                            goto gm_lb56;
                                        }
gm_lb58:;
                                        goto gm_lb55;
                                    }
gm_lb56:;
                                    gm_t88rcucg1b7uk t490 = gm_l45;
                                    gm_l86 = t490;
                                    goto gm_lb54;
                                }
gm_lb55:;
                                {
                                    gm_closure t491 = gm_l7;
                                    gm_b16_8 t492;
                                    GM_ST(void *, (uint8_t *)&t492, (void *)(gm_sbgke62lta4ku));
                                    GM_ST(uintptr_t, (uint8_t *)&t492 + 8, (uintptr_t)(7));
                                    gm_closure t493 = t491;
                                    gm_node *ccx494 = t493.cx;
                                    gm_node cn495; { gm_node *f = gm_find(cx, 587034433); if (f) { cn495 = *f; cn495.next = ccx494; ccx494 = &cn495; } }
                                    void * t496 = t493.code;
                                    gm_t08olq97rscn3 t497;
                                    if (GM_PTR_TAGGED(t496)) {
                                        t497 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t496))(t492);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t496)((void *)&t497, t493.env, ccx494, NULL, t492);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t497);
                                    goto gm_fdone;
                                }
gm_lb59:;
                                gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 155, 37);
                            }
gm_lb54:;
                            gm_t88rcucg1b7uk t498 = gm_l86;
                            gm_l47 = t498;
                            goto gm_lb48;
                        }
gm_lb53:;
                        {
                            gm_closure t499 = gm_l7;
                            gm_b16_8 t500;
                            GM_ST(void *, (uint8_t *)&t500, (void *)(gm_sbgke62lta4ku));
                            GM_ST(uintptr_t, (uint8_t *)&t500 + 8, (uintptr_t)(7));
                            gm_closure t501 = t499;
                            gm_node *ccx502 = t501.cx;
                            gm_node cn503; { gm_node *f = gm_find(cx, 587034433); if (f) { cn503 = *f; cn503.next = ccx502; ccx502 = &cn503; } }
                            void * t504 = t501.code;
                            gm_t08olq97rscn3 t505;
                            if (GM_PTR_TAGGED(t504)) {
                                t505 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t504))(t500);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t504)((void *)&t505, t501.env, ccx502, NULL, t500);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t505);
                            goto gm_fdone;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 153, 27);
                    }
gm_lb48:;
                    {
                        void * t506 = F.l0;
                        gm_t88rcucg1b7uk t507 = gm_l47;
                        gm_tkaapcii86udk t508 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l41));
                        gm_f_place_of_ta8gcm8_s8bq5vr((void *)&gm_l89, (void *)NULL, cx, NULL, t506, &t508, t507);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t509 = (uint8_t)((((uint8_t *)&gm_l89))[16] != 0);
                    if (t509) {
                        gm_tgbk6guhht10s t510 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l89));
                        gm_l88 = t510;
                    } else {
                        gm_closure t511 = gm_l7;
                        gm_b16_8 t512;
                        GM_ST(void *, (uint8_t *)&t512, (void *)(gm_sbgke62lta4ku));
                        GM_ST(uintptr_t, (uint8_t *)&t512 + 8, (uintptr_t)(7));
                        gm_closure t513 = t511;
                        gm_node *ccx514 = t513.cx;
                        gm_node cn515; { gm_node *f = gm_find(cx, 587034433); if (f) { cn515 = *f; cn515.next = ccx514; ccx514 = &cn515; } }
                        void * t516 = t513.code;
                        gm_t08olq97rscn3 t517;
                        if (GM_PTR_TAGGED(t516)) {
                            t517 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t516))(t512);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t516)((void *)&t517, t513.env, ccx514, NULL, t512);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t517);
                        goto gm_fdone;
                    }
                    gm_tgbk6guhht10s t518 = gm_l88;
                    gm_l90 = t518;
                    uint32_t t519 = GM_LD(uint32_t, ((uint8_t *)&gm_l90));
                    gm_l48 = t519;
                    int64_t t520 = GM_LD(int64_t, (((uint8_t *)&gm_l90) + 8));
                    gm_l49 = t520;
                    gm_closure t521 = gm_l6;
                    uint64_t t522 = gm_l4;
                    uint32_t t523 = gm_l48;
                    int64_t t524 = gm_l49;
                    gm_closure t525 = t521;
                    gm_node *ccx526 = t525.cx;
                    gm_node cn527; { gm_node *f = gm_find(cx, 587034433); if (f) { cn527 = *f; cn527.next = ccx526; ccx526 = &cn527; } }
                    void * t528 = t525.code;
                    gm_b0_1 t529;
                    if (GM_PTR_TAGGED(t528)) {
                        ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t528))(t522, t523, t524);
                    } else {
                        t529 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t528)(t525.env, ccx526, NULL, t522, t523, t524);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb47:;
            }
            {
                {
                    uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t531 = (uint8_t)(t530 == ((uint8_t)5ULL));
                    if (!t531) {
                        goto gm_lb61;
                    }
                    {
                        memmove(((uint8_t *)&gm_l50), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 24));
                    gm_l51 = t532;
                    {
                        {
                            {
                                void * t533 = F.l0;
                                gm_t88rcucg1b7uk t534 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l92, t533, GM_CONV(gm_csguankko4lmhd, t534));
                            }
                            uint8_t t535 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                            uint8_t t536 = (uint8_t)(t535 == ((uint8_t)10ULL));
                            if (!t536) {
                                goto gm_lb63;
                            }
                            gm_t88rcucg1b7uk t537 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l92) + 8) + 4));
                            gm_l52 = t537;
                            uint64_t t538 = gm_l51;
                            uint8_t t539 = (t538 > ((uint64_t)0ULL));
                            if (t539) {
                                gm_l93 = ((uint8_t)1);
                            } else {
                                uint64_t t540 = GM_LD(uint64_t, ((((uint8_t *)&gm_l50) + 8) + 8));
                                uint8_t t541 = (t540 > ((uint64_t)0ULL));
                                gm_l93 = t541;
                            }
                            uint8_t t542 = gm_l93;
                            if (t542) {
                                {
                                    void * t543 = F.l0;
                                    gm_t88rcucg1b7uk t544 = gm_l52;
                                    gm_tkaapcii86udk t545 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l50));
                                    gm_f_place_of_ta8gcm8_s8bq5vr((void *)&gm_l95, (void *)NULL, cx, NULL, t543, &t545, t544);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t546 = (uint8_t)((((uint8_t *)&gm_l95))[16] != 0);
                                if (t546) {
                                    gm_tgbk6guhht10s t547 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l95));
                                    gm_l94 = t547;
                                } else {
                                    gm_closure t548 = gm_l7;
                                    gm_b16_8 t549;
                                    GM_ST(void *, (uint8_t *)&t549, (void *)(gm_ss496b65r9omj));
                                    GM_ST(uintptr_t, (uint8_t *)&t549 + 8, (uintptr_t)(5));
                                    gm_closure t550 = t548;
                                    gm_node *ccx551 = t550.cx;
                                    gm_node cn552; { gm_node *f = gm_find(cx, 587034433); if (f) { cn552 = *f; cn552.next = ccx551; ccx551 = &cn552; } }
                                    void * t553 = t550.code;
                                    gm_t08olq97rscn3 t554;
                                    if (GM_PTR_TAGGED(t553)) {
                                        t554 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t553))(t549);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t553)((void *)&t554, t550.env, ccx551, NULL, t549);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t554);
                                    goto gm_fdone;
                                }
                                gm_tgbk6guhht10s t555 = gm_l94;
                                gm_l96 = t555;
                                uint32_t t556 = GM_LD(uint32_t, ((uint8_t *)&gm_l96));
                                gm_l53 = t556;
                                int64_t t557 = GM_LD(int64_t, (((uint8_t *)&gm_l96) + 8));
                                gm_l54 = t557;
                                gm_closure t558 = gm_l6;
                                uint64_t t559 = gm_l4;
                                uint32_t t560 = gm_l53;
                                int64_t t561 = gm_l54;
                                gm_closure t562 = t558;
                                gm_node *ccx563 = t562.cx;
                                gm_node cn564; { gm_node *f = gm_find(cx, 587034433); if (f) { cn564 = *f; cn564.next = ccx563; ccx563 = &cn564; } }
                                void * t565 = t562.code;
                                gm_b0_1 t566;
                                if (GM_PTR_TAGGED(t565)) {
                                    ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t565))(t559, t560, t561);
                                } else {
                                    t566 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t565)(t562.env, ccx563, NULL, t559, t560, t561);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_closure t567 = gm_l5;
                            uint64_t t568 = gm_l4;
                            void * t569 = F.l0;
                            uint64_t t570 = GM_LD(uint64_t, (((uint8_t *)t569) + 496));
                            uint64_t r571; bool o572 = __builtin_add_overflow(t568, t570, &r571);
                            if (o572) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 170, 17);
                            uint64_t t573 = r571;
                            uint64_t t574 = gm_l51;
                            unsigned __int128 t575 = (unsigned __int128)t574;
                            void * t576 = F.l0;
                            uint64_t t577 = GM_LD(uint64_t, (((uint8_t *)t576) + 496));
                            gm_closure t578 = t567;
                            gm_node *ccx579 = t578.cx;
                            void * t580 = t578.code;
                            gm_b0_1 t581;
                            if (GM_PTR_TAGGED(t580)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t580))(t573, t575, t577);
                            } else {
                                t581 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t580)(t578.env, ccx579, NULL, t573, t575, t577);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&gm_l91, 0, sizeof gm_l91);
                                ((uint8_t *)&gm_l91)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l91 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb62;
                        }
gm_lb63:;
                        {
                            gm_closure t582 = gm_l7;
                            gm_b16_8 t583;
                            GM_ST(void *, (uint8_t *)&t583, (void *)(gm_ss496b65r9omj));
                            GM_ST(uintptr_t, (uint8_t *)&t583 + 8, (uintptr_t)(5));
                            gm_closure t584 = t582;
                            gm_node *ccx585 = t584.cx;
                            gm_node cn586; { gm_node *f = gm_find(cx, 587034433); if (f) { cn586 = *f; cn586.next = ccx585; ccx585 = &cn586; } }
                            void * t587 = t584.code;
                            gm_t08olq97rscn3 t588;
                            if (GM_PTR_TAGGED(t587)) {
                                t588 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t587))(t583);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t587)((void *)&t588, t584.env, ccx585, NULL, t583);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t588);
                            goto gm_fdone;
                        }
                        gm_l91 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb62:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l91), 40);
                    }
                    goto gm_lb1;
                }
gm_lb61:;
            }
            {
                {
                    uint8_t t589 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t590 = (uint8_t)(t589 == ((uint8_t)11ULL));
                    if (!t590) {
                        goto gm_lb64;
                    }
                    uint32_t t591 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l55 = t591;
                    {
                        void * t592 = F.l0;
                        gm_t88rcucg1b7uk t593 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l98, t592, GM_CONV(gm_csguankko4lmhd, t593));
                    }
                    {
                        {
                            uint8_t t594 = GM_LD(uint8_t, (((uint8_t *)&gm_l98) + 0));
                            uint8_t t595 = (uint8_t)(t594 == ((uint8_t)16ULL));
                            if (!t595) {
                                goto gm_lb66;
                            }
                            gm_l97 = ((uint8_t)0);
                            goto gm_lb65;
                        }
gm_lb66:;
                        {
                            uint8_t t596 = GM_LD(uint8_t, (((uint8_t *)&gm_l98) + 0));
                            uint8_t t597 = (uint8_t)(t596 == ((uint8_t)13ULL));
                            if (!t597) {
                                goto gm_lb67;
                            }
                            gm_l97 = ((uint8_t)0);
                            goto gm_lb65;
                        }
gm_lb67:;
                        {
                            gm_l97 = ((uint8_t)1);
                            goto gm_lb65;
                        }
gm_lb68:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 173, 16);
                    }
gm_lb65:;
                    uint8_t t598 = gm_l97;
                    if (t598) {
                        gm_closure t599 = gm_l7;
                        gm_b16_8 t600;
                        GM_ST(void *, (uint8_t *)&t600, (void *)(gm_seh5nimip6vkm));
                        GM_ST(uintptr_t, (uint8_t *)&t600 + 8, (uintptr_t)(14));
                        gm_closure t601 = t599;
                        gm_node *ccx602 = t601.cx;
                        gm_node cn603; { gm_node *f = gm_find(cx, 587034433); if (f) { cn603 = *f; cn603.next = ccx602; ccx602 = &cn603; } }
                        void * t604 = t601.code;
                        gm_t08olq97rscn3 t605;
                        if (GM_PTR_TAGGED(t604)) {
                            t605 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t604))(t600);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t604)((void *)&t605, t601.env, ccx602, NULL, t600);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t605);
                        goto gm_fdone;
                    }
                    void * t606 = F.l0;
                    uint8_t t607 = GM_LD(uint8_t, ((((uint8_t *)t606) + 432) + 4));
                    if (t607) {
                        void * t608 = F.l0;
                        uint32_t t609 = gm_l55;
                        int64_t t610 = gm_f_fn_cap_fdc4juu_s8bq5vr((void *)NULL, cx, NULL, t608, t609);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_closure t611 = gm_l6;
                    uint64_t t612 = gm_l4;
                    void * t613 = F.l0;
                    uint32_t t614 = gm_l55;
                    uint32_t t615 = gm_f_fn_addr_sym_97cceca_s8bq5vr((void *)NULL, cx, NULL, t613, t614);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t616 = F.l0;
                            uint32_t t617 = gm_l55;
                            uint8_t t618 = gm_f_is_plain_jfkjnot_s8bq5vr((void *)NULL, cx, NULL, t616, t617);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t618) {
                                goto gm_lb70;
                            }
                            void * t619 = F.l0;
                            gm_t88rcucg1b7uk t620 = F.l2;
                            uint8_t t621 = gm_f_ptr_type_plain_fl1avt6_s8bq5vr((void *)NULL, cx, NULL, t619, t620);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t622 = (uint8_t)!t621;
                            if (!t622) {
                                goto gm_lb70;
                            }
                            void * t623 = F.l0;
                            int64_t t624 = gm_f_fn_mark_vbegv26(t623);
                            gm_l99 = t624;
                            goto gm_lb69;
                        }
gm_lb70:;
                        gm_l99 = ((int64_t)0LL);
                    }
gm_lb69:;
                    int64_t t625 = gm_l99;
                    gm_closure t626 = t611;
                    gm_node *ccx627 = t626.cx;
                    gm_node cn628; { gm_node *f = gm_find(cx, 587034433); if (f) { cn628 = *f; cn628.next = ccx627; ccx627 = &cn628; } }
                    void * t629 = t626.code;
                    gm_b0_1 t630;
                    if (GM_PTR_TAGGED(t629)) {
                        ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t629))(t612, t615, t625);
                    } else {
                        t630 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t629)(t626.env, ccx627, NULL, t612, t615, t625);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    {
                        {
                            uint8_t t631 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t632 = (uint8_t)(t631 == ((uint8_t)12ULL));
                            if (!t632) {
                                goto gm_lb73;
                            }
                            goto gm_lb72;
                        }
gm_lb73:;
                        {
                            uint8_t t633 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t634 = (uint8_t)(t633 == ((uint8_t)13ULL));
                            if (!t634) {
                                goto gm_lb74;
                            }
                            goto gm_lb72;
                        }
gm_lb74:;
                        goto gm_lb71;
                    }
gm_lb72:;
                    {
                        gm_closure t635 = gm_l7;
                        gm_b16_8 t636;
                        GM_ST(void *, (uint8_t *)&t636, (void *)(gm_scfi9nfas054l));
                        GM_ST(uintptr_t, (uint8_t *)&t636 + 8, (uintptr_t)(16));
                        gm_closure t637 = t635;
                        gm_node *ccx638 = t637.cx;
                        gm_node cn639; { gm_node *f = gm_find(cx, 587034433); if (f) { cn639 = *f; cn639.next = ccx638; ccx638 = &cn639; } }
                        void * t640 = t637.code;
                        gm_t08olq97rscn3 t641;
                        if (GM_PTR_TAGGED(t640)) {
                            t641 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t640))(t636);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t640)((void *)&t641, t637.env, ccx638, NULL, t636);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t641);
                        goto gm_fdone;
                    }
                }
gm_lb71:;
                gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 113, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l57), 40);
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
__attribute__((aligned(4))) void gm_f_value_bytes_ejett7a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, uint64_t a4) {
    struct gm_fr_value_bytes_ejett7a F;
    uint64_t gm_l4; /* off */
    gm_closure gm_l5; /* put */
    gm_closure gm_l6; /* point */
    gm_closure gm_l7; /* bad */
    gm_b16_8 gm_l8; /* offs */
    unsigned __int128 gm_l9; /* bits */
    double gm_l10; /* x */
    uint8_t gm_l11; /* x */
    void * gm_l12; /* x */
    gm_t88rcucg1b7uk gm_l13; /* inner */
    void * gm_l14; /* x */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    void * gm_l16; /* x */
    gm_t88rcucg1b7uk gm_l17; /* err */
    uint32_t gm_l18; /* k */
    void * gm_l19; /* payload */
    gm_tcmkompbl09il gm_l20; /* u */
    void * gm_l22; /* y */
    void * gm_l23; /* a */
    gm_t88rcucg1b7uk gm_l24; /* elem */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    gm_b16_8 gm_l29; /* elems */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* k */
    uint32_t gm_l34; /* id */
    gm_t88rcucg1b7uk gm_l36; /* u */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* k */
    gm_tkaapcii86udk gm_l41; /* pl */
    gm_t88rcucg1b7uk gm_l42; /* p */
    gm_t88rcucg1b7uk gm_l43; /* p */
    gm_t88rcucg1b7uk gm_l44; /* inner */
    gm_t88rcucg1b7uk gm_l45; /* p */
    gm_t88rcucg1b7uk gm_l46; /* p */
    gm_t88rcucg1b7uk gm_l47; /* pointee */
    uint32_t gm_l48; /* s */
    int64_t gm_l49; /* at */
    gm_tkaapcii86udk gm_l50; /* start */
    uint64_t gm_l51; /* len */
    gm_t88rcucg1b7uk gm_l52; /* elem */
    uint32_t gm_l53; /* s */
    int64_t gm_l54; /* at */
    uint32_t gm_l55; /* f */
    GM_STACK_CHECK(&F, 7293u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    F.l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l56;
    gm_tqgtd5gtgj65s gm_l57;
    gm_tqgtd5gtgj65s gm_l58;
    gm_tlehlk3mrhb8h gm_l59;
    unsigned __int128 gm_l60;
    gm_tqgtd5gtgj65s gm_l61;
    gm_tlehlk3mrhb8h gm_l62;
    gm_tqgtd5gtgj65s gm_l63;
    gm_tqgtd5gtgj65s gm_l64;
    gm_tlehlk3mrhb8h gm_l65;
    gm_tqgtd5gtgj65s gm_l66;
    gm_tqgtd5gtgj65s gm_l67;
    gm_tlehlk3mrhb8h gm_l68;
    gm_tqgtd5gtgj65s gm_l69;
    gm_t57euh612ligr gm_l70;
    __int128 gm_l71;
    gm_ta24rd13gupia gm_l72;
    gm_t88rcucg1b7uk gm_l73;
    gm_tqgtd5gtgj65s gm_l74;
    gm_tqgtd5gtgj65s gm_l75;
    gm_tlehlk3mrhb8h gm_l76;
    gm_thf8as07kj3uj gm_l77;
    gm_tqgtd5gtgj65s gm_l78;
    gm_thf8as07kj3uj gm_l79;
    gm_tqgtd5gtgj65s gm_l80;
    gm_tqgtd5gtgj65s gm_l81;
    gm_t3d480iurj7vi gm_l82;
    gm_thf8as07kj3uj gm_l83;
    gm_tqgtd5gtgj65s gm_l84;
    gm_tlehlk3mrhb8h gm_l85;
    gm_t88rcucg1b7uk gm_l86;
    gm_tlehlk3mrhb8h gm_l87;
    gm_tgbk6guhht10s gm_l88;
    gm_tcqqnfnaj40fd gm_l89;
    gm_tgbk6guhht10s gm_l90;
    gm_tqgtd5gtgj65s gm_l91;
    gm_tlehlk3mrhb8h gm_l92;
    uint8_t gm_l93;
    gm_tgbk6guhht10s gm_l94;
    gm_tcqqnfnaj40fd gm_l95;
    gm_tgbk6guhht10s gm_l96;
    uint8_t gm_l97;
    gm_tlehlk3mrhb8h gm_l98;
    int64_t gm_l99;
    {
        gm_closure t76 = ((gm_closure){(void *)gm_f_put_ead5c83, (void *)&F.h, cx});
        gm_l5 = t76;
        gm_closure t77 = ((gm_closure){(void *)gm_f_point_4rgt7id, (void *)&F.h, cx});
        gm_l6 = t77;
        gm_closure t78 = ((gm_closure){(void *)gm_f_bad_6j6g530, (void *)&F.h, cx});
        gm_l7 = t78;
        void * t79 = F.l0;
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 8));
        gm_t88rcucg1b7uk t81 = F.l2;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l56, (void *)NULL, cx, NULL, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l56) + 16));
        gm_l8 = t82;
        {
            {
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)0ULL));
                    if (!t84) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t85 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                    gm_l9 = t85;
                    gm_closure t86 = gm_l5;
                    uint64_t t87 = gm_l4;
                    unsigned __int128 t88 = gm_l9;
                    void * t89 = F.l0;
                    gm_t88rcucg1b7uk t90 = F.l2;
                    uint64_t t91 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t89, t90);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t92 = t86;
                    gm_node *ccx93 = t92.cx;
                    void * t94 = t92.code;
                    gm_b0_1 t95;
                    if (GM_PTR_TAGGED(t94)) {
                        ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t94))(t87, t88, t91);
                    } else {
                        t95 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t94)(t92.env, ccx93, NULL, t87, t88, t91);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)1ULL));
                    if (!t97) {
                        goto gm_lb3;
                    }
                    double t98 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                    gm_l10 = t98;
                    {
                        void * t99 = F.l0;
                        gm_t88rcucg1b7uk t100 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l59, t99, GM_CONV(gm_csguankko4lmhd, t100));
                    }
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)3ULL));
                            if (!t102) {
                                goto gm_lb5;
                            }
                            uint16_t t103 = GM_LD(uint16_t, (((uint8_t *)&gm_l59) + 8));
                            uint8_t t104 = ((t103 == ((uint16_t)64ULL)));
                            if (!t104) {
                                goto gm_lb5;
                            }
                            gm_closure t105 = gm_l5;
                            uint64_t t106 = gm_l4;
                            double t107 = gm_l10;
                            uint64_t t108;
                            memset(&t108, 0, sizeof t108); memcpy(&t108, ((uint8_t *)&t107), sizeof t108 < 8 ? sizeof t108 : 8);
                            unsigned __int128 t109 = (unsigned __int128)t108;
                            gm_closure t110 = t105;
                            gm_node *ccx111 = t110.cx;
                            void * t112 = t110.code;
                            gm_b0_1 t113;
                            if (GM_PTR_TAGGED(t112)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t112))(t106, t109, ((uint64_t)8ULL));
                            } else {
                                t113 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t112)(t110.env, ccx111, NULL, t106, t109, ((uint64_t)8ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l58, 0, sizeof gm_l58);
                            ((uint8_t *)&gm_l58)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)3ULL));
                            if (!t115) {
                                goto gm_lb6;
                            }
                            uint16_t t116 = GM_LD(uint16_t, (((uint8_t *)&gm_l59) + 8));
                            uint8_t t117 = ((t116 == ((uint16_t)32ULL)));
                            if (!t117) {
                                goto gm_lb6;
                            }
                            gm_closure t118 = gm_l5;
                            uint64_t t119 = gm_l4;
                            double t120 = gm_l10;
                            float t121 = (float)((double)t120);
                            uint32_t t122;
                            memset(&t122, 0, sizeof t122); memcpy(&t122, ((uint8_t *)&t121), sizeof t122 < 4 ? sizeof t122 : 4);
                            unsigned __int128 t123 = (unsigned __int128)t122;
                            gm_closure t124 = t118;
                            gm_node *ccx125 = t124.cx;
                            void * t126 = t124.code;
                            gm_b0_1 t127;
                            if (GM_PTR_TAGGED(t126)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t126))(t119, t123, ((uint64_t)4ULL));
                            } else {
                                t127 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t126)(t124.env, ccx125, NULL, t119, t123, ((uint64_t)4ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l58, 0, sizeof gm_l58);
                            ((uint8_t *)&gm_l58)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb4;
                        }
gm_lb6:;
                        {
                            gm_closure t128 = gm_l7;
                            gm_b16_8 t129;
                            GM_ST(void *, (uint8_t *)&t129, (void *)(gm_s4cess8gum6i7));
                            GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(5));
                            gm_closure t130 = t128;
                            gm_node *ccx131 = t130.cx;
                            gm_node cn132; { gm_node *f = gm_find(cx, 587034433); if (f) { cn132 = *f; cn132.next = ccx131; ccx131 = &cn132; } }
                            void * t133 = t130.code;
                            gm_t08olq97rscn3 t134;
                            if (GM_PTR_TAGGED(t133)) {
                                t134 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t133))(t129);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t133)((void *)&t134, t130.env, ccx131, NULL, t129);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t134);
                            goto gm_fdone;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 115, 22);
                    }
gm_lb4:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l58), 40);
                    }
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t136 = (uint8_t)(t135 == ((uint8_t)2ULL));
                    if (!t136) {
                        goto gm_lb8;
                    }
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l11 = t137;
                    gm_closure t138 = gm_l5;
                    uint64_t t139 = gm_l4;
                    uint8_t t140 = gm_l11;
                    if (t140) {
                        gm_l60 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                    } else {
                        gm_l60 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    }
                    unsigned __int128 t141 = gm_l60;
                    gm_closure t142 = t138;
                    gm_node *ccx143 = t142.cx;
                    void * t144 = t142.code;
                    gm_b0_1 t145;
                    if (GM_PTR_TAGGED(t144)) {
                        ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t144))(t139, t141, ((uint64_t)1ULL));
                    } else {
                        t145 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t144)(t142.env, ccx143, NULL, t139, t141, ((uint64_t)1ULL));
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)6ULL));
                    if (!t147) {
                        goto gm_lb9;
                    }
                    memset(&gm_l57, 0, sizeof gm_l57);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)7ULL));
                    if (!t149) {
                        goto gm_lb10;
                    }
                    void * t150 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l12 = t150;
                    {
                        {
                            {
                                void * t151 = F.l0;
                                gm_t88rcucg1b7uk t152 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l62, t151, GM_CONV(gm_csguankko4lmhd, t152));
                            }
                            uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)13ULL));
                            if (!t154) {
                                goto gm_lb12;
                            }
                            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l62) + 8));
                            gm_l13 = t155;
                            {
                                void * t156 = F.l0;
                                void * t157 = gm_l12;
                                gm_t88rcucg1b7uk t158 = gm_l13;
                                void * t159 = F.l3;
                                uint64_t t160 = gm_l4;
                                gm_t6evimt84lndq t161 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t157));
                                gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, t156, &t161, t158, t159, t160);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                            if (t162) {
                            } else {
                                gm_t08olq97rscn3 t163 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l63) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t163);
                                goto gm_fdone;
                            }
                            void * t164 = F.l0;
                            void * t165 = GM_LD(void *, (((uint8_t *)t164) + 8));
                            gm_t88rcucg1b7uk t166 = gm_l13;
                            uint8_t t167 = gm_f_is_nullable_pointer_nkie06s(t165, GM_CONV(gm_csguankko4lmhd, t166));
                            uint8_t t168 = (uint8_t)!t167;
                            if (t168) {
                                gm_closure t169 = gm_l5;
                                uint64_t t170 = gm_l4;
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t172, gm_srchibrqtpmsqd9, 125, 63);
                                uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t171) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r174; bool o175 = __builtin_add_overflow(t170, t173, &r174);
                                if (o175) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 125, 57);
                                uint64_t t176 = r174;
                                gm_closure t177 = t169;
                                gm_node *ccx178 = t177.cx;
                                void * t179 = t177.code;
                                gm_b0_1 t180;
                                if (GM_PTR_TAGGED(t179)) {
                                    ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t179))(t176, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                                } else {
                                    t180 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t179)(t177.env, ccx178, NULL, t176, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                memset(&gm_l61, 0, sizeof gm_l61);
                                ((uint8_t *)&gm_l61)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l61 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            gm_closure t181 = gm_l7;
                            gm_b16_8 t182;
                            GM_ST(void *, (uint8_t *)&t182, (void *)(gm_siutkqu8g5ud8));
                            GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(8));
                            gm_closure t183 = t181;
                            gm_node *ccx184 = t183.cx;
                            gm_node cn185; { gm_node *f = gm_find(cx, 587034433); if (f) { cn185 = *f; cn185.next = ccx184; ccx184 = &cn185; } }
                            void * t186 = t183.code;
                            gm_t08olq97rscn3 t187;
                            if (GM_PTR_TAGGED(t186)) {
                                t187 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t186))(t182);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t186)((void *)&t187, t183.env, ccx184, NULL, t182);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t187);
                            goto gm_fdone;
                        }
                        gm_l61 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb11:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l61), 40);
                    goto gm_lb1;
                }
gm_lb10:;
            }
            {
                {
                    uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t189 = (uint8_t)(t188 == ((uint8_t)8ULL));
                    if (!t189) {
                        goto gm_lb13;
                    }
                    void * t190 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l14 = t190;
                    {
                        {
                            {
                                void * t191 = F.l0;
                                gm_t88rcucg1b7uk t192 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l65, t191, GM_CONV(gm_csguankko4lmhd, t192));
                            }
                            uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                            uint8_t t194 = (uint8_t)(t193 == ((uint8_t)14ULL));
                            if (!t194) {
                                goto gm_lb15;
                            }
                            gm_t88rcucg1b7uk t195 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l65) + 8) + 4));
                            gm_l15 = t195;
                            {
                                void * t196 = F.l0;
                                void * t197 = gm_l14;
                                gm_t88rcucg1b7uk t198 = gm_l15;
                                void * t199 = F.l3;
                                uint64_t t200 = gm_l4;
                                void * t201 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t202, gm_srchibrqtpmsqd9, 129, 48);
                                uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)t201) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r204; bool o205 = __builtin_add_overflow(t200, t203, &r204);
                                if (o205) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 129, 42);
                                uint64_t t206 = r204;
                                gm_t6evimt84lndq t207 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t197));
                                gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l66, (void *)NULL, cx, NULL, t196, &t207, t198, t199, t206);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t208 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                            if (t208) {
                            } else {
                                gm_t08olq97rscn3 t209 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l66) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t209);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l64, 0, sizeof gm_l64);
                                ((uint8_t *)&gm_l64)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_closure t210 = gm_l7;
                            gm_b16_8 t211;
                            GM_ST(void *, (uint8_t *)&t211, (void *)(gm_spm7tm8a050b3));
                            GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(6));
                            gm_closure t212 = t210;
                            gm_node *ccx213 = t212.cx;
                            gm_node cn214; { gm_node *f = gm_find(cx, 587034433); if (f) { cn214 = *f; cn214.next = ccx213; ccx213 = &cn214; } }
                            void * t215 = t212.code;
                            gm_t08olq97rscn3 t216;
                            if (GM_PTR_TAGGED(t215)) {
                                t216 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t215))(t211);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t215)((void *)&t216, t212.env, ccx213, NULL, t211);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t216);
                            goto gm_fdone;
                        }
                        gm_l64 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb14:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l64), 40);
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)9ULL));
                    if (!t218) {
                        goto gm_lb16;
                    }
                    void * t219 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l16 = t219;
                    {
                        {
                            {
                                void * t220 = F.l0;
                                gm_t88rcucg1b7uk t221 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l68, t220, GM_CONV(gm_csguankko4lmhd, t221));
                            }
                            uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l68) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)14ULL));
                            if (!t223) {
                                goto gm_lb18;
                            }
                            gm_t88rcucg1b7uk t224 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l68) + 8));
                            gm_l17 = t224;
                            gm_closure t225 = gm_l5;
                            uint64_t t226 = gm_l4;
                            void * t227 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t228, gm_srchibrqtpmsqd9, 133, 23);
                            uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)t227) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint64_t r230; bool o231 = __builtin_add_overflow(t226, t229, &r230);
                            if (o231) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 133, 17);
                            uint64_t t232 = r230;
                            gm_closure t233 = t225;
                            gm_node *ccx234 = t233.cx;
                            void * t235 = t233.code;
                            gm_b0_1 t236;
                            if (GM_PTR_TAGGED(t235)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t235))(t232, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                            } else {
                                t236 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t235)(t233.env, ccx234, NULL, t232, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), ((uint64_t)1ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t237 = F.l0;
                                void * t238 = gm_l16;
                                gm_t88rcucg1b7uk t239 = gm_l17;
                                void * t240 = F.l3;
                                uint64_t t241 = gm_l4;
                                void * t242 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t243)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t243, gm_srchibrqtpmsqd9, 134, 49);
                                uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)t242) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r245; bool o246 = __builtin_add_overflow(t241, t244, &r245);
                                if (o246) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 134, 43);
                                uint64_t t247 = r245;
                                gm_t6evimt84lndq t248 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t238));
                                gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l69, (void *)NULL, cx, NULL, t237, &t248, t239, t240, t247);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t249 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                            if (t249) {
                            } else {
                                gm_t08olq97rscn3 t250 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l69) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t250);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l67, 0, sizeof gm_l67);
                                ((uint8_t *)&gm_l67)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l67 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            gm_closure t251 = gm_l7;
                            gm_b16_8 t252;
                            GM_ST(void *, (uint8_t *)&t252, (void *)(gm_spm7tm8a050b3));
                            GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(6));
                            gm_closure t253 = t251;
                            gm_node *ccx254 = t253.cx;
                            gm_node cn255; { gm_node *f = gm_find(cx, 587034433); if (f) { cn255 = *f; cn255.next = ccx254; ccx254 = &cn255; } }
                            void * t256 = t253.code;
                            gm_t08olq97rscn3 t257;
                            if (GM_PTR_TAGGED(t256)) {
                                t257 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t256))(t252);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t256)((void *)&t257, t253.env, ccx254, NULL, t252);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t257);
                            goto gm_fdone;
                        }
                        gm_l67 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb17:;
                    memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l67), 40);
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)10ULL));
                    if (!t259) {
                        goto gm_lb19;
                    }
                    uint32_t t260 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l18 = t260;
                    void * t261 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                    gm_l19 = t261;
                    {
                        void * t262 = F.l0;
                        gm_t88rcucg1b7uk t263 = F.l2;
                        gm_f_union_of_rk4qb64((void *)&gm_l70, t262, GM_CONV(gm_csguankko4lmhd, t263));
                    }
                    uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l70))[24] != 0);
                    if (t264) {
                        memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l70), 24);
                    } else {
                        gm_closure t265 = gm_l7;
                        gm_b16_8 t266;
                        GM_ST(void *, (uint8_t *)&t266, (void *)(gm_smkijcjdhajsg));
                        GM_ST(uintptr_t, (uint8_t *)&t266 + 8, (uintptr_t)(4));
                        gm_closure t267 = t265;
                        gm_node *ccx268 = t267.cx;
                        gm_node cn269; { gm_node *f = gm_find(cx, 587034433); if (f) { cn269 = *f; cn269.next = ccx268; ccx268 = &cn269; } }
                        void * t270 = t267.code;
                        gm_t08olq97rscn3 t271;
                        if (GM_PTR_TAGGED(t270)) {
                            t271 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t270))(t266);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t270)((void *)&t271, t267.env, ccx268, NULL, t266);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t271);
                        goto gm_fdone;
                    }
                    {
                        void * t272 = GM_LD(void *, (((uint8_t *)&gm_l20) + 8));
                        uint64_t t273 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                        uint32_t t274 = gm_l18;
                        if ((uintptr_t)t274 >= (uintptr_t)(t273)) gm_trap_index((uintptr_t)t274, t273, gm_srchibrqtpmsqd9, 138, 18);
                        memmove(((uint8_t *)&F.l21), (((uint8_t *)t272) + (uintptr_t)t274 * 72), 72);
                    }
                    {
                        gm_closure t275 = gm_l5;
                        uint64_t t276 = gm_l4;
                        void * t277 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t278 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t278)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t278, gm_srchibrqtpmsqd9, 139, 23);
                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)t277) + (uintptr_t)((uint64_t)0ULL) * 8));
                        uint64_t r280; bool o281 = __builtin_add_overflow(t276, t279, &r280);
                        if (o281) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 139, 17);
                        uint64_t t282 = r280;
                        gm_tbil905j7kv47 t283 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l21) + 24));
                        gm_f_to_i128_o7ud1ue((void *)&gm_l72, &t283);
                        uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l72))[16] != 0);
                        if (t284) {
                            __int128 t285 = GM_LD(__int128, ((uint8_t *)&gm_l72));
                            gm_l71 = t285;
                        } else {
                            gm_l71 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                        }
                        __int128 t286 = gm_l71;
                        unsigned __int128 t287;
                        memset(&t287, 0, sizeof t287); memcpy(&t287, ((uint8_t *)&t286), sizeof t287 < 16 ? sizeof t287 : 16);
                        void * t288 = F.l0;
                        gm_t88rcucg1b7uk t289 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l20));
                        uint64_t t290 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t288, t289);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_closure t291 = t275;
                        gm_node *ccx292 = t291.cx;
                        void * t293 = t291.code;
                        gm_b0_1 t294;
                        if (GM_PTR_TAGGED(t293)) {
                            ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t293))(t282, t287, t290);
                        } else {
                            t294 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t293)(t291.env, ccx292, NULL, t282, t287, t290);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t295 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                            if (!t295) {
                                goto gm_lb21;
                            }
                            void * t296 = GM_LD(void *, ((uint8_t *)&gm_l19));
                            gm_l22 = t296;
                            {
                                void * t297 = F.l0;
                                void * t298 = gm_l22;
                                uint8_t t299 = (uint8_t)(((((uint8_t *)&F.l21) + 16))[4] != 0);
                                gm_t6evimt84lndq t300 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t298));
                                if (t299) {
                                    gm_t88rcucg1b7uk t301 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                                    gm_l73 = t301;
                                } else {
                                    gm_closure t302 = gm_l7;
                                    gm_b16_8 t303;
                                    GM_ST(void *, (uint8_t *)&t303, (void *)(gm_smkijcjdhajsg));
                                    GM_ST(uintptr_t, (uint8_t *)&t303 + 8, (uintptr_t)(4));
                                    gm_closure t304 = t302;
                                    gm_node *ccx305 = t304.cx;
                                    gm_node cn306; { gm_node *f = gm_find(cx, 587034433); if (f) { cn306 = *f; cn306.next = ccx305; ccx305 = &cn306; } }
                                    void * t307 = t304.code;
                                    gm_t08olq97rscn3 t308;
                                    if (GM_PTR_TAGGED(t307)) {
                                        t308 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t307))(t303);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t307)((void *)&t308, t304.env, ccx305, NULL, t303);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t308);
                                    goto gm_fdone;
                                }
                                gm_t88rcucg1b7uk t309 = gm_l73;
                                void * t310 = F.l3;
                                uint64_t t311 = gm_l4;
                                void * t312 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t313, gm_srchibrqtpmsqd9, 140, 96);
                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)t312) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r315; bool o316 = __builtin_add_overflow(t311, t314, &r315);
                                if (o316) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 140, 90);
                                uint64_t t317 = r315;
                                gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l74, (void *)NULL, cx, NULL, t297, &t300, t309, t310, t317);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t318 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                            if (t318) {
                            } else {
                                gm_t08olq97rscn3 t319 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l74) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t319);
                                goto gm_fdone;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)3ULL));
                    if (!t321) {
                        goto gm_lb22;
                    }
                    void * t322 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l23 = t322;
                    {
                        void * t323 = F.l0;
                        gm_t88rcucg1b7uk t324 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l76, t323, GM_CONV(gm_csguankko4lmhd, t324));
                    }
                    {
                        {
                            uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t326 = (uint8_t)(t325 == ((uint8_t)11ULL));
                            if (!t326) {
                                goto gm_lb24;
                            }
                            gm_t88rcucg1b7uk t327 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l76) + 8) + 8));
                            gm_l24 = t327;
                            void * t328 = gm_l23;
                            gm_b16_8 t329 = GM_LD(gm_b16_8, ((uint8_t *)t328));
                            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                            gm_l25 = t330;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t332 = gm_l26;
                                    uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t334 = (t332 < t333);
                                    if (!t334) {
                                        goto gm_lb25;
                                    }
                                    {
                                        {
                                            uint64_t t335 = gm_l26;
                                            void * t336 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint64_t t338 = gm_l26;
                                            gm_t6evimt84lndq t339 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t336) + (uintptr_t)t338 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l77 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l77 + 0), t335);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l77 + 16), t339);
                                        }
                                        {
                                            {
                                                uint64_t t340 = GM_LD(uint64_t, ((uint8_t *)&gm_l77));
                                                gm_l27 = t340;
                                                {
                                                    memmove(((uint8_t *)&F.l28), (((uint8_t *)&gm_l77) + 16), 48);
                                                }
                                                {
                                                    void * t341 = F.l0;
                                                    gm_t88rcucg1b7uk t342 = gm_l24;
                                                    void * t343 = F.l3;
                                                    uint64_t t344 = gm_l4;
                                                    uint64_t t345 = gm_l27;
                                                    gm_t6evimt84lndq t346 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l28));
                                                    uint64_t t347 = (uint64_t)t345;
                                                    void * t348 = F.l0;
                                                    gm_t88rcucg1b7uk t349 = gm_l24;
                                                    uint64_t t350 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t348, t349);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll331;
                                                    }
                                                    uint64_t r351; bool o352 = __builtin_mul_overflow(t347, t350, &r351);
                                                    if (o352) gm_trap("integer overflow in `*`", gm_srchibrqtpmsqd9, 143, 104);
                                                    uint64_t t353 = r351;
                                                    uint64_t r354; bool o355 = __builtin_add_overflow(t344, t353, &r354);
                                                    if (o355) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 143, 98);
                                                    uint64_t t356 = r354;
                                                    gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l78, (void *)NULL, cx, NULL, t341, &t346, t342, t343, t356);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll331;
                                                    }
                                                }
                                                uint8_t t357 = (uint8_t)!((((uint8_t *)&gm_l78))[0] != 0);
                                                if (t357) {
                                                } else {
                                                    gm_t08olq97rscn3 t358 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l78) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t358);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 143, 35);
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    uint64_t t359 = gm_l26;
                                    uint64_t t360 = (uint64_t)((uint64_t)t359 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t360;
                                }
                            }
                            goto gm_ls361;
gm_ll331:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb27; }
                            }
                            goto gm_lad;
gm_ls361:;
gm_lb25:;
                            memset(&gm_l75, 0, sizeof gm_l75);
                            ((uint8_t *)&gm_l75)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l75 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t363 = (uint8_t)(t362 == ((uint8_t)12ULL));
                            if (!t363) {
                                goto gm_lb30;
                            }
                            gm_b16_8 t364 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l76) + 8));
                            gm_l29 = t364;
                            void * t365 = gm_l23;
                            gm_b16_8 t366 = GM_LD(gm_b16_8, ((uint8_t *)t365));
                            gm_b16_8 t367 = GM_LD(gm_b16_8, ((uint8_t *)&t366));
                            gm_l30 = t367;
                            gm_l31 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t369 = gm_l31;
                                    uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint8_t t371 = (t369 < t370);
                                    if (!t371) {
                                        goto gm_lb31;
                                    }
                                    {
                                        {
                                            uint64_t t372 = gm_l31;
                                            void * t373 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            uint64_t t375 = gm_l31;
                                            gm_t6evimt84lndq t376 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t373) + (uintptr_t)t375 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l79 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l79 + 0), t372);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l79 + 16), t376);
                                        }
                                        {
                                            {
                                                uint64_t t377 = GM_LD(uint64_t, ((uint8_t *)&gm_l79));
                                                gm_l32 = t377;
                                                {
                                                    memmove(((uint8_t *)&F.l33), (((uint8_t *)&gm_l79) + 16), 48);
                                                }
                                                {
                                                    void * t378 = F.l0;
                                                    void * t379 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                    uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint64_t t381 = gm_l32;
                                                    if ((uintptr_t)t381 >= (uintptr_t)(t380)) gm_trap_index((uintptr_t)t381, t380, gm_srchibrqtpmsqd9, 144, 87);
                                                    gm_t88rcucg1b7uk t382 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t379) + (uintptr_t)t381 * 4));
                                                    void * t383 = F.l3;
                                                    uint64_t t384 = gm_l4;
                                                    void * t385 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                    uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint64_t t387 = gm_l32;
                                                    if ((uintptr_t)t387 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t387, t386, gm_srchibrqtpmsqd9, 144, 106);
                                                    uint64_t t388 = GM_LD(uint64_t, (((uint8_t *)t385) + (uintptr_t)t387 * 8));
                                                    uint64_t r389; bool o390 = __builtin_add_overflow(t384, t388, &r389);
                                                    if (o390) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 144, 100);
                                                    uint64_t t391 = r389;
                                                    gm_t6evimt84lndq t392 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l33));
                                                    gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l80, (void *)NULL, cx, NULL, t378, &t392, t382, t383, t391);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll368;
                                                    }
                                                }
                                                uint8_t t393 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
                                                if (t393) {
                                                } else {
                                                    gm_t08olq97rscn3 t394 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l80) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t394);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb34;
                                            }
gm_lb35:;
                                            gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 144, 33);
                                        }
gm_lb34:;
                                    }
gm_lb33:;
                                    uint64_t t395 = gm_l31;
                                    uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                    gm_l31 = t396;
                                }
                            }
                            goto gm_ls397;
gm_ll368:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb31; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                            }
                            goto gm_lad;
gm_ls397:;
gm_lb31:;
                            memset(&gm_l75, 0, sizeof gm_l75);
                            ((uint8_t *)&gm_l75)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l75 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb23;
                        }
gm_lb30:;
                        {
                            uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                            uint8_t t399 = (uint8_t)(t398 == ((uint8_t)17ULL));
                            if (!t399) {
                                goto gm_lb36;
                            }
                            uint32_t t400 = GM_LD(uint32_t, (((uint8_t *)&gm_l76) + 8));
                            gm_l34 = t400;
                            {
                                {
                                    {
                                        void * t401 = F.l0;
                                        void * t402 = GM_LD(void *, (((uint8_t *)t401) + 8));
                                        void * t403 = GM_LD(void *, (((uint8_t *)t402) + 1200));
                                        uint64_t t404 = GM_LD(uint64_t, ((((uint8_t *)t402) + 1200) + 8));
                                        uint32_t t405 = gm_l34;
                                        if ((uintptr_t)t405 >= (uintptr_t)(t404)) gm_trap_index((uintptr_t)t405, t404, gm_srchibrqtpmsqd9, 146, 32);
                                        uint8_t t406 = GM_LD(uint8_t, (((((uint8_t *)t403) + (uintptr_t)t405 * 208) + 24) + 0));
                                        uint8_t t407 = (uint8_t)(t406 == ((uint8_t)0ULL));
                                        if (!t407) {
                                            goto gm_lb38;
                                        }
                                        memmove(((uint8_t *)&F.l35), (((((uint8_t *)t403) + (uintptr_t)t405 * 208) + 24) + 8), 48);
                                    }
                                    {
                                        {
                                            uint8_t t408 = (uint8_t)(((((uint8_t *)&F.l35) + 40))[4] != 0);
                                            if (!t408) {
                                                goto gm_lb40;
                                            }
                                            gm_t88rcucg1b7uk t409 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l35) + 40));
                                            gm_l36 = t409;
                                            {
                                                void * t410 = F.l0;
                                                void * t411 = F.l0;
                                                gm_t88rcucg1b7uk t412 = F.l2;
                                                gm_t6evimt84lndq t413 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                                gm_f_bits_of_jialgfq_sso7d0d((void *)&gm_l82, (void *)NULL, cx, NULL, t411, &t413, t412);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t414 = (uint8_t)!((((uint8_t *)&gm_l82))[0] != 0);
                                                if (t414) {
                                                } else {
                                                    gm_t08olq97rscn3 t415 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l82) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t415);
                                                    goto gm_fdone;
                                                }
                                                unsigned __int128 t416 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l82) + 16));
                                                gm_t88rcucg1b7uk t417 = gm_l36;
                                                void * t418 = F.l3;
                                                uint64_t t419 = gm_l4;
                                                gm_t6evimt84lndq t420;
                                                GM_ST(uint8_t, (uint8_t *)&t420 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t420 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t420 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 8, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 32, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t420 + 40, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t420 + 0), ((uint8_t)0ULL));
                                                GM_ST(unsigned __int128, ((uint8_t *)&t420 + 16), t416);
                                                gm_f_value_bytes_ejett7a_sso7d0d((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t410, &t420, t417, t418, t419);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_fdone;
                                            }
                                        }
gm_lb40:;
                                    }
gm_lb39:;
                                    void * t421 = gm_l23;
                                    gm_b16_8 t422 = GM_LD(gm_b16_8, ((uint8_t *)t421));
                                    gm_b16_8 t423 = GM_LD(gm_b16_8, ((uint8_t *)&t422));
                                    gm_l37 = t423;
                                    gm_l38 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t425 = gm_l38;
                                            uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint8_t t427 = (t425 < t426);
                                            if (!t427) {
                                                goto gm_lb41;
                                            }
                                            {
                                                {
                                                    uint64_t t428 = gm_l38;
                                                    void * t429 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                    uint64_t t430 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                    uint64_t t431 = gm_l38;
                                                    gm_t6evimt84lndq t432 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t429) + (uintptr_t)t431 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l83 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l83 + 0), t428);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l83 + 16), t432);
                                                }
                                                {
                                                    {
                                                        uint64_t t433 = GM_LD(uint64_t, ((uint8_t *)&gm_l83));
                                                        gm_l39 = t433;
                                                        {
                                                            memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l83) + 16), 48);
                                                        }
                                                        {
                                                            void * t434 = F.l0;
                                                            void * t435 = GM_LD(void *, ((uint8_t *)&F.l35));
                                                            uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                                            uint64_t t437 = gm_l39;
                                                            if ((uintptr_t)t437 >= (uintptr_t)(t436)) gm_trap_index((uintptr_t)t437, t436, gm_srchibrqtpmsqd9, 148, 71);
                                                            gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t435) + (uintptr_t)t437 * 40) + 16));
                                                            void * t439 = F.l3;
                                                            uint64_t t440 = gm_l4;
                                                            void * t441 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                            uint64_t t443 = gm_l39;
                                                            if ((uintptr_t)t443 >= (uintptr_t)(t442)) gm_trap_index((uintptr_t)t443, t442, gm_srchibrqtpmsqd9, 148, 98);
                                                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)t441) + (uintptr_t)t443 * 8));
                                                            uint64_t r445; bool o446 = __builtin_add_overflow(t440, t444, &r445);
                                                            if (o446) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 148, 92);
                                                            uint64_t t447 = r445;
                                                            gm_t6evimt84lndq t448 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l40));
                                                            gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l84, (void *)NULL, cx, NULL, t434, &t448, t438, t439, t447);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll424;
                                                            }
                                                        }
                                                        uint8_t t449 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                                                        if (t449) {
                                                        } else {
                                                            gm_t08olq97rscn3 t450 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l84) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t450);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb44;
                                                    }
gm_lb45:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 148, 17);
                                                }
gm_lb44:;
                                            }
gm_lb43:;
                                            uint64_t t451 = gm_l38;
                                            uint64_t t452 = (uint64_t)((uint64_t)t451 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t452;
                                        }
                                    }
                                    goto gm_ls453;
gm_ll424:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb41; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb43; }
                                    }
                                    goto gm_lad;
gm_ls453:;
gm_lb41:;
                                    {
                                        memset(&gm_l81, 0, sizeof gm_l81);
                                        ((uint8_t *)&gm_l81)[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                                    }
                                    goto gm_lb37;
                                }
gm_lb38:;
                                {
                                    gm_closure t454 = gm_l7;
                                    gm_b16_8 t455;
                                    GM_ST(void *, (uint8_t *)&t455, (void *)(gm_s5qkai093c1q0));
                                    GM_ST(uintptr_t, (uint8_t *)&t455 + 8, (uintptr_t)(5));
                                    gm_closure t456 = t454;
                                    gm_node *ccx457 = t456.cx;
                                    gm_node cn458; { gm_node *f = gm_find(cx, 587034433); if (f) { cn458 = *f; cn458.next = ccx457; ccx457 = &cn458; } }
                                    void * t459 = t456.code;
                                    gm_t08olq97rscn3 t460;
                                    if (GM_PTR_TAGGED(t459)) {
                                        t460 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t459))(t455);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t459)((void *)&t460, t456.env, ccx457, NULL, t455);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t460);
                                    goto gm_fdone;
                                }
                                gm_l81 = GM_ZERO(gm_tqgtd5gtgj65s);
                            }
gm_lb37:;
                            memmove(((uint8_t *)&gm_l75), ((uint8_t *)&gm_l81), 40);
                            goto gm_lb23;
                        }
gm_lb36:;
                        {
                            gm_closure t461 = gm_l7;
                            gm_b16_8 t462;
                            GM_ST(void *, (uint8_t *)&t462, (void *)(gm_s5qkai093c1q0));
                            GM_ST(uintptr_t, (uint8_t *)&t462 + 8, (uintptr_t)(5));
                            gm_closure t463 = t461;
                            gm_node *ccx464 = t463.cx;
                            gm_node cn465; { gm_node *f = gm_find(cx, 587034433); if (f) { cn465 = *f; cn465.next = ccx464; ccx464 = &cn465; } }
                            void * t466 = t463.code;
                            gm_t08olq97rscn3 t467;
                            if (GM_PTR_TAGGED(t466)) {
                                t467 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t466))(t462);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t466)((void *)&t467, t463.env, ccx464, NULL, t462);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t467);
                            goto gm_fdone;
                        }
gm_lb46:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 142, 20);
                    }
gm_lb23:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l75), 40);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t468 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t469 = (uint8_t)(t468 == ((uint8_t)4ULL));
                    if (!t469) {
                        goto gm_lb47;
                    }
                    {
                        memmove(((uint8_t *)&gm_l41), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    {
                        void * t470 = F.l0;
                        gm_t88rcucg1b7uk t471 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l85, t470, GM_CONV(gm_csguankko4lmhd, t471));
                    }
                    {
                        {
                            {
                                {
                                    uint8_t t472 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                                    uint8_t t473 = (uint8_t)(t472 == ((uint8_t)8ULL));
                                    if (!t473) {
                                        goto gm_lb51;
                                    }
                                    gm_t88rcucg1b7uk t474 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l85) + 8) + 4));
                                    gm_l42 = t474;
                                    goto gm_lb50;
                                }
gm_lb51:;
                                {
                                    uint8_t t475 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                                    uint8_t t476 = (uint8_t)(t475 == ((uint8_t)9ULL));
                                    if (!t476) {
                                        goto gm_lb52;
                                    }
                                    gm_t88rcucg1b7uk t477 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l85) + 8) + 4));
                                    gm_l42 = t477;
                                    goto gm_lb50;
                                }
gm_lb52:;
                                goto gm_lb49;
                            }
gm_lb50:;
                            gm_t88rcucg1b7uk t478 = gm_l42;
                            gm_l47 = t478;
                            goto gm_lb48;
                        }
gm_lb49:;
                        {
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                            uint8_t t480 = (uint8_t)(t479 == ((uint8_t)13ULL));
                            if (!t480) {
                                goto gm_lb53;
                            }
                            gm_t88rcucg1b7uk t481 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l85) + 8));
                            gm_l44 = t481;
                            void * t482 = F.l0;
                            gm_t88rcucg1b7uk t483 = gm_l44;
                            gm_f_kind_of_3jjrs0s((void *)&gm_l87, t482, GM_CONV(gm_csguankko4lmhd, t483));
                            {
                                {
                                    {
                                        {
                                            uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                                            uint8_t t485 = (uint8_t)(t484 == ((uint8_t)8ULL));
                                            if (!t485) {
                                                goto gm_lb57;
                                            }
                                            gm_t88rcucg1b7uk t486 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l87) + 8) + 4));
                                            gm_l45 = t486;
                                            goto gm_lb56;
                                        }
gm_lb57:;
                                        {
                                            uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)9ULL));
                                            if (!t488) {
                                                goto gm_lb58;
                                            }
                                            gm_t88rcucg1b7uk t489 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l87) + 8) + 4));
                                            gm_l45 = t489;
                                            goto gm_lb56;
                                        }
gm_lb58:;
                                        goto gm_lb55;
                                    }
gm_lb56:;
                                    gm_t88rcucg1b7uk t490 = gm_l45;
                                    gm_l86 = t490;
                                    goto gm_lb54;
                                }
gm_lb55:;
                                {
                                    gm_closure t491 = gm_l7;
                                    gm_b16_8 t492;
                                    GM_ST(void *, (uint8_t *)&t492, (void *)(gm_sbgke62lta4ku));
                                    GM_ST(uintptr_t, (uint8_t *)&t492 + 8, (uintptr_t)(7));
                                    gm_closure t493 = t491;
                                    gm_node *ccx494 = t493.cx;
                                    gm_node cn495; { gm_node *f = gm_find(cx, 587034433); if (f) { cn495 = *f; cn495.next = ccx494; ccx494 = &cn495; } }
                                    void * t496 = t493.code;
                                    gm_t08olq97rscn3 t497;
                                    if (GM_PTR_TAGGED(t496)) {
                                        t497 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t496))(t492);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t496)((void *)&t497, t493.env, ccx494, NULL, t492);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t497);
                                    goto gm_fdone;
                                }
gm_lb59:;
                                gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 155, 37);
                            }
gm_lb54:;
                            gm_t88rcucg1b7uk t498 = gm_l86;
                            gm_l47 = t498;
                            goto gm_lb48;
                        }
gm_lb53:;
                        {
                            gm_closure t499 = gm_l7;
                            gm_b16_8 t500;
                            GM_ST(void *, (uint8_t *)&t500, (void *)(gm_sbgke62lta4ku));
                            GM_ST(uintptr_t, (uint8_t *)&t500 + 8, (uintptr_t)(7));
                            gm_closure t501 = t499;
                            gm_node *ccx502 = t501.cx;
                            gm_node cn503; { gm_node *f = gm_find(cx, 587034433); if (f) { cn503 = *f; cn503.next = ccx502; ccx502 = &cn503; } }
                            void * t504 = t501.code;
                            gm_t08olq97rscn3 t505;
                            if (GM_PTR_TAGGED(t504)) {
                                t505 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t504))(t500);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t504)((void *)&t505, t501.env, ccx502, NULL, t500);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t505);
                            goto gm_fdone;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 153, 27);
                    }
gm_lb48:;
                    {
                        void * t506 = F.l0;
                        gm_t88rcucg1b7uk t507 = gm_l47;
                        gm_tkaapcii86udk t508 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l41));
                        gm_f_place_of_ta8gcm8_sso7d0d((void *)&gm_l89, (void *)NULL, cx, NULL, t506, &t508, t507);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t509 = (uint8_t)((((uint8_t *)&gm_l89))[16] != 0);
                    if (t509) {
                        gm_tgbk6guhht10s t510 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l89));
                        gm_l88 = t510;
                    } else {
                        gm_closure t511 = gm_l7;
                        gm_b16_8 t512;
                        GM_ST(void *, (uint8_t *)&t512, (void *)(gm_sbgke62lta4ku));
                        GM_ST(uintptr_t, (uint8_t *)&t512 + 8, (uintptr_t)(7));
                        gm_closure t513 = t511;
                        gm_node *ccx514 = t513.cx;
                        gm_node cn515; { gm_node *f = gm_find(cx, 587034433); if (f) { cn515 = *f; cn515.next = ccx514; ccx514 = &cn515; } }
                        void * t516 = t513.code;
                        gm_t08olq97rscn3 t517;
                        if (GM_PTR_TAGGED(t516)) {
                            t517 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t516))(t512);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t516)((void *)&t517, t513.env, ccx514, NULL, t512);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t517);
                        goto gm_fdone;
                    }
                    gm_tgbk6guhht10s t518 = gm_l88;
                    gm_l90 = t518;
                    uint32_t t519 = GM_LD(uint32_t, ((uint8_t *)&gm_l90));
                    gm_l48 = t519;
                    int64_t t520 = GM_LD(int64_t, (((uint8_t *)&gm_l90) + 8));
                    gm_l49 = t520;
                    gm_closure t521 = gm_l6;
                    uint64_t t522 = gm_l4;
                    uint32_t t523 = gm_l48;
                    int64_t t524 = gm_l49;
                    gm_closure t525 = t521;
                    gm_node *ccx526 = t525.cx;
                    gm_node cn527; { gm_node *f = gm_find(cx, 587034433); if (f) { cn527 = *f; cn527.next = ccx526; ccx526 = &cn527; } }
                    void * t528 = t525.code;
                    gm_b0_1 t529;
                    if (GM_PTR_TAGGED(t528)) {
                        ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t528))(t522, t523, t524);
                    } else {
                        t529 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t528)(t525.env, ccx526, NULL, t522, t523, t524);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb47:;
            }
            {
                {
                    uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t531 = (uint8_t)(t530 == ((uint8_t)5ULL));
                    if (!t531) {
                        goto gm_lb61;
                    }
                    {
                        memmove(((uint8_t *)&gm_l50), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 24));
                    gm_l51 = t532;
                    {
                        {
                            {
                                void * t533 = F.l0;
                                gm_t88rcucg1b7uk t534 = F.l2;
                                gm_f_kind_of_3jjrs0s((void *)&gm_l92, t533, GM_CONV(gm_csguankko4lmhd, t534));
                            }
                            uint8_t t535 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                            uint8_t t536 = (uint8_t)(t535 == ((uint8_t)10ULL));
                            if (!t536) {
                                goto gm_lb63;
                            }
                            gm_t88rcucg1b7uk t537 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l92) + 8) + 4));
                            gm_l52 = t537;
                            uint64_t t538 = gm_l51;
                            uint8_t t539 = (t538 > ((uint64_t)0ULL));
                            if (t539) {
                                gm_l93 = ((uint8_t)1);
                            } else {
                                uint64_t t540 = GM_LD(uint64_t, ((((uint8_t *)&gm_l50) + 8) + 8));
                                uint8_t t541 = (t540 > ((uint64_t)0ULL));
                                gm_l93 = t541;
                            }
                            uint8_t t542 = gm_l93;
                            if (t542) {
                                {
                                    void * t543 = F.l0;
                                    gm_t88rcucg1b7uk t544 = gm_l52;
                                    gm_tkaapcii86udk t545 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l50));
                                    gm_f_place_of_ta8gcm8_sso7d0d((void *)&gm_l95, (void *)NULL, cx, NULL, t543, &t545, t544);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t546 = (uint8_t)((((uint8_t *)&gm_l95))[16] != 0);
                                if (t546) {
                                    gm_tgbk6guhht10s t547 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l95));
                                    gm_l94 = t547;
                                } else {
                                    gm_closure t548 = gm_l7;
                                    gm_b16_8 t549;
                                    GM_ST(void *, (uint8_t *)&t549, (void *)(gm_ss496b65r9omj));
                                    GM_ST(uintptr_t, (uint8_t *)&t549 + 8, (uintptr_t)(5));
                                    gm_closure t550 = t548;
                                    gm_node *ccx551 = t550.cx;
                                    gm_node cn552; { gm_node *f = gm_find(cx, 587034433); if (f) { cn552 = *f; cn552.next = ccx551; ccx551 = &cn552; } }
                                    void * t553 = t550.code;
                                    gm_t08olq97rscn3 t554;
                                    if (GM_PTR_TAGGED(t553)) {
                                        t554 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t553))(t549);
                                    } else {
                                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t553)((void *)&t554, t550.env, ccx551, NULL, t549);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t554);
                                    goto gm_fdone;
                                }
                                gm_tgbk6guhht10s t555 = gm_l94;
                                gm_l96 = t555;
                                uint32_t t556 = GM_LD(uint32_t, ((uint8_t *)&gm_l96));
                                gm_l53 = t556;
                                int64_t t557 = GM_LD(int64_t, (((uint8_t *)&gm_l96) + 8));
                                gm_l54 = t557;
                                gm_closure t558 = gm_l6;
                                uint64_t t559 = gm_l4;
                                uint32_t t560 = gm_l53;
                                int64_t t561 = gm_l54;
                                gm_closure t562 = t558;
                                gm_node *ccx563 = t562.cx;
                                gm_node cn564; { gm_node *f = gm_find(cx, 587034433); if (f) { cn564 = *f; cn564.next = ccx563; ccx563 = &cn564; } }
                                void * t565 = t562.code;
                                gm_b0_1 t566;
                                if (GM_PTR_TAGGED(t565)) {
                                    ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t565))(t559, t560, t561);
                                } else {
                                    t566 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t565)(t562.env, ccx563, NULL, t559, t560, t561);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_closure t567 = gm_l5;
                            uint64_t t568 = gm_l4;
                            void * t569 = F.l0;
                            uint64_t t570 = GM_LD(uint64_t, (((uint8_t *)t569) + 496));
                            uint64_t r571; bool o572 = __builtin_add_overflow(t568, t570, &r571);
                            if (o572) gm_trap("integer overflow in `+`", gm_srchibrqtpmsqd9, 170, 17);
                            uint64_t t573 = r571;
                            uint64_t t574 = gm_l51;
                            unsigned __int128 t575 = (unsigned __int128)t574;
                            void * t576 = F.l0;
                            uint64_t t577 = GM_LD(uint64_t, (((uint8_t *)t576) + 496));
                            gm_closure t578 = t567;
                            gm_node *ccx579 = t578.cx;
                            void * t580 = t578.code;
                            gm_b0_1 t581;
                            if (GM_PTR_TAGGED(t580)) {
                                ((void (*)(uint64_t, unsigned __int128, uint64_t))GM_PTR_UNTAG(t580))(t573, t575, t577);
                            } else {
                                t581 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, unsigned __int128, uint64_t))t580)(t578.env, ccx579, NULL, t573, t575, t577);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&gm_l91, 0, sizeof gm_l91);
                                ((uint8_t *)&gm_l91)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l91 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb62;
                        }
gm_lb63:;
                        {
                            gm_closure t582 = gm_l7;
                            gm_b16_8 t583;
                            GM_ST(void *, (uint8_t *)&t583, (void *)(gm_ss496b65r9omj));
                            GM_ST(uintptr_t, (uint8_t *)&t583 + 8, (uintptr_t)(5));
                            gm_closure t584 = t582;
                            gm_node *ccx585 = t584.cx;
                            gm_node cn586; { gm_node *f = gm_find(cx, 587034433); if (f) { cn586 = *f; cn586.next = ccx585; ccx585 = &cn586; } }
                            void * t587 = t584.code;
                            gm_t08olq97rscn3 t588;
                            if (GM_PTR_TAGGED(t587)) {
                                t588 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t587))(t583);
                            } else {
                                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t587)((void *)&t588, t584.env, ccx585, NULL, t583);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t588);
                            goto gm_fdone;
                        }
                        gm_l91 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb62:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l91), 40);
                    }
                    goto gm_lb1;
                }
gm_lb61:;
            }
            {
                {
                    uint8_t t589 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t590 = (uint8_t)(t589 == ((uint8_t)11ULL));
                    if (!t590) {
                        goto gm_lb64;
                    }
                    uint32_t t591 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l55 = t591;
                    {
                        void * t592 = F.l0;
                        gm_t88rcucg1b7uk t593 = F.l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l98, t592, GM_CONV(gm_csguankko4lmhd, t593));
                    }
                    {
                        {
                            uint8_t t594 = GM_LD(uint8_t, (((uint8_t *)&gm_l98) + 0));
                            uint8_t t595 = (uint8_t)(t594 == ((uint8_t)16ULL));
                            if (!t595) {
                                goto gm_lb66;
                            }
                            gm_l97 = ((uint8_t)0);
                            goto gm_lb65;
                        }
gm_lb66:;
                        {
                            uint8_t t596 = GM_LD(uint8_t, (((uint8_t *)&gm_l98) + 0));
                            uint8_t t597 = (uint8_t)(t596 == ((uint8_t)13ULL));
                            if (!t597) {
                                goto gm_lb67;
                            }
                            gm_l97 = ((uint8_t)0);
                            goto gm_lb65;
                        }
gm_lb67:;
                        {
                            gm_l97 = ((uint8_t)1);
                            goto gm_lb65;
                        }
gm_lb68:;
                        gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 173, 16);
                    }
gm_lb65:;
                    uint8_t t598 = gm_l97;
                    if (t598) {
                        gm_closure t599 = gm_l7;
                        gm_b16_8 t600;
                        GM_ST(void *, (uint8_t *)&t600, (void *)(gm_seh5nimip6vkm));
                        GM_ST(uintptr_t, (uint8_t *)&t600 + 8, (uintptr_t)(14));
                        gm_closure t601 = t599;
                        gm_node *ccx602 = t601.cx;
                        gm_node cn603; { gm_node *f = gm_find(cx, 587034433); if (f) { cn603 = *f; cn603.next = ccx602; ccx602 = &cn603; } }
                        void * t604 = t601.code;
                        gm_t08olq97rscn3 t605;
                        if (GM_PTR_TAGGED(t604)) {
                            t605 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t604))(t600);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t604)((void *)&t605, t601.env, ccx602, NULL, t600);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t605);
                        goto gm_fdone;
                    }
                    void * t606 = F.l0;
                    uint8_t t607 = GM_LD(uint8_t, ((((uint8_t *)t606) + 432) + 4));
                    if (t607) {
                        void * t608 = F.l0;
                        uint32_t t609 = gm_l55;
                        int64_t t610 = gm_f_fn_cap_fdc4juu_sso7d0d((void *)NULL, cx, NULL, t608, t609);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_closure t611 = gm_l6;
                    uint64_t t612 = gm_l4;
                    void * t613 = F.l0;
                    uint32_t t614 = gm_l55;
                    uint32_t t615 = gm_f_fn_addr_sym_97cceca_sso7d0d((void *)NULL, cx, NULL, t613, t614);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t616 = F.l0;
                            uint32_t t617 = gm_l55;
                            uint8_t t618 = gm_f_is_plain_jfkjnot_sso7d0d((void *)NULL, cx, NULL, t616, t617);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t618) {
                                goto gm_lb70;
                            }
                            void * t619 = F.l0;
                            gm_t88rcucg1b7uk t620 = F.l2;
                            uint8_t t621 = gm_f_ptr_type_plain_fl1avt6_sso7d0d((void *)NULL, cx, NULL, t619, t620);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t622 = (uint8_t)!t621;
                            if (!t622) {
                                goto gm_lb70;
                            }
                            void * t623 = F.l0;
                            int64_t t624 = gm_f_fn_mark_vbegv26(t623);
                            gm_l99 = t624;
                            goto gm_lb69;
                        }
gm_lb70:;
                        gm_l99 = ((int64_t)0LL);
                    }
gm_lb69:;
                    int64_t t625 = gm_l99;
                    gm_closure t626 = t611;
                    gm_node *ccx627 = t626.cx;
                    gm_node cn628; { gm_node *f = gm_find(cx, 587034433); if (f) { cn628 = *f; cn628.next = ccx627; ccx627 = &cn628; } }
                    void * t629 = t626.code;
                    gm_b0_1 t630;
                    if (GM_PTR_TAGGED(t629)) {
                        ((void (*)(uint64_t, uint32_t, int64_t))GM_PTR_UNTAG(t629))(t612, t615, t625);
                    } else {
                        t630 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint32_t, int64_t))t629)(t626.env, ccx627, NULL, t612, t615, t625);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l57, 0, sizeof gm_l57);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    {
                        {
                            uint8_t t631 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t632 = (uint8_t)(t631 == ((uint8_t)12ULL));
                            if (!t632) {
                                goto gm_lb73;
                            }
                            goto gm_lb72;
                        }
gm_lb73:;
                        {
                            uint8_t t633 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t634 = (uint8_t)(t633 == ((uint8_t)13ULL));
                            if (!t634) {
                                goto gm_lb74;
                            }
                            goto gm_lb72;
                        }
gm_lb74:;
                        goto gm_lb71;
                    }
gm_lb72:;
                    {
                        gm_closure t635 = gm_l7;
                        gm_b16_8 t636;
                        GM_ST(void *, (uint8_t *)&t636, (void *)(gm_scfi9nfas054l));
                        GM_ST(uintptr_t, (uint8_t *)&t636 + 8, (uintptr_t)(16));
                        gm_closure t637 = t635;
                        gm_node *ccx638 = t637.cx;
                        gm_node cn639; { gm_node *f = gm_find(cx, 587034433); if (f) { cn639 = *f; cn639.next = ccx638; ccx638 = &cn639; } }
                        void * t640 = t637.code;
                        gm_t08olq97rscn3 t641;
                        if (GM_PTR_TAGGED(t640)) {
                            t641 = ((gm_t08olq97rscn3 (*)(gm_b16_8))GM_PTR_UNTAG(t640))(t636);
                        } else {
                            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t640)((void *)&t641, t637.env, ccx638, NULL, t636);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t641);
                        goto gm_fdone;
                    }
                }
gm_lb71:;
                gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 113, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l57), 40);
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
inline __attribute__((aligned(4))) void gm_f_value_data_46qj6g7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4) {
    struct gm_fr_value_data_46qj6g7 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* align */
    uint8_t gm_l4; /* constant */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 552u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tqgtd5gtgj65s gm_l8;
    {
        uint64_t t7 = gm_l3;
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l2;
        uint64_t t10 = gm_f_align_of_jdv3811((void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t11 = (t7 > t10 ? t7 : t10);
        uint8_t t12 = gm_l4;
        gm_tq7l3f0hgmam0 t13;
        gm_f_new_data_qpu3e5p((void *)&t13, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t13;
    }
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l5) + 64), t15);
    void * t16 = (void *)((uint8_t *)&F.l5);
    void * t17 = gm_l0;
    gm_t88rcucg1b7uk t18 = gm_l2;
    uint64_t t19 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t20 = (uint64_t)t19;
    gm_b0_1 t21 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t16, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    void * t22 = gm_l0;
    gm_t88rcucg1b7uk t23 = gm_l2;
    uint64_t t24 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = gm_l6;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t28 = (void *)((uint8_t *)&F.l5);
                        gm_b0_1 t29 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t28, ((uint8_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 27, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l7;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t31;
        }
    }
gm_lb1:;
    {
        void * t32 = gm_l0;
        gm_t88rcucg1b7uk t33 = gm_l2;
        void * t34 = (void *)((uint8_t *)&F.l5);
        gm_t6evimt84lndq t35 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
        gm_f_value_bytes_ejett7a((void *)&gm_l8, (void *)NULL, cx, NULL, t32, &t35, t33, t34, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t36) {
    } else {
        gm_t08olq97rscn3 t37 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l8) + 8));
        memset(&(*(gm_t8rvmr21gq30n *)gm_out), 0, sizeof (*(gm_t8rvmr21gq30n *)gm_out));
        ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        gm_tq7l3f0hgmam0 t38 = GM_LD(gm_tq7l3f0hgmam0, ((uint8_t *)&F.l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out))[0] = 0;
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 8), t38);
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
inline __attribute__((aligned(4))) void gm_f_value_data_46qj6g7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4) {
    struct gm_fr_value_data_46qj6g7 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* align */
    uint8_t gm_l4; /* constant */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 552u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tqgtd5gtgj65s gm_l8;
    {
        uint64_t t7 = gm_l3;
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l2;
        uint64_t t10 = gm_f_align_of_jdv3811_s8bq5vr((void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t11 = (t7 > t10 ? t7 : t10);
        uint8_t t12 = gm_l4;
        gm_tq7l3f0hgmam0 t13;
        gm_f_new_data_qpu3e5p_s8bq5vr((void *)&t13, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t13;
    }
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l5) + 64), t15);
    void * t16 = (void *)((uint8_t *)&F.l5);
    void * t17 = gm_l0;
    gm_t88rcucg1b7uk t18 = gm_l2;
    uint64_t t19 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t20 = (uint64_t)t19;
    gm_b0_1 t21 = gm_f_reserve_d1qo8mf_s8bq5vr((void *)NULL, cx, NULL, t16, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    void * t22 = gm_l0;
    gm_t88rcucg1b7uk t23 = gm_l2;
    uint64_t t24 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = gm_l6;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t28 = (void *)((uint8_t *)&F.l5);
                        gm_b0_1 t29 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t28, ((uint8_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 27, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l7;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t31;
        }
    }
gm_lb1:;
    {
        void * t32 = gm_l0;
        gm_t88rcucg1b7uk t33 = gm_l2;
        void * t34 = (void *)((uint8_t *)&F.l5);
        gm_t6evimt84lndq t35 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
        gm_f_value_bytes_ejett7a_s8bq5vr((void *)&gm_l8, (void *)NULL, cx, NULL, t32, &t35, t33, t34, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t36) {
    } else {
        gm_t08olq97rscn3 t37 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l8) + 8));
        memset(&(*(gm_t8rvmr21gq30n *)gm_out), 0, sizeof (*(gm_t8rvmr21gq30n *)gm_out));
        ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        gm_tq7l3f0hgmam0 t38 = GM_LD(gm_tq7l3f0hgmam0, ((uint8_t *)&F.l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out))[0] = 0;
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 8), t38);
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
inline __attribute__((aligned(4))) void gm_f_value_data_46qj6g7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4) {
    struct gm_fr_value_data_46qj6g7 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* align */
    uint8_t gm_l4; /* constant */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 552u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tqgtd5gtgj65s gm_l8;
    {
        uint64_t t7 = gm_l3;
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l2;
        uint64_t t10 = gm_f_align_of_jdv3811_sso7d0d((void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t11 = (t7 > t10 ? t7 : t10);
        uint8_t t12 = gm_l4;
        gm_tq7l3f0hgmam0 t13;
        gm_f_new_data_qpu3e5p_sso7d0d((void *)&t13, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t13;
    }
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l5) + 64), t15);
    void * t16 = (void *)((uint8_t *)&F.l5);
    void * t17 = gm_l0;
    gm_t88rcucg1b7uk t18 = gm_l2;
    uint64_t t19 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t20 = (uint64_t)t19;
    gm_b0_1 t21 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t16, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    void * t22 = gm_l0;
    gm_t88rcucg1b7uk t23 = gm_l2;
    uint64_t t24 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = gm_l6;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t28 = (void *)((uint8_t *)&F.l5);
                        gm_b0_1 t29 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t28, ((uint8_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srchibrqtpmsqd9, 27, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l7;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t31;
        }
    }
gm_lb1:;
    {
        void * t32 = gm_l0;
        gm_t88rcucg1b7uk t33 = gm_l2;
        void * t34 = (void *)((uint8_t *)&F.l5);
        gm_t6evimt84lndq t35 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
        gm_f_value_bytes_ejett7a_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t32, &t35, t33, t34, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t36) {
    } else {
        gm_t08olq97rscn3 t37 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l8) + 8));
        memset(&(*(gm_t8rvmr21gq30n *)gm_out), 0, sizeof (*(gm_t8rvmr21gq30n *)gm_out));
        ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        gm_tq7l3f0hgmam0 t38 = GM_LD(gm_tq7l3f0hgmam0, ((uint8_t *)&F.l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out))[0] = 0;
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)&(*(gm_t8rvmr21gq30n *)gm_out) + 8), t38);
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
