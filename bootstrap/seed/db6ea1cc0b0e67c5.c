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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3tk35cb5co_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfjkh3t2qbp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kosnoascdlb_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; } gm_t724v60om7sh5;
typedef struct { uint8_t f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; gm_t9805qtonbsag f6; gm_t9qkh0rsooc8d f7; uint8_t pe[3]; } gm_t7g88i52rrtm5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t724v60om7sh5) == 5 && _Alignof(gm_t724v60om7sh5) == 1 && offsetof(gm_t724v60om7sh5, f0) == 0 && offsetof(gm_t724v60om7sh5, f1) == 1 && offsetof(gm_t724v60om7sh5, f2) == 2 && offsetof(gm_t724v60om7sh5, f3) == 3 && offsetof(gm_t724v60om7sh5, f4) == 4, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_t7g88i52rrtm5) == 24 && _Alignof(gm_t7g88i52rrtm5) == 4 && offsetof(gm_t7g88i52rrtm5, f0) == 0 && offsetof(gm_t7g88i52rrtm5, f1) == 1 && offsetof(gm_t7g88i52rrtm5, f2) == 2 && offsetof(gm_t7g88i52rrtm5, f3) == 3 && offsetof(gm_t7g88i52rrtm5, f4) == 4 && offsetof(gm_t7g88i52rrtm5, f5) == 8 && offsetof(gm_t7g88i52rrtm5, f6) == 12 && offsetof(gm_t7g88i52rrtm5, f7) == 20, "layout of `FmtSpec`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; uint8_t f2; uint8_t pe[7]; } gm_tj632li0vm9id;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_tj632li0vm9id) == 104 && _Alignof(gm_tj632li0vm9id) == 8 && offsetof(gm_tj632li0vm9id, f0) == 0 && offsetof(gm_tj632li0vm9id, f1) == 48 && offsetof(gm_tj632li0vm9id, f2) == 96, "layout of `(lo: Int, hi: Int, inclusive: bool)`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; void * v1; gm_tj632li0vm9id v2; void * v3; void * v4; void * v5; gm_ttggq7ng4kp3p v6; gm_b16_8 v7; gm_b16_8 v8; } f1; } gm_tvuahu231phf3;
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tvuahu231phf3 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_teod1ak6paval;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tvuahu231phf3) == 112 && _Alignof(gm_tvuahu231phf3) == 8 && offsetof(gm_tvuahu231phf3, f0) == 0 && offsetof(gm_tvuahu231phf3, f1) == 8, "layout of `PatKind`");
_Static_assert(sizeof(gm_teod1ak6paval) == 136 && _Alignof(gm_teod1ak6paval) == 8 && offsetof(gm_teod1ak6paval, f0) == 0 && offsetof(gm_teod1ak6paval, f1) == 8 && offsetof(gm_teod1ak6paval, f2) == 120, "layout of `Pat`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_any_child_ffc8h1k {
    gm_frame h;
    gm_closure l1; /* pred */
    uint8_t l2; /* found */
    uint8_t ret;
};
struct gm_fr_binop_symbol_9ijp0eo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_block_children_r2qinti {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_conds_children_3kg6846 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_default_spec_9ntjq2s {
    gm_frame h;
    gm_t7g88i52rrtm5 ret;
};
struct gm_fr_fn_b35fo2o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_dob8p5q {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_j96r63t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_each_child_fm49s73 {
    gm_frame h;
    gm_t710lsrq1m8gk l40; /* w */
    gm_tsth9qu1dv0g3 l55; /* callee */
    gm_t710lsrq1m8gk l71; /* x */
    gm_b0_1 ret;
};
struct gm_fr_for_each_subpat_arlrtrm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_default_spec_cdd8jng {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_integer_kind_k6vulah {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_lane_scalar_hgnqjfe {
    gm_frame h;
    gm_t15hmfia7l7vj ret;
};
struct gm_fr_len_binop_cm50s9c {
    gm_frame h;
    gm_ts6oqppjh0ba3 ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_mk_pat_hr2l6c4 {
    gm_frame h;
    gm_tvuahu231phf3 l1; /* kind */
    void * ret;
};
struct gm_fr_pat_children_e3peovr {
    gm_frame h;
    gm_closure l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_sys_name_pcdoujk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_untyped_float_m6lbr0g {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    gm_t2utdmquh0c0o ret;
};
struct gm_fr_visit_terhk74 {
    gm_frame h;
    gm_closure l1; /* f */
    gm_b0_1 ret;
};
inline bool gm_eq0uniqjhmri(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint8_t gm_f_any_child_ffc8h1k(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_symbol_9ijp0eo(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) void gm_f_block_children_r2qinti(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_conds_children_3kg6846(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_default_spec_9ntjq2s(void *gm_out);
__attribute__((aligned(4))) gm_t7g88i52rrtm5 gm_f_default_spec_9ntjq2s_c(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_b35fo2o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_dob8p5q(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_is_default_spec_cdd8jng(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_kind_k6vulah(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_t15hmfia7l7vj gm_f_lane_scalar_hgnqjfe(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_ts6oqppjh0ba3 gm_f_len_binop_cm50s9c(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_u1gvj7k(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_u1gvj7k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_pat_children_e3peovr(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_sys_name_pcdoujk(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1);
extern const gm_k3tk35cb5co_t gm_k3tk35cb5co[1] __attribute__((aligned(8)));
extern const gm_kfjkh3t2qbp_t gm_kfjkh3t2qbp[1] __attribute__((aligned(8)));
extern const gm_kosnoascdlb_t gm_kosnoascdlb[1] __attribute__((aligned(8)));
extern const uint8_t gm_s02ru83e3fffc[3];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1pfh89airaa0[13];
extern const uint8_t gm_s26ul1d5snk55[9];
extern const uint8_t gm_s2jvv6mjt9vs3[13];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s4g3cajt15dmi[3];
extern const uint8_t gm_s4jhjvgae4896[13];
extern const uint8_t gm_s59a022mrijic[9];
extern const uint8_t gm_s65khs4s753q2[11];
extern const uint8_t gm_s6f0l2e1iha9i[8];
extern const uint8_t gm_s6s96daqmhcs9[2];
extern const uint8_t gm_s78m4481dj77r[9];
extern const uint8_t gm_s7ri8monh3c4h[8];
extern const uint8_t gm_s84p47580vnhr[12];
extern const uint8_t gm_s86kdga2ul6h4[9];
extern const uint8_t gm_s8o3vqolbfl8t[11];
extern const uint8_t gm_s9819enjtsd7t[10];
extern const uint8_t gm_s9hi985r6f61m[3];
extern const uint8_t gm_sa669t7kcvnjd[13];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_saamkuuf6jrtf[8];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sal1kdi1rij5t[10];
extern const uint8_t gm_sb641udihu5hs[10];
extern const uint8_t gm_sbgj0biroecr0[13];
extern const uint8_t gm_sd9o9rh5qe8e7[11];
extern const uint8_t gm_sdtlgdl6ed52a[14];
extern const uint8_t gm_se3l2nlomk2pj[9];
extern const uint8_t gm_seajfhgtfmhv7[12];
extern const uint8_t gm_sed3elknidrs3[11];
extern const uint8_t gm_sf5jsgjp29cqn[14];
extern const uint8_t gm_sfbjh3dq66kkg[17];
extern const uint8_t gm_sfcjpmkuggqo3[10];
extern const uint8_t gm_sfd9hctnph9ef[12];
extern const uint8_t gm_sfku76mf5fn5d[9];
extern const uint8_t gm_shegcik3mpeut[12];
extern const uint8_t gm_shog0h99m5q6p[14];
extern const uint8_t gm_si62ejtp0vbct[3];
extern const uint8_t gm_si8jv2q8d22kl[10];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sik1l49uru5dh[13];
extern const uint8_t gm_siph7o6oug1g2[14];
extern const uint8_t gm_siqaapb0mqsrg[14];
extern const uint8_t gm_sj49v74ko3ghf[15];
extern const uint8_t gm_sk0bnuggr6sri[14];
extern const uint8_t gm_sk1d0v1onojc1[8];
extern const uint8_t gm_sk77bvr488rq3[10];
extern const uint8_t gm_skk6lm5m17t6v[11];
extern const uint8_t gm_skm4ndn7op5l5[14];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_skqa2fjpbsodp[9];
extern const uint8_t gm_skti0sb80pmgp[12];
extern const uint8_t gm_slginip33cenb[14];
extern const uint8_t gm_slkubuckp49ih[12];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_smatmsv0oedot[8];
extern const uint8_t gm_smerqm8g793l6[2];
extern const uint8_t gm_smfprcpea3ibe[10];
extern const uint8_t gm_smvhngj8mlfjc[13];
extern const uint8_t gm_sp8bmcd3m68n6[7];
extern const uint8_t gm_sqllcl53lfq39[10];
extern const char gm_srcod98slk3vnra[];
extern const uint8_t gm_ssj8r83l87dr2[16];
extern const uint8_t gm_sso3tuh819o23[9];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_stclkv4qnta30[9];
extern const uint8_t gm_stl47boisb31o[11];
extern const uint8_t gm_su6ipjjrnjs7p[10];
extern const uint8_t gm_suno9ilftpfht[12];
extern const uint8_t gm_sv1bu4l4kq188[8];
extern const uint8_t gm_sv9p44pp2n1jk[10];
extern const uint8_t gm_svkvl31jmj9ne[12];
inline bool gm_eq0uniqjhmri(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) uint8_t gm_f_any_child_ffc8h1k(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_any_child_ffc8h1k F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    F.l2 = ((uint8_t)0);
    void * t2 = gm_l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_dob8p5q, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t4 = F.l2;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_b35fo2o(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_b35fo2o F;
    void * gm_l0; /* q */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_closure t3 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_pat_children_e3peovr *)((&F.h)->up))->l1));
    gm_f_pat_children_e3peovr(t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_dob8p5q(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_dob8p5q F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_any_child_ffc8h1k *)((&F.h)->up))->l2));
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_any_child_ffc8h1k *)((&F.h)->up))->l1));
        void * t5 = gm_l0;
        gm_closure t6 = t4;
        gm_node *ccx7 = t6.cx;
        void * t8 = t6.code;
        uint8_t t9;
        if (GM_PTR_TAGGED(t8)) {
            t9 = ((uint8_t (*)(void *))GM_PTR_UNTAG(t8))(t5);
        } else {
            t9 = ((uint8_t (*)(void *, gm_node *, gm_node *, void *))t8)(t6.env, ccx7, NULL, t5);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_any_child_ffc8h1k *)((&F.h)->up))->l2), t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_j96r63t F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_closure t3 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_visit_terhk74 *)((&F.h)->up))->l1));
    gm_f_visit_terhk74(t2, t3);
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3tk35cb5co)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2_s3ehn79((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3tk35cb5co)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2_s8bq5vr((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3tk35cb5co)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3tk35cb5co)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tvuahu231phf3 t4 = GM_LD(gm_tvuahu231phf3, ((uint8_t *)&F.l1));
    gm_teod1ak6paval t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tvuahu231phf3, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kosnoascdlb)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tvuahu231phf3 t4 = GM_LD(gm_tvuahu231phf3, ((uint8_t *)&F.l1));
    gm_teod1ak6paval t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tvuahu231phf3, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kosnoascdlb)));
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
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_untyped_float_m6lbr0g F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_u1gvj7k((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfjkh3t2qbp)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t2utdmquh0c0o *)gm_out), 0, sizeof (*(gm_t2utdmquh0c0o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_untyped_float_m6lbr0g F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_u1gvj7k_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfjkh3t2qbp)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t2utdmquh0c0o *)gm_out), 0, sizeof (*(gm_t2utdmquh0c0o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_visit_terhk74 F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_closure t2 = F.l1;
    void * t3 = gm_l0;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(void *))GM_PTR_UNTAG(t6))(t3);
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_j96r63t, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t8, t9);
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
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) uint8_t gm_f_any_child_ffc8h1k(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_binop_symbol_9ijp0eo(gm_ts6oqppjh0ba3 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_binop_symbol_9ijp0eo F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 318u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sajhum9b4nr96));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(1));
            gm_l1 = t19;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
            if (!t21) {
                goto gm_lb3;
            }
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_skolmnfc0ccbd));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(1));
            gm_l1 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s6s96daqmhcs9));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
            gm_l1 = t25;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
            if (!t27) {
                goto gm_lb5;
            }
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_si62ejtp0vbct));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
            gm_l1 = t28;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)4ULL));
            if (!t30) {
                goto gm_lb6;
            }
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_st3ja0nqi37bv));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
            gm_l1 = t31;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)5ULL));
            if (!t33) {
                goto gm_lb7;
            }
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_siamquc19uikr));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(1));
            gm_l1 = t34;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)6ULL));
            if (!t36) {
                goto gm_lb8;
            }
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s9hi985r6f61m));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
            gm_l1 = t37;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)7ULL));
            if (!t39) {
                goto gm_lb9;
            }
            gm_b16_8 t40;
            GM_ST(void *, (uint8_t *)&t40, (void *)(gm_smerqm8g793l6));
            GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(1));
            gm_l1 = t40;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)8ULL));
            if (!t42) {
                goto gm_lb10;
            }
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s2u5posfkbgnq));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(1));
            gm_l1 = t43;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)9ULL));
            if (!t45) {
                goto gm_lb11;
            }
            gm_b16_8 t46;
            GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sa831sfid0hf3));
            GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(1));
            gm_l1 = t46;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)10ULL));
            if (!t48) {
                goto gm_lb12;
            }
            gm_b16_8 t49;
            GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s1f440st4mnkp));
            GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(1));
            gm_l1 = t49;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)11ULL));
            if (!t51) {
                goto gm_lb13;
            }
            gm_b16_8 t52;
            GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s4g3cajt15dmi));
            GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
            gm_l1 = t52;
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)12ULL));
            if (!t54) {
                goto gm_lb14;
            }
            gm_b16_8 t55;
            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sm5be4659ulci));
            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(1));
            gm_l1 = t55;
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)13ULL));
            if (!t57) {
                goto gm_lb15;
            }
            gm_b16_8 t58;
            GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s02ru83e3fffc));
            GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(2));
            gm_l1 = t58;
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 362, 48);
    }
