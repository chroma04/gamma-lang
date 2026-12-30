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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3tk35cb5co_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t pe[3]; } gm_tbgiuvo2j5vcs;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_tmn7n0n9raou5 f0; gm_t88rcucg1b7uk f1; } gm_tm7p68clol9c3;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_b16_8 v1; } f1; } gm_tvbp5g7fh5fh0;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgiuvo2j5vcs) == 12 && _Alignof(gm_tbgiuvo2j5vcs) == 4 && offsetof(gm_tbgiuvo2j5vcs, f0) == 0 && offsetof(gm_tbgiuvo2j5vcs, f1) == 8, "layout of `?Coercion`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_tiilmfd16v3fc f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tj44oivvogvtl;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tm7p68clol9c3) == 12 && _Alignof(gm_tm7p68clol9c3) == 4 && offsetof(gm_tm7p68clol9c3, f0) == 0 && offsetof(gm_tm7p68clol9c3, f1) == 8, "layout of `Step`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tvbp5g7fh5fh0) == 24 && _Alignof(gm_tvbp5g7fh5fh0) == 8 && offsetof(gm_tvbp5g7fh5fh0, f0) == 0 && offsetof(gm_tvbp5g7fh5fh0, f1) == 8, "layout of `LiftResult`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tj44oivvogvtl) == 40 && _Alignof(gm_tj44oivvogvtl) == 8 && offsetof(gm_tj44oivvogvtl, f0) == 0 && offsetof(gm_tj44oivvogvtl, f1) == 24, "layout of `Performed`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_adds_const_e6d4bkb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_anonymous_fits_fos7j4v {
    gm_frame h;
    gm_t0mglksrkfa5e l10; /* f */
    uint8_t ret;
};
struct gm_fr_apply_steps_fd8cr97 {
    gm_frame h;
    void * ret;
};
struct gm_fr_base_coercion_t3tgsf0 {
    gm_frame h;
    gm_tddtjfggdat0d l25; /* a */
    gm_tddtjfggdat0d l26; /* b */
    gm_tbgiuvo2j5vcs ret;
};
struct gm_fr_coerce_sudc6c1 {
    gm_frame h;
    gm_t4gut2c9fj1kt l11; /* d */
    gm_tddtjfggdat0d l26; /* b */
    gm_tddtjfggdat0d l27; /* a */
    gm_tddtjfggdat0d l31; /* a */
    gm_t4gut2c9fj1kt l37; /* d */
    void * ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_current_pi1jlgk {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_embedded_slice_olca1k4 {
    gm_frame h;
    void * ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_c3p9jvl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_mcu2r7e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vhibpt8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_9huj44a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_dr0nbiu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ns6dben {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_6canco6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_pointer_coercion_a03b7p1 {
    gm_frame h;
    void * l0; /* s */
    uint8_t l13; /* tc */
    gm_t88rcucg1b7uk l14; /* te */
    uint8_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3onuaru {
    gm_frame h;
    gm_tj44oivvogvtl l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_f21bjke {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_joldpsp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2rchp81 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_dhs3lgm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_s9eh08e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_2l0gof5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_same_shape_m0o6aok {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_fsnl6fa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_special_coercion_pfj57bc {
    gm_frame h;
    void * ret;
};
struct gm_fr_src_array_ok_og10umr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_steps_for_768gb3b {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* out */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_steps_into_vts72l5 {
    gm_frame h;
    uint8_t ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq81vcjfc7lo(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqq39g9duc08(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_adds_const_e6d4bkb(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) uint8_t gm_f_anonymous_fits_fos7j4v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_anonymous_fits_fos7j4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_apply_steps_fd8cr97(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_apply_steps_fd8cr97_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_array_as_slice_gvflfg2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_array_as_slice_gvflfg2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tbgiuvo2j5vcs gm_f_base_coercion_t3tgsf0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tbgiuvo2j5vcs gm_f_base_coercion_t3tgsf0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_convert_part_epnfqq9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_convert_part_epnfqq9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void * gm_f_embedded_slice_olca1k4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_embedded_slice_olca1k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_embeds_2jpqm45(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3p9jvl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mcu2r7e(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vhibpt8(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr0nbiu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr0nbiu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_hidden_field_u7uao2s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_held_temp_d00dm1p(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_positional_array_6sufsk8(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lift_variant_ptko7np(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_lift_variant_ptko7np_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_list_6canco6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6canco6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_pointer_coercion_a03b7p1(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3onuaru(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3onuaru_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f21bjke(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm7p68clol9c3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f21bjke_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm7p68clol9c3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_joldpsp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_joldpsp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2rchp81(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2rchp81_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dhs3lgm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dhs3lgm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_same_2l0gof5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) uint8_t gm_f_same_shape_m0o6aok(void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_set_contains_8v9ep9m(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_soa_coerce_c57qnm7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_soa_coerce_c57qnm7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_special_coercion_pfj57bc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_special_coercion_pfj57bc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_src_array_ok_og10umr(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) uint8_t gm_f_steps_into_vts72l5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3, void * a4);
__attribute__((aligned(4))) uint8_t gm_f_steps_into_vts72l5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3, void * a4);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern const gm_k3tk35cb5co_t gm_k3tk35cb5co[1] __attribute__((aligned(8)));
extern const uint8_t gm_s8kqvufq85h9e[77];
extern const uint8_t gm_sgpahsg79gte4[26];
extern const uint8_t gm_sn1h26ucppu4i[110];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src4vq75vtnd3bq[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ste817enr6egu[95];
extern const gm_tmpl gm_tpl5st0uuf0quab;
extern const gm_tmpl gm_tpl9v8qcr7jilen;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq81vcjfc7lo(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 8) == 0;
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqq39g9duc08(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    for (uintptr_t i = 0; i < n; i++) if (!gm_eq0iqiubfm7e(pa + i * 16, pb + i * 16)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coercion_steps_ibqvhta F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_f_steps_for_768gb3b((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coercion_steps_ibqvhta F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_f_steps_for_768gb3b_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3p9jvl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_c3p9jvl F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mcu2r7e(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_mcu2r7e F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vhibpt8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vhibpt8 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_89glhjr F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_tl874t2atnlh3 t5 = gm_l1;
    gm_b16_8 t6 = gm_l2;
    gm_b0_1 t7 = gm_f_report_eardf07((void *)NULL, cx, NULL, t4, t5, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_89glhjr F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_tl874t2atnlh3 t5 = gm_l1;
    gm_b16_8 t6 = gm_l2;
    gm_b0_1 t7 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_9huj44a F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* msg */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_9huj44a F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* msg */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr0nbiu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dr0nbiu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ste817enr6egu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(94));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5st0uuf0quab), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr0nbiu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dr0nbiu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ste817enr6egu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(94));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5st0uuf0quab), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ns6dben F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgpahsg79gte4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9v8qcr7jilen), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ns6dben F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgpahsg79gte4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9v8qcr7jilen), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_infer_3o82a0b F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 320, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)2ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_error_8k27gd1 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    gm_f_kind_jcnt4hm((void *)&t4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)27ULL)));
    gm_tlehlk3mrhb8h t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)27ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) void gm_f_list_6canco6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6canco6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_mcu2r7e();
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
inline __attribute__((aligned(4))) void gm_f_list_6canco6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6canco6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_mcu2r7e();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3onuaru(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_3onuaru F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vhibpt8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_s9eh08e((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3onuaru_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_3onuaru F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vhibpt8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_s9eh08e_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f21bjke(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm7p68clol9c3 a1) {
    struct gm_fr_push_f21bjke F;
    void * gm_l0; /* l */
    gm_tm7p68clol9c3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_mcu2r7e();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2rchp81((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tm7p68clol9c3 t15 = gm_l1;
    GM_ST(gm_tm7p68clol9c3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f21bjke_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm7p68clol9c3 a1) {
    struct gm_fr_push_f21bjke F;
    void * gm_l0; /* l */
    gm_tm7p68clol9c3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_mcu2r7e();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2rchp81_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tm7p68clol9c3 t15 = gm_l1;
    GM_ST(gm_tm7p68clol9c3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_joldpsp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_joldpsp F;
    void * gm_l0; /* l */
    gm_thsh8t5u55gps gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_c3p9jvl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dhs3lgm((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 20), ((uint8_t *)a1), 20);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_joldpsp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_joldpsp F;
    void * gm_l0; /* l */
    gm_thsh8t5u55gps gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_c3p9jvl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dhs3lgm_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 20), ((uint8_t *)a1), 20);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2rchp81(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2rchp81 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2rchp81_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2rchp81 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dhs3lgm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dhs3lgm F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)20ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dhs3lgm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dhs3lgm F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)20ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_s9eh08e F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_s9eh08e F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_eardf07 F;
    void * gm_l0; /* ds */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t4gut2c9fj1kt t5;
    gm_f_error_s6hn871((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_eardf07 F;
    void * gm_l0; /* ds */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t4gut2c9fj1kt t5;
    gm_f_error_s6hn871_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_same_2l0gof5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_same_2l0gof5 F;
    gm_t88rcucg1b7uk gm_l0; /* a */
    GM_STACK_CHECK(&F, 37u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_pointer_coercion_a03b7p1 *)((&F.h)->up))->l14));
    uint8_t t4 = (gm_eq9m6mvtmgde(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_pointer_coercion_a03b7p1 *)((&F.h)->up))->l13));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_pointer_coercion_a03b7p1 *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t7 = gm_l0;
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_pointer_coercion_a03b7p1 *)((&F.h)->up))->l14));
            uint8_t t9 = gm_f_adds_const_e6d4bkb(t6, GM_CONV(gm_csguankko4lmhd, t7), GM_CONV(gm_csguankko4lmhd, t8));
            gm_l2 = t9;
        } else {
            gm_l2 = ((uint8_t)0);
        }
        uint8_t t10 = gm_l2;
        gm_l1 = t10;
    }
    uint8_t t11 = gm_l1;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_8uijkbs F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_8uijkbs F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_fsnl6fa F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_fsnl6fa F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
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
    gm_b0_1 t8 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
__attribute__((aligned(4))) uint8_t gm_f_adds_const_e6d4bkb(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_adds_const_e6d4bkb F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    void * gm_l3; /* tys */
    uint8_t gm_l4; /* sc */
    gm_t88rcucg1b7uk gm_l5; /* p */
    uint8_t gm_l6; /* tc */
    gm_t88rcucg1b7uk gm_l7; /* q */
    uint8_t gm_l8; /* sc */
    gm_t88rcucg1b7uk gm_l9; /* p */
    uint8_t gm_l10; /* tc */
    gm_t88rcucg1b7uk gm_l11; /* q */
    uint8_t gm_l12; /* sc */
    gm_t88rcucg1b7uk gm_l13; /* p */
    uint8_t gm_l14; /* tc */
    gm_t88rcucg1b7uk gm_l15; /* q */
    gm_t88rcucg1b7uk gm_l16; /* a */
    gm_t88rcucg1b7uk gm_l17; /* b */
    gm_t88rcucg1b7uk gm_l18; /* e1 */
    gm_t88rcucg1b7uk gm_l19; /* a */
    gm_t88rcucg1b7uk gm_l20; /* e2 */
    gm_t88rcucg1b7uk gm_l21; /* b */
    GM_STACK_CHECK(&F, 722u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_tlehlk3mrhb8h gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_tlehlk3mrhb8h gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_tlehlk3mrhb8h gm_l32;
    gm_tlehlk3mrhb8h gm_l33;
    uint8_t gm_l34;
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_l3 = t20;
    void * t21 = gm_l3;
    gm_t88rcucg1b7uk t22 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l22, t21, GM_CONV(gm_csguankko4lmhd, t22));
    {
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)8ULL));
            if (!t24) {
                goto gm_lb2;
            }
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 8));
            gm_l4 = t25;
            gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l22) + 8) + 4));
            gm_l5 = t26;
            {
                {
                    void * t27 = gm_l3;
                    gm_t88rcucg1b7uk t28 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l23, t27, GM_CONV(gm_csguankko4lmhd, t28));
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
                    if (!t30) {
                        goto gm_lb4;
                    }
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 8));
                    gm_l6 = t31;
                    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 4));
                    gm_l7 = t32;
                    uint8_t t33 = gm_l6;
                    if (t33) {
                        gm_t88rcucg1b7uk t34 = gm_l5;
                        gm_t88rcucg1b7uk t35 = gm_l7;
                        uint8_t t36 = (gm_eq9m6mvtmgde(((uint8_t *)&t34), ((uint8_t *)&t35)));
                        if (t36) {
                            uint8_t t37 = gm_l4;
                            uint8_t t38 = (uint8_t)!t37;
                            gm_l25 = t38;
                        } else {
                            void * t39 = gm_l0;
                            gm_t88rcucg1b7uk t40 = gm_l5;
                            gm_t88rcucg1b7uk t41 = gm_l7;
                            uint8_t t42 = gm_f_adds_const_e6d4bkb(t39, GM_CONV(gm_csguankko4lmhd, t40), GM_CONV(gm_csguankko4lmhd, t41));
                            gm_l25 = t42;
                        }
                        uint8_t t43 = gm_l25;
                        gm_l24 = t43;
                    } else {
                        gm_l24 = ((uint8_t)0);
                    }
                    uint8_t t44 = gm_l24;
                    F.ret = t44;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)9ULL));
            if (!t46) {
                goto gm_lb5;
            }
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 8));
            gm_l8 = t47;
            gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l22) + 8) + 4));
            gm_l9 = t48;
            {
                {
                    void * t49 = gm_l3;
                    gm_t88rcucg1b7uk t50 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l26, t49, GM_CONV(gm_csguankko4lmhd, t50));
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)9ULL));
                    if (!t52) {
                        goto gm_lb7;
                    }
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 8));
                    gm_l10 = t53;
                    gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
                    gm_l11 = t54;
                    uint8_t t55 = gm_l10;
                    if (t55) {
                        gm_t88rcucg1b7uk t56 = gm_l9;
                        gm_t88rcucg1b7uk t57 = gm_l11;
                        uint8_t t58 = (gm_eq9m6mvtmgde(((uint8_t *)&t56), ((uint8_t *)&t57)));
                        if (t58) {
                            uint8_t t59 = gm_l8;
                            uint8_t t60 = (uint8_t)!t59;
                            gm_l28 = t60;
                        } else {
                            void * t61 = gm_l0;
                            gm_t88rcucg1b7uk t62 = gm_l9;
                            gm_t88rcucg1b7uk t63 = gm_l11;
                            uint8_t t64 = gm_f_adds_const_e6d4bkb(t61, GM_CONV(gm_csguankko4lmhd, t62), GM_CONV(gm_csguankko4lmhd, t63));
                            gm_l28 = t64;
                        }
                        uint8_t t65 = gm_l28;
                        gm_l27 = t65;
                    } else {
                        gm_l27 = ((uint8_t)0);
                    }
                    uint8_t t66 = gm_l27;
                    F.ret = t66;
                    goto gm_fret;
                }
gm_lb7:;
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)10ULL));
            if (!t68) {
                goto gm_lb8;
            }
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 8));
            gm_l12 = t69;
            gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l22) + 8) + 4));
            gm_l13 = t70;
            {
                {
                    void * t71 = gm_l3;
                    gm_t88rcucg1b7uk t72 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l29, t71, GM_CONV(gm_csguankko4lmhd, t72));
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)10ULL));
                    if (!t74) {
                        goto gm_lb10;
                    }
                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                    gm_l14 = t75;
                    gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 4));
                    gm_l15 = t76;
                    uint8_t t77 = gm_l14;
                    if (t77) {
                        gm_t88rcucg1b7uk t78 = gm_l13;
                        gm_t88rcucg1b7uk t79 = gm_l15;
                        uint8_t t80 = (gm_eq9m6mvtmgde(((uint8_t *)&t78), ((uint8_t *)&t79)));
                        if (t80) {
                            uint8_t t81 = gm_l12;
                            uint8_t t82 = (uint8_t)!t81;
                            gm_l31 = t82;
                        } else {
                            void * t83 = gm_l0;
                            gm_t88rcucg1b7uk t84 = gm_l13;
                            gm_t88rcucg1b7uk t85 = gm_l15;
                            uint8_t t86 = gm_f_adds_const_e6d4bkb(t83, GM_CONV(gm_csguankko4lmhd, t84), GM_CONV(gm_csguankko4lmhd, t85));
                            gm_l31 = t86;
                        }
                        uint8_t t87 = gm_l31;
                        gm_l30 = t87;
                    } else {
                        gm_l30 = ((uint8_t)0);
                    }
                    uint8_t t88 = gm_l30;
                    F.ret = t88;
                    goto gm_fret;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)13ULL));
            if (!t90) {
                goto gm_lb11;
            }
            gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l22) + 8));
            gm_l16 = t91;
            {
                {
                    void * t92 = gm_l3;
                    gm_t88rcucg1b7uk t93 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l32, t92, GM_CONV(gm_csguankko4lmhd, t93));
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)13ULL));
                    if (!t95) {
                        goto gm_lb13;
                    }
                    gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l32) + 8));
                    gm_l17 = t96;
                    void * t97 = gm_l0;
                    gm_t88rcucg1b7uk t98 = gm_l16;
                    gm_t88rcucg1b7uk t99 = gm_l17;
                    uint8_t t100 = gm_f_adds_const_e6d4bkb(t97, GM_CONV(gm_csguankko4lmhd, t98), GM_CONV(gm_csguankko4lmhd, t99));
                    F.ret = t100;
                    goto gm_fret;
                }
gm_lb13:;
            }
gm_lb12:;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)14ULL));
            if (!t102) {
                goto gm_lb14;
            }
            gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l22) + 8));
            gm_l18 = t103;
            gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l22) + 8) + 4));
            gm_l19 = t104;
            {
                {
                    void * t105 = gm_l3;
                    gm_t88rcucg1b7uk t106 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l33, t105, GM_CONV(gm_csguankko4lmhd, t106));
                    uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                    uint8_t t108 = (uint8_t)(t107 == ((uint8_t)14ULL));
                    if (!t108) {
                        goto gm_lb16;
                    }
                    gm_t88rcucg1b7uk t109 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l33) + 8));
                    gm_l20 = t109;
                    gm_t88rcucg1b7uk t110 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l33) + 8) + 4));
                    gm_l21 = t110;
                    gm_t88rcucg1b7uk t111 = gm_l18;
                    gm_t88rcucg1b7uk t112 = gm_l20;
                    uint8_t t113 = (gm_eq9m6mvtmgde(((uint8_t *)&t111), ((uint8_t *)&t112)));
                    if (t113) {
                        void * t114 = gm_l0;
                        gm_t88rcucg1b7uk t115 = gm_l19;
                        gm_t88rcucg1b7uk t116 = gm_l21;
                        uint8_t t117 = gm_f_adds_const_e6d4bkb(t114, GM_CONV(gm_csguankko4lmhd, t115), GM_CONV(gm_csguankko4lmhd, t116));
                        gm_l34 = t117;
                    } else {
                        gm_l34 = ((uint8_t)0);
                    }
                    uint8_t t118 = gm_l34;
                    F.ret = t118;
                    goto gm_fret;
                }
gm_lb16:;
            }
gm_lb15:;
            goto gm_lb1;
        }
gm_lb14:;
        {
            goto gm_lb1;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 275, 5);
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_anonymous_fits_fos7j4v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_anonymous_fits_fos7j4v F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l4; /* elems */
    gm_b16_8 gm_l5; /* names */
    gm_b16_8 gm_l6; /* fields */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_tbccvikg6b96e gm_l11; /* a */
    gm_tbccvikg6b96e gm_l12; /* b */
    GM_STACK_CHECK(&F, 912u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_ttu09lij36f8c gm_l21;
    gm_t8ta482bl6be0 gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l3 = t17;
    {
        {
            {
                void * t18 = gm_l3;
                gm_t88rcucg1b7uk t19 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t18, GM_CONV(gm_csguankko4lmhd, t19));
            }
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)12ULL));
            if (!t21) {
                goto gm_lb2;
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
            gm_l4 = t22;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l14) + 8) + 16));
            gm_l5 = t23;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
            if (t25) {
                gm_l15 = ((uint8_t)1);
            } else {
                void * t26 = gm_l3;
                gm_t88rcucg1b7uk t27 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l17, t26, GM_CONV(gm_csguankko4lmhd, t27));
                {
                    {
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)17ULL));
                        if (!t29) {
                            goto gm_lb4;
                        }
                        gm_l16 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l16 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 370, 26);
                }
gm_lb3:;
                uint8_t t30 = gm_l16;
                gm_l15 = t30;
            }
            uint8_t t31 = gm_l15;
            if (t31) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            {
                void * t32 = gm_l0;
                void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
                gm_t88rcucg1b7uk t34 = gm_l2;
                gm_f_struct_fields_chqu3it((void *)&gm_l18, t33, GM_CONV(gm_csguankko4lmhd, t34));
            }
            uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
            if (t35) {
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                gm_l6 = t36;
            } else {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t39 = (!(t37 == t38));
            if (t39) {
                gm_l19 = ((uint8_t)1);
            } else {
                void * t40 = gm_l0;
                gm_t88rcucg1b7uk t41 = gm_l2;
                gm_f_hidden_field_u7uao2s((void *)&gm_l21, t40, GM_CONV(gm_csguankko4lmhd, t41));
                {
                    {
                        uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l21))[32] != 0);
                        if (t42) {
                            goto gm_lb7;
                        }
                        gm_l20 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l20 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 372, 39);
                }
gm_lb6:;
                uint8_t t43 = gm_l20;
                gm_l19 = t43;
            }
            uint8_t t44 = gm_l19;
            if (t44) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t45 = gm_l6;
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
            gm_l7 = t46;
            gm_l8 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t47 = gm_l8;
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb9;
                    }
                    {
                        {
                            uint64_t t50 = gm_l8;
                            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t53 = gm_l8;
                            gm_t0mglksrkfa5e t54 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t51) + (uintptr_t)t53 * 40));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l22 + 0), t50);
                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l22 + 8), t54);
                        }
                        {
                            {
                                uint64_t t55 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                gm_l9 = t55;
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l22) + 8), 40);
                                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t59 = gm_l9;
                                if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_src4vq75vtnd3bq, 374, 26);
                                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t57) + (uintptr_t)t59 * 16));
                                uint8_t t61 = (!gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t60)));
                                if (t61) {
                                    gm_l23 = ((uint8_t)1);
                                } else {
                                    gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                    void * t63 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t65 = gm_l9;
                                    if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_src4vq75vtnd3bq, 374, 50);
                                    gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t63) + (uintptr_t)t65 * 4));
                                    uint8_t t67 = (!gm_eq9m6mvtmgde(((uint8_t *)&t62), ((uint8_t *)&t66)));
                                    gm_l23 = t67;
                                }
                                uint8_t t68 = gm_l23;
                                if (t68) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 373, 5);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t69 = gm_l8;
                    uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t70;
                }
            }
gm_lb9:;
            {
                void * t71 = gm_l0;
                void * t72 = GM_LD(void *, (((uint8_t *)t71) + 384));
                gm_t88rcucg1b7uk t73 = gm_l1;
                gm_f_layout_a5ovnrm((void *)&gm_l11, (void *)NULL, cx, NULL, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t74 = gm_l0;
                void * t75 = GM_LD(void *, (((uint8_t *)t74) + 384));
                gm_t88rcucg1b7uk t76 = gm_l2;
                gm_f_layout_a5ovnrm((void *)&gm_l12, (void *)NULL, cx, NULL, t75, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
            uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
            uint8_t t79 = ((t77 == t78));
            if (t79) {
                uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t82 = ((t80 == t81));
                gm_l25 = t82;
            } else {
                gm_l25 = ((uint8_t)0);
            }
            uint8_t t83 = gm_l25;
            if (t83) {
                gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 16));
                gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                uint8_t t86 = (gm_eq81vcjfc7lo(((uint8_t *)&t84), ((uint8_t *)&t85)));
                gm_l24 = t86;
            } else {
                gm_l24 = ((uint8_t)0);
            }
            uint8_t t87 = gm_l24;
            gm_l13 = t87;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l13 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t88 = gm_l13;
    F.ret = t88;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_anonymous_fits_fos7j4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_anonymous_fits_fos7j4v F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l4; /* elems */
    gm_b16_8 gm_l5; /* names */
    gm_b16_8 gm_l6; /* fields */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_tbccvikg6b96e gm_l11; /* a */
    gm_tbccvikg6b96e gm_l12; /* b */
    GM_STACK_CHECK(&F, 912u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_ttu09lij36f8c gm_l21;
    gm_t8ta482bl6be0 gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l3 = t17;
    {
        {
            {
                void * t18 = gm_l3;
                gm_t88rcucg1b7uk t19 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t18, GM_CONV(gm_csguankko4lmhd, t19));
            }
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)12ULL));
            if (!t21) {
                goto gm_lb2;
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
            gm_l4 = t22;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l14) + 8) + 16));
            gm_l5 = t23;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
            if (t25) {
                gm_l15 = ((uint8_t)1);
            } else {
                void * t26 = gm_l3;
                gm_t88rcucg1b7uk t27 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l17, t26, GM_CONV(gm_csguankko4lmhd, t27));
                {
                    {
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)17ULL));
                        if (!t29) {
                            goto gm_lb4;
                        }
                        gm_l16 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l16 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 370, 26);
                }
gm_lb3:;
                uint8_t t30 = gm_l16;
                gm_l15 = t30;
            }
            uint8_t t31 = gm_l15;
            if (t31) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            {
                void * t32 = gm_l0;
                void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
                gm_t88rcucg1b7uk t34 = gm_l2;
                gm_f_struct_fields_chqu3it((void *)&gm_l18, t33, GM_CONV(gm_csguankko4lmhd, t34));
            }
            uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
            if (t35) {
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                gm_l6 = t36;
            } else {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t39 = (!(t37 == t38));
            if (t39) {
                gm_l19 = ((uint8_t)1);
            } else {
                void * t40 = gm_l0;
                gm_t88rcucg1b7uk t41 = gm_l2;
                gm_f_hidden_field_u7uao2s((void *)&gm_l21, t40, GM_CONV(gm_csguankko4lmhd, t41));
                {
                    {
                        uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l21))[32] != 0);
                        if (t42) {
                            goto gm_lb7;
                        }
                        gm_l20 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l20 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 372, 39);
                }
gm_lb6:;
                uint8_t t43 = gm_l20;
                gm_l19 = t43;
            }
            uint8_t t44 = gm_l19;
            if (t44) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t45 = gm_l6;
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
            gm_l7 = t46;
            gm_l8 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t47 = gm_l8;
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb9;
                    }
                    {
                        {
                            uint64_t t50 = gm_l8;
                            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t53 = gm_l8;
                            gm_t0mglksrkfa5e t54 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t51) + (uintptr_t)t53 * 40));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l22 + 0), t50);
                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l22 + 8), t54);
                        }
                        {
                            {
                                uint64_t t55 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                gm_l9 = t55;
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l22) + 8), 40);
                                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t59 = gm_l9;
                                if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_src4vq75vtnd3bq, 374, 26);
                                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t57) + (uintptr_t)t59 * 16));
                                uint8_t t61 = (!gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t60)));
                                if (t61) {
                                    gm_l23 = ((uint8_t)1);
                                } else {
                                    gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                    void * t63 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t65 = gm_l9;
                                    if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_src4vq75vtnd3bq, 374, 50);
                                    gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t63) + (uintptr_t)t65 * 4));
                                    uint8_t t67 = (!gm_eq9m6mvtmgde(((uint8_t *)&t62), ((uint8_t *)&t66)));
                                    gm_l23 = t67;
                                }
                                uint8_t t68 = gm_l23;
                                if (t68) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 373, 5);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t69 = gm_l8;
                    uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t70;
                }
            }
gm_lb9:;
            {
                void * t71 = gm_l0;
                void * t72 = GM_LD(void *, (((uint8_t *)t71) + 384));
                gm_t88rcucg1b7uk t73 = gm_l1;
                gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t74 = gm_l0;
                void * t75 = GM_LD(void *, (((uint8_t *)t74) + 384));
                gm_t88rcucg1b7uk t76 = gm_l2;
                gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t75, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
            uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
            uint8_t t79 = ((t77 == t78));
            if (t79) {
                uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t82 = ((t80 == t81));
                gm_l25 = t82;
            } else {
                gm_l25 = ((uint8_t)0);
            }
            uint8_t t83 = gm_l25;
            if (t83) {
                gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 16));
                gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                uint8_t t86 = (gm_eq81vcjfc7lo(((uint8_t *)&t84), ((uint8_t *)&t85)));
                gm_l24 = t86;
            } else {
                gm_l24 = ((uint8_t)0);
            }
            uint8_t t87 = gm_l24;
            gm_l13 = t87;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l13 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t88 = gm_l13;
    F.ret = t88;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_apply_steps_fd8cr97(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_apply_steps_fd8cr97 F;
    void * gm_l0; /* e0 */
    gm_b16_8 gm_l1; /* steps */
    void * gm_l2; /* e */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tm7p68clol9c3 gm_l5; /* s */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l4;
                {
                    {
                        gm_tm7p68clol9c3 t15 = GM_LD(gm_tm7p68clol9c3, (((uint8_t *)t12) + (uintptr_t)t14 * 12));
                        gm_l5 = t15;
                        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                        gm_tmn7n0n9raou5 t17 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&gm_l5));
                        void * t18 = gm_l2;
                        gm_t8jsc4n9vp2ib t19;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t19 + 0), t17);
                        GM_ST(void *, ((uint8_t *)&t19 + 8), t18);
                        void * t20 = gm_l2;
                        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
                        gm_t2utdmquh0c0o t22;
                        memset(&t22, 0, sizeof t22);
                        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t22 + 8), t19);
                        void * t23 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t16, &t22, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l2 = t23;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 209, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l4;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t25;
        }
    }