gm_lb1:;
    gm_b16_8 t59 = gm_l1;
    F.ret = t59;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_block_children_r2qinti(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_block_children_r2qinti F;
    void * gm_l0; /* b */
    gm_closure gm_l1; /* f */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_trcmmd12cefb1 gm_l4; /* s */
    void * gm_l5; /* x */
    void * gm_l6; /* x */
    void * gm_l7; /* p */
    void * gm_l8; /* v */
    gm_b16_8 gm_l9; /* ps */
    void * gm_l10; /* v */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    void * gm_l13; /* p */
    void * gm_l14; /* x */
    void * gm_l15; /* x */
    void * gm_l16; /* x */
    void * gm_l17; /* t */
    GM_STACK_CHECK(&F, 996u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t26 = gm_l0;
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)t26));
    gm_l2 = t27;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l3;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t33 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t31) + (uintptr_t)t33 * 32), 32);
                        {
                            {
                                uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                                if (!t35) {
                                    goto gm_lb7;
                                }
                                uint8_t t36 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 8)) != 0);
                                if (t36) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                                if (!t38) {
                                    goto gm_lb8;
                                }
                                uint8_t t39 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 8)) != 0);
                                if (!t39) {
                                    goto gm_lb8;
                                }
                                void * t40 = GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 8));
                                gm_l5 = t40;
                                gm_closure t41 = gm_l1;
                                void * t42 = gm_l5;
                                gm_closure t43 = t41;
                                gm_node *ccx44 = t43.cx;
                                void * t45 = t43.code;
                                gm_b0_1 t46;
                                if (GM_PTR_TAGGED(t45)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t45))(t42);
                                } else {
                                    t46 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t45)(t43.env, ccx44, NULL, t42);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
                                if (!t48) {
                                    goto gm_lb9;
                                }
                                void * t49 = GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 16));
                                gm_l6 = t49;
                                gm_closure t50 = gm_l1;
                                void * t51 = gm_l6;
                                gm_closure t52 = t50;
                                gm_node *ccx53 = t52.cx;
                                void * t54 = t52.code;
                                gm_b0_1 t55;
                                if (GM_PTR_TAGGED(t54)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t54))(t51);
                                } else {
                                    t55 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t54)(t52.env, ccx53, NULL, t51);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)2ULL));
                                if (!t57) {
                                    goto gm_lb10;
                                }
                                void * t58 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
                                gm_l7 = t58;
                                void * t59 = GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 8));
                                gm_l8 = t59;
                                gm_closure t60 = gm_l1;
                                void * t61 = gm_l7;
                                gm_closure t62 = t60;
                                gm_node *ccx63 = t62.cx;
                                void * t64 = t62.code;
                                gm_b0_1 t65;
                                if (GM_PTR_TAGGED(t64)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t64))(t61);
                                } else {
                                    t65 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t64)(t62.env, ccx63, NULL, t61);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_closure t66 = gm_l1;
                                void * t67 = gm_l8;
                                gm_closure t68 = t66;
                                gm_node *ccx69 = t68.cx;
                                void * t70 = t68.code;
                                gm_b0_1 t71;
                                if (GM_PTR_TAGGED(t70)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t70))(t67);
                                } else {
                                    t71 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t70)(t68.env, ccx69, NULL, t67);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
                                if (!t73) {
                                    goto gm_lb11;
                                }
                                gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                                gm_l9 = t74;
                                void * t75 = GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 16));
                                gm_l10 = t75;
                                gm_b16_8 t76 = gm_l9;
                                gm_l11 = t76;
                                gm_l12 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t77 = gm_l12;
                                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                        uint8_t t79 = (t77 < t78);
                                        if (!t79) {
                                            goto gm_lb12;
                                        }
                                        {
                                            void * t80 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                            uint64_t t82 = gm_l12;
                                            {
                                                {
                                                    void * t83 = GM_LD(void *, (((uint8_t *)t80) + (uintptr_t)t82 * 8));
                                                    gm_l13 = t83;
                                                    {
                                                        {
                                                            uint8_t t84 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
                                                            if (!t84) {
                                                                goto gm_lb18;
                                                            }
                                                            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                            gm_l14 = t85;
                                                            gm_closure t86 = gm_l1;
                                                            void * t87 = gm_l14;
                                                            gm_closure t88 = t86;
                                                            gm_node *ccx89 = t88.cx;
                                                            void * t90 = t88.code;
                                                            gm_b0_1 t91;
                                                            if (GM_PTR_TAGGED(t90)) {
                                                                ((void (*)(void *))GM_PTR_UNTAG(t90))(t87);
                                                            } else {
                                                                t91 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t90)(t88.env, ccx89, NULL, t87);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb17;
                                                        }
gm_lb18:;
                                                    }
gm_lb17:;
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 755, 17);
                                            }
gm_lb15:;
                                        }
gm_lb14:;
                                        uint64_t t92 = gm_l12;
                                        uint64_t t93 = (uint64_t)((uint64_t)t92 + (uint64_t)((uint64_t)1ULL));
                                        gm_l12 = t93;
                                    }
                                }
gm_lb12:;
                                gm_closure t94 = gm_l1;
                                void * t95 = gm_l10;
                                gm_closure t96 = t94;
                                gm_node *ccx97 = t96.cx;
                                void * t98 = t96.code;
                                gm_b0_1 t99;
                                if (GM_PTR_TAGGED(t98)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t98))(t95);
                                } else {
                                    t99 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t98)(t96.env, ccx97, NULL, t95);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                {
                                    {
                                        uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                        uint8_t t101 = (uint8_t)(t100 == ((uint8_t)4ULL));
                                        if (!t101) {
                                            goto gm_lb21;
                                        }
                                        void * t102 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
                                        gm_l15 = t102;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    {
                                        uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                        uint8_t t104 = (uint8_t)(t103 == ((uint8_t)5ULL));
                                        if (!t104) {
                                            goto gm_lb22;
                                        }
                                        void * t105 = GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 8));
                                        gm_l15 = t105;
                                        goto gm_lb20;
                                    }
gm_lb22:;
                                    goto gm_lb19;
                                }
gm_lb20:;
                                gm_closure t106 = gm_l1;
                                void * t107 = gm_l15;
                                gm_closure t108 = t106;
                                gm_node *ccx109 = t108.cx;
                                void * t110 = t108.code;
                                gm_b0_1 t111;
                                if (GM_PTR_TAGGED(t110)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t110))(t107);
                                } else {
                                    t111 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t110)(t108.env, ccx109, NULL, t107);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 746, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 745, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t112 = gm_l3;
            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t113;
        }
    }
gm_lb1:;
    {
        {
            void * t114 = gm_l0;
            uint8_t t115 = (uint8_t)(GM_LD(void *, (((uint8_t *)t114) + 16)) != 0);
            if (!t115) {
                goto gm_lb24;
            }
            void * t116 = GM_LD(void *, (((uint8_t *)t114) + 16));
            gm_l17 = t116;
            gm_closure t117 = gm_l1;
            void * t118 = gm_l17;
            gm_closure t119 = t117;
            gm_node *ccx120 = t119.cx;
            void * t121 = t119.code;
            gm_b0_1 t122;
            if (GM_PTR_TAGGED(t121)) {
                ((void (*)(void *))GM_PTR_UNTAG(t121))(t118);
            } else {
                t122 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t121)(t119.env, ccx120, NULL, t118);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb23;
        }
gm_lb24:;
    }
gm_lb23:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_conds_children_3kg6846(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_conds_children_3kg6846 F;
    gm_b16_8 gm_l0; /* cond */
    gm_closure gm_l1; /* f */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tlr9dp305htm7 gm_l4; /* c */
    void * gm_l5; /* x */
    void * gm_l6; /* p */
    void * gm_l7; /* v */
    GM_STACK_CHECK(&F, 373u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t10 = gm_l0;
    gm_l2 = t10;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t14) + (uintptr_t)t16 * 24), 24);
                        {
                            {
                                uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                void * t19 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
                                gm_l5 = t19;
                                gm_closure t20 = gm_l1;
                                void * t21 = gm_l5;
                                gm_closure t22 = t20;
                                gm_node *ccx23 = t22.cx;
                                void * t24 = t22.code;
                                gm_b0_1 t25;
                                if (GM_PTR_TAGGED(t24)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t24))(t21);
                                } else {
                                    t25 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t24)(t22.env, ccx23, NULL, t21);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)1ULL));
                                if (!t27) {
                                    goto gm_lb8;
                                }
                                void * t28 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
                                gm_l6 = t28;
                                void * t29 = GM_LD(void *, ((((uint8_t *)&gm_l4) + 8) + 8));
                                gm_l7 = t29;
                                void * t30 = gm_l6;
                                gm_closure t31 = gm_l1;
                                gm_f_pat_children_e3peovr(t30, t31);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_closure t32 = gm_l1;
                                void * t33 = gm_l7;
                                gm_closure t34 = t32;
                                gm_node *ccx35 = t34.cx;
                                void * t36 = t34.code;
                                gm_b0_1 t37;
                                if (GM_PTR_TAGGED(t36)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t36))(t33);
                                } else {
                                    t37 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t36)(t34.env, ccx35, NULL, t33);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 768, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 767, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t38 = gm_l3;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t39;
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
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_default_spec_9ntjq2s(void *gm_out) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_default_spec_9ntjq2s F;
    GM_STACK_CHECK_SHALLOW(&F, 10u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9805qtonbsag t2;
    memset(&t2, 0, sizeof t2);
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)0ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 6, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 21, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 22, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 0), ((uint8_t)32ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 1), t3);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 2), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 3), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 4), ((uint8_t)0));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 8), ((uint32_t)0ULL));
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 12), t2);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&(*(gm_t7g88i52rrtm5 *)gm_out) + 20), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t7g88i52rrtm5 gm_f_default_spec_9ntjq2s_c(void) { gm_t7g88i52rrtm5 gm_r; gm_f_default_spec_9ntjq2s(&gm_r); return gm_r; }
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_b35fo2o(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_dob8p5q(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_for_each_child_fm49s73 F;
    void * gm_l0; /* e */
    gm_closure gm_l1; /* f */
    void * gm_l2; /* a */
    void * gm_l3; /* a */
    void * gm_l4; /* a */
    void * gm_l5; /* a */
    void * gm_l6; /* a */
    void * gm_l7; /* a */
    void * gm_l8; /* a */
    void * gm_l9; /* a */
    void * gm_l10; /* a */
    gm_tao63pk3r18v5 gm_l11; /* sl */
    void * gm_l12; /* x */
    void * gm_l13; /* x */
    void * gm_l14; /* a */
    void * gm_l15; /* a */
    void * gm_l16; /* a */
    gm_t3dcoc7077t1q gm_l17; /* x */
    gm_t083kd7b1kkag gm_l18; /* x */
    void * gm_l19; /* a */
    void * gm_l20; /* a */
    void * gm_l21; /* k */
    void * gm_l22; /* v */
    void * gm_l23; /* k */
    void * gm_l24; /* a */
    void * gm_l25; /* b */
    void * gm_l26; /* a */
    void * gm_l27; /* b */
    void * gm_l28; /* a */
    void * gm_l29; /* b */
    void * gm_l30; /* a */
    void * gm_l31; /* b */
    void * gm_l32; /* a */
    void * gm_l33; /* b */
    void * gm_l34; /* s */
    gm_b16_8 gm_l35; /* arms */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l38; /* a */
    void * gm_l39; /* g */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    gm_t4lnf71mruqpt gm_l43; /* h */
    void * gm_l44; /* x */
    void * gm_l45; /* x */
    void * gm_l46; /* x */
    gm_b16_8 gm_l47; /* args */
    uint64_t gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* i */
    gm_tandvbt63uk7n gm_l51; /* x */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* i */
    gm_b16_8 gm_l56; /* args */
    void * gm_l57; /* c */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* i */
    gm_b16_8 gm_l61; /* xs */
    gm_b16_8 gm_l62; /* xs */
    uint64_t gm_l63; /* <tmp> */
    uint64_t gm_l64; /* <tmp> */
    uint64_t gm_l65; /* i */
    gm_ttggq7ng4kp3p gm_l66; /* v */
    void * gm_l67; /* p */
    void * gm_l68; /* b */
    gm_trl2khmuphncd gm_l69; /* x */
    void * gm_l70; /* e2 */
    void * gm_l72; /* st */
    gm_teo9d4mncjfdu gm_l73; /* x */
    void * gm_l74; /* v */
    void * gm_l75; /* w */
    void * gm_l76; /* x */
    void * gm_l77; /* t */
    uint64_t gm_l78; /* <tmp> */
    uint64_t gm_l79; /* <tmp> */
    uint64_t gm_l80; /* i */
    void * gm_l81; /* w */
    void * gm_l82; /* x */
    void * gm_l83; /* a */
    GM_STACK_CHECK(&F, 5007u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t114 = gm_l0;
        {
            {
                {
                    {
                        {
                            uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t116 = (uint8_t)(t115 == ((uint8_t)18ULL));
                            if (!t116) {
                                goto gm_lb4;
                            }
                            void * t117 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t117;
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t118 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t119 = (uint8_t)(t118 == ((uint8_t)24ULL));
                            if (!t119) {
                                goto gm_lb5;
                            }
                            void * t120 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t120;
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)25ULL));
                            if (!t122) {
                                goto gm_lb6;
                            }
                            void * t123 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t123;
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t124 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t125 = (uint8_t)(t124 == ((uint8_t)26ULL));
                            if (!t125) {
                                goto gm_lb7;
                            }
                            void * t126 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t126;
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t127 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t128 = (uint8_t)(t127 == ((uint8_t)40ULL));
                            if (!t128) {
                                goto gm_lb8;
                            }
                            void * t129 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t129;
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t130 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)38ULL));
                            if (!t131) {
                                goto gm_lb9;
                            }
                            void * t132 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t132;
                            goto gm_lb3;
                        }
gm_lb9:;
                        {
                            uint8_t t133 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)53ULL));
                            if (!t134) {
                                goto gm_lb10;
                            }
                            void * t135 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t135;
                            goto gm_lb3;
                        }
gm_lb10:;
                        {
                            uint8_t t136 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t137 = (uint8_t)(t136 == ((uint8_t)22ULL));
                            if (!t137) {
                                goto gm_lb11;
                            }
                            void * t138 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t138;
                            goto gm_lb3;
                        }
gm_lb11:;
                        {
                            uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)23ULL));
                            if (!t140) {
                                goto gm_lb12;
                            }
                            void * t141 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l2 = t141;
                            goto gm_lb3;
                        }
gm_lb12:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    gm_closure t142 = gm_l1;
                    void * t143 = gm_l2;
                    gm_closure t144 = t142;
                    gm_node *ccx145 = t144.cx;
                    void * t146 = t144.code;
                    gm_b0_1 t147;
                    if (GM_PTR_TAGGED(t146)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t146))(t143);
                    } else {
                        t147 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t146)(t144.env, ccx145, NULL, t143);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t148 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)21ULL));
                    if (!t149) {
                        goto gm_lb13;
                    }
                    memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t114) + 8) + 8), 32);
                    gm_closure t150 = gm_l1;
                    void * t151 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    gm_closure t152 = t150;
                    gm_node *ccx153 = t152.cx;
                    void * t154 = t152.code;
                    gm_b0_1 t155;
                    if (GM_PTR_TAGGED(t154)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t154))(t151);
                    } else {
                        t155 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t154)(t152.env, ccx153, NULL, t151);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t156 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l11) + 8)) != 0);
                            if (!t156) {
                                goto gm_lb15;
                            }
                            void * t157 = GM_LD(void *, (((uint8_t *)&gm_l11) + 8));
                            gm_l12 = t157;
                            gm_closure t158 = gm_l1;
                            void * t159 = gm_l12;
                            gm_closure t160 = t158;
                            gm_node *ccx161 = t160.cx;
                            void * t162 = t160.code;
                            gm_b0_1 t163;
                            if (GM_PTR_TAGGED(t162)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t162))(t159);
                            } else {
                                t163 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t162)(t160.env, ccx161, NULL, t159);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                    }
gm_lb14:;
                    {
                        {
                            uint8_t t164 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l11) + 16)) != 0);
                            if (!t164) {
                                goto gm_lb17;
                            }
                            void * t165 = GM_LD(void *, (((uint8_t *)&gm_l11) + 16));
                            gm_l13 = t165;
                            gm_closure t166 = gm_l1;
                            void * t167 = gm_l13;
                            gm_closure t168 = t166;
                            gm_node *ccx169 = t168.cx;
                            void * t170 = t168.code;
                            gm_b0_1 t171;
                            if (GM_PTR_TAGGED(t170)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t170))(t167);
                            } else {
                                t171 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t170)(t168.env, ccx169, NULL, t167);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                    }
gm_lb16:;
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t172 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)30ULL));
                    if (!t173) {
                        goto gm_lb18;
                    }
                    void * t174 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                    gm_l14 = t174;
                    gm_closure t175 = gm_l1;
                    void * t176 = gm_l14;
                    gm_closure t177 = t175;
                    gm_node *ccx178 = t177.cx;
                    void * t179 = t177.code;
                    gm_b0_1 t180;
                    if (GM_PTR_TAGGED(t179)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t179))(t176);
                    } else {
                        t180 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t179)(t177.env, ccx178, NULL, t176);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t181 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)33ULL));
                    if (!t182) {
                        goto gm_lb19;
                    }
                    void * t183 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                    gm_l15 = t183;
                    gm_closure t184 = gm_l1;
                    void * t185 = gm_l15;
                    gm_closure t186 = t184;
                    gm_node *ccx187 = t186.cx;
                    void * t188 = t186.code;
                    gm_b0_1 t189;
                    if (GM_PTR_TAGGED(t188)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t188))(t185);
                    } else {
                        t189 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t188)(t186.env, ccx187, NULL, t185);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t190 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t191 = (uint8_t)(t190 == ((uint8_t)41ULL));
                    if (!t191) {
                        goto gm_lb20;
                    }
                    void * t192 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l16 = t192;
                    gm_closure t193 = gm_l1;
                    void * t194 = gm_l16;
                    gm_closure t195 = t193;
                    gm_node *ccx196 = t195.cx;
                    void * t197 = t195.code;
                    gm_b0_1 t198;
                    if (GM_PTR_TAGGED(t197)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t197))(t194);
                    } else {
                        t198 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t197)(t195.env, ccx196, NULL, t194);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t199 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)42ULL));
                    if (!t200) {
                        goto gm_lb21;
                    }
                    memmove(((uint8_t *)&gm_l17), ((((uint8_t *)t114) + 8) + 8), 24);
                    gm_closure t201 = gm_l1;
                    void * t202 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    gm_closure t203 = t201;
                    gm_node *ccx204 = t203.cx;
                    void * t205 = t203.code;
                    gm_b0_1 t206;
                    if (GM_PTR_TAGGED(t205)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t205))(t202);
                    } else {
                        t206 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t205)(t203.env, ccx204, NULL, t202);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t207 = gm_l1;
                    void * t208 = GM_LD(void *, (((uint8_t *)&gm_l17) + 16));
                    gm_closure t209 = t207;
                    gm_node *ccx210 = t209.cx;
                    void * t211 = t209.code;
                    gm_b0_1 t212;
                    if (GM_PTR_TAGGED(t211)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t211))(t208);
                    } else {
                        t212 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t211)(t209.env, ccx210, NULL, t208);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t213 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t214 = (uint8_t)(t213 == ((uint8_t)43ULL));
                    if (!t214) {
                        goto gm_lb22;
                    }
                    memmove(((uint8_t *)&gm_l18), ((((uint8_t *)t114) + 8) + 8), 24);
                    gm_closure t215 = gm_l1;
                    void * t216 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    gm_closure t217 = t215;
                    gm_node *ccx218 = t217.cx;
                    void * t219 = t217.code;
                    gm_b0_1 t220;
                    if (GM_PTR_TAGGED(t219)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t219))(t216);
                    } else {
                        t220 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t219)(t217.env, ccx218, NULL, t216);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)19ULL));
                    if (!t222) {
                        goto gm_lb23;
                    }
                    void * t223 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l19 = t223;
                    gm_closure t224 = gm_l1;
                    void * t225 = gm_l19;
                    gm_closure t226 = t224;
                    gm_node *ccx227 = t226.cx;
                    void * t228 = t226.code;
                    gm_b0_1 t229;
                    if (GM_PTR_TAGGED(t228)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t228))(t225);
                    } else {
                        t229 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t228)(t226.env, ccx227, NULL, t225);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t230 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)52ULL));
                    if (!t231) {
                        goto gm_lb24;
                    }
                    void * t232 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                    gm_l20 = t232;
                    gm_closure t233 = gm_l1;
                    void * t234 = gm_l20;
                    gm_closure t235 = t233;
                    gm_node *ccx236 = t235.cx;
                    void * t237 = t235.code;
                    gm_b0_1 t238;
                    if (GM_PTR_TAGGED(t237)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t237))(t234);
                    } else {
                        t238 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t237)(t235.env, ccx236, NULL, t234);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t240 = (uint8_t)(t239 == ((uint8_t)54ULL));
                    if (!t240) {
                        goto gm_lb25;
                    }
                    void * t241 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l21 = t241;
                    void * t242 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                    gm_l22 = t242;
                    gm_closure t243 = gm_l1;
                    void * t244 = gm_l21;
                    gm_closure t245 = t243;
                    gm_node *ccx246 = t245.cx;
                    void * t247 = t245.code;
                    gm_b0_1 t248;
                    if (GM_PTR_TAGGED(t247)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t247))(t244);
                    } else {
                        t248 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t247)(t245.env, ccx246, NULL, t244);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t249 = gm_l1;
                    void * t250 = gm_l22;
                    gm_closure t251 = t249;
                    gm_node *ccx252 = t251.cx;
                    void * t253 = t251.code;
                    gm_b0_1 t254;
                    if (GM_PTR_TAGGED(t253)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t253))(t250);
                    } else {
                        t254 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t253)(t251.env, ccx252, NULL, t250);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t255 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t256 = (uint8_t)(t255 == ((uint8_t)55ULL));
                    if (!t256) {
                        goto gm_lb26;
                    }
                    void * t257 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l23 = t257;
                    gm_closure t258 = gm_l1;
                    void * t259 = gm_l23;
                    gm_closure t260 = t258;
                    gm_node *ccx261 = t260.cx;
                    void * t262 = t260.code;
                    gm_b0_1 t263;
                    if (GM_PTR_TAGGED(t262)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t262))(t259);
                    } else {
                        t263 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t262)(t260.env, ccx261, NULL, t259);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb26:;
                {
                    uint8_t t264 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t265 = (uint8_t)(t264 == ((uint8_t)20ULL));
                    if (!t265) {
                        goto gm_lb27;
                    }
                    void * t266 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l24 = t266;
                    void * t267 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                    gm_l25 = t267;
                    gm_closure t268 = gm_l1;
                    void * t269 = gm_l24;
                    gm_closure t270 = t268;
                    gm_node *ccx271 = t270.cx;
                    void * t272 = t270.code;
                    gm_b0_1 t273;
                    if (GM_PTR_TAGGED(t272)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t272))(t269);
                    } else {
                        t273 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t272)(t270.env, ccx271, NULL, t269);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t274 = gm_l1;
                    void * t275 = gm_l25;
                    gm_closure t276 = t274;
                    gm_node *ccx277 = t276.cx;
                    void * t278 = t276.code;
                    gm_b0_1 t279;
                    if (GM_PTR_TAGGED(t278)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t278))(t275);
                    } else {
                        t279 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t278)(t276.env, ccx277, NULL, t275);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    {
                        {
                            uint8_t t280 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t281 = (uint8_t)(t280 == ((uint8_t)31ULL));
                            if (!t281) {
                                goto gm_lb30;
                            }
                            void * t282 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                            gm_l26 = t282;
                            void * t283 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 16));
                            gm_l27 = t283;
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            uint8_t t284 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t285 = (uint8_t)(t284 == ((uint8_t)32ULL));
                            if (!t285) {
                                goto gm_lb31;
                            }
                            void * t286 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                            gm_l26 = t286;
                            void * t287 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 16));
                            gm_l27 = t287;
                            goto gm_lb29;
                        }