gm_lb1:;
    void * t26 = gm_l2;
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_apply_steps_fd8cr97_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_apply_steps_fd8cr97 F;
    void * gm_l0; /* e0 */
    gm_b16_8 gm_l1; /* steps */
    void * gm_l2; /* e */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tm7p68clol9c3 gm_l5; /* s */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l4;
                {
                    {
                        gm_tm7p68clol9c3 t15 = GM_LD(gm_tm7p68clol9c3, (((uint8_t *)t12) + (uintptr_t)t14 * 12));
                        gm_l5 = t15;
                        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                        gm_tmn7n0n9raou5 t17 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&gm_l5));
                        void * t18 = gm_l2;
                        gm_t8jsc4n9vp2ib t19;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t19 + 0), t17);
                        GM_ST(void *, ((uint8_t *)&t19 + 8), t18);
                        void * t20 = gm_l2;
                        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
                        gm_t2utdmquh0c0o t22;
                        memset(&t22, 0, sizeof t22);
                        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t22 + 8), t19);
                        void * t23 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t16, &t22, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l2 = t23;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 209, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l4;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t25;
        }
    }
gm_lb1:;
    void * t26 = gm_l2;
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tbgiuvo2j5vcs gm_f_base_coercion_t3tgsf0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_base_coercion_t3tgsf0 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    void * gm_l3; /* tys */
    uint8_t gm_l4; /* sa */
    uint16_t gm_l5; /* ba */
    uint8_t gm_l6; /* sb */
    uint16_t gm_l7; /* bb */
    uint8_t gm_l8; /* ok */
    uint16_t gm_l9; /* a */
    uint16_t gm_l10; /* b */
    gm_b16_8 gm_l11; /* a */
    gm_b16_8 gm_l12; /* na */
    gm_b16_8 gm_l13; /* b */
    gm_b16_8 gm_l14; /* nb */
    uint8_t gm_l15; /* same */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    gm_t88rcucg1b7uk gm_l19; /* a */
    gm_t88rcucg1b7uk gm_l20; /* b */
    gm_t88rcucg1b7uk gm_l21; /* e1 */
    gm_t88rcucg1b7uk gm_l22; /* a */
    gm_t88rcucg1b7uk gm_l23; /* e2 */
    gm_t88rcucg1b7uk gm_l24; /* b */
    uint8_t gm_l27; /* same */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    gm_tiilmfd16v3fc gm_l33; /* x */
    gm_t88rcucg1b7uk gm_l34; /* pointee */
    GM_STACK_CHECK(&F, 2348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    uint8_t gm_l37;
    gm_tbgiuvo2j5vcs gm_l38;
    gm_tbgiuvo2j5vcs gm_l39;
    gm_tbgiuvo2j5vcs gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    gm_tlehlk3mrhb8h gm_l44;
    gm_tbgiuvo2j5vcs gm_l45;
    gm_tlehlk3mrhb8h gm_l46;
    gm_tbgiuvo2j5vcs gm_l47;
    uint8_t gm_l48;
    gm_tlehlk3mrhb8h gm_l49;
    gm_tbgiuvo2j5vcs gm_l50;
    uint8_t gm_l51;
    gm_tlehlk3mrhb8h gm_l52;
    gm_tlehlk3mrhb8h gm_l53;
    gm_tlehlk3mrhb8h gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    gm_tlehlk3mrhb8h gm_l58;
    uint8_t gm_l59;
    gm_tlehlk3mrhb8h gm_l60;
    uint8_t gm_l61;
    gm_tlehlk3mrhb8h gm_l62;
    {
        void * t64 = gm_l0;
        void * t65 = (void *)(((uint8_t *)t64) + 8);
        gm_l3 = t65;
        void * t66 = gm_l3;
        gm_t88rcucg1b7uk t67 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l35, t66, GM_CONV(gm_csguankko4lmhd, t67));
        {
            {
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)5ULL));
                    if (!t69) {
                        goto gm_lb2;
                    }
                    gm_tmn7n0n9raou5 t70;
                    GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)8ULL));
                    gm_tbgiuvo2j5vcs t71;
                    GM_ST(uint8_t, (uint8_t *)&t71 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t71 + 10, 0);
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t71), t70);
                    ((uint8_t *)&t71)[8] = 1;
                    F.ret = t71;
                    goto gm_fret;
                }
gm_lb2:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)0ULL));
                    if (!t73) {
                        goto gm_lb3;
                    }
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 8));
                    gm_l4 = t74;
                    uint16_t t75 = GM_LD(uint16_t, ((((uint8_t *)&gm_l35) + 8) + 2));
                    gm_l5 = t75;
                    void * t76 = gm_l3;
                    gm_t88rcucg1b7uk t77 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l36, t76, GM_CONV(gm_csguankko4lmhd, t77));
                    {
                        {
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t79 = (uint8_t)(t78 == ((uint8_t)0ULL));
                            if (!t79) {
                                goto gm_lb5;
                            }
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 8));
                            gm_l6 = t80;
                            uint16_t t81 = GM_LD(uint16_t, ((((uint8_t *)&gm_l36) + 8) + 2));
                            gm_l7 = t81;
                            uint8_t t82 = gm_l4;
                            uint8_t t83 = gm_l6;
                            uint8_t t84 = ((t82 == t83));
                            if (t84) {
                                uint16_t t85 = gm_l7;
                                uint16_t t86 = gm_l5;
                                uint8_t t87 = (t85 >= t86);
                                gm_l8 = t87;
                            } else {
                                uint8_t t88 = gm_l4;
                                uint8_t t89 = (uint8_t)!t88;
                                if (t89) {
                                    uint16_t t90 = gm_l7;
                                    uint16_t t91 = gm_l5;
                                    uint8_t t92 = (t90 > t91);
                                    gm_l37 = t92;
                                } else {
                                    gm_l37 = ((uint8_t)0);
                                }
                                uint8_t t93 = gm_l37;
                                gm_l8 = t93;
                            }
                            uint8_t t94 = gm_l8;
                            if (t94) {
                                gm_tmn7n0n9raou5 t95;
                                GM_ST(uint8_t, (uint8_t *)&t95 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t95 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t95 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)0ULL));
                                gm_tbgiuvo2j5vcs t96;
                                GM_ST(uint8_t, (uint8_t *)&t96 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t96 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t96), t95);
                                ((uint8_t *)&t96)[8] = 1;
                                gm_l38 = t96;
                            } else {
                                gm_tbgiuvo2j5vcs t97;
                                memset(&t97, 0, sizeof t97);
                                gm_l38 = t97;
                            }
                            gm_tbgiuvo2j5vcs t98 = gm_l38;
                            F.ret = t98;
                            goto gm_fret;
                        }
gm_lb5:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)1ULL));
                            if (!t100) {
                                goto gm_lb6;
                            }
                            {
                                {
                                    uint8_t t101 = gm_l4;
                                    uint8_t t102 = (uint8_t)!t101;
                                    if (!t102) {
                                        goto gm_lb8;
                                    }
                                    uint16_t t103 = gm_l5;
                                    uint8_t t104 = (t103 <= ((uint16_t)32ULL));
                                    if (!t104) {
                                        goto gm_lb8;
                                    }
                                    gm_tmn7n0n9raou5 t105;
                                    GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)0ULL));
                                    gm_tbgiuvo2j5vcs t106;
                                    GM_ST(uint8_t, (uint8_t *)&t106 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t106 + 10, 0);
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t106), t105);
                                    ((uint8_t *)&t106)[8] = 1;
                                    gm_l39 = t106;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_tbgiuvo2j5vcs t107;
                                memset(&t107, 0, sizeof t107);
                                gm_l39 = t107;
                            }
gm_lb7:;
                            gm_tbgiuvo2j5vcs t108 = gm_l39;
                            F.ret = t108;
                            goto gm_fret;
                        }
gm_lb6:;
                        {
                            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)2ULL));
                            if (!t110) {
                                goto gm_lb9;
                            }
                            uint8_t t111 = gm_l4;
                            uint8_t t112 = (uint8_t)!t111;
                            if (t112) {
                                uint16_t t113 = gm_l5;
                                uint8_t t114 = (t113 <= ((uint16_t)31ULL));
                                gm_l42 = t114;
                            } else {
                                gm_l42 = ((uint8_t)0);
                            }
                            uint8_t t115 = gm_l42;
                            if (t115) {
                                gm_l41 = ((uint8_t)1);
                            } else {
                                uint8_t t116 = gm_l4;
                                if (t116) {
                                    uint16_t t117 = gm_l5;
                                    uint8_t t118 = (t117 <= ((uint16_t)32ULL));
                                    gm_l43 = t118;
                                } else {
                                    gm_l43 = ((uint8_t)0);
                                }
                                uint8_t t119 = gm_l43;
                                gm_l41 = t119;
                            }
                            uint8_t t120 = gm_l41;
                            if (t120) {
                                gm_tmn7n0n9raou5 t121;
                                GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t121 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t121 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
                                gm_tbgiuvo2j5vcs t122;
                                GM_ST(uint8_t, (uint8_t *)&t122 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t122 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t122), t121);
                                ((uint8_t *)&t122)[8] = 1;
                                gm_l40 = t122;
                            } else {
                                gm_tbgiuvo2j5vcs t123;
                                memset(&t123, 0, sizeof t123);
                                gm_l40 = t123;
                            }
                            gm_tbgiuvo2j5vcs t124 = gm_l40;
                            F.ret = t124;
                            goto gm_fret;
                        }
gm_lb9:;
                        {
                            goto gm_lb4;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 218, 25);
                    }
gm_lb4:;
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t126 = (uint8_t)(t125 == ((uint8_t)3ULL));
                    if (!t126) {
                        goto gm_lb11;
                    }
                    uint16_t t127 = GM_LD(uint16_t, (((uint8_t *)&gm_l35) + 8));
                    gm_l9 = t127;
                    {
                        {
                            void * t128 = gm_l3;
                            gm_t88rcucg1b7uk t129 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l44, t128, GM_CONV(gm_csguankko4lmhd, t129));
                            uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)3ULL));
                            if (!t131) {
                                goto gm_lb13;
                            }
                            uint16_t t132 = GM_LD(uint16_t, (((uint8_t *)&gm_l44) + 8));
                            gm_l10 = t132;
                            uint16_t t133 = gm_l10;
                            uint16_t t134 = gm_l9;
                            uint8_t t135 = (t133 > t134);
                            if (t135) {
                                gm_tmn7n0n9raou5 t136;
                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)1ULL));
                                gm_tbgiuvo2j5vcs t137;
                                GM_ST(uint8_t, (uint8_t *)&t137 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t137 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t137), t136);
                                ((uint8_t *)&t137)[8] = 1;
                                gm_l45 = t137;
                            } else {
                                gm_tbgiuvo2j5vcs t138;
                                memset(&t138, 0, sizeof t138);
                                gm_l45 = t138;
                            }
                            gm_tbgiuvo2j5vcs t139 = gm_l45;
                            F.ret = t139;
                            goto gm_fret;
                        }
gm_lb13:;
                    }
gm_lb12:;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t141 = (uint8_t)(t140 == ((uint8_t)12ULL));
                    if (!t141) {
                        goto gm_lb14;
                    }
                    gm_b16_8 t142 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 8));
                    gm_l11 = t142;
                    gm_b16_8 t143 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l35) + 8) + 16));
                    gm_l12 = t143;
                    {
                        {
                            void * t144 = gm_l3;
                            gm_t88rcucg1b7uk t145 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l46, t144, GM_CONV(gm_csguankko4lmhd, t145));
                            uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t147 = (uint8_t)(t146 == ((uint8_t)12ULL));
                            if (!t147) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                            gm_l13 = t148;
                            gm_b16_8 t149 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 16));
                            gm_l14 = t149;
                            uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t152 = ((t150 == t151));
                            gm_l15 = t152;
                            uint8_t t153 = gm_l15;
                            if (t153) {
                                gm_l17 = ((uint64_t)0ULL);
                                uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                gm_l16 = t154;
                                {
                                    {
                                        uint64_t t155 = gm_l17;
                                        uint64_t t156 = gm_l16;
                                        uint8_t t157 = (t155 < t156);
                                        if (!t157) {
                                            goto gm_lb58;
                                        }
                                        uint64_t t158 = (uint64_t)((uint64_t)t156 - (uint64_t)((uint64_t)1ULL));
                                        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint8_t t160 = (t158 < t159);
                                        if (!t160) {
                                            goto gm_lb58;
                                        }
                                        for (;;) {
                                            uint64_t t161 = gm_l17;
                                            uint64_t t162 = gm_l16;
                                            uint8_t t163 = (t161 < t162);
                                            if (!t163) {
                                                goto gm_lb17;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t164 = gm_l17;
                                                        gm_l18 = t164;
                                                        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                        uint64_t t167 = gm_l18;
                                                        gm_t88rcucg1b7uk t168 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t165) + (uintptr_t)t167 * 4));
                                                        void * t169 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                        uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                        uint64_t t171 = gm_l18;
                                                        gm_t88rcucg1b7uk t172 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t169) + (uintptr_t)t171 * 4));
                                                        uint8_t t173 = (!gm_eq9m6mvtmgde(((uint8_t *)&t168), ((uint8_t *)&t172)));
                                                        if (t173) {
                                                            gm_l15 = ((uint8_t)0);
                                                        }
                                                        goto gm_lb60;
                                                    }
gm_lb61:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 231, 17);
                                                }
gm_lb60:;
                                            }
gm_lb59:;
                                            uint64_t t174 = gm_l17;
                                            uint64_t t175 = (uint64_t)((uint64_t)t174 + (uint64_t)((uint64_t)1ULL));
                                            gm_l17 = t175;
                                        }
                                    }
gm_lb58:;
                                    for (;;) {
                                        uint64_t t176 = gm_l17;
                                        uint64_t t177 = gm_l16;
                                        uint8_t t178 = (t176 < t177);
                                        if (!t178) {
                                            goto gm_lb17;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t179 = gm_l17;
                                                    gm_l18 = t179;
                                                    void * t180 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                    uint64_t t182 = gm_l18;
                                                    gm_t88rcucg1b7uk t183 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t180) + (uintptr_t)t182 * 4));
                                                    void * t184 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                    uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                    uint64_t t186 = gm_l18;
                                                    if ((uintptr_t)t186 >= (uintptr_t)(t185)) gm_trap_index((uintptr_t)t186, t185, gm_src4vq75vtnd3bq, 232, 36);
                                                    gm_t88rcucg1b7uk t187 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t184) + (uintptr_t)t186 * 4));
                                                    uint8_t t188 = (!gm_eq9m6mvtmgde(((uint8_t *)&t183), ((uint8_t *)&t187)));
                                                    if (t188) {
                                                        gm_l15 = ((uint8_t)0);
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb21:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 231, 17);
                                            }
gm_lb20:;
                                        }
gm_lb19:;
                                        uint64_t t189 = gm_l17;
                                        uint64_t t190 = (uint64_t)((uint64_t)t189 + (uint64_t)((uint64_t)1ULL));
                                        gm_l17 = t190;
                                    }
                                }
gm_lb17:;
                            }
                            {
                                {
                                    uint8_t t191 = gm_l15;
                                    if (!t191) {
                                        goto gm_lb23;
                                    }
                                    gm_b16_8 t192 = gm_l12;
                                    gm_b16_8 t193 = gm_l14;
                                    uint8_t t194 = (!gm_eqq39g9duc08(((uint8_t *)&t192), ((uint8_t *)&t193)));
                                    if (!t194) {
                                        goto gm_lb23;
                                    }
                                    uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint8_t t196 = ((t195 == ((uint64_t)0ULL)));
                                    if (t196) {
                                        gm_l48 = ((uint8_t)1);
                                    } else {
                                        uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint8_t t198 = ((t197 == ((uint64_t)0ULL)));
                                        gm_l48 = t198;
                                    }
                                    uint8_t t199 = gm_l48;
                                    if (!t199) {
                                        goto gm_lb23;
                                    }
                                    gm_tmn7n0n9raou5 t200;
                                    GM_ST(uint8_t, (uint8_t *)&t200 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t200 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t200 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t200 + 0), ((uint8_t)11ULL));
                                    gm_tbgiuvo2j5vcs t201;
                                    GM_ST(uint8_t, (uint8_t *)&t201 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t201 + 10, 0);
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t201), t200);
                                    ((uint8_t *)&t201)[8] = 1;
                                    gm_l47 = t201;
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_tbgiuvo2j5vcs t202;
                                memset(&t202, 0, sizeof t202);
                                gm_l47 = t202;
                            }
gm_lb22:;
                            gm_tbgiuvo2j5vcs t203 = gm_l47;
                            F.ret = t203;
                            goto gm_fret;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)13ULL));
                    if (!t205) {
                        goto gm_lb24;
                    }
                    gm_t88rcucg1b7uk t206 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l35) + 8));
                    gm_l19 = t206;
                    {
                        {
                            void * t207 = gm_l3;
                            gm_t88rcucg1b7uk t208 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l49, t207, GM_CONV(gm_csguankko4lmhd, t208));
                            uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 0));
                            uint8_t t210 = (uint8_t)(t209 == ((uint8_t)13ULL));
                            if (!t210) {
                                goto gm_lb26;
                            }
                            gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l49) + 8));
                            gm_l20 = t211;
                            void * t212 = gm_l0;
                            gm_t88rcucg1b7uk t213 = gm_l19;
                            uint8_t t214 = gm_f_is_nullable_pointer_nkie06s(t212, GM_CONV(gm_csguankko4lmhd, t213));
                            if (t214) {
                                {
                                    {
                                        void * t215 = gm_l3;
                                        gm_t88rcucg1b7uk t216 = gm_l20;
                                        gm_f_kind_jcnt4hm((void *)&gm_l52, t215, GM_CONV(gm_csguankko4lmhd, t216));
                                        {
                                            {
                                                uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                                                uint8_t t218 = (uint8_t)(t217 == ((uint8_t)10ULL));
                                                if (!t218) {
                                                    goto gm_lb30;
                                                }
                                                gm_l51 = ((uint8_t)0);
                                                goto gm_lb29;
                                            }
gm_lb30:;
                                            {
                                                gm_l51 = ((uint8_t)1);
                                                goto gm_lb29;
                                            }
gm_lb31:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 240, 53);
                                        }
gm_lb29:;
                                        uint8_t t219 = gm_l51;
                                        if (!t219) {
                                            goto gm_lb28;
                                        }
                                        void * t220 = gm_l0;
                                        gm_t88rcucg1b7uk t221 = gm_l19;
                                        gm_t88rcucg1b7uk t222 = gm_l20;
                                        uint8_t t223 = gm_f_pointer_coercion_a03b7p1(t220, GM_CONV(gm_csguankko4lmhd, t221), GM_CONV(gm_csguankko4lmhd, t222));
                                        if (!t223) {
                                            goto gm_lb28;
                                        }
                                        gm_tmn7n0n9raou5 t224;
                                        GM_ST(uint8_t, (uint8_t *)&t224 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t224 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t224 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t224 + 0), ((uint8_t)14ULL));
                                        gm_tbgiuvo2j5vcs t225;
                                        GM_ST(uint8_t, (uint8_t *)&t225 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t225 + 10, 0);
                                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t225), t224);
                                        ((uint8_t *)&t225)[8] = 1;
                                        gm_l50 = t225;
                                        goto gm_lb27;
                                    }
gm_lb28:;
                                    gm_tbgiuvo2j5vcs t226;
                                    memset(&t226, 0, sizeof t226);
                                    gm_l50 = t226;
                                }
gm_lb27:;
                                gm_tbgiuvo2j5vcs t227 = gm_l50;
                                F.ret = t227;
                                goto gm_fret;
                            }
                            void * t228 = gm_l0;
                            gm_t88rcucg1b7uk t229 = gm_l19;
                            gm_t88rcucg1b7uk t230 = gm_l20;
                            uint8_t t231 = gm_f_adds_const_e6d4bkb(t228, GM_CONV(gm_csguankko4lmhd, t229), GM_CONV(gm_csguankko4lmhd, t230));
                            if (t231) {
                                gm_tmn7n0n9raou5 t232;
                                GM_ST(uint8_t, (uint8_t *)&t232 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t232 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t232 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)9ULL));
                                gm_tbgiuvo2j5vcs t233;
                                GM_ST(uint8_t, (uint8_t *)&t233 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t233 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t233), t232);
                                ((uint8_t *)&t233)[8] = 1;
                                F.ret = t233;
                                goto gm_fret;
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                    }
gm_lb25:;
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t234 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t235 = (uint8_t)(t234 == ((uint8_t)14ULL));
                    if (!t235) {
                        goto gm_lb32;
                    }
                    gm_t88rcucg1b7uk t236 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l35) + 8));
                    gm_l21 = t236;
                    gm_t88rcucg1b7uk t237 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l35) + 8) + 4));
                    gm_l22 = t237;
                    {
                        {
                            void * t238 = gm_l3;
                            gm_t88rcucg1b7uk t239 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l53, t238, GM_CONV(gm_csguankko4lmhd, t239));
                            uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                            uint8_t t241 = (uint8_t)(t240 == ((uint8_t)14ULL));
                            if (!t241) {
                                goto gm_lb34;
                            }
                            gm_t88rcucg1b7uk t242 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                            gm_l23 = t242;
                            gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                            gm_l24 = t243;
                            gm_t88rcucg1b7uk t244 = gm_l21;
                            gm_t88rcucg1b7uk t245 = gm_l23;
                            uint8_t t246 = (gm_eq9m6mvtmgde(((uint8_t *)&t244), ((uint8_t *)&t245)));
                            if (!t246) {
                                goto gm_lb34;
                            }
                            void * t247 = gm_l0;
                            gm_t88rcucg1b7uk t248 = gm_l22;
                            gm_t88rcucg1b7uk t249 = gm_l24;
                            uint8_t t250 = gm_f_adds_const_e6d4bkb(t247, GM_CONV(gm_csguankko4lmhd, t248), GM_CONV(gm_csguankko4lmhd, t249));
                            if (!t250) {
                                goto gm_lb34;
                            }
                            gm_tmn7n0n9raou5 t251;
                            GM_ST(uint8_t, (uint8_t *)&t251 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t251 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t251 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t251 + 0), ((uint8_t)9ULL));
                            gm_tbgiuvo2j5vcs t252;
                            GM_ST(uint8_t, (uint8_t *)&t252 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t252 + 10, 0);
                            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t252), t251);
                            ((uint8_t *)&t252)[8] = 1;
                            F.ret = t252;
                            goto gm_fret;
                        }
gm_lb34:;
                    }
gm_lb33:;
                    goto gm_lb1;
                }
gm_lb32:;
            }
            {
                {
                    uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t254 = (uint8_t)(t253 == ((uint8_t)16ULL));
                    if (!t254) {
                        goto gm_lb35;
                    }
                    memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l35) + 8), 48);
                    {
                        {
                            {
                                void * t255 = gm_l3;
                                gm_t88rcucg1b7uk t256 = gm_l2;
                                gm_f_kind_jcnt4hm((void *)&gm_l54, t255, GM_CONV(gm_csguankko4lmhd, t256));
                            }
                            uint8_t t257 = GM_LD(uint8_t, (((uint8_t *)&gm_l54) + 0));
                            uint8_t t258 = (uint8_t)(t257 == ((uint8_t)16ULL));
                            if (!t258) {
                                goto gm_lb37;
                            }
                            {
                                memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l54) + 8), 48);
                            }
                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                            uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                            uint8_t t261 = ((t259 == t260));
                            if (t261) {
                                gm_t88rcucg1b7uk t262 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l25) + 16));
                                gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l26) + 16));
                                uint8_t t264 = (gm_eq9m6mvtmgde(((uint8_t *)&t262), ((uint8_t *)&t263)));
                                gm_l56 = t264;
                            } else {
                                gm_l56 = ((uint8_t)0);
                            }
                            uint8_t t265 = gm_l56;
                            if (t265) {
                                uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 40));
                                uint8_t t267 = GM_LD(uint8_t, (((uint8_t *)&F.l26) + 40));
                                uint8_t t268 = ((t266 == t267));
                                gm_l55 = t268;
                            } else {
                                gm_l55 = ((uint8_t)0);
                            }
                            uint8_t t269 = gm_l55;
                            gm_l27 = t269;
                            uint8_t t270 = gm_l27;
                            if (t270) {
                                gm_l29 = ((uint64_t)0ULL);
                                uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                gm_l28 = t271;
                                {
                                    for (;;) {
                                        uint64_t t272 = gm_l29;
                                        uint64_t t273 = gm_l28;
                                        uint8_t t274 = (t272 < t273);
                                        if (!t274) {
                                            goto gm_lb38;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t275 = gm_l29;
                                                    gm_l30 = t275;
                                                    void * t276 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                    uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                    uint64_t t278 = gm_l30;
                                                    gm_t88rcucg1b7uk t279 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t276) + (uintptr_t)t278 * 4));
                                                    void * t280 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                    uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                    uint64_t t282 = gm_l30;
                                                    if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_src4vq75vtnd3bq, 248, 43);
                                                    gm_t88rcucg1b7uk t283 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t280) + (uintptr_t)t282 * 4));
                                                    uint8_t t284 = (!gm_eq9m6mvtmgde(((uint8_t *)&t279), ((uint8_t *)&t283)));
                                                    if (t284) {
                                                        gm_l27 = ((uint8_t)0);
                                                    }
                                                    goto gm_lb41;
                                                }
gm_lb42:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 247, 17);
                                            }
gm_lb41:;
                                        }
gm_lb40:;
                                        uint64_t t285 = gm_l29;
                                        uint64_t t286 = (uint64_t)((uint64_t)t285 + (uint64_t)((uint64_t)1ULL));
                                        gm_l29 = t286;
                                    }
                                }
gm_lb38:;
                            }
                            uint8_t t287 = gm_l27;
                            uint8_t t288 = (uint8_t)!t287;
                            if (t288) {
                                gm_l57 = ((uint8_t)1);
                            } else {
                                uint64_t t289 = GM_LD(uint64_t, ((((uint8_t *)&F.l25) + 24) + 8));
                                uint64_t t290 = GM_LD(uint64_t, ((((uint8_t *)&F.l26) + 24) + 8));
                                uint8_t t291 = (t289 >= t290);
                                gm_l57 = t291;
                            }
                            uint8_t t292 = gm_l57;
                            if (t292) {
                                gm_tbgiuvo2j5vcs t293;
                                memset(&t293, 0, sizeof t293);
                                F.ret = t293;
                                goto gm_fret;
                            }
                            gm_b16_8 t294 = GM_LD(gm_b16_8, (((uint8_t *)&F.l25) + 24));
                            gm_l31 = t294;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t295 = gm_l32;
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t297 = (t295 < t296);
                                    if (!t297) {
                                        goto gm_lb43;
                                    }
                                    {
                                        void * t298 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t300 = gm_l32;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l33), (((uint8_t *)t298) + (uintptr_t)t300 * 24), 24);
                                                void * t301 = (void *)(((uint8_t *)&F.l26) + 24);
                                                void * t302 = (void *)((uint8_t *)&gm_l33);
                                                uint8_t t303 = gm_f_set_contains_8v9ep9m(t301, t302);
                                                uint8_t t304 = (uint8_t)!t303;
                                                if (t304) {
                                                    gm_tbgiuvo2j5vcs t305;
                                                    memset(&t305, 0, sizeof t305);
                                                    F.ret = t305;
                                                    goto gm_fret;
                                                }
                                                goto gm_lb46;
                                            }
gm_lb47:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 252, 13);
                                        }
gm_lb46:;
                                    }
gm_lb45:;
                                    uint64_t t306 = gm_l32;
                                    uint64_t t307 = (uint64_t)((uint64_t)t306 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t307;
                                }
                            }
gm_lb43:;
                            gm_tmn7n0n9raou5 t308;
                            GM_ST(uint8_t, (uint8_t *)&t308 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t308 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t308 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t308 + 0), ((uint8_t)13ULL));
                            gm_tbgiuvo2j5vcs t309;
                            GM_ST(uint8_t, (uint8_t *)&t309 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t309 + 10, 0);
                            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t309), t308);
                            ((uint8_t *)&t309)[8] = 1;
                            F.ret = t309;
                            goto gm_fret;
                        }
gm_lb37:;
                    }
gm_lb36:;
                    goto gm_lb1;
                }