gm_lb31:;
                        goto gm_lb28;
                    }
gm_lb29:;
                    gm_closure t288 = gm_l1;
                    void * t289 = gm_l26;
                    gm_closure t290 = t288;
                    gm_node *ccx291 = t290.cx;
                    void * t292 = t290.code;
                    gm_b0_1 t293;
                    if (GM_PTR_TAGGED(t292)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t292))(t289);
                    } else {
                        t293 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t292)(t290.env, ccx291, NULL, t289);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t294 = gm_l1;
                    void * t295 = gm_l27;
                    gm_closure t296 = t294;
                    gm_node *ccx297 = t296.cx;
                    void * t298 = t296.code;
                    gm_b0_1 t299;
                    if (GM_PTR_TAGGED(t298)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t298))(t295);
                    } else {
                        t299 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t298)(t296.env, ccx297, NULL, t295);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    {
                        {
                            uint8_t t300 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t301 = (uint8_t)(t300 == ((uint8_t)44ULL));
                            if (!t301) {
                                goto gm_lb34;
                            }
                            void * t302 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l30 = t302;
                            void * t303 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                            gm_l31 = t303;
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            uint8_t t304 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t305 = (uint8_t)(t304 == ((uint8_t)46ULL));
                            if (!t305) {
                                goto gm_lb35;
                            }
                            void * t306 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                            gm_l30 = t306;
                            void * t307 = GM_LD(void *, (((((uint8_t *)t114) + 8) + 8) + 8));
                            gm_l31 = t307;
                            goto gm_lb33;
                        }
gm_lb35:;
                        goto gm_lb32;
                    }
gm_lb33:;
                    gm_closure t308 = gm_l1;
                    void * t309 = gm_l30;
                    gm_closure t310 = t308;
                    gm_node *ccx311 = t310.cx;
                    void * t312 = t310.code;
                    gm_b0_1 t313;
                    if (GM_PTR_TAGGED(t312)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t312))(t309);
                    } else {
                        t313 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t312)(t310.env, ccx311, NULL, t309);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t314 = gm_l1;
                    void * t315 = gm_l31;
                    gm_closure t316 = t314;
                    gm_node *ccx317 = t316.cx;
                    void * t318 = t316.code;
                    gm_b0_1 t319;
                    if (GM_PTR_TAGGED(t318)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t318))(t315);
                    } else {
                        t319 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t318)(t316.env, ccx317, NULL, t315);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
            }
            {
                {
                    uint8_t t320 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)45ULL));
                    if (!t321) {
                        goto gm_lb36;
                    }
                    void * t322 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l34 = t322;
                    gm_b16_8 t323 = GM_LD(gm_b16_8, (((((uint8_t *)t114) + 8) + 8) + 8));
                    gm_l35 = t323;
                    gm_closure t324 = gm_l1;
                    void * t325 = gm_l34;
                    gm_closure t326 = t324;
                    gm_node *ccx327 = t326.cx;
                    void * t328 = t326.code;
                    gm_b0_1 t329;
                    if (GM_PTR_TAGGED(t328)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t328))(t325);
                    } else {
                        t329 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t328)(t326.env, ccx327, NULL, t325);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t330 = gm_l35;
                    gm_l36 = t330;
                    gm_l37 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t331 = gm_l37;
                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            uint8_t t333 = (t331 < t332);
                            if (!t333) {
                                goto gm_lb37;
                            }
                            {
                                void * t334 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t336 = gm_l37;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l38), (((uint8_t *)t334) + (uintptr_t)t336 * 24), 24);
                                        void * t337 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                        gm_closure t338 = gm_l1;
                                        gm_f_pat_children_e3peovr(t337, t338);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        {
                                            {
                                                uint8_t t339 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l38) + 8)) != 0);
                                                if (!t339) {
                                                    goto gm_lb43;
                                                }
                                                void * t340 = GM_LD(void *, (((uint8_t *)&gm_l38) + 8));
                                                gm_l39 = t340;
                                                gm_closure t341 = gm_l1;
                                                void * t342 = gm_l39;
                                                gm_closure t343 = t341;
                                                gm_node *ccx344 = t343.cx;
                                                void * t345 = t343.code;
                                                gm_b0_1 t346;
                                                if (GM_PTR_TAGGED(t345)) {
                                                    ((void (*)(void *))GM_PTR_UNTAG(t345))(t342);
                                                } else {
                                                    t346 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t345)(t343.env, ccx344, NULL, t342);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb42;
                                            }
gm_lb43:;
                                        }
gm_lb42:;
                                        gm_closure t347 = gm_l1;
                                        void * t348 = GM_LD(void *, (((uint8_t *)&gm_l38) + 16));
                                        gm_closure t349 = t347;
                                        gm_node *ccx350 = t349.cx;
                                        void * t351 = t349.code;
                                        gm_b0_1 t352;
                                        if (GM_PTR_TAGGED(t351)) {
                                            ((void (*)(void *))GM_PTR_UNTAG(t351))(t348);
                                        } else {
                                            t352 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t351)(t349.env, ccx350, NULL, t348);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 684, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t353 = gm_l37;
                            uint64_t t354 = (uint64_t)((uint64_t)t353 + (uint64_t)((uint64_t)1ULL));
                            gm_l37 = t354;
                        }
                    }
gm_lb37:;
                    goto gm_lb1;
                }
gm_lb36:;
                {
                    uint8_t t355 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t356 = (uint8_t)(t355 == ((uint8_t)60ULL));
                    if (!t356) {
                        goto gm_lb44;
                    }
                    memmove(((uint8_t *)&F.l40), ((((uint8_t *)t114) + 8) + 8), 40);
                    gm_b16_8 t357 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 8));
                    gm_l41 = t357;
                    gm_l42 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t358 = gm_l42;
                            uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                            uint8_t t360 = (t358 < t359);
                            if (!t360) {
                                goto gm_lb45;
                            }
                            {
                                void * t361 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                uint64_t t362 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                uint64_t t363 = gm_l42;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l43), (((uint8_t *)t361) + (uintptr_t)t363 * 32), 32);
                                        {
                                            {
                                                uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                                uint8_t t365 = (uint8_t)(t364 == ((uint8_t)0ULL));
                                                if (!t365) {
                                                    goto gm_lb51;
                                                }
                                                void * t366 = GM_LD(void *, (((uint8_t *)&gm_l43) + 8));
                                                gm_l44 = t366;
                                                gm_closure t367 = gm_l1;
                                                void * t368 = gm_l44;
                                                gm_closure t369 = t367;
                                                gm_node *ccx370 = t369.cx;
                                                void * t371 = t369.code;
                                                gm_b0_1 t372;
                                                if (GM_PTR_TAGGED(t371)) {
                                                    ((void (*)(void *))GM_PTR_UNTAG(t371))(t368);
                                                } else {
                                                    t372 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t371)(t369.env, ccx370, NULL, t368);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb50;
                                            }
gm_lb51:;
                                            {
                                                uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                                uint8_t t374 = (uint8_t)(t373 == ((uint8_t)1ULL));
                                                if (!t374) {
                                                    goto gm_lb52;
                                                }
                                                void * t375 = GM_LD(void *, ((((uint8_t *)&gm_l43) + 8) + 16));
                                                gm_l45 = t375;
                                                gm_closure t376 = gm_l1;
                                                void * t377 = gm_l45;
                                                gm_closure t378 = t376;
                                                gm_node *ccx379 = t378.cx;
                                                void * t380 = t378.code;
                                                gm_b0_1 t381;
                                                if (GM_PTR_TAGGED(t380)) {
                                                    ((void (*)(void *))GM_PTR_UNTAG(t380))(t377);
                                                } else {
                                                    t381 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t380)(t378.env, ccx379, NULL, t377);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb50;
                                            }
gm_lb52:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 692, 17);
                                        }
gm_lb50:;
                                        goto gm_lb48;
                                    }
gm_lb49:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 691, 13);
                                }
gm_lb48:;
                            }
gm_lb47:;
                            uint64_t t382 = gm_l42;
                            uint64_t t383 = (uint64_t)((uint64_t)t382 + (uint64_t)((uint64_t)1ULL));
                            gm_l42 = t383;
                        }
                    }
gm_lb45:;
                    {
                        {
                            uint8_t t384 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l40) + 24)) != 0);
                            if (!t384) {
                                goto gm_lb54;
                            }
                            void * t385 = GM_LD(void *, (((uint8_t *)&F.l40) + 24));
                            gm_l46 = t385;
                            gm_closure t386 = gm_l1;
                            void * t387 = gm_l46;
                            gm_closure t388 = t386;
                            gm_node *ccx389 = t388.cx;
                            void * t390 = t388.code;
                            gm_b0_1 t391;
                            if (GM_PTR_TAGGED(t390)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t390))(t387);
                            } else {
                                t391 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t390)(t388.env, ccx389, NULL, t387);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb53;
                        }
gm_lb54:;
                    }
gm_lb53:;
                    gm_closure t392 = gm_l1;
                    void * t393 = GM_LD(void *, (((uint8_t *)&F.l40) + 32));
                    gm_closure t394 = t392;
                    gm_node *ccx395 = t394.cx;
                    void * t396 = t394.code;
                    gm_b0_1 t397;
                    if (GM_PTR_TAGGED(t396)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t396))(t393);
                    } else {
                        t397 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t396)(t394.env, ccx395, NULL, t393);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb44:;
            }
            {
                {
                    uint8_t t398 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)34ULL));
                    if (!t399) {
                        goto gm_lb55;
                    }
                    gm_b16_8 t400 = GM_LD(gm_b16_8, (((((uint8_t *)t114) + 8) + 8) + 16));
                    gm_l47 = t400;
                    gm_l49 = ((uint64_t)0ULL);
                    uint64_t t401 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                    gm_l48 = t401;
                    {
                        for (;;) {
                            uint64_t t402 = gm_l49;
                            uint64_t t403 = gm_l48;
                            uint8_t t404 = (t402 < t403);
                            if (!t404) {
                                goto gm_lb56;
                            }
                            {
                                {
                                    {
                                        uint64_t t405 = gm_l49;
                                        gm_l50 = t405;
                                        gm_closure t406 = gm_l1;
                                        void * t407 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                        uint64_t t408 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                        uint64_t t409 = gm_l50;
                                        void * t410 = (void *)(((uint8_t *)t407) + (uintptr_t)t409 * 88);
                                        gm_closure t411 = t406;
                                        gm_node *ccx412 = t411.cx;
                                        void * t413 = t411.code;
                                        gm_b0_1 t414;
                                        if (GM_PTR_TAGGED(t413)) {
                                            ((void (*)(void *))GM_PTR_UNTAG(t413))(t410);
                                        } else {
                                            t414 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t413)(t411.env, ccx412, NULL, t410);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb59;
                                    }
gm_lb60:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 700, 30);
                                }
gm_lb59:;
                            }
gm_lb58:;
                            uint64_t t415 = gm_l49;
                            uint64_t t416 = (uint64_t)((uint64_t)t415 + (uint64_t)((uint64_t)1ULL));
                            gm_l49 = t416;
                        }
                    }
gm_lb56:;
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    uint8_t t417 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t418 = (uint8_t)(t417 == ((uint8_t)59ULL));
                    if (!t418) {
                        goto gm_lb61;
                    }
                    memmove(((uint8_t *)&gm_l51), ((((uint8_t *)t114) + 8) + 8), 24);
                    gm_l53 = ((uint64_t)0ULL);
                    uint64_t t419 = GM_LD(uint64_t, ((((uint8_t *)&gm_l51) + 8) + 8));
                    gm_l52 = t419;
                    {
                        for (;;) {
                            uint64_t t420 = gm_l53;
                            uint64_t t421 = gm_l52;
                            uint8_t t422 = (t420 < t421);
                            if (!t422) {
                                goto gm_lb62;
                            }
                            {
                                {
                                    {
                                        uint64_t t423 = gm_l53;
                                        gm_l54 = t423;
                                        gm_closure t424 = gm_l1;
                                        void * t425 = GM_LD(void *, (((uint8_t *)&gm_l51) + 8));
                                        uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)&gm_l51) + 8) + 8));
                                        uint64_t t427 = gm_l54;
                                        void * t428 = (void *)(((uint8_t *)t425) + (uintptr_t)t427 * 88);
                                        gm_closure t429 = t424;
                                        gm_node *ccx430 = t429.cx;
                                        void * t431 = t429.code;
                                        gm_b0_1 t432;
                                        if (GM_PTR_TAGGED(t431)) {
                                            ((void (*)(void *))GM_PTR_UNTAG(t431))(t428);
                                        } else {
                                            t432 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t431)(t429.env, ccx430, NULL, t428);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb65;
                                    }
gm_lb66:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 701, 28);
                                }
gm_lb65:;
                            }
gm_lb64:;
                            uint64_t t433 = gm_l53;
                            uint64_t t434 = (uint64_t)((uint64_t)t433 + (uint64_t)((uint64_t)1ULL));
                            gm_l53 = t434;
                        }
                    }
gm_lb62:;
                    goto gm_lb1;
                }
gm_lb61:;
                {
                    uint8_t t435 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t436 = (uint8_t)(t435 == ((uint8_t)35ULL));
                    if (!t436) {
                        goto gm_lb67;
                    }
                    memmove(((uint8_t *)&F.l55), ((((uint8_t *)t114) + 8) + 8), 40);
                    gm_b16_8 t437 = GM_LD(gm_b16_8, (((((uint8_t *)t114) + 8) + 8) + 40));
                    gm_l56 = t437;
                    {
                        {
                            uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&F.l55) + 0));
                            uint8_t t439 = (uint8_t)(t438 == ((uint8_t)2ULL));
                            if (!t439) {
                                goto gm_lb69;
                            }
                            void * t440 = GM_LD(void *, (((uint8_t *)&F.l55) + 8));
                            gm_l57 = t440;
                            gm_closure t441 = gm_l1;
                            void * t442 = gm_l57;
                            gm_closure t443 = t441;
                            gm_node *ccx444 = t443.cx;
                            void * t445 = t443.code;
                            gm_b0_1 t446;
                            if (GM_PTR_TAGGED(t445)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t445))(t442);
                            } else {
                                t446 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t445)(t443.env, ccx444, NULL, t442);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb68;
                        }
gm_lb69:;
                    }
gm_lb68:;
                    gm_l59 = ((uint64_t)0ULL);
                    uint64_t t447 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                    gm_l58 = t447;
                    {
                        for (;;) {
                            uint64_t t448 = gm_l59;
                            uint64_t t449 = gm_l58;
                            uint8_t t450 = (t448 < t449);
                            if (!t450) {
                                goto gm_lb70;
                            }
                            {
                                {
                                    {
                                        uint64_t t451 = gm_l59;
                                        gm_l60 = t451;
                                        gm_closure t452 = gm_l1;
                                        void * t453 = GM_LD(void *, ((uint8_t *)&gm_l56));
                                        uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                                        uint64_t t455 = gm_l60;
                                        void * t456 = (void *)(((uint8_t *)t453) + (uintptr_t)t455 * 88);
                                        gm_closure t457 = t452;
                                        gm_node *ccx458 = t457.cx;
                                        void * t459 = t457.code;
                                        gm_b0_1 t460;
                                        if (GM_PTR_TAGGED(t459)) {
                                            ((void (*)(void *))GM_PTR_UNTAG(t459))(t456);
                                        } else {
                                            t460 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t459)(t457.env, ccx458, NULL, t456);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb73;
                                    }
gm_lb74:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 704, 13);
                                }
gm_lb73:;
                            }
gm_lb72:;
                            uint64_t t461 = gm_l59;
                            uint64_t t462 = (uint64_t)((uint64_t)t461 + (uint64_t)((uint64_t)1ULL));
                            gm_l59 = t462;
                        }
                    }
gm_lb70:;
                    goto gm_lb1;
                }
gm_lb67:;
            }
            {
                {
                    {
                        {
                            uint8_t t463 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t464 = (uint8_t)(t463 == ((uint8_t)36ULL));
                            if (!t464) {
                                goto gm_lb77;
                            }
                            gm_b16_8 t465 = GM_LD(gm_b16_8, ((((uint8_t *)t114) + 8) + 8));
                            gm_l61 = t465;
                            goto gm_lb76;
                        }
gm_lb77:;
                        {
                            uint8_t t466 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                            uint8_t t467 = (uint8_t)(t466 == ((uint8_t)37ULL));
                            if (!t467) {
                                goto gm_lb78;
                            }
                            gm_b16_8 t468 = GM_LD(gm_b16_8, ((((uint8_t *)t114) + 8) + 8));
                            gm_l61 = t468;
                            goto gm_lb76;
                        }
gm_lb78:;
                        goto gm_lb75;
                    }
gm_lb76:;
                    gm_l64 = ((uint64_t)0ULL);
                    uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                    gm_l63 = t469;
                    {
                        for (;;) {
                            uint64_t t470 = gm_l64;
                            uint64_t t471 = gm_l63;
                            uint8_t t472 = (t470 < t471);
                            if (!t472) {
                                goto gm_lb79;
                            }
                            {
                                {
                                    {
                                        uint64_t t473 = gm_l64;
                                        gm_l65 = t473;
                                        gm_closure t474 = gm_l1;
                                        void * t475 = GM_LD(void *, ((uint8_t *)&gm_l61));
                                        uint64_t t476 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                                        uint64_t t477 = gm_l65;
                                        void * t478 = (void *)(((uint8_t *)t475) + (uintptr_t)t477 * 88);
                                        gm_closure t479 = t474;
                                        gm_node *ccx480 = t479.cx;
                                        void * t481 = t479.code;
                                        gm_b0_1 t482;
                                        if (GM_PTR_TAGGED(t481)) {
                                            ((void (*)(void *))GM_PTR_UNTAG(t481))(t478);
                                        } else {
                                            t482 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t481)(t479.env, ccx480, NULL, t478);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb82;
                                    }
gm_lb83:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 706, 41);
                                }
gm_lb82:;
                            }
gm_lb81:;
                            uint64_t t483 = gm_l64;
                            uint64_t t484 = (uint64_t)((uint64_t)t483 + (uint64_t)((uint64_t)1ULL));
                            gm_l64 = t484;
                        }
                    }
gm_lb79:;
                    goto gm_lb1;
                }
gm_lb75:;
                {
                    uint8_t t485 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t486 = (uint8_t)(t485 == ((uint8_t)39ULL));
                    if (!t486) {
                        goto gm_lb84;
                    }
                    gm_ttggq7ng4kp3p t487 = GM_LD(gm_ttggq7ng4kp3p, ((((uint8_t *)t114) + 8) + 8));
                    gm_l66 = t487;
                    {
                        {
                            uint8_t t488 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l66) + 8)) != 0);
                            if (!t488) {
                                goto gm_lb86;
                            }
                            void * t489 = GM_LD(void *, (((uint8_t *)&gm_l66) + 8));
                            gm_l67 = t489;
                            gm_closure t490 = gm_l1;
                            void * t491 = gm_l67;
                            gm_closure t492 = t490;
                            gm_node *ccx493 = t492.cx;
                            void * t494 = t492.code;
                            gm_b0_1 t495;
                            if (GM_PTR_TAGGED(t494)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t494))(t491);
                            } else {
                                t495 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t494)(t492.env, ccx493, NULL, t491);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb85;
                        }
gm_lb86:;
                    }
gm_lb85:;
                    goto gm_lb1;
                }
gm_lb84:;
                {
                    uint8_t t496 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t497 = (uint8_t)(t496 == ((uint8_t)47ULL));
                    if (!t497) {
                        goto gm_lb87;
                    }
                    void * t498 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l68 = t498;
                    void * t499 = gm_l68;
                    gm_closure t500 = gm_l1;
                    gm_f_block_children_r2qinti(t499, t500);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb87:;
            }
            {
                {
                    uint8_t t501 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t502 = (uint8_t)(t501 == ((uint8_t)48ULL));
                    if (!t502) {
                        goto gm_lb88;
                    }
                    memmove(((uint8_t *)&gm_l69), ((((uint8_t *)t114) + 8) + 8), 32);
                    gm_b16_8 t503 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l69));
                    gm_closure t504 = gm_l1;
                    gm_f_conds_children_3kg6846(t503, t504);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_closure t505 = gm_l1;
                    void * t506 = GM_LD(void *, (((uint8_t *)&gm_l69) + 16));
                    gm_closure t507 = t505;
                    gm_node *ccx508 = t507.cx;
                    void * t509 = t507.code;
                    gm_b0_1 t510;
                    if (GM_PTR_TAGGED(t509)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t509))(t506);
                    } else {
                        t510 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t509)(t507.env, ccx508, NULL, t506);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t511 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l69) + 24)) != 0);
                            if (!t511) {
                                goto gm_lb90;
                            }
                            void * t512 = GM_LD(void *, (((uint8_t *)&gm_l69) + 24));
                            gm_l70 = t512;
                            gm_closure t513 = gm_l1;
                            void * t514 = gm_l70;
                            gm_closure t515 = t513;
                            gm_node *ccx516 = t515.cx;
                            void * t517 = t515.code;
                            gm_b0_1 t518;
                            if (GM_PTR_TAGGED(t517)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t517))(t514);
                            } else {
                                t518 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t517)(t515.env, ccx516, NULL, t514);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb89;
                        }
gm_lb90:;
                    }
gm_lb89:;
                    goto gm_lb1;
                }
gm_lb88:;
                {
                    uint8_t t519 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t520 = (uint8_t)(t519 == ((uint8_t)49ULL));
                    if (!t520) {
                        goto gm_lb91;
                    }
                    memmove(((uint8_t *)&F.l71), ((((uint8_t *)t114) + 8) + 8), 40);
                    gm_b16_8 t521 = GM_LD(gm_b16_8, (((uint8_t *)&F.l71) + 8));
                    gm_closure t522 = gm_l1;
                    gm_f_conds_children_3kg6846(t521, t522);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t523 = GM_LD(void *, (((uint8_t *)&F.l71) + 24));
                    gm_closure t524 = gm_l1;
                    gm_f_block_children_r2qinti(t523, t524);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t525 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l71) + 32)) != 0);
                            if (!t525) {
                                goto gm_lb93;
                            }
                            void * t526 = GM_LD(void *, (((uint8_t *)&F.l71) + 32));
                            gm_l72 = t526;
                            gm_closure t527 = gm_l1;
                            void * t528 = gm_l72;
                            gm_closure t529 = t527;
                            gm_node *ccx530 = t529.cx;
                            void * t531 = t529.code;
                            gm_b0_1 t532;
                            if (GM_PTR_TAGGED(t531)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t531))(t528);
                            } else {
                                t532 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t531)(t529.env, ccx530, NULL, t528);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb92;
                        }
gm_lb93:;
                    }
gm_lb92:;
                    goto gm_lb1;
                }