gm_lb35:;
            }
            {
                {
                    goto gm_lb1;
                }
gm_lb48:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 216, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t310 = gm_l0;
        gm_t88rcucg1b7uk t311 = gm_l1;
        gm_t88rcucg1b7uk t312 = gm_l2;
        uint8_t t313 = gm_f_pointer_coercion_a03b7p1(t310, GM_CONV(gm_csguankko4lmhd, t311), GM_CONV(gm_csguankko4lmhd, t312));
        if (t313) {
            {
                {
                    {
                        void * t314 = gm_l3;
                        gm_t88rcucg1b7uk t315 = gm_l1;
                        gm_f_kind_jcnt4hm((void *)&gm_l58, t314, GM_CONV(gm_csguankko4lmhd, t315));
                    }
                    uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&gm_l58) + 0));
                    uint8_t t317 = (uint8_t)(t316 == ((uint8_t)8ULL));
                    if (!t317) {
                        goto gm_lb50;
                    }
                    gm_t88rcucg1b7uk t318 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l58) + 8) + 4));
                    gm_l34 = t318;
                    {
                        void * t319 = gm_l3;
                        gm_t88rcucg1b7uk t320 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l60, t319, GM_CONV(gm_csguankko4lmhd, t320));
                    }
                    {
                        {
                            uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t322 = (uint8_t)(t321 == ((uint8_t)10ULL));
                            if (!t322) {
                                goto gm_lb52;
                            }
                            gm_l59 = ((uint8_t)1);
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            gm_l59 = ((uint8_t)0);
                            goto gm_lb51;
                        }
gm_lb53:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 260, 49);
                    }
gm_lb51:;
                    uint8_t t323 = gm_l59;
                    if (!t323) {
                        goto gm_lb50;
                    }
                    {
                        void * t324 = gm_l3;
                        gm_t88rcucg1b7uk t325 = gm_l34;
                        gm_f_kind_jcnt4hm((void *)&gm_l62, t324, GM_CONV(gm_csguankko4lmhd, t325));
                    }
                    {
                        {
                            uint8_t t326 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t327 = (uint8_t)(t326 == ((uint8_t)11ULL));
                            if (!t327) {
                                goto gm_lb55;
                            }
                            gm_l61 = ((uint8_t)1);
                            goto gm_lb54;
                        }
gm_lb55:;
                        {
                            uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t329 = (uint8_t)(t328 == ((uint8_t)20ULL));
                            if (!t329) {
                                goto gm_lb56;
                            }
                            gm_l61 = ((uint8_t)1);
                            goto gm_lb54;
                        }
gm_lb56:;
                        {
                            gm_l61 = ((uint8_t)0);
                            goto gm_lb54;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 260, 83);
                    }
gm_lb54:;
                    uint8_t t330 = gm_l61;
                    if (!t330) {
                        goto gm_lb50;
                    }
                    gm_tmn7n0n9raou5 t331;
                    GM_ST(uint8_t, (uint8_t *)&t331 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t331 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t331 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t331 + 0), ((uint8_t)10ULL));
                    gm_tbgiuvo2j5vcs t332;
                    GM_ST(uint8_t, (uint8_t *)&t332 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t332 + 10, 0);
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t332), t331);
                    ((uint8_t *)&t332)[8] = 1;
                    F.ret = t332;
                    goto gm_fret;
                }
gm_lb50:;
            }
gm_lb49:;
            gm_tmn7n0n9raou5 t333;
            GM_ST(uint8_t, (uint8_t *)&t333 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t333 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t333 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t333 + 0), ((uint8_t)9ULL));
            gm_tbgiuvo2j5vcs t334;
            GM_ST(uint8_t, (uint8_t *)&t334 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t334 + 10, 0);
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t334), t333);
            ((uint8_t *)&t334)[8] = 1;
            F.ret = t334;
            goto gm_fret;
        }
        gm_tbgiuvo2j5vcs t335;
        memset(&t335, 0, sizeof t335);
        F.ret = t335;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tbgiuvo2j5vcs gm_f_base_coercion_t3tgsf0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_base_coercion_t3tgsf0 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    void * gm_l3; /* tys */
    uint8_t gm_l4; /* sa */
    uint16_t gm_l5; /* ba */
    uint8_t gm_l6; /* sb */
    uint16_t gm_l7; /* bb */
    uint8_t gm_l8; /* ok */
    uint16_t gm_l9; /* a */
    uint16_t gm_l10; /* b */
    gm_b16_8 gm_l11; /* a */
    gm_b16_8 gm_l12; /* na */
    gm_b16_8 gm_l13; /* b */
    gm_b16_8 gm_l14; /* nb */
    uint8_t gm_l15; /* same */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    gm_t88rcucg1b7uk gm_l19; /* a */
    gm_t88rcucg1b7uk gm_l20; /* b */
    gm_t88rcucg1b7uk gm_l21; /* e1 */
    gm_t88rcucg1b7uk gm_l22; /* a */
    gm_t88rcucg1b7uk gm_l23; /* e2 */
    gm_t88rcucg1b7uk gm_l24; /* b */
    uint8_t gm_l27; /* same */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    gm_tiilmfd16v3fc gm_l33; /* x */
    gm_t88rcucg1b7uk gm_l34; /* pointee */
    GM_STACK_CHECK(&F, 2348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    uint8_t gm_l37;
    gm_tbgiuvo2j5vcs gm_l38;
    gm_tbgiuvo2j5vcs gm_l39;
    gm_tbgiuvo2j5vcs gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    gm_tlehlk3mrhb8h gm_l44;
    gm_tbgiuvo2j5vcs gm_l45;
    gm_tlehlk3mrhb8h gm_l46;
    gm_tbgiuvo2j5vcs gm_l47;
    uint8_t gm_l48;
    gm_tlehlk3mrhb8h gm_l49;
    gm_tbgiuvo2j5vcs gm_l50;
    uint8_t gm_l51;
    gm_tlehlk3mrhb8h gm_l52;
    gm_tlehlk3mrhb8h gm_l53;
    gm_tlehlk3mrhb8h gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    gm_tlehlk3mrhb8h gm_l58;
    uint8_t gm_l59;
    gm_tlehlk3mrhb8h gm_l60;
    uint8_t gm_l61;
    gm_tlehlk3mrhb8h gm_l62;
    {
        void * t64 = gm_l0;
        void * t65 = (void *)(((uint8_t *)t64) + 8);
        gm_l3 = t65;
        void * t66 = gm_l3;
        gm_t88rcucg1b7uk t67 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l35, t66, GM_CONV(gm_csguankko4lmhd, t67));
        {
            {
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)5ULL));
                    if (!t69) {
                        goto gm_lb2;
                    }
                    gm_tmn7n0n9raou5 t70;
                    GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)8ULL));
                    gm_tbgiuvo2j5vcs t71;
                    GM_ST(uint8_t, (uint8_t *)&t71 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t71 + 10, 0);
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t71), t70);
                    ((uint8_t *)&t71)[8] = 1;
                    F.ret = t71;
                    goto gm_fret;
                }
gm_lb2:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)0ULL));
                    if (!t73) {
                        goto gm_lb3;
                    }
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 8));
                    gm_l4 = t74;
                    uint16_t t75 = GM_LD(uint16_t, ((((uint8_t *)&gm_l35) + 8) + 2));
                    gm_l5 = t75;
                    void * t76 = gm_l3;
                    gm_t88rcucg1b7uk t77 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l36, t76, GM_CONV(gm_csguankko4lmhd, t77));
                    {
                        {
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t79 = (uint8_t)(t78 == ((uint8_t)0ULL));
                            if (!t79) {
                                goto gm_lb5;
                            }
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 8));
                            gm_l6 = t80;
                            uint16_t t81 = GM_LD(uint16_t, ((((uint8_t *)&gm_l36) + 8) + 2));
                            gm_l7 = t81;
                            uint8_t t82 = gm_l4;
                            uint8_t t83 = gm_l6;
                            uint8_t t84 = ((t82 == t83));
                            if (t84) {
                                uint16_t t85 = gm_l7;
                                uint16_t t86 = gm_l5;
                                uint8_t t87 = (t85 >= t86);
                                gm_l8 = t87;
                            } else {
                                uint8_t t88 = gm_l4;
                                uint8_t t89 = (uint8_t)!t88;
                                if (t89) {
                                    uint16_t t90 = gm_l7;
                                    uint16_t t91 = gm_l5;
                                    uint8_t t92 = (t90 > t91);
                                    gm_l37 = t92;
                                } else {
                                    gm_l37 = ((uint8_t)0);
                                }
                                uint8_t t93 = gm_l37;
                                gm_l8 = t93;
                            }
                            uint8_t t94 = gm_l8;
                            if (t94) {
                                gm_tmn7n0n9raou5 t95;
                                GM_ST(uint8_t, (uint8_t *)&t95 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t95 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t95 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)0ULL));
                                gm_tbgiuvo2j5vcs t96;
                                GM_ST(uint8_t, (uint8_t *)&t96 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t96 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t96), t95);
                                ((uint8_t *)&t96)[8] = 1;
                                gm_l38 = t96;
                            } else {
                                gm_tbgiuvo2j5vcs t97;
                                memset(&t97, 0, sizeof t97);
                                gm_l38 = t97;
                            }
                            gm_tbgiuvo2j5vcs t98 = gm_l38;
                            F.ret = t98;
                            goto gm_fret;
                        }
gm_lb5:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)1ULL));
                            if (!t100) {
                                goto gm_lb6;
                            }
                            {
                                {
                                    uint8_t t101 = gm_l4;
                                    uint8_t t102 = (uint8_t)!t101;
                                    if (!t102) {
                                        goto gm_lb8;
                                    }
                                    uint16_t t103 = gm_l5;
                                    uint8_t t104 = (t103 <= ((uint16_t)32ULL));
                                    if (!t104) {
                                        goto gm_lb8;
                                    }
                                    gm_tmn7n0n9raou5 t105;
                                    GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)0ULL));
                                    gm_tbgiuvo2j5vcs t106;
                                    GM_ST(uint8_t, (uint8_t *)&t106 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t106 + 10, 0);
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t106), t105);
                                    ((uint8_t *)&t106)[8] = 1;
                                    gm_l39 = t106;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_tbgiuvo2j5vcs t107;
                                memset(&t107, 0, sizeof t107);
                                gm_l39 = t107;
                            }
gm_lb7:;
                            gm_tbgiuvo2j5vcs t108 = gm_l39;
                            F.ret = t108;
                            goto gm_fret;
                        }
gm_lb6:;
                        {
                            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)2ULL));
                            if (!t110) {
                                goto gm_lb9;
                            }
                            uint8_t t111 = gm_l4;
                            uint8_t t112 = (uint8_t)!t111;
                            if (t112) {
                                uint16_t t113 = gm_l5;
                                uint8_t t114 = (t113 <= ((uint16_t)31ULL));
                                gm_l42 = t114;
                            } else {
                                gm_l42 = ((uint8_t)0);
                            }
                            uint8_t t115 = gm_l42;
                            if (t115) {
                                gm_l41 = ((uint8_t)1);
                            } else {
                                uint8_t t116 = gm_l4;
                                if (t116) {
                                    uint16_t t117 = gm_l5;
                                    uint8_t t118 = (t117 <= ((uint16_t)32ULL));
                                    gm_l43 = t118;
                                } else {
                                    gm_l43 = ((uint8_t)0);
                                }
                                uint8_t t119 = gm_l43;
                                gm_l41 = t119;
                            }
                            uint8_t t120 = gm_l41;
                            if (t120) {
                                gm_tmn7n0n9raou5 t121;
                                GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t121 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t121 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
                                gm_tbgiuvo2j5vcs t122;
                                GM_ST(uint8_t, (uint8_t *)&t122 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t122 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t122), t121);
                                ((uint8_t *)&t122)[8] = 1;
                                gm_l40 = t122;
                            } else {
                                gm_tbgiuvo2j5vcs t123;
                                memset(&t123, 0, sizeof t123);
                                gm_l40 = t123;
                            }
                            gm_tbgiuvo2j5vcs t124 = gm_l40;
                            F.ret = t124;
                            goto gm_fret;
                        }
gm_lb9:;
                        {
                            goto gm_lb4;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 218, 25);
                    }
gm_lb4:;
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t126 = (uint8_t)(t125 == ((uint8_t)3ULL));
                    if (!t126) {
                        goto gm_lb11;
                    }
                    uint16_t t127 = GM_LD(uint16_t, (((uint8_t *)&gm_l35) + 8));
                    gm_l9 = t127;
                    {
                        {
                            void * t128 = gm_l3;
                            gm_t88rcucg1b7uk t129 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l44, t128, GM_CONV(gm_csguankko4lmhd, t129));
                            uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)3ULL));
                            if (!t131) {
                                goto gm_lb13;
                            }
                            uint16_t t132 = GM_LD(uint16_t, (((uint8_t *)&gm_l44) + 8));
                            gm_l10 = t132;
                            uint16_t t133 = gm_l10;
                            uint16_t t134 = gm_l9;
                            uint8_t t135 = (t133 > t134);
                            if (t135) {
                                gm_tmn7n0n9raou5 t136;
                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)1ULL));
                                gm_tbgiuvo2j5vcs t137;
                                GM_ST(uint8_t, (uint8_t *)&t137 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t137 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t137), t136);
                                ((uint8_t *)&t137)[8] = 1;
                                gm_l45 = t137;
                            } else {
                                gm_tbgiuvo2j5vcs t138;
                                memset(&t138, 0, sizeof t138);
                                gm_l45 = t138;
                            }
                            gm_tbgiuvo2j5vcs t139 = gm_l45;
                            F.ret = t139;
                            goto gm_fret;
                        }
gm_lb13:;
                    }
gm_lb12:;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t141 = (uint8_t)(t140 == ((uint8_t)12ULL));
                    if (!t141) {
                        goto gm_lb14;
                    }
                    gm_b16_8 t142 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 8));
                    gm_l11 = t142;
                    gm_b16_8 t143 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l35) + 8) + 16));
                    gm_l12 = t143;
                    {
                        {
                            void * t144 = gm_l3;
                            gm_t88rcucg1b7uk t145 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l46, t144, GM_CONV(gm_csguankko4lmhd, t145));
                            uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t147 = (uint8_t)(t146 == ((uint8_t)12ULL));
                            if (!t147) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                            gm_l13 = t148;
                            gm_b16_8 t149 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 16));
                            gm_l14 = t149;
                            uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t152 = ((t150 == t151));
                            gm_l15 = t152;
                            uint8_t t153 = gm_l15;
                            if (t153) {
                                gm_l17 = ((uint64_t)0ULL);
                                uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                gm_l16 = t154;
                                {
                                    {
                                        uint64_t t155 = gm_l17;
                                        uint64_t t156 = gm_l16;
                                        uint8_t t157 = (t155 < t156);
                                        if (!t157) {
                                            goto gm_lb58;
                                        }
                                        uint64_t t158 = (uint64_t)((uint64_t)t156 - (uint64_t)((uint64_t)1ULL));
                                        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint8_t t160 = (t158 < t159);
                                        if (!t160) {
                                            goto gm_lb58;
                                        }
                                        for (;;) {
                                            uint64_t t161 = gm_l17;
                                            uint64_t t162 = gm_l16;
                                            uint8_t t163 = (t161 < t162);
                                            if (!t163) {
                                                goto gm_lb17;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t164 = gm_l17;
                                                        gm_l18 = t164;
                                                        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                        uint64_t t167 = gm_l18;
                                                        gm_t88rcucg1b7uk t168 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t165) + (uintptr_t)t167 * 4));
                                                        void * t169 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                        uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                        uint64_t t171 = gm_l18;
                                                        gm_t88rcucg1b7uk t172 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t169) + (uintptr_t)t171 * 4));
                                                        uint8_t t173 = (!gm_eq9m6mvtmgde(((uint8_t *)&t168), ((uint8_t *)&t172)));
                                                        if (t173) {
                                                            gm_l15 = ((uint8_t)0);
                                                        }
                                                        goto gm_lb60;
                                                    }
gm_lb61:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 231, 17);
                                                }
gm_lb60:;
                                            }
gm_lb59:;
                                            uint64_t t174 = gm_l17;
                                            uint64_t t175 = (uint64_t)((uint64_t)t174 + (uint64_t)((uint64_t)1ULL));
                                            gm_l17 = t175;
                                        }
                                    }
gm_lb58:;
                                    for (;;) {
                                        uint64_t t176 = gm_l17;
                                        uint64_t t177 = gm_l16;
                                        uint8_t t178 = (t176 < t177);
                                        if (!t178) {
                                            goto gm_lb17;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t179 = gm_l17;
                                                    gm_l18 = t179;
                                                    void * t180 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                    uint64_t t182 = gm_l18;
                                                    gm_t88rcucg1b7uk t183 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t180) + (uintptr_t)t182 * 4));
                                                    void * t184 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                    uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                    uint64_t t186 = gm_l18;
                                                    if ((uintptr_t)t186 >= (uintptr_t)(t185)) gm_trap_index((uintptr_t)t186, t185, gm_src4vq75vtnd3bq, 232, 36);
                                                    gm_t88rcucg1b7uk t187 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t184) + (uintptr_t)t186 * 4));
                                                    uint8_t t188 = (!gm_eq9m6mvtmgde(((uint8_t *)&t183), ((uint8_t *)&t187)));
                                                    if (t188) {
                                                        gm_l15 = ((uint8_t)0);
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb21:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 231, 17);
                                            }
gm_lb20:;
                                        }
gm_lb19:;
                                        uint64_t t189 = gm_l17;
                                        uint64_t t190 = (uint64_t)((uint64_t)t189 + (uint64_t)((uint64_t)1ULL));
                                        gm_l17 = t190;
                                    }
                                }
gm_lb17:;
                            }
                            {
                                {
                                    uint8_t t191 = gm_l15;
                                    if (!t191) {
                                        goto gm_lb23;
                                    }
                                    gm_b16_8 t192 = gm_l12;
                                    gm_b16_8 t193 = gm_l14;
                                    uint8_t t194 = (!gm_eqq39g9duc08(((uint8_t *)&t192), ((uint8_t *)&t193)));
                                    if (!t194) {
                                        goto gm_lb23;
                                    }
                                    uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint8_t t196 = ((t195 == ((uint64_t)0ULL)));
                                    if (t196) {
                                        gm_l48 = ((uint8_t)1);
                                    } else {
                                        uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint8_t t198 = ((t197 == ((uint64_t)0ULL)));
                                        gm_l48 = t198;
                                    }
                                    uint8_t t199 = gm_l48;
                                    if (!t199) {
                                        goto gm_lb23;
                                    }
                                    gm_tmn7n0n9raou5 t200;
                                    GM_ST(uint8_t, (uint8_t *)&t200 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t200 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t200 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t200 + 0), ((uint8_t)11ULL));
                                    gm_tbgiuvo2j5vcs t201;
                                    GM_ST(uint8_t, (uint8_t *)&t201 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t201 + 10, 0);
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t201), t200);
                                    ((uint8_t *)&t201)[8] = 1;
                                    gm_l47 = t201;
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_tbgiuvo2j5vcs t202;
                                memset(&t202, 0, sizeof t202);
                                gm_l47 = t202;
                            }
gm_lb22:;
                            gm_tbgiuvo2j5vcs t203 = gm_l47;
                            F.ret = t203;
                            goto gm_fret;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)13ULL));
                    if (!t205) {
                        goto gm_lb24;
                    }
                    gm_t88rcucg1b7uk t206 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l35) + 8));
                    gm_l19 = t206;
                    {
                        {
                            void * t207 = gm_l3;
                            gm_t88rcucg1b7uk t208 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l49, t207, GM_CONV(gm_csguankko4lmhd, t208));
                            uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 0));
                            uint8_t t210 = (uint8_t)(t209 == ((uint8_t)13ULL));
                            if (!t210) {
                                goto gm_lb26;
                            }
                            gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l49) + 8));
                            gm_l20 = t211;
                            void * t212 = gm_l0;
                            gm_t88rcucg1b7uk t213 = gm_l19;
                            uint8_t t214 = gm_f_is_nullable_pointer_nkie06s(t212, GM_CONV(gm_csguankko4lmhd, t213));
                            if (t214) {
                                {
                                    {
                                        void * t215 = gm_l3;
                                        gm_t88rcucg1b7uk t216 = gm_l20;
                                        gm_f_kind_jcnt4hm((void *)&gm_l52, t215, GM_CONV(gm_csguankko4lmhd, t216));
                                        {
                                            {
                                                uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                                                uint8_t t218 = (uint8_t)(t217 == ((uint8_t)10ULL));
                                                if (!t218) {
                                                    goto gm_lb30;
                                                }
                                                gm_l51 = ((uint8_t)0);
                                                goto gm_lb29;
                                            }
gm_lb30:;
                                            {
                                                gm_l51 = ((uint8_t)1);
                                                goto gm_lb29;
                                            }
gm_lb31:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 240, 53);
                                        }
gm_lb29:;
                                        uint8_t t219 = gm_l51;
                                        if (!t219) {
                                            goto gm_lb28;
                                        }
                                        void * t220 = gm_l0;
                                        gm_t88rcucg1b7uk t221 = gm_l19;
                                        gm_t88rcucg1b7uk t222 = gm_l20;
                                        uint8_t t223 = gm_f_pointer_coercion_a03b7p1(t220, GM_CONV(gm_csguankko4lmhd, t221), GM_CONV(gm_csguankko4lmhd, t222));
                                        if (!t223) {
                                            goto gm_lb28;
                                        }
                                        gm_tmn7n0n9raou5 t224;
                                        GM_ST(uint8_t, (uint8_t *)&t224 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t224 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t224 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t224 + 0), ((uint8_t)14ULL));
                                        gm_tbgiuvo2j5vcs t225;
                                        GM_ST(uint8_t, (uint8_t *)&t225 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t225 + 10, 0);
                                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t225), t224);
                                        ((uint8_t *)&t225)[8] = 1;
                                        gm_l50 = t225;
                                        goto gm_lb27;
                                    }
gm_lb28:;
                                    gm_tbgiuvo2j5vcs t226;
                                    memset(&t226, 0, sizeof t226);
                                    gm_l50 = t226;
                                }
gm_lb27:;
                                gm_tbgiuvo2j5vcs t227 = gm_l50;
                                F.ret = t227;
                                goto gm_fret;
                            }
                            void * t228 = gm_l0;
                            gm_t88rcucg1b7uk t229 = gm_l19;
                            gm_t88rcucg1b7uk t230 = gm_l20;
                            uint8_t t231 = gm_f_adds_const_e6d4bkb(t228, GM_CONV(gm_csguankko4lmhd, t229), GM_CONV(gm_csguankko4lmhd, t230));
                            if (t231) {
                                gm_tmn7n0n9raou5 t232;
                                GM_ST(uint8_t, (uint8_t *)&t232 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t232 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t232 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)9ULL));
                                gm_tbgiuvo2j5vcs t233;
                                GM_ST(uint8_t, (uint8_t *)&t233 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t233 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t233), t232);
                                ((uint8_t *)&t233)[8] = 1;
                                F.ret = t233;
                                goto gm_fret;
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                    }
gm_lb25:;
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t234 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t235 = (uint8_t)(t234 == ((uint8_t)14ULL));
                    if (!t235) {
                        goto gm_lb32;
                    }
                    gm_t88rcucg1b7uk t236 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l35) + 8));
                    gm_l21 = t236;
                    gm_t88rcucg1b7uk t237 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l35) + 8) + 4));
                    gm_l22 = t237;
                    {
                        {
                            void * t238 = gm_l3;
                            gm_t88rcucg1b7uk t239 = gm_l2;
                            gm_f_kind_jcnt4hm((void *)&gm_l53, t238, GM_CONV(gm_csguankko4lmhd, t239));
                            uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                            uint8_t t241 = (uint8_t)(t240 == ((uint8_t)14ULL));
                            if (!t241) {
                                goto gm_lb34;
                            }
                            gm_t88rcucg1b7uk t242 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                            gm_l23 = t242;
                            gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                            gm_l24 = t243;
                            gm_t88rcucg1b7uk t244 = gm_l21;
                            gm_t88rcucg1b7uk t245 = gm_l23;
                            uint8_t t246 = (gm_eq9m6mvtmgde(((uint8_t *)&t244), ((uint8_t *)&t245)));
                            if (!t246) {
                                goto gm_lb34;
                            }
                            void * t247 = gm_l0;
                            gm_t88rcucg1b7uk t248 = gm_l22;
                            gm_t88rcucg1b7uk t249 = gm_l24;
                            uint8_t t250 = gm_f_adds_const_e6d4bkb(t247, GM_CONV(gm_csguankko4lmhd, t248), GM_CONV(gm_csguankko4lmhd, t249));
                            if (!t250) {
                                goto gm_lb34;
                            }
                            gm_tmn7n0n9raou5 t251;
                            GM_ST(uint8_t, (uint8_t *)&t251 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t251 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t251 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t251 + 0), ((uint8_t)9ULL));
                            gm_tbgiuvo2j5vcs t252;
                            GM_ST(uint8_t, (uint8_t *)&t252 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t252 + 10, 0);
                            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t252), t251);
                            ((uint8_t *)&t252)[8] = 1;
                            F.ret = t252;
                            goto gm_fret;
                        }
gm_lb34:;
                    }
gm_lb33:;
                    goto gm_lb1;
                }
gm_lb32:;
            }
            {
                {
                    uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                    uint8_t t254 = (uint8_t)(t253 == ((uint8_t)16ULL));
                    if (!t254) {
                        goto gm_lb35;
                    }
                    memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l35) + 8), 48);
                    {
                        {
                            {
                                void * t255 = gm_l3;
                                gm_t88rcucg1b7uk t256 = gm_l2;
                                gm_f_kind_jcnt4hm((void *)&gm_l54, t255, GM_CONV(gm_csguankko4lmhd, t256));
                            }
                            uint8_t t257 = GM_LD(uint8_t, (((uint8_t *)&gm_l54) + 0));
                            uint8_t t258 = (uint8_t)(t257 == ((uint8_t)16ULL));
                            if (!t258) {
                                goto gm_lb37;
                            }
                            {
                                memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l54) + 8), 48);
                            }
                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                            uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                            uint8_t t261 = ((t259 == t260));
                            if (t261) {
                                gm_t88rcucg1b7uk t262 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l25) + 16));
                                gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l26) + 16));
                                uint8_t t264 = (gm_eq9m6mvtmgde(((uint8_t *)&t262), ((uint8_t *)&t263)));
                                gm_l56 = t264;
                            } else {
                                gm_l56 = ((uint8_t)0);
                            }
                            uint8_t t265 = gm_l56;
                            if (t265) {
                                uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 40));
                                uint8_t t267 = GM_LD(uint8_t, (((uint8_t *)&F.l26) + 40));
                                uint8_t t268 = ((t266 == t267));
                                gm_l55 = t268;
                            } else {
                                gm_l55 = ((uint8_t)0);
                            }
                            uint8_t t269 = gm_l55;
                            gm_l27 = t269;
                            uint8_t t270 = gm_l27;
                            if (t270) {
                                gm_l29 = ((uint64_t)0ULL);
                                uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                gm_l28 = t271;
                                {
                                    for (;;) {
                                        uint64_t t272 = gm_l29;
                                        uint64_t t273 = gm_l28;
                                        uint8_t t274 = (t272 < t273);
                                        if (!t274) {
                                            goto gm_lb38;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t275 = gm_l29;
                                                    gm_l30 = t275;
                                                    void * t276 = GM_LD(void *, ((uint8_t *)&F.l25));
                                                    uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                                    uint64_t t278 = gm_l30;
                                                    gm_t88rcucg1b7uk t279 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t276) + (uintptr_t)t278 * 4));
                                                    void * t280 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                    uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                    uint64_t t282 = gm_l30;
                                                    if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_src4vq75vtnd3bq, 248, 43);
                                                    gm_t88rcucg1b7uk t283 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t280) + (uintptr_t)t282 * 4));
                                                    uint8_t t284 = (!gm_eq9m6mvtmgde(((uint8_t *)&t279), ((uint8_t *)&t283)));
                                                    if (t284) {
                                                        gm_l27 = ((uint8_t)0);
                                                    }
                                                    goto gm_lb41;
                                                }
gm_lb42:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 247, 17);
                                            }
gm_lb41:;
                                        }
gm_lb40:;
                                        uint64_t t285 = gm_l29;
                                        uint64_t t286 = (uint64_t)((uint64_t)t285 + (uint64_t)((uint64_t)1ULL));
                                        gm_l29 = t286;
                                    }
                                }
gm_lb38:;
                            }
                            uint8_t t287 = gm_l27;
                            uint8_t t288 = (uint8_t)!t287;
                            if (t288) {
                                gm_l57 = ((uint8_t)1);
                            } else {
                                uint64_t t289 = GM_LD(uint64_t, ((((uint8_t *)&F.l25) + 24) + 8));
                                uint64_t t290 = GM_LD(uint64_t, ((((uint8_t *)&F.l26) + 24) + 8));
                                uint8_t t291 = (t289 >= t290);
                                gm_l57 = t291;
                            }
                            uint8_t t292 = gm_l57;
                            if (t292) {
                                gm_tbgiuvo2j5vcs t293;
                                memset(&t293, 0, sizeof t293);
                                F.ret = t293;
                                goto gm_fret;
                            }
                            gm_b16_8 t294 = GM_LD(gm_b16_8, (((uint8_t *)&F.l25) + 24));
                            gm_l31 = t294;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t295 = gm_l32;
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t297 = (t295 < t296);
                                    if (!t297) {
                                        goto gm_lb43;
                                    }
                                    {
                                        void * t298 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t300 = gm_l32;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l33), (((uint8_t *)t298) + (uintptr_t)t300 * 24), 24);
                                                void * t301 = (void *)(((uint8_t *)&F.l26) + 24);
                                                void * t302 = (void *)((uint8_t *)&gm_l33);
                                                uint8_t t303 = gm_f_set_contains_8v9ep9m(t301, t302);
                                                uint8_t t304 = (uint8_t)!t303;
                                                if (t304) {
                                                    gm_tbgiuvo2j5vcs t305;
                                                    memset(&t305, 0, sizeof t305);
                                                    F.ret = t305;
                                                    goto gm_fret;
                                                }
                                                goto gm_lb46;
                                            }
gm_lb47:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 252, 13);
                                        }
gm_lb46:;
                                    }
gm_lb45:;
                                    uint64_t t306 = gm_l32;
                                    uint64_t t307 = (uint64_t)((uint64_t)t306 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t307;
                                }
                            }
gm_lb43:;
                            gm_tmn7n0n9raou5 t308;
                            GM_ST(uint8_t, (uint8_t *)&t308 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t308 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t308 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t308 + 0), ((uint8_t)13ULL));
                            gm_tbgiuvo2j5vcs t309;
                            GM_ST(uint8_t, (uint8_t *)&t309 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t309 + 10, 0);
                            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t309), t308);
                            ((uint8_t *)&t309)[8] = 1;
                            F.ret = t309;
                            goto gm_fret;
                        }
gm_lb37:;
                    }
gm_lb36:;
                    goto gm_lb1;
                }
gm_lb35:;
            }
            {
                {
                    goto gm_lb1;
                }
gm_lb48:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 216, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t310 = gm_l0;
        gm_t88rcucg1b7uk t311 = gm_l1;
        gm_t88rcucg1b7uk t312 = gm_l2;
        uint8_t t313 = gm_f_pointer_coercion_a03b7p1(t310, GM_CONV(gm_csguankko4lmhd, t311), GM_CONV(gm_csguankko4lmhd, t312));
        if (t313) {
            {
                {
                    {
                        void * t314 = gm_l3;
                        gm_t88rcucg1b7uk t315 = gm_l1;
                        gm_f_kind_jcnt4hm((void *)&gm_l58, t314, GM_CONV(gm_csguankko4lmhd, t315));
                    }
                    uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&gm_l58) + 0));
                    uint8_t t317 = (uint8_t)(t316 == ((uint8_t)8ULL));
                    if (!t317) {
                        goto gm_lb50;
                    }
                    gm_t88rcucg1b7uk t318 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l58) + 8) + 4));
                    gm_l34 = t318;
                    {
                        void * t319 = gm_l3;
                        gm_t88rcucg1b7uk t320 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l60, t319, GM_CONV(gm_csguankko4lmhd, t320));
                    }
                    {
                        {
                            uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t322 = (uint8_t)(t321 == ((uint8_t)10ULL));
                            if (!t322) {
                                goto gm_lb52;
                            }
                            gm_l59 = ((uint8_t)1);
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            gm_l59 = ((uint8_t)0);
                            goto gm_lb51;
                        }
gm_lb53:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 260, 49);
                    }
gm_lb51:;
                    uint8_t t323 = gm_l59;
                    if (!t323) {
                        goto gm_lb50;
                    }
                    {
                        void * t324 = gm_l3;
                        gm_t88rcucg1b7uk t325 = gm_l34;
                        gm_f_kind_jcnt4hm((void *)&gm_l62, t324, GM_CONV(gm_csguankko4lmhd, t325));
                    }
                    {
                        {
                            uint8_t t326 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t327 = (uint8_t)(t326 == ((uint8_t)11ULL));
                            if (!t327) {
                                goto gm_lb55;
                            }
                            gm_l61 = ((uint8_t)1);
                            goto gm_lb54;
                        }
gm_lb55:;
                        {
                            uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t329 = (uint8_t)(t328 == ((uint8_t)20ULL));
                            if (!t329) {
                                goto gm_lb56;
                            }
                            gm_l61 = ((uint8_t)1);
                            goto gm_lb54;
                        }
gm_lb56:;
                        {
                            gm_l61 = ((uint8_t)0);
                            goto gm_lb54;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 260, 83);
                    }
gm_lb54:;
                    uint8_t t330 = gm_l61;
                    if (!t330) {
                        goto gm_lb50;
                    }
                    gm_tmn7n0n9raou5 t331;
                    GM_ST(uint8_t, (uint8_t *)&t331 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t331 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t331 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t331 + 0), ((uint8_t)10ULL));
                    gm_tbgiuvo2j5vcs t332;
                    GM_ST(uint8_t, (uint8_t *)&t332 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t332 + 10, 0);
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t332), t331);
                    ((uint8_t *)&t332)[8] = 1;
                    F.ret = t332;
                    goto gm_fret;
                }
gm_lb50:;
            }
gm_lb49:;
            gm_tmn7n0n9raou5 t333;
            GM_ST(uint8_t, (uint8_t *)&t333 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t333 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t333 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t333 + 0), ((uint8_t)9ULL));
            gm_tbgiuvo2j5vcs t334;
            GM_ST(uint8_t, (uint8_t *)&t334 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t334 + 10, 0);
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t334), t333);
            ((uint8_t *)&t334)[8] = 1;
            F.ret = t334;
            goto gm_fret;
        }
        gm_tbgiuvo2j5vcs t335;
        memset(&t335, 0, sizeof t335);
        F.ret = t335;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coerce_sudc6c1 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* target0 */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* src */
    gm_t88rcucg1b7uk gm_l5; /* target */
    gm_t88rcucg1b7uk gm_l6; /* a */
    uint8_t gm_l7; /* c */
    gm_t88rcucg1b7uk gm_l8; /* b */
    uint8_t gm_l9; /* sc */
    uint8_t gm_l10; /* tc */
    void * gm_l12; /* c */
    void * gm_l13; /* c */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* na */
    gm_b16_8 gm_l16; /* b */
    gm_b16_8 gm_l17; /* nb */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_t88rcucg1b7uk gm_l21; /* found */
    gm_t88rcucg1b7uk gm_l22; /* inner */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    gm_t88rcucg1b7uk gm_l24; /* s */
    gm_t88rcucg1b7uk gm_l25; /* t */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_tiilmfd16v3fc gm_l30; /* x */
    uint8_t gm_l32; /* subset */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_tiilmfd16v3fc gm_l35; /* x */
    void * gm_l36; /* c */
    gm_b16_8 gm_l38; /* steps */
    GM_STACK_CHECK(&F, 5230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    gm_t9qkh0rsooc8d gm_l45;
    gm_tlehlk3mrhb8h gm_l46;
    gm_tlehlk3mrhb8h gm_l47;
    void * gm_l48;
    void * gm_l49;
    uint8_t gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_tlehlk3mrhb8h gm_l52;
    gm_tlehlk3mrhb8h gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    gm_t9qkh0rsooc8d gm_l57;
    uint8_t gm_l58;
    gm_tlehlk3mrhb8h gm_l59;
    uint8_t gm_l60;
    gm_tlehlk3mrhb8h gm_l61;
    uint8_t gm_l62;
    gm_tlehlk3mrhb8h gm_l63;
    uint8_t gm_l64;
    gm_t9qkh0rsooc8d gm_l65;
    gm_tlehlk3mrhb8h gm_l66;
    gm_tlehlk3mrhb8h gm_l67;
    gm_th2lqbo77pvsc gm_l68;
    void * gm_l69;
    {
        void * t67 = gm_l0;
        void * t68 = GM_LD(void *, (((uint8_t *)t67) + 384));
        void * t69 = (void *)(((uint8_t *)t68) + 8);
        gm_l3 = t69;
        void * t70 = gm_l0;
        void * t71 = (void *)(((uint8_t *)t70) + 440);
        void * t72 = gm_l0;
        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
        void * t74 = gm_l1;
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t71, t73, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t76;
        void * t77 = gm_l0;
        void * t78 = (void *)(((uint8_t *)t77) + 440);
        void * t79 = gm_l0;
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 384));
        gm_t88rcucg1b7uk t81 = gm_l2;
        gm_t88rcucg1b7uk t82 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t78, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t82;
        gm_t88rcucg1b7uk t83 = gm_l4;
        gm_t88rcucg1b7uk t84 = gm_l5;
        uint8_t t85 = (gm_eq9m6mvtmgde(((uint8_t *)&t83), ((uint8_t *)&t84)));
        if (t85) {
            gm_l40 = ((uint8_t)1);
        } else {
            void * t86 = gm_l3;
            gm_t88rcucg1b7uk t87 = gm_l4;
            uint8_t t88 = gm_f_is_error_8k27gd1(t86, GM_CONV(gm_csguankko4lmhd, t87));
            gm_l40 = t88;
        }
        uint8_t t89 = gm_l40;
        if (t89) {
            gm_l39 = ((uint8_t)1);
        } else {
            void * t90 = gm_l3;
            gm_t88rcucg1b7uk t91 = gm_l5;
            uint8_t t92 = gm_f_is_error_8k27gd1(t90, GM_CONV(gm_csguankko4lmhd, t91));
            gm_l39 = t92;
        }
        uint8_t t93 = gm_l39;
        if (t93) {
            void * t94 = gm_l1;
            F.ret = t94;
            goto gm_fret;
        }
        {
            {
                {
                    void * t95 = gm_l3;
                    gm_t88rcucg1b7uk t96 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l41, t95, GM_CONV(gm_csguankko4lmhd, t96));
                }
                uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                uint8_t t98 = (uint8_t)(t97 == ((uint8_t)11ULL));
                if (!t98) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l41) + 8) + 8));
                gm_l6 = t99;
                {
                    void * t100 = gm_l3;
                    gm_t88rcucg1b7uk t101 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l42, t100, GM_CONV(gm_csguankko4lmhd, t101));
                }
                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                uint8_t t103 = (uint8_t)(t102 == ((uint8_t)10ULL));
                if (!t103) {
                    goto gm_lb2;
                }
                uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 8));
                gm_l7 = t104;
                gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l42) + 8) + 4));
                gm_l8 = t105;
                uint8_t t106 = gm_l7;
                if (!t106) {
                    goto gm_lb2;
                }
                void * t107 = gm_l3;
                gm_t88rcucg1b7uk t108 = gm_l4;
                uint8_t t109 = gm_f_is_positional_array_6sufsk8(t107, GM_CONV(gm_csguankko4lmhd, t108));
                if (!t109) {
                    goto gm_lb2;
                }
                void * t110 = gm_l0;
                void * t111 = (void *)(((uint8_t *)t110) + 440);
                void * t112 = gm_l3;
                gm_t88rcucg1b7uk t113 = gm_l6;
                gm_t88rcucg1b7uk t114 = gm_l8;
                gm_t9qkh0rsooc8d t115 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t111, t112, t113, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l45 = t115;
                {
                    {
                        uint8_t t116 = (uint8_t)!((((uint8_t *)&gm_l45))[0] != 0);
                        if (t116) {
                            goto gm_lb4;
                        }
                        gm_l44 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l44 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 10, 120);
                }
gm_lb3:;
                uint8_t t117 = gm_l44;
                if (t117) {
                    gm_l43 = ((uint8_t)1);
                } else {
                    void * t118 = gm_l0;
                    void * t119 = GM_LD(void *, (((uint8_t *)t118) + 384));
                    gm_t88rcucg1b7uk t120 = gm_l6;
                    gm_t88rcucg1b7uk t121 = gm_l8;
                    uint8_t t122 = gm_f_adds_const_e6d4bkb(t119, GM_CONV(gm_csguankko4lmhd, t120), GM_CONV(gm_csguankko4lmhd, t121));
                    gm_l43 = t122;
                }
                uint8_t t123 = gm_l43;
                if (!t123) {
                    goto gm_lb2;
                }
                void * t124 = gm_l0;
                void * t125 = gm_l0;
                void * t126 = gm_l1;
                gm_t88rcucg1b7uk t127 = gm_l5;
                void * t128 = gm_f_array_as_slice_gvflfg2((void *)NULL, cx, NULL, t125, t126, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t129 = gm_l5;
                void * t130 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t124, t128, t129);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t130;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    void * t131 = gm_l3;
                    gm_t88rcucg1b7uk t132 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l46, t131, GM_CONV(gm_csguankko4lmhd, t132));
                }
                uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                uint8_t t134 = (uint8_t)(t133 == ((uint8_t)10ULL));
                if (!t134) {
                    goto gm_lb7;
                }
                uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                gm_l9 = t135;
                {
                    void * t136 = gm_l3;
                    gm_t88rcucg1b7uk t137 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l47, t136, GM_CONV(gm_csguankko4lmhd, t137));
                }
                uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t139 = (uint8_t)(t138 == ((uint8_t)10ULL));
                if (!t139) {
                    goto gm_lb7;
                }
                uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 8));
                gm_l10 = t140;
                uint8_t t141 = gm_l9;
                if (!t141) {
                    goto gm_lb7;
                }
                uint8_t t142 = gm_l10;
                uint8_t t143 = (uint8_t)!t142;
                if (!t143) {
                    goto gm_lb7;
                }
                void * t144 = gm_l1;
                uint8_t t145 = gm_f_is_held_temp_d00dm1p(t144);
                if (!t145) {
                    goto gm_lb7;
                }
                {
                    void * t146 = gm_l1;
                    gm_tl874t2atnlh3 t147 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t146) + 72));
                    void * t148 = gm_l0;
                    gm_t88rcucg1b7uk t149 = gm_l5;
                    gm_b16_8 t150 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t148, t149);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t151 = gm_l0;
                    gm_t88rcucg1b7uk t152 = gm_l4;
                    gm_b16_8 t153 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t151, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t154;
                    GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t150);
                    GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t153);
                    gm_b16_8 t155 = gm_f_format_ns6dben((void *)NULL, cx, NULL, &t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&t155));
                    gm_t4gut2c9fj1kt t157;
                    gm_f_error_s6hn871((void *)&t157, (void *)NULL, cx, NULL, t147, t156);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l11 = t157;
                }
                void * t158 = (void *)((uint8_t *)&F.l11);
                gm_b16_8 t159;
                GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sn1h26ucppu4i));
                GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(109));
                gm_b0_1 t160 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t158, t159);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t161 = gm_l0;
                    void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
                    gm_b0_1 t163 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t162, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t164 = gm_l1;
                F.ret = t164;
                goto gm_fret;
            }
gm_lb7:;
        }
gm_lb6:;
        {
            {
                void * t165 = gm_l0;
                void * t166 = gm_l1;
                gm_t88rcucg1b7uk t167 = gm_l4;
                gm_t88rcucg1b7uk t168 = gm_l5;
                void * t169 = gm_f_soa_coerce_c57qnm7((void *)NULL, cx, NULL, t165, t166, t167, t168);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l48 = t169;
                uint8_t t170 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l48)) != 0);
                if (!t170) {
                    goto gm_lb9;
                }
                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l48));
                gm_l12 = t171;
                void * t172 = gm_l12;
                F.ret = t172;
                goto gm_fret;
            }
gm_lb9:;
        }
gm_lb8:;
    }
    {
        {
            {
                void * t173 = gm_l0;
                void * t174 = gm_l1;
                gm_t88rcucg1b7uk t175 = gm_l4;
                gm_t88rcucg1b7uk t176 = gm_l5;
                void * t177 = gm_f_embedded_slice_olca1k4((void *)NULL, cx, NULL, t173, t174, t175, t176);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l49 = t177;
                uint8_t t178 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l49)) != 0);
                if (!t178) {
                    goto gm_lb11;
                }
                void * t179 = GM_LD(void *, ((uint8_t *)&gm_l49));
                gm_l13 = t179;
                void * t180 = gm_l13;
                F.ret = t180;
                goto gm_fret;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t181 = gm_l3;
        gm_t88rcucg1b7uk t182 = gm_l4;
        gm_tlehlk3mrhb8h t183;
        gm_f_kind_jcnt4hm((void *)&t183, t181, GM_CONV(gm_csguankko4lmhd, t182));
        uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&t183) + 0));
        uint8_t t185 = (uint8_t)((t184 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t186;
        memset(&t186, 0, sizeof t186);
        GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)5ULL));
        if (t185) {
            gm_t88rcucg1b7uk t187 = gm_l5;
            void * t188 = gm_l1;
            gm_tmn7n0n9raou5 t189;
            GM_ST(uint8_t, (uint8_t *)&t189 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t189 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t189 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)8ULL));
            gm_t8jsc4n9vp2ib t190;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t190 + 0), t189);
            GM_ST(void *, ((uint8_t *)&t190 + 8), t188);
            void * t191 = gm_l1;
            gm_tl874t2atnlh3 t192 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t191) + 72));
            gm_t2utdmquh0c0o t193;
            memset(&t193, 0, sizeof t193);
            GM_ST(uint8_t, ((uint8_t *)&t193 + 0), ((uint8_t)33ULL));
            GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t193 + 8), t190);
            void * t194 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t187, &t193, t192);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t194;
            goto gm_fret;
        }
        void * t195 = gm_l3;
        gm_t88rcucg1b7uk t196 = gm_l4;
        gm_f_kind_jcnt4hm((void *)&gm_l51, t195, GM_CONV(gm_csguankko4lmhd, t196));
        {
            {
                uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                uint8_t t198 = (uint8_t)(t197 == ((uint8_t)24ULL));
                if (!t198) {
                    goto gm_lb13;
                }
                gm_l50 = ((uint8_t)1);
                goto gm_lb12;
            }
gm_lb13:;
            {
                gm_l50 = ((uint8_t)0);
                goto gm_lb12;
            }
gm_lb14:;
            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 22, 8);
        }
gm_lb12:;
        uint8_t t199 = gm_l50;
        if (t199) {
            {
                void * t200 = gm_l0;
                void * t201 = (void *)(((uint8_t *)t200) + 496);
                gm_t88rcucg1b7uk t202 = gm_l4;
                gm_t88rcucg1b7uk t203 = gm_l5;
                void * t204 = gm_l1;
                gm_tl874t2atnlh3 t205 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t204) + 72));
                gm_thsh8t5u55gps t206;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t206 + 0), t202);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t206 + 4), t203);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t206 + 8), t205);
                gm_b0_1 t207 = gm_f_push_joldpsp((void *)NULL, cx, NULL, t201, &t206);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_t88rcucg1b7uk t208 = gm_l5;
                void * t209 = gm_l1;
                gm_tmn7n0n9raou5 t210;
                GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)15ULL));
                gm_t8jsc4n9vp2ib t211;
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t211 + 0), t210);
                GM_ST(void *, ((uint8_t *)&t211 + 8), t209);
                void * t212 = gm_l1;
                gm_tl874t2atnlh3 t213 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t212) + 72));
                gm_t2utdmquh0c0o t214;
                memset(&t214, 0, sizeof t214);
                GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)33ULL));
                GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t214 + 8), t211);
                void * t215 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t208, &t214, t213);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t215;
                goto gm_fret;
            }
        }
    }
    {
        {
            {
                {
                    void * t216 = gm_l3;
                    gm_t88rcucg1b7uk t217 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l52, t216, GM_CONV(gm_csguankko4lmhd, t217));
                }
                uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                uint8_t t219 = (uint8_t)(t218 == ((uint8_t)12ULL));
                if (!t219) {
                    goto gm_lb16;
                }
                gm_b16_8 t220 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                gm_l14 = t220;
                gm_b16_8 t221 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l52) + 8) + 16));
                gm_l15 = t221;
                {
                    void * t222 = gm_l3;
                    gm_t88rcucg1b7uk t223 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l53, t222, GM_CONV(gm_csguankko4lmhd, t223));
                }
                uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                uint8_t t225 = (uint8_t)(t224 == ((uint8_t)12ULL));
                if (!t225) {
                    goto gm_lb16;
                }
                gm_b16_8 t226 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                gm_l16 = t226;
                gm_b16_8 t227 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l53) + 8) + 16));
                gm_l17 = t227;
                {
                    {
                        void * t228 = gm_l3;
                        gm_t88rcucg1b7uk t229 = gm_l4;
                        uint8_t t230 = gm_f_has_infer_3o82a0b(t228, GM_CONV(gm_csguankko4lmhd, t229));
                        if (t230) {
                            gm_l54 = ((uint8_t)1);
                        } else {
                            void * t231 = gm_l3;
                            gm_t88rcucg1b7uk t232 = gm_l5;
                            uint8_t t233 = gm_f_has_infer_3o82a0b(t231, GM_CONV(gm_csguankko4lmhd, t232));
                            gm_l54 = t233;
                        }
                        uint8_t t234 = gm_l54;
                        if (!t234) {
                            goto gm_lb18;
                        }
                        uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint8_t t237 = ((t235 == t236));
                        if (!t237) {
                            goto gm_lb18;
                        }
                        gm_b16_8 t238 = gm_l15;
                        gm_b16_8 t239 = gm_l17;
                        uint8_t t240 = (!gm_eqq39g9duc08(((uint8_t *)&t238), ((uint8_t *)&t239)));
                        if (!t240) {
                            goto gm_lb18;
                        }
                        uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t242 = ((t241 == ((uint64_t)0ULL)));
                        if (t242) {
                            gm_l55 = ((uint8_t)1);
                        } else {
                            uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint8_t t244 = ((t243 == ((uint64_t)0ULL)));
                            gm_l55 = t244;
                        }
                        uint8_t t245 = gm_l55;
                        if (!t245) {
                            goto gm_lb18;
                        }
                        gm_l19 = ((uint64_t)0ULL);
                        uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        gm_l18 = t246;
                        {
                            {
                                uint64_t t247 = gm_l19;
                                uint64_t t248 = gm_l18;
                                uint8_t t249 = (t247 < t248);
                                if (!t249) {
                                    goto gm_lb58;
                                }
                                uint64_t t250 = (uint64_t)((uint64_t)t248 - (uint64_t)((uint64_t)1ULL));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint8_t t252 = (t250 < t251);
                                if (!t252) {
                                    goto gm_lb58;
                                }
                                for (;;) {
                                    uint64_t t253 = gm_l19;
                                    uint64_t t254 = gm_l18;
                                    uint8_t t255 = (t253 < t254);
                                    if (!t255) {
                                        goto gm_lb19;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t256 = gm_l19;
                                                gm_l20 = t256;
                                                void * t257 = gm_l0;
                                                void * t258 = (void *)(((uint8_t *)t257) + 440);
                                                void * t259 = gm_l3;
                                                void * t260 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t262 = gm_l20;
                                                gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t260) + (uintptr_t)t262 * 4));
                                                void * t264 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                uint64_t t266 = gm_l20;
                                                gm_t88rcucg1b7uk t267 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t264) + (uintptr_t)t266 * 4));
                                                gm_t9qkh0rsooc8d t268 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t258, t259, t263, t267);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l57 = t268;
                                                {
                                                    {
                                                        uint8_t t269 = (uint8_t)!((((uint8_t *)&gm_l57))[0] != 0);
                                                        if (t269) {
                                                            goto gm_lb63;
                                                        }
                                                        gm_l56 = ((uint8_t)1);
                                                        goto gm_lb62;
                                                    }
gm_lb63:;
                                                    {
                                                        gm_l56 = ((uint8_t)0);
                                                        goto gm_lb62;
                                                    }
gm_lb64:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 32, 20);
                                                }
gm_lb62:;
                                                uint8_t t270 = gm_l56;
                                                if (t270) {
                                                    void * t271 = gm_l0;
                                                    void * t272 = (void *)(((uint8_t *)t271) + 440);
                                                    void * t273 = gm_l0;
                                                    void * t274 = GM_LD(void *, (((uint8_t *)t273) + 384));
                                                    gm_t88rcucg1b7uk t275 = gm_l4;
                                                    gm_t88rcucg1b7uk t276 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t272, t274, t275);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l21 = t276;
                                                    void * t277 = gm_l0;
                                                    void * t278 = gm_l1;
                                                    gm_tl874t2atnlh3 t279 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t278) + 72));
                                                    void * t280 = gm_l0;
                                                    gm_t88rcucg1b7uk t281 = gm_l5;
                                                    gm_b16_8 t282 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t280, t281);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t283 = gm_l0;
                                                    gm_t88rcucg1b7uk t284 = gm_l21;
                                                    gm_b16_8 t285 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t283, t284);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_t6j6smj7qoctu t286;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t286 + 0), t282);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t286 + 16), t285);
                                                    gm_b16_8 t287 = gm_f_format_ns6dben((void *)NULL, cx, NULL, &t286);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
                                                    gm_b0_1 t289 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t277, t279, t288);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t290 = gm_l1;
                                                    F.ret = t290;
                                                    goto gm_fret;
                                                }
                                                goto gm_lb60;
                                            }
gm_lb61:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 31, 13);
                                        }
gm_lb60:;
                                    }
gm_lb59:;
                                    uint64_t t291 = gm_l19;
                                    uint64_t t292 = (uint64_t)((uint64_t)t291 + (uint64_t)((uint64_t)1ULL));
                                    gm_l19 = t292;
                                }
                            }
gm_lb58:;
                            for (;;) {
                                uint64_t t293 = gm_l19;
                                uint64_t t294 = gm_l18;
                                uint8_t t295 = (t293 < t294);
                                if (!t295) {
                                    goto gm_lb19;
                                }
                                {
                                    {
                                        {
                                            uint64_t t296 = gm_l19;
                                            gm_l20 = t296;
                                            void * t297 = gm_l0;
                                            void * t298 = (void *)(((uint8_t *)t297) + 440);
                                            void * t299 = gm_l3;
                                            void * t300 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                            uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint64_t t302 = gm_l20;
                                            gm_t88rcucg1b7uk t303 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t300) + (uintptr_t)t302 * 4));
                                            void * t304 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t306 = gm_l20;
                                            if ((uintptr_t)t306 >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)t306, t305, gm_src4vq75vtnd3bq, 32, 46);
                                            gm_t88rcucg1b7uk t307 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t304) + (uintptr_t)t306 * 4));
                                            gm_t9qkh0rsooc8d t308 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t298, t299, t303, t307);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l57 = t308;
                                            {
                                                {
                                                    uint8_t t309 = (uint8_t)!((((uint8_t *)&gm_l57))[0] != 0);
                                                    if (t309) {
                                                        goto gm_lb25;
                                                    }
                                                    gm_l56 = ((uint8_t)1);
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                {
                                                    gm_l56 = ((uint8_t)0);
                                                    goto gm_lb24;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 32, 20);
                                            }
gm_lb24:;
                                            uint8_t t310 = gm_l56;
                                            if (t310) {
                                                void * t311 = gm_l0;
                                                void * t312 = (void *)(((uint8_t *)t311) + 440);
                                                void * t313 = gm_l0;
                                                void * t314 = GM_LD(void *, (((uint8_t *)t313) + 384));
                                                gm_t88rcucg1b7uk t315 = gm_l4;
                                                gm_t88rcucg1b7uk t316 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t312, t314, t315);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l21 = t316;
                                                void * t317 = gm_l0;
                                                void * t318 = gm_l1;
                                                gm_tl874t2atnlh3 t319 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t318) + 72));
                                                void * t320 = gm_l0;
                                                gm_t88rcucg1b7uk t321 = gm_l5;
                                                gm_b16_8 t322 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t320, t321);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t323 = gm_l0;
                                                gm_t88rcucg1b7uk t324 = gm_l21;
                                                gm_b16_8 t325 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t323, t324);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t326;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t326 + 0), t322);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t326 + 16), t325);
                                                gm_b16_8 t327 = gm_f_format_ns6dben((void *)NULL, cx, NULL, &t326);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t328 = GM_LD(gm_b16_8, ((uint8_t *)&t327));
                                                gm_b0_1 t329 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t317, t319, t328);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t330 = gm_l1;
                                                F.ret = t330;
                                                goto gm_fret;
                                            }
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 31, 13);
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                uint64_t t331 = gm_l19;
                                uint64_t t332 = (uint64_t)((uint64_t)t331 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t332;
                            }
                        }
gm_lb19:;
                        gm_t88rcucg1b7uk t333 = gm_l5;
                        void * t334 = gm_l1;
                        gm_tmn7n0n9raou5 t335;
                        GM_ST(uint8_t, (uint8_t *)&t335 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t335 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t335 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t335 + 0), ((uint8_t)11ULL));
                        gm_t8jsc4n9vp2ib t336;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t336 + 0), t335);
                        GM_ST(void *, ((uint8_t *)&t336 + 8), t334);
                        void * t337 = gm_l1;
                        gm_tl874t2atnlh3 t338 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t337) + 72));
                        gm_t2utdmquh0c0o t339;
                        memset(&t339, 0, sizeof t339);
                        GM_ST(uint8_t, ((uint8_t *)&t339 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t339 + 8), t336);
                        void * t340 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t333, &t339, t338);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t340;
                        goto gm_fret;
                    }
gm_lb18:;
                }
gm_lb17:;
                goto gm_lb15;
            }
gm_lb16:;
        }