gm_lb91:;
                {
                    uint8_t t533 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t534 = (uint8_t)(t533 == ((uint8_t)50ULL));
                    if (!t534) {
                        goto gm_lb94;
                    }
                    memmove(((uint8_t *)&gm_l73), ((((uint8_t *)t114) + 8) + 8), 24);
                    {
                        {
                            uint8_t t535 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l73) + 16)) != 0);
                            if (!t535) {
                                goto gm_lb96;
                            }
                            void * t536 = GM_LD(void *, (((uint8_t *)&gm_l73) + 16));
                            gm_l74 = t536;
                            gm_closure t537 = gm_l1;
                            void * t538 = gm_l74;
                            gm_closure t539 = t537;
                            gm_node *ccx540 = t539.cx;
                            void * t541 = t539.code;
                            gm_b0_1 t542;
                            if (GM_PTR_TAGGED(t541)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t541))(t538);
                            } else {
                                t542 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t541)(t539.env, ccx540, NULL, t538);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb95;
                        }
gm_lb96:;
                    }
gm_lb95:;
                    goto gm_lb1;
                }
gm_lb94:;
                {
                    uint8_t t543 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t544 = (uint8_t)(t543 == ((uint8_t)56ULL));
                    if (!t544) {
                        goto gm_lb97;
                    }
                    void * t545 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l75 = t545;
                    {
                        {
                            void * t546 = gm_l75;
                            uint8_t t547 = GM_LD(uint8_t, (((uint8_t *)t546) + 0));
                            uint8_t t548 = (uint8_t)(t547 == ((uint8_t)1ULL));
                            if (!t548) {
                                goto gm_lb99;
                            }
                            void * t549 = GM_LD(void *, (((uint8_t *)t546) + 8));
                            gm_l76 = t549;
                            gm_closure t550 = gm_l1;
                            void * t551 = gm_l76;
                            gm_closure t552 = t550;
                            gm_node *ccx553 = t552.cx;
                            void * t554 = t552.code;
                            gm_b0_1 t555;
                            if (GM_PTR_TAGGED(t554)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t554))(t551);
                            } else {
                                t555 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t554)(t552.env, ccx553, NULL, t551);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb98;
                        }
gm_lb99:;
                    }
gm_lb98:;
                    {
                        {
                            void * t556 = gm_l75;
                            uint8_t t557 = (uint8_t)(GM_LD(void *, (((uint8_t *)t556) + 88)) != 0);
                            if (!t557) {
                                goto gm_lb101;
                            }
                            void * t558 = GM_LD(void *, (((uint8_t *)t556) + 88));
                            gm_l77 = t558;
                            gm_closure t559 = gm_l1;
                            void * t560 = gm_l77;
                            gm_closure t561 = t559;
                            gm_node *ccx562 = t561.cx;
                            void * t563 = t561.code;
                            gm_b0_1 t564;
                            if (GM_PTR_TAGGED(t563)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t563))(t560);
                            } else {
                                t564 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t563)(t561.env, ccx562, NULL, t560);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb100;
                        }
gm_lb101:;
                    }
gm_lb100:;
                    gm_l79 = ((uint64_t)0ULL);
                    void * t565 = gm_l75;
                    uint64_t t566 = GM_LD(uint64_t, ((((uint8_t *)t565) + 72) + 8));
                    gm_l78 = t566;
                    {
                        for (;;) {
                            uint64_t t567 = gm_l79;
                            uint64_t t568 = gm_l78;
                            uint8_t t569 = (t567 < t568);
                            if (!t569) {
                                goto gm_lb102;
                            }
                            {
                                {
                                    {
                                        uint64_t t570 = gm_l79;
                                        gm_l80 = t570;
                                        gm_closure t571 = gm_l1;
                                        void * t572 = gm_l75;
                                        void * t573 = GM_LD(void *, (((uint8_t *)t572) + 72));
                                        uint64_t t574 = GM_LD(uint64_t, ((((uint8_t *)t572) + 72) + 8));
                                        uint64_t t575 = gm_l80;
                                        if ((uintptr_t)t575 >= (uintptr_t)(t574)) gm_trap_index((uintptr_t)t575, t574, gm_srcod98slk3vnra, 723, 41);
                                        void * t576 = (void *)(((uint8_t *)t573) + (uintptr_t)t575 * 88);
                                        gm_closure t577 = t571;
                                        gm_node *ccx578 = t577.cx;
                                        void * t579 = t577.code;
                                        gm_b0_1 t580;
                                        if (GM_PTR_TAGGED(t579)) {
                                            ((void (*)(void *))GM_PTR_UNTAG(t579))(t576);
                                        } else {
                                            t580 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t579)(t577.env, ccx578, NULL, t576);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb105;
                                    }
gm_lb106:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 723, 13);
                                }
gm_lb105:;
                            }
gm_lb104:;
                            uint64_t t581 = gm_l79;
                            uint64_t t582 = (uint64_t)((uint64_t)t581 + (uint64_t)((uint64_t)1ULL));
                            gm_l79 = t582;
                        }
                    }
gm_lb102:;
                    goto gm_lb1;
                }
gm_lb97:;
            }
            {
                {
                    uint8_t t583 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                    uint8_t t584 = (uint8_t)(t583 == ((uint8_t)57ULL));
                    if (!t584) {
                        goto gm_lb107;
                    }
                    void * t585 = GM_LD(void *, ((((uint8_t *)t114) + 8) + 8));
                    gm_l81 = t585;
                    {
                        {
                            void * t586 = gm_l81;
                            uint8_t t587 = GM_LD(uint8_t, (((uint8_t *)t586) + 0));
                            uint8_t t588 = (uint8_t)(t587 == ((uint8_t)1ULL));
                            if (!t588) {
                                goto gm_lb109;
                            }
                            void * t589 = GM_LD(void *, (((uint8_t *)t586) + 8));
                            gm_l82 = t589;
                            gm_closure t590 = gm_l1;
                            void * t591 = gm_l82;
                            gm_closure t592 = t590;
                            gm_node *ccx593 = t592.cx;
                            void * t594 = t592.code;
                            gm_b0_1 t595;
                            if (GM_PTR_TAGGED(t594)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t594))(t591);
                            } else {
                                t595 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t594)(t592.env, ccx593, NULL, t591);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb108;
                        }
gm_lb109:;
                    }
gm_lb108:;
                    gm_closure t596 = gm_l1;
                    void * t597 = gm_l81;
                    void * t598 = GM_LD(void *, (((uint8_t *)t597) + 40));
                    gm_closure t599 = t596;
                    gm_node *ccx600 = t599.cx;
                    void * t601 = t599.code;
                    gm_b0_1 t602;
                    if (GM_PTR_TAGGED(t601)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t601))(t598);
                    } else {
                        t602 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t601)(t599.env, ccx600, NULL, t598);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t603 = gm_l81;
                            uint8_t t604 = (uint8_t)(GM_LD(void *, (((uint8_t *)t603) + 48)) != 0);
                            if (!t604) {
                                goto gm_lb111;
                            }
                            void * t605 = GM_LD(void *, (((uint8_t *)t603) + 48));
                            gm_l83 = t605;
                            gm_closure t606 = gm_l1;
                            void * t607 = gm_l83;
                            gm_closure t608 = t606;
                            gm_node *ccx609 = t608.cx;
                            void * t610 = t608.code;
                            gm_b0_1 t611;
                            if (GM_PTR_TAGGED(t610)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t610))(t607);
                            } else {
                                t611 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t610)(t608.env, ccx609, NULL, t607);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb110;
                        }
gm_lb111:;
                    }
gm_lb110:;
                    goto gm_lb1;
                }
gm_lb107:;
                {
                    goto gm_lb1;
                }
gm_lb112:;
                gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 648, 5);
            }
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
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_for_each_subpat_arlrtrm F;
    void * gm_l0; /* p */
    gm_closure gm_l1; /* f */
    void * gm_l2; /* q */
    void * gm_l3; /* q */
    void * gm_l4; /* q */
    void * gm_l5; /* q */
    void * gm_l6; /* x */
    gm_b16_8 gm_l7; /* fs */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_ttggq7ng4kp3p gm_l10; /* x */
    gm_b16_8 gm_l11; /* ps */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    void * gm_l14; /* q */
    GM_STACK_CHECK(&F, 695u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t24 = gm_l0;
    {
        {
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)5ULL));
                    if (!t26) {
                        goto gm_lb4;
                    }
                    void * t27 = GM_LD(void *, ((((uint8_t *)t24) + 8) + 8));
                    gm_l2 = t27;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)6ULL));
                    if (!t29) {
                        goto gm_lb5;
                    }
                    void * t30 = GM_LD(void *, ((((uint8_t *)t24) + 8) + 8));
                    gm_l2 = t30;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)7ULL));
                    if (!t32) {
                        goto gm_lb6;
                    }
                    void * t33 = GM_LD(void *, ((((uint8_t *)t24) + 8) + 8));
                    gm_l2 = t33;
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_closure t34 = gm_l1;
            void * t35 = gm_l2;
            gm_closure t36 = t34;
            gm_node *ccx37 = t36.cx;
            void * t38 = t36.code;
            gm_b0_1 t39;
            if (GM_PTR_TAGGED(t38)) {
                ((void (*)(void *))GM_PTR_UNTAG(t38))(t35);
            } else {
                t39 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t38)(t36.env, ccx37, NULL, t35);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)8ULL));
            if (!t41) {
                goto gm_lb7;
            }
            void * t42 = GM_LD(void *, (((((uint8_t *)t24) + 8) + 8) + 8));
            gm_l5 = t42;
            {
                {
                    uint8_t t43 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                    if (!t43) {
                        goto gm_lb9;
                    }
                    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    gm_l6 = t44;
                    gm_closure t45 = gm_l1;
                    void * t46 = gm_l6;
                    gm_closure t47 = t45;
                    gm_node *ccx48 = t47.cx;
                    void * t49 = t47.code;
                    gm_b0_1 t50;
                    if (GM_PTR_TAGGED(t49)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t49))(t46);
                    } else {
                        t50 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t49)(t47.env, ccx48, NULL, t46);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb8;
                }
gm_lb9:;
            }
gm_lb8:;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)9ULL));
            if (!t52) {
                goto gm_lb10;
            }
            gm_b16_8 t53 = GM_LD(gm_b16_8, ((((uint8_t *)t24) + 8) + 8));
            gm_l7 = t53;
            gm_b16_8 t54 = gm_l7;
            gm_l8 = t54;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t55 = gm_l9;
                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t57 = (t55 < t56);
                    if (!t57) {
                        goto gm_lb11;
                    }
                    {
                        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t60 = gm_l9;
                        {
                            {
                                gm_ttggq7ng4kp3p t61 = GM_LD(gm_ttggq7ng4kp3p, (((uint8_t *)t58) + (uintptr_t)t60 * 16));
                                gm_l10 = t61;
                                gm_closure t62 = gm_l1;
                                void * t63 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                gm_closure t64 = t62;
                                gm_node *ccx65 = t64.cx;
                                void * t66 = t64.code;
                                gm_b0_1 t67;
                                if (GM_PTR_TAGGED(t66)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t66))(t63);
                                } else {
                                    t67 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t66)(t64.env, ccx65, NULL, t63);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 791, 24);
                        }
gm_lb14:;
                    }
gm_lb13:;
                    uint64_t t68 = gm_l9;
                    uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t69;
                }
            }
gm_lb11:;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)10ULL));
            if (!t71) {
                goto gm_lb16;
            }
            gm_b16_8 t72 = GM_LD(gm_b16_8, ((((uint8_t *)t24) + 8) + 8));
            gm_l11 = t72;
            gm_b16_8 t73 = gm_l11;
            gm_l12 = t73;
            gm_l13 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t74 = gm_l13;
                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint8_t t76 = (t74 < t75);
                    if (!t76) {
                        goto gm_lb17;
                    }
                    {
                        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint64_t t79 = gm_l13;
                        {
                            {
                                void * t80 = GM_LD(void *, (((uint8_t *)t77) + (uintptr_t)t79 * 8));
                                gm_l14 = t80;
                                gm_closure t81 = gm_l1;
                                void * t82 = gm_l14;
                                gm_closure t83 = t81;
                                gm_node *ccx84 = t83.cx;
                                void * t85 = t83.code;
                                gm_b0_1 t86;
                                if (GM_PTR_TAGGED(t85)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t85))(t82);
                                } else {
                                    t86 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t85)(t83.env, ccx84, NULL, t82);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb20;
                            }