gm_lb15:;
    }
    {
        void * t341 = gm_l3;
        gm_t88rcucg1b7uk t342 = gm_l4;
        uint8_t t343 = gm_f_has_infer_3o82a0b(t341, GM_CONV(gm_csguankko4lmhd, t342));
        if (t343) {
            gm_l58 = ((uint8_t)1);
        } else {
            void * t344 = gm_l3;
            gm_t88rcucg1b7uk t345 = gm_l5;
            uint8_t t346 = gm_f_has_infer_3o82a0b(t344, GM_CONV(gm_csguankko4lmhd, t345));
            gm_l58 = t346;
        }
        uint8_t t347 = gm_l58;
        if (t347) {
            void * t348 = gm_l3;
            gm_t88rcucg1b7uk t349 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l59, t348, GM_CONV(gm_csguankko4lmhd, t349));
            {
                {
                    uint8_t t350 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                    uint8_t t351 = (uint8_t)(t350 == ((uint8_t)13ULL));
                    if (!t351) {
                        goto gm_lb28;
                    }
                    gm_t88rcucg1b7uk t352 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l59) + 8));
                    gm_l22 = t352;
                    void * t353 = gm_l3;
                    gm_t88rcucg1b7uk t354 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l61, t353, GM_CONV(gm_csguankko4lmhd, t354));
                    {
                        {
                            uint8_t t355 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                            uint8_t t356 = (uint8_t)(t355 == ((uint8_t)13ULL));
                            if (!t356) {
                                goto gm_lb30;
                            }
                            gm_l60 = ((uint8_t)0);
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            gm_l60 = ((uint8_t)1);
                            goto gm_lb29;
                        }
gm_lb31:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 46, 36);
                    }
gm_lb29:;
                    uint8_t t357 = gm_l60;
                    if (t357) {
                        gm_t88rcucg1b7uk t358 = gm_l5;
                        void * t359 = gm_l0;
                        void * t360 = gm_l1;
                        gm_t88rcucg1b7uk t361 = gm_l22;
                        gm_tmn7n0n9raou5 t362;
                        GM_ST(uint8_t, (uint8_t *)&t362 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t362 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t362 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)2ULL));
                        void * t363 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t359, t360, t361);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t8jsc4n9vp2ib t364;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t364 + 0), t362);
                        GM_ST(void *, ((uint8_t *)&t364 + 8), t363);
                        void * t365 = gm_l1;
                        gm_tl874t2atnlh3 t366 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t365) + 72));
                        gm_t2utdmquh0c0o t367;
                        memset(&t367, 0, sizeof t367);
                        GM_ST(uint8_t, ((uint8_t *)&t367 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t367 + 8), t364);
                        void * t368 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t358, &t367, t366);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t368;
                        goto gm_fret;
                    }
                    goto gm_lb27;
                }
gm_lb28:;
                {
                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)14ULL));
                    if (!t370) {
                        goto gm_lb32;
                    }
                    gm_t88rcucg1b7uk t371 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l59) + 8) + 4));
                    gm_l23 = t371;
                    void * t372 = gm_l3;
                    gm_t88rcucg1b7uk t373 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l63, t372, GM_CONV(gm_csguankko4lmhd, t373));
                    {
                        {
                            uint8_t t374 = GM_LD(uint8_t, (((uint8_t *)&gm_l63) + 0));
                            uint8_t t375 = (uint8_t)(t374 == ((uint8_t)14ULL));
                            if (!t375) {
                                goto gm_lb34;
                            }
                            gm_l62 = ((uint8_t)0);
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            gm_l62 = ((uint8_t)1);
                            goto gm_lb33;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 49, 34);
                    }
gm_lb33:;
                    uint8_t t376 = gm_l62;
                    if (t376) {
                        gm_t88rcucg1b7uk t377 = gm_l5;
                        void * t378 = gm_l0;
                        void * t379 = gm_l1;
                        gm_t88rcucg1b7uk t380 = gm_l23;
                        gm_tmn7n0n9raou5 t381;
                        GM_ST(uint8_t, (uint8_t *)&t381 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t381 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t381 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t381 + 0), ((uint8_t)3ULL));
                        void * t382 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t378, t379, t380);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t8jsc4n9vp2ib t383;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t383 + 0), t381);
                        GM_ST(void *, ((uint8_t *)&t383 + 8), t382);
                        void * t384 = gm_l1;
                        gm_tl874t2atnlh3 t385 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t384) + 72));
                        gm_t2utdmquh0c0o t386;
                        memset(&t386, 0, sizeof t386);
                        GM_ST(uint8_t, ((uint8_t *)&t386 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t386 + 8), t383);
                        void * t387 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t377, &t386, t385);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t387;
                        goto gm_fret;
                    }
                    goto gm_lb27;
                }
gm_lb32:;
                {
                    goto gm_lb27;
                }
gm_lb36:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 45, 9);
            }
gm_lb27:;
            void * t388 = gm_l0;
            void * t389 = (void *)(((uint8_t *)t388) + 440);
            void * t390 = gm_l3;
            gm_t88rcucg1b7uk t391 = gm_l4;
            gm_t88rcucg1b7uk t392 = gm_l5;
            gm_t9qkh0rsooc8d t393 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t389, t390, t391, t392);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l65 = t393;
            {
                {
                    uint8_t t394 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                    if (t394) {
                        goto gm_lb38;
                    }
                    gm_l64 = ((uint8_t)1);
                    goto gm_lb37;
                }
gm_lb38:;
                {
                    gm_l64 = ((uint8_t)0);
                    goto gm_lb37;
                }
gm_lb39:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 54, 12);
            }
gm_lb37:;
            uint8_t t395 = gm_l64;
            if (t395) {
                void * t396 = gm_l0;
                void * t397 = (void *)(((uint8_t *)t396) + 440);
                void * t398 = gm_l0;
                void * t399 = GM_LD(void *, (((uint8_t *)t398) + 384));
                gm_t88rcucg1b7uk t400 = gm_l4;
                gm_t88rcucg1b7uk t401 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t397, t399, t400);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t401;
                void * t402 = gm_l0;
                void * t403 = (void *)(((uint8_t *)t402) + 440);
                void * t404 = gm_l0;
                void * t405 = GM_LD(void *, (((uint8_t *)t404) + 384));
                gm_t88rcucg1b7uk t406 = gm_l5;
                gm_t88rcucg1b7uk t407 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t403, t405, t406);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l25 = t407;
                void * t408 = gm_l0;
                void * t409 = gm_l1;
                gm_tl874t2atnlh3 t410 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t409) + 72));
                void * t411 = gm_l0;
                gm_t88rcucg1b7uk t412 = gm_l25;
                gm_b16_8 t413 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t411, t412);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t414 = gm_l0;
                gm_t88rcucg1b7uk t415 = gm_l24;
                gm_b16_8 t416 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t414, t415);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t417;
                GM_ST(gm_b16_8, ((uint8_t *)&t417 + 0), t413);
                GM_ST(gm_b16_8, ((uint8_t *)&t417 + 16), t416);
                gm_b16_8 t418 = gm_f_format_ns6dben((void *)NULL, cx, NULL, &t417);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t419 = GM_LD(gm_b16_8, ((uint8_t *)&t418));
                gm_b0_1 t420 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t408, t410, t419);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t421 = gm_l1;
            F.ret = t421;
            goto gm_fret;
        }
    }
    {
        {
            {
                {
                    void * t422 = gm_l3;
                    gm_t88rcucg1b7uk t423 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l66, t422, GM_CONV(gm_csguankko4lmhd, t423));
                }
                uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)&gm_l66) + 0));
                uint8_t t425 = (uint8_t)(t424 == ((uint8_t)15ULL));
                if (!t425) {
                    goto gm_lb41;
                }
                {
                    memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l66) + 8), 48);
                }
                {
                    void * t426 = gm_l3;
                    gm_t88rcucg1b7uk t427 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l67, t426, GM_CONV(gm_csguankko4lmhd, t427));
                }
                {
                    {
                        uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)&gm_l67) + 0));
                        uint8_t t429 = (uint8_t)(t428 == ((uint8_t)16ULL));
                        if (!t429) {
                            goto gm_lb43;
                        }
                        memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l67) + 8), 48);
                        void * t430 = (void *)((uint8_t *)&F.l27);
                        void * t431 = (void *)((uint8_t *)&F.l26);
                        uint8_t t432 = gm_f_same_shape_m0o6aok(t430, t431);
                        if (t432) {
                            uint8_t t433 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 40));
                            if (t433) {
                                void * t434 = gm_l0;
                                void * t435 = gm_l1;
                                gm_tl874t2atnlh3 t436 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t435) + 72));
                                void * t437 = gm_l0;
                                gm_t88rcucg1b7uk t438 = gm_l4;
                                gm_b16_8 t439 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t437, t438);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t440;
                                GM_ST(gm_b16_8, ((uint8_t *)&t440 + 0), t439);
                                gm_b16_8 t441 = gm_f_format_dr0nbiu((void *)NULL, cx, NULL, t440);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t442 = GM_LD(gm_b16_8, ((uint8_t *)&t441));
                                gm_b0_1 t443 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t434, t436, t442);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t444 = gm_l1;
                                F.ret = t444;
                                goto gm_fret;
                            }
                            gm_b16_8 t445 = GM_LD(gm_b16_8, (((uint8_t *)&F.l27) + 24));
                            gm_l28 = t445;
                            gm_l29 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t446 = gm_l29;
                                    uint64_t t447 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    uint8_t t448 = (t446 < t447);
                                    if (!t448) {
                                        goto gm_lb44;
                                    }
                                    {
                                        void * t449 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t450 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        uint64_t t451 = gm_l29;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l30), (((uint8_t *)t449) + (uintptr_t)t451 * 24), 24);
                                                void * t452 = (void *)(((uint8_t *)&F.l26) + 24);
                                                void * t453 = (void *)((uint8_t *)&gm_l30);
                                                uint8_t t454 = gm_f_set_contains_8v9ep9m(t452, t453);
                                                uint8_t t455 = (uint8_t)!t454;
                                                if (t455) {
                                                    void * t456 = gm_l0;
                                                    void * t457 = (void *)(((uint8_t *)t456) + 64);
                                                    void * t458 = gm_l1;
                                                    gm_tl874t2atnlh3 t459 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t458) + 72));
                                                    gm_tiilmfd16v3fc t460 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l30));
                                                    gm_tj44oivvogvtl t461;
                                                    GM_ST(uint32_t, (uint8_t *)&t461 + 36, 0);
                                                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t461 + 0), t460);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t461 + 24), t459);
                                                    gm_b0_1 t462 = gm_f_push_3onuaru((void *)NULL, cx, NULL, t457, &t461);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 71, 17);
                                        }
gm_lb47:;
                                    }
gm_lb46:;
                                    uint64_t t463 = gm_l29;
                                    uint64_t t464 = (uint64_t)((uint64_t)t463 + (uint64_t)((uint64_t)1ULL));
                                    gm_l29 = t464;
                                }
                            }
gm_lb44:;
                            gm_t88rcucg1b7uk t465 = gm_l5;
                            void * t466 = gm_l1;
                            gm_tmn7n0n9raou5 t467;
                            GM_ST(uint8_t, (uint8_t *)&t467 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t467 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t467 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t467 + 0), ((uint8_t)12ULL));
                            gm_t8jsc4n9vp2ib t468;
                            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t468 + 0), t467);
                            GM_ST(void *, ((uint8_t *)&t468 + 8), t466);
                            void * t469 = gm_l1;
                            gm_tl874t2atnlh3 t470 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t469) + 72));
                            gm_t2utdmquh0c0o t471;
                            memset(&t471, 0, sizeof t471);
                            GM_ST(uint8_t, ((uint8_t *)&t471 + 0), ((uint8_t)33ULL));
                            GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t471 + 8), t468);
                            void * t472 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t465, &t471, t470);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t472;
                            goto gm_fret;
                        }
                        goto gm_lb42;
                    }
gm_lb43:;
                    {
                        uint8_t t473 = GM_LD(uint8_t, (((uint8_t *)&gm_l67) + 0));
                        uint8_t t474 = (uint8_t)(t473 == ((uint8_t)15ULL));
                        if (!t474) {
                            goto gm_lb49;
                        }
                        memmove(((uint8_t *)&F.l31), (((uint8_t *)&gm_l67) + 8), 48);
                        void * t475 = (void *)((uint8_t *)&F.l31);
                        void * t476 = (void *)((uint8_t *)&F.l26);
                        uint8_t t477 = gm_f_same_shape_m0o6aok(t475, t476);
                        if (t477) {
                            gm_l32 = ((uint8_t)1);
                            gm_b16_8 t478 = GM_LD(gm_b16_8, (((uint8_t *)&F.l31) + 24));
                            gm_l33 = t478;
                            gm_l34 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t479 = gm_l34;
                                    uint64_t t480 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                    uint8_t t481 = (t479 < t480);
                                    if (!t481) {
                                        goto gm_lb50;
                                    }
                                    {
                                        void * t482 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                        uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                        uint64_t t484 = gm_l34;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l35), (((uint8_t *)t482) + (uintptr_t)t484 * 24), 24);
                                                void * t485 = (void *)(((uint8_t *)&F.l26) + 24);
                                                void * t486 = (void *)((uint8_t *)&gm_l35);
                                                uint8_t t487 = gm_f_set_contains_8v9ep9m(t485, t486);
                                                uint8_t t488 = (uint8_t)!t487;
                                                if (t488) {
                                                    gm_l32 = ((uint8_t)0);
                                                }
                                                goto gm_lb53;
                                            }
gm_lb54:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 78, 17);
                                        }
gm_lb53:;
                                    }
gm_lb52:;
                                    uint64_t t489 = gm_l34;
                                    uint64_t t490 = (uint64_t)((uint64_t)t489 + (uint64_t)((uint64_t)1ULL));
                                    gm_l34 = t490;
                                }
                            }
gm_lb50:;
                            uint8_t t491 = gm_l32;
                            if (t491) {
                                gm_t88rcucg1b7uk t492 = gm_l5;
                                void * t493 = gm_l1;
                                gm_tmn7n0n9raou5 t494;
                                GM_ST(uint8_t, (uint8_t *)&t494 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t494 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t494 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t494 + 0), ((uint8_t)12ULL));
                                gm_t8jsc4n9vp2ib t495;
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t495 + 0), t494);
                                GM_ST(void *, ((uint8_t *)&t495 + 8), t493);
                                void * t496 = gm_l1;
                                gm_tl874t2atnlh3 t497 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t496) + 72));
                                gm_t2utdmquh0c0o t498;
                                memset(&t498, 0, sizeof t498);
                                GM_ST(uint8_t, ((uint8_t *)&t498 + 0), ((uint8_t)33ULL));
                                GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t498 + 8), t495);
                                void * t499 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t492, &t498, t497);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t499;
                                goto gm_fret;
                            }
                        }
                        goto gm_lb42;
                    }
gm_lb49:;
                    {
                        goto gm_lb42;
                    }
gm_lb55:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 65, 9);
                }
gm_lb42:;
                goto gm_lb40;
            }
gm_lb41:;
        }
gm_lb40:;
    }
    {
        void * t500 = gm_l0;
        gm_t88rcucg1b7uk t501 = gm_l4;
        gm_t88rcucg1b7uk t502 = gm_l5;
        gm_f_coercion_steps_ibqvhta((void *)&gm_l68, (void *)NULL, cx, NULL, t500, t501, t502);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t503 = (uint8_t)((((uint8_t *)&gm_l68))[16] != 0);
        if (t503) {
            gm_b16_8 t504 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l68));
            gm_l38 = t504;
        } else {
            {
                {
                    void * t505 = gm_l0;
                    void * t506 = gm_l1;
                    gm_t88rcucg1b7uk t507 = gm_l4;
                    gm_t88rcucg1b7uk t508 = gm_l5;
                    void * t509 = gm_f_special_coercion_pfj57bc((void *)NULL, cx, NULL, t505, t506, t507, t508);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l69 = t509;
                    uint8_t t510 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l69)) != 0);
                    if (!t510) {
                        goto gm_lb57;
                    }
                    void * t511 = GM_LD(void *, ((uint8_t *)&gm_l69));
                    gm_l36 = t511;
                    void * t512 = gm_l36;
                    F.ret = t512;
                    goto gm_fret;
                }
gm_lb57:;
            }
gm_lb56:;
            {
                void * t513 = gm_l1;
                gm_tl874t2atnlh3 t514 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t513) + 72));
                void * t515 = gm_l0;
                gm_t88rcucg1b7uk t516 = gm_l5;
                gm_b16_8 t517 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t515, t516);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t518 = gm_l0;
                gm_t88rcucg1b7uk t519 = gm_l4;
                gm_b16_8 t520 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t518, t519);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t521;
                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 0), t517);
                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 16), t520);
                gm_b16_8 t522 = gm_f_format_ns6dben((void *)NULL, cx, NULL, &t521);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t523 = GM_LD(gm_b16_8, ((uint8_t *)&t522));
                gm_t4gut2c9fj1kt t524;
                gm_f_error_s6hn871((void *)&t524, (void *)NULL, cx, NULL, t514, t523);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l37 = t524;
            }
            void * t525 = gm_l0;
            gm_t88rcucg1b7uk t526 = gm_l5;
            gm_t88rcucg1b7uk t527 = gm_l4;
            uint8_t t528 = gm_f_anonymous_fits_fos7j4v((void *)NULL, cx, NULL, t525, t526, t527);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t528) {
                void * t529 = (void *)((uint8_t *)&F.l37);
                gm_b16_8 t530;
                GM_ST(void *, (uint8_t *)&t530, (void *)(gm_s8kqvufq85h9e));
                GM_ST(uintptr_t, (uint8_t *)&t530 + 8, (uintptr_t)(76));
                gm_b0_1 t531 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t529, t530);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t532 = gm_l0;
                void * t533 = GM_LD(void *, (((uint8_t *)t532) + 384));
                gm_b0_1 t534 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t533, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l37)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t535 = gm_l1;
            F.ret = t535;
            goto gm_fret;
        }
        gm_b16_8 t536 = gm_l38;
        gm_l38 = t536;
        void * t537 = gm_l1;
        gm_b16_8 t538 = gm_l38;
        gm_b16_8 t539 = GM_LD(gm_b16_8, ((uint8_t *)&t538));
        void * t540 = gm_f_apply_steps_fd8cr97((void *)NULL, cx, NULL, t537, t539);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t540;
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
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coerce_sudc6c1 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* target0 */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* src */
    gm_t88rcucg1b7uk gm_l5; /* target */
    gm_t88rcucg1b7uk gm_l6; /* a */
    uint8_t gm_l7; /* c */
    gm_t88rcucg1b7uk gm_l8; /* b */
    uint8_t gm_l9; /* sc */
    uint8_t gm_l10; /* tc */
    void * gm_l12; /* c */
    void * gm_l13; /* c */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* na */
    gm_b16_8 gm_l16; /* b */
    gm_b16_8 gm_l17; /* nb */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_t88rcucg1b7uk gm_l21; /* found */
    gm_t88rcucg1b7uk gm_l22; /* inner */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    gm_t88rcucg1b7uk gm_l24; /* s */
    gm_t88rcucg1b7uk gm_l25; /* t */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_tiilmfd16v3fc gm_l30; /* x */
    uint8_t gm_l32; /* subset */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_tiilmfd16v3fc gm_l35; /* x */
    void * gm_l36; /* c */
    gm_b16_8 gm_l38; /* steps */
    GM_STACK_CHECK(&F, 5230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    gm_t9qkh0rsooc8d gm_l45;
    gm_tlehlk3mrhb8h gm_l46;
    gm_tlehlk3mrhb8h gm_l47;
    void * gm_l48;
    void * gm_l49;
    uint8_t gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_tlehlk3mrhb8h gm_l52;
    gm_tlehlk3mrhb8h gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    gm_t9qkh0rsooc8d gm_l57;
    uint8_t gm_l58;
    gm_tlehlk3mrhb8h gm_l59;
    uint8_t gm_l60;
    gm_tlehlk3mrhb8h gm_l61;
    uint8_t gm_l62;
    gm_tlehlk3mrhb8h gm_l63;
    uint8_t gm_l64;
    gm_t9qkh0rsooc8d gm_l65;
    gm_tlehlk3mrhb8h gm_l66;
    gm_tlehlk3mrhb8h gm_l67;
    gm_th2lqbo77pvsc gm_l68;
    void * gm_l69;
    {
        void * t67 = gm_l0;
        void * t68 = GM_LD(void *, (((uint8_t *)t67) + 384));
        void * t69 = (void *)(((uint8_t *)t68) + 8);
        gm_l3 = t69;
        void * t70 = gm_l0;
        void * t71 = (void *)(((uint8_t *)t70) + 440);
        void * t72 = gm_l0;
        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
        void * t74 = gm_l1;
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t71, t73, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t76;
        void * t77 = gm_l0;
        void * t78 = (void *)(((uint8_t *)t77) + 440);
        void * t79 = gm_l0;
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 384));
        gm_t88rcucg1b7uk t81 = gm_l2;
        gm_t88rcucg1b7uk t82 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t78, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t82;
        gm_t88rcucg1b7uk t83 = gm_l4;
        gm_t88rcucg1b7uk t84 = gm_l5;
        uint8_t t85 = (gm_eq9m6mvtmgde(((uint8_t *)&t83), ((uint8_t *)&t84)));
        if (t85) {
            gm_l40 = ((uint8_t)1);
        } else {
            void * t86 = gm_l3;
            gm_t88rcucg1b7uk t87 = gm_l4;
            uint8_t t88 = gm_f_is_error_8k27gd1(t86, GM_CONV(gm_csguankko4lmhd, t87));
            gm_l40 = t88;
        }
        uint8_t t89 = gm_l40;
        if (t89) {
            gm_l39 = ((uint8_t)1);
        } else {
            void * t90 = gm_l3;
            gm_t88rcucg1b7uk t91 = gm_l5;
            uint8_t t92 = gm_f_is_error_8k27gd1(t90, GM_CONV(gm_csguankko4lmhd, t91));
            gm_l39 = t92;
        }
        uint8_t t93 = gm_l39;
        if (t93) {
            void * t94 = gm_l1;
            F.ret = t94;
            goto gm_fret;
        }
        {
            {
                {
                    void * t95 = gm_l3;
                    gm_t88rcucg1b7uk t96 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l41, t95, GM_CONV(gm_csguankko4lmhd, t96));
                }
                uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                uint8_t t98 = (uint8_t)(t97 == ((uint8_t)11ULL));
                if (!t98) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l41) + 8) + 8));
                gm_l6 = t99;
                {
                    void * t100 = gm_l3;
                    gm_t88rcucg1b7uk t101 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l42, t100, GM_CONV(gm_csguankko4lmhd, t101));
                }
                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                uint8_t t103 = (uint8_t)(t102 == ((uint8_t)10ULL));
                if (!t103) {
                    goto gm_lb2;
                }
                uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 8));
                gm_l7 = t104;
                gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l42) + 8) + 4));
                gm_l8 = t105;
                uint8_t t106 = gm_l7;
                if (!t106) {
                    goto gm_lb2;
                }
                void * t107 = gm_l3;
                gm_t88rcucg1b7uk t108 = gm_l4;
                uint8_t t109 = gm_f_is_positional_array_6sufsk8(t107, GM_CONV(gm_csguankko4lmhd, t108));
                if (!t109) {
                    goto gm_lb2;
                }
                void * t110 = gm_l0;
                void * t111 = (void *)(((uint8_t *)t110) + 440);
                void * t112 = gm_l3;
                gm_t88rcucg1b7uk t113 = gm_l6;
                gm_t88rcucg1b7uk t114 = gm_l8;
                gm_t9qkh0rsooc8d t115 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t111, t112, t113, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l45 = t115;
                {
                    {
                        uint8_t t116 = (uint8_t)!((((uint8_t *)&gm_l45))[0] != 0);
                        if (t116) {
                            goto gm_lb4;
                        }
                        gm_l44 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l44 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 10, 120);
                }
gm_lb3:;
                uint8_t t117 = gm_l44;
                if (t117) {
                    gm_l43 = ((uint8_t)1);
                } else {
                    void * t118 = gm_l0;
                    void * t119 = GM_LD(void *, (((uint8_t *)t118) + 384));
                    gm_t88rcucg1b7uk t120 = gm_l6;
                    gm_t88rcucg1b7uk t121 = gm_l8;
                    uint8_t t122 = gm_f_adds_const_e6d4bkb(t119, GM_CONV(gm_csguankko4lmhd, t120), GM_CONV(gm_csguankko4lmhd, t121));
                    gm_l43 = t122;
                }
                uint8_t t123 = gm_l43;
                if (!t123) {
                    goto gm_lb2;
                }
                void * t124 = gm_l0;
                void * t125 = gm_l0;
                void * t126 = gm_l1;
                gm_t88rcucg1b7uk t127 = gm_l5;
                void * t128 = gm_f_array_as_slice_gvflfg2_sso7d0d((void *)NULL, cx, NULL, t125, t126, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t129 = gm_l5;
                void * t130 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t124, t128, t129);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t130;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    void * t131 = gm_l3;
                    gm_t88rcucg1b7uk t132 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l46, t131, GM_CONV(gm_csguankko4lmhd, t132));
                }
                uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                uint8_t t134 = (uint8_t)(t133 == ((uint8_t)10ULL));
                if (!t134) {
                    goto gm_lb7;
                }
                uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                gm_l9 = t135;
                {
                    void * t136 = gm_l3;
                    gm_t88rcucg1b7uk t137 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l47, t136, GM_CONV(gm_csguankko4lmhd, t137));
                }
                uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t139 = (uint8_t)(t138 == ((uint8_t)10ULL));
                if (!t139) {
                    goto gm_lb7;
                }
                uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 8));
                gm_l10 = t140;
                uint8_t t141 = gm_l9;
                if (!t141) {
                    goto gm_lb7;
                }
                uint8_t t142 = gm_l10;
                uint8_t t143 = (uint8_t)!t142;
                if (!t143) {
                    goto gm_lb7;
                }
                void * t144 = gm_l1;
                uint8_t t145 = gm_f_is_held_temp_d00dm1p(t144);
                if (!t145) {
                    goto gm_lb7;
                }
                {
                    void * t146 = gm_l1;
                    gm_tl874t2atnlh3 t147 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t146) + 72));
                    void * t148 = gm_l0;
                    gm_t88rcucg1b7uk t149 = gm_l5;
                    gm_b16_8 t150 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t148, t149);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t151 = gm_l0;
                    gm_t88rcucg1b7uk t152 = gm_l4;
                    gm_b16_8 t153 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t151, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t154;
                    GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t150);
                    GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t153);
                    gm_b16_8 t155 = gm_f_format_ns6dben_sso7d0d((void *)NULL, cx, NULL, &t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&t155));
                    gm_t4gut2c9fj1kt t157;
                    gm_f_error_s6hn871_sso7d0d((void *)&t157, (void *)NULL, cx, NULL, t147, t156);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l11 = t157;
                }
                void * t158 = (void *)((uint8_t *)&F.l11);
                gm_b16_8 t159;
                GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sn1h26ucppu4i));
                GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(109));
                gm_b0_1 t160 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t158, t159);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t161 = gm_l0;
                    void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
                    gm_b0_1 t163 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t162, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t164 = gm_l1;
                F.ret = t164;
                goto gm_fret;
            }
gm_lb7:;
        }
gm_lb6:;
        {
            {
                void * t165 = gm_l0;
                void * t166 = gm_l1;
                gm_t88rcucg1b7uk t167 = gm_l4;
                gm_t88rcucg1b7uk t168 = gm_l5;
                void * t169 = gm_f_soa_coerce_c57qnm7_sso7d0d((void *)NULL, cx, NULL, t165, t166, t167, t168);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l48 = t169;
                uint8_t t170 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l48)) != 0);
                if (!t170) {
                    goto gm_lb9;
                }
                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l48));
                gm_l12 = t171;
                void * t172 = gm_l12;
                F.ret = t172;
                goto gm_fret;
            }
gm_lb9:;
        }
gm_lb8:;
    }
    {
        {
            {
                void * t173 = gm_l0;
                void * t174 = gm_l1;
                gm_t88rcucg1b7uk t175 = gm_l4;
                gm_t88rcucg1b7uk t176 = gm_l5;
                void * t177 = gm_f_embedded_slice_olca1k4_sso7d0d((void *)NULL, cx, NULL, t173, t174, t175, t176);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l49 = t177;
                uint8_t t178 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l49)) != 0);
                if (!t178) {
                    goto gm_lb11;
                }
                void * t179 = GM_LD(void *, ((uint8_t *)&gm_l49));
                gm_l13 = t179;
                void * t180 = gm_l13;
                F.ret = t180;
                goto gm_fret;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t181 = gm_l3;
        gm_t88rcucg1b7uk t182 = gm_l4;
        gm_tlehlk3mrhb8h t183;
        gm_f_kind_jcnt4hm((void *)&t183, t181, GM_CONV(gm_csguankko4lmhd, t182));
        uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&t183) + 0));
        uint8_t t185 = (uint8_t)((t184 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t186;
        memset(&t186, 0, sizeof t186);
        GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)5ULL));
        if (t185) {
            gm_t88rcucg1b7uk t187 = gm_l5;
            void * t188 = gm_l1;
            gm_tmn7n0n9raou5 t189;
            GM_ST(uint8_t, (uint8_t *)&t189 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t189 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t189 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)8ULL));
            gm_t8jsc4n9vp2ib t190;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t190 + 0), t189);
            GM_ST(void *, ((uint8_t *)&t190 + 8), t188);
            void * t191 = gm_l1;
            gm_tl874t2atnlh3 t192 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t191) + 72));
            gm_t2utdmquh0c0o t193;
            memset(&t193, 0, sizeof t193);
            GM_ST(uint8_t, ((uint8_t *)&t193 + 0), ((uint8_t)33ULL));
            GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t193 + 8), t190);
            void * t194 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t187, &t193, t192);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t194;
            goto gm_fret;
        }
        void * t195 = gm_l3;
        gm_t88rcucg1b7uk t196 = gm_l4;
        gm_f_kind_jcnt4hm((void *)&gm_l51, t195, GM_CONV(gm_csguankko4lmhd, t196));
        {
            {
                uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                uint8_t t198 = (uint8_t)(t197 == ((uint8_t)24ULL));
                if (!t198) {
                    goto gm_lb13;
                }
                gm_l50 = ((uint8_t)1);
                goto gm_lb12;
            }
gm_lb13:;
            {
                gm_l50 = ((uint8_t)0);
                goto gm_lb12;
            }
gm_lb14:;
            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 22, 8);
        }
gm_lb12:;
        uint8_t t199 = gm_l50;
        if (t199) {
            {
                void * t200 = gm_l0;
                void * t201 = (void *)(((uint8_t *)t200) + 496);
                gm_t88rcucg1b7uk t202 = gm_l4;
                gm_t88rcucg1b7uk t203 = gm_l5;
                void * t204 = gm_l1;
                gm_tl874t2atnlh3 t205 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t204) + 72));
                gm_thsh8t5u55gps t206;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t206 + 0), t202);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t206 + 4), t203);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t206 + 8), t205);
                gm_b0_1 t207 = gm_f_push_joldpsp_sso7d0d((void *)NULL, cx, NULL, t201, &t206);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_t88rcucg1b7uk t208 = gm_l5;
                void * t209 = gm_l1;
                gm_tmn7n0n9raou5 t210;
                GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)15ULL));
                gm_t8jsc4n9vp2ib t211;
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t211 + 0), t210);
                GM_ST(void *, ((uint8_t *)&t211 + 8), t209);
                void * t212 = gm_l1;
                gm_tl874t2atnlh3 t213 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t212) + 72));
                gm_t2utdmquh0c0o t214;
                memset(&t214, 0, sizeof t214);
                GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)33ULL));
                GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t214 + 8), t211);
                void * t215 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t208, &t214, t213);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t215;
                goto gm_fret;
            }
        }
    }
    {
        {
            {
                {
                    void * t216 = gm_l3;
                    gm_t88rcucg1b7uk t217 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l52, t216, GM_CONV(gm_csguankko4lmhd, t217));
                }
                uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                uint8_t t219 = (uint8_t)(t218 == ((uint8_t)12ULL));
                if (!t219) {
                    goto gm_lb16;
                }
                gm_b16_8 t220 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                gm_l14 = t220;
                gm_b16_8 t221 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l52) + 8) + 16));
                gm_l15 = t221;
                {
                    void * t222 = gm_l3;
                    gm_t88rcucg1b7uk t223 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l53, t222, GM_CONV(gm_csguankko4lmhd, t223));
                }
                uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                uint8_t t225 = (uint8_t)(t224 == ((uint8_t)12ULL));
                if (!t225) {
                    goto gm_lb16;
                }
                gm_b16_8 t226 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                gm_l16 = t226;
                gm_b16_8 t227 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l53) + 8) + 16));
                gm_l17 = t227;
                {
                    {
                        void * t228 = gm_l3;
                        gm_t88rcucg1b7uk t229 = gm_l4;
                        uint8_t t230 = gm_f_has_infer_3o82a0b(t228, GM_CONV(gm_csguankko4lmhd, t229));
                        if (t230) {
                            gm_l54 = ((uint8_t)1);
                        } else {
                            void * t231 = gm_l3;
                            gm_t88rcucg1b7uk t232 = gm_l5;
                            uint8_t t233 = gm_f_has_infer_3o82a0b(t231, GM_CONV(gm_csguankko4lmhd, t232));
                            gm_l54 = t233;
                        }
                        uint8_t t234 = gm_l54;
                        if (!t234) {
                            goto gm_lb18;
                        }
                        uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint8_t t237 = ((t235 == t236));
                        if (!t237) {
                            goto gm_lb18;
                        }
                        gm_b16_8 t238 = gm_l15;
                        gm_b16_8 t239 = gm_l17;
                        uint8_t t240 = (!gm_eqq39g9duc08(((uint8_t *)&t238), ((uint8_t *)&t239)));
                        if (!t240) {
                            goto gm_lb18;
                        }
                        uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t242 = ((t241 == ((uint64_t)0ULL)));
                        if (t242) {
                            gm_l55 = ((uint8_t)1);
                        } else {
                            uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint8_t t244 = ((t243 == ((uint64_t)0ULL)));
                            gm_l55 = t244;
                        }
                        uint8_t t245 = gm_l55;
                        if (!t245) {
                            goto gm_lb18;
                        }
                        gm_l19 = ((uint64_t)0ULL);
                        uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        gm_l18 = t246;
                        {
                            {
                                uint64_t t247 = gm_l19;
                                uint64_t t248 = gm_l18;
                                uint8_t t249 = (t247 < t248);
                                if (!t249) {
                                    goto gm_lb58;
                                }
                                uint64_t t250 = (uint64_t)((uint64_t)t248 - (uint64_t)((uint64_t)1ULL));
                                uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint8_t t252 = (t250 < t251);
                                if (!t252) {
                                    goto gm_lb58;
                                }
                                for (;;) {
                                    uint64_t t253 = gm_l19;
                                    uint64_t t254 = gm_l18;
                                    uint8_t t255 = (t253 < t254);
                                    if (!t255) {
                                        goto gm_lb19;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t256 = gm_l19;
                                                gm_l20 = t256;
                                                void * t257 = gm_l0;
                                                void * t258 = (void *)(((uint8_t *)t257) + 440);
                                                void * t259 = gm_l3;
                                                void * t260 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t262 = gm_l20;
                                                gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t260) + (uintptr_t)t262 * 4));
                                                void * t264 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                uint64_t t266 = gm_l20;
                                                gm_t88rcucg1b7uk t267 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t264) + (uintptr_t)t266 * 4));
                                                gm_t9qkh0rsooc8d t268 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t258, t259, t263, t267);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l57 = t268;
                                                {
                                                    {
                                                        uint8_t t269 = (uint8_t)!((((uint8_t *)&gm_l57))[0] != 0);
                                                        if (t269) {
                                                            goto gm_lb63;
                                                        }
                                                        gm_l56 = ((uint8_t)1);
                                                        goto gm_lb62;
                                                    }
gm_lb63:;
                                                    {
                                                        gm_l56 = ((uint8_t)0);
                                                        goto gm_lb62;
                                                    }
gm_lb64:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 32, 20);
                                                }
gm_lb62:;
                                                uint8_t t270 = gm_l56;
                                                if (t270) {
                                                    void * t271 = gm_l0;
                                                    void * t272 = (void *)(((uint8_t *)t271) + 440);
                                                    void * t273 = gm_l0;
                                                    void * t274 = GM_LD(void *, (((uint8_t *)t273) + 384));
                                                    gm_t88rcucg1b7uk t275 = gm_l4;
                                                    gm_t88rcucg1b7uk t276 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t272, t274, t275);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l21 = t276;
                                                    void * t277 = gm_l0;
                                                    void * t278 = gm_l1;
                                                    gm_tl874t2atnlh3 t279 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t278) + 72));
                                                    void * t280 = gm_l0;
                                                    gm_t88rcucg1b7uk t281 = gm_l5;
                                                    gm_b16_8 t282 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t280, t281);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t283 = gm_l0;
                                                    gm_t88rcucg1b7uk t284 = gm_l21;
                                                    gm_b16_8 t285 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t283, t284);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_t6j6smj7qoctu t286;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t286 + 0), t282);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t286 + 16), t285);
                                                    gm_b16_8 t287 = gm_f_format_ns6dben_sso7d0d((void *)NULL, cx, NULL, &t286);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
                                                    gm_b0_1 t289 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t277, t279, t288);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t290 = gm_l1;
                                                    F.ret = t290;
                                                    goto gm_fret;
                                                }
                                                goto gm_lb60;
                                            }
gm_lb61:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 31, 13);
                                        }
gm_lb60:;
                                    }
gm_lb59:;
                                    uint64_t t291 = gm_l19;
                                    uint64_t t292 = (uint64_t)((uint64_t)t291 + (uint64_t)((uint64_t)1ULL));
                                    gm_l19 = t292;
                                }
                            }
gm_lb58:;
                            for (;;) {
                                uint64_t t293 = gm_l19;
                                uint64_t t294 = gm_l18;
                                uint8_t t295 = (t293 < t294);
                                if (!t295) {
                                    goto gm_lb19;
                                }
                                {
                                    {
                                        {
                                            uint64_t t296 = gm_l19;
                                            gm_l20 = t296;
                                            void * t297 = gm_l0;
                                            void * t298 = (void *)(((uint8_t *)t297) + 440);
                                            void * t299 = gm_l3;
                                            void * t300 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                            uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint64_t t302 = gm_l20;
                                            gm_t88rcucg1b7uk t303 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t300) + (uintptr_t)t302 * 4));
                                            void * t304 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t306 = gm_l20;
                                            if ((uintptr_t)t306 >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)t306, t305, gm_src4vq75vtnd3bq, 32, 46);
                                            gm_t88rcucg1b7uk t307 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t304) + (uintptr_t)t306 * 4));
                                            gm_t9qkh0rsooc8d t308 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t298, t299, t303, t307);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l57 = t308;
                                            {
                                                {
                                                    uint8_t t309 = (uint8_t)!((((uint8_t *)&gm_l57))[0] != 0);
                                                    if (t309) {
                                                        goto gm_lb25;
                                                    }
                                                    gm_l56 = ((uint8_t)1);
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                {
                                                    gm_l56 = ((uint8_t)0);
                                                    goto gm_lb24;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 32, 20);
                                            }
gm_lb24:;
                                            uint8_t t310 = gm_l56;
                                            if (t310) {
                                                void * t311 = gm_l0;
                                                void * t312 = (void *)(((uint8_t *)t311) + 440);
                                                void * t313 = gm_l0;
                                                void * t314 = GM_LD(void *, (((uint8_t *)t313) + 384));
                                                gm_t88rcucg1b7uk t315 = gm_l4;
                                                gm_t88rcucg1b7uk t316 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t312, t314, t315);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l21 = t316;
                                                void * t317 = gm_l0;
                                                void * t318 = gm_l1;
                                                gm_tl874t2atnlh3 t319 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t318) + 72));
                                                void * t320 = gm_l0;
                                                gm_t88rcucg1b7uk t321 = gm_l5;
                                                gm_b16_8 t322 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t320, t321);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t323 = gm_l0;
                                                gm_t88rcucg1b7uk t324 = gm_l21;
                                                gm_b16_8 t325 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t323, t324);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t326;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t326 + 0), t322);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t326 + 16), t325);
                                                gm_b16_8 t327 = gm_f_format_ns6dben_sso7d0d((void *)NULL, cx, NULL, &t326);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t328 = GM_LD(gm_b16_8, ((uint8_t *)&t327));
                                                gm_b0_1 t329 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t317, t319, t328);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t330 = gm_l1;
                                                F.ret = t330;
                                                goto gm_fret;
                                            }
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 31, 13);
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                uint64_t t331 = gm_l19;
                                uint64_t t332 = (uint64_t)((uint64_t)t331 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t332;
                            }
                        }
gm_lb19:;
                        gm_t88rcucg1b7uk t333 = gm_l5;
                        void * t334 = gm_l1;
                        gm_tmn7n0n9raou5 t335;
                        GM_ST(uint8_t, (uint8_t *)&t335 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t335 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t335 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t335 + 0), ((uint8_t)11ULL));
                        gm_t8jsc4n9vp2ib t336;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t336 + 0), t335);
                        GM_ST(void *, ((uint8_t *)&t336 + 8), t334);
                        void * t337 = gm_l1;
                        gm_tl874t2atnlh3 t338 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t337) + 72));
                        gm_t2utdmquh0c0o t339;
                        memset(&t339, 0, sizeof t339);
                        GM_ST(uint8_t, ((uint8_t *)&t339 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t339 + 8), t336);
                        void * t340 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t333, &t339, t338);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t340;
                        goto gm_fret;
                    }
gm_lb18:;
                }
gm_lb17:;
                goto gm_lb15;
            }
gm_lb16:;
        }
gm_lb15:;
    }
    {
        void * t341 = gm_l3;
        gm_t88rcucg1b7uk t342 = gm_l4;
        uint8_t t343 = gm_f_has_infer_3o82a0b(t341, GM_CONV(gm_csguankko4lmhd, t342));
        if (t343) {
            gm_l58 = ((uint8_t)1);
        } else {
            void * t344 = gm_l3;
            gm_t88rcucg1b7uk t345 = gm_l5;
            uint8_t t346 = gm_f_has_infer_3o82a0b(t344, GM_CONV(gm_csguankko4lmhd, t345));
            gm_l58 = t346;
        }
        uint8_t t347 = gm_l58;
        if (t347) {
            void * t348 = gm_l3;
            gm_t88rcucg1b7uk t349 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l59, t348, GM_CONV(gm_csguankko4lmhd, t349));
            {
                {
                    uint8_t t350 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                    uint8_t t351 = (uint8_t)(t350 == ((uint8_t)13ULL));
                    if (!t351) {
                        goto gm_lb28;
                    }
                    gm_t88rcucg1b7uk t352 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l59) + 8));
                    gm_l22 = t352;
                    void * t353 = gm_l3;
                    gm_t88rcucg1b7uk t354 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l61, t353, GM_CONV(gm_csguankko4lmhd, t354));
                    {
                        {
                            uint8_t t355 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                            uint8_t t356 = (uint8_t)(t355 == ((uint8_t)13ULL));
                            if (!t356) {
                                goto gm_lb30;
                            }
                            gm_l60 = ((uint8_t)0);
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            gm_l60 = ((uint8_t)1);
                            goto gm_lb29;
                        }
gm_lb31:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 46, 36);
                    }
gm_lb29:;
                    uint8_t t357 = gm_l60;
                    if (t357) {
                        gm_t88rcucg1b7uk t358 = gm_l5;
                        void * t359 = gm_l0;
                        void * t360 = gm_l1;
                        gm_t88rcucg1b7uk t361 = gm_l22;
                        gm_tmn7n0n9raou5 t362;
                        GM_ST(uint8_t, (uint8_t *)&t362 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t362 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t362 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)2ULL));
                        void * t363 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t359, t360, t361);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t8jsc4n9vp2ib t364;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t364 + 0), t362);
                        GM_ST(void *, ((uint8_t *)&t364 + 8), t363);
                        void * t365 = gm_l1;
                        gm_tl874t2atnlh3 t366 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t365) + 72));
                        gm_t2utdmquh0c0o t367;
                        memset(&t367, 0, sizeof t367);
                        GM_ST(uint8_t, ((uint8_t *)&t367 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t367 + 8), t364);
                        void * t368 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t358, &t367, t366);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t368;
                        goto gm_fret;
                    }
                    goto gm_lb27;
                }
gm_lb28:;
                {
                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)14ULL));
                    if (!t370) {
                        goto gm_lb32;
                    }
                    gm_t88rcucg1b7uk t371 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l59) + 8) + 4));
                    gm_l23 = t371;
                    void * t372 = gm_l3;
                    gm_t88rcucg1b7uk t373 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l63, t372, GM_CONV(gm_csguankko4lmhd, t373));
                    {
                        {
                            uint8_t t374 = GM_LD(uint8_t, (((uint8_t *)&gm_l63) + 0));
                            uint8_t t375 = (uint8_t)(t374 == ((uint8_t)14ULL));
                            if (!t375) {
                                goto gm_lb34;
                            }
                            gm_l62 = ((uint8_t)0);
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            gm_l62 = ((uint8_t)1);
                            goto gm_lb33;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 49, 34);
                    }
gm_lb33:;
                    uint8_t t376 = gm_l62;
                    if (t376) {
                        gm_t88rcucg1b7uk t377 = gm_l5;
                        void * t378 = gm_l0;
                        void * t379 = gm_l1;
                        gm_t88rcucg1b7uk t380 = gm_l23;
                        gm_tmn7n0n9raou5 t381;
                        GM_ST(uint8_t, (uint8_t *)&t381 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t381 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t381 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t381 + 0), ((uint8_t)3ULL));
                        void * t382 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t378, t379, t380);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t8jsc4n9vp2ib t383;
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t383 + 0), t381);
                        GM_ST(void *, ((uint8_t *)&t383 + 8), t382);
                        void * t384 = gm_l1;
                        gm_tl874t2atnlh3 t385 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t384) + 72));
                        gm_t2utdmquh0c0o t386;
                        memset(&t386, 0, sizeof t386);
                        GM_ST(uint8_t, ((uint8_t *)&t386 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t386 + 8), t383);
                        void * t387 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t377, &t386, t385);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t387;
                        goto gm_fret;
                    }
                    goto gm_lb27;
                }
gm_lb32:;
                {
                    goto gm_lb27;
                }
gm_lb36:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 45, 9);
            }
gm_lb27:;
            void * t388 = gm_l0;
            void * t389 = (void *)(((uint8_t *)t388) + 440);
            void * t390 = gm_l3;
            gm_t88rcucg1b7uk t391 = gm_l4;
            gm_t88rcucg1b7uk t392 = gm_l5;
            gm_t9qkh0rsooc8d t393 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t389, t390, t391, t392);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l65 = t393;
            {
                {
                    uint8_t t394 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                    if (t394) {
                        goto gm_lb38;
                    }
                    gm_l64 = ((uint8_t)1);
                    goto gm_lb37;
                }
gm_lb38:;
                {
                    gm_l64 = ((uint8_t)0);
                    goto gm_lb37;
                }
gm_lb39:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 54, 12);
            }
gm_lb37:;
            uint8_t t395 = gm_l64;
            if (t395) {
                void * t396 = gm_l0;
                void * t397 = (void *)(((uint8_t *)t396) + 440);
                void * t398 = gm_l0;
                void * t399 = GM_LD(void *, (((uint8_t *)t398) + 384));
                gm_t88rcucg1b7uk t400 = gm_l4;
                gm_t88rcucg1b7uk t401 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t397, t399, t400);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t401;
                void * t402 = gm_l0;
                void * t403 = (void *)(((uint8_t *)t402) + 440);
                void * t404 = gm_l0;
                void * t405 = GM_LD(void *, (((uint8_t *)t404) + 384));
                gm_t88rcucg1b7uk t406 = gm_l5;
                gm_t88rcucg1b7uk t407 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t403, t405, t406);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l25 = t407;
                void * t408 = gm_l0;
                void * t409 = gm_l1;
                gm_tl874t2atnlh3 t410 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t409) + 72));
                void * t411 = gm_l0;
                gm_t88rcucg1b7uk t412 = gm_l25;
                gm_b16_8 t413 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t411, t412);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t414 = gm_l0;
                gm_t88rcucg1b7uk t415 = gm_l24;
                gm_b16_8 t416 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t414, t415);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t417;
                GM_ST(gm_b16_8, ((uint8_t *)&t417 + 0), t413);
                GM_ST(gm_b16_8, ((uint8_t *)&t417 + 16), t416);
                gm_b16_8 t418 = gm_f_format_ns6dben_sso7d0d((void *)NULL, cx, NULL, &t417);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t419 = GM_LD(gm_b16_8, ((uint8_t *)&t418));
                gm_b0_1 t420 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t408, t410, t419);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t421 = gm_l1;
            F.ret = t421;
            goto gm_fret;
        }
    }
    {
        {
            {
                {
                    void * t422 = gm_l3;
                    gm_t88rcucg1b7uk t423 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l66, t422, GM_CONV(gm_csguankko4lmhd, t423));
                }
                uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)&gm_l66) + 0));
                uint8_t t425 = (uint8_t)(t424 == ((uint8_t)15ULL));
                if (!t425) {
                    goto gm_lb41;
                }
                {
                    memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l66) + 8), 48);
                }
                {
                    void * t426 = gm_l3;
                    gm_t88rcucg1b7uk t427 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l67, t426, GM_CONV(gm_csguankko4lmhd, t427));
                }
                {
                    {
                        uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)&gm_l67) + 0));
                        uint8_t t429 = (uint8_t)(t428 == ((uint8_t)16ULL));
                        if (!t429) {
                            goto gm_lb43;
                        }
                        memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l67) + 8), 48);
                        void * t430 = (void *)((uint8_t *)&F.l27);
                        void * t431 = (void *)((uint8_t *)&F.l26);
                        uint8_t t432 = gm_f_same_shape_m0o6aok(t430, t431);
                        if (t432) {
                            uint8_t t433 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 40));
                            if (t433) {
                                void * t434 = gm_l0;
                                void * t435 = gm_l1;
                                gm_tl874t2atnlh3 t436 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t435) + 72));
                                void * t437 = gm_l0;
                                gm_t88rcucg1b7uk t438 = gm_l4;
                                gm_b16_8 t439 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t437, t438);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t440;
                                GM_ST(gm_b16_8, ((uint8_t *)&t440 + 0), t439);
                                gm_b16_8 t441 = gm_f_format_dr0nbiu_sso7d0d((void *)NULL, cx, NULL, t440);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t442 = GM_LD(gm_b16_8, ((uint8_t *)&t441));
                                gm_b0_1 t443 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t434, t436, t442);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t444 = gm_l1;
                                F.ret = t444;
                                goto gm_fret;
                            }
                            gm_b16_8 t445 = GM_LD(gm_b16_8, (((uint8_t *)&F.l27) + 24));
                            gm_l28 = t445;
                            gm_l29 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t446 = gm_l29;
                                    uint64_t t447 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    uint8_t t448 = (t446 < t447);
                                    if (!t448) {
                                        goto gm_lb44;
                                    }
                                    {
                                        void * t449 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t450 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        uint64_t t451 = gm_l29;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l30), (((uint8_t *)t449) + (uintptr_t)t451 * 24), 24);
                                                void * t452 = (void *)(((uint8_t *)&F.l26) + 24);
                                                void * t453 = (void *)((uint8_t *)&gm_l30);
                                                uint8_t t454 = gm_f_set_contains_8v9ep9m(t452, t453);
                                                uint8_t t455 = (uint8_t)!t454;
                                                if (t455) {
                                                    void * t456 = gm_l0;
                                                    void * t457 = (void *)(((uint8_t *)t456) + 64);
                                                    void * t458 = gm_l1;
                                                    gm_tl874t2atnlh3 t459 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t458) + 72));
                                                    gm_tiilmfd16v3fc t460 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l30));
                                                    gm_tj44oivvogvtl t461;
                                                    GM_ST(uint32_t, (uint8_t *)&t461 + 36, 0);
                                                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t461 + 0), t460);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t461 + 24), t459);
                                                    gm_b0_1 t462 = gm_f_push_3onuaru_sso7d0d((void *)NULL, cx, NULL, t457, &t461);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 71, 17);
                                        }
gm_lb47:;
                                    }
gm_lb46:;
                                    uint64_t t463 = gm_l29;
                                    uint64_t t464 = (uint64_t)((uint64_t)t463 + (uint64_t)((uint64_t)1ULL));
                                    gm_l29 = t464;
                                }
                            }
gm_lb44:;
                            gm_t88rcucg1b7uk t465 = gm_l5;
                            void * t466 = gm_l1;
                            gm_tmn7n0n9raou5 t467;
                            GM_ST(uint8_t, (uint8_t *)&t467 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t467 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t467 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t467 + 0), ((uint8_t)12ULL));
                            gm_t8jsc4n9vp2ib t468;
                            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t468 + 0), t467);
                            GM_ST(void *, ((uint8_t *)&t468 + 8), t466);
                            void * t469 = gm_l1;
                            gm_tl874t2atnlh3 t470 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t469) + 72));
                            gm_t2utdmquh0c0o t471;
                            memset(&t471, 0, sizeof t471);
                            GM_ST(uint8_t, ((uint8_t *)&t471 + 0), ((uint8_t)33ULL));
                            GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t471 + 8), t468);
                            void * t472 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t465, &t471, t470);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t472;
                            goto gm_fret;
                        }
                        goto gm_lb42;
                    }
gm_lb43:;
                    {
                        uint8_t t473 = GM_LD(uint8_t, (((uint8_t *)&gm_l67) + 0));
                        uint8_t t474 = (uint8_t)(t473 == ((uint8_t)15ULL));
                        if (!t474) {
                            goto gm_lb49;
                        }
                        memmove(((uint8_t *)&F.l31), (((uint8_t *)&gm_l67) + 8), 48);
                        void * t475 = (void *)((uint8_t *)&F.l31);
                        void * t476 = (void *)((uint8_t *)&F.l26);
                        uint8_t t477 = gm_f_same_shape_m0o6aok(t475, t476);
                        if (t477) {
                            gm_l32 = ((uint8_t)1);
                            gm_b16_8 t478 = GM_LD(gm_b16_8, (((uint8_t *)&F.l31) + 24));
                            gm_l33 = t478;
                            gm_l34 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t479 = gm_l34;
                                    uint64_t t480 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                    uint8_t t481 = (t479 < t480);
                                    if (!t481) {
                                        goto gm_lb50;
                                    }
                                    {
                                        void * t482 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                        uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                        uint64_t t484 = gm_l34;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l35), (((uint8_t *)t482) + (uintptr_t)t484 * 24), 24);
                                                void * t485 = (void *)(((uint8_t *)&F.l26) + 24);
                                                void * t486 = (void *)((uint8_t *)&gm_l35);
                                                uint8_t t487 = gm_f_set_contains_8v9ep9m(t485, t486);
                                                uint8_t t488 = (uint8_t)!t487;
                                                if (t488) {
                                                    gm_l32 = ((uint8_t)0);
                                                }
                                                goto gm_lb53;
                                            }
gm_lb54:;
                                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 78, 17);
                                        }
gm_lb53:;
                                    }
gm_lb52:;
                                    uint64_t t489 = gm_l34;
                                    uint64_t t490 = (uint64_t)((uint64_t)t489 + (uint64_t)((uint64_t)1ULL));
                                    gm_l34 = t490;
                                }
                            }
gm_lb50:;
                            uint8_t t491 = gm_l32;
                            if (t491) {
                                gm_t88rcucg1b7uk t492 = gm_l5;
                                void * t493 = gm_l1;
                                gm_tmn7n0n9raou5 t494;
                                GM_ST(uint8_t, (uint8_t *)&t494 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t494 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t494 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t494 + 0), ((uint8_t)12ULL));
                                gm_t8jsc4n9vp2ib t495;
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t495 + 0), t494);
                                GM_ST(void *, ((uint8_t *)&t495 + 8), t493);
                                void * t496 = gm_l1;
                                gm_tl874t2atnlh3 t497 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t496) + 72));
                                gm_t2utdmquh0c0o t498;
                                memset(&t498, 0, sizeof t498);
                                GM_ST(uint8_t, ((uint8_t *)&t498 + 0), ((uint8_t)33ULL));
                                GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t498 + 8), t495);
                                void * t499 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t492, &t498, t497);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t499;
                                goto gm_fret;
                            }
                        }
                        goto gm_lb42;
                    }
gm_lb49:;
                    {
                        goto gm_lb42;
                    }
gm_lb55:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 65, 9);
                }
gm_lb42:;
                goto gm_lb40;
            }
gm_lb41:;
        }
gm_lb40:;
    }
    {
        void * t500 = gm_l0;
        gm_t88rcucg1b7uk t501 = gm_l4;
        gm_t88rcucg1b7uk t502 = gm_l5;
        gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l68, (void *)NULL, cx, NULL, t500, t501, t502);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t503 = (uint8_t)((((uint8_t *)&gm_l68))[16] != 0);
        if (t503) {
            gm_b16_8 t504 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l68));
            gm_l38 = t504;
        } else {
            {
                {
                    void * t505 = gm_l0;
                    void * t506 = gm_l1;
                    gm_t88rcucg1b7uk t507 = gm_l4;
                    gm_t88rcucg1b7uk t508 = gm_l5;
                    void * t509 = gm_f_special_coercion_pfj57bc_sso7d0d((void *)NULL, cx, NULL, t505, t506, t507, t508);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l69 = t509;
                    uint8_t t510 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l69)) != 0);
                    if (!t510) {
                        goto gm_lb57;
                    }
                    void * t511 = GM_LD(void *, ((uint8_t *)&gm_l69));
                    gm_l36 = t511;
                    void * t512 = gm_l36;
                    F.ret = t512;
                    goto gm_fret;
                }
gm_lb57:;
            }