gm_lb21:;
                            gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 792, 20);
                        }
gm_lb20:;
                    }
gm_lb19:;
                    uint64_t t87 = gm_l13;
                    uint64_t t88 = (uint64_t)((uint64_t)t87 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t88;
                }
            }
gm_lb17:;
            goto gm_lb1;
        }
gm_lb16:;
        {
            goto gm_lb1;
        }
gm_lb22:;
        gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 788, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_default_spec_cdd8jng(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_default_spec_cdd8jng F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)t5));
    uint8_t t7 = ((t6 == ((uint8_t)32ULL)));
    if (t7) {
        void * t8 = gm_l0;
        gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t8) + 1));
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
        uint8_t t11 = (uint8_t)((t10 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        gm_l7 = t11;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t13 = gm_l7;
    if (t13) {
        void * t14 = gm_l0;
        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 2));
        uint8_t t16 = (uint8_t)!t15;
        gm_l6 = t16;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t17 = gm_l6;
    if (t17) {
        void * t18 = gm_l0;
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t18) + 3));
        uint8_t t20 = (uint8_t)!t19;
        gm_l5 = t20;
    } else {
        gm_l5 = ((uint8_t)0);
    }
    uint8_t t21 = gm_l5;
    if (t21) {
        void * t22 = gm_l0;
        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t22) + 4));
        uint8_t t24 = (uint8_t)!t23;
        gm_l4 = t24;
    } else {
        gm_l4 = ((uint8_t)0);
    }
    uint8_t t25 = gm_l4;
    if (t25) {
        void * t26 = gm_l0;
        uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
        uint8_t t28 = ((t27 == ((uint32_t)0ULL)));
        gm_l3 = t28;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t29 = gm_l3;
    if (t29) {
        void * t30 = gm_l0;
        {
            {
                uint8_t t31 = (uint8_t)(((((uint8_t *)t30) + 12))[4] != 0);
                if (t31) {
                    goto gm_lb2;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 604, 105);
        }
gm_lb1:;
        uint8_t t32 = gm_l8;
        gm_l2 = t32;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t33 = gm_l2;
    if (t33) {
        void * t34 = gm_l0;
        gm_t9qkh0rsooc8d t35 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t34) + 20));
        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&t35) + 0));
        uint8_t t37 = (uint8_t)((t36 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t38;
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
        gm_l1 = t37;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t39 = gm_l1;
    F.ret = t39;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_kind_k6vulah(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_kind_k6vulah F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)1ULL));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)3ULL));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)4ULL));
    gm_t724v60om7sh5 t8;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 0), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 1), t4);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 2), t5);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 3), t6);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 4), t7);
    uint8_t t9 = 0;
    if (gm_eq0uniqjhmri(((uint8_t *)&t8) + 0, ((uint8_t *)&t2))) t9 = 1;
    if (gm_eq0uniqjhmri(((uint8_t *)&t8) + 1, ((uint8_t *)&t2))) t9 = 1;
    if (gm_eq0uniqjhmri(((uint8_t *)&t8) + 2, ((uint8_t *)&t2))) t9 = 1;
    if (gm_eq0uniqjhmri(((uint8_t *)&t8) + 3, ((uint8_t *)&t2))) t9 = 1;
    if (gm_eq0uniqjhmri(((uint8_t *)&t8) + 4, ((uint8_t *)&t2))) t9 = 1;
    uint8_t t10 = (uint8_t)(t9);
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t15hmfia7l7vj gm_f_lane_scalar_hgnqjfe(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lane_scalar_hgnqjfe F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t15hmfia7l7vj gm_l1;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_t15hmfia7l7vj t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t11 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)27ULL));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb3;
            }
            gm_t15hmfia7l7vj t14;
            GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t14 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)1ULL));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)2ULL));
            if (!t16) {
                goto gm_lb4;
            }
            gm_t15hmfia7l7vj t17;
            GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t17 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)3ULL));
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)3ULL));
            if (!t19) {
                goto gm_lb5;
            }
            gm_t15hmfia7l7vj t20;
            GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t20 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)4ULL));
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
            if (!t22) {
                goto gm_lb6;
            }
            gm_t15hmfia7l7vj t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t23 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)5ULL));
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)5ULL));
            if (!t25) {
                goto gm_lb7;
            }
            gm_t15hmfia7l7vj t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)7ULL));
            gm_l1 = t26;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 422, 49);
    }
gm_lb1:;
    gm_t15hmfia7l7vj t27 = gm_l1;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ts6oqppjh0ba3 gm_f_len_binop_cm50s9c(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_len_binop_cm50s9c F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ts6oqppjh0ba3 gm_l1;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t16 + 1), t15);
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
            if (!t18) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t20 + 1), t19);
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
            if (!t22) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t24;
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 1), t23);
            gm_l1 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)5ULL));
            if (!t26) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t28 + 1), t27);
            gm_l1 = t28;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)3ULL));
            if (!t30) {
                goto gm_lb6;
            }
            gm_ts6oqppjh0ba3 t31;
            GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)4ULL));
            gm_l1 = t31;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)4ULL));
            if (!t33) {
                goto gm_lb7;
            }
            gm_ts6oqppjh0ba3 t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)5ULL));
            gm_l1 = t34;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)6ULL));
            if (!t36) {
                goto gm_lb8;
            }
            gm_ts6oqppjh0ba3 t37;
            GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)6ULL));
            gm_l1 = t37;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)7ULL));
            if (!t39) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t40;
            GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)7ULL));
            gm_l1 = t40;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)8ULL));
            if (!t42) {
                goto gm_lb10;
            }
            gm_ts6oqppjh0ba3 t43;
            GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)8ULL));
            gm_l1 = t43;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)9ULL));
            if (!t45) {
                goto gm_lb11;
            }
            gm_ts6oqppjh0ba3 t46;
            GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)9ULL));
            gm_l1 = t46;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 380, 50);
    }
gm_lb1:;
    gm_ts6oqppjh0ba3 t47 = gm_l1;
    F.ret = t47;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_pat_children_e3peovr(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pat_children_e3peovr F;
    void * gm_l0; /* p */
    void * gm_l2; /* e */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)2ULL));
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = GM_LD(void *, ((((uint8_t *)t4) + 8) + 8));
            gm_l2 = t7;
            gm_closure t8 = F.l1;
            void * t9 = gm_l2;
            gm_closure t10 = t8;
            gm_node *ccx11 = t10.cx;
            void * t12 = t10.code;
            gm_b0_1 t13;
            if (GM_PTR_TAGGED(t12)) {
                ((void (*)(void *))GM_PTR_UNTAG(t12))(t9);
            } else {
                t13 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t12)(t10.env, ccx11, NULL, t9);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t14 = gm_l0;
    gm_closure t15 = ((gm_closure){(void *)gm_f_fn_b35fo2o, (void *)&F.h, cx});
    gm_f_for_each_subpat_arlrtrm(t14, t15);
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
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_sys_name_pcdoujk(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_name_pcdoujk F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 1109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)0ULL));
                    if (!t62) {
                        goto gm_lb2;
                    }
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_s78m4481dj77r));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(8));
                    gm_l1 = t63;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)1ULL));
                    if (!t65) {
                        goto gm_lb3;
                    }
                    gm_b16_8 t66;
                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sv9p44pp2n1jk));
                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(9));
                    gm_l1 = t66;
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
                    if (!t68) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t69;
                    GM_ST(void *, (uint8_t *)&t69, (void *)(gm_s8o3vqolbfl8t));
                    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(10));
                    gm_l1 = t69;
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t71 = (uint8_t)(t70 == ((uint8_t)3ULL));
                    if (!t71) {
                        goto gm_lb5;
                    }
                    gm_b16_8 t72;
                    GM_ST(void *, (uint8_t *)&t72, (void *)(gm_skti0sb80pmgp));
                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(11));
                    gm_l1 = t72;
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)4ULL));
                    if (!t74) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t75;
                    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_sb641udihu5hs));
                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(9));
                    gm_l1 = t75;
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)5ULL));
                    if (!t77) {
                        goto gm_lb7;
                    }
                    gm_b16_8 t78;
                    GM_ST(void *, (uint8_t *)&t78, (void *)(gm_s6f0l2e1iha9i));
                    GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(7));
                    gm_l1 = t78;
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)6ULL));
                    if (!t80) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t81;
                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sfku76mf5fn5d));
                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(8));
                    gm_l1 = t81;
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)7ULL));
                    if (!t83) {
                        goto gm_lb9;
                    }
                    gm_b16_8 t84;
                    GM_ST(void *, (uint8_t *)&t84, (void *)(gm_saamkuuf6jrtf));
                    GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(7));
                    gm_l1 = t84;
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)8ULL));
                    if (!t86) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t87;
                    GM_ST(void *, (uint8_t *)&t87, (void *)(gm_se3l2nlomk2pj));
                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(8));
                    gm_l1 = t87;
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)9ULL));
                    if (!t89) {
                        goto gm_lb11;
                    }
                    gm_b16_8 t90;
                    GM_ST(void *, (uint8_t *)&t90, (void *)(gm_sv1bu4l4kq188));
                    GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(7));
                    gm_l1 = t90;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)10ULL));
                    if (!t92) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t93;
                    GM_ST(void *, (uint8_t *)&t93, (void *)(gm_smatmsv0oedot));
                    GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(7));
                    gm_l1 = t93;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)11ULL));
                    if (!t95) {
                        goto gm_lb13;
                    }
                    gm_b16_8 t96;
                    GM_ST(void *, (uint8_t *)&t96, (void *)(gm_s9819enjtsd7t));
                    GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(9));
                    gm_l1 = t96;
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t98 = (uint8_t)(t97 == ((uint8_t)12ULL));
                    if (!t98) {
                        goto gm_lb14;
                    }
                    gm_b16_8 t99;
                    GM_ST(void *, (uint8_t *)&t99, (void *)(gm_sal1kdi1rij5t));
                    GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(9));
                    gm_l1 = t99;
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)13ULL));
                    if (!t101) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t102;
                    GM_ST(void *, (uint8_t *)&t102, (void *)(gm_svkvl31jmj9ne));
                    GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(11));
                    gm_l1 = t102;
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)14ULL));
                    if (!t104) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t105;
                    GM_ST(void *, (uint8_t *)&t105, (void *)(gm_siph7o6oug1g2));
                    GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(13));
                    gm_l1 = t105;
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t107 = (uint8_t)(t106 == ((uint8_t)15ULL));
                    if (!t107) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t108;
                    GM_ST(void *, (uint8_t *)&t108, (void *)(gm_seajfhgtfmhv7));
                    GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(11));
                    gm_l1 = t108;
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)16ULL));
                    if (!t110) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t111;
                    GM_ST(void *, (uint8_t *)&t111, (void *)(gm_slginip33cenb));
                    GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(13));
                    gm_l1 = t111;
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)17ULL));
                    if (!t113) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t114;
                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_sbgj0biroecr0));
                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(12));
                    gm_l1 = t114;
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t116 = (uint8_t)(t115 == ((uint8_t)18ULL));
                    if (!t116) {
                        goto gm_lb20;
                    }
                    gm_b16_8 t117;
                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sso3tuh819o23));
                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(8));
                    gm_l1 = t117;
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)19ULL));
                    if (!t119) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t120;
                    GM_ST(void *, (uint8_t *)&t120, (void *)(gm_shegcik3mpeut));
                    GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(11));
                    gm_l1 = t120;
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)20ULL));
                    if (!t122) {
                        goto gm_lb22;
                    }
                    gm_b16_8 t123;
                    GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sk1d0v1onojc1));
                    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(7));
                    gm_l1 = t123;
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)21ULL));
                    if (!t125) {
                        goto gm_lb23;
                    }
                    gm_b16_8 t126;
                    GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sp8bmcd3m68n6));
                    GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(6));
                    gm_l1 = t126;
                    goto gm_lb1;
                }