gm_lb56:;
            {
                void * t513 = gm_l1;
                gm_tl874t2atnlh3 t514 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t513) + 72));
                void * t515 = gm_l0;
                gm_t88rcucg1b7uk t516 = gm_l5;
                gm_b16_8 t517 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t515, t516);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t518 = gm_l0;
                gm_t88rcucg1b7uk t519 = gm_l4;
                gm_b16_8 t520 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t518, t519);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t521;
                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 0), t517);
                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 16), t520);
                gm_b16_8 t522 = gm_f_format_ns6dben_sso7d0d((void *)NULL, cx, NULL, &t521);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t523 = GM_LD(gm_b16_8, ((uint8_t *)&t522));
                gm_t4gut2c9fj1kt t524;
                gm_f_error_s6hn871_sso7d0d((void *)&t524, (void *)NULL, cx, NULL, t514, t523);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l37 = t524;
            }
            void * t525 = gm_l0;
            gm_t88rcucg1b7uk t526 = gm_l5;
            gm_t88rcucg1b7uk t527 = gm_l4;
            uint8_t t528 = gm_f_anonymous_fits_fos7j4v_sso7d0d((void *)NULL, cx, NULL, t525, t526, t527);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t528) {
                void * t529 = (void *)((uint8_t *)&F.l37);
                gm_b16_8 t530;
                GM_ST(void *, (uint8_t *)&t530, (void *)(gm_s8kqvufq85h9e));
                GM_ST(uintptr_t, (uint8_t *)&t530 + 8, (uintptr_t)(76));
                gm_b0_1 t531 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t529, t530);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t532 = gm_l0;
                void * t533 = GM_LD(void *, (((uint8_t *)t532) + 384));
                gm_b0_1 t534 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t533, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l37)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t535 = gm_l1;
            F.ret = t535;
            goto gm_fret;
        }
        gm_b16_8 t536 = gm_l38;
        gm_l38 = t536;
        void * t537 = gm_l1;
        gm_b16_8 t538 = gm_l38;
        gm_b16_8 t539 = GM_LD(gm_b16_8, ((uint8_t *)&t538));
        void * t540 = gm_f_apply_steps_fd8cr97_sso7d0d((void *)NULL, cx, NULL, t537, t539);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t540;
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
extern __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
extern __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void * gm_f_embedded_slice_olca1k4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_embedded_slice_olca1k4 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* src */
    gm_t88rcucg1b7uk gm_l3; /* target */
    void * gm_l4; /* tys */
    void * gm_l5; /* s */
    gm_t88rcucg1b7uk gm_l6; /* st */
    GM_STACK_CHECK(&F, 401u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    void * gm_l12;
    uint8_t gm_l13;
    gm_th2lqbo77pvsc gm_l14;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l4 = t16;
    void * t17 = gm_l4;
    gm_t88rcucg1b7uk t18 = gm_l3;
    gm_f_kind_jcnt4hm((void *)&gm_l9, t17, GM_CONV(gm_csguankko4lmhd, t18));
    {
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)10ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 128, 8);
    }
gm_lb1:;
    uint8_t t21 = gm_l8;
    if (t21) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t22 = gm_l4;
        gm_t88rcucg1b7uk t23 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l11, t22, GM_CONV(gm_csguankko4lmhd, t23));
        {
            {
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)17ULL));
                if (!t25) {
                    goto gm_lb5;
                }
                gm_l10 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb5:;
            {
                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)8ULL));
                if (!t27) {
                    goto gm_lb6;
                }
                gm_l10 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            {
                gm_l10 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 128, 45);
        }
gm_lb4:;
        uint8_t t28 = gm_l10;
        gm_l7 = t28;
    }
    uint8_t t29 = gm_l7;
    if (t29) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t30 = gm_l0;
    void * t31 = gm_l1;
    void * t32 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t32;
    uint8_t t33 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l12)) != 0);
    if (t33) {
        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l12));
        gm_l5 = t34;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t35 = gm_l0;
    void * t36 = (void *)(((uint8_t *)t35) + 440);
    void * t37 = gm_l0;
    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
    void * t39 = gm_l5;
    gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
    gm_t88rcucg1b7uk t41 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t36, t38, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t41;
    {
        {
            gm_t88rcucg1b7uk t42 = gm_l6;
            gm_t88rcucg1b7uk t43 = gm_l3;
            uint8_t t44 = (!gm_eq9m6mvtmgde(((uint8_t *)&t42), ((uint8_t *)&t43)));
            if (!t44) {
                goto gm_lb9;
            }
            void * t45 = gm_l0;
            gm_t88rcucg1b7uk t46 = gm_l6;
            gm_t88rcucg1b7uk t47 = gm_l3;
            gm_f_coercion_steps_ibqvhta((void *)&gm_l14, (void *)NULL, cx, NULL, t45, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                    if (t48) {
                        goto gm_lb11;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 131, 29);
            }
gm_lb10:;
            uint8_t t49 = gm_l13;
            if (!t49) {
                goto gm_lb9;
            }
            F.ret = ((void *)0);
            goto gm_fret;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t50 = gm_l0;
    void * t51 = gm_l5;
    gm_t88rcucg1b7uk t52 = gm_l3;
    void * t53 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t50, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t53;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_embedded_slice_olca1k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_embedded_slice_olca1k4 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* src */
    gm_t88rcucg1b7uk gm_l3; /* target */
    void * gm_l4; /* tys */
    void * gm_l5; /* s */
    gm_t88rcucg1b7uk gm_l6; /* st */
    GM_STACK_CHECK(&F, 401u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    void * gm_l12;
    uint8_t gm_l13;
    gm_th2lqbo77pvsc gm_l14;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l4 = t16;
    void * t17 = gm_l4;
    gm_t88rcucg1b7uk t18 = gm_l3;
    gm_f_kind_jcnt4hm((void *)&gm_l9, t17, GM_CONV(gm_csguankko4lmhd, t18));
    {
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)10ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 128, 8);
    }
gm_lb1:;
    uint8_t t21 = gm_l8;
    if (t21) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t22 = gm_l4;
        gm_t88rcucg1b7uk t23 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l11, t22, GM_CONV(gm_csguankko4lmhd, t23));
        {
            {
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)17ULL));
                if (!t25) {
                    goto gm_lb5;
                }
                gm_l10 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb5:;
            {
                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)8ULL));
                if (!t27) {
                    goto gm_lb6;
                }
                gm_l10 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            {
                gm_l10 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 128, 45);
        }
gm_lb4:;
        uint8_t t28 = gm_l10;
        gm_l7 = t28;
    }
    uint8_t t29 = gm_l7;
    if (t29) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t30 = gm_l0;
    void * t31 = gm_l1;
    void * t32 = gm_f_using_slice_792h6nm_sso7d0d((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t32;
    uint8_t t33 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l12)) != 0);
    if (t33) {
        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l12));
        gm_l5 = t34;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t35 = gm_l0;
    void * t36 = (void *)(((uint8_t *)t35) + 440);
    void * t37 = gm_l0;
    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
    void * t39 = gm_l5;
    gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
    gm_t88rcucg1b7uk t41 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t36, t38, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t41;
    {
        {
            gm_t88rcucg1b7uk t42 = gm_l6;
            gm_t88rcucg1b7uk t43 = gm_l3;
            uint8_t t44 = (!gm_eq9m6mvtmgde(((uint8_t *)&t42), ((uint8_t *)&t43)));
            if (!t44) {
                goto gm_lb9;
            }
            void * t45 = gm_l0;
            gm_t88rcucg1b7uk t46 = gm_l6;
            gm_t88rcucg1b7uk t47 = gm_l3;
            gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t45, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                    if (t48) {
                        goto gm_lb11;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 131, 29);
            }
gm_lb10:;
            uint8_t t49 = gm_l13;
            if (!t49) {
                goto gm_lb9;
            }
            F.ret = ((void *)0);
            goto gm_fret;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t50 = gm_l0;
    void * t51 = gm_l5;
    gm_t88rcucg1b7uk t52 = gm_l3;
    void * t53 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t50, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t53;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_pointer_coercion_a03b7p1(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pointer_coercion_a03b7p1 F;
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    void * gm_l3; /* tys */
    uint8_t gm_l4; /* sc */
    gm_t88rcucg1b7uk gm_l5; /* se */
    uint8_t gm_l6; /* sk */
    uint8_t gm_l7; /* c */
    gm_t88rcucg1b7uk gm_l8; /* p */
    uint8_t gm_l9; /* c */
    gm_t88rcucg1b7uk gm_l10; /* p */
    uint8_t gm_l11; /* c */
    gm_t88rcucg1b7uk gm_l12; /* p */
    uint8_t gm_l15; /* tk */
    uint8_t gm_l16; /* c */
    gm_t88rcucg1b7uk gm_l17; /* p */
    uint8_t gm_l18; /* c */
    gm_t88rcucg1b7uk gm_l19; /* p */
    uint8_t gm_l20; /* c */
    gm_t88rcucg1b7uk gm_l21; /* p */
    gm_closure gm_l22; /* same */
    gm_tkn42u7na3t81 gm_l23; /* array_elem */
    gm_t88rcucg1b7uk gm_l24; /* elem */
    gm_t88rcucg1b7uk gm_l25; /* elem */
    gm_t88rcucg1b7uk gm_l26; /* x */
    GM_STACK_CHECK(&F, 813u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_tlehlk3mrhb8h gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    void * t22 = F.l0;
    void * t23 = (void *)(((uint8_t *)t22) + 8);
    gm_l3 = t23;
    gm_l4 = ((uint8_t)0);
    gm_t88rcucg1b7uk t24 = gm_l1;
    gm_l5 = t24;
    gm_l6 = ((uint8_t)0ULL);
    {
        void * t25 = gm_l3;
        gm_t88rcucg1b7uk t26 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l27, t25, GM_CONV(gm_csguankko4lmhd, t26));
    }
    {
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)8ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
            gm_l7 = t29;
            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 4));
            gm_l8 = t30;
            uint8_t t31 = gm_l7;
            gm_l4 = t31;
            gm_t88rcucg1b7uk t32 = gm_l8;
            gm_l5 = t32;
            gm_l6 = ((uint8_t)0ULL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)9ULL));
            if (!t34) {
                goto gm_lb3;
            }
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
            gm_l9 = t35;
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 4));
            gm_l10 = t36;
            uint8_t t37 = gm_l9;
            gm_l4 = t37;
            gm_t88rcucg1b7uk t38 = gm_l10;
            gm_l5 = t38;
            gm_l6 = ((uint8_t)1ULL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)10ULL));
            if (!t40) {
                goto gm_lb4;
            }
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
            gm_l11 = t41;
            gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 4));
            gm_l12 = t42;
            uint8_t t43 = gm_l11;
            gm_l4 = t43;
            gm_t88rcucg1b7uk t44 = gm_l12;
            gm_l5 = t44;
            gm_l6 = ((uint8_t)2ULL);
            goto gm_lb1;
        }
gm_lb4:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 292, 5);
    }
gm_lb1:;
    {
        void * t45 = gm_l3;
        gm_t88rcucg1b7uk t46 = gm_l2;
        gm_tlehlk3mrhb8h t47;
        gm_f_kind_jcnt4hm((void *)&t47, t45, GM_CONV(gm_csguankko4lmhd, t46));
        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&t47) + 0));
        uint8_t t49 = (uint8_t)((t48 == ((uint8_t)7ULL)));
        gm_tlehlk3mrhb8h t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)7ULL));
        if (t49) {
            uint8_t t51 = gm_l6;
            uint8_t t52 = (!(t51 == ((uint8_t)2ULL)));
            F.ret = t52;
            goto gm_fret;
        }
    }
    F.l13 = ((uint8_t)0);
    gm_t88rcucg1b7uk t53 = gm_l2;
    F.l14 = t53;
    gm_l15 = ((uint8_t)0ULL);
    {
        void * t54 = gm_l3;
        gm_t88rcucg1b7uk t55 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l28, t54, GM_CONV(gm_csguankko4lmhd, t55));
    }
    {
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)8ULL));
            if (!t57) {
                goto gm_lb7;
            }
            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 8));
            gm_l16 = t58;
            gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l28) + 8) + 4));
            gm_l17 = t59;
            uint8_t t60 = gm_l16;
            F.l13 = t60;
            gm_t88rcucg1b7uk t61 = gm_l17;
            F.l14 = t61;
            gm_l15 = ((uint8_t)0ULL);
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)9ULL));
            if (!t63) {
                goto gm_lb8;
            }
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 8));
            gm_l18 = t64;
            gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l28) + 8) + 4));
            gm_l19 = t65;
            uint8_t t66 = gm_l18;
            F.l13 = t66;
            gm_t88rcucg1b7uk t67 = gm_l19;
            F.l14 = t67;
            gm_l15 = ((uint8_t)1ULL);
            goto gm_lb6;
        }
gm_lb8:;
        {
            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)10ULL));
            if (!t69) {
                goto gm_lb9;
            }
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 8));
            gm_l20 = t70;
            gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l28) + 8) + 4));
            gm_l21 = t71;
            uint8_t t72 = gm_l20;
            F.l13 = t72;
            gm_t88rcucg1b7uk t73 = gm_l21;
            F.l14 = t73;
            gm_l15 = ((uint8_t)2ULL);
            goto gm_lb6;
        }
gm_lb9:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 314, 5);
    }
gm_lb6:;
    {
        {
            uint8_t t74 = gm_l4;
            if (!t74) {
                goto gm_lb12;
            }
            uint8_t t75 = F.l13;
            uint8_t t76 = (uint8_t)!t75;
            if (!t76) {
                goto gm_lb12;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb12:;
    }
gm_lb11:;
    gm_closure t77 = ((gm_closure){(void *)gm_f_same_2l0gof5, (void *)&F.h, cx});
    gm_l22 = t77;
    uint8_t t78 = gm_l6;
    uint8_t t79 = gm_l15;
    uint8_t t80 = ((t78 == t79));
    if (t80) {
        gm_closure t81 = gm_l22;
        gm_t88rcucg1b7uk t82 = gm_l5;
        gm_closure t83 = t81;
        gm_node *ccx84 = t83.cx;
        void * t85 = t83.code;
        uint8_t t86;
        if (GM_PTR_TAGGED(t85)) {
            t86 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t85))(GM_CONV(gm_csguankko4lmhd, t82));
        } else {
            t86 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t85)(t83.env, ccx84, NULL, t82);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t86;
        goto gm_fret;
    }
    gm_tkn42u7na3t81 t87;
    memset(&t87, 0, sizeof t87);
    gm_l23 = t87;
    {
        void * t88 = gm_l3;
        gm_t88rcucg1b7uk t89 = gm_l5;
        gm_f_kind_jcnt4hm((void *)&gm_l29, t88, GM_CONV(gm_csguankko4lmhd, t89));
    }
    {
        {
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)11ULL));
            if (!t91) {
                goto gm_lb14;
            }
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 8));
            gm_l24 = t92;
            void * t93 = gm_l3;
            gm_t88rcucg1b7uk t94 = gm_l5;
            uint8_t t95 = gm_f_src_array_ok_og10umr(t93, GM_CONV(gm_csguankko4lmhd, t94));
            if (t95) {
                gm_t88rcucg1b7uk t96 = gm_l24;
                gm_tkn42u7na3t81 t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t97 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t97), t96);
                ((uint8_t *)&t97)[4] = 1;
                gm_l23 = t97;
            }
            goto gm_lb13;
        }
gm_lb14:;
        {
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)20ULL));
            if (!t99) {
                goto gm_lb15;
            }
            gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 4));
            gm_l25 = t100;
            gm_t88rcucg1b7uk t101 = gm_l25;
            gm_tkn42u7na3t81 t102;
            GM_ST(uint8_t, (uint8_t *)&t102 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t102 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t102), t101);
            ((uint8_t *)&t102)[4] = 1;
            gm_l23 = t102;
            goto gm_lb13;
        }
gm_lb15:;
        {
            goto gm_lb13;
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 338, 5);
    }
gm_lb13:;
    {
        {
            uint8_t t103 = gm_l6;
            uint8_t t104 = ((t103 == ((uint8_t)0ULL)));
            if (!t104) {
                goto gm_lb18;
            }
            uint8_t t105 = gm_l15;
            uint8_t t106 = ((t105 == ((uint8_t)1ULL)));
            if (!t106) {
                goto gm_lb18;
            }
            gm_closure t107 = gm_l22;
            gm_t88rcucg1b7uk t108 = gm_l5;
            gm_closure t109 = t107;
            gm_node *ccx110 = t109.cx;
            void * t111 = t109.code;
            uint8_t t112;
            if (GM_PTR_TAGGED(t111)) {
                t112 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t111))(GM_CONV(gm_csguankko4lmhd, t108));
            } else {
                t112 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t111)(t109.env, ccx110, NULL, t108);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t112) {
                goto gm_lb18;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb18:;
    }
gm_lb17:;
    {
        {
            uint8_t t113 = gm_l6;
            uint8_t t114 = ((t113 == ((uint8_t)0ULL)));
            if (!t114) {
                goto gm_lb20;
            }
            uint8_t t115 = gm_l15;
            gm_tqs5p4n2tq19v t116;
            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)1ULL));
            GM_ST(uint8_t, ((uint8_t *)&t116 + 1), ((uint8_t)2ULL));
            uint8_t t117 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t116) + 0, ((uint8_t *)&t115))) t117 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t116) + 1, ((uint8_t *)&t115))) t117 = 1;
            uint8_t t118 = (uint8_t)(t117);
            if (!t118) {
                goto gm_lb20;
            }
            uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l23))[4] != 0);
            if (!t119) {
                goto gm_lb20;
            }
            gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l23));
            gm_l26 = t120;
            gm_closure t121 = gm_l22;
            gm_t88rcucg1b7uk t122 = gm_l26;
            gm_closure t123 = t121;
            gm_node *ccx124 = t123.cx;
            void * t125 = t123.code;
            uint8_t t126;
            if (GM_PTR_TAGGED(t125)) {
                t126 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t125))(GM_CONV(gm_csguankko4lmhd, t122));
            } else {
                t126 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t125)(t123.env, ccx124, NULL, t122);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t126;
            goto gm_fret;
        }
gm_lb20:;
    }
gm_lb19:;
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
extern __attribute__((aligned(4))) uint8_t gm_f_same_2l0gof5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) uint8_t gm_f_same_shape_m0o6aok(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_shape_m0o6aok F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    void * t9 = gm_l1;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint8_t t11 = (!(t8 == t10));
    if (t11) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t12 = gm_l0;
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t12) + 16));
        void * t14 = gm_l1;
        gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t14) + 16));
        uint8_t t16 = (!gm_eq9m6mvtmgde(((uint8_t *)&t13), ((uint8_t *)&t15)));
        gm_l5 = t16;
    }
    uint8_t t17 = gm_l5;
    if (t17) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 8));
    gm_l2 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = gm_l2;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l3;
                        gm_l4 = t23;
                        void * t24 = gm_l0;
                        void * t25 = GM_LD(void *, ((uint8_t *)t24));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
                        uint64_t t27 = gm_l4;
                        if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src4vq75vtnd3bq, 359, 12);
                        gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t25) + (uintptr_t)t27 * 4));
                        void * t29 = gm_l1;
                        void * t30 = GM_LD(void *, ((uint8_t *)t29));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t29) + 8));
                        uint64_t t32 = gm_l4;
                        if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_src4vq75vtnd3bq, 359, 31);
                        gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t30) + (uintptr_t)t32 * 4));
                        uint8_t t34 = (!gm_eq9m6mvtmgde(((uint8_t *)&t28), ((uint8_t *)&t33)));
                        if (t34) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 358, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t35 = gm_l3;
            uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t36;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_special_coercion_pfj57bc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_special_coercion_pfj57bc F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* src */
    gm_t88rcucg1b7uk gm_l3; /* target */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* inner */
    void * gm_l6; /* c */
    gm_t88rcucg1b7uk gm_l7; /* p */
    gm_t88rcucg1b7uk gm_l8; /* ok */
    void * gm_l9; /* c */
    gm_t88rcucg1b7uk gm_l10; /* a */
    gm_t88rcucg1b7uk gm_l11; /* b */
    void * gm_l12; /* c */
    GM_STACK_CHECK(&F, 1162u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l13;
    void * gm_l14;
    gm_tlehlk3mrhb8h gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    uint8_t gm_l20;
    gm_tlehlk3mrhb8h gm_l21;
    void * gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    uint8_t gm_l25;
    void * gm_l26;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l4 = t22;
    void * t23 = gm_l4;
    gm_t88rcucg1b7uk t24 = gm_l3;
    gm_f_kind_jcnt4hm((void *)&gm_l13, t23, GM_CONV(gm_csguankko4lmhd, t24));
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 8));
            gm_l5 = t27;
            {
                {
                    void * t28 = gm_l0;
                    void * t29 = gm_l1;
                    gm_t88rcucg1b7uk t30 = gm_l2;
                    gm_t88rcucg1b7uk t31 = gm_l5;
                    void * t32 = gm_f_special_coercion_pfj57bc((void *)NULL, cx, NULL, t28, t29, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t32;
                    uint8_t t33 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                    if (!t33) {
                        goto gm_lb4;
                    }
                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    gm_l6 = t34;
                    gm_t88rcucg1b7uk t35 = gm_l3;
                    void * t36 = gm_l6;
                    gm_tmn7n0n9raou5 t37;
                    GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)2ULL));
                    gm_t8jsc4n9vp2ib t38;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t38 + 0), t37);
                    GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                    void * t39 = gm_l1;
                    gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
                    gm_t2utdmquh0c0o t41;
                    memset(&t41, 0, sizeof t41);
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)33ULL));
                    GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t41 + 8), t38);
                    void * t42 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t35, &t41, t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t42;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_t88rcucg1b7uk t44 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l15, t43, GM_CONV(gm_csguankko4lmhd, t44));
                    }
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)13ULL));
                    if (!t46) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
                    gm_l7 = t47;
                    {
                        void * t48 = gm_l4;
                        gm_t88rcucg1b7uk t49 = gm_l7;
                        gm_f_kind_jcnt4hm((void *)&gm_l19, t48, GM_CONV(gm_csguankko4lmhd, t49));
                    }
                    {
                        {
                            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)8ULL));
                            if (!t51) {
                                goto gm_lb8;
                            }
                            gm_l18 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l18 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 108, 16);
                    }
gm_lb7:;
                    uint8_t t52 = gm_l18;
                    if (t52) {
                        gm_l17 = ((uint8_t)1);
                    } else {
                        void * t53 = gm_l4;
                        gm_t88rcucg1b7uk t54 = gm_l5;
                        gm_f_kind_jcnt4hm((void *)&gm_l21, t53, GM_CONV(gm_csguankko4lmhd, t54));
                        {
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)10ULL));
                                if (!t56) {
                                    goto gm_lb11;
                                }
                                gm_l20 = ((uint8_t)0);
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                gm_l20 = ((uint8_t)1);
                                goto gm_lb10;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 108, 46);
                        }
gm_lb10:;
                        uint8_t t57 = gm_l20;
                        gm_l17 = t57;
                    }
                    uint8_t t58 = gm_l17;
                    if (t58) {
                        gm_l16 = ((uint8_t)1);
                    } else {
                        void * t59 = gm_l0;
                        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
                        gm_t88rcucg1b7uk t61 = gm_l7;
                        gm_t88rcucg1b7uk t62 = gm_l5;
                        uint8_t t63 = gm_f_pointer_coercion_a03b7p1(t60, GM_CONV(gm_csguankko4lmhd, t61), GM_CONV(gm_csguankko4lmhd, t62));
                        uint8_t t64 = (uint8_t)!t63;
                        gm_l16 = t64;
                    }
                    uint8_t t65 = gm_l16;
                    if (t65) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t66 = gm_l0;
                    void * t67 = gm_l1;
                    gm_t88rcucg1b7uk t68 = gm_l3;
                    void * t69 = gm_l1;
                    gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 72));
                    void * t71 = gm_f_convert_part_epnfqq9((void *)NULL, cx, NULL, t66, t67, t68, t70);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t71;
                    goto gm_fret;
                }
gm_lb6:;
                F.ret = ((void *)0);
                goto gm_fret;
            }
gm_lb5:;
        }
gm_lb2:;
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)14ULL));
            if (!t73) {
                goto gm_lb13;
            }
            gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 4));
            gm_l8 = t74;
            void * t75 = gm_l0;
            void * t76 = gm_l1;
            gm_t88rcucg1b7uk t77 = gm_l2;
            gm_t88rcucg1b7uk t78 = gm_l8;
            void * t79 = gm_f_special_coercion_pfj57bc((void *)NULL, cx, NULL, t75, t76, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = t79;
            uint8_t t80 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l22)) != 0);
            if (t80) {
                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l22));
                gm_l9 = t81;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t82 = gm_l3;
            void * t83 = gm_l9;
            gm_tmn7n0n9raou5 t84;
            GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t84 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)3ULL));
            gm_t8jsc4n9vp2ib t85;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t85 + 0), t84);
            GM_ST(void *, ((uint8_t *)&t85 + 8), t83);
            void * t86 = gm_l1;
            gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t86) + 72));
            gm_t2utdmquh0c0o t88;
            memset(&t88, 0, sizeof t88);
            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)33ULL));
            GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t88 + 8), t85);
            void * t89 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t82, &t88, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t89;
            goto gm_fret;
        }
gm_lb13:;
        {
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 103, 5);
    }
gm_lb1:;
    {
        {
            {
                void * t90 = gm_l4;
                gm_t88rcucg1b7uk t91 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l23, t90, GM_CONV(gm_csguankko4lmhd, t91));
            }
            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)11ULL));
            if (!t93) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t94 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 8));
            gm_l10 = t94;
            {
                void * t95 = gm_l4;
                gm_t88rcucg1b7uk t96 = gm_l3;
                gm_f_kind_jcnt4hm((void *)&gm_l24, t95, GM_CONV(gm_csguankko4lmhd, t96));
            }
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)10ULL));
            if (!t98) {
                goto gm_lb16;
            }
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 8));
            uint8_t t100 = ((t99 == ((uint8_t)1)));
            if (!t100) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l24) + 8) + 4));
            gm_l11 = t101;
            void * t102 = gm_l4;
            gm_t88rcucg1b7uk t103 = gm_l2;
            uint8_t t104 = gm_f_is_positional_array_6sufsk8(t102, GM_CONV(gm_csguankko4lmhd, t103));
            if (!t104) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t105 = gm_l10;
            gm_t88rcucg1b7uk t106 = gm_l11;
            uint8_t t107 = (gm_eq9m6mvtmgde(((uint8_t *)&t105), ((uint8_t *)&t106)));
            if (t107) {
                gm_l25 = ((uint8_t)1);
            } else {
                void * t108 = gm_l0;
                void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                gm_t88rcucg1b7uk t110 = gm_l10;
                gm_t88rcucg1b7uk t111 = gm_l11;
                uint8_t t112 = gm_f_adds_const_e6d4bkb(t109, GM_CONV(gm_csguankko4lmhd, t110), GM_CONV(gm_csguankko4lmhd, t111));
                gm_l25 = t112;
            }
            uint8_t t113 = gm_l25;
            if (!t113) {
                goto gm_lb16;
            }
            void * t114 = gm_l0;
            void * t115 = gm_l1;
            gm_t88rcucg1b7uk t116 = gm_l3;
            void * t117 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t114, t115, t116);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t117;
            goto gm_fret;
        }
gm_lb16:;
    }
gm_lb15:;
    {
        {
            void * t118 = gm_l0;
            void * t119 = gm_l1;
            gm_t88rcucg1b7uk t120 = gm_l2;
            gm_t88rcucg1b7uk t121 = gm_l3;
            void * t122 = gm_f_soa_coerce_c57qnm7((void *)NULL, cx, NULL, t118, t119, t120, t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l26 = t122;
            uint8_t t123 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l26)) != 0);
            if (!t123) {
                goto gm_lb18;
            }
            void * t124 = GM_LD(void *, ((uint8_t *)&gm_l26));
            gm_l12 = t124;
            void * t125 = gm_l12;
            F.ret = t125;
            goto gm_fret;
        }
gm_lb18:;
    }
gm_lb17:;
    void * t126 = gm_l0;
    void * t127 = gm_l1;
    gm_t88rcucg1b7uk t128 = gm_l2;
    gm_t88rcucg1b7uk t129 = gm_l3;
    void * t130 = gm_f_embedded_slice_olca1k4((void *)NULL, cx, NULL, t126, t127, t128, t129);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t130;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_special_coercion_pfj57bc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_special_coercion_pfj57bc F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* src */
    gm_t88rcucg1b7uk gm_l3; /* target */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* inner */
    void * gm_l6; /* c */
    gm_t88rcucg1b7uk gm_l7; /* p */
    gm_t88rcucg1b7uk gm_l8; /* ok */
    void * gm_l9; /* c */
    gm_t88rcucg1b7uk gm_l10; /* a */
    gm_t88rcucg1b7uk gm_l11; /* b */
    void * gm_l12; /* c */
    GM_STACK_CHECK(&F, 1162u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l13;
    void * gm_l14;
    gm_tlehlk3mrhb8h gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    uint8_t gm_l20;
    gm_tlehlk3mrhb8h gm_l21;
    void * gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    uint8_t gm_l25;
    void * gm_l26;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l4 = t22;
    void * t23 = gm_l4;
    gm_t88rcucg1b7uk t24 = gm_l3;
    gm_f_kind_jcnt4hm((void *)&gm_l13, t23, GM_CONV(gm_csguankko4lmhd, t24));
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 8));
            gm_l5 = t27;
            {
                {
                    void * t28 = gm_l0;
                    void * t29 = gm_l1;
                    gm_t88rcucg1b7uk t30 = gm_l2;
                    gm_t88rcucg1b7uk t31 = gm_l5;
                    void * t32 = gm_f_special_coercion_pfj57bc_sso7d0d((void *)NULL, cx, NULL, t28, t29, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t32;
                    uint8_t t33 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                    if (!t33) {
                        goto gm_lb4;
                    }
                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    gm_l6 = t34;
                    gm_t88rcucg1b7uk t35 = gm_l3;
                    void * t36 = gm_l6;
                    gm_tmn7n0n9raou5 t37;
                    GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)2ULL));
                    gm_t8jsc4n9vp2ib t38;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t38 + 0), t37);
                    GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                    void * t39 = gm_l1;
                    gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
                    gm_t2utdmquh0c0o t41;
                    memset(&t41, 0, sizeof t41);
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)33ULL));
                    GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t41 + 8), t38);
                    void * t42 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t35, &t41, t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t42;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                {
                    {
                        void * t43 = gm_l4;
                        gm_t88rcucg1b7uk t44 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l15, t43, GM_CONV(gm_csguankko4lmhd, t44));
                    }
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)13ULL));
                    if (!t46) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
                    gm_l7 = t47;
                    {
                        void * t48 = gm_l4;
                        gm_t88rcucg1b7uk t49 = gm_l7;
                        gm_f_kind_jcnt4hm((void *)&gm_l19, t48, GM_CONV(gm_csguankko4lmhd, t49));
                    }
                    {
                        {
                            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)8ULL));
                            if (!t51) {
                                goto gm_lb8;
                            }
                            gm_l18 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l18 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 108, 16);
                    }
gm_lb7:;
                    uint8_t t52 = gm_l18;
                    if (t52) {
                        gm_l17 = ((uint8_t)1);
                    } else {
                        void * t53 = gm_l4;
                        gm_t88rcucg1b7uk t54 = gm_l5;
                        gm_f_kind_jcnt4hm((void *)&gm_l21, t53, GM_CONV(gm_csguankko4lmhd, t54));
                        {
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)10ULL));
                                if (!t56) {
                                    goto gm_lb11;
                                }
                                gm_l20 = ((uint8_t)0);
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                gm_l20 = ((uint8_t)1);
                                goto gm_lb10;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 108, 46);
                        }
gm_lb10:;
                        uint8_t t57 = gm_l20;
                        gm_l17 = t57;
                    }
                    uint8_t t58 = gm_l17;
                    if (t58) {
                        gm_l16 = ((uint8_t)1);
                    } else {
                        void * t59 = gm_l0;
                        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
                        gm_t88rcucg1b7uk t61 = gm_l7;
                        gm_t88rcucg1b7uk t62 = gm_l5;
                        uint8_t t63 = gm_f_pointer_coercion_a03b7p1(t60, GM_CONV(gm_csguankko4lmhd, t61), GM_CONV(gm_csguankko4lmhd, t62));
                        uint8_t t64 = (uint8_t)!t63;
                        gm_l16 = t64;
                    }
                    uint8_t t65 = gm_l16;
                    if (t65) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t66 = gm_l0;
                    void * t67 = gm_l1;
                    gm_t88rcucg1b7uk t68 = gm_l3;
                    void * t69 = gm_l1;
                    gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 72));
                    void * t71 = gm_f_convert_part_epnfqq9_sso7d0d((void *)NULL, cx, NULL, t66, t67, t68, t70);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t71;
                    goto gm_fret;
                }
gm_lb6:;
                F.ret = ((void *)0);
                goto gm_fret;
            }
gm_lb5:;
        }
gm_lb2:;
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)14ULL));
            if (!t73) {
                goto gm_lb13;
            }
            gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 4));
            gm_l8 = t74;
            void * t75 = gm_l0;
            void * t76 = gm_l1;
            gm_t88rcucg1b7uk t77 = gm_l2;
            gm_t88rcucg1b7uk t78 = gm_l8;
            void * t79 = gm_f_special_coercion_pfj57bc_sso7d0d((void *)NULL, cx, NULL, t75, t76, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = t79;
            uint8_t t80 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l22)) != 0);
            if (t80) {
                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l22));
                gm_l9 = t81;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t82 = gm_l3;
            void * t83 = gm_l9;
            gm_tmn7n0n9raou5 t84;
            GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t84 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)3ULL));
            gm_t8jsc4n9vp2ib t85;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t85 + 0), t84);
            GM_ST(void *, ((uint8_t *)&t85 + 8), t83);
            void * t86 = gm_l1;
            gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t86) + 72));
            gm_t2utdmquh0c0o t88;
            memset(&t88, 0, sizeof t88);
            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)33ULL));
            GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t88 + 8), t85);
            void * t89 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t82, &t88, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t89;
            goto gm_fret;
        }
gm_lb13:;
        {
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 103, 5);
    }
gm_lb1:;
    {
        {
            {
                void * t90 = gm_l4;
                gm_t88rcucg1b7uk t91 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l23, t90, GM_CONV(gm_csguankko4lmhd, t91));
            }
            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)11ULL));
            if (!t93) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t94 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 8));
            gm_l10 = t94;
            {
                void * t95 = gm_l4;
                gm_t88rcucg1b7uk t96 = gm_l3;
                gm_f_kind_jcnt4hm((void *)&gm_l24, t95, GM_CONV(gm_csguankko4lmhd, t96));
            }
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)10ULL));
            if (!t98) {
                goto gm_lb16;
            }
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 8));
            uint8_t t100 = ((t99 == ((uint8_t)1)));
            if (!t100) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l24) + 8) + 4));
            gm_l11 = t101;
            void * t102 = gm_l4;
            gm_t88rcucg1b7uk t103 = gm_l2;
            uint8_t t104 = gm_f_is_positional_array_6sufsk8(t102, GM_CONV(gm_csguankko4lmhd, t103));
            if (!t104) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t105 = gm_l10;
            gm_t88rcucg1b7uk t106 = gm_l11;
            uint8_t t107 = (gm_eq9m6mvtmgde(((uint8_t *)&t105), ((uint8_t *)&t106)));
            if (t107) {
                gm_l25 = ((uint8_t)1);
            } else {
                void * t108 = gm_l0;
                void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                gm_t88rcucg1b7uk t110 = gm_l10;
                gm_t88rcucg1b7uk t111 = gm_l11;
                uint8_t t112 = gm_f_adds_const_e6d4bkb(t109, GM_CONV(gm_csguankko4lmhd, t110), GM_CONV(gm_csguankko4lmhd, t111));
                gm_l25 = t112;
            }
            uint8_t t113 = gm_l25;
            if (!t113) {
                goto gm_lb16;
            }
            void * t114 = gm_l0;
            void * t115 = gm_l1;
            gm_t88rcucg1b7uk t116 = gm_l3;
            void * t117 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t114, t115, t116);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t117;
            goto gm_fret;
        }
gm_lb16:;
    }
gm_lb15:;
    {
        {
            void * t118 = gm_l0;
            void * t119 = gm_l1;
            gm_t88rcucg1b7uk t120 = gm_l2;
            gm_t88rcucg1b7uk t121 = gm_l3;
            void * t122 = gm_f_soa_coerce_c57qnm7_sso7d0d((void *)NULL, cx, NULL, t118, t119, t120, t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l26 = t122;
            uint8_t t123 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l26)) != 0);
            if (!t123) {
                goto gm_lb18;
            }
            void * t124 = GM_LD(void *, ((uint8_t *)&gm_l26));
            gm_l12 = t124;
            void * t125 = gm_l12;
            F.ret = t125;
            goto gm_fret;
        }
gm_lb18:;
    }
gm_lb17:;
    void * t126 = gm_l0;
    void * t127 = gm_l1;
    gm_t88rcucg1b7uk t128 = gm_l2;
    gm_t88rcucg1b7uk t129 = gm_l3;
    void * t130 = gm_f_embedded_slice_olca1k4_sso7d0d((void *)NULL, cx, NULL, t126, t127, t128, t129);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t130;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_src_array_ok_og10umr(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_src_array_ok_og10umr F;
    void * gm_l0; /* tys */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tnnjeerolos0a gm_l2; /* kind */
    GM_STACK_CHECK_SHALLOW(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    uint8_t gm_l5;
    {
        {
            void * t7 = gm_l0;
            gm_t88rcucg1b7uk t8 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t7, GM_CONV(gm_csguankko4lmhd, t8));
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)11ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_tnnjeerolos0a t11 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l4) + 8) + 12));
            gm_l2 = t11;
            {
                {
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 352, 5);
            }
gm_lb3:;
            uint8_t t14 = gm_l5;
            gm_l3 = t14;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)1);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t15 = gm_l3;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3) {
    struct gm_fr_steps_for_768gb3b F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    uint8_t gm_l3; /* lift */
    GM_STACK_CHECK(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_6canco6((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t2;
    }
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    uint8_t t6 = gm_l3;
    void * t7 = (void *)((uint8_t *)&F.l4);
    uint8_t t8 = gm_f_steps_into_vts72l5((void *)NULL, cx, NULL, t3, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t9);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
inline __attribute__((aligned(4))) void gm_f_steps_for_768gb3b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3) {
    struct gm_fr_steps_for_768gb3b F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    uint8_t gm_l3; /* lift */
    GM_STACK_CHECK(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_6canco6_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t2;
    }
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    uint8_t t6 = gm_l3;
    void * t7 = (void *)((uint8_t *)&F.l4);
    uint8_t t8 = gm_f_steps_into_vts72l5_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t9);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
__attribute__((aligned(4))) uint8_t gm_f_steps_into_vts72l5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3, void * a4) {
    struct gm_fr_steps_into_vts72l5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    uint8_t gm_l3; /* lift */
    void * gm_l4; /* out */
    gm_tmn7n0n9raou5 gm_l5; /* k */
    void * gm_l6; /* tys */
    gm_t88rcucg1b7uk gm_l7; /* a */
    gm_t88rcucg1b7uk gm_l8; /* b */
    gm_t88rcucg1b7uk gm_l9; /* e */
    gm_t88rcucg1b7uk gm_l10; /* o1 */
    gm_t88rcucg1b7uk gm_l11; /* f */
    gm_t88rcucg1b7uk gm_l12; /* o2 */
    uint32_t gm_l13; /* i */
    gm_t88rcucg1b7uk gm_l14; /* inner */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    GM_STACK_CHECK(&F, 1016u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbgiuvo2j5vcs gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    gm_tvbp5g7fh5fh0 gm_l21;
    uint8_t gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_t88rcucg1b7uk t20 = gm_l1;
    gm_t88rcucg1b7uk t21 = gm_l2;
    uint8_t t22 = (gm_eq9m6mvtmgde(((uint8_t *)&t20), ((uint8_t *)&t21)));
    if (t22) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t23 = gm_l0;
    gm_t88rcucg1b7uk t24 = gm_l1;
    gm_t88rcucg1b7uk t25 = gm_l2;
    uint8_t t26 = gm_f_anonymous_fits_fos7j4v((void *)NULL, cx, NULL, t23, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t26) {
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = gm_l2;
        gm_tmn7n0n9raou5 t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)11ULL));
        gm_tm7p68clol9c3 t30;
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t30 + 0), t29);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t30 + 8), t28);
        gm_b0_1 t31 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t27, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            void * t32 = gm_l0;
            void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
            gm_t88rcucg1b7uk t34 = gm_l1;
            gm_t88rcucg1b7uk t35 = gm_l2;
            gm_tbgiuvo2j5vcs t36 = gm_f_base_coercion_t3tgsf0((void *)NULL, cx, NULL, t33, t34, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t36;
            uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (!t37) {
                goto gm_lb2;
            }
            gm_tmn7n0n9raou5 t38 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&gm_l16));
            gm_l5 = t38;
            void * t39 = gm_l4;
            gm_tmn7n0n9raou5 t40 = gm_l5;
            gm_t88rcucg1b7uk t41 = gm_l2;
            gm_tm7p68clol9c3 t42;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t42 + 0), t40);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42 + 8), t41);
            gm_b0_1 t43 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t39, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t44 = gm_l0;
    void * t45 = GM_LD(void *, (((uint8_t *)t44) + 384));
    void * t46 = (void *)(((uint8_t *)t45) + 8);
    gm_l6 = t46;
    void * t47 = gm_l0;
    gm_t88rcucg1b7uk t48 = gm_l1;
    gm_t88rcucg1b7uk t49 = gm_l2;
    uint8_t t50 = gm_f_embeds_2jpqm45(t47, GM_CONV(gm_csguankko4lmhd, t48), GM_CONV(gm_csguankko4lmhd, t49));
    if (t50) {
        void * t51 = gm_l4;
        gm_t88rcucg1b7uk t52 = gm_l2;
        gm_tmn7n0n9raou5 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)9ULL));
        gm_tm7p68clol9c3 t54;
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t54 + 0), t53);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 8), t52);
        gm_b0_1 t55 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t51, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            {
                void * t56 = gm_l6;
                gm_t88rcucg1b7uk t57 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l17, t56, GM_CONV(gm_csguankko4lmhd, t57));
            }
            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)13ULL));
            if (!t59) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
            gm_l7 = t60;
            {
                void * t61 = gm_l6;
                gm_t88rcucg1b7uk t62 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t61, GM_CONV(gm_csguankko4lmhd, t62));
            }
            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)13ULL));
            if (!t64) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l18) + 8));
            gm_l8 = t65;
            void * t66 = gm_l0;
            gm_t88rcucg1b7uk t67 = gm_l7;
            gm_t88rcucg1b7uk t68 = gm_l8;
            uint8_t t69 = gm_f_embeds_2jpqm45(t66, GM_CONV(gm_csguankko4lmhd, t67), GM_CONV(gm_csguankko4lmhd, t68));
            if (!t69) {
                goto gm_lb4;
            }
            void * t70 = gm_l4;
            gm_t88rcucg1b7uk t71 = gm_l2;
            gm_tmn7n0n9raou5 t72;
            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)14ULL));
            gm_tm7p68clol9c3 t73;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t73 + 0), t72);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t73 + 8), t71);
            gm_b0_1 t74 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t70, t73);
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
            uint8_t t75 = gm_l3;
            if (!t75) {
                goto gm_lb6;
            }
            {
                void * t76 = gm_l6;
                gm_t88rcucg1b7uk t77 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l19, t76, GM_CONV(gm_csguankko4lmhd, t77));
            }
            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
            uint8_t t79 = (uint8_t)(t78 == ((uint8_t)14ULL));
            if (!t79) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l19) + 8));
            gm_l9 = t80;
            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 4));
            gm_l10 = t81;
            {
                void * t82 = gm_l6;
                gm_t88rcucg1b7uk t83 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l20, t82, GM_CONV(gm_csguankko4lmhd, t83));
            }
            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)14ULL));
            if (!t85) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l20) + 8));
            gm_l11 = t86;
            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l20) + 8) + 4));
            gm_l12 = t87;
            gm_t88rcucg1b7uk t88 = gm_l10;
            gm_t88rcucg1b7uk t89 = gm_l12;
            uint8_t t90 = (gm_eq9m6mvtmgde(((uint8_t *)&t88), ((uint8_t *)&t89)));
            if (!t90) {
                goto gm_lb6;
            }
            {
                void * t91 = gm_l0;
                gm_t88rcucg1b7uk t92 = gm_l9;
                gm_t88rcucg1b7uk t93 = gm_l11;
                gm_f_lift_variant_ptko7np((void *)&gm_l21, (void *)NULL, cx, NULL, t91, t92, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)0ULL));
                    if (!t95) {
                        goto gm_lb8;
                    }
                    uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&gm_l21) + 8));
                    gm_l13 = t96;
                    void * t97 = gm_l4;
                    uint32_t t98 = gm_l13;
                    gm_t88rcucg1b7uk t99 = gm_l2;
                    gm_tmn7n0n9raou5 t100;
                    GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t100 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)4ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t100 + 4), t98);
                    gm_tm7p68clol9c3 t101;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t101 + 0), t100);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t101 + 8), t99);
                    gm_b0_1 t102 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t97, t101);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb8:;
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)1ULL));
                    if (!t104) {
                        goto gm_lb9;
                    }
                    void * t105 = gm_l4;
                    gm_t88rcucg1b7uk t106 = gm_l2;
                    gm_tmn7n0n9raou5 t107;
                    GM_ST(uint8_t, (uint8_t *)&t107 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t107 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)6ULL));
                    gm_tm7p68clol9c3 t108;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t108 + 0), t107);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t108 + 8), t106);
                    gm_b0_1 t109 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t105, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb9:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)2ULL));
                    if (!t111) {
                        goto gm_lb10;
                    }
                    void * t112 = gm_l4;
                    gm_t88rcucg1b7uk t113 = gm_l2;
                    gm_tmn7n0n9raou5 t114;
                    GM_ST(uint8_t, (uint8_t *)&t114 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t114 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t114 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)7ULL));
                    gm_tm7p68clol9c3 t115;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t115 + 0), t114);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t115 + 8), t113);
                    gm_b0_1 t116 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t112, t115);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb10:;
                {
                    {
                        {
                            uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                            uint8_t t118 = (uint8_t)(t117 == ((uint8_t)3ULL));
                            if (!t118) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)4ULL));
                            if (!t120) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    goto gm_lb7;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 176, 9);
            }
gm_lb7:;
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t121 = gm_l6;
    gm_t88rcucg1b7uk t122 = gm_l2;
    gm_f_kind_jcnt4hm((void *)&gm_l23, t121, GM_CONV(gm_csguankko4lmhd, t122));
    {
        {
            uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
            uint8_t t124 = (uint8_t)(t123 == ((uint8_t)13ULL));
            if (!t124) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l23) + 8));
            gm_l14 = t125;
            void * t126 = gm_l0;
            gm_t88rcucg1b7uk t127 = gm_l1;
            gm_t88rcucg1b7uk t128 = gm_l14;
            uint8_t t129 = gm_l3;
            void * t130 = gm_l4;
            uint8_t t131 = gm_f_steps_into_vts72l5((void *)NULL, cx, NULL, t126, t127, t128, t129, t130);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t132 = (uint8_t)!t131;
            if (t132) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t133 = gm_l4;
            gm_t88rcucg1b7uk t134 = gm_l2;
            gm_tmn7n0n9raou5 t135;
            GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)2ULL));
            gm_tm7p68clol9c3 t136;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t136 + 0), t135);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t136 + 8), t134);
            gm_b0_1 t137 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t133, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = ((uint8_t)1);
            goto gm_lb15;
        }
gm_lb16:;
        {
            uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)14ULL));
            if (!t139) {
                goto gm_lb17;
            }
            gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 4));
            gm_l15 = t140;
            void * t141 = gm_l0;
            gm_t88rcucg1b7uk t142 = gm_l1;
            gm_t88rcucg1b7uk t143 = gm_l15;
            uint8_t t144 = gm_l3;
            void * t145 = gm_l4;
            uint8_t t146 = gm_f_steps_into_vts72l5((void *)NULL, cx, NULL, t141, t142, t143, t144, t145);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t147 = (uint8_t)!t146;
            if (t147) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t148 = gm_l4;
            gm_t88rcucg1b7uk t149 = gm_l2;
            gm_tmn7n0n9raou5 t150;
            GM_ST(uint8_t, (uint8_t *)&t150 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t150 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t150 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)3ULL));
            gm_tm7p68clol9c3 t151;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t151 + 0), t150);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t151 + 8), t149);
            gm_b0_1 t152 = gm_f_push_f21bjke((void *)NULL, cx, NULL, t148, t151);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = ((uint8_t)1);
            goto gm_lb15;
        }
gm_lb17:;
        {
            gm_l22 = ((uint8_t)0);
            goto gm_lb15;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 192, 5);
    }
gm_lb15:;
    uint8_t t153 = gm_l22;
    F.ret = t153;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_steps_into_vts72l5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3, void * a4) {
    struct gm_fr_steps_into_vts72l5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    uint8_t gm_l3; /* lift */
    void * gm_l4; /* out */
    gm_tmn7n0n9raou5 gm_l5; /* k */
    void * gm_l6; /* tys */
    gm_t88rcucg1b7uk gm_l7; /* a */
    gm_t88rcucg1b7uk gm_l8; /* b */
    gm_t88rcucg1b7uk gm_l9; /* e */
    gm_t88rcucg1b7uk gm_l10; /* o1 */
    gm_t88rcucg1b7uk gm_l11; /* f */
    gm_t88rcucg1b7uk gm_l12; /* o2 */
    uint32_t gm_l13; /* i */
    gm_t88rcucg1b7uk gm_l14; /* inner */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    GM_STACK_CHECK(&F, 1016u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbgiuvo2j5vcs gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    gm_tvbp5g7fh5fh0 gm_l21;
    uint8_t gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_t88rcucg1b7uk t20 = gm_l1;
    gm_t88rcucg1b7uk t21 = gm_l2;
    uint8_t t22 = (gm_eq9m6mvtmgde(((uint8_t *)&t20), ((uint8_t *)&t21)));
    if (t22) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t23 = gm_l0;
    gm_t88rcucg1b7uk t24 = gm_l1;
    gm_t88rcucg1b7uk t25 = gm_l2;
    uint8_t t26 = gm_f_anonymous_fits_fos7j4v_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t26) {
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = gm_l2;
        gm_tmn7n0n9raou5 t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)11ULL));
        gm_tm7p68clol9c3 t30;
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t30 + 0), t29);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t30 + 8), t28);
        gm_b0_1 t31 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t27, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            void * t32 = gm_l0;
            void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
            gm_t88rcucg1b7uk t34 = gm_l1;
            gm_t88rcucg1b7uk t35 = gm_l2;
            gm_tbgiuvo2j5vcs t36 = gm_f_base_coercion_t3tgsf0_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t36;
            uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (!t37) {
                goto gm_lb2;
            }
            gm_tmn7n0n9raou5 t38 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&gm_l16));
            gm_l5 = t38;
            void * t39 = gm_l4;
            gm_tmn7n0n9raou5 t40 = gm_l5;
            gm_t88rcucg1b7uk t41 = gm_l2;
            gm_tm7p68clol9c3 t42;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t42 + 0), t40);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42 + 8), t41);
            gm_b0_1 t43 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t39, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t44 = gm_l0;
    void * t45 = GM_LD(void *, (((uint8_t *)t44) + 384));
    void * t46 = (void *)(((uint8_t *)t45) + 8);
    gm_l6 = t46;
    void * t47 = gm_l0;
    gm_t88rcucg1b7uk t48 = gm_l1;
    gm_t88rcucg1b7uk t49 = gm_l2;
    uint8_t t50 = gm_f_embeds_2jpqm45(t47, GM_CONV(gm_csguankko4lmhd, t48), GM_CONV(gm_csguankko4lmhd, t49));
    if (t50) {
        void * t51 = gm_l4;
        gm_t88rcucg1b7uk t52 = gm_l2;
        gm_tmn7n0n9raou5 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)9ULL));
        gm_tm7p68clol9c3 t54;
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t54 + 0), t53);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 8), t52);
        gm_b0_1 t55 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t51, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            {
                void * t56 = gm_l6;
                gm_t88rcucg1b7uk t57 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l17, t56, GM_CONV(gm_csguankko4lmhd, t57));
            }
            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)13ULL));
            if (!t59) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
            gm_l7 = t60;
            {
                void * t61 = gm_l6;
                gm_t88rcucg1b7uk t62 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t61, GM_CONV(gm_csguankko4lmhd, t62));
            }
            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)13ULL));
            if (!t64) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l18) + 8));
            gm_l8 = t65;
            void * t66 = gm_l0;
            gm_t88rcucg1b7uk t67 = gm_l7;
            gm_t88rcucg1b7uk t68 = gm_l8;
            uint8_t t69 = gm_f_embeds_2jpqm45(t66, GM_CONV(gm_csguankko4lmhd, t67), GM_CONV(gm_csguankko4lmhd, t68));
            if (!t69) {
                goto gm_lb4;
            }
            void * t70 = gm_l4;
            gm_t88rcucg1b7uk t71 = gm_l2;
            gm_tmn7n0n9raou5 t72;
            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)14ULL));
            gm_tm7p68clol9c3 t73;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t73 + 0), t72);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t73 + 8), t71);
            gm_b0_1 t74 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t70, t73);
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
            uint8_t t75 = gm_l3;
            if (!t75) {
                goto gm_lb6;
            }
            {
                void * t76 = gm_l6;
                gm_t88rcucg1b7uk t77 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l19, t76, GM_CONV(gm_csguankko4lmhd, t77));
            }
            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
            uint8_t t79 = (uint8_t)(t78 == ((uint8_t)14ULL));
            if (!t79) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l19) + 8));
            gm_l9 = t80;
            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 4));
            gm_l10 = t81;
            {
                void * t82 = gm_l6;
                gm_t88rcucg1b7uk t83 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l20, t82, GM_CONV(gm_csguankko4lmhd, t83));
            }
            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)14ULL));
            if (!t85) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l20) + 8));
            gm_l11 = t86;
            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l20) + 8) + 4));
            gm_l12 = t87;
            gm_t88rcucg1b7uk t88 = gm_l10;
            gm_t88rcucg1b7uk t89 = gm_l12;
            uint8_t t90 = (gm_eq9m6mvtmgde(((uint8_t *)&t88), ((uint8_t *)&t89)));
            if (!t90) {
                goto gm_lb6;
            }
            {
                void * t91 = gm_l0;
                gm_t88rcucg1b7uk t92 = gm_l9;
                gm_t88rcucg1b7uk t93 = gm_l11;
                gm_f_lift_variant_ptko7np_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t91, t92, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)0ULL));
                    if (!t95) {
                        goto gm_lb8;
                    }
                    uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&gm_l21) + 8));
                    gm_l13 = t96;
                    void * t97 = gm_l4;
                    uint32_t t98 = gm_l13;
                    gm_t88rcucg1b7uk t99 = gm_l2;
                    gm_tmn7n0n9raou5 t100;
                    GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t100 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)4ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t100 + 4), t98);
                    gm_tm7p68clol9c3 t101;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t101 + 0), t100);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t101 + 8), t99);
                    gm_b0_1 t102 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t97, t101);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb8:;
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)1ULL));
                    if (!t104) {
                        goto gm_lb9;
                    }
                    void * t105 = gm_l4;
                    gm_t88rcucg1b7uk t106 = gm_l2;
                    gm_tmn7n0n9raou5 t107;
                    GM_ST(uint8_t, (uint8_t *)&t107 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t107 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)6ULL));
                    gm_tm7p68clol9c3 t108;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t108 + 0), t107);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t108 + 8), t106);
                    gm_b0_1 t109 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t105, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb9:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)2ULL));
                    if (!t111) {
                        goto gm_lb10;
                    }
                    void * t112 = gm_l4;
                    gm_t88rcucg1b7uk t113 = gm_l2;
                    gm_tmn7n0n9raou5 t114;
                    GM_ST(uint8_t, (uint8_t *)&t114 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t114 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t114 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)7ULL));
                    gm_tm7p68clol9c3 t115;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t115 + 0), t114);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t115 + 8), t113);
                    gm_b0_1 t116 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t112, t115);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb10:;
                {
                    {
                        {
                            uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                            uint8_t t118 = (uint8_t)(t117 == ((uint8_t)3ULL));
                            if (!t118) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)4ULL));
                            if (!t120) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    goto gm_lb7;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 176, 9);
            }
gm_lb7:;
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t121 = gm_l6;
    gm_t88rcucg1b7uk t122 = gm_l2;
    gm_f_kind_jcnt4hm((void *)&gm_l23, t121, GM_CONV(gm_csguankko4lmhd, t122));
    {
        {
            uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
            uint8_t t124 = (uint8_t)(t123 == ((uint8_t)13ULL));
            if (!t124) {
                goto gm_lb16;
            }
            gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l23) + 8));
            gm_l14 = t125;
            void * t126 = gm_l0;
            gm_t88rcucg1b7uk t127 = gm_l1;
            gm_t88rcucg1b7uk t128 = gm_l14;
            uint8_t t129 = gm_l3;
            void * t130 = gm_l4;
            uint8_t t131 = gm_f_steps_into_vts72l5_sso7d0d((void *)NULL, cx, NULL, t126, t127, t128, t129, t130);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t132 = (uint8_t)!t131;
            if (t132) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t133 = gm_l4;
            gm_t88rcucg1b7uk t134 = gm_l2;
            gm_tmn7n0n9raou5 t135;
            GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)2ULL));
            gm_tm7p68clol9c3 t136;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t136 + 0), t135);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t136 + 8), t134);
            gm_b0_1 t137 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t133, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = ((uint8_t)1);
            goto gm_lb15;
        }
gm_lb16:;
        {
            uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)14ULL));
            if (!t139) {
                goto gm_lb17;
            }
            gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 4));
            gm_l15 = t140;
            void * t141 = gm_l0;
            gm_t88rcucg1b7uk t142 = gm_l1;
            gm_t88rcucg1b7uk t143 = gm_l15;
            uint8_t t144 = gm_l3;
            void * t145 = gm_l4;
            uint8_t t146 = gm_f_steps_into_vts72l5_sso7d0d((void *)NULL, cx, NULL, t141, t142, t143, t144, t145);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t147 = (uint8_t)!t146;
            if (t147) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t148 = gm_l4;
            gm_t88rcucg1b7uk t149 = gm_l2;
            gm_tmn7n0n9raou5 t150;
            GM_ST(uint8_t, (uint8_t *)&t150 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t150 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t150 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)3ULL));
            gm_tm7p68clol9c3 t151;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t151 + 0), t150);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t151 + 8), t149);
            gm_b0_1 t152 = gm_f_push_f21bjke_sso7d0d((void *)NULL, cx, NULL, t148, t151);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = ((uint8_t)1);
            goto gm_lb15;
        }
gm_lb17:;
        {
            gm_l22 = ((uint8_t)0);
            goto gm_lb15;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_src4vq75vtnd3bq, 192, 5);
    }
gm_lb15:;
    uint8_t t153 = gm_l22;
    F.ret = t153;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