gm_lb23:;
            }
            {
                {
                    uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t128 = (uint8_t)(t127 == ((uint8_t)22ULL));
                    if (!t128) {
                        goto gm_lb24;
                    }
                    gm_b16_8 t129;
                    GM_ST(void *, (uint8_t *)&t129, (void *)(gm_smvhngj8mlfjc));
                    GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(12));
                    gm_l1 = t129;
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t131 = (uint8_t)(t130 == ((uint8_t)23ULL));
                    if (!t131) {
                        goto gm_lb25;
                    }
                    gm_b16_8 t132;
                    GM_ST(void *, (uint8_t *)&t132, (void *)(gm_s2jvv6mjt9vs3));
                    GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(12));
                    gm_l1 = t132;
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t134 = (uint8_t)(t133 == ((uint8_t)24ULL));
                    if (!t134) {
                        goto gm_lb26;
                    }
                    gm_b16_8 t135;
                    GM_ST(void *, (uint8_t *)&t135, (void *)(gm_sd9o9rh5qe8e7));
                    GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(10));
                    gm_l1 = t135;
                    goto gm_lb1;
                }
gm_lb26:;
                {
                    uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t137 = (uint8_t)(t136 == ((uint8_t)25ULL));
                    if (!t137) {
                        goto gm_lb27;
                    }
                    gm_b16_8 t138;
                    GM_ST(void *, (uint8_t *)&t138, (void *)(gm_sfd9hctnph9ef));
                    GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(11));
                    gm_l1 = t138;
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t140 = (uint8_t)(t139 == ((uint8_t)26ULL));
                    if (!t140) {
                        goto gm_lb28;
                    }
                    gm_b16_8 t141;
                    GM_ST(void *, (uint8_t *)&t141, (void *)(gm_ssj8r83l87dr2));
                    GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(15));
                    gm_l1 = t141;
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t143 = (uint8_t)(t142 == ((uint8_t)27ULL));
                    if (!t143) {
                        goto gm_lb29;
                    }
                    gm_b16_8 t144;
                    GM_ST(void *, (uint8_t *)&t144, (void *)(gm_suno9ilftpfht));
                    GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(11));
                    gm_l1 = t144;
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t146 = (uint8_t)(t145 == ((uint8_t)28ULL));
                    if (!t146) {
                        goto gm_lb30;
                    }
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_s65khs4s753q2));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(10));
                    gm_l1 = t147;
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)29ULL));
                    if (!t149) {
                        goto gm_lb31;
                    }
                    gm_b16_8 t150;
                    GM_ST(void *, (uint8_t *)&t150, (void *)(gm_sj49v74ko3ghf));
                    GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(14));
                    gm_l1 = t150;
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)30ULL));
                    if (!t152) {
                        goto gm_lb32;
                    }
                    gm_b16_8 t153;
                    GM_ST(void *, (uint8_t *)&t153, (void *)(gm_stl47boisb31o));
                    GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(10));
                    gm_l1 = t153;
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)31ULL));
                    if (!t155) {
                        goto gm_lb33;
                    }
                    gm_b16_8 t156;
                    GM_ST(void *, (uint8_t *)&t156, (void *)(gm_s86kdga2ul6h4));
                    GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(8));
                    gm_l1 = t156;
                    goto gm_lb1;
                }
gm_lb33:;
                {
                    uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t158 = (uint8_t)(t157 == ((uint8_t)32ULL));
                    if (!t158) {
                        goto gm_lb34;
                    }
                    gm_b16_8 t159;
                    GM_ST(void *, (uint8_t *)&t159, (void *)(gm_s59a022mrijic));
                    GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(8));
                    gm_l1 = t159;
                    goto gm_lb1;
                }
gm_lb34:;
            }
            {
                {
                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)33ULL));
                    if (!t161) {
                        goto gm_lb35;
                    }
                    gm_b16_8 t162;
                    GM_ST(void *, (uint8_t *)&t162, (void *)(gm_sk77bvr488rq3));
                    GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(9));
                    gm_l1 = t162;
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t164 = (uint8_t)(t163 == ((uint8_t)34ULL));
                    if (!t164) {
                        goto gm_lb36;
                    }
                    gm_b16_8 t165;
                    GM_ST(void *, (uint8_t *)&t165, (void *)(gm_s4jhjvgae4896));
                    GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(12));
                    gm_l1 = t165;
                    goto gm_lb1;
                }
gm_lb36:;
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)35ULL));
                    if (!t167) {
                        goto gm_lb37;
                    }
                    gm_b16_8 t168;
                    GM_ST(void *, (uint8_t *)&t168, (void *)(gm_sfbjh3dq66kkg));
                    GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(16));
                    gm_l1 = t168;
                    goto gm_lb1;
                }
gm_lb37:;
                {
                    uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t170 = (uint8_t)(t169 == ((uint8_t)36ULL));
                    if (!t170) {
                        goto gm_lb38;
                    }
                    gm_b16_8 t171;
                    GM_ST(void *, (uint8_t *)&t171, (void *)(gm_skqa2fjpbsodp));
                    GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(8));
                    gm_l1 = t171;
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)37ULL));
                    if (!t173) {
                        goto gm_lb39;
                    }
                    gm_b16_8 t174;
                    GM_ST(void *, (uint8_t *)&t174, (void *)(gm_s84p47580vnhr));
                    GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(11));
                    gm_l1 = t174;
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)38ULL));
                    if (!t176) {
                        goto gm_lb40;
                    }
                    gm_b16_8 t177;
                    GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sk0bnuggr6sri));
                    GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(13));
                    gm_l1 = t177;
                    goto gm_lb1;
                }
gm_lb40:;
                {
                    uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t179 = (uint8_t)(t178 == ((uint8_t)39ULL));
                    if (!t179) {
                        goto gm_lb41;
                    }
                    gm_b16_8 t180;
                    GM_ST(void *, (uint8_t *)&t180, (void *)(gm_siqaapb0mqsrg));
                    GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(13));
                    gm_l1 = t180;
                    goto gm_lb1;
                }
gm_lb41:;
                {
                    uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)40ULL));
                    if (!t182) {
                        goto gm_lb42;
                    }
                    gm_b16_8 t183;
                    GM_ST(void *, (uint8_t *)&t183, (void *)(gm_sdtlgdl6ed52a));
                    GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(13));
                    gm_l1 = t183;
                    goto gm_lb1;
                }
gm_lb42:;
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)41ULL));
                    if (!t185) {
                        goto gm_lb43;
                    }
                    gm_b16_8 t186;
                    GM_ST(void *, (uint8_t *)&t186, (void *)(gm_smfprcpea3ibe));
                    GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(9));
                    gm_l1 = t186;
                    goto gm_lb1;
                }
gm_lb43:;
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)42ULL));
                    if (!t188) {
                        goto gm_lb44;
                    }
                    gm_b16_8 t189;
                    GM_ST(void *, (uint8_t *)&t189, (void *)(gm_si8jv2q8d22kl));
                    GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(9));
                    gm_l1 = t189;
                    goto gm_lb1;
                }
gm_lb44:;
                {
                    uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t191 = (uint8_t)(t190 == ((uint8_t)43ULL));
                    if (!t191) {
                        goto gm_lb45;
                    }
                    gm_b16_8 t192;
                    GM_ST(void *, (uint8_t *)&t192, (void *)(gm_skm4ndn7op5l5));
                    GM_ST(uintptr_t, (uint8_t *)&t192 + 8, (uintptr_t)(13));
                    gm_l1 = t192;
                    goto gm_lb1;
                }
gm_lb45:;
            }
            {
                {
                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)44ULL));
                    if (!t194) {
                        goto gm_lb46;
                    }
                    gm_b16_8 t195;
                    GM_ST(void *, (uint8_t *)&t195, (void *)(gm_stclkv4qnta30));
                    GM_ST(uintptr_t, (uint8_t *)&t195 + 8, (uintptr_t)(8));
                    gm_l1 = t195;
                    goto gm_lb1;
                }
gm_lb46:;
                {
                    uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)45ULL));
                    if (!t197) {
                        goto gm_lb47;
                    }
                    gm_b16_8 t198;
                    GM_ST(void *, (uint8_t *)&t198, (void *)(gm_s7ri8monh3c4h));
                    GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(7));
                    gm_l1 = t198;
                    goto gm_lb1;
                }
gm_lb47:;
                {
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)46ULL));
                    if (!t200) {
                        goto gm_lb48;
                    }
                    gm_b16_8 t201;
                    GM_ST(void *, (uint8_t *)&t201, (void *)(gm_s26ul1d5snk55));
                    GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(8));
                    gm_l1 = t201;
                    goto gm_lb1;
                }
gm_lb48:;
                {
                    uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t203 = (uint8_t)(t202 == ((uint8_t)47ULL));
                    if (!t203) {
                        goto gm_lb49;
                    }
                    gm_b16_8 t204;
                    GM_ST(void *, (uint8_t *)&t204, (void *)(gm_s1pfh89airaa0));
                    GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(12));
                    gm_l1 = t204;
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)48ULL));
                    if (!t206) {
                        goto gm_lb50;
                    }
                    gm_b16_8 t207;
                    GM_ST(void *, (uint8_t *)&t207, (void *)(gm_slkubuckp49ih));
                    GM_ST(uintptr_t, (uint8_t *)&t207 + 8, (uintptr_t)(11));
                    gm_l1 = t207;
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t209 = (uint8_t)(t208 == ((uint8_t)49ULL));
                    if (!t209) {
                        goto gm_lb51;
                    }
                    gm_b16_8 t210;
                    GM_ST(void *, (uint8_t *)&t210, (void *)(gm_sf5jsgjp29cqn));
                    GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(13));
                    gm_l1 = t210;
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t212 = (uint8_t)(t211 == ((uint8_t)50ULL));
                    if (!t212) {
                        goto gm_lb52;
                    }
                    gm_b16_8 t213;
                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_sik1l49uru5dh));
                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(12));
                    gm_l1 = t213;
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t215 = (uint8_t)(t214 == ((uint8_t)51ULL));
                    if (!t215) {
                        goto gm_lb53;
                    }
                    gm_b16_8 t216;
                    GM_ST(void *, (uint8_t *)&t216, (void *)(gm_skk6lm5m17t6v));
                    GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(10));
                    gm_l1 = t216;
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)52ULL));
                    if (!t218) {
                        goto gm_lb54;
                    }
                    gm_b16_8 t219;
                    GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sed3elknidrs3));
                    GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(10));
                    gm_l1 = t219;
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t221 = (uint8_t)(t220 == ((uint8_t)53ULL));
                    if (!t221) {
                        goto gm_lb55;
                    }
                    gm_b16_8 t222;
                    GM_ST(void *, (uint8_t *)&t222, (void *)(gm_sfcjpmkuggqo3));
                    GM_ST(uintptr_t, (uint8_t *)&t222 + 8, (uintptr_t)(9));
                    gm_l1 = t222;
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t224 = (uint8_t)(t223 == ((uint8_t)54ULL));
                    if (!t224) {
                        goto gm_lb56;
                    }
                    gm_b16_8 t225;
                    GM_ST(void *, (uint8_t *)&t225, (void *)(gm_su6ipjjrnjs7p));
                    GM_ST(uintptr_t, (uint8_t *)&t225 + 8, (uintptr_t)(9));
                    gm_l1 = t225;
                    goto gm_lb1;
                }
gm_lb56:;
            }
            {
                {
                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t227 = (uint8_t)(t226 == ((uint8_t)55ULL));
                    if (!t227) {
                        goto gm_lb57;
                    }
                    gm_b16_8 t228;
                    GM_ST(void *, (uint8_t *)&t228, (void *)(gm_sqllcl53lfq39));
                    GM_ST(uintptr_t, (uint8_t *)&t228 + 8, (uintptr_t)(9));
                    gm_l1 = t228;
                    goto gm_lb1;
                }
gm_lb57:;
                {
                    uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)56ULL));
                    if (!t230) {
                        goto gm_lb58;
                    }
                    gm_b16_8 t231;
                    GM_ST(void *, (uint8_t *)&t231, (void *)(gm_sa669t7kcvnjd));
                    GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(12));
                    gm_l1 = t231;
                    goto gm_lb1;
                }
gm_lb58:;
                {
                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t233 = (uint8_t)(t232 == ((uint8_t)57ULL));
                    if (!t233) {
                        goto gm_lb59;
                    }
                    gm_b16_8 t234;
                    GM_ST(void *, (uint8_t *)&t234, (void *)(gm_shog0h99m5q6p));
                    GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(13));
                    gm_l1 = t234;
                    goto gm_lb1;
                }
gm_lb59:;
                gm_trap("no match arm matched the scrutinee", gm_srcod98slk3vnra, 863, 44);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t235 = gm_l1;
        F.ret = t235;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1);
