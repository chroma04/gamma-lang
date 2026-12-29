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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; } gm_c0a4m567j25_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; } gm_c8ntip3shof_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_18_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_6_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; } gm_cm4o0v9krma_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_co3qlejdntu_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cs1qbc2gaqs_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cspi4h2fe0a_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k26p847k17m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k34o23bl42n_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5rm70gp9jr_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8glesu0pto_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kaccbhbr9ol_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kblm6k564a2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kckpb326dr0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keakm6odqpg_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keke3jj5lkk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keqtgq6n8eh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keser1i5vu8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjgdq60emec_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjte1ilffc5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kllr28pao08_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klqsv7u6rqp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmmn75ejd23_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ko3v5jkp662_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ko9lbnen6i8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kppp34m7rvg_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktoo190v9ml_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv7icn5m5pj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvp19rp87le_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
gm_t3mf58gv9kf3n gm_dt3t1u951rul_sso7d0d_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_sso7d0d_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_t3mf58gv9kf3n gm_dtjacf2443bu_seekqe9_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtjacf2443bu_seekqe9_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_2qklp10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_gc90qnl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_i0nupsh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jekuls6(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern const uint8_t gm_c01islu35ha[7] __attribute__((aligned(1)));
extern const gm_c0a4m567j25_t gm_c0a4m567j25[1] __attribute__((aligned(8)));
extern const uint8_t gm_c0do3l8akum[8] __attribute__((aligned(1)));
extern const uint8_t gm_c0on8osiuo6[5] __attribute__((aligned(1)));
extern const uint8_t gm_c10ffsrgt1k[5] __attribute__((aligned(1)));
extern const uint8_t gm_c15t4vjjvd3[9] __attribute__((aligned(1)));
extern const uint8_t gm_c19iqgl1kki[8] __attribute__((aligned(1)));
extern const uint8_t gm_c1fmjj3efs7[6] __attribute__((aligned(1)));
extern const uint8_t gm_c207mmjanh9[7] __attribute__((aligned(1)));
extern const uint8_t gm_c28e6r6fc17[3] __attribute__((aligned(1)));
extern const uint8_t gm_c2im5cngga6[7] __attribute__((aligned(1)));
extern const uint8_t gm_c2keo1qaake[2] __attribute__((aligned(1)));
extern const uint8_t gm_c36i5rc178k[4] __attribute__((aligned(1)));
extern const uint8_t gm_c3ifu0an6s3[110] __attribute__((aligned(1)));
extern const uint8_t gm_c3ph1hic9nf[16] __attribute__((aligned(16)));
extern const uint8_t gm_c3s7gu0b8rg[3] __attribute__((aligned(1)));
extern const uint8_t gm_c40fejj7lfq[17] __attribute__((aligned(1)));
extern const uint8_t gm_c4b4noc2csc[8] __attribute__((aligned(1)));
extern const uint8_t gm_c4h83dtiv0q[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4nhqjvavdg[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4oqdlpr0fi[17] __attribute__((aligned(1)));
extern const uint8_t gm_c4p7ihe8hno[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5412p6ojr1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c54rrtrba0i[10] __attribute__((aligned(1)));
extern const uint8_t gm_c55v2d26o12[7] __attribute__((aligned(1)));
extern const uint8_t gm_c56c7p6ctjo[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5ehgcl5vds[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5hur80rrks[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5j2v3315hp[4] __attribute__((aligned(1)));
extern const uint8_t gm_c5j5af0nq8n[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5jeaalp5hf[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6ej0m90bf0[5] __attribute__((aligned(1)));
extern const uint8_t gm_c6j8kar54p4[2] __attribute__((aligned(1)));
extern const uint8_t gm_c6lbmr3n42d[16] __attribute__((aligned(1)));
extern const uint8_t gm_c6qigh0sfdu[20] __attribute__((aligned(1)));
extern const uint8_t gm_c73nfhljl7i[11] __attribute__((aligned(1)));
extern const uint8_t gm_c741neqb2fg[3] __attribute__((aligned(1)));
extern const uint8_t gm_c76quc0kh65[9] __attribute__((aligned(1)));
extern const uint8_t gm_c79658jb5vb[3] __attribute__((aligned(1)));
extern const uint8_t gm_c7h71gauv3n[6] __attribute__((aligned(1)));
extern const uint8_t gm_c81sn2k9g0l[6] __attribute__((aligned(1)));
extern const uint8_t gm_c86qumbhp05[41] __attribute__((aligned(1)));
extern const uint8_t gm_c8c9mkfb6kh[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8ga70gtg9s[5] __attribute__((aligned(1)));
extern const uint8_t gm_c8h2j76ib2q[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8mpht5ip9j[4] __attribute__((aligned(1)));
extern const gm_c8ntip3shof_t gm_c8ntip3shof[1] __attribute__((aligned(8)));
extern const uint8_t gm_c8q3ufmgi1g[9] __attribute__((aligned(1)));
extern const uint8_t gm_c96avl5dceo[4] __attribute__((aligned(1)));
extern const uint8_t gm_c9fg76qu23u[11] __attribute__((aligned(1)));
extern const uint8_t gm_c9h924ckf95[4] __attribute__((aligned(1)));
extern const uint8_t gm_c9sava4p9nk[17] __attribute__((aligned(1)));
extern const uint8_t gm_ca35snn50g6[4] __attribute__((aligned(1)));
extern const uint8_t gm_ca4b14njec4[59] __attribute__((aligned(1)));
extern const uint8_t gm_ca5dt7v2sq7[21] __attribute__((aligned(1)));
extern const uint8_t gm_ca9a9qf5uf3[11] __attribute__((aligned(1)));
extern const uint8_t gm_ca9vfdvfijq[6] __attribute__((aligned(1)));
extern const uint8_t gm_cae0i96m55s[79] __attribute__((aligned(1)));
extern const uint8_t gm_cajrm882b9k[83] __attribute__((aligned(1)));
extern const uint8_t gm_cakltu0lsek[21] __attribute__((aligned(1)));
extern const uint8_t gm_car5irddvg4[16] __attribute__((aligned(1)));
extern const uint8_t gm_carh2qrvqe0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cb6kl20ga9m[15] __attribute__((aligned(1)));
extern const uint8_t gm_cb7ihqmtvp8[1] __attribute__((aligned(1)));
extern const uint8_t gm_cba1ogs8rpr[7] __attribute__((aligned(1)));
extern const uint8_t gm_cbi1ka67seh[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbjgoep279q[12] __attribute__((aligned(1)));
extern const uint8_t gm_cbndmmsnkgh[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbra4jcgpgo[10] __attribute__((aligned(1)));
extern const uint8_t gm_cc4r32alel9[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccq673m4u5l[5] __attribute__((aligned(1)));
extern const uint8_t gm_cct8971io60[4] __attribute__((aligned(1)));
extern const uint8_t gm_cd1ptb89qfb[5] __attribute__((aligned(1)));
extern const uint8_t gm_cd4ia57jnps[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd9mm471scg[5] __attribute__((aligned(1)));
extern const uint8_t gm_cddo5hhe5nr[18] __attribute__((aligned(1)));
extern const uint8_t gm_cdlukmnnhk2[5] __attribute__((aligned(1)));
extern const uint8_t gm_cdn7nhdpp7m[4] __attribute__((aligned(1)));
extern const uint8_t gm_cdqdtfshgd4[18] __attribute__((aligned(1)));
extern const uint8_t gm_ce0fdpv8u5n[14] __attribute__((aligned(1)));
extern const uint8_t gm_ce2b5on0vjg[15] __attribute__((aligned(1)));
extern const uint8_t gm_cege1ubo1vc[9] __attribute__((aligned(1)));
extern const uint8_t gm_ceh9f3gl1tg[10] __attribute__((aligned(1)));
extern const uint8_t gm_celck9r0l4s[9] __attribute__((aligned(1)));
extern const uint8_t gm_cenhqa15os4[15] __attribute__((aligned(1)));
extern const uint8_t gm_ceq9kh1e7ck[7] __attribute__((aligned(1)));
extern const uint8_t gm_cerrri6f2lo[14] __attribute__((aligned(1)));
extern const uint8_t gm_cf476595fq7[8] __attribute__((aligned(1)));
extern const uint8_t gm_cf6ql0kffhg[8] __attribute__((aligned(1)));
extern const uint8_t gm_cfegv7iipka[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfn3nbhmpco[42] __attribute__((aligned(1)));
extern const uint8_t gm_cfuj2llrtlq[9] __attribute__((aligned(1)));
extern const uint8_t gm_cg5rorg41qf[12] __attribute__((aligned(1)));
extern const uint8_t gm_cg98lutcd3q[4] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_t gm_cgsmfcq937e[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_18_t gm_cgsmfcq937e_18[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_6_t gm_cgsmfcq937e_6[1] __attribute__((aligned(8)));
extern const uint8_t gm_ch7uchkhoea[14] __attribute__((aligned(1)));
extern const uint8_t gm_ch92utta9bv[1] __attribute__((aligned(1)));
extern const uint8_t gm_cheq46upqe5[15] __attribute__((aligned(1)));
extern const uint8_t gm_chi5e8mqah9[17] __attribute__((aligned(1)));
extern const uint8_t gm_chm7lo6b629[11] __attribute__((aligned(1)));
extern const uint8_t gm_chqeivd79nn[7] __attribute__((aligned(1)));
extern const uint8_t gm_chte96lluql[7] __attribute__((aligned(1)));
extern const uint8_t gm_chu76sl03kb[13] __attribute__((aligned(1)));
extern const uint8_t gm_ci1tl4jubja[3] __attribute__((aligned(1)));
extern const uint8_t gm_ci7nr7ssi4g[5] __attribute__((aligned(1)));
extern const uint8_t gm_ciqn7ufpaql[12] __attribute__((aligned(1)));
extern const uint8_t gm_ciupo3j0aia[6] __attribute__((aligned(1)));
extern const uint8_t gm_cj54a3hnqep[7] __attribute__((aligned(1)));
extern const uint8_t gm_cj95f2ogavl[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj9cron189q[9] __attribute__((aligned(1)));
extern const uint8_t gm_cjcqap7qqvt[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjl4601995t[13] __attribute__((aligned(1)));
extern const uint8_t gm_ck8oimm27cr[3] __attribute__((aligned(1)));
extern const uint8_t gm_ckcutgns62h[10] __attribute__((aligned(1)));
extern const uint8_t gm_cl0m1pk2mpb[12] __attribute__((aligned(1)));
extern const uint8_t gm_clvdmrkpm51[11] __attribute__((aligned(1)));
extern const uint8_t gm_cm0gcp6hd1u[8] __attribute__((aligned(1)));
extern const gm_cm4o0v9krma_t gm_cm4o0v9krma[1] __attribute__((aligned(8)));
extern const uint8_t gm_cn23st18ple[6] __attribute__((aligned(1)));
extern const uint8_t gm_cn66056habu[1] __attribute__((aligned(1)));
extern const uint8_t gm_cnn8fqhpqqe[6] __attribute__((aligned(1)));
extern const uint8_t gm_cnr6mqd3ogi[57] __attribute__((aligned(1)));
extern const uint8_t gm_cnref67dbv2[8] __attribute__((aligned(1)));
extern const gm_co3qlejdntu_t gm_co3qlejdntu[1] __attribute__((aligned(8)));
extern const uint8_t gm_cobl3ovkhve[6] __attribute__((aligned(1)));
extern const uint8_t gm_cogcpohoor8[12] __attribute__((aligned(1)));
extern const uint8_t gm_cotkpas14ei[6] __attribute__((aligned(1)));
extern const uint8_t gm_cplbs650oco[4] __attribute__((aligned(1)));
extern const uint8_t gm_cppl2vlging[5] __attribute__((aligned(1)));
extern const uint8_t gm_cq8smm747r5[2] __attribute__((aligned(1)));
extern const uint8_t gm_cq9thj41luu[4] __attribute__((aligned(1)));
extern const uint8_t gm_cqhm1dum488[44] __attribute__((aligned(1)));
extern const uint8_t gm_cqq41rfnu45[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqut8mgmf1n[17] __attribute__((aligned(1)));
extern const uint8_t gm_cr49p6dqbmc[6] __attribute__((aligned(1)));
extern const uint8_t gm_cr8vi7458l3[5] __attribute__((aligned(1)));
extern const uint8_t gm_crgae5fpah2[20] __attribute__((aligned(1)));
extern const gm_cs1qbc2gaqs_t gm_cs1qbc2gaqs[1] __attribute__((aligned(8)));
extern const uint8_t gm_cs7sucfm4lh[1] __attribute__((aligned(1)));
extern const uint8_t gm_csg6s4f266b[12] __attribute__((aligned(1)));
extern const uint8_t gm_cshp2ninktm[12] __attribute__((aligned(1)));
extern const uint8_t gm_csm27dbgg59[20] __attribute__((aligned(1)));
extern const gm_cspi4h2fe0a_t gm_cspi4h2fe0a[1] __attribute__((aligned(8)));
extern const uint8_t gm_csrii286t1u[5] __attribute__((aligned(1)));
extern const uint8_t gm_ct1qg73uin5[14] __attribute__((aligned(1)));
extern const uint8_t gm_ct2lajqjpjs[3] __attribute__((aligned(1)));
extern const uint8_t gm_ct3on2l7i38[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct6am82hebl[16] __attribute__((aligned(1)));
extern const uint8_t gm_ctds4kc1b5o[1] __attribute__((aligned(1)));
extern const uint8_t gm_ctf8kltriqb[2] __attribute__((aligned(1)));
extern const uint8_t gm_cthranpgifc[17] __attribute__((aligned(1)));
extern const uint8_t gm_ctlupmqng6n[8] __attribute__((aligned(1)));
extern const uint8_t gm_ctnj115r4jp[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctt06pmhrej[12] __attribute__((aligned(1)));
extern const uint8_t gm_cttkical913[11] __attribute__((aligned(1)));
extern const uint8_t gm_ctvsbqjhdl3[12] __attribute__((aligned(4)));
extern const uint8_t gm_cu9rb0mk96g[6] __attribute__((aligned(1)));
extern const uint8_t gm_cuai2u7ortc[19] __attribute__((aligned(1)));
extern const uint8_t gm_cul3e2cnjhd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cuv6p68plgi[7] __attribute__((aligned(1)));
extern const uint8_t gm_cv6gvib231r[6] __attribute__((aligned(1)));
extern const uint8_t gm_cvkpbequ0oq[8] __attribute__((aligned(1)));
extern const uint8_t gm_cvstm8ou34t[1] __attribute__((aligned(1)));
extern void *const gm_hd3t1u951rul_sso7d0d[];
extern void *const gm_hdjacf2443bu_seekqe9[];
extern void *const gm_hl9bmn1epi5r[];
extern void *const gm_hlkcc842gn0p[];
extern void *const gm_hllmhv56ppkl_sso7d0d[];
extern void *const gm_hlsh56m100b0[];
extern const gm_k26p847k17m_t gm_k26p847k17m[1] __attribute__((aligned(8)));
extern const gm_k34o23bl42n_t gm_k34o23bl42n[1] __attribute__((aligned(8)));
extern const gm_k5rm70gp9jr_t gm_k5rm70gp9jr[1] __attribute__((aligned(8)));
extern const gm_k8glesu0pto_t gm_k8glesu0pto[1] __attribute__((aligned(8)));
extern const gm_kaccbhbr9ol_t gm_kaccbhbr9ol[1] __attribute__((aligned(8)));
extern const gm_kblm6k564a2_t gm_kblm6k564a2[1] __attribute__((aligned(8)));
extern const gm_kckpb326dr0_t gm_kckpb326dr0[1] __attribute__((aligned(8)));
extern const gm_keakm6odqpg_t gm_keakm6odqpg[1] __attribute__((aligned(8)));
extern const gm_keke3jj5lkk_t gm_keke3jj5lkk[1] __attribute__((aligned(8)));
extern const gm_keqtgq6n8eh_t gm_keqtgq6n8eh[1] __attribute__((aligned(8)));
extern const gm_keser1i5vu8_t gm_keser1i5vu8[1] __attribute__((aligned(8)));
extern const gm_kjgdq60emec_t gm_kjgdq60emec[1] __attribute__((aligned(8)));
extern const gm_kjte1ilffc5_t gm_kjte1ilffc5[1] __attribute__((aligned(8)));
extern const gm_kllr28pao08_t gm_kllr28pao08[1] __attribute__((aligned(8)));
extern const gm_klqsv7u6rqp_t gm_klqsv7u6rqp[1] __attribute__((aligned(8)));
extern const gm_kmmn75ejd23_t gm_kmmn75ejd23[1] __attribute__((aligned(8)));
extern const gm_ko3v5jkp662_t gm_ko3v5jkp662[1] __attribute__((aligned(8)));
extern const gm_ko9lbnen6i8_t gm_ko9lbnen6i8[1] __attribute__((aligned(8)));
extern const gm_kppp34m7rvg_t gm_kppp34m7rvg[1] __attribute__((aligned(8)));
extern const gm_ktoo190v9ml_t gm_ktoo190v9ml[1] __attribute__((aligned(8)));
extern const gm_kv7icn5m5pj_t gm_kv7icn5m5pj[1] __attribute__((aligned(8)));
extern const gm_kvp19rp87le_t gm_kvp19rp87le[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0021gvebcdc4[9];
extern const uint8_t gm_s00989rdgst9u[20];
extern const uint8_t gm_s00gjhnalb1qv[36];
extern const uint8_t gm_s018g1qkt4p93[9];
extern const uint8_t gm_s01mi6tf86obv[13];
extern const uint8_t gm_s01rvc889j6uu[32];
extern const uint8_t gm_s024ihiaifr93[15];
extern const uint8_t gm_s02uuedsru1qu[9];
extern const uint8_t gm_s03pmf867dcsr[2];
extern const uint8_t gm_s043ej0uvku19[66];
extern const uint8_t gm_s0553bqciki4r[17];
extern const uint8_t gm_s05qp4ie7rju8[84];
extern const uint8_t gm_s06sbklusedgl[5];
extern const uint8_t gm_s08ekjvgo9fro[101];
extern const uint8_t gm_s09jc0n36v9gm[97];
extern const uint8_t gm_s09tkid4cqjmm[62];
extern const uint8_t gm_s0b795193rvs2[7];
extern const uint8_t gm_s0etnbnk4miq5[5];
extern const uint8_t gm_s0gu0jo9fq1ca[11];
extern const uint8_t gm_s0jm0vg43i745[11];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0njd7khs134c[31];
extern const uint8_t gm_s0nkgagpnq9jc[58];
extern const uint8_t gm_s0u0p8jkqpsv1[8];
extern const uint8_t gm_s0u47ivcj4oar[8];
extern const uint8_t gm_s0ucactj6hj0a[4];
extern const uint8_t gm_s0uf57646drba[14];
extern const uint8_t gm_s167ok8osvuve[11];
extern const uint8_t gm_s16dlpkbbl1iu[10];
extern const uint8_t gm_s16mf4cvajh59[13];
extern const uint8_t gm_s17l5kif0frp2[19];
extern const uint8_t gm_s18e8dmribdb3[7];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1cqejvllajb6[3];
extern const uint8_t gm_s1dbslfck7laf[3];
extern const uint8_t gm_s1fjspgm800ug[7];
extern const uint8_t gm_s1gb15eqml6up[25];
extern const uint8_t gm_s1gd0gkbe5tu9[55];
extern const uint8_t gm_s1hud20mvj11b[37];
extern const uint8_t gm_s1i7slukookmu[12];
extern const uint8_t gm_s1ie3s345dm40[27];
extern const uint8_t gm_s1jbdr25pcb3i[14];
extern const uint8_t gm_s1k3lfare8sei[4];
extern const uint8_t gm_s1livc5021kui[9];
extern const uint8_t gm_s1llcn0p4qesk[20];
extern const uint8_t gm_s1nt8u0pgo6vn[17];
extern const uint8_t gm_s1pandl18hjn0[61];
extern const uint8_t gm_s1r58jmps9mcc[7];
extern const uint8_t gm_s1sspofc2u3bb[37];
extern const uint8_t gm_s1suv7j29n0ea[21];
extern const uint8_t gm_s1ti14uv3rrcf[65];
extern const uint8_t gm_s1tqe3mtj6vb1[8];
extern const uint8_t gm_s1vidbqnhgsdd[31];
extern const uint8_t gm_s1vtc1o6iel66[2];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s209nrdd09rdp[4];
extern const uint8_t gm_s20ub1e2774km[42];
extern const uint8_t gm_s234c3ipgrtdk[23];
extern const uint8_t gm_s23nh5dll9e7l[14];
extern const uint8_t gm_s23qsffuqlc1v[25];
extern const uint8_t gm_s25euhn4i5qkh[72];
extern const uint8_t gm_s25jkl4c6n8uo[4];
extern const uint8_t gm_s26o5frgr2hds[7];
extern const uint8_t gm_s276s8986o4r3[23];
extern const uint8_t gm_s2bomb7n83hrh[14];
extern const uint8_t gm_s2bp59r6c3pt6[23];
extern const uint8_t gm_s2buj1uhvd9a3[12];
extern const uint8_t gm_s2d2ar24n4if2[6];
extern const uint8_t gm_s2e8f3kbqd64n[34];
extern const uint8_t gm_s2fu5nkek0lrq[7];
extern const uint8_t gm_s2gckjtbn826k[7];
extern const uint8_t gm_s2k10bppjct5i[11];
extern const uint8_t gm_s2k1ajrnodb02[23];
extern const uint8_t gm_s2lvi3hi0vkjl[30];
extern const uint8_t gm_s2ms5ob84todj[49];
extern const uint8_t gm_s2okn0skhqnvu[32];
extern const uint8_t gm_s2p0dacnmvuhi[7];
extern const uint8_t gm_s2q18esn6v4q4[17];
extern const uint8_t gm_s2red66k9r4fi[10];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s30r5bnne7rob[10];
extern const uint8_t gm_s31o876d6qij5[10];
extern const uint8_t gm_s3231a310mran[10];
extern const uint8_t gm_s37fd9b6cijks[4];
extern const uint8_t gm_s3876s0nhcdfo[99];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3abnrqgcebg2[71];
extern const uint8_t gm_s3bgi1rlb5ne1[8];
extern const uint8_t gm_s3ctc5s6dfd88[138];
extern const uint8_t gm_s3dmlbstkrcdn[5];
extern const uint8_t gm_s3e6r026sk2rt[11];
extern const uint8_t gm_s3emon0a31046[81];
extern const uint8_t gm_s3fnen4si025q[27];
extern const uint8_t gm_s3hlvhp72jeiv[12];
extern const uint8_t gm_s3i4u8njbi6bh[5];
extern const uint8_t gm_s3jl3afv8nlvv[4];
extern const uint8_t gm_s3jsp2rrpele3[27];
extern const uint8_t gm_s3loluab89lqt[11];
extern const uint8_t gm_s3mmpurhmitlr[46];
extern const uint8_t gm_s3n5bjpleiarb[7];
extern const uint8_t gm_s3ndmfc1bk22f[23];
extern const uint8_t gm_s3ojik1morrbi[9];
extern const uint8_t gm_s3opc5ivp6e66[4];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3qo1c5fkeqfk[67];
extern const uint8_t gm_s3rkh1oee9ds7[17];
extern const uint8_t gm_s3vn3760p6488[103];
extern const uint8_t gm_s40upcq09aufa[39];
extern const uint8_t gm_s43vlgrackeg9[17];
extern const uint8_t gm_s445l04715lt3[37];
extern const uint8_t gm_s4a6o0t8isvlm[17];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4bf0cndbl9lv[3];
extern const uint8_t gm_s4blsi4bpb05j[24];
extern const uint8_t gm_s4eilu97sooh1[10];
extern const uint8_t gm_s4gdu7v0gur88[11];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4j8rhn4svm30[7];
extern const uint8_t gm_s4kqn01dbredu[28];
extern const uint8_t gm_s4kuq0o3l6f7d[11];
extern const uint8_t gm_s4l676io35g5u[12];
extern const uint8_t gm_s4l8h83nkqqek[20];
extern const uint8_t gm_s4lqerquprpco[20];
extern const uint8_t gm_s4m15r14tbnat[61];
extern const uint8_t gm_s4mij084uljjf[26];
extern const uint8_t gm_s4nl1jq95dg65[111];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4oloc6hggc50[92];
extern const uint8_t gm_s4pk73sg6h8qk[6];
extern const uint8_t gm_s4pv32nkh7r2r[11];
extern const uint8_t gm_s4s2nr1qc94po[17];
extern const uint8_t gm_s4t8kk8uuclvr[27];
extern const uint8_t gm_s504h3n407ncq[15];
extern const uint8_t gm_s50pmptf3idds[2];
extern const uint8_t gm_s52fbscfsv3pa[6];
extern const uint8_t gm_s535pba7rt350[14];
extern const uint8_t gm_s54ap4j24utib[69];
extern const uint8_t gm_s554r118mfcao[34];
extern const uint8_t gm_s55kqbt4f7gau[4];
extern const uint8_t gm_s55ncecttah5f[69];
extern const uint8_t gm_s57l2tgcfr4se[5];
extern const uint8_t gm_s5c0ruf0vg8mu[3];
extern const uint8_t gm_s5e527dkpbusp[5];
extern const uint8_t gm_s5p8g37lm2sjo[15];
extern const uint8_t gm_s5pra70i8o734[14];
extern const uint8_t gm_s5q2tpl7krt8a[9];
extern const uint8_t gm_s5r4hcdoqsklk[53];
extern const uint8_t gm_s5s0ahr8bl55p[12];
extern const uint8_t gm_s5s4ac22q52tj[14];
extern const uint8_t gm_s5s65385he1ib[24];
extern const uint8_t gm_s5samj4lomd3q[3];
extern const uint8_t gm_s5sn19svmh249[14];
extern const uint8_t gm_s5uhm93lpt8jn[11];
extern const uint8_t gm_s616l51cij667[93];
extern const uint8_t gm_s61fo677jojio[6];
extern const uint8_t gm_s626miklr3ggr[34];
extern const uint8_t gm_s64eu4ogr34e2[62];
extern const uint8_t gm_s65abge0a786m[10];
extern const uint8_t gm_s665egn7knigb[34];
extern const uint8_t gm_s66k76ki3e7an[22];
extern const uint8_t gm_s6899ib4u9fpt[24];
extern const uint8_t gm_s68c5jkfvg5dd[86];
extern const uint8_t gm_s69d1mv9hu0dg[42];
extern const uint8_t gm_s6a2c11qu9scr[13];
extern const uint8_t gm_s6alu7163hn95[42];
extern const uint8_t gm_s6bs3s06kr0hi[10];
extern const uint8_t gm_s6dmfj45vc0q0[11];
extern const uint8_t gm_s6g8mt9e5cjjr[11];
extern const uint8_t gm_s6hha9j1e16ru[90];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6jlpgbd8fm4l[90];
extern const uint8_t gm_s6jmmtcldo3oo[6];
extern const uint8_t gm_s6k4mmivia1qn[65];
extern const uint8_t gm_s6mmuahmmssv6[17];
extern const uint8_t gm_s6n2mkqhnsjpk[10];
extern const uint8_t gm_s6nvt2r5tjr5j[16];
extern const uint8_t gm_s6ol9nuggbom0[26];
extern const uint8_t gm_s6s4ngfaj87vv[5];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6ufoan0a9t6u[11];
extern const uint8_t gm_s718drvtpg9kd[49];
extern const uint8_t gm_s73cunn109dv3[36];
extern const uint8_t gm_s73uhqfbphcpe[7];
extern const uint8_t gm_s73vt0nuu7890[28];
extern const uint8_t gm_s77aa5te2lvj3[6];
extern const uint8_t gm_s78l3ok4on4sg[36];
extern const uint8_t gm_s7aoh8j3iph16[51];
extern const uint8_t gm_s7c8ep4trp7bk[7];
extern const uint8_t gm_s7c9tkfjfc169[26];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7d1996rqhrdg[9];
extern const uint8_t gm_s7d4tu5fkkg12[11];
extern const uint8_t gm_s7dkbj8tvt9e3[7];
extern const uint8_t gm_s7g83ihd4jcg1[35];
extern const uint8_t gm_s7hkl5mqa15gm[5];
extern const uint8_t gm_s7jf1bc28tar9[38];
extern const uint8_t gm_s7lb197di7d72[37];
extern const uint8_t gm_s7lotuqr70g57[7];
extern const uint8_t gm_s7ni4ei2275l9[13];
extern const uint8_t gm_s7oshd2r65q05[8];
extern const uint8_t gm_s7p349cm5h5jf[20];
extern const uint8_t gm_s7t515n542evr[123];
extern const uint8_t gm_s7tf2msne28g3[19];
extern const uint8_t gm_s7ttf3rcflp0d[5];
extern const uint8_t gm_s7un5bnoqg548[4];
extern const uint8_t gm_s7veagc48806u[41];
extern const uint8_t gm_s7vt7hgga3uq7[7];
extern const uint8_t gm_s80u5sm4vuf6u[6];
extern const uint8_t gm_s821smstdk4rs[14];
extern const uint8_t gm_s82d2namrcvs3[17];
extern const uint8_t gm_s82i64ms8kog2[94];
extern const uint8_t gm_s84bfepk867cd[18];
extern const uint8_t gm_s84k1uo35omt8[10];
extern const uint8_t gm_s84lh6to0er2m[19];
extern const uint8_t gm_s867gr7sqck87[26];
extern const uint8_t gm_s86js8lt7ibda[48];
extern const uint8_t gm_s88gcihrgf5os[8];
extern const uint8_t gm_s8dujv4dnroq0[24];
extern const uint8_t gm_s8eg138piktj1[12];
extern const uint8_t gm_s8j8keh1qgf0a[7];
extern const uint8_t gm_s8lp1qs73nh4k[17];
extern const uint8_t gm_s8oq9c4aac3sc[52];
extern const uint8_t gm_s8pst1ovjhtbk[71];
extern const uint8_t gm_s8qlfis58bl8p[19];
extern const uint8_t gm_s8smqaa2ks5mb[9];
extern const uint8_t gm_s8tcfoh4csv95[21];
extern const uint8_t gm_s8tkcvj979r0i[12];
extern const uint8_t gm_s8tkvhpqkq5en[8];
extern const uint8_t gm_s9236sqnmc8uc[9];
extern const uint8_t gm_s93p2i934ld6p[5];
extern const uint8_t gm_s959ni36b80a4[4];
extern const uint8_t gm_s966nqk7bt67q[19];
extern const uint8_t gm_s9a8dkouqsfgp[9];
extern const uint8_t gm_s9c60h0qendav[9];
extern const uint8_t gm_s9da4sg04ql4e[60];
extern const uint8_t gm_s9h5rbrpdfo3a[14];
extern const uint8_t gm_s9idfla83gb22[59];
extern const uint8_t gm_s9k88el1tpp2n[11];
extern const uint8_t gm_s9kh4fss59pii[11];
extern const uint8_t gm_s9nl6jkck8c25[8];
extern const uint8_t gm_s9npjns7bnqaj[19];
extern const uint8_t gm_s9o8gb20t6jtp[9];
extern const uint8_t gm_s9oakbeeaoml0[6];
extern const uint8_t gm_s9pdhp63uj9bd[7];
extern const uint8_t gm_s9q38m4ka466q[32];
extern const uint8_t gm_s9r83c0uo3ifr[8];
extern const uint8_t gm_sa15idp716r2q[12];
extern const uint8_t gm_sa2bihdpqfsoi[45];
extern const uint8_t gm_sa3a54ftsvf07[29];
extern const uint8_t gm_sa4nk3mrdf2d0[36];
extern const uint8_t gm_saalafjdd3tnp[9];
extern const uint8_t gm_sacgk36da7umf[74];
extern const uint8_t gm_sacua9qc75rts[7];
extern const uint8_t gm_sader8j76ksps[27];
extern const uint8_t gm_sadot8stl6s4j[36];
extern const uint8_t gm_saefgd8cv1aea[20];
extern const uint8_t gm_safiul2d9a6fl[14];
extern const uint8_t gm_safo5sbr95vnt[7];
extern const uint8_t gm_safocgft4v9qg[22];
extern const uint8_t gm_sagc0kltjb8fc[12];
extern const uint8_t gm_sagfhrncf3ga2[11];
extern const uint8_t gm_sahahh1a40c5c[37];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sak3h3rlsvn4o[10];
extern const uint8_t gm_salbbur153hif[21];
extern const uint8_t gm_sam3pd3469drv[55];
extern const uint8_t gm_samlp70hmirme[3];
extern const uint8_t gm_san3q9ul7snd0[22];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sap058neht0gj[30];
extern const uint8_t gm_sapbk38ibps8q[28];
extern const uint8_t gm_saq0ier99o235[35];
extern const uint8_t gm_saqo50iv9jjmk[9];
extern const uint8_t gm_sart7dgrh11an[14];
extern const uint8_t gm_satil70qt25hp[52];
extern const uint8_t gm_sauf6ibu7mnba[5];
extern const uint8_t gm_savb5oasie77f[37];
extern const uint8_t gm_savi5cfvaqp3a[15];
extern const uint8_t gm_sb0j8pu1hhl5q[52];
extern const uint8_t gm_sb23d14sh050p[29];
extern const uint8_t gm_sb2rimopi40u7[39];
extern const uint8_t gm_sb3efvtufksie[37];
extern const uint8_t gm_sb3rojsgtqj4c[119];
extern const uint8_t gm_sb4hpcnufos1f[12];
extern const uint8_t gm_sb5pfucassrk8[34];
extern const uint8_t gm_sb77prkml0t3e[15];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb7jq1p8shp96[113];
extern const uint8_t gm_sb895t6tk3m9h[6];
extern const uint8_t gm_sb8u3354v0hgd[7];
extern const uint8_t gm_sb9ccvcdlp6nm[25];
extern const uint8_t gm_sba439nre06r4[6];
extern const uint8_t gm_sbbavs945cjhp[32];
extern const uint8_t gm_sbckpj1jsdt28[13];
extern const uint8_t gm_sbdqlrmtee4eo[66];
extern const uint8_t gm_sbe61ep7tock5[5];
extern const uint8_t gm_sbek54n4a6h2o[7];
extern const uint8_t gm_sbfr1qrcvp774[59];
extern const uint8_t gm_sbg96utvan892[34];
extern const uint8_t gm_sbge807fo2bb9[19];
extern const uint8_t gm_sbgq7nu8h4cju[22];
extern const uint8_t gm_sbh3nm117l7ra[35];
extern const uint8_t gm_sbkdguo8k1k9v[19];
extern const uint8_t gm_sbkv73ka66bk5[42];
extern const uint8_t gm_sbljujgfie75l[9];
extern const uint8_t gm_sbm73uc3nf0c8[6];
extern const uint8_t gm_sbp439re5la7l[329];
extern const uint8_t gm_sbqm20163frvc[5];
extern const uint8_t gm_sbsjrunf4id25[12];
extern const uint8_t gm_sbtoph8phkseu[5];
extern const uint8_t gm_sbtq9nj91tefv[10];
extern const uint8_t gm_sbu703qe4navl[5];
extern const uint8_t gm_sc2qutubarto1[24];
extern const uint8_t gm_sc2u7rsavnn5v[47];
extern const uint8_t gm_sc48cegnkinfm[12];
extern const uint8_t gm_sc5chrrrf4ne9[34];
extern const uint8_t gm_sc5r1r2po4512[6];
extern const uint8_t gm_sc6celu0e642t[6];
extern const uint8_t gm_sc6qhprasnd4f[25];
extern const uint8_t gm_sc8v94psr8v3s[21];
extern const uint8_t gm_sc96lqn83172s[53];
extern const uint8_t gm_sc9huk8sdsgbe[10];
extern const uint8_t gm_scaoagismk27j[18];
extern const uint8_t gm_scar79rh7pbib[5];
extern const uint8_t gm_scbkk1tper8o2[54];
extern const uint8_t gm_scdvfuibnc2bu[11];
extern const uint8_t gm_scfi9nfas054l[17];
extern const uint8_t gm_scggk20ev553e[28];
extern const uint8_t gm_schn9bp2k5kqo[47];
extern const uint8_t gm_sci406m9tkvjp[32];
extern const uint8_t gm_sclthecvcggbv[15];
extern const uint8_t gm_scm3afv9qr78v[5];
extern const uint8_t gm_scmp8kk3f4q6t[46];
extern const uint8_t gm_scn17gb24fbic[16];
extern const uint8_t gm_scon24vlgg660[15];
extern const uint8_t gm_scqusp7lgvp02[4];
extern const uint8_t gm_scrt7dkgq6215[10];
extern const uint8_t gm_scs1evojsik8q[4];
extern const uint8_t gm_scv45u0ruf32i[12];
extern const uint8_t gm_scvhv26j3m3dm[18];
extern const uint8_t gm_sd2g8d0vbj98u[7];
extern const uint8_t gm_sd3a1d85elk1a[19];
extern const uint8_t gm_sd5qvckqda7oh[13];
extern const uint8_t gm_sd6j4u6df2sf6[13];
extern const uint8_t gm_sd7hg1lsdu11b[15];
extern const uint8_t gm_sdainihnab59h[10];
extern const uint8_t gm_sdbih7ptecvdq[39];
extern const uint8_t gm_sdc2n4tsqs8nn[4];
extern const uint8_t gm_sddo97gu3reaa[72];
extern const uint8_t gm_sdf319kmi28bu[17];
extern const uint8_t gm_sdfa87va44k3m[24];
extern const uint8_t gm_sdfduguk3l2aa[24];
extern const uint8_t gm_sdhfhk2lh639q[56];
extern const uint8_t gm_sdhlphf1ucpbo[18];
extern const uint8_t gm_sdikuksp636di[12];
extern const uint8_t gm_sdjp1iiokf034[25];
extern const uint8_t gm_sdl557c0gjrbv[10];
extern const uint8_t gm_sdmle2qsm85vh[11];
extern const uint8_t gm_sdom6tll8rgfk[5];
extern const uint8_t gm_sdopt7plujc7n[16];
extern const uint8_t gm_sdru6cvprml58[29];
extern const uint8_t gm_sdtjos7av9cn7[22];
extern const uint8_t gm_sdtv0pa4ahtps[52];
extern const uint8_t gm_sdugj3qbhl84q[5];
extern const uint8_t gm_sdvrfjnpjiquk[20];
extern const uint8_t gm_se08n5d1gngu7[5];
extern const uint8_t gm_se100h2tovcbn[23];
extern const uint8_t gm_se3l2nlomk2pj[9];
extern const uint8_t gm_se5r6p8tqdo82[31];
extern const uint8_t gm_se71q7absh67v[12];
extern const uint8_t gm_se9jjcum4l3k9[32];
extern const uint8_t gm_seakt349s3hl5[8];
extern const uint8_t gm_sebnh3ba276b8[17];
extern const uint8_t gm_sebojpbfjfgaf[3];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_see48nut40kq2[13];
extern const uint8_t gm_sefm4vafv1a3l[3];
extern const uint8_t gm_segii2f2mu6lb[23];
extern const uint8_t gm_seh85cpcgte1u[57];
extern const uint8_t gm_sehat3g6ic3fn[50];
extern const uint8_t gm_sejqabkgvk3eh[12];
extern const uint8_t gm_sel2d9vtaa0ba[19];
extern const uint8_t gm_semhbv8seph85[21];
extern const uint8_t gm_senhrlorjabcl[3];
extern const uint8_t gm_seodvmll3gsjn[4];
extern const uint8_t gm_serklfkp9210u[154];
extern const uint8_t gm_sesj9tqqcsas0[6];
extern const uint8_t gm_setf6r1vff4qq[15];
extern const uint8_t gm_seuimcklr1us2[16];
extern const uint8_t gm_seuvbccnpe8q7[9];
extern const uint8_t gm_sev4jhp8o91jv[35];
extern const uint8_t gm_sevktc6u3mas1[52];
extern const uint8_t gm_sf11q243llaq5[33];
extern const uint8_t gm_sf2hrfao4mi08[29];
extern const uint8_t gm_sf372rql24e3n[17];
extern const uint8_t gm_sf5a0718gous1[4];
extern const uint8_t gm_sf5n57voafb5e[13];
extern const uint8_t gm_sf6chrlv83m77[22];
extern const uint8_t gm_sf90mcj0opih1[8];
extern const uint8_t gm_sfcf416q8m98t[12];
extern const uint8_t gm_sfcjpmkuggqo3[10];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfdkmfgi3fg3s[33];
extern const uint8_t gm_sfg1v6bqcbbav[10];
extern const uint8_t gm_sfid9en449upv[11];
extern const uint8_t gm_sfivm1csbt9ar[29];
extern const uint8_t gm_sfjsmf1lebgp7[14];
extern const uint8_t gm_sfm035nfvvou3[29];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfn640udk6pjn[19];
extern const uint8_t gm_sfn8ui8ts9v5d[10];
extern const uint8_t gm_sfp4ra128ubb3[7];
extern const uint8_t gm_sfplrdppnb8cn[23];
extern const uint8_t gm_sfq37b3iv0k5h[27];
extern const uint8_t gm_sfq4cvip7a72g[7];
extern const uint8_t gm_sfsqcni8p8345[42];
extern const uint8_t gm_sftp5tlacbd12[8];
extern const uint8_t gm_sfuqunhihj7cu[7];
extern const uint8_t gm_sfvci5f269lfp[13];
extern const uint8_t gm_sg0s054jtuc9e[100];
extern const uint8_t gm_sg0tsttb54h9c[85];
extern const uint8_t gm_sg1t2674vj2eg[32];
extern const uint8_t gm_sg21seebcl9q4[8];
extern const uint8_t gm_sg4o528d8qgul[49];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg5o5gf2u71g7[9];
extern const uint8_t gm_sg6k7269e3cfu[34];
extern const uint8_t gm_sg7h8lcattjoq[13];
extern const uint8_t gm_sg9p9tqjtk124[21];
extern const uint8_t gm_sgahfuanpfk2r[60];
extern const uint8_t gm_sgcf9cdlaf08n[6];
extern const uint8_t gm_sgchj7ubg6umm[20];
extern const uint8_t gm_sgdafdv2n5c25[5];
extern const uint8_t gm_sgdqi8a9n3f12[15];
extern const uint8_t gm_sges6pnr4b3t3[19];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sgjkv9t0igi4r[20];
extern const uint8_t gm_sgqejiat83g1e[47];
extern const uint8_t gm_sgqiqbh7crlc5[30];
extern const uint8_t gm_sgr7vbgb5cqmg[29];
extern const uint8_t gm_sgsvgcmirhojs[28];
extern const uint8_t gm_sgujtgfflv5dk[8];
extern const uint8_t gm_sgur19lpnttci[7];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh2urbm3ndjnn[31];
extern const uint8_t gm_sh540objcvln0[25];
extern const uint8_t gm_sh60fnu12bsq9[24];
extern const uint8_t gm_sh6hkhojsmti9[48];
extern const uint8_t gm_sh929ihdsnkrv[27];
extern const uint8_t gm_sh9g09icusqpu[14];
extern const uint8_t gm_sha303gigke52[10];
extern const uint8_t gm_shb3q445ql7i6[25];
extern const uint8_t gm_shbtdicfd8lcc[12];
extern const uint8_t gm_shdaclsij4ptp[6];
extern const uint8_t gm_shecus79pkigk[19];
extern const uint8_t gm_shegcik3mpeut[12];
extern const uint8_t gm_sheqb7b5r1kps[28];
extern const uint8_t gm_shi1bosemf4bj[17];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_shs03k71jk157[19];
extern const uint8_t gm_shs0aou723lfc[25];
extern const uint8_t gm_shslm8su4oio5[127];
extern const uint8_t gm_sht0efblvn5a6[8];
extern const uint8_t gm_shud0j6jb8ucc[37];
extern const uint8_t gm_shvmhnpf30fnm[33];
extern const uint8_t gm_si1kalsj77bue[41];
extern const uint8_t gm_si242242iachm[10];
extern const uint8_t gm_si2ih874n1gou[10];
extern const uint8_t gm_si2irjm45jo31[14];
extern const uint8_t gm_si2ks4lbjbojr[22];
extern const uint8_t gm_si4l87dl4tpkq[8];
extern const uint8_t gm_si5tqjfc8g60q[30];
extern const uint8_t gm_si7spjb0bqq6r[9];
extern const uint8_t gm_si9h59pjqftat[5];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sic6qqim15h1p[15];
extern const uint8_t gm_sictcqjuumcng[63];
extern const uint8_t gm_sidgpvfsv94q1[56];
extern const uint8_t gm_sidlbibo929o4[12];
extern const uint8_t gm_sifqqc9n3eem2[6];
extern const uint8_t gm_sifvl6bvepiob[9];
extern const uint8_t gm_sigoiei37ooh3[24];
extern const uint8_t gm_sihclrdudbhkh[9];
extern const uint8_t gm_sij5o3c83dah7[11];
extern const uint8_t gm_sijeantqk7jl2[11];
extern const uint8_t gm_silmvfe9fr674[8];
extern const uint8_t gm_sim8pu6stc37a[11];
extern const uint8_t gm_simovkrp5fi0r[16];
extern const uint8_t gm_sinogveu00g7m[36];
extern const uint8_t gm_sioam4mlrjuar[52];
extern const uint8_t gm_siq422vplpm2h[54];
extern const uint8_t gm_siqqbpd696p8o[10];
extern const uint8_t gm_sisvmc7d4huip[14];
extern const uint8_t gm_sitmblfjqgruh[9];
extern const uint8_t gm_siv9ut075cfnh[20];
extern const uint8_t gm_sj4nhb5mobdan[37];
extern const uint8_t gm_sj9co2vp4uudk[13];
extern const uint8_t gm_sja1nsq0b10to[16];
extern const uint8_t gm_sjaapc5hanq0p[5];
extern const uint8_t gm_sjb3evoc3bdi3[10];
extern const uint8_t gm_sjbjg6uumhnu1[11];
extern const uint8_t gm_sjbjq95a18dio[44];
extern const uint8_t gm_sjblck9bpb6r8[28];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjct5ructi1l6[26];
extern const uint8_t gm_sje5ju3g50khr[13];
extern const uint8_t gm_sjeopa747clpb[4];
extern const uint8_t gm_sjfdnh735o7f8[5];
extern const uint8_t gm_sjgqjs06244vq[21];
extern const uint8_t gm_sjid6lq0hib0h[3];
extern const uint8_t gm_sjjhin074uttk[10];
extern const uint8_t gm_sjnp95d0sep3k[8];
extern const uint8_t gm_sjolhijlvc0ju[6];
extern const uint8_t gm_sjqjrfqdmp9ao[7];
extern const uint8_t gm_sjsb0lbgdebd6[45];
extern const uint8_t gm_sjsosmp24eqn0[36];
extern const uint8_t gm_sjuj50mlj6mg0[14];
extern const uint8_t gm_sjv2au7jm0m3j[66];
extern const uint8_t gm_sk08jhmtvnjcb[62];
extern const uint8_t gm_sk2oomiuvp44g[6];
extern const uint8_t gm_sk30fte1u6en9[33];
extern const uint8_t gm_sk4i403fuak6l[19];
extern const uint8_t gm_sk5s72mtujop8[5];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_skaimjkudbui9[39];
extern const uint8_t gm_skdgk7g9hikg0[25];
extern const uint8_t gm_skdp6utdhjvjq[27];
extern const uint8_t gm_skem4050p6ec1[13];
extern const uint8_t gm_skes2iuk38v0s[12];
extern const uint8_t gm_skkiv5ia4t4au[39];
extern const uint8_t gm_skkpbu0t25nrh[28];
extern const uint8_t gm_skl8iadfmm1va[44];
extern const uint8_t gm_sklnpt5kca0im[15];
extern const uint8_t gm_skmtrg4599fcv[7];
extern const uint8_t gm_skn9hk67h347k[8];
extern const uint8_t gm_sknsei1oiabnd[13];
extern const uint8_t gm_skpk7m7mpsr06[6];
extern const uint8_t gm_skqas99ada0fa[26];
extern const uint8_t gm_skrht660q9e9a[6];
extern const uint8_t gm_sksprenpp79ih[11];
extern const uint8_t gm_skvfkb36fcm53[9];
extern const uint8_t gm_sl1a3p7pocs82[15];
extern const uint8_t gm_sl23n0qkt3j4u[28];
extern const uint8_t gm_sl39pktlmgtl2[19];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl58ekc3js5bs[30];
extern const uint8_t gm_sl7cl2p91o7b5[55];
extern const uint8_t gm_sl95r5djfj1r0[13];
extern const uint8_t gm_slbfl8l7n523s[7];
extern const uint8_t gm_slf586p66t9db[6];
extern const uint8_t gm_slg8371oger0u[32];
extern const uint8_t gm_slginip33cenb[14];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slhllpfip1vpg[3];
extern const uint8_t gm_slhsp4invn4vh[7];
extern const uint8_t gm_slj3uno8bsqk4[27];
extern const uint8_t gm_slj5ag3l4dtdu[38];
extern const uint8_t gm_slk4m2cppcp75[23];
extern const uint8_t gm_sllgvbfukep8p[24];
extern const uint8_t gm_slnhe1h36jmub[9];
extern const uint8_t gm_slnmdo5kj2aqh[11];
extern const uint8_t gm_slnuijmj5p1vk[19];
extern const uint8_t gm_slov3heeajhqn[12];
extern const uint8_t gm_slqtudd4gk04i[9];
extern const uint8_t gm_sls4i30cdmq9s[26];
extern const uint8_t gm_sltao39ib9870[6];
extern const uint8_t gm_sltejl1fekbag[6];
extern const uint8_t gm_sltjg0sbhbo73[13];
extern const uint8_t gm_slu92ianijdhp[7];
extern const uint8_t gm_sluiboi2c0d5n[58];
extern const uint8_t gm_slurd8qe898d5[10];
extern const uint8_t gm_sm017vofcj044[12];
extern const uint8_t gm_sm26kv3hefp6i[13];
extern const uint8_t gm_sm2tcicavq8d5[8];
extern const uint8_t gm_sm301lrg29j1t[24];
extern const uint8_t gm_sm35km518bh68[52];
extern const uint8_t gm_sm54129hqmnsd[16];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_sm6j3q0d4n2jp[3];
extern const uint8_t gm_sm77ovo2kgv5k[42];
extern const uint8_t gm_sm7s66sg1itc1[4];
extern const uint8_t gm_sm82ddjpduj8m[56];
extern const uint8_t gm_sm8m7jldttgpj[38];
extern const uint8_t gm_sm8si2u0a1u17[5];
extern const uint8_t gm_sm96fpfccvuk8[12];
extern const uint8_t gm_sm9lq3mvrfi15[7];
extern const uint8_t gm_smbjf525bk9a0[20];
extern const uint8_t gm_smdet9tftopqs[14];
extern const uint8_t gm_smedhknhdrf46[11];
extern const uint8_t gm_smfn4746f1kl7[10];
extern const uint8_t gm_smi6k1ff8buo5[32];
extern const uint8_t gm_smjeoupcicact[10];
extern const uint8_t gm_smk08v391jpq1[23];
extern const uint8_t gm_smk9p6gbbjn5j[9];
extern const uint8_t gm_smnfu5n5pum1l[2];
extern const uint8_t gm_smnot3vdfhqsc[6];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smpg2ulm74cim[9];
extern const uint8_t gm_smuveuet82l27[11];
extern const uint8_t gm_sn0css9oci407[53];
extern const uint8_t gm_sn1h4lc2o52pr[43];
extern const uint8_t gm_sn33mpfv42a9v[34];
extern const uint8_t gm_sn4o5fodoh7op[12];
extern const uint8_t gm_sn581p3lbgrjg[9];
extern const uint8_t gm_sn5qnjkjnmu95[23];
extern const uint8_t gm_sna94ju8c8em3[48];
extern const uint8_t gm_snd69jrnj9kdn[42];
extern const uint8_t gm_snekrjln06tfl[14];
extern const uint8_t gm_snh0sl2cdagdn[13];
extern const uint8_t gm_snhmu20ccir10[16];
extern const uint8_t gm_sni0seheggmp0[30];
extern const uint8_t gm_snjdrq8n0vphi[12];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snl36eh5psull[7];
extern const uint8_t gm_snmfr68f92hta[41];
extern const uint8_t gm_snomh93h7tumv[14];
extern const uint8_t gm_snpgki1p28d77[5];
extern const uint8_t gm_snq7nu9102jlh[80];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snset5tb694as[15];
extern const uint8_t gm_sntd8vrhhlrk6[15];
extern const uint8_t gm_sntolo76g17vv[7];
extern const uint8_t gm_snu0769072h68[9];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snvncjka7ph6m[7];
extern const uint8_t gm_so0nauvsb3d69[22];
extern const uint8_t gm_so25i3en68imc[27];
extern const uint8_t gm_so2qoj4e0o0al[6];
extern const uint8_t gm_so4acijgbtr2b[34];
extern const uint8_t gm_so4gnucc3fl4v[7];
extern const uint8_t gm_so4t3hmedbui5[7];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so87vf8a6o4mm[11];
extern const uint8_t gm_so8qnkabacf8o[5];
extern const uint8_t gm_so974fc87d9or[10];
extern const uint8_t gm_soashnodb7lsu[23];
extern const uint8_t gm_socbkiss431o8[18];
extern const uint8_t gm_sodbre2f09jq7[10];
extern const uint8_t gm_sodsqu1iesiv9[3];
extern const uint8_t gm_soe86rcb2s0ic[14];
extern const uint8_t gm_sog6ie61bmisu[7];
extern const uint8_t gm_sog6jhej8688b[10];
extern const uint8_t gm_soiad5r9c65ru[37];
extern const uint8_t gm_soiet16j0e8ar[34];
extern const uint8_t gm_sojc67e7a19h1[6];
extern const uint8_t gm_sokne6old0783[132];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somon4mdq0gpj[24];
extern const uint8_t gm_sor30tetra4nt[5];
extern const uint8_t gm_sosa5l0k6d34c[15];
extern const uint8_t gm_soscrlodichin[67];
extern const uint8_t gm_sosh9m7u579k2[85];
extern const uint8_t gm_sotq953jaddja[58];
extern const uint8_t gm_sovhd8e8hvflr[52];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp1g56u3ibrtp[23];
extern const uint8_t gm_sp20j6iut3lpp[94];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp4518j1p6r9m[19];
extern const uint8_t gm_sp4m2sm1j5k9e[23];
extern const uint8_t gm_spc0s79b28n7m[9];
extern const uint8_t gm_spc8ncjo0q4pi[11];
extern const uint8_t gm_spdkbvjffkg4b[11];
extern const uint8_t gm_spg9vuapom9qd[11];
extern const uint8_t gm_sph7b9vbs2blm[98];
extern const uint8_t gm_sphmte453j9c2[12];
extern const uint8_t gm_sphs0jdirgpuo[108];
extern const uint8_t gm_spicth2mans91[44];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spj65mdvs9ei4[20];
extern const uint8_t gm_spj9rva8kb5ar[3];
extern const uint8_t gm_spj9t9b8lqlpp[8];
extern const uint8_t gm_spkrf9e7cr6h4[7];
extern const uint8_t gm_splvrmi68lqi3[111];
extern const uint8_t gm_spm33surstj1l[8];
extern const uint8_t gm_spmlh93537vbl[26];
extern const uint8_t gm_spn9416h484so[23];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spsh7mv5lihcc[34];
extern const uint8_t gm_spsm6pt8hfeqv[8];
extern const uint8_t gm_spvoahqrh061c[12];
extern const uint8_t gm_sq0r7ud0kv45f[8];
extern const uint8_t gm_sq1rqv8ou3vsv[14];
extern const uint8_t gm_sq2cbiau3hhqs[11];
extern const uint8_t gm_sq2e6tj3vu7de[10];
extern const uint8_t gm_sq44fbs78td4m[33];
extern const uint8_t gm_sq52gnep1cqbp[45];
extern const uint8_t gm_sq6h1gpkivf38[41];
extern const uint8_t gm_sq7ijigadotf8[17];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq9lne9r5j3u2[8];
extern const uint8_t gm_sqaek8776r3c5[9];
extern const uint8_t gm_sqbuqmutur6lc[16];
extern const uint8_t gm_sqc7sit9ajc3t[3];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqdqshat9srld[37];
extern const uint8_t gm_sqerh8lgnvhfj[58];
extern const uint8_t gm_sqf5m57l1ua5d[27];
extern const uint8_t gm_sqf8p2ta2rpeb[13];
extern const uint8_t gm_sqjfo9aus0n4k[13];
extern const uint8_t gm_sql9r2b8fvivt[10];
extern const uint8_t gm_sqm27u3c1i371[16];
extern const uint8_t gm_sqofj6305nq58[8];
extern const uint8_t gm_sqro42saen22n[108];
extern const uint8_t gm_sqrv3igf39742[6];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr29ed60si4re[7];
extern const uint8_t gm_sr3198uucagvn[9];
extern const uint8_t gm_sr3kfc5vno0ft[15];
extern const uint8_t gm_sr3mniof9fusf[12];
extern const uint8_t gm_sr44oukgimglr[23];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr96sotfab94c[58];
extern const char gm_src15q7enpq5e6a[];
extern const char gm_src234c3ipgrtdk[];
extern const char gm_src3k278vcmqgdr[];
extern const char gm_src7h8dni243k2v[];
extern const char gm_src7nt72u848oha[];
extern const char gm_srccvj6up3gbolp[];
extern const char gm_srcge9itd5fie17[];
extern const char gm_srcgr2mvgis129a[];
extern const char gm_srcjjg6ldpifdau[];
extern const char gm_srck9pqpjjfjkmq[];
extern const char gm_srckfibkpt681aa[];
extern const char gm_srckkpbu0t25nrh[];
extern const char gm_srckqas99ada0fa[];
extern const char gm_srcrq1gl2e1lsg5[];
extern const char gm_srcuokv9ad9oqqb[];
extern const uint8_t gm_srdnkonbfvqdq[9];
extern const uint8_t gm_srdq954rpedg3[93];
extern const uint8_t gm_srfcef0kpuv1k[3];
extern const uint8_t gm_srgqm2jeibjrm[16];
extern const uint8_t gm_srlt3o2lbc7u6[10];
extern const uint8_t gm_srnejjd9belbk[18];
extern const uint8_t gm_srni26bloa03c[12];
extern const uint8_t gm_sroarrbdcs4fu[14];
extern const uint8_t gm_srqm47b4oe5lm[72];
extern const uint8_t gm_srrbkhseht8f5[22];
extern const uint8_t gm_srru5vqet7hl3[11];
extern const uint8_t gm_srsbjtfrhs8q1[16];
extern const uint8_t gm_srugm21uf2sb0[9];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_srv8c2gciqkuj[48];
extern const uint8_t gm_ss3tu1f38tkcj[6];
extern const uint8_t gm_ss4337v5p4tj3[5];
extern const uint8_t gm_ss4rn3b9npsij[14];
extern const uint8_t gm_ss6ud7jic81rt[65];
extern const uint8_t gm_ss869lnvmj3m8[6];
extern const uint8_t gm_ssa2crodel6ih[29];
extern const uint8_t gm_ssb145pqiee9d[11];
extern const uint8_t gm_sse2eqafcn21v[16];
extern const uint8_t gm_ssfem6ev3a3jm[40];
extern const uint8_t gm_ssj49pp1637ia[7];
extern const uint8_t gm_ssj52ecs2kns9[73];
extern const uint8_t gm_ssj9o3d4o7kbv[43];
extern const uint8_t gm_ssjmv3618n779[10];
extern const uint8_t gm_ssk4a01soguqj[7];
extern const uint8_t gm_ssk6sk59g0skj[16];
extern const uint8_t gm_sskc9227875lf[9];
extern const uint8_t gm_ssl00t78efcoo[39];
extern const uint8_t gm_ssnnp97m1kei1[8];
extern const uint8_t gm_sso11c17kdal7[35];
extern const uint8_t gm_sspb2rj2e032s[13];
extern const uint8_t gm_ssqbjasrp4m5m[22];
extern const uint8_t gm_ssqciuageol45[23];
extern const uint8_t gm_ssqmgnf1snsdj[8];
extern const uint8_t gm_ssrccrjt0tehb[39];
extern const uint8_t gm_sstmd1b5da98l[25];
extern const uint8_t gm_sstrtuk2b4jdg[10];
extern const uint8_t gm_ssu2vb7lj6d81[21];
extern const uint8_t gm_ssv1lstjje7r5[7];
extern const uint8_t gm_st0lgjd5uosa2[6];
extern const uint8_t gm_st1c10ieohbb4[34];
extern const uint8_t gm_st28rv7m1lueb[9];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st3o1r587rnip[18];
extern const uint8_t gm_st4c97p4hek1p[27];
extern const uint8_t gm_st50ftqrsil3r[46];
extern const uint8_t gm_st52k2850n5r5[5];
extern const uint8_t gm_st547kc8a6rg5[16];
extern const uint8_t gm_st5m8p9gv610i[12];
extern const uint8_t gm_st6hj8v0h80gt[6];
extern const uint8_t gm_st7a1scb61101[16];
extern const uint8_t gm_st7fm661apctp[17];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_st9bd6l6qk9pk[33];
extern const uint8_t gm_stabrbc330nqe[18];
extern const uint8_t gm_stbt78k7uqc0m[24];
extern const uint8_t gm_std91rqsr8j0b[7];
extern const uint8_t gm_ste817enr6egu[95];
extern const uint8_t gm_stg3p1oju1o9b[23];
extern const uint8_t gm_stk8d37tct5rs[5];
extern const uint8_t gm_stla84k0knhb0[12];
extern const uint8_t gm_stm1tprvbfoip[58];
extern const uint8_t gm_stm46orgt9h8k[317];
extern const uint8_t gm_stn1kfabf6qis[13];
extern const uint8_t gm_stou1l3qp844f[10];
extern const uint8_t gm_stq6t1a4hvefn[14];
extern const uint8_t gm_stuutd7nfq21h[3];
extern const uint8_t gm_su2ima1nbr01d[52];
extern const uint8_t gm_su4aje74nkg3o[51];
extern const uint8_t gm_su88ia0hdam4d[66];
extern const uint8_t gm_sua67fvj84bim[18];
extern const uint8_t gm_sub8b9nf0ms2i[104];
extern const uint8_t gm_suc4jg0r7eog6[59];
extern const uint8_t gm_sucfks6hb8bf7[44];
extern const uint8_t gm_suctgno4l10a5[9];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_suff456m9tthn[6];
extern const uint8_t gm_sufk3vqnaden1[3];
extern const uint8_t gm_sukbpodfceoe1[9];
extern const uint8_t gm_sums36kmdot2i[109];
extern const uint8_t gm_sunidvof1bsgr[33];
extern const uint8_t gm_suo1v9f675r0d[5];
extern const uint8_t gm_supi6mhbcvtna[5];
extern const uint8_t gm_surrhqnv1nojd[46];
extern const uint8_t gm_sutrlqsaf6sig[107];
extern const uint8_t gm_suvmqfnqnlfkp[36];
extern const uint8_t gm_sv37ng458lg2i[50];
extern const uint8_t gm_sv48vll3qortv[40];
extern const uint8_t gm_sv4b84licpe8i[42];
extern const uint8_t gm_sv9pqgtbq4f3r[21];
extern const uint8_t gm_svc1hcla4tqfb[6];
extern const uint8_t gm_svegu6hi5aibp[40];
extern const uint8_t gm_svfte0jrv51gc[30];
extern const uint8_t gm_svg1jvtfj7fgp[6];
extern const uint8_t gm_svgoe41piv341[7];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_svi913vrigpr0[107];
extern const uint8_t gm_svj3dp4ur2bph[11];
extern const uint8_t gm_svjffj72141sf[6];
extern const uint8_t gm_svkkls864r4t4[30];
extern const uint8_t gm_svkmjs6p8bhtg[9];
extern const uint8_t gm_svknltl22rlbs[9];
extern const uint8_t gm_svlmpkft79ofi[53];
extern const uint8_t gm_svn5ml3afd65j[18];
extern const uint8_t gm_svn9drpksr8pl[34];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svpi81lkmjsgl[7];
extern const uint8_t gm_svpv64mh7vh8a[5];
extern const uint8_t gm_svq539fg740gg[7];
extern const uint8_t gm_svq6hhfarqhmv[10];
extern const uint8_t gm_svrv9jmovu8v4[20];
extern const uint8_t gm_svuaeu33bfvnq[110];
extern const uint8_t gm_svv9dg17rf923[20];
extern const gm_tmpl gm_tpl01783i1nc2v3;
extern const uint32_t gm_tpl01783i1nc2v3_i[];
extern const gm_tmpl_piece gm_tpl01783i1nc2v3_p[];
extern const gm_spec *const gm_tpl01783i1nc2v3_s[];
extern const gm_tmpl gm_tpl028d8ncdt3eq;
extern const uint32_t gm_tpl028d8ncdt3eq_i[];
extern const gm_tmpl_piece gm_tpl028d8ncdt3eq_p[];
extern const gm_spec *const gm_tpl028d8ncdt3eq_s[];
extern const gm_tmpl_piece gm_tpl04hr2npsr626_p[];
extern const uint32_t gm_tpl09kglfpefe8i_i[];
extern const gm_tmpl_piece gm_tpl0euitr9hdia5_p[];
extern const gm_spec *const gm_tpl0j5bgvjcbn0u_s[];
extern const uint32_t gm_tpl0lbbjeb2vhti_i[];
extern const gm_tmpl_piece gm_tpl0pd502nvjf7a_p[];
extern const gm_tmpl gm_tpl0qlvf3bfgtip;
extern const uint32_t gm_tpl0qlvf3bfgtip_i[];
extern const gm_tmpl_piece gm_tpl0qlvf3bfgtip_p[];
extern const gm_spec *const gm_tpl0qlvf3bfgtip_s[];
extern const gm_spec *const gm_tpl0sb47rg6hcij_s[];
extern const gm_tmpl_piece gm_tpl0u0hke6b77dt_p[];
extern const gm_tmpl gm_tpl11g5872m2bht;
extern const uint32_t gm_tpl11g5872m2bht_i[];
extern const gm_tmpl_piece gm_tpl11g5872m2bht_p[];
extern const gm_spec *const gm_tpl11g5872m2bht_s[];
extern const gm_spec *const gm_tpl149k5asebpko_s[];
extern const gm_tmpl gm_tpl14b6qietv6bm;
extern const uint32_t gm_tpl14b6qietv6bm_i[];
extern const gm_tmpl_piece gm_tpl14b6qietv6bm_p[];
extern const gm_spec *const gm_tpl14b6qietv6bm_s[];
extern const gm_tmpl_piece gm_tpl18roma1gvhpk_p[];
extern const gm_spec *const gm_tpl18roma1gvhpk_s[];
extern const gm_spec *const gm_tpl19m2mv1u5l7n_s[];
extern const uint32_t gm_tpl1b6i0i4ofgst_i[];
extern const gm_tmpl_piece gm_tpl1bh0s5ll1m9j_p[];
extern const gm_tmpl_piece gm_tpl1blafg62e77e_p[];
extern const uint32_t gm_tpl1c171lb88cdd_i[];
extern const gm_tmpl_piece gm_tpl1dleoebfmvhp_p[];
extern const gm_tmpl gm_tpl1esj64hm706h;
extern const uint32_t gm_tpl1esj64hm706h_i[];
extern const gm_tmpl_piece gm_tpl1esj64hm706h_p[];
extern const gm_spec *const gm_tpl1esj64hm706h_s[];
extern const gm_tmpl_piece gm_tpl1f5t4gadpj5n_p[];
extern const gm_spec *const gm_tpl1g1lh0kp24oa_s[];
extern const gm_tmpl gm_tpl1gtefnja08ps;
extern const uint32_t gm_tpl1gtefnja08ps_i[];
extern const gm_tmpl_piece gm_tpl1gtefnja08ps_p[];
extern const gm_spec *const gm_tpl1gtefnja08ps_s[];
extern const uint32_t gm_tpl1iblbr9u646o_i[];
extern const gm_spec *const gm_tpl1irt5kietk82_s[];
extern const gm_tmpl_piece gm_tpl1lj3ah7qeq42_p[];
extern const gm_spec *const gm_tpl1m8i6hjdkujp_s[];
extern const uint32_t gm_tpl1na3pd9egd42_i[];
extern const gm_tmpl_piece gm_tpl1nu6rmh8q2pa_p[];
extern const gm_spec *const gm_tpl1rdf0mm7rjgv_s[];
extern const gm_tmpl_piece gm_tpl1rfj3tqlepqo_p[];
extern const gm_tmpl_piece gm_tpl1rl5q0rqbd7p_p[];
extern const gm_spec *const gm_tpl1u3j3qlmtjj2_s[];
extern const gm_tmpl_piece gm_tpl1vbgcviqausd_p[];
extern const uint32_t gm_tpl20a4acojo21c_i[];
extern const uint32_t gm_tpl23mh8eh9cef6_i[];
extern const gm_tmpl_piece gm_tpl24fci6dm83eo_p[];
extern const gm_tmpl gm_tpl2bm4b6itkmm6;
extern const uint32_t gm_tpl2bm4b6itkmm6_i[];
extern const gm_tmpl_piece gm_tpl2bm4b6itkmm6_p[];
extern const gm_spec *const gm_tpl2bm4b6itkmm6_s[];
extern const gm_tmpl_piece gm_tpl2cu8a737thpj_p[];
extern const uint32_t gm_tpl2d8hdhnr24pd_i[];
extern const gm_tmpl_piece gm_tpl2dnrl9bvc2hf_p[];
extern const gm_tmpl_piece gm_tpl2f9qqcjkh29p_p[];
extern const gm_tmpl_piece gm_tpl2jsq89buriv9_p[];
extern const gm_spec *const gm_tpl2mc2g7rvq97h_s[];
extern const gm_spec *const gm_tpl2qal2i0dmdum_s[];
extern const gm_tmpl_piece gm_tpl2t32b8pbge3k_p[];
extern const gm_tmpl gm_tpl2utldc2k4g4b;
extern const uint32_t gm_tpl2utldc2k4g4b_i[];
extern const gm_tmpl_piece gm_tpl2utldc2k4g4b_p[];
extern const gm_spec *const gm_tpl2utldc2k4g4b_s[];
extern const uint32_t gm_tpl3072uo9s1dtn_i[];
extern const uint32_t gm_tpl34lim186g0fm_i[];
extern const gm_tmpl gm_tpl355ags9581ob;
extern const uint32_t gm_tpl355ags9581ob_i[];
extern const gm_tmpl_piece gm_tpl355ags9581ob_p[];
extern const gm_spec *const gm_tpl355ags9581ob_s[];
extern const uint32_t gm_tpl36bd3ievounm_i[];
extern const gm_tmpl gm_tpl37q9cimrglbm;
extern const uint32_t gm_tpl37q9cimrglbm_i[];
extern const gm_tmpl_piece gm_tpl37q9cimrglbm_p[];
extern const gm_spec *const gm_tpl37q9cimrglbm_s[];
extern const uint32_t gm_tpl398tmjigf269_i[];
extern const uint32_t gm_tpl3g6m615e5f14_i[];
extern const gm_tmpl_piece gm_tpl3jlrgt0cfgj3_p[];
extern const gm_tmpl_piece gm_tpl3kfnv3qa5itp_p[];
extern const gm_spec *const gm_tpl3lpe5kp3g9ir_s[];
extern const gm_tmpl gm_tpl3mqfas2fo4ue;
extern const uint32_t gm_tpl3mqfas2fo4ue_i[];
extern const gm_tmpl_piece gm_tpl3mqfas2fo4ue_p[];
extern const gm_spec *const gm_tpl3mqfas2fo4ue_s[];
extern const gm_spec *const gm_tpl3n4tjpl0d8tk_s[];
extern const gm_spec *const gm_tpl3tkekujl97kv_s[];
extern const gm_tmpl gm_tpl3v2bn2jpabsf;
extern const uint32_t gm_tpl3v2bn2jpabsf_i[];
extern const gm_tmpl_piece gm_tpl3v2bn2jpabsf_p[];
extern const gm_spec *const gm_tpl3v2bn2jpabsf_s[];
extern const gm_tmpl_piece gm_tpl3vfd4n54b4lf_p[];
extern const gm_tmpl gm_tpl40ginmgcje1r;
extern const uint32_t gm_tpl40ginmgcje1r_i[];
extern const gm_tmpl_piece gm_tpl40ginmgcje1r_p[];
extern const gm_spec *const gm_tpl40ginmgcje1r_s[];
extern const gm_spec *const gm_tpl44cjgoji4tlu_s[];
extern const uint32_t gm_tpl45g4k55r77bt_i[];
extern const gm_tmpl_piece gm_tpl470f2c4pe1su_p[];
extern const gm_tmpl gm_tpl48h8br68c917;
extern const uint32_t gm_tpl48h8br68c917_i[];
extern const gm_tmpl_piece gm_tpl48h8br68c917_p[];
extern const gm_spec *const gm_tpl48h8br68c917_s[];
extern const gm_tmpl_piece gm_tpl4auv8p2j34k5_p[];
extern const gm_tmpl_piece gm_tpl4c2mfb3cngak_p[];
extern const gm_tmpl_piece gm_tpl4fsqp48pmnd1_p[];
extern const uint32_t gm_tpl4gs3p00joms4_i[];
extern const gm_tmpl gm_tpl4i05ieg4a32v;
extern const uint32_t gm_tpl4i05ieg4a32v_i[];
extern const gm_tmpl_piece gm_tpl4i05ieg4a32v_p[];
extern const gm_spec *const gm_tpl4i05ieg4a32v_s[];
extern const gm_spec *const gm_tpl4ibp8q7a1cpp_s[];
extern const gm_tmpl_piece gm_tpl4isjs1bg9fhg_p[];
extern const gm_tmpl gm_tpl4kmab8oiki17;
extern const uint32_t gm_tpl4kmab8oiki17_i[];
extern const gm_tmpl_piece gm_tpl4kmab8oiki17_p[];
extern const gm_spec *const gm_tpl4kmab8oiki17_s[];
extern const uint32_t gm_tpl4mli0f9rjihf_i[];
extern const gm_tmpl_piece gm_tpl4npct6bth1c7_p[];
extern const gm_tmpl_piece gm_tpl4q85bhnvebi6_p[];
extern const gm_spec *const gm_tpl4qnmv5o1ceod_s[];
extern const uint32_t gm_tpl4u6a7su34sch_i[];
extern const gm_spec *const gm_tpl500h9j75csqa_s[];
extern const gm_tmpl gm_tpl52abrhccsn8n;
extern const uint32_t gm_tpl52abrhccsn8n_i[];
extern const gm_tmpl_piece gm_tpl52abrhccsn8n_p[];
extern const gm_spec *const gm_tpl52abrhccsn8n_s[];
extern const gm_tmpl_piece gm_tpl52cv2e94esne_p[];
extern const uint32_t gm_tpl52qe1v3f7tr8_i[];
extern const gm_spec *const gm_tpl53ihvkdedd31_s[];
extern const gm_spec *const gm_tpl56mvlv70ecs8_s[];
extern const uint32_t gm_tpl57cbaklhraah_i[];
extern const uint32_t gm_tpl59iq1fkasntv_i[];
extern const uint32_t gm_tpl59r7h6035548_i[];
extern const gm_tmpl gm_tpl5a82k57h7h7l;
extern const uint32_t gm_tpl5a82k57h7h7l_i[];
extern const gm_tmpl_piece gm_tpl5a82k57h7h7l_p[];
extern const gm_spec *const gm_tpl5a82k57h7h7l_s[];
extern const gm_tmpl gm_tpl5b7905cihaqk;
extern const uint32_t gm_tpl5b7905cihaqk_i[];
extern const gm_tmpl_piece gm_tpl5b7905cihaqk_p[];
extern const gm_spec *const gm_tpl5b7905cihaqk_s[];
extern const gm_spec *const gm_tpl5g8f9c4f30p4_s[];
extern const gm_tmpl_piece gm_tpl5hraomijgptv_p[];
extern const gm_tmpl gm_tpl5i3t8j31ai9t;
extern const uint32_t gm_tpl5i3t8j31ai9t_i[];
extern const gm_tmpl_piece gm_tpl5i3t8j31ai9t_p[];
extern const gm_spec *const gm_tpl5i3t8j31ai9t_s[];
extern const gm_tmpl gm_tpl5ib07ttm8l1f;
extern const uint32_t gm_tpl5ib07ttm8l1f_i[];
extern const gm_tmpl_piece gm_tpl5ib07ttm8l1f_p[];
extern const gm_spec *const gm_tpl5ib07ttm8l1f_s[];
extern const gm_spec *const gm_tpl5igv3ckbutrp_s[];
extern const gm_tmpl_piece gm_tpl5j4ccpkfjf0e_p[];
extern const gm_tmpl_piece gm_tpl5kgb1tfsut02_p[];
extern const uint32_t gm_tpl5o8dcpa0ctot_i[];
extern const uint32_t gm_tpl5st0uuf0quab_i[];
extern const uint32_t gm_tpl5sv1c5aseav3_i[];
extern const uint32_t gm_tpl5u1243j7rbdp_i[];
extern const gm_tmpl_piece gm_tpl5u1243j7rbdp_p[];
extern const gm_tmpl_piece gm_tpl60bi48lvp2qn_p[];
extern const uint32_t gm_tpl63iuq3je4sbr_i[];
extern const uint32_t gm_tpl65nnuqtjd24o_i[];
extern const uint32_t gm_tpl6ilgcn878l74_i[];
extern const gm_spec *const gm_tpl6jvp14b95poe_s[];
extern const gm_spec *const gm_tpl6md5hu7rmp82_s[];
extern const gm_spec *const gm_tpl6mra39d4fo2s_s[];
extern const gm_spec *const gm_tpl6nogrqoer8f6_s[];
extern const uint32_t gm_tpl6nq0lpkkblpc_i[];
extern const gm_tmpl_piece gm_tpl6qn0lh1bihvs_p[];
extern const uint32_t gm_tpl6vpun0o009om_i[];
extern const gm_spec *const gm_tpl729pobd112ab_s[];
extern const uint32_t gm_tpl75bcbum1ntsg_i[];
extern const gm_spec *const gm_tpl7aoj9fb7u714_s[];
extern const uint32_t gm_tpl7cdu91hhs7rd_i[];
extern const uint32_t gm_tpl7eeir95ujdvn_i[];
extern const uint32_t gm_tpl7g7g3h6bn28m_i[];
extern const gm_tmpl_piece gm_tpl7g7g3h6bn28m_p[];
extern const gm_tmpl_piece gm_tpl7jau285qbbrq_p[];
extern const uint32_t gm_tpl7medmjmlvos1_i[];
extern const gm_tmpl gm_tpl7net9ifts13e;
extern const uint32_t gm_tpl7net9ifts13e_i[];
extern const gm_tmpl_piece gm_tpl7net9ifts13e_p[];
extern const gm_spec *const gm_tpl7net9ifts13e_s[];
extern const gm_spec *const gm_tpl7o4acs2tt6pp_s[];
extern const uint32_t gm_tpl7q5nkhpklqbs_i[];
extern const gm_spec *const gm_tpl7q5nkhpklqbs_s[];
extern const gm_tmpl_piece gm_tpl7r51aeh92b80_p[];
extern const gm_tmpl_piece gm_tpl7umtk166uvmr_p[];
extern const gm_tmpl gm_tpl80jqm34ojjrn;
extern const uint32_t gm_tpl80jqm34ojjrn_i[];
extern const gm_tmpl_piece gm_tpl80jqm34ojjrn_p[];
extern const gm_spec *const gm_tpl80jqm34ojjrn_s[];
extern const gm_spec *const gm_tpl810t9tkid6i2_s[];
extern const gm_tmpl_piece gm_tpl836j8jfosfs0_p[];
extern const uint32_t gm_tpl83abvjjf3qd1_i[];
extern const uint32_t gm_tpl85p2q6ermgga_i[];
extern const uint32_t gm_tpl86cip41cbf58_i[];
extern const gm_spec *const gm_tpl86k45u9dgetl_s[];
extern const gm_spec *const gm_tpl87um69vt0amn_s[];
extern const gm_tmpl_piece gm_tpl8ibqu193m6kd_p[];
extern const uint32_t gm_tpl8iuhrj726dhf_i[];
extern const gm_tmpl gm_tpl8nmc259qeh4g;
extern const uint32_t gm_tpl8nmc259qeh4g_i[];
extern const gm_tmpl_piece gm_tpl8nmc259qeh4g_p[];
extern const gm_spec *const gm_tpl8nmc259qeh4g_s[];
extern const gm_spec *const gm_tpl8nqn0hncnfd4_s[];
extern const gm_tmpl_piece gm_tpl8ocve2bpsu72_p[];
extern const gm_spec *const gm_tpl8ptl55ago227_s[];
extern const gm_tmpl gm_tpl8qio6t1f01je;
extern const uint32_t gm_tpl8qio6t1f01je_i[];
extern const gm_tmpl_piece gm_tpl8qio6t1f01je_p[];
extern const gm_spec *const gm_tpl8qio6t1f01je_s[];
extern const gm_tmpl_piece gm_tpl8ro9atn5p92f_p[];
extern const gm_tmpl gm_tpl8un84v07fkn8;
extern const uint32_t gm_tpl8un84v07fkn8_i[];
extern const gm_tmpl_piece gm_tpl8un84v07fkn8_p[];
extern const gm_spec *const gm_tpl8un84v07fkn8_s[];
extern const gm_tmpl_piece gm_tpl8v9uhia7uc1b_p[];
extern const uint32_t gm_tpl91bl78hu4igt_i[];
extern const uint32_t gm_tpl94ei7rae9si2_i[];
extern const uint32_t gm_tpl955dep3t38r6_i[];
extern const uint32_t gm_tpl96b8aktnf8jh_i[];
extern const gm_tmpl_piece gm_tpl97n87h3pcva1_p[];
extern const uint32_t gm_tpl98etevndg0cj_i[];
extern const gm_tmpl_piece gm_tpl9aakii48cq8t_p[];
extern const gm_tmpl gm_tpl9cnfdsdh5t3p;
extern const uint32_t gm_tpl9cnfdsdh5t3p_i[];
extern const gm_tmpl_piece gm_tpl9cnfdsdh5t3p_p[];
extern const gm_spec *const gm_tpl9cnfdsdh5t3p_s[];
extern const gm_tmpl gm_tpl9dqq7pjdmqnl;
extern const uint32_t gm_tpl9dqq7pjdmqnl_i[];
extern const gm_tmpl_piece gm_tpl9dqq7pjdmqnl_p[];
extern const gm_spec *const gm_tpl9dqq7pjdmqnl_s[];
extern const uint32_t gm_tpl9h9af6kus46t_i[];
extern const uint32_t gm_tpl9j9ok1j4nn18_i[];
extern const uint32_t gm_tpl9jr09voqi3gh_i[];
extern const gm_spec *const gm_tpl9jrfnomsrfk1_s[];
extern const gm_tmpl gm_tpl9p5406jtlms7;
extern const uint32_t gm_tpl9p5406jtlms7_i[];
extern const gm_tmpl_piece gm_tpl9p5406jtlms7_p[];
extern const gm_spec *const gm_tpl9p5406jtlms7_s[];
extern const gm_tmpl_piece gm_tpl9qchhbq9qlbm_p[];
extern const uint32_t gm_tpl9qg0hlqqke7e_i[];
extern const gm_spec *const gm_tpl9rm8d4b25q2c_s[];
extern const gm_tmpl gm_tpl9s09hqjpb581;
extern const uint32_t gm_tpl9s09hqjpb581_i[];
extern const gm_tmpl_piece gm_tpl9s09hqjpb581_p[];
extern const gm_spec *const gm_tpl9s09hqjpb581_s[];
extern const uint32_t gm_tpla15qb3qedeuc_i[];
extern const gm_tmpl_piece gm_tpla40c8v3ugupi_p[];
extern const gm_tmpl gm_tpla67mmq1id2h3;
extern const uint32_t gm_tpla67mmq1id2h3_i[];
extern const gm_tmpl_piece gm_tpla67mmq1id2h3_p[];
extern const gm_spec *const gm_tpla67mmq1id2h3_s[];
extern const gm_tmpl_piece gm_tpla8nvlakostko_p[];
extern const uint32_t gm_tplahe2bplk207i_i[];
extern const gm_spec *const gm_tplai4t67ppan77_s[];
extern const gm_tmpl gm_tplanqv6irfvtut;
extern const uint32_t gm_tplanqv6irfvtut_i[];
extern const gm_tmpl_piece gm_tplanqv6irfvtut_p[];
extern const gm_spec *const gm_tplanqv6irfvtut_s[];
extern const gm_tmpl_piece gm_tplao1juqpqjfv9_p[];
extern const gm_tmpl gm_tplaqps986okebj;
extern const uint32_t gm_tplaqps986okebj_i[];
extern const gm_tmpl_piece gm_tplaqps986okebj_p[];
extern const gm_spec *const gm_tplaqps986okebj_s[];
extern const gm_tmpl gm_tplarvc5ebbsegd;
extern const uint32_t gm_tplarvc5ebbsegd_i[];
extern const gm_tmpl_piece gm_tplarvc5ebbsegd_p[];
extern const gm_spec *const gm_tplarvc5ebbsegd_s[];
extern const gm_spec *const gm_tplb2gsdj8iioqj_s[];
extern const uint32_t gm_tplbahlus43pmvm_i[];
extern const gm_tmpl gm_tplbaqni0b3abqt;
extern const uint32_t gm_tplbaqni0b3abqt_i[];
extern const gm_tmpl_piece gm_tplbaqni0b3abqt_p[];
extern const gm_spec *const gm_tplbaqni0b3abqt_s[];
extern const uint32_t gm_tplbckmr0j4aknj_i[];
extern const gm_tmpl gm_tplbcublle8ivup;
extern const uint32_t gm_tplbcublle8ivup_i[];
extern const gm_tmpl_piece gm_tplbcublle8ivup_p[];
extern const gm_spec *const gm_tplbcublle8ivup_s[];
extern const uint32_t gm_tplbg97dugo9otc_i[];
extern const gm_tmpl_piece gm_tplbhr53qk9g6ch_p[];
extern const uint32_t gm_tplbn5t5stpvru2_i[];
extern const uint32_t gm_tplbndaeg2jut2s_i[];
extern const uint32_t gm_tplbne5c6lug6q5_i[];
extern const gm_spec *const gm_tplbntllbe37f81_s[];
extern const gm_tmpl_piece gm_tplbo11j4rgqkb3_p[];
extern const gm_tmpl_piece gm_tplbo3vrh9egnst_p[];
extern const gm_spec *const gm_tplbo3vrh9egnst_s[];
extern const gm_spec *const gm_tplbo9rmalpf2vj_s[];
extern const uint32_t gm_tplbr0fi0201tmv_i[];
extern const uint32_t gm_tplbsca6gthghjf_i[];
extern const uint32_t gm_tplbtbg1u9fmcqq_i[];
extern const gm_spec *const gm_tplbtbg1u9fmcqq_s[];
extern const uint32_t gm_tplc3kt858jk6jp_i[];
extern const gm_tmpl_piece gm_tplc8kkdoja48ii_p[];
extern const gm_tmpl gm_tplcaav01djo2md;
extern const uint32_t gm_tplcaav01djo2md_i[];
extern const gm_tmpl_piece gm_tplcaav01djo2md_p[];
extern const gm_spec *const gm_tplcaav01djo2md_s[];
extern const gm_spec *const gm_tplcd4gbvjrie6h_s[];
extern const gm_tmpl gm_tplcfgu8t9fq299;
extern const uint32_t gm_tplcfgu8t9fq299_i[];
extern const gm_tmpl_piece gm_tplcfgu8t9fq299_p[];
extern const gm_spec *const gm_tplcfgu8t9fq299_s[];
extern const uint32_t gm_tplcic56vj3l629_i[];
extern const gm_spec *const gm_tplcilp3mvhfo4n_s[];
extern const gm_spec *const gm_tplcktokqd7n6fo_s[];
extern const uint32_t gm_tplcl8es85s6qrs_i[];
extern const gm_tmpl gm_tplcmg4ao6sfu3m;
extern const uint32_t gm_tplcmg4ao6sfu3m_i[];
extern const gm_tmpl_piece gm_tplcmg4ao6sfu3m_p[];
extern const gm_spec *const gm_tplcmg4ao6sfu3m_s[];
extern const gm_spec *const gm_tplcodktjps2a5r_s[];
extern const gm_tmpl gm_tplcpp8u5i709mj;
extern const uint32_t gm_tplcpp8u5i709mj_i[];
extern const gm_tmpl_piece gm_tplcpp8u5i709mj_p[];
extern const gm_spec *const gm_tplcpp8u5i709mj_s[];
extern const uint32_t gm_tplcq107msa8ktd_i[];
extern const gm_spec *const gm_tplcseelhcfsg75_s[];
extern const gm_tmpl_piece gm_tplcum50jbi7oqd_p[];
extern const uint32_t gm_tpld0t14m1fld0p_i[];
extern const gm_tmpl_piece gm_tpld3o5iqghffqq_p[];
extern const gm_tmpl gm_tpld4u3te7g9c5v;
extern const uint32_t gm_tpld4u3te7g9c5v_i[];
extern const gm_tmpl_piece gm_tpld4u3te7g9c5v_p[];
extern const gm_spec *const gm_tpld4u3te7g9c5v_s[];
extern const gm_tmpl_piece gm_tpld611fjclu2tb_p[];
extern const gm_tmpl gm_tpld7c5g4bvnev2;
extern const uint32_t gm_tpld7c5g4bvnev2_i[];
extern const gm_tmpl_piece gm_tpld7c5g4bvnev2_p[];
extern const gm_spec *const gm_tpld7c5g4bvnev2_s[];
extern const gm_spec *const gm_tpld7d7u7to2a7u_s[];
extern const uint32_t gm_tplda38mm1025ge_i[];
extern const gm_tmpl_piece gm_tplde4760b0jcjn_p[];
extern const uint32_t gm_tpldff5gvnhne6f_i[];
extern const gm_spec *const gm_tpldftt3jdrahlt_s[];
extern const gm_tmpl_piece gm_tpldiv6dh0or1km_p[];
extern const uint32_t gm_tpldjbe17jhbkpg_i[];
extern const gm_tmpl_piece gm_tpldnca4vvdfaim_p[];
extern const gm_spec *const gm_tpldpt1hqga90r2_s[];
extern const gm_tmpl gm_tpldrfjfgoqe179;
extern const uint32_t gm_tpldrfjfgoqe179_i[];
extern const gm_tmpl_piece gm_tpldrfjfgoqe179_p[];
extern const gm_spec *const gm_tpldrfjfgoqe179_s[];
extern const uint32_t gm_tpldti7tgsj3l9q_i[];
extern const uint32_t gm_tple2rp5rj93mkj_i[];
extern const uint32_t gm_tple4upi9cflnq6_i[];
extern const gm_tmpl_piece gm_tple7ipevcaonst_p[];
extern const gm_tmpl gm_tplebqthjijvqt0;
extern const uint32_t gm_tplebqthjijvqt0_i[];
extern const gm_tmpl_piece gm_tplebqthjijvqt0_p[];
extern const gm_spec *const gm_tplebqthjijvqt0_s[];
extern const gm_tmpl gm_tplegk945imac1h;
extern const uint32_t gm_tplegk945imac1h_i[];
extern const gm_tmpl_piece gm_tplegk945imac1h_p[];
extern const gm_spec *const gm_tplegk945imac1h_s[];
extern const uint32_t gm_tplei8v65ors6jc_i[];
extern const uint32_t gm_tplel5vi27dtinh_i[];
extern const uint32_t gm_tpleoop2177apvc_i[];
extern const gm_tmpl_piece gm_tplett0du8rhujl_p[];
extern const gm_spec *const gm_tplf0gekbh2mtku_s[];
extern const gm_tmpl gm_tplf2ivserdf4ic;
extern const uint32_t gm_tplf2ivserdf4ic_i[];
extern const gm_tmpl_piece gm_tplf2ivserdf4ic_p[];
extern const gm_spec *const gm_tplf2ivserdf4ic_s[];
extern const uint32_t gm_tplf4oacobin5qk_i[];
extern const uint32_t gm_tplf8er2klne616_i[];
extern const gm_tmpl gm_tplf9crpl3nv17l;
extern const uint32_t gm_tplf9crpl3nv17l_i[];
extern const gm_tmpl_piece gm_tplf9crpl3nv17l_p[];
extern const gm_spec *const gm_tplf9crpl3nv17l_s[];
extern const uint32_t gm_tplfc08pcq9dhq6_i[];
extern const uint32_t gm_tplfeqb8rpdovoi_i[];
extern const gm_tmpl_piece gm_tplff72i6ku4gld_p[];
extern const gm_spec *const gm_tplff72i6ku4gld_s[];
extern const uint32_t gm_tplffkq5ue6h7rm_i[];
extern const gm_spec *const gm_tplfgpjeqkl6ivg_s[];
extern const gm_tmpl_piece gm_tplfmqnc0q3nc41_p[];
extern const gm_tmpl_piece gm_tplfr6nl2m52h19_p[];
extern const gm_spec *const gm_tplg575kk57c4i8_s[];
extern const uint32_t gm_tplg7bh9jeid72i_i[];
extern const gm_tmpl_piece gm_tplg7ocbg8djuig_p[];
extern const uint32_t gm_tplg7ta3eq2mntt_i[];
extern const uint32_t gm_tplgcrr0tu9874k_i[];
extern const uint32_t gm_tplgemvjdfjljaa_i[];
extern const gm_spec *const gm_tplggcatbkggmn2_s[];
extern const gm_tmpl_piece gm_tplgj9d3igk4i62_p[];
extern const gm_tmpl_piece gm_tplgldsm5csp2ge_p[];
extern const gm_tmpl_piece gm_tplgp08d1iih1si_p[];
extern const uint32_t gm_tplgs2l60s65hm3_i[];
extern const uint32_t gm_tplgvbr3vejj74c_i[];
extern const gm_tmpl gm_tplh089prn6i5b5;
extern const uint32_t gm_tplh089prn6i5b5_i[];
extern const gm_tmpl_piece gm_tplh089prn6i5b5_p[];
extern const gm_spec *const gm_tplh089prn6i5b5_s[];
extern const uint32_t gm_tplh0kdp5708tgq_i[];
extern const gm_tmpl_piece gm_tplh1ftcjvggl75_p[];
extern const gm_tmpl gm_tplh2sse9mocm92;
extern const uint32_t gm_tplh2sse9mocm92_i[];
extern const gm_tmpl_piece gm_tplh2sse9mocm92_p[];
extern const gm_spec *const gm_tplh2sse9mocm92_s[];
extern const uint32_t gm_tplh7231rl9trm2_i[];
extern const gm_spec *const gm_tplhakpdnmel75a_s[];
extern const gm_spec *const gm_tplhcdgfv6kmmph_s[];
extern const gm_tmpl gm_tplhciekfbsqng7;
extern const uint32_t gm_tplhciekfbsqng7_i[];
extern const gm_tmpl_piece gm_tplhciekfbsqng7_p[];
extern const gm_spec *const gm_tplhciekfbsqng7_s[];
extern const gm_tmpl_piece gm_tplhdb29uo8rm6j_p[];
extern const gm_tmpl_piece gm_tplhdf2rggj8gn6_p[];
extern const gm_tmpl_piece gm_tplhdrbi5vdvbe6_p[];
extern const gm_spec *const gm_tplhdrbi5vdvbe6_s[];
extern const gm_spec *const gm_tplhen8m8tu01kk_s[];
extern const gm_tmpl gm_tplhfdokrq767sh;
extern const uint32_t gm_tplhfdokrq767sh_i[];
extern const gm_tmpl_piece gm_tplhfdokrq767sh_p[];
extern const gm_spec *const gm_tplhfdokrq767sh_s[];
extern const gm_spec *const gm_tplhiqpct20jd67_s[];
extern const uint32_t gm_tplhjefu2ek0n21_i[];
extern const gm_spec *const gm_tplhl4q6p2b5f92_s[];
extern const gm_tmpl gm_tplhlt4sff0mrem;
extern const uint32_t gm_tplhlt4sff0mrem_i[];
extern const gm_tmpl_piece gm_tplhlt4sff0mrem_p[];
extern const gm_spec *const gm_tplhlt4sff0mrem_s[];
extern const uint32_t gm_tplhn9hprqs819d_i[];
extern const uint32_t gm_tplhon5g1o0vuqi_i[];
extern const gm_tmpl_piece gm_tplhp4k6h527j3k_p[];
extern const gm_spec *const gm_tplhs7ofk4c8qgg_s[];
extern const uint32_t gm_tplhu7i2tvvfh15_i[];
extern const gm_tmpl gm_tplhv087vo2q53g;
extern const uint32_t gm_tplhv087vo2q53g_i[];
extern const gm_tmpl_piece gm_tplhv087vo2q53g_p[];
extern const gm_spec *const gm_tplhv087vo2q53g_s[];
extern const gm_tmpl_piece gm_tpli08vvf1bckj4_p[];
extern const gm_spec *const gm_tpli0sb3qu5c0jn_s[];
extern const gm_spec *const gm_tpli0v9k7mac3tj_s[];
extern const gm_tmpl_piece gm_tpli5qk7ba3cmgh_p[];
extern const gm_spec *const gm_tpli5qk7ba3cmgh_s[];
extern const gm_spec *const gm_tpli7ci7u4snr8b_s[];
extern const gm_tmpl gm_tpli7hldrrhg7sr;
extern const uint32_t gm_tpli7hldrrhg7sr_i[];
extern const gm_tmpl_piece gm_tpli7hldrrhg7sr_p[];
extern const gm_spec *const gm_tpli7hldrrhg7sr_s[];
extern const gm_spec *const gm_tpli7ohq5o5sj5n_s[];
extern const uint32_t gm_tpli8i2223b0cge_i[];
extern const gm_tmpl gm_tplicmhpq9e6sbc;
extern const uint32_t gm_tplicmhpq9e6sbc_i[];
extern const gm_tmpl_piece gm_tplicmhpq9e6sbc_p[];
extern const gm_spec *const gm_tplicmhpq9e6sbc_s[];
extern const gm_spec *const gm_tplidajav2hoc6k_s[];
extern const uint32_t gm_tplie81jau63n6g_i[];
extern const gm_spec *const gm_tplims1qainr636_s[];
extern const gm_tmpl gm_tplip1v4sd2477s;
extern const uint32_t gm_tplip1v4sd2477s_i[];
extern const gm_tmpl_piece gm_tplip1v4sd2477s_p[];
extern const gm_spec *const gm_tplip1v4sd2477s_s[];
extern const uint32_t gm_tplirssmhh6k0ov_i[];
extern const gm_spec *const gm_tplirssmhh6k0ov_s[];
extern const gm_spec *const gm_tplj0gsm7o2gn84_s[];
extern const gm_tmpl_piece gm_tplj3bqjm2hv786_p[];
extern const gm_tmpl_piece gm_tplj3vfuklvht3e_p[];
extern const gm_spec *const gm_tplj451rojbvr15_s[];
extern const gm_tmpl_piece gm_tplj6cku46nvkj5_p[];
extern const uint32_t gm_tplj8iadiucj6so_i[];
extern const uint32_t gm_tplj92mk62u70db_i[];
extern const gm_spec *const gm_tpljbco1er3agg5_s[];
extern const gm_tmpl_piece gm_tpljbk2s8tv7r8m_p[];
extern const gm_spec *const gm_tpljbk2s8tv7r8m_s[];
extern const gm_tmpl_piece gm_tpljepepmhj12uk_p[];
extern const gm_tmpl gm_tpljgv7fkm5ld25;
extern const uint32_t gm_tpljgv7fkm5ld25_i[];
extern const gm_tmpl_piece gm_tpljgv7fkm5ld25_p[];
extern const gm_spec *const gm_tpljgv7fkm5ld25_s[];
extern const uint32_t gm_tpljhar6jmbtsst_i[];
extern const uint32_t gm_tpljicvo0ni8aba_i[];
extern const gm_tmpl gm_tpljkde9cibn2er;
extern const uint32_t gm_tpljkde9cibn2er_i[];
extern const gm_tmpl_piece gm_tpljkde9cibn2er_p[];
extern const gm_spec *const gm_tpljkde9cibn2er_s[];
extern const gm_tmpl_piece gm_tpljolucd3polp5_p[];
extern const gm_spec *const gm_tpljolucd3polp5_s[];
extern const gm_tmpl_piece gm_tpljt2av4h7c132_p[];
extern const gm_tmpl_piece gm_tpljucl1tv02je2_p[];
extern const gm_spec *const gm_tpljucl1tv02je2_s[];
extern const gm_spec *const gm_tplk0jab62rgl3v_s[];
extern const uint32_t gm_tplk1bfcgi2onam_i[];
extern const uint32_t gm_tplk34ojqiaho84_i[];
extern const gm_tmpl gm_tplk4i636uhvi9m;
extern const uint32_t gm_tplk4i636uhvi9m_i[];
extern const gm_tmpl_piece gm_tplk4i636uhvi9m_p[];
extern const gm_spec *const gm_tplk4i636uhvi9m_s[];
extern const uint32_t gm_tplk5o80h990o81_i[];
extern const gm_tmpl gm_tplk5t5jhqqvnff;
extern const uint32_t gm_tplk5t5jhqqvnff_i[];
extern const gm_tmpl_piece gm_tplk5t5jhqqvnff_p[];
extern const gm_spec *const gm_tplk5t5jhqqvnff_s[];
extern const uint32_t gm_tplk83cf3bpuiqb_i[];
extern const gm_spec *const gm_tplkd07482m1uv1_s[];
extern const gm_spec *const gm_tplkjc5mpc5i80h_s[];
extern const uint32_t gm_tplkkvn546crm4n_i[];
extern const gm_spec *const gm_tplkokmqjs81d4g_s[];
extern const gm_tmpl gm_tplkv0rjh54m5gn;
extern const uint32_t gm_tplkv0rjh54m5gn_i[];
extern const gm_tmpl_piece gm_tplkv0rjh54m5gn_p[];
extern const gm_spec *const gm_tplkv0rjh54m5gn_s[];
extern const uint32_t gm_tplkv6ui0mqvq2g_i[];
extern const gm_spec *const gm_tpll6jntfkrhtt4_s[];
extern const gm_tmpl gm_tpll7e7l256ra8m;
extern const uint32_t gm_tpll7e7l256ra8m_i[];
extern const gm_tmpl_piece gm_tpll7e7l256ra8m_p[];
extern const gm_spec *const gm_tpll7e7l256ra8m_s[];
extern const gm_tmpl_piece gm_tpllak8uc09ui7v_p[];
extern const gm_spec *const gm_tpllaurt6qemv8q_s[];
extern const gm_spec *const gm_tpllc6r78fq9cl8_s[];
extern const gm_tmpl gm_tpllcjujjfoc50t;
extern const uint32_t gm_tpllcjujjfoc50t_i[];
extern const gm_tmpl_piece gm_tpllcjujjfoc50t_p[];
extern const gm_spec *const gm_tpllcjujjfoc50t_s[];
extern const uint32_t gm_tplld08lp5kl07i_i[];
extern const gm_tmpl_piece gm_tplld9eu0oenqb7_p[];
extern const gm_tmpl gm_tpllgrg03l2v74l;
extern const uint32_t gm_tpllgrg03l2v74l_i[];
extern const gm_tmpl_piece gm_tpllgrg03l2v74l_p[];
extern const gm_spec *const gm_tpllgrg03l2v74l_s[];
extern const gm_spec *const gm_tpllikrj1hgkvih_s[];
extern const gm_spec *const gm_tpllktsmjqc70bb_s[];
extern const gm_tmpl_piece gm_tplllolcurrktr6_p[];
extern const gm_tmpl_piece gm_tpllnpq25q3a5a4_p[];
extern const gm_spec *const gm_tplloue1uueuiig_s[];
extern const uint32_t gm_tpllvdurmh7ms7p_i[];
extern const gm_tmpl_piece gm_tplm02t0g7r3hdp_p[];
extern const gm_spec *const gm_tplm02t0g7r3hdp_s[];
extern const gm_spec *const gm_tplm16s64mnihe4_s[];
extern const gm_tmpl gm_tplm1fuloaqnfv4;
extern const uint32_t gm_tplm1fuloaqnfv4_i[];
extern const gm_tmpl_piece gm_tplm1fuloaqnfv4_p[];
extern const gm_spec *const gm_tplm1fuloaqnfv4_s[];
extern const uint32_t gm_tplm2m182mt5ljj_i[];
extern const uint32_t gm_tplm3f7baid20me_i[];
extern const gm_tmpl_piece gm_tplm4g02ceml4qq_p[];
extern const uint32_t gm_tplm8j5ofcfkkns_i[];
extern const gm_tmpl gm_tplm9hj31tk9ip4;
extern const uint32_t gm_tplm9hj31tk9ip4_i[];
extern const gm_tmpl_piece gm_tplm9hj31tk9ip4_p[];
extern const gm_spec *const gm_tplm9hj31tk9ip4_s[];
extern const gm_spec *const gm_tplmcmsjqrp0d64_s[];
extern const gm_tmpl gm_tplmebto0o1gmln;
extern const uint32_t gm_tplmebto0o1gmln_i[];
extern const gm_tmpl_piece gm_tplmebto0o1gmln_p[];
extern const gm_spec *const gm_tplmebto0o1gmln_s[];
extern const uint32_t gm_tplmf3sceb1v6sh_i[];
extern const gm_tmpl_piece gm_tplmg7sb8gq6o3a_p[];
extern const gm_tmpl gm_tplmkht37kb7gru;
extern const uint32_t gm_tplmkht37kb7gru_i[];
extern const gm_tmpl_piece gm_tplmkht37kb7gru_p[];
extern const gm_spec *const gm_tplmkht37kb7gru_s[];
extern const gm_spec *const gm_tplmnlel5aohei6_s[];
extern const gm_tmpl_piece gm_tplmt4a97qd5cta_p[];
extern const uint32_t gm_tplmtg92v4cesud_i[];
extern const uint32_t gm_tpln1554he46gkc_i[];
extern const gm_spec *const gm_tpln1554he46gkc_s[];
extern const gm_tmpl_piece gm_tpln1d9amhhlm2o_p[];
extern const gm_spec *const gm_tpln2i759e19cgt_s[];
extern const gm_tmpl gm_tpln3iqs8rl9pjm;
extern const uint32_t gm_tpln3iqs8rl9pjm_i[];
extern const gm_tmpl_piece gm_tpln3iqs8rl9pjm_p[];
extern const gm_spec *const gm_tpln3iqs8rl9pjm_s[];
extern const gm_tmpl_piece gm_tpln3j86kdpqd7a_p[];
extern const uint32_t gm_tpln3pn1n1dh0up_i[];
extern const gm_tmpl gm_tpln5ioe1q518f0;
extern const uint32_t gm_tpln5ioe1q518f0_i[];
extern const gm_tmpl_piece gm_tpln5ioe1q518f0_p[];
extern const gm_spec *const gm_tpln5ioe1q518f0_s[];
extern const uint32_t gm_tpln8ctpo9hror7_i[];
extern const gm_spec *const gm_tpln8ctpo9hror7_s[];
extern const gm_spec *const gm_tplncn0njcasr6v_s[];
extern const uint32_t gm_tplnitaca1dp5li_i[];
extern const gm_tmpl gm_tplnjctn3dh4uh8;
extern const uint32_t gm_tplnjctn3dh4uh8_i[];
extern const gm_tmpl_piece gm_tplnjctn3dh4uh8_p[];
extern const gm_spec *const gm_tplnjctn3dh4uh8_s[];
extern const gm_tmpl_piece gm_tplnlqa25lecq48_p[];
extern const gm_tmpl gm_tplnm0o65j76qg0;
extern const uint32_t gm_tplnm0o65j76qg0_i[];
extern const gm_tmpl_piece gm_tplnm0o65j76qg0_p[];
extern const gm_spec *const gm_tplnm0o65j76qg0_s[];
extern const gm_spec *const gm_tplnmufhmou1ie5_s[];
extern const uint32_t gm_tplnpsujb9ujp8r_i[];
extern const uint32_t gm_tplnqsd884dfb2a_i[];
extern const gm_tmpl gm_tplnr2qhie4t5ta;
extern const uint32_t gm_tplnr2qhie4t5ta_i[];
extern const gm_tmpl_piece gm_tplnr2qhie4t5ta_p[];
extern const gm_spec *const gm_tplnr2qhie4t5ta_s[];
extern const gm_tmpl gm_tplntk567ck43t8;
extern const uint32_t gm_tplntk567ck43t8_i[];
extern const gm_tmpl_piece gm_tplntk567ck43t8_p[];
extern const gm_spec *const gm_tplntk567ck43t8_s[];
extern const uint32_t gm_tplnutbsbls06ko_i[];
extern const uint32_t gm_tplo4mr4l55q97r_i[];
extern const gm_tmpl gm_tplo66949vs5pfo;
extern const uint32_t gm_tplo66949vs5pfo_i[];
extern const gm_tmpl_piece gm_tplo66949vs5pfo_p[];
extern const gm_spec *const gm_tplo66949vs5pfo_s[];
extern const gm_tmpl_piece gm_tploik9nhlf98dm_p[];
extern const uint32_t gm_tploj0vopi0n43l_i[];
extern const uint32_t gm_tploj4uaptg6qnk_i[];
extern const gm_tmpl_piece gm_tplokvovhsdbec1_p[];
extern const gm_tmpl gm_tplolnkad3lslng;
extern const uint32_t gm_tplolnkad3lslng_i[];
extern const gm_tmpl_piece gm_tplolnkad3lslng_p[];
extern const gm_spec *const gm_tplolnkad3lslng_s[];
extern const gm_tmpl_piece gm_tplolonhuuitsj2_p[];
extern const uint32_t gm_tplomf18g3j9if3_i[];
extern const gm_tmpl gm_tplop2uhngiv88m;
extern const uint32_t gm_tplop2uhngiv88m_i[];
extern const gm_tmpl_piece gm_tplop2uhngiv88m_p[];
extern const gm_spec *const gm_tplop2uhngiv88m_s[];
extern const gm_tmpl_piece gm_tplopmhgmch9jsj_p[];
extern const uint32_t gm_tplotost4gd8bha_i[];
extern const gm_tmpl_piece gm_tplovoda71kp04v_p[];
extern const gm_spec *const gm_tplp4f8nloo6fdo_s[];
extern const gm_tmpl_piece gm_tplpa402pkgji4o_p[];
extern const gm_spec *const gm_tplphhek0ftk4l3_s[];
extern const gm_tmpl_piece gm_tplpj1vfgivuj13_p[];
extern const gm_tmpl gm_tplppejvmdhpinm;
extern const uint32_t gm_tplppejvmdhpinm_i[];
extern const gm_tmpl_piece gm_tplppejvmdhpinm_p[];
extern const gm_spec *const gm_tplppejvmdhpinm_s[];
extern const gm_tmpl gm_tplpr87249imr2e;
extern const uint32_t gm_tplpr87249imr2e_i[];
extern const gm_tmpl_piece gm_tplpr87249imr2e_p[];
extern const gm_spec *const gm_tplpr87249imr2e_s[];
extern const uint32_t gm_tplq11vafeh61qd_i[];
extern const gm_tmpl gm_tplq12pt4e53uj3;
extern const uint32_t gm_tplq12pt4e53uj3_i[];
extern const gm_tmpl_piece gm_tplq12pt4e53uj3_p[];
extern const gm_spec *const gm_tplq12pt4e53uj3_s[];
extern const gm_tmpl gm_tplq2990pmh4vlq;
extern const uint32_t gm_tplq2990pmh4vlq_i[];
extern const gm_tmpl_piece gm_tplq2990pmh4vlq_p[];
extern const gm_spec *const gm_tplq2990pmh4vlq_s[];
extern const gm_tmpl_piece gm_tplq5eond7ctc71_p[];
extern const gm_spec *const gm_tplq5eond7ctc71_s[];
extern const gm_tmpl_piece gm_tplq5m29vuvogu6_p[];
extern const gm_spec *const gm_tplqbm80mnhskta_s[];
extern const gm_tmpl gm_tplqbtvqd3a4g25;
extern const uint32_t gm_tplqbtvqd3a4g25_i[];
extern const gm_tmpl_piece gm_tplqbtvqd3a4g25_p[];
extern const gm_spec *const gm_tplqbtvqd3a4g25_s[];
extern const gm_tmpl gm_tplqc6j3ejcoft6;
extern const uint32_t gm_tplqc6j3ejcoft6_i[];
extern const gm_tmpl_piece gm_tplqc6j3ejcoft6_p[];
extern const gm_spec *const gm_tplqc6j3ejcoft6_s[];
extern const uint32_t gm_tplqf2cda88og0i_i[];
extern const gm_tmpl gm_tplqfd6psgbs9nh;
extern const uint32_t gm_tplqfd6psgbs9nh_i[];
extern const gm_tmpl_piece gm_tplqfd6psgbs9nh_p[];
extern const gm_spec *const gm_tplqfd6psgbs9nh_s[];
extern const uint32_t gm_tplqfgvjo31nom3_i[];
extern const gm_tmpl gm_tplqhs9rq8p7che;
extern const uint32_t gm_tplqhs9rq8p7che_i[];
extern const gm_tmpl_piece gm_tplqhs9rq8p7che_p[];
extern const gm_spec *const gm_tplqhs9rq8p7che_s[];
extern const gm_spec *const gm_tplqipe054or34v_s[];
extern const uint32_t gm_tplqqp2n2j62fgo_i[];
extern const uint32_t gm_tplqrq50fficqgg_i[];
extern const uint32_t gm_tplqs444tiucf98_i[];
extern const gm_tmpl gm_tplr0qnbmgpa2m5;
extern const uint32_t gm_tplr0qnbmgpa2m5_i[];
extern const gm_tmpl_piece gm_tplr0qnbmgpa2m5_p[];
extern const gm_spec *const gm_tplr0qnbmgpa2m5_s[];
extern const gm_tmpl gm_tplr42r2lp0p4d1;
extern const uint32_t gm_tplr42r2lp0p4d1_i[];
extern const gm_tmpl_piece gm_tplr42r2lp0p4d1_p[];
extern const gm_spec *const gm_tplr42r2lp0p4d1_s[];
extern const uint32_t gm_tplr56bnbeufpod_i[];
extern const gm_spec *const gm_tplr87ajinlifq9_s[];
extern const uint32_t gm_tplrcurrnquacuf_i[];
extern const gm_tmpl gm_tplre5cfbnr7ltv;
extern const uint32_t gm_tplre5cfbnr7ltv_i[];
extern const gm_tmpl_piece gm_tplre5cfbnr7ltv_p[];
extern const gm_spec *const gm_tplre5cfbnr7ltv_s[];
extern const uint32_t gm_tplrffp652tkgo2_i[];
extern const uint32_t gm_tplrfgga66o3g9j_i[];
extern const gm_spec *const gm_tplrfgga66o3g9j_s[];
extern const gm_tmpl gm_tplrgc9dqk5ofi0;
extern const uint32_t gm_tplrgc9dqk5ofi0_i[];
extern const gm_tmpl_piece gm_tplrgc9dqk5ofi0_p[];
extern const gm_spec *const gm_tplrgc9dqk5ofi0_s[];
extern const gm_tmpl_piece gm_tplrgtnfea81qcj_p[];
extern const gm_tmpl_piece gm_tplrh70572i8ko0_p[];
extern const uint32_t gm_tplrivm1rlf1ps3_i[];
extern const uint32_t gm_tplrp4haaemeqja_i[];
extern const gm_spec *const gm_tplrpvalpqjvipe_s[];
extern const uint32_t gm_tplrspdrqd1dpc8_i[];
extern const gm_spec *const gm_tplrspdrqd1dpc8_s[];
extern const gm_tmpl_piece gm_tplrtd64pk59l9s_p[];
extern const gm_spec *const gm_tplrtgv8em132rl_s[];
extern const gm_tmpl gm_tpls2fio2pf4rdq;
extern const uint32_t gm_tpls2fio2pf4rdq_i[];
extern const gm_tmpl_piece gm_tpls2fio2pf4rdq_p[];
extern const gm_spec *const gm_tpls2fio2pf4rdq_s[];
extern const uint32_t gm_tpls3fe84n8lo7i_i[];
extern const gm_tmpl gm_tpls4d1lh9jd2u8;
extern const uint32_t gm_tpls4d1lh9jd2u8_i[];
extern const gm_tmpl_piece gm_tpls4d1lh9jd2u8_p[];
extern const gm_spec *const gm_tpls4d1lh9jd2u8_s[];
extern const uint32_t gm_tpls4d220l28nlk_i[];
extern const uint32_t gm_tpls5b11sf5gq9o_i[];
extern const gm_tmpl_piece gm_tpls6cg1uub8gfo_p[];
extern const gm_spec *const gm_tpls6dj3unub5ff_s[];
extern const gm_spec *const gm_tpls6mepptmrufb_s[];
extern const gm_spec *const gm_tpls7kn7htisa6n_s[];
extern const uint32_t gm_tpls8abg4ls1vh6_i[];
extern const gm_tmpl gm_tpls92cg1g1s0vs;
extern const uint32_t gm_tpls92cg1g1s0vs_i[];
extern const gm_tmpl_piece gm_tpls92cg1g1s0vs_p[];
extern const gm_spec *const gm_tpls92cg1g1s0vs_s[];
extern const uint32_t gm_tplsbregmem9vqn_i[];
extern const uint32_t gm_tplsf1c5t6qt3u3_i[];
extern const gm_tmpl gm_tplsf6r3t44km8l;
extern const uint32_t gm_tplsf6r3t44km8l_i[];
extern const gm_tmpl_piece gm_tplsf6r3t44km8l_p[];
extern const gm_spec *const gm_tplsf6r3t44km8l_s[];
extern const gm_tmpl_piece gm_tplsgm949s33v8m_p[];
extern const gm_tmpl_piece gm_tplshqe0v39oc52_p[];
extern const uint32_t gm_tplsiiifs0eedvi_i[];
extern const gm_tmpl gm_tplsjsgtuerrig2;
extern const uint32_t gm_tplsjsgtuerrig2_i[];
extern const gm_tmpl_piece gm_tplsjsgtuerrig2_p[];
extern const gm_spec *const gm_tplsjsgtuerrig2_s[];
extern const uint32_t gm_tplsjtf9pg2ergu_i[];
extern const gm_tmpl_piece gm_tplsjtf9pg2ergu_p[];
extern const gm_spec *const gm_tplsleqso6g0tjq_s[];
extern const gm_tmpl gm_tplslqhr3ac3ilc;
extern const uint32_t gm_tplslqhr3ac3ilc_i[];
extern const gm_tmpl_piece gm_tplslqhr3ac3ilc_p[];
extern const gm_spec *const gm_tplslqhr3ac3ilc_s[];
extern const gm_tmpl_piece gm_tplsnlr78cvfrao_p[];
extern const uint32_t gm_tplso01g2paq6o6_i[];
extern const gm_tmpl_piece gm_tplspitfnqc8il0_p[];
extern const gm_tmpl_piece gm_tplsrmv18emggok_p[];
extern const gm_tmpl gm_tplss5b4q9est2j;
extern const uint32_t gm_tplss5b4q9est2j_i[];
extern const gm_tmpl_piece gm_tplss5b4q9est2j_p[];
extern const gm_spec *const gm_tplss5b4q9est2j_s[];
extern const gm_tmpl_piece gm_tplssaa10hmu9hg_p[];
extern const gm_tmpl gm_tplsvdv91ohcdg6;
extern const uint32_t gm_tplsvdv91ohcdg6_i[];
extern const gm_tmpl_piece gm_tplsvdv91ohcdg6_p[];
extern const gm_spec *const gm_tplsvdv91ohcdg6_s[];
extern const gm_tmpl gm_tplt129oa9ve3j7;
extern const uint32_t gm_tplt129oa9ve3j7_i[];
extern const gm_tmpl_piece gm_tplt129oa9ve3j7_p[];
extern const gm_spec *const gm_tplt129oa9ve3j7_s[];
extern const gm_spec *const gm_tplt1qet9kkgdjv_s[];
extern const gm_tmpl gm_tplt3knh0ehirt7;
extern const uint32_t gm_tplt3knh0ehirt7_i[];
extern const gm_tmpl_piece gm_tplt3knh0ehirt7_p[];
extern const gm_spec *const gm_tplt3knh0ehirt7_s[];
extern const uint32_t gm_tplt5hu85fc8epn_i[];
extern const gm_spec *const gm_tplt7ak7qgojf4s_s[];
extern const uint32_t gm_tpltc341vi3mg7c_i[];
extern const gm_tmpl gm_tpltgqv8dvi81j3;
extern const uint32_t gm_tpltgqv8dvi81j3_i[];
extern const gm_tmpl_piece gm_tpltgqv8dvi81j3_p[];
extern const gm_spec *const gm_tpltgqv8dvi81j3_s[];
extern const gm_tmpl_piece gm_tpltlq1bga4cgul_p[];
extern const gm_tmpl gm_tpltnai7di796d8;
extern const uint32_t gm_tpltnai7di796d8_i[];
extern const gm_tmpl_piece gm_tpltnai7di796d8_p[];
extern const gm_spec *const gm_tpltnai7di796d8_s[];
extern const gm_tmpl gm_tpltntsi389cfqq;
extern const uint32_t gm_tpltntsi389cfqq_i[];
extern const gm_tmpl_piece gm_tpltntsi389cfqq_p[];
extern const gm_spec *const gm_tpltntsi389cfqq_s[];
extern const uint32_t gm_tpltpd3ap2ql1ip_i[];
extern const gm_spec *const gm_tpltpdi9dr9uccc_s[];
extern const uint32_t gm_tplts0sr46c58jl_i[];
extern const gm_spec *const gm_tpltur94fmrrcmk_s[];
extern const gm_tmpl gm_tplu0h8mqm004jg;
extern const uint32_t gm_tplu0h8mqm004jg_i[];
extern const gm_tmpl_piece gm_tplu0h8mqm004jg_p[];
extern const gm_spec *const gm_tplu0h8mqm004jg_s[];
extern const gm_tmpl gm_tplu3lqf0bugia3;
extern const uint32_t gm_tplu3lqf0bugia3_i[];
extern const gm_tmpl_piece gm_tplu3lqf0bugia3_p[];
extern const gm_spec *const gm_tplu3lqf0bugia3_s[];
extern const gm_spec *const gm_tplu4465vjgoqre_s[];
extern const gm_tmpl gm_tplu7gkm8brh8s9;
extern const uint32_t gm_tplu7gkm8brh8s9_i[];
extern const gm_tmpl_piece gm_tplu7gkm8brh8s9_p[];
extern const gm_spec *const gm_tplu7gkm8brh8s9_s[];
extern const uint32_t gm_tplu7oi9kuo0adg_i[];
extern const gm_tmpl_piece gm_tplu9669cm9mqja_p[];
extern const gm_tmpl_piece gm_tplu9j09sf50vch_p[];
extern const gm_tmpl_piece gm_tplua69gir871ue_p[];
extern const uint32_t gm_tplubod389iot6h_i[];
extern const uint32_t gm_tpluc9sbr66n218_i[];
extern const gm_spec *const gm_tplud75n1k6o39i_s[];
extern const gm_tmpl_piece gm_tplue2kdcikgcof_p[];
extern const uint32_t gm_tplugmq0iksatjg_i[];
extern const gm_tmpl_piece gm_tplugrpoiqe5r59_p[];
extern const gm_tmpl_piece gm_tpluh0hed6nj59d_p[];
extern const uint32_t gm_tpluhfd3hvppdji_i[];
extern const gm_spec *const gm_tplumuahjb5m8m8_s[];
extern const gm_tmpl gm_tplup0bf5d2eopf;
extern const uint32_t gm_tplup0bf5d2eopf_i[];
extern const gm_tmpl_piece gm_tplup0bf5d2eopf_p[];
extern const gm_spec *const gm_tplup0bf5d2eopf_s[];
extern const uint32_t gm_tplut4ib9ov72oe_i[];
extern const uint32_t gm_tpluttgpct24aib_i[];
extern const gm_tmpl gm_tpluuvn3e79ch3o;
extern const uint32_t gm_tpluuvn3e79ch3o_i[];
extern const gm_tmpl_piece gm_tpluuvn3e79ch3o_p[];
extern const gm_spec *const gm_tpluuvn3e79ch3o_s[];
extern const gm_tmpl_piece gm_tplv1shkj7l87mc_p[];
extern const gm_tmpl gm_tplv3jh8gpmh6o5;
extern const uint32_t gm_tplv3jh8gpmh6o5_i[];
extern const gm_tmpl_piece gm_tplv3jh8gpmh6o5_p[];
extern const gm_spec *const gm_tplv3jh8gpmh6o5_s[];
extern const uint32_t gm_tplv516qd7l6o3q_i[];
extern const gm_spec *const gm_tplv8ckuk7p1s8m_s[];
extern const gm_spec *const gm_tplv8s8fgl2lggu_s[];
extern const gm_tmpl_piece gm_tplvdft4iatcp17_p[];
extern const gm_spec *const gm_tplveaglbhvc5ls_s[];
extern const uint32_t gm_tplvf2bf6hftf4i_i[];
extern const uint32_t gm_tplviqo6u6r0sr3_i[];
extern const uint32_t gm_tplvj2lddfm3egc_i[];
extern const gm_tmpl_piece gm_tplvj9n0kinsqlj_p[];
extern const uint32_t gm_tplvkf7arb107q2_i[];
extern const gm_tmpl_piece gm_tplvlqrdo11rh5u_p[];
extern const gm_spec *const gm_tplvm7e7lfhcheu_s[];
extern const gm_tmpl gm_tplvoc1m9eei9ar;
extern const uint32_t gm_tplvoc1m9eei9ar_i[];
extern const gm_tmpl_piece gm_tplvoc1m9eei9ar_p[];
extern const gm_spec *const gm_tplvoc1m9eei9ar_s[];
extern const gm_tmpl_piece gm_tplvpjd91cp2l7g_p[];
extern const gm_tmpl_piece gm_tplvq03d5skib28_p[];
extern const gm_tmpl_piece gm_tplvsi2nj3fl777_p[];
extern const gm_type gm_ty0lfe1s2pin;
extern const gm_type gm_ty467d5cm1d5;
extern const gm_type gm_ty929lennfd3;
extern const gm_field gm_ty9m6mvtmgde_f[];
extern const gm_type gm_tyasplg81cl8;
extern const gm_type gm_tyehhdtpeti1;
extern const gm_variant gm_tyg63o53ar52_v[];
extern const gm_type gm_tyjmccqdb90f;
extern const gm_type gm_tyo89coao8kc;
extern const gm_variant gm_tyo89coao8kc_v[];
extern const gm_type gm_tyov4e3mbi0f;
extern const gm_variant gm_tyov4e3mbi0f_v[];
extern const gm_type gm_tytje7cegoml;
const char gm_src15q7enpq5e6a[] = "compiler/native/lower_arith.gm";
const char gm_src234c3ipgrtdk[] = "compiler/native/cfg.gm";
const char gm_src3k278vcmqgdr[] = "compiler/sema/adt.gm";
const char gm_src7h8dni243k2v[] = "compiler/sema/untyped.gm";
const char gm_src7nt72u848oha[] = "compiler/check/construct.gm";
const char gm_srccvj6up3gbolp[] = "compiler/sema/foreign.gm";
const char gm_srcge9itd5fie17[] = "lib/std/json/json.gm";
const char gm_srcgr2mvgis129a[] = "compiler/check/handler_decls.gm";
const char gm_srcjjg6ldpifdau[] = "compiler/cgen/bits.gm";
const char gm_srck9pqpjjfjkmq[] = "compiler/ide/ide.gm";
const char gm_srckfibkpt681aa[] = "compiler/cgen/types.gm";
const char gm_srckkpbu0t25nrh[] = "compiler/check/dead_lint.gm";
const char gm_srckqas99ada0fa[] = "compiler/interp/vm_gen.gm";
const char gm_srcrq1gl2e1lsg5[] = "compiler/testing/run.gm";
const char gm_srcuokv9ad9oqqb[] = "compiler/cgen/freestanding.gm";
const gm_c0a4m567j25_t gm_c0a4m567j25[1] __attribute__((aligned(8))) = {{(const void *)(gm_c2im5cngga6), {7,0,0,0,0,0,0,0}, (const void *)(gm_cm0gcp6hd1u), {8,0,0,0,0,0,0,0}, (const void *)(gm_chu76sl03kb), {13,0,0,0,0,0,0,0}}};
const gm_c8ntip3shof_t gm_c8ntip3shof[1] __attribute__((aligned(8))) = {{(const void *)(gm_cg98lutcd3q), {4,0,0,0,0,0,0,0}, (const void *)(gm_ci1tl4jubja), {3,0,0,0,0,0,0,0}, (const void *)(gm_c79658jb5vb), {3,0,0,0,0,0,0,0}, (const void *)(gm_cotkpas14ei), {6,0,0,0,0,0,0,0}, (const void *)(gm_chqeivd79nn), {7,0,0,0,0,0,0,0}, (const void *)(gm_ck8oimm27cr), {3,0,0,0,0,0,0,0}, (const void *)(gm_cobl3ovkhve), {6,0,0,0,0,0,0,0}, (const void *)(gm_c3s7gu0b8rg), {3,0,0,0,0,0,0,0}, (const void *)(gm_cr49p6dqbmc), {6,0,0,0,0,0,0,0}, (const void *)(gm_c55v2d26o12), {7,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_18_t gm_cgsmfcq937e_18[1] __attribute__((aligned(8))) = {{(const void *)(gm_cn66056habu), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_6_t gm_cgsmfcq937e_6[1] __attribute__((aligned(8))) = {{(const void *)(gm_c2keo1qaake), {2,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_t gm_cgsmfcq937e[1] __attribute__((aligned(8))) = {{(const void *)(gm_ch92utta9bv), {0,0,0,0,0,0,0,0}}};
const gm_cm4o0v9krma_t gm_cm4o0v9krma[1] __attribute__((aligned(8))) = {{(const void *)(gm_c01islu35ha), {7,0,0,0,0,0,0,0}, (const void *)(gm_cn23st18ple), {6,0,0,0,0,0,0,0}, (const void *)(gm_cd9mm471scg), {5,0,0,0,0,0,0,0}, (const void *)(gm_cplbs650oco), {4,0,0,0,0,0,0,0}, (const void *)(gm_ca9vfdvfijq), {6,0,0,0,0,0,0,0}, (const void *)(gm_cdlukmnnhk2), {5,0,0,0,0,0,0,0}, (const void *)(gm_c4p7ihe8hno), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbi1ka67seh), {10,0,0,0,0,0,0,0}, (const void *)(gm_c207mmjanh9), {7,0,0,0,0,0,0,0}, (const void *)(gm_c5jeaalp5hf), {6,0,0,0,0,0,0,0}, (const void *)(gm_cnref67dbv2), {8,0,0,0,0,0,0,0}, (const void *)(gm_cba1ogs8rpr), {7,0,0,0,0,0,0,0}, (const void *)(gm_cj9cron189q), {9,0,0,0,0,0,0,0}, (const void *)(gm_cf6ql0kffhg), {8,0,0,0,0,0,0,0}, (const void *)(gm_c8q3ufmgi1g), {9,0,0,0,0,0,0,0}, (const void *)(gm_c0do3l8akum), {8,0,0,0,0,0,0,0}, (const void *)(gm_c76quc0kh65), {9,0,0,0,0,0,0,0}, (const void *)(gm_cjcqap7qqvt), {8,0,0,0,0,0,0,0}, (const void *)(gm_chi5e8mqah9), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5j5af0nq8n), {13,0,0,0,0,0,0,0}, (const void *)(gm_cj54a3hnqep), {7,0,0,0,0,0,0,0}, (const void *)(gm_cu9rb0mk96g), {6,0,0,0,0,0,0,0}}};
const gm_co3qlejdntu_t gm_co3qlejdntu[1] __attribute__((aligned(8))) = {{(const void *)(gm_cul3e2cnjhd), {13,0,0,0,0,0,0,0}}};
const gm_cs1qbc2gaqs_t gm_cs1qbc2gaqs[1] __attribute__((aligned(8))) = {{(const void *)(gm_c40fejj7lfq), {17,0,0,0,0,0,0,0}}};
const gm_cspi4h2fe0a_t gm_cspi4h2fe0a[1] __attribute__((aligned(8))) = {{(const void *)(gm_c3ifu0an6s3), {110,0,0,0,0,0,0,0}}};
const gm_field gm_ty9m6mvtmgde_f[] = {{"id", 0, &gm_ty467d5cm1d5}};
const gm_k26p847k17m_t gm_k26p847k17m[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,147,0,0,0,17,0,0,0}, (const void *)(gm_sifqqc9n3eem2), {5,0,0,0,0,0,0,0}}};
const gm_k34o23bl42n_t gm_k34o23bl42n[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,228,2,0,0,24,0,0,0}, (const void *)(gm_s1livc5021kui), {8,0,0,0,0,0,0,0}}};
const gm_k5rm70gp9jr_t gm_k5rm70gp9jr[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,148,1,0,0,16,0,0,0}, (const void *)(gm_sqm27u3c1i371), {15,0,0,0,0,0,0,0}}};
const gm_k8glesu0pto_t gm_k8glesu0pto[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,131,0,0,0,5,0,0,0}, (const void *)(gm_sq1rqv8ou3vsv), {13,0,0,0,0,0,0,0}}};
const gm_kaccbhbr9ol_t gm_kaccbhbr9ol[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,79,0,0,0,13,0,0,0}, (const void *)(gm_s9kh4fss59pii), {10,0,0,0,0,0,0,0}}};
const gm_kblm6k564a2_t gm_kblm6k564a2[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh60fnu12bsq9), {23,0,0,0,0,0,0,0,110,1,0,0,13,0,0,0}, (const void *)(gm_sje5ju3g50khr), {12,0,0,0,0,0,0,0}}};
const gm_kckpb326dr0_t gm_kckpb326dr0[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgr7vbgb5cqmg), {28,0,0,0,0,0,0,0,64,0,0,0,26,0,0,0}, (const void *)(gm_srru5vqet7hl3), {10,0,0,0,0,0,0,0}}};
const gm_keakm6odqpg_t gm_keakm6odqpg[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkpbu0t25nrh), {27,0,0,0,0,0,0,0,155,0,0,0,14,0,0,0}, (const void *)(gm_s8tcfoh4csv95), {20,0,0,0,0,0,0,0}}};
const gm_keke3jj5lkk_t gm_keke3jj5lkk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sdjp1iiokf034), {24,0,0,0,0,0,0,0,2,1,0,0,46,0,0,0}, (const void *)(gm_svrv9jmovu8v4), {19,0,0,0,0,0,0,0}}};
const gm_keqtgq6n8eh_t gm_keqtgq6n8eh[1] __attribute__((aligned(8))) = {{(const void *)(gm_sdjp1iiokf034), {24,0,0,0,0,0,0,0,22,1,0,0,78,0,0,0}, (const void *)(gm_svrv9jmovu8v4), {19,0,0,0,0,0,0,0}}};
const gm_keser1i5vu8_t gm_keser1i5vu8[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,150,1,0,0,17,0,0,0}, (const void *)(gm_seuvbccnpe8q7), {8,0,0,0,0,0,0,0}}};
const gm_kjgdq60emec_t gm_kjgdq60emec[1] __attribute__((aligned(8))) = {{(const void *)(gm_skdgk7g9hikg0), {24,0,0,0,0,0,0,0,11,1,0,0,60,0,0,0}, (const void *)(gm_s2buj1uhvd9a3), {11,0,0,0,0,0,0,0}}};
const gm_kjte1ilffc5_t gm_kjte1ilffc5[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,12,1,0,0,29,0,0,0}, (const void *)(gm_s1r58jmps9mcc), {6,0,0,0,0,0,0,0}}};
const gm_kllr28pao08_t gm_kllr28pao08[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,254,1,0,0,26,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_klqsv7u6rqp_t gm_klqsv7u6rqp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sigoiei37ooh3), {23,0,0,0,0,0,0,0,138,0,0,0,15,0,0,0}, (const void *)(gm_sij5o3c83dah7), {10,0,0,0,0,0,0,0}}};
const gm_kmmn75ejd23_t gm_kmmn75ejd23[1] __attribute__((aligned(8))) = {{(const void *)(gm_sstmd1b5da98l), {24,0,0,0,0,0,0,0,238,0,0,0,29,0,0,0}, (const void *)(gm_see48nut40kq2), {12,0,0,0,0,0,0,0}}};
const gm_ko3v5jkp662_t gm_ko3v5jkp662[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,105,1,0,0,27,0,0,0}, (const void *)(gm_sqofj6305nq58), {7,0,0,0,0,0,0,0}}};
const gm_ko9lbnen6i8_t gm_ko9lbnen6i8[1] __attribute__((aligned(8))) = {{(const void *)(gm_sdfduguk3l2aa), {23,0,0,0,0,0,0,0,57,0,0,0,13,0,0,0}, (const void *)(gm_sqbuqmutur6lc), {15,0,0,0,0,0,0,0}}};
const gm_kppp34m7rvg_t gm_kppp34m7rvg[1] __attribute__((aligned(8))) = {{(const void *)(gm_shntnl6m6g3am), {26,0,0,0,0,0,0,0,64,1,0,0,10,0,0,0}, (const void *)(gm_sic6qqim15h1p), {14,0,0,0,0,0,0,0}}};
const gm_ktoo190v9ml_t gm_ktoo190v9ml[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,140,0,0,0,12,0,0,0}, (const void *)(gm_sq2e6tj3vu7de), {9,0,0,0,0,0,0,0}}};
const gm_kv7icn5m5pj_t gm_kv7icn5m5pj[1] __attribute__((aligned(8))) = {{(const void *)(gm_spmlh93537vbl), {25,0,0,0,0,0,0,0,17,0,0,0,37,0,0,0}, (const void *)(gm_sfjsmf1lebgp7), {13,0,0,0,0,0,0,0}}};
const gm_kvp19rp87le_t gm_kvp19rp87le[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,176,1,0,0,13,0,0,0}, (const void *)(gm_s018g1qkt4p93), {8,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl01783i1nc2v3_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0j5bgvjcbn0u_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0sb47rg6hcij_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl149k5asebpko_s[] = {NULL};
const gm_spec *const gm_tpl18roma1gvhpk_s[] = {NULL};
const gm_spec *const gm_tpl19m2mv1u5l7n_s[] = {NULL};
const gm_spec *const gm_tpl1g1lh0kp24oa_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1irt5kietk82_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl1m8i6hjdkujp_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1rdf0mm7rjgv_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1u3j3qlmtjj2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl2mc2g7rvq97h_s[] = {NULL};
const gm_spec *const gm_tpl2qal2i0dmdum_s[] = {NULL};
const gm_spec *const gm_tpl3lpe5kp3g9ir_s[] = {NULL};
const gm_spec *const gm_tpl3n4tjpl0d8tk_s[] = {NULL};
const gm_spec *const gm_tpl3tkekujl97kv_s[] = {NULL};
const gm_spec *const gm_tpl44cjgoji4tlu_s[] = {NULL};
const gm_spec *const gm_tpl4ibp8q7a1cpp_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4qnmv5o1ceod_s[] = {NULL};
const gm_spec *const gm_tpl500h9j75csqa_s[] = {NULL};
const gm_spec *const gm_tpl53ihvkdedd31_s[] = {NULL};
const gm_spec *const gm_tpl56mvlv70ecs8_s[] = {NULL};
const gm_spec *const gm_tpl5g8f9c4f30p4_s[] = {NULL};
const gm_spec *const gm_tpl5igv3ckbutrp_s[] = {NULL};
const gm_spec *const gm_tpl6jvp14b95poe_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6md5hu7rmp82_s[] = {NULL};
const gm_spec *const gm_tpl6mra39d4fo2s_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl6nogrqoer8f6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl729pobd112ab_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7aoj9fb7u714_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7o4acs2tt6pp_s[] = {NULL};
const gm_spec *const gm_tpl7q5nkhpklqbs_s[] = {NULL, NULL};
const gm_spec *const gm_tpl810t9tkid6i2_s[] = {NULL};
const gm_spec *const gm_tpl86k45u9dgetl_s[] = {NULL};
const gm_spec *const gm_tpl87um69vt0amn_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl8nqn0hncnfd4_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8ptl55ago227_s[] = {NULL};
const gm_spec *const gm_tpl9dqq7pjdmqnl_s[] = {NULL};
const gm_spec *const gm_tpl9jrfnomsrfk1_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9rm8d4b25q2c_s[] = {NULL};
const gm_spec *const gm_tplai4t67ppan77_s[] = {NULL};
const gm_spec *const gm_tplb2gsdj8iioqj_s[] = {NULL, &(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}};
const gm_spec *const gm_tplbntllbe37f81_s[] = {NULL};
const gm_spec *const gm_tplbo3vrh9egnst_s[] = {NULL, NULL};
const gm_spec *const gm_tplbo9rmalpf2vj_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplbtbg1u9fmcqq_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcd4gbvjrie6h_s[] = {NULL};
const gm_spec *const gm_tplcilp3mvhfo4n_s[] = {&(gm_spec){32, 0, 0, 0, 0, 1, 0u, -1}};
const gm_spec *const gm_tplcktokqd7n6fo_s[] = {NULL};
const gm_spec *const gm_tplcodktjps2a5r_s[] = {NULL, NULL};
const gm_spec *const gm_tplcseelhcfsg75_s[] = {NULL, NULL};
const gm_spec *const gm_tpld7c5g4bvnev2_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpld7d7u7to2a7u_s[] = {NULL};
const gm_spec *const gm_tpldftt3jdrahlt_s[] = {NULL, NULL};
const gm_spec *const gm_tpldpt1hqga90r2_s[] = {NULL, NULL};
const gm_spec *const gm_tplf0gekbh2mtku_s[] = {NULL};
const gm_spec *const gm_tplff72i6ku4gld_s[] = {NULL, NULL};
const gm_spec *const gm_tplfgpjeqkl6ivg_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplg575kk57c4i8_s[] = {NULL, NULL};
const gm_spec *const gm_tplggcatbkggmn2_s[] = {NULL};
const gm_spec *const gm_tplhakpdnmel75a_s[] = {NULL};
const gm_spec *const gm_tplhcdgfv6kmmph_s[] = {NULL, NULL};
const gm_spec *const gm_tplhdrbi5vdvbe6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhen8m8tu01kk_s[] = {NULL, NULL};
const gm_spec *const gm_tplhiqpct20jd67_s[] = {NULL};
const gm_spec *const gm_tplhl4q6p2b5f92_s[] = {NULL};
const gm_spec *const gm_tplhs7ofk4c8qgg_s[] = {NULL};
const gm_spec *const gm_tpli0sb3qu5c0jn_s[] = {NULL};
const gm_spec *const gm_tpli0v9k7mac3tj_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpli5qk7ba3cmgh_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpli7ci7u4snr8b_s[] = {NULL};
const gm_spec *const gm_tpli7ohq5o5sj5n_s[] = {NULL, NULL};
const gm_spec *const gm_tplidajav2hoc6k_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplims1qainr636_s[] = {NULL};
const gm_spec *const gm_tplirssmhh6k0ov_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplj0gsm7o2gn84_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplj451rojbvr15_s[] = {NULL};
const gm_spec *const gm_tpljbco1er3agg5_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpljbk2s8tv7r8m_s[] = {NULL, NULL};
const gm_spec *const gm_tpljgv7fkm5ld25_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpljolucd3polp5_s[] = {NULL};
const gm_spec *const gm_tpljucl1tv02je2_s[] = {NULL};
const gm_spec *const gm_tplk0jab62rgl3v_s[] = {NULL};
const gm_spec *const gm_tplkd07482m1uv1_s[] = {NULL, NULL};
const gm_spec *const gm_tplkjc5mpc5i80h_s[] = {NULL, NULL};
const gm_spec *const gm_tplkokmqjs81d4g_s[] = {NULL, NULL};
const gm_spec *const gm_tpll6jntfkrhtt4_s[] = {NULL, NULL};
const gm_spec *const gm_tpllaurt6qemv8q_s[] = {NULL};
const gm_spec *const gm_tpllc6r78fq9cl8_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpllcjujjfoc50t_s[] = {NULL};
const gm_spec *const gm_tpllikrj1hgkvih_s[] = {NULL};
const gm_spec *const gm_tpllktsmjqc70bb_s[] = {NULL, NULL};
const gm_spec *const gm_tplloue1uueuiig_s[] = {NULL};
const gm_spec *const gm_tplm02t0g7r3hdp_s[] = {NULL};
const gm_spec *const gm_tplm16s64mnihe4_s[] = {NULL};
const gm_spec *const gm_tplmcmsjqrp0d64_s[] = {NULL};
const gm_spec *const gm_tplmnlel5aohei6_s[] = {NULL};
const gm_spec *const gm_tpln1554he46gkc_s[] = {NULL};
const gm_spec *const gm_tpln2i759e19cgt_s[] = {NULL};
const gm_spec *const gm_tpln8ctpo9hror7_s[] = {NULL};
const gm_spec *const gm_tplncn0njcasr6v_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplnm0o65j76qg0_s[] = {NULL, NULL};
const gm_spec *const gm_tplnmufhmou1ie5_s[] = {NULL};
const gm_spec *const gm_tplp4f8nloo6fdo_s[] = {NULL};
const gm_spec *const gm_tplphhek0ftk4l3_s[] = {NULL};
const gm_spec *const gm_tplq5eond7ctc71_s[] = {NULL};
const gm_spec *const gm_tplqbm80mnhskta_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplqc6j3ejcoft6_s[] = {NULL, NULL};
const gm_spec *const gm_tplqipe054or34v_s[] = {NULL};
const gm_spec *const gm_tplr0qnbmgpa2m5_s[] = {NULL, NULL};
const gm_spec *const gm_tplr87ajinlifq9_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrfgga66o3g9j_s[] = {NULL, NULL};
const gm_spec *const gm_tplrgc9dqk5ofi0_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplrpvalpqjvipe_s[] = {NULL, NULL};
const gm_spec *const gm_tplrspdrqd1dpc8_s[] = {NULL, NULL};
const gm_spec *const gm_tplrtgv8em132rl_s[] = {NULL, NULL};
const gm_spec *const gm_tpls6dj3unub5ff_s[] = {NULL, NULL};
const gm_spec *const gm_tpls6mepptmrufb_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpls7kn7htisa6n_s[] = {NULL};
const gm_spec *const gm_tplsleqso6g0tjq_s[] = {NULL};
const gm_spec *const gm_tplt1qet9kkgdjv_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplt7ak7qgojf4s_s[] = {NULL};
const gm_spec *const gm_tpltpdi9dr9uccc_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpltur94fmrrcmk_s[] = {NULL, NULL};
const gm_spec *const gm_tplu4465vjgoqre_s[] = {NULL};
const gm_spec *const gm_tplud75n1k6o39i_s[] = {NULL};
const gm_spec *const gm_tplumuahjb5m8m8_s[] = {NULL, NULL};
const gm_spec *const gm_tplv8ckuk7p1s8m_s[] = {NULL, NULL};
const gm_spec *const gm_tplv8s8fgl2lggu_s[] = {NULL};
const gm_spec *const gm_tplveaglbhvc5ls_s[] = {NULL};
const gm_spec *const gm_tplvm7e7lfhcheu_s[] = {NULL, NULL};
const gm_tmpl gm_tpl01783i1nc2v3 = {7u, gm_tpl01783i1nc2v3_p, gm_tpl01783i1nc2v3_i, gm_tpl01783i1nc2v3_s};
const gm_tmpl gm_tpl028d8ncdt3eq = {3u, gm_tpl028d8ncdt3eq_p, gm_tpl028d8ncdt3eq_i, gm_tpl028d8ncdt3eq_s};
const gm_tmpl gm_tpl0qlvf3bfgtip = {2u, gm_tpl0qlvf3bfgtip_p, gm_tpl0qlvf3bfgtip_i, gm_tpl0qlvf3bfgtip_s};
const gm_tmpl gm_tpl11g5872m2bht = {3u, gm_tpl11g5872m2bht_p, gm_tpl11g5872m2bht_i, gm_tpl11g5872m2bht_s};
const gm_tmpl gm_tpl14b6qietv6bm = {2u, gm_tpl14b6qietv6bm_p, gm_tpl14b6qietv6bm_i, gm_tpl14b6qietv6bm_s};
const gm_tmpl gm_tpl1esj64hm706h = {2u, gm_tpl1esj64hm706h_p, gm_tpl1esj64hm706h_i, gm_tpl1esj64hm706h_s};
const gm_tmpl gm_tpl1gtefnja08ps = {1u, gm_tpl1gtefnja08ps_p, gm_tpl1gtefnja08ps_i, gm_tpl1gtefnja08ps_s};
const gm_tmpl gm_tpl2bm4b6itkmm6 = {1u, gm_tpl2bm4b6itkmm6_p, gm_tpl2bm4b6itkmm6_i, gm_tpl2bm4b6itkmm6_s};
const gm_tmpl gm_tpl2utldc2k4g4b = {1u, gm_tpl2utldc2k4g4b_p, gm_tpl2utldc2k4g4b_i, gm_tpl2utldc2k4g4b_s};
const gm_tmpl gm_tpl355ags9581ob = {2u, gm_tpl355ags9581ob_p, gm_tpl355ags9581ob_i, gm_tpl355ags9581ob_s};
const gm_tmpl gm_tpl37q9cimrglbm = {2u, gm_tpl37q9cimrglbm_p, gm_tpl37q9cimrglbm_i, gm_tpl37q9cimrglbm_s};
const gm_tmpl gm_tpl3mqfas2fo4ue = {2u, gm_tpl3mqfas2fo4ue_p, gm_tpl3mqfas2fo4ue_i, gm_tpl3mqfas2fo4ue_s};
const gm_tmpl gm_tpl3v2bn2jpabsf = {1u, gm_tpl3v2bn2jpabsf_p, gm_tpl3v2bn2jpabsf_i, gm_tpl3v2bn2jpabsf_s};
const gm_tmpl gm_tpl40ginmgcje1r = {2u, gm_tpl40ginmgcje1r_p, gm_tpl40ginmgcje1r_i, gm_tpl40ginmgcje1r_s};
const gm_tmpl gm_tpl48h8br68c917 = {3u, gm_tpl48h8br68c917_p, gm_tpl48h8br68c917_i, gm_tpl48h8br68c917_s};
const gm_tmpl gm_tpl4i05ieg4a32v = {2u, gm_tpl4i05ieg4a32v_p, gm_tpl4i05ieg4a32v_i, gm_tpl4i05ieg4a32v_s};
const gm_tmpl gm_tpl4kmab8oiki17 = {1u, gm_tpl4kmab8oiki17_p, gm_tpl4kmab8oiki17_i, gm_tpl4kmab8oiki17_s};
const gm_tmpl gm_tpl52abrhccsn8n = {1u, gm_tpl52abrhccsn8n_p, gm_tpl52abrhccsn8n_i, gm_tpl52abrhccsn8n_s};
const gm_tmpl gm_tpl5a82k57h7h7l = {1u, gm_tpl5a82k57h7h7l_p, gm_tpl5a82k57h7h7l_i, gm_tpl5a82k57h7h7l_s};
const gm_tmpl gm_tpl5b7905cihaqk = {1u, gm_tpl5b7905cihaqk_p, gm_tpl5b7905cihaqk_i, gm_tpl5b7905cihaqk_s};
const gm_tmpl gm_tpl5i3t8j31ai9t = {1u, gm_tpl5i3t8j31ai9t_p, gm_tpl5i3t8j31ai9t_i, gm_tpl5i3t8j31ai9t_s};
const gm_tmpl gm_tpl5ib07ttm8l1f = {1u, gm_tpl5ib07ttm8l1f_p, gm_tpl5ib07ttm8l1f_i, gm_tpl5ib07ttm8l1f_s};
const gm_tmpl gm_tpl7net9ifts13e = {1u, gm_tpl7net9ifts13e_p, gm_tpl7net9ifts13e_i, gm_tpl7net9ifts13e_s};
const gm_tmpl gm_tpl80jqm34ojjrn = {3u, gm_tpl80jqm34ojjrn_p, gm_tpl80jqm34ojjrn_i, gm_tpl80jqm34ojjrn_s};
const gm_tmpl gm_tpl8nmc259qeh4g = {2u, gm_tpl8nmc259qeh4g_p, gm_tpl8nmc259qeh4g_i, gm_tpl8nmc259qeh4g_s};
const gm_tmpl gm_tpl8qio6t1f01je = {1u, gm_tpl8qio6t1f01je_p, gm_tpl8qio6t1f01je_i, gm_tpl8qio6t1f01je_s};
const gm_tmpl gm_tpl8un84v07fkn8 = {2u, gm_tpl8un84v07fkn8_p, gm_tpl8un84v07fkn8_i, gm_tpl8un84v07fkn8_s};
const gm_tmpl gm_tpl9cnfdsdh5t3p = {2u, gm_tpl9cnfdsdh5t3p_p, gm_tpl9cnfdsdh5t3p_i, gm_tpl9cnfdsdh5t3p_s};
const gm_tmpl gm_tpl9dqq7pjdmqnl = {1u, gm_tpl9dqq7pjdmqnl_p, gm_tpl9dqq7pjdmqnl_i, gm_tpl9dqq7pjdmqnl_s};
const gm_tmpl gm_tpl9p5406jtlms7 = {1u, gm_tpl9p5406jtlms7_p, gm_tpl9p5406jtlms7_i, gm_tpl9p5406jtlms7_s};
const gm_tmpl gm_tpl9s09hqjpb581 = {6u, gm_tpl9s09hqjpb581_p, gm_tpl9s09hqjpb581_i, gm_tpl9s09hqjpb581_s};
const gm_tmpl gm_tpla67mmq1id2h3 = {7u, gm_tpla67mmq1id2h3_p, gm_tpla67mmq1id2h3_i, gm_tpla67mmq1id2h3_s};
const gm_tmpl gm_tplanqv6irfvtut = {3u, gm_tplanqv6irfvtut_p, gm_tplanqv6irfvtut_i, gm_tplanqv6irfvtut_s};
const gm_tmpl gm_tplaqps986okebj = {2u, gm_tplaqps986okebj_p, gm_tplaqps986okebj_i, gm_tplaqps986okebj_s};
const gm_tmpl gm_tplarvc5ebbsegd = {4u, gm_tplarvc5ebbsegd_p, gm_tplarvc5ebbsegd_i, gm_tplarvc5ebbsegd_s};
const gm_tmpl gm_tplbaqni0b3abqt = {2u, gm_tplbaqni0b3abqt_p, gm_tplbaqni0b3abqt_i, gm_tplbaqni0b3abqt_s};
const gm_tmpl gm_tplbcublle8ivup = {1u, gm_tplbcublle8ivup_p, gm_tplbcublle8ivup_i, gm_tplbcublle8ivup_s};
const gm_tmpl gm_tplcaav01djo2md = {1u, gm_tplcaav01djo2md_p, gm_tplcaav01djo2md_i, gm_tplcaav01djo2md_s};
const gm_tmpl gm_tplcfgu8t9fq299 = {2u, gm_tplcfgu8t9fq299_p, gm_tplcfgu8t9fq299_i, gm_tplcfgu8t9fq299_s};
const gm_tmpl gm_tplcmg4ao6sfu3m = {1u, gm_tplcmg4ao6sfu3m_p, gm_tplcmg4ao6sfu3m_i, gm_tplcmg4ao6sfu3m_s};
const gm_tmpl gm_tplcpp8u5i709mj = {3u, gm_tplcpp8u5i709mj_p, gm_tplcpp8u5i709mj_i, gm_tplcpp8u5i709mj_s};
const gm_tmpl gm_tpld4u3te7g9c5v = {1u, gm_tpld4u3te7g9c5v_p, gm_tpld4u3te7g9c5v_i, gm_tpld4u3te7g9c5v_s};
const gm_tmpl gm_tpld7c5g4bvnev2 = {7u, gm_tpld7c5g4bvnev2_p, gm_tpld7c5g4bvnev2_i, gm_tpld7c5g4bvnev2_s};
const gm_tmpl gm_tpldrfjfgoqe179 = {1u, gm_tpldrfjfgoqe179_p, gm_tpldrfjfgoqe179_i, gm_tpldrfjfgoqe179_s};
const gm_tmpl gm_tplebqthjijvqt0 = {2u, gm_tplebqthjijvqt0_p, gm_tplebqthjijvqt0_i, gm_tplebqthjijvqt0_s};
const gm_tmpl gm_tplegk945imac1h = {1u, gm_tplegk945imac1h_p, gm_tplegk945imac1h_i, gm_tplegk945imac1h_s};
const gm_tmpl gm_tplf2ivserdf4ic = {2u, gm_tplf2ivserdf4ic_p, gm_tplf2ivserdf4ic_i, gm_tplf2ivserdf4ic_s};
const gm_tmpl gm_tplf9crpl3nv17l = {1u, gm_tplf9crpl3nv17l_p, gm_tplf9crpl3nv17l_i, gm_tplf9crpl3nv17l_s};
const gm_tmpl gm_tplh089prn6i5b5 = {8u, gm_tplh089prn6i5b5_p, gm_tplh089prn6i5b5_i, gm_tplh089prn6i5b5_s};
const gm_tmpl gm_tplh2sse9mocm92 = {2u, gm_tplh2sse9mocm92_p, gm_tplh2sse9mocm92_i, gm_tplh2sse9mocm92_s};
const gm_tmpl gm_tplhciekfbsqng7 = {1u, gm_tplhciekfbsqng7_p, gm_tplhciekfbsqng7_i, gm_tplhciekfbsqng7_s};
const gm_tmpl gm_tplhfdokrq767sh = {1u, gm_tplhfdokrq767sh_p, gm_tplhfdokrq767sh_i, gm_tplhfdokrq767sh_s};
const gm_tmpl gm_tplhlt4sff0mrem = {2u, gm_tplhlt4sff0mrem_p, gm_tplhlt4sff0mrem_i, gm_tplhlt4sff0mrem_s};
const gm_tmpl gm_tplhv087vo2q53g = {1u, gm_tplhv087vo2q53g_p, gm_tplhv087vo2q53g_i, gm_tplhv087vo2q53g_s};
const gm_tmpl gm_tpli7hldrrhg7sr = {1u, gm_tpli7hldrrhg7sr_p, gm_tpli7hldrrhg7sr_i, gm_tpli7hldrrhg7sr_s};
const gm_tmpl gm_tplicmhpq9e6sbc = {2u, gm_tplicmhpq9e6sbc_p, gm_tplicmhpq9e6sbc_i, gm_tplicmhpq9e6sbc_s};
const gm_tmpl gm_tplip1v4sd2477s = {1u, gm_tplip1v4sd2477s_p, gm_tplip1v4sd2477s_i, gm_tplip1v4sd2477s_s};
const gm_tmpl gm_tpljgv7fkm5ld25 = {3u, gm_tpljgv7fkm5ld25_p, gm_tpljgv7fkm5ld25_i, gm_tpljgv7fkm5ld25_s};
const gm_tmpl gm_tpljkde9cibn2er = {2u, gm_tpljkde9cibn2er_p, gm_tpljkde9cibn2er_i, gm_tpljkde9cibn2er_s};
const gm_tmpl gm_tplk4i636uhvi9m = {5u, gm_tplk4i636uhvi9m_p, gm_tplk4i636uhvi9m_i, gm_tplk4i636uhvi9m_s};
const gm_tmpl gm_tplk5t5jhqqvnff = {1u, gm_tplk5t5jhqqvnff_p, gm_tplk5t5jhqqvnff_i, gm_tplk5t5jhqqvnff_s};
const gm_tmpl gm_tplkv0rjh54m5gn = {1u, gm_tplkv0rjh54m5gn_p, gm_tplkv0rjh54m5gn_i, gm_tplkv0rjh54m5gn_s};
const gm_tmpl gm_tpll7e7l256ra8m = {1u, gm_tpll7e7l256ra8m_p, gm_tpll7e7l256ra8m_i, gm_tpll7e7l256ra8m_s};
const gm_tmpl gm_tpllcjujjfoc50t = {1u, gm_tpllcjujjfoc50t_p, gm_tpllcjujjfoc50t_i, gm_tpllcjujjfoc50t_s};
const gm_tmpl gm_tpllgrg03l2v74l = {3u, gm_tpllgrg03l2v74l_p, gm_tpllgrg03l2v74l_i, gm_tpllgrg03l2v74l_s};
const gm_tmpl gm_tplm1fuloaqnfv4 = {3u, gm_tplm1fuloaqnfv4_p, gm_tplm1fuloaqnfv4_i, gm_tplm1fuloaqnfv4_s};
const gm_tmpl gm_tplm9hj31tk9ip4 = {1u, gm_tplm9hj31tk9ip4_p, gm_tplm9hj31tk9ip4_i, gm_tplm9hj31tk9ip4_s};
const gm_tmpl gm_tplmebto0o1gmln = {9u, gm_tplmebto0o1gmln_p, gm_tplmebto0o1gmln_i, gm_tplmebto0o1gmln_s};
const gm_tmpl gm_tplmkht37kb7gru = {1u, gm_tplmkht37kb7gru_p, gm_tplmkht37kb7gru_i, gm_tplmkht37kb7gru_s};
const gm_tmpl gm_tpln3iqs8rl9pjm = {3u, gm_tpln3iqs8rl9pjm_p, gm_tpln3iqs8rl9pjm_i, gm_tpln3iqs8rl9pjm_s};
const gm_tmpl gm_tpln5ioe1q518f0 = {1u, gm_tpln5ioe1q518f0_p, gm_tpln5ioe1q518f0_i, gm_tpln5ioe1q518f0_s};
const gm_tmpl gm_tplnjctn3dh4uh8 = {8u, gm_tplnjctn3dh4uh8_p, gm_tplnjctn3dh4uh8_i, gm_tplnjctn3dh4uh8_s};
const gm_tmpl gm_tplnm0o65j76qg0 = {2u, gm_tplnm0o65j76qg0_p, gm_tplnm0o65j76qg0_i, gm_tplnm0o65j76qg0_s};
const gm_tmpl gm_tplnr2qhie4t5ta = {4u, gm_tplnr2qhie4t5ta_p, gm_tplnr2qhie4t5ta_i, gm_tplnr2qhie4t5ta_s};
const gm_tmpl gm_tplntk567ck43t8 = {1u, gm_tplntk567ck43t8_p, gm_tplntk567ck43t8_i, gm_tplntk567ck43t8_s};
const gm_tmpl gm_tplo66949vs5pfo = {2u, gm_tplo66949vs5pfo_p, gm_tplo66949vs5pfo_i, gm_tplo66949vs5pfo_s};
const gm_tmpl gm_tplolnkad3lslng = {1u, gm_tplolnkad3lslng_p, gm_tplolnkad3lslng_i, gm_tplolnkad3lslng_s};
const gm_tmpl gm_tplop2uhngiv88m = {1u, gm_tplop2uhngiv88m_p, gm_tplop2uhngiv88m_i, gm_tplop2uhngiv88m_s};
const gm_tmpl gm_tplppejvmdhpinm = {3u, gm_tplppejvmdhpinm_p, gm_tplppejvmdhpinm_i, gm_tplppejvmdhpinm_s};
const gm_tmpl gm_tplpr87249imr2e = {1u, gm_tplpr87249imr2e_p, gm_tplpr87249imr2e_i, gm_tplpr87249imr2e_s};
const gm_tmpl gm_tplq12pt4e53uj3 = {2u, gm_tplq12pt4e53uj3_p, gm_tplq12pt4e53uj3_i, gm_tplq12pt4e53uj3_s};
const gm_tmpl gm_tplq2990pmh4vlq = {3u, gm_tplq2990pmh4vlq_p, gm_tplq2990pmh4vlq_i, gm_tplq2990pmh4vlq_s};
const gm_tmpl gm_tplqbtvqd3a4g25 = {1u, gm_tplqbtvqd3a4g25_p, gm_tplqbtvqd3a4g25_i, gm_tplqbtvqd3a4g25_s};
const gm_tmpl gm_tplqc6j3ejcoft6 = {2u, gm_tplqc6j3ejcoft6_p, gm_tplqc6j3ejcoft6_i, gm_tplqc6j3ejcoft6_s};
const gm_tmpl gm_tplqfd6psgbs9nh = {1u, gm_tplqfd6psgbs9nh_p, gm_tplqfd6psgbs9nh_i, gm_tplqfd6psgbs9nh_s};
const gm_tmpl gm_tplqhs9rq8p7che = {1u, gm_tplqhs9rq8p7che_p, gm_tplqhs9rq8p7che_i, gm_tplqhs9rq8p7che_s};
const gm_tmpl gm_tplr0qnbmgpa2m5 = {2u, gm_tplr0qnbmgpa2m5_p, gm_tplr0qnbmgpa2m5_i, gm_tplr0qnbmgpa2m5_s};
const gm_tmpl gm_tplr42r2lp0p4d1 = {3u, gm_tplr42r2lp0p4d1_p, gm_tplr42r2lp0p4d1_i, gm_tplr42r2lp0p4d1_s};
const gm_tmpl gm_tplre5cfbnr7ltv = {2u, gm_tplre5cfbnr7ltv_p, gm_tplre5cfbnr7ltv_i, gm_tplre5cfbnr7ltv_s};
const gm_tmpl gm_tplrgc9dqk5ofi0 = {3u, gm_tplrgc9dqk5ofi0_p, gm_tplrgc9dqk5ofi0_i, gm_tplrgc9dqk5ofi0_s};
const gm_tmpl gm_tpls2fio2pf4rdq = {5u, gm_tpls2fio2pf4rdq_p, gm_tpls2fio2pf4rdq_i, gm_tpls2fio2pf4rdq_s};
const gm_tmpl gm_tpls4d1lh9jd2u8 = {1u, gm_tpls4d1lh9jd2u8_p, gm_tpls4d1lh9jd2u8_i, gm_tpls4d1lh9jd2u8_s};
const gm_tmpl gm_tpls92cg1g1s0vs = {6u, gm_tpls92cg1g1s0vs_p, gm_tpls92cg1g1s0vs_i, gm_tpls92cg1g1s0vs_s};
const gm_tmpl gm_tplsf6r3t44km8l = {2u, gm_tplsf6r3t44km8l_p, gm_tplsf6r3t44km8l_i, gm_tplsf6r3t44km8l_s};
const gm_tmpl gm_tplsjsgtuerrig2 = {3u, gm_tplsjsgtuerrig2_p, gm_tplsjsgtuerrig2_i, gm_tplsjsgtuerrig2_s};
const gm_tmpl gm_tplslqhr3ac3ilc = {1u, gm_tplslqhr3ac3ilc_p, gm_tplslqhr3ac3ilc_i, gm_tplslqhr3ac3ilc_s};
const gm_tmpl gm_tplss5b4q9est2j = {7u, gm_tplss5b4q9est2j_p, gm_tplss5b4q9est2j_i, gm_tplss5b4q9est2j_s};
const gm_tmpl gm_tplsvdv91ohcdg6 = {2u, gm_tplsvdv91ohcdg6_p, gm_tplsvdv91ohcdg6_i, gm_tplsvdv91ohcdg6_s};
const gm_tmpl gm_tplt129oa9ve3j7 = {1u, gm_tplt129oa9ve3j7_p, gm_tplt129oa9ve3j7_i, gm_tplt129oa9ve3j7_s};
const gm_tmpl gm_tplt3knh0ehirt7 = {1u, gm_tplt3knh0ehirt7_p, gm_tplt3knh0ehirt7_i, gm_tplt3knh0ehirt7_s};
const gm_tmpl gm_tpltgqv8dvi81j3 = {2u, gm_tpltgqv8dvi81j3_p, gm_tpltgqv8dvi81j3_i, gm_tpltgqv8dvi81j3_s};
const gm_tmpl gm_tpltnai7di796d8 = {2u, gm_tpltnai7di796d8_p, gm_tpltnai7di796d8_i, gm_tpltnai7di796d8_s};
const gm_tmpl gm_tpltntsi389cfqq = {2u, gm_tpltntsi389cfqq_p, gm_tpltntsi389cfqq_i, gm_tpltntsi389cfqq_s};
const gm_tmpl gm_tplu0h8mqm004jg = {1u, gm_tplu0h8mqm004jg_p, gm_tplu0h8mqm004jg_i, gm_tplu0h8mqm004jg_s};
const gm_tmpl gm_tplu3lqf0bugia3 = {1u, gm_tplu3lqf0bugia3_p, gm_tplu3lqf0bugia3_i, gm_tplu3lqf0bugia3_s};
const gm_tmpl gm_tplu7gkm8brh8s9 = {1u, gm_tplu7gkm8brh8s9_p, gm_tplu7gkm8brh8s9_i, gm_tplu7gkm8brh8s9_s};
const gm_tmpl gm_tplup0bf5d2eopf = {1u, gm_tplup0bf5d2eopf_p, gm_tplup0bf5d2eopf_i, gm_tplup0bf5d2eopf_s};
const gm_tmpl gm_tpluuvn3e79ch3o = {1u, gm_tpluuvn3e79ch3o_p, gm_tpluuvn3e79ch3o_i, gm_tpluuvn3e79ch3o_s};
const gm_tmpl gm_tplv3jh8gpmh6o5 = {1u, gm_tplv3jh8gpmh6o5_p, gm_tplv3jh8gpmh6o5_i, gm_tplv3jh8gpmh6o5_s};
const gm_tmpl gm_tplvoc1m9eei9ar = {3u, gm_tplvoc1m9eei9ar_p, gm_tplvoc1m9eei9ar_i, gm_tplvoc1m9eei9ar_s};
const gm_tmpl_piece gm_tpl04hr2npsr626_p[] = {{gm_sub8b9nf0ms2i, 103}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl0euitr9hdia5_p[] = {{gm_sunidvof1bsgr, 32}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl0pd502nvjf7a_p[] = {{gm_sd2g8d0vbj98u, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0u0hke6b77dt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl11g5872m2bht_p[] = {{gm_ssqbjasrp4m5m, 21}, {gm_sr29ed60si4re, 6}, {gm_s3p0rbs9hc3lg, 1}, {gm_sq2cbiau3hhqs, 10}};
const gm_tmpl_piece gm_tpl18roma1gvhpk_p[] = {{gm_sf6chrlv83m77, 21}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1bh0s5ll1m9j_p[] = {{gm_s1dbslfck7laf, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1blafg62e77e_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svnpflkpvd513, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl1dleoebfmvhp_p[] = {{gm_sl58ekc3js5bs, 29}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1f5t4gadpj5n_p[] = {{gm_spj9rva8kb5ar, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1lj3ah7qeq42_p[] = {{gm_slj3uno8bsqk4, 26}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1nu6rmh8q2pa_p[] = {{gm_sls4i30cdmq9s, 25}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_skn9hk67h347k, 7}};
const gm_tmpl_piece gm_tpl1rfj3tqlepqo_p[] = {{gm_se5r6p8tqdo82, 30}, {gm_s0njd7khs134c, 30}};
const gm_tmpl_piece gm_tpl1rl5q0rqbd7p_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s9pdhp63uj9bd, 6}};
const gm_tmpl_piece gm_tpl1vbgcviqausd_p[] = {{gm_som0q53jqvjh3, 4}, {gm_slhllpfip1vpg, 2}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl24fci6dm83eo_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sh540objcvln0, 24}, {gm_sdainihnab59h, 9}, {gm_spn9416h484so, 22}};
const gm_tmpl_piece gm_tpl2cu8a737thpj_p[] = {{gm_svegu6hi5aibp, 39}, {gm_sebnh3ba276b8, 16}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2dnrl9bvc2hf_p[] = {{gm_sdmle2qsm85vh, 10}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl2f9qqcjkh29p_p[] = {{gm_sjid6lq0hib0h, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2jsq89buriv9_p[] = {{gm_safiul2d9a6fl, 13}, {gm_std91rqsr8j0b, 6}};
const gm_tmpl_piece gm_tpl2t32b8pbge3k_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}, {gm_s3i4u8njbi6bh, 4}};
const gm_tmpl_piece gm_tpl3jlrgt0cfgj3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sjeopa747clpb, 3}};
const gm_tmpl_piece gm_tpl3kfnv3qa5itp_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sjfdnh735o7f8, 4}, {gm_srv4dcfccuset, 2}, {gm_srv4dcfccuset, 2}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl3vfd4n54b4lf_p[] = {{gm_s4oil3epcv041, 2}, {gm_sr96sotfab94c, 57}};
const gm_tmpl_piece gm_tpl40ginmgcje1r_p[] = {{gm_sjjhin074uttk, 9}, {gm_sjaapc5hanq0p, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl470f2c4pe1su_p[] = {{gm_shbtdicfd8lcc, 11}, {gm_sinogveu00g7m, 35}};
const gm_tmpl_piece gm_tpl4auv8p2j34k5_p[] = {{gm_s1tqe3mtj6vb1, 7}, {gm_sp4518j1p6r9m, 18}, {gm_sart7dgrh11an, 13}};
const gm_tmpl_piece gm_tpl4c2mfb3cngak_p[] = {{gm_s4a6o0t8isvlm, 16}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl4fsqp48pmnd1_p[] = {{gm_s7g83ihd4jcg1, 34}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl4isjs1bg9fhg_p[] = {{gm_s84lh6to0er2m, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4npct6bth1c7_p[] = {{gm_sqc7sit9ajc3t, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4q85bhnvebi6_p[] = {{gm_skvfkb36fcm53, 8}, {gm_sk754mj3p1el6, 1}, {gm_shdaclsij4ptp, 5}, {gm_sk754mj3p1el6, 1}, {gm_svn5ml3afd65j, 17}};
const gm_tmpl_piece gm_tpl52cv2e94esne_p[] = {{gm_s3bgi1rlb5ne1, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5hraomijgptv_p[] = {{gm_savb5oasie77f, 36}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5j4ccpkfjf0e_p[] = {{gm_s6k4mmivia1qn, 64}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5kgb1tfsut02_p[] = {{gm_spicth2mans91, 43}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5u1243j7rbdp_p[] = {{gm_scdvfuibnc2bu, 10}, {gm_sao4mumvadoct, 3}, {gm_skdp6utdhjvjq, 26}, {gm_s6jmmtcldo3oo, 5}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl60bi48lvp2qn_p[] = {{gm_sh2urbm3ndjnn, 30}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl6qn0lh1bihvs_p[] = {{gm_st9bd6l6qk9pk, 32}, {gm_s0m0qaokk51g0, 3}, {gm_sse2eqafcn21v, 15}, {gm_so974fc87d9or, 9}};
const gm_tmpl_piece gm_tpl7g7g3h6bn28m_p[] = {{gm_s4l676io35g5u, 11}, {gm_sjct5ructi1l6, 25}, {gm_sg9p9tqjtk124, 20}};
const gm_tmpl_piece gm_tpl7jau285qbbrq_p[] = {{gm_s61fo677jojio, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7r51aeh92b80_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_se08n5d1gngu7, 4}, {gm_s966nqk7bt67q, 18}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl7umtk166uvmr_p[] = {{gm_s8oq9c4aac3sc, 51}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl836j8jfosfs0_p[] = {{gm_s6ol9nuggbom0, 25}, {gm_sefm4vafv1a3l, 2}, {gm_skmtrg4599fcv, 6}, {gm_sd6j4u6df2sf6, 12}};
const gm_tmpl_piece gm_tpl8ibqu193m6kd_p[] = {{gm_s1vidbqnhgsdd, 30}, {gm_sl39pktlmgtl2, 18}};
const gm_tmpl_piece gm_tpl8ocve2bpsu72_p[] = {{gm_semhbv8seph85, 20}, {gm_sgur19lpnttci, 6}};
const gm_tmpl_piece gm_tpl8ro9atn5p92f_p[] = {{gm_st28rv7m1lueb, 8}, {gm_sq9lne9r5j3u2, 7}, {gm_snd69jrnj9kdn, 41}};
const gm_tmpl_piece gm_tpl8v9uhia7uc1b_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s09tkid4cqjmm, 61}};
const gm_tmpl_piece gm_tpl97n87h3pcva1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_soscrlodichin, 66}};
const gm_tmpl_piece gm_tpl9aakii48cq8t_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl9qchhbq9qlbm_p[] = {{gm_sltjg0sbhbo73, 12}, {gm_s86js8lt7ibda, 47}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpla40c8v3ugupi_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s2k10bppjct5i, 10}};
const gm_tmpl_piece gm_tpla8nvlakostko_p[] = {{gm_sltao39ib9870, 5}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplao1juqpqjfv9_p[] = {{gm_s7d1996rqhrdg, 8}, {gm_ssj9o3d4o7kbv, 42}};
const gm_tmpl_piece gm_tplbhr53qk9g6ch_p[] = {{gm_sdhlphf1ucpbo, 17}, {gm_sg5gdnrith2i6, 2}, {gm_spdkbvjffkg4b, 10}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplbo11j4rgqkb3_p[] = {{gm_s0021gvebcdc4, 8}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplbo3vrh9egnst_p[] = {{gm_s1sspofc2u3bb, 36}, {gm_s0b795193rvs2, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplc8kkdoja48ii_p[] = {{gm_spg9vuapom9qd, 10}, {gm_st6hj8v0h80gt, 5}, {gm_svkkls864r4t4, 29}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplcfgu8t9fq299_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_saq0ier99o235, 34}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplcum50jbi7oqd_p[] = {{gm_s9h5rbrpdfo3a, 13}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}};
const gm_tmpl_piece gm_tpld3o5iqghffqq_p[] = {{gm_sahahh1a40c5c, 36}, {gm_s7c8ep4trp7bk, 6}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpld611fjclu2tb_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_snset5tb694as, 14}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplde4760b0jcjn_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_scaoagismk27j, 17}, {gm_sfn640udk6pjn, 18}};
const gm_tmpl_piece gm_tpldiv6dh0or1km_p[] = {{gm_siamquc19uikr, 1}, {gm_sao4mumvadoct, 3}, {gm_s3p0rbs9hc3lg, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldnca4vvdfaim_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_s4pv32nkh7r2r, 10}, {gm_sg5gdnrith2i6, 2}, {gm_sbtq9nj91tefv, 9}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tple7ipevcaonst_p[] = {{gm_siv9ut075cfnh, 19}, {gm_s0m0qaokk51g0, 3}, {gm_sosa5l0k6d34c, 14}, {gm_s0m0qaokk51g0, 3}, {gm_snkldl7hr4htt, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplett0du8rhujl_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplf9crpl3nv17l_p[] = {{gm_s2bomb7n83hrh, 13}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplff72i6ku4gld_p[] = {{gm_sauf6ibu7mnba, 4}, {gm_s7c9tkfjfc169, 25}, {gm_s73vt0nuu7890, 27}};
const gm_tmpl_piece gm_tplfmqnc0q3nc41_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_slhsp4invn4vh, 6}, {gm_s1suv7j29n0ea, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfr6nl2m52h19_p[] = {{gm_sjqjrfqdmp9ao, 6}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplg7ocbg8djuig_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2u5posfkbgnq, 1}};
const gm_tmpl_piece gm_tplgj9d3igk4i62_p[] = {{gm_seh85cpcgte1u, 56}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplgldsm5csp2ge_p[] = {{gm_s88gcihrgf5os, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplgp08d1iih1si_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s06sbklusedgl, 4}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_s6s4ngfaj87vv, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplh1ftcjvggl75_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_safocgft4v9qg, 21}, {gm_sr4qbrk6tlgaa, 0}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplhdb29uo8rm6j_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smk9p6gbbjn5j, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhdf2rggj8gn6_p[] = {{gm_sd3a1d85elk1a, 18}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplhdrbi5vdvbe6_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sl7cl2p91o7b5, 54}, {gm_sh9g09icusqpu, 13}, {gm_sc8v94psr8v3s, 20}};
const gm_tmpl_piece gm_tplhp4k6h527j3k_p[] = {{gm_ssqmgnf1snsdj, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpli08vvf1bckj4_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpli5qk7ba3cmgh_p[] = {{gm_sf2hrfao4mi08, 28}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplj3bqjm2hv786_p[] = {{gm_suff456m9tthn, 5}, {gm_sspb2rj2e032s, 12}, {gm_s7vt7hgga3uq7, 6}, {gm_s55ncecttah5f, 68}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplj3vfuklvht3e_p[] = {{gm_siamquc19uikr, 1}, {gm_sphmte453j9c2, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplj6cku46nvkj5_p[] = {{gm_sak3h3rlsvn4o, 9}, {gm_s2e8f3kbqd64n, 33}, {gm_s8smqaa2ks5mb, 8}, {gm_sltejl1fekbag, 5}, {gm_svq539fg740gg, 6}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpljbk2s8tv7r8m_p[] = {{gm_s2u5posfkbgnq, 1}, {gm_s39mljh669qgl, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljepepmhj12uk_p[] = {{gm_sph7b9vbs2blm, 97}, {gm_s2q18esn6v4q4, 16}};
const gm_tmpl_piece gm_tpljolucd3polp5_p[] = {{gm_s5pra70i8o734, 13}, {gm_sh1bhfq1aiqkg, 5}};
const gm_tmpl_piece gm_tpljt2av4h7c132_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s5r4hcdoqsklk, 52}};
const gm_tmpl_piece gm_tpljucl1tv02je2_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_su4aje74nkg3o, 50}};
const gm_tmpl_piece gm_tpllak8uc09ui7v_p[] = {{gm_scon24vlgg660, 14}, {gm_s7hkl5mqa15gm, 4}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplld9eu0oenqb7_p[] = {{gm_smooaouqmm8dj, 1}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sb895t6tk3m9h, 5}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplllolcurrktr6_p[] = {{gm_st28rv7m1lueb, 8}, {gm_sso11c17kdal7, 34}};
const gm_tmpl_piece gm_tpllnpq25q3a5a4_p[] = {{gm_s25jkl4c6n8uo, 3}, {gm_smooaouqmm8dj, 1}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tplm02t0g7r3hdp_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_ss4337v5p4tj3, 4}};
const gm_tmpl_piece gm_tplm4g02ceml4qq_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sao4mumvadoct, 3}};
const gm_tmpl_piece gm_tplmg7sb8gq6o3a_p[] = {{gm_ssqciuageol45, 22}, {gm_s4bf0cndbl9lv, 2}};
const gm_tmpl_piece gm_tplmt4a97qd5cta_p[] = {{gm_s16dlpkbbl1iu, 9}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpln1d9amhhlm2o_p[] = {{gm_s82d2namrcvs3, 16}, {gm_sk2oomiuvp44g, 5}, {gm_s18e8dmribdb3, 6}, {gm_sgfqei77bsia8, 3}, {gm_scs1evojsik8q, 3}, {gm_sdugj3qbhl84q, 4}, {gm_st52k2850n5r5, 4}, {gm_scs1evojsik8q, 3}, {gm_sdugj3qbhl84q, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpln3j86kdpqd7a_p[] = {{gm_ss3tu1f38tkcj, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnlqa25lecq48_p[] = {{gm_sqf5m57l1ua5d, 26}, {gm_snvncjka7ph6m, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tploik9nhlf98dm_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_scaoagismk27j, 17}, {gm_s6n2mkqhnsjpk, 9}, {gm_splvrmi68lqi3, 110}};
const gm_tmpl_piece gm_tplokvovhsdbec1_p[] = {{gm_skem4050p6ec1, 12}, {gm_si2ks4lbjbojr, 21}};
const gm_tmpl_piece gm_tplolonhuuitsj2_p[] = {{gm_s0u47ivcj4oar, 7}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tplopmhgmch9jsj_p[] = {{gm_s26o5frgr2hds, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplovoda71kp04v_p[] = {{gm_s5s0ahr8bl55p, 11}, {gm_s43vlgrackeg9, 16}, {gm_saefgd8cv1aea, 19}};
const gm_tmpl_piece gm_tplpa402pkgji4o_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_slk4m2cppcp75, 22}, {gm_srgqm2jeibjrm, 15}, {gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_sja1nsq0b10to, 15}};
const gm_tmpl_piece gm_tplpj1vfgivuj13_p[] = {{gm_sqaek8776r3c5, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplq5eond7ctc71_p[] = {{gm_sql9r2b8fvivt, 9}, {gm_s6mmuahmmssv6, 16}};
const gm_tmpl_piece gm_tplq5m29vuvogu6_p[] = {{gm_scggk20ev553e, 27}, {gm_s23nh5dll9e7l, 13}, {gm_slgmqgkioa4u6, 2}, {gm_si2ih874n1gou, 9}};
const gm_tmpl_piece gm_tplr42r2lp0p4d1_p[] = {{gm_sap058neht0gj, 29}, {gm_s0m0qaokk51g0, 3}, {gm_sl1a3p7pocs82, 14}, {gm_s959ni36b80a4, 3}};
const gm_tmpl_piece gm_tplrgtnfea81qcj_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svhavo13qha5k, 3}, {gm_s1asl1e1tvb0k, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_sp02qqgucmpt7, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplrh70572i8ko0_p[] = {{gm_somon4mdq0gpj, 23}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrtd64pk59l9s_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls6cg1uub8gfo_p[] = {{gm_snh0sl2cdagdn, 12}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplsgm949s33v8m_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s05qp4ie7rju8, 83}};
const gm_tmpl_piece gm_tplshqe0v39oc52_p[] = {{gm_sajhum9b4nr96, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsjtf9pg2ergu_p[] = {{gm_sm55k23067j17, 15}, {gm_s554r118mfcao, 33}};
const gm_tmpl_piece gm_tplsnlr78cvfrao_p[] = {{gm_snhmu20ccir10, 15}, {gm_s66k76ki3e7an, 21}};
const gm_tmpl_piece gm_tplspitfnqc8il0_p[] = {{gm_s504h3n407ncq, 14}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsrmv18emggok_p[] = {{gm_sg7h8lcattjoq, 12}, {gm_slbfl8l7n523s, 6}, {gm_sgfqei77bsia8, 3}, {gm_stuutd7nfq21h, 2}, {gm_sqrv3igf39742, 5}};
const gm_tmpl_piece gm_tplssaa10hmu9hg_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpltlq1bga4cgul_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_spm33surstj1l, 7}, {gm_svv9dg17rf923, 19}, {gm_sg5gdnrith2i6, 2}, {gm_sjcm18p35o9rq, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplu9669cm9mqja_p[] = {{gm_secrjke11f3ph, 12}, {gm_sm7s66sg1itc1, 3}, {gm_som0q53jqvjh3, 4}, {gm_schn9bp2k5kqo, 46}, {gm_sm77ovo2kgv5k, 41}, {gm_sl1a3p7pocs82, 14}, {gm_smpg2ulm74cim, 8}, {gm_sr4qbrk6tlgaa, 0}, {gm_so25i3en68imc, 26}, {gm_sci406m9tkvjp, 31}};
const gm_tmpl_piece gm_tplu9j09sf50vch_p[] = {{gm_se100h2tovcbn, 22}, {gm_snukl6jqep6jf, 3}, {gm_snukl6jqep6jf, 3}, {gm_snukl6jqep6jf, 3}, {gm_s9oakbeeaoml0, 5}};
const gm_tmpl_piece gm_tplua69gir871ue_p[] = {{gm_supi6mhbcvtna, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplue2kdcikgcof_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2u5posfkbgnq, 1}, {gm_s2u5posfkbgnq, 1}, {gm_s2u5posfkbgnq, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplugrpoiqe5r59_p[] = {{gm_snomh93h7tumv, 13}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpluh0hed6nj59d_p[] = {{gm_siamquc19uikr, 1}, {gm_s4kuq0o3l6f7d, 10}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplv1shkj7l87mc_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_s2k1ajrnodb02, 22}};
const gm_tmpl_piece gm_tplvdft4iatcp17_p[] = {{gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvj9n0kinsqlj_p[] = {{gm_savi5cfvaqp3a, 14}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplvlqrdo11rh5u_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2urait735ofq, 4}, {gm_svjffj72141sf, 5}};
const gm_tmpl_piece gm_tplvpjd91cp2l7g_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplvq03d5skib28_p[] = {{gm_sb2rimopi40u7, 38}, {gm_s7veagc48806u, 40}};
const gm_tmpl_piece gm_tplvsi2nj3fl777_p[] = {{gm_sa15idp716r2q, 11}, {gm_shi1bosemf4bj, 16}, {gm_s7ttf3rcflp0d, 4}};
const gm_type gm_ty929lennfd3 = {.size = 1, .align = 1, .kind = GM_K_BOOL};
const gm_type gm_ty929lennfd3;
const gm_type gm_tyo89coao8kc = {.size = 1, .align = 1, .name = "Mt", .kind = GM_K_UNION, .nvariants = 11, .variants = gm_tyo89coao8kc_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tyo89coao8kc;
const gm_variant gm_tyg63o53ar52_v[] = {{"Convert", 0, NULL}, {"Trunc", 1, NULL}, {"Narrow", 2, NULL}, {"Round", 3, NULL}, {"Floor", 4, NULL}, {"Ceil", 5, NULL}, {"Checked", 6, NULL}, {"Sat", 7, NULL}, {"Bits", 8, NULL}, {"Cast", 9, NULL}, {"Addr", 10, NULL}, {"PtrAdd", 11, NULL}, {"PtrSub", 12, NULL}, {"PtrDiff", 13, NULL}, {"ToPtr", 14, NULL}, {"Tag", 15, NULL}, {"FromTag", 16, NULL}, {"Min", 17, NULL}, {"Max", 18, NULL}, {"Clamp", 19, NULL}, {"Abs", 20, NULL}, {"AbsDiff", 21, NULL}, {"Pow", 22, &gm_tyehhdtpeti1}, {"IsNan", 23, NULL}, {"IsInf", 24, NULL}, {"IsFinite", 25, NULL}, {"SignBit", 26, NULL}, {"Sqrt", 27, NULL}, {"Fma", 28, NULL}, {"Clz", 29, NULL}, {"Ctz", 30, NULL}, {"Popcount", 31, NULL}, {"Bswap", 32, NULL}, {"Rotl", 33, NULL}, {"Rotr", 34, NULL}, {"Bitreverse", 35, NULL}, {"BlackBox", 36, NULL}, {"Get", 37, NULL}, {"GetPtr", 38, NULL}, {"First", 39, NULL}, {"Last", 40, NULL}, {"LaneEq", 41, NULL}, {"LaneNe", 42, NULL}, {"LaneLt", 43, NULL}, {"LaneLe", 44, NULL}, {"LaneGt", 45, NULL}, {"LaneGe", 46, NULL}, {"ReduceSum", 47, NULL}, {"ReduceMin", 48, NULL}, {"ReduceMax", 49, NULL}, {"MaskAll", 50, NULL}, {"MaskAny", 51, NULL}, {"MaskCount", 52, NULL}, {"MaskFirst", 53, NULL}, {"Select", 54, NULL}, {"LaneMin", 55, NULL}, {"LaneMax", 56, NULL}, {"LaneAbs", 57, NULL}, {"LaneConvert", 58, NULL}, {"LaneMap", 59, &gm_tyasplg81cl8}, {"Shuffle", 60, &gm_tyjmccqdb90f}, {"Swizzle", 61, NULL}, {"VecLoad", 62, NULL}, {"VecStore", 63, NULL}, {"CstrLen", 64, NULL}, {"Assert", 65, NULL}, {"Hash", 66, NULL}, {"Unreachable", 67, NULL}, {"AtomicLoad", 68, NULL}, {"AtomicStore", 69, NULL}, {"AtomicSwap", 70, NULL}, {"AtomicCas", 71, NULL}, {"AtomicRmw", 72, &gm_tyov4e3mbi0f}, {"Fence", 73, NULL}, {"VolatileLoad", 74, NULL}, {"VolatileStore", 75, NULL}, {"Sys", 76, &gm_tytje7cegoml}, {"Fiber", 77, NULL}, {"HeapAlloc", 78, NULL}, {"HeapFree", 79, NULL}, {"HeapRemap", 80, NULL}, {"HeapPart", 81, NULL}, {"HeapPartEnd", 82, NULL}, {"HeapPartsEnd", 83, NULL}, {"AllocTag", 84, NULL}, {"AllocCheck", 85, NULL}, {"CopyElems", 86, NULL}, {"Asm", 87, &gm_ty0lfe1s2pin}, {"StaticAssert", 88, &gm_ty467d5cm1d5}, {"InstanceDefault", 89, &gm_ty467d5cm1d5}, {"Cover", 90, &gm_ty467d5cm1d5}};
const gm_variant gm_tyov4e3mbi0f_v[] = {{"Add", 0, NULL}, {"Sub", 1, NULL}, {"And", 2, NULL}, {"Or", 3, NULL}, {"Xor", 4, NULL}, {"Max", 5, NULL}, {"Min", 6, NULL}};
const uint32_t gm_tpl028d8ncdt3eq_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl09kglfpefe8i_i[] = {0u};
const uint32_t gm_tpl0lbbjeb2vhti_i[] = {0u};
const uint32_t gm_tpl1b6i0i4ofgst_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl1c171lb88cdd_i[] = {0u, 1u};
const uint32_t gm_tpl1gtefnja08ps_i[] = {0u};
const uint32_t gm_tpl1iblbr9u646o_i[] = {0u};
const uint32_t gm_tpl1na3pd9egd42_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl20a4acojo21c_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl23mh8eh9cef6_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl2bm4b6itkmm6_i[] = {0u};
const uint32_t gm_tpl2d8hdhnr24pd_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl3072uo9s1dtn_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl34lim186g0fm_i[] = {0u};
const uint32_t gm_tpl36bd3ievounm_i[] = {0u};
const uint32_t gm_tpl398tmjigf269_i[] = {0u};
const uint32_t gm_tpl3g6m615e5f14_i[] = {0u, 1u};
const uint32_t gm_tpl45g4k55r77bt_i[] = {0u};
const uint32_t gm_tpl48h8br68c917_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl4gs3p00joms4_i[] = {0u, 1u};
const uint32_t gm_tpl4mli0f9rjihf_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl4u6a7su34sch_i[] = {0u};
const uint32_t gm_tpl52qe1v3f7tr8_i[] = {0u, 1u};
const uint32_t gm_tpl57cbaklhraah_i[] = {0u, 1u};
const uint32_t gm_tpl59iq1fkasntv_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpl59r7h6035548_i[] = {0u, 1u};
const uint32_t gm_tpl5o8dcpa0ctot_i[] = {0u, 1u};
const uint32_t gm_tpl5st0uuf0quab_i[] = {0u};
const uint32_t gm_tpl5sv1c5aseav3_i[] = {0u, 1u};
const uint32_t gm_tpl5u1243j7rbdp_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl63iuq3je4sbr_i[] = {0u};
const uint32_t gm_tpl65nnuqtjd24o_i[] = {0u};
const uint32_t gm_tpl6ilgcn878l74_i[] = {0u, 1u};
const uint32_t gm_tpl6nq0lpkkblpc_i[] = {0u};
const uint32_t gm_tpl6vpun0o009om_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl75bcbum1ntsg_i[] = {0u};
const uint32_t gm_tpl7cdu91hhs7rd_i[] = {0u};
const uint32_t gm_tpl7eeir95ujdvn_i[] = {0u};
const uint32_t gm_tpl7g7g3h6bn28m_i[] = {0u, 1u};
const uint32_t gm_tpl7medmjmlvos1_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl7q5nkhpklqbs_i[] = {0u, 1u};
const uint32_t gm_tpl83abvjjf3qd1_i[] = {0u, 1u};
const uint32_t gm_tpl85p2q6ermgga_i[] = {0u};
const uint32_t gm_tpl86cip41cbf58_i[] = {0u};
const uint32_t gm_tpl8iuhrj726dhf_i[] = {0u};
const uint32_t gm_tpl91bl78hu4igt_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl94ei7rae9si2_i[] = {0u};
const uint32_t gm_tpl955dep3t38r6_i[] = {0u};
const uint32_t gm_tpl96b8aktnf8jh_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl98etevndg0cj_i[] = {0u};
const uint32_t gm_tpl9h9af6kus46t_i[] = {0u, 1u};
const uint32_t gm_tpl9j9ok1j4nn18_i[] = {0u, 1u};
const uint32_t gm_tpl9jr09voqi3gh_i[] = {0u, 1u};
const uint32_t gm_tpl9qg0hlqqke7e_i[] = {0u};
const uint32_t gm_tpl9s09hqjpb581_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpla15qb3qedeuc_i[] = {0u};
const uint32_t gm_tplahe2bplk207i_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbahlus43pmvm_i[] = {0u, 1u};
const uint32_t gm_tplbckmr0j4aknj_i[] = {0u};
const uint32_t gm_tplbg97dugo9otc_i[] = {0u};
const uint32_t gm_tplbn5t5stpvru2_i[] = {0u};
const uint32_t gm_tplbndaeg2jut2s_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplbne5c6lug6q5_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbr0fi0201tmv_i[] = {0u};
const uint32_t gm_tplbsca6gthghjf_i[] = {0u};
const uint32_t gm_tplbtbg1u9fmcqq_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplc3kt858jk6jp_i[] = {0u, 1u};
const uint32_t gm_tplcaav01djo2md_i[] = {0u};
const uint32_t gm_tplcic56vj3l629_i[] = {0u};
const uint32_t gm_tplcl8es85s6qrs_i[] = {0u};
const uint32_t gm_tplcq107msa8ktd_i[] = {0u};
const uint32_t gm_tpld0t14m1fld0p_i[] = {0u, 1u, 2u};
const uint32_t gm_tplda38mm1025ge_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpldff5gvnhne6f_i[] = {0u, 1u, 2u};
const uint32_t gm_tpldjbe17jhbkpg_i[] = {0u, 1u};
const uint32_t gm_tpldrfjfgoqe179_i[] = {0u};
const uint32_t gm_tpldti7tgsj3l9q_i[] = {0u, 1u};
const uint32_t gm_tple2rp5rj93mkj_i[] = {0u};
const uint32_t gm_tple4upi9cflnq6_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplei8v65ors6jc_i[] = {0u, 1u};
const uint32_t gm_tplel5vi27dtinh_i[] = {0u, 1u};
const uint32_t gm_tpleoop2177apvc_i[] = {0u, 1u};
const uint32_t gm_tplf4oacobin5qk_i[] = {0u};
const uint32_t gm_tplf8er2klne616_i[] = {0u};
const uint32_t gm_tplfc08pcq9dhq6_i[] = {0u, 1u};
const uint32_t gm_tplfeqb8rpdovoi_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplffkq5ue6h7rm_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tplg7bh9jeid72i_i[] = {0u};
const uint32_t gm_tplg7ta3eq2mntt_i[] = {0u, 1u};
const uint32_t gm_tplgcrr0tu9874k_i[] = {0u};
const uint32_t gm_tplgemvjdfjljaa_i[] = {0u, 1u};
const uint32_t gm_tplgs2l60s65hm3_i[] = {0u};
const uint32_t gm_tplgvbr3vejj74c_i[] = {0u, 1u};
const uint32_t gm_tplh0kdp5708tgq_i[] = {0u};
const uint32_t gm_tplh7231rl9trm2_i[] = {0u, 1u, 2u};
const uint32_t gm_tplhjefu2ek0n21_i[] = {0u};
const uint32_t gm_tplhn9hprqs819d_i[] = {0u};
const uint32_t gm_tplhon5g1o0vuqi_i[] = {0u, 1u};
const uint32_t gm_tplhu7i2tvvfh15_i[] = {0u, 1u, 2u};
const uint32_t gm_tpli8i2223b0cge_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplie81jau63n6g_i[] = {0u};
const uint32_t gm_tplirssmhh6k0ov_i[] = {0u, 1u, 2u};
const uint32_t gm_tplj8iadiucj6so_i[] = {0u};
const uint32_t gm_tplj92mk62u70db_i[] = {0u};
const uint32_t gm_tpljhar6jmbtsst_i[] = {0u};
const uint32_t gm_tpljicvo0ni8aba_i[] = {0u};
const uint32_t gm_tplk1bfcgi2onam_i[] = {0u};
const uint32_t gm_tplk34ojqiaho84_i[] = {0u};
const uint32_t gm_tplk5o80h990o81_i[] = {0u};
const uint32_t gm_tplk5t5jhqqvnff_i[] = {0u};
const uint32_t gm_tplk83cf3bpuiqb_i[] = {0u};
const uint32_t gm_tplkkvn546crm4n_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplkv6ui0mqvq2g_i[] = {0u, 1u, 2u};
const uint32_t gm_tplld08lp5kl07i_i[] = {0u};
const uint32_t gm_tpllvdurmh7ms7p_i[] = {0u};
const uint32_t gm_tplm2m182mt5ljj_i[] = {0u};
const uint32_t gm_tplm3f7baid20me_i[] = {0u, 1u};
const uint32_t gm_tplm8j5ofcfkkns_i[] = {0u, 1u};
const uint32_t gm_tplmf3sceb1v6sh_i[] = {0u, 1u, 2u};
const uint32_t gm_tplmtg92v4cesud_i[] = {0u};
const uint32_t gm_tpln1554he46gkc_i[] = {0u};
const uint32_t gm_tpln3pn1n1dh0up_i[] = {0u};
const uint32_t gm_tpln8ctpo9hror7_i[] = {0u};
const uint32_t gm_tplnitaca1dp5li_i[] = {0u, 1u};
const uint32_t gm_tplnpsujb9ujp8r_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplnqsd884dfb2a_i[] = {0u, 1u};
const uint32_t gm_tplnutbsbls06ko_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplo4mr4l55q97r_i[] = {0u, 1u};
const uint32_t gm_tploj0vopi0n43l_i[] = {0u};
const uint32_t gm_tploj4uaptg6qnk_i[] = {0u, 1u};
const uint32_t gm_tplomf18g3j9if3_i[] = {0u};
const uint32_t gm_tplotost4gd8bha_i[] = {0u, 1u};
const uint32_t gm_tplppejvmdhpinm_i[] = {0u, 1u, 2u};
const uint32_t gm_tplq11vafeh61qd_i[] = {0u};
const uint32_t gm_tplqf2cda88og0i_i[] = {0u, 1u};
const uint32_t gm_tplqfgvjo31nom3_i[] = {0u, 1u, 2u};
const uint32_t gm_tplqhs9rq8p7che_i[] = {0u};
const uint32_t gm_tplqqp2n2j62fgo_i[] = {0u, 1u};
const uint32_t gm_tplqrq50fficqgg_i[] = {0u, 1u};
const uint32_t gm_tplqs444tiucf98_i[] = {0u};
const uint32_t gm_tplr56bnbeufpod_i[] = {0u, 1u};
const uint32_t gm_tplrcurrnquacuf_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplrffp652tkgo2_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplrfgga66o3g9j_i[] = {0u, 1u};
const uint32_t gm_tplrivm1rlf1ps3_i[] = {0u, 1u};
const uint32_t gm_tplrp4haaemeqja_i[] = {0u, 1u, 2u};
const uint32_t gm_tplrspdrqd1dpc8_i[] = {0u, 1u};
const uint32_t gm_tpls3fe84n8lo7i_i[] = {0u, 1u};
const uint32_t gm_tpls4d220l28nlk_i[] = {0u};
const uint32_t gm_tpls5b11sf5gq9o_i[] = {0u};
const uint32_t gm_tpls8abg4ls1vh6_i[] = {0u, 1u};
const uint32_t gm_tplsbregmem9vqn_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplsf1c5t6qt3u3_i[] = {0u};
const uint32_t gm_tplsiiifs0eedvi_i[] = {0u, 1u};
const uint32_t gm_tplsjtf9pg2ergu_i[] = {0u};
const uint32_t gm_tplso01g2paq6o6_i[] = {0u, 1u};
const uint32_t gm_tplt5hu85fc8epn_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpltc341vi3mg7c_i[] = {0u};
const uint32_t gm_tpltpd3ap2ql1ip_i[] = {0u, 1u};
const uint32_t gm_tplts0sr46c58jl_i[] = {0u};
const uint32_t gm_tplu7oi9kuo0adg_i[] = {0u};
const uint32_t gm_tplubod389iot6h_i[] = {0u};
const uint32_t gm_tpluc9sbr66n218_i[] = {0u, 1u, 2u};
const uint32_t gm_tplugmq0iksatjg_i[] = {0u};
const uint32_t gm_tpluhfd3hvppdji_i[] = {0u, 1u};
const uint32_t gm_tplut4ib9ov72oe_i[] = {0u};
const uint32_t gm_tpluttgpct24aib_i[] = {0u};
const uint32_t gm_tplv516qd7l6o3q_i[] = {0u, 1u, 2u};
const uint32_t gm_tplvf2bf6hftf4i_i[] = {0u, 1u};
const uint32_t gm_tplviqo6u6r0sr3_i[] = {0u, 1u};
const uint32_t gm_tplvj2lddfm3egc_i[] = {0u, 1u};
const uint32_t gm_tplvkf7arb107q2_i[] = {0u};
const uint8_t gm_c0on8osiuo6[5] __attribute__((aligned(1))) = {102,97,108,115,101};
const uint8_t gm_c10ffsrgt1k[5] __attribute__((aligned(1))) = {105,105,105,105,58};
const uint8_t gm_c15t4vjjvd3[9] __attribute__((aligned(1))) = {45,45,98,97,99,107,101,110,100};
const uint8_t gm_c19iqgl1kki[8] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108};
const uint8_t gm_c1fmjj3efs7[6] __attribute__((aligned(1))) = {114,101,116,117,114,110};
const uint8_t gm_c28e6r6fc17[3] __attribute__((aligned(1))) = {102,111,114};
const uint8_t gm_c36i5rc178k[4] __attribute__((aligned(1))) = {105,49,50,56};
const uint8_t gm_c3ph1hic9nf[16] __attribute__((aligned(16))) = {92,92,92,92,92,92,92,92,92,92,92,92,92,92,92,92};
const uint8_t gm_c4b4noc2csc[8] __attribute__((aligned(1))) = {114,101,115,116,114,105,99,116};
const uint8_t gm_c4h83dtiv0q[12] __attribute__((aligned(1))) = {103,109,95,115,112,97,110,95,116,117,114,110};
const uint8_t gm_c4nhqjvavdg[14] __attribute__((aligned(1))) = {103,109,95,110,116,95,99,104,101,99,107,95,102,110};
const uint8_t gm_c4oqdlpr0fi[17] __attribute__((aligned(1))) = {103,109,95,99,108,95,102,111,114,107,95,117,110,108,111,99,107};
const uint8_t gm_c5412p6ojr1[10] __attribute__((aligned(1))) = {103,109,95,114,116,95,97,114,103,115};
const uint8_t gm_c54rrtrba0i[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,118,105,101,119};
const uint8_t gm_c56c7p6ctjo[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,111,95,99};
const uint8_t gm_c5ehgcl5vds[13] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,112,111,111,108};
const uint8_t gm_c5hur80rrks[15] __attribute__((aligned(1))) = {98,111,111,108,45,99,111,109,112,97,114,105,115,111,110};
const uint8_t gm_c5j2v3315hp[4] __attribute__((aligned(1))) = {108,105,110,116};
const uint8_t gm_c6ej0m90bf0[5] __attribute__((aligned(1))) = {102,102,102,58,102};
const uint8_t gm_c6j8kar54p4[2] __attribute__((aligned(1))) = {99,99};
const uint8_t gm_c6lbmr3n42d[16] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,119,114,105,116,101,95,105,110};
const uint8_t gm_c6qigh0sfdu[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,105,101,119,95,108,111,97,100,95,115,98};
const uint8_t gm_c73nfhljl7i[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,118,97,108,117,101};
const uint8_t gm_c741neqb2fg[3] __attribute__((aligned(1))) = {112,116,114};
const uint8_t gm_c7h71gauv3n[6] __attribute__((aligned(1))) = {99,117,114,115,111,114};
const uint8_t gm_c81sn2k9g0l[6] __attribute__((aligned(1))) = {45,45,116,105,109,101};
const uint8_t gm_c86qumbhp05[41] __attribute__((aligned(1))) = {104,111,119,32,116,111,32,112,114,105,110,116,32,100,105,97,103,110,111,115,116,105,99,115,32,40,100,101,102,97,117,108,116,58,32,104,117,109,97,110,41};
const uint8_t gm_c8c9mkfb6kh[10] __attribute__((aligned(1))) = {103,109,95,102,115,95,114,101,97,100};
const uint8_t gm_c8ga70gtg9s[5] __attribute__((aligned(1))) = {105,105,105,58,105};
const uint8_t gm_c8h2j76ib2q[7] __attribute__((aligned(1))) = {103,109,95,99,111,110,116};
const uint8_t gm_c8mpht5ip9j[4] __attribute__((aligned(1))) = {105,105,58,105};
const uint8_t gm_c96avl5dceo[4] __attribute__((aligned(1))) = {105,105,105,58};
const uint8_t gm_c9fg76qu23u[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,97,114,107,115};
const uint8_t gm_c9h924ckf95[4] __attribute__((aligned(1))) = {84,101,115,116};
const uint8_t gm_c9sava4p9nk[17] __attribute__((aligned(1))) = {103,109,95,97,108,116,115,116,97,99,107,95,107,101,121,101,100};
const uint8_t gm_ca35snn50g6[4] __attribute__((aligned(1))) = {100,111,101,115};
const uint8_t gm_ca4b14njec4[59] __attribute__((aligned(1))) = {115,101,116,32,116,104,101,32,108,101,118,101,108,32,111,102,32,114,117,108,101,115,32,40,99,111,109,109,97,45,115,101,112,97,114,97,116,101,100,59,32,97,108,108,32,105,115,32,101,118,101,114,121,32,114,117,108,101,41};
const uint8_t gm_ca5dt7v2sq7[21] __attribute__((aligned(1))) = {45,102,102,111,114,99,101,45,101,110,97,98,108,101,45,105,110,116,49,50,56};
const uint8_t gm_ca9a9qf5uf3[11] __attribute__((aligned(1))) = {40,41,91,93,123,125,44,59,34,39,96};
const uint8_t gm_cae0i96m55s[79] __attribute__((aligned(1))) = {96,120,32,105,110,32,40,84,46,65,44,32,84,46,66,41,96,32,119,104,101,114,101,32,96,120,96,32,104,97,115,32,116,104,101,32,116,121,112,101,32,96,84,96,44,32,115,111,32,96,120,32,105,110,32,40,46,65,44,32,46,66,41,96,32,109,101,97,110,115,32,116,104,101,32,115,97,109,101};
const uint8_t gm_cajrm882b9k[83] __attribute__((aligned(1))) = {99,111,110,115,116,97,110,116,32,99,111,110,116,97,105,110,115,32,97,32,112,111,105,110,116,101,114,32,116,111,32,109,101,109,111,114,121,32,116,104,97,116,32,100,111,101,115,32,110,111,116,32,111,117,116,108,105,118,101,32,99,111,109,112,105,108,101,45,116,105,109,101,32,101,118,97,108,117,97,116,105,111,110};
const uint8_t gm_cakltu0lsek[21] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,95,115,116,97,99,107,95,108,105,109,105,116};
const uint8_t gm_car5irddvg4[16] __attribute__((aligned(1))) = {112,114,101,102,101,114,45,105,109,109,117,116,97,98,108,101};
const uint8_t gm_carh2qrvqe0[13] __attribute__((aligned(1))) = {95,95,116,104,114,101,97,100,95,100,97,116,97};
const uint8_t gm_cb6kl20ga9m[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,112,111,112,95,105,100,120};
const uint8_t gm_cb7ihqmtvp8[1] __attribute__((aligned(1))) = {105};
const uint8_t gm_cbjgoep279q[12] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,112,117,116};
const uint8_t gm_cbndmmsnkgh[10] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,115};
const uint8_t gm_cbra4jcgpgo[10] __attribute__((aligned(1))) = {103,109,95,102,115,95,115,121,110,99};
const uint8_t gm_cc4r32alel9[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,101,120,116,95,102,110};
const uint8_t gm_ccq673m4u5l[5] __attribute__((aligned(1))) = {117,110,105,111,110};
const uint8_t gm_cct8971io60[4] __attribute__((aligned(1))) = {108,105,110,116};
const uint8_t gm_cd1ptb89qfb[5] __attribute__((aligned(1))) = {97,102,116,101,114};
const uint8_t gm_cd4ia57jnps[15] __attribute__((aligned(1))) = {103,109,95,110,116,95,114,111,111,109,95,102,114,101,101};
const uint8_t gm_cddo5hhe5nr[18] __attribute__((aligned(1))) = {101,114,114,111,114,32,102,97,105,108,117,114,101,32,102,97,105,108};
const uint8_t gm_cdn7nhdpp7m[4] __attribute__((aligned(1))) = {110,117,108,108};
const uint8_t gm_cdqdtfshgd4[18] __attribute__((aligned(1))) = {117,110,117,115,101,100,45,100,101,99,108,97,114,97,116,105,111,110};
const uint8_t gm_ce0fdpv8u5n[14] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,99,97,108,108,111,99};
const uint8_t gm_ce2b5on0vjg[15] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,102,105,110,105,115,104};
const uint8_t gm_cege1ubo1vc[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,115,101,116};
const uint8_t gm_ceh9f3gl1tg[10] __attribute__((aligned(1))) = {103,109,95,99,108,95,108,111,97,100};
const uint8_t gm_celck9r0l4s[9] __attribute__((aligned(1))) = {103,109,95,115,116,114,108,101,110};
const uint8_t gm_cenhqa15os4[15] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,95,115,116,97,114,116};
const uint8_t gm_ceq9kh1e7ck[7] __attribute__((aligned(1))) = {104,97,110,100,108,101,114};
const uint8_t gm_cerrri6f2lo[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,101,109,115,101,116};
const uint8_t gm_cf476595fq7[8] __attribute__((aligned(1))) = {103,109,95,115,116,95,118,95};
const uint8_t gm_cfegv7iipka[14] __attribute__((aligned(1))) = {109,97,99,114,111,32,99,111,109,112,116,105,109,101};
const uint8_t gm_cfn3nbhmpco[42] __attribute__((aligned(1))) = {114,101,112,111,114,116,32,97,115,32,97,110,32,101,114,114,111,114,32,119,104,97,116,32,119,111,117,108,100,32,98,101,32,97,32,119,97,114,110,105,110,103};
const uint8_t gm_cfuj2llrtlq[9] __attribute__((aligned(1))) = {45,45,114,101,99,111,118,101,114};
const uint8_t gm_cg5rorg41qf[12] __attribute__((aligned(1))) = {114,111,116,97,116,101,95,114,105,103,104,116};
const uint8_t gm_ch7uchkhoea[14] __attribute__((aligned(1))) = {103,109,95,117,116,102,56,95,115,101,113,95,111,107};
const uint8_t gm_cheq46upqe5[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,110,99,104,117,110,107,115};
const uint8_t gm_chm7lo6b629[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,97,98,108,101};
const uint8_t gm_chte96lluql[7] __attribute__((aligned(1))) = {103,109,95,97,116,97,103};
const uint8_t gm_ci7nr7ssi4g[5] __attribute__((aligned(1))) = {102,97,108,115,101};
const uint8_t gm_ciqn7ufpaql[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,114,101,115,117,108,116};
const uint8_t gm_ciupo3j0aia[6] __attribute__((aligned(1))) = {109,101,109,99,112,121};
const uint8_t gm_cj95f2ogavl[12] __attribute__((aligned(1))) = {103,109,95,119,114,105,116,101,95,111,117,116};
const uint8_t gm_cjl4601995t[13] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,114,101,109,97,112};
const uint8_t gm_ck8oimm27cr[3] __attribute__((aligned(1))) = {116,97,103};
const uint8_t gm_ckcutgns62h[10] __attribute__((aligned(1))) = {100,101,98,117,103,45,105,110,102,111};
const uint8_t gm_cl0m1pk2mpb[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,117,108,49,50,56};
const uint8_t gm_clvdmrkpm51[11] __attribute__((aligned(1))) = {103,109,95,99,108,95,108,105,115,116,115};
const uint8_t gm_cnn8fqhpqqe[6] __attribute__((aligned(1))) = {105,105,105,108,58,108};
const uint8_t gm_cnr6mqd3ogi[57] __attribute__((aligned(1))) = {84,104,101,32,114,117,110,116,105,109,101,32,111,102,32,112,114,111,103,114,97,109,115,32,99,111,109,112,105,108,101,100,32,98,121,32,116,104,101,32,71,97,109,109,97,32,67,32,98,97,99,107,32,101,110,100,46};
const uint8_t gm_cogcpohoor8[12] __attribute__((aligned(1))) = {103,109,95,99,108,95,99,97,108,108,111,99};
const uint8_t gm_cppl2vlging[5] __attribute__((aligned(1))) = {108,108,108,58,102};
const uint8_t gm_cq8smm747r5[2] __attribute__((aligned(1))) = {100,111};
const uint8_t gm_cq9thj41luu[4] __attribute__((aligned(1))) = {105,105,108,58};
const uint8_t gm_cqhm1dum488[44] __attribute__((aligned(1))) = {117,115,101,32,116,104,101,32,91,112,114,111,102,105,108,101,46,60,110,97,109,101,62,93,32,116,97,98,108,101,32,111,102,32,103,97,109,109,97,46,116,111,109,108};
const uint8_t gm_cqq41rfnu45[13] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,105,110,105,116};
const uint8_t gm_cqut8mgmf1n[17] __attribute__((aligned(1))) = {103,109,95,102,114,101,101,95,99,115,116,114,95,108,105,115,116};
const uint8_t gm_cr8vi7458l3[5] __attribute__((aligned(1))) = {119,104,105,108,101};
const uint8_t gm_crgae5fpah2[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,115,121,110,99,95,111,98,106};
const uint8_t gm_cs7sucfm4lh[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_csg6s4f266b[12] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,110,101,119};
const uint8_t gm_cshp2ninktm[12] __attribute__((aligned(1))) = {103,109,95,109,97,105,110,95,99,97,108,108};
const uint8_t gm_csm27dbgg59[20] __attribute__((aligned(1))) = {110,101,101,100,108,101,115,115,45,117,110,105,116,45,114,101,116,117,114,110};
const uint8_t gm_csrii286t1u[5] __attribute__((aligned(1))) = {98,117,105,108,100};
const uint8_t gm_ct1qg73uin5[14] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,102,114,101,101,100};
const uint8_t gm_ct2lajqjpjs[3] __attribute__((aligned(1))) = {109,105,110};
const uint8_t gm_ct3on2l7i38[12] __attribute__((aligned(1))) = {103,109,95,99,108,95,109,97,108,108,111,99};
const uint8_t gm_ct6am82hebl[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,117,110,101,120,112,111,115,101};
const uint8_t gm_ctds4kc1b5o[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_ctf8kltriqb[2] __attribute__((aligned(1))) = {105,110};
const uint8_t gm_cthranpgifc[17] __attribute__((aligned(1))) = {103,109,95,115,116,97,99,107,95,111,118,101,114,102,108,111,119};
const uint8_t gm_ctlupmqng6n[8] __attribute__((aligned(1))) = {111,102,102,115,101,116,111,102};
const uint8_t gm_ctnj115r4jp[15] __attribute__((aligned(1))) = {103,109,95,102,115,95,99,108,111,115,101,95,100,105,114};
const uint8_t gm_ctt06pmhrej[12] __attribute__((aligned(1))) = {103,109,95,109,97,105,110,95,98,111,100,121};
const uint8_t gm_cttkical913[11] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,112,111,119};
const uint8_t gm_ctvsbqjhdl3[12] __attribute__((aligned(4))) = {0,0,0,0,0,0,0,0,0,0,0,0};
const uint8_t gm_cuai2u7ortc[19] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,97,116,105,99,95,118,105,101,119};
const uint8_t gm_cuv6p68plgi[7] __attribute__((aligned(1))) = {103,109,95,119,105,116,104};
const uint8_t gm_cv6gvib231r[6] __attribute__((aligned(1))) = {95,95,84,69,88,84};
const uint8_t gm_cvkpbequ0oq[8] __attribute__((aligned(1))) = {103,109,95,116,108,115,95,112};
const uint8_t gm_cvstm8ou34t[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_s00989rdgst9u[20] = " has no directory `";
const uint8_t gm_s00gjhnalb1qv[36] = "`: use letters, digits, `-` and `_`";
const uint8_t gm_s01mi6tf86obv[13] = "handler body";
const uint8_t gm_s01rvc889j6uu[32] = "expected `,` or `]` in an array";
const uint8_t gm_s024ihiaifr93[15] = "{} = {} && {};";
const uint8_t gm_s02uuedsru1qu[9] = "} else {";
const uint8_t gm_s03pmf867dcsr[2] = "s";
const uint8_t gm_s043ej0uvku19[66] = " bounds and slicing checks of the package; checks left in loops: ";
const uint8_t gm_s0553bqciki4r[17] = "    uint8_t s = ";
const uint8_t gm_s08ekjvgo9fro[101] = "` might be the same effect for some type arguments, so performing either would be ambiguous (\302\24716.6)";
const uint8_t gm_s09jc0n36v9gm[97] = "`, which is nested in the function being checked; it cannot run before that function is complete";
const uint8_t gm_s0etnbnk4miq5[5] = "1 is";
const uint8_t gm_s0gu0jo9fq1ca[11] = "slice-type";
const uint8_t gm_s0jm0vg43i745[11] = "` (\302\24720.2)";
const uint8_t gm_s0nkgagpnq9jc[58] = "` has no arithmetic: only many-pointers `[^]T` do (\302\2475.5)";
const uint8_t gm_s0u0p8jkqpsv1[8] = ", {});\012";
const uint8_t gm_s0ucactj6hj0a[4] = ".gm";
const uint8_t gm_s0uf57646drba[14] = "        case ";
const uint8_t gm_s167ok8osvuve[11] = "attributed";
const uint8_t gm_s16mf4cvajh59[13] = "static void ";
const uint8_t gm_s17l5kif0frp2[19] = "GM_LD({}, fb->arg)";
const uint8_t gm_s1cqejvllajb6[3] = "&&";
const uint8_t gm_s1fjspgm800ug[7] = "r->a{}";
const uint8_t gm_s1gb15eqml6up[25] = "gm_safe_atomic_store_ptr";
const uint8_t gm_s1gd0gkbe5tu9[55] = "comparing a `bool` with `true` or `false` is redundant";
const uint8_t gm_s1hud20mvj11b[37] = "` is not an operator; compare with `";
const uint8_t gm_s1i7slukookmu[12] = "interrupted";
const uint8_t gm_s1ie3s345dm40[27] = "((uint8_t *)&{})[{}] = {};";
const uint8_t gm_s1jbdr25pcb3i[14] = "%{} = fill {}";
const uint8_t gm_s1k3lfare8sei[4] = "ret";
const uint8_t gm_s1llcn0p4qesk[20] = "a `with` expression";
const uint8_t gm_s1nt8u0pgo6vn[17] = " = gm_args(&argn";
const uint8_t gm_s1pandl18hjn0[61] = "`{}` is not a label of an enclosing `while`, `for` or `with`";
const uint8_t gm_s1ti14uv3rrcf[65] = "does not target the architecture of `{}` (it does not define {})";
const uint8_t gm_s1vtc1o6iel66[2] = "w";
const uint8_t gm_s209nrdd09rdp[4] = "): ";
const uint8_t gm_s20ub1e2774km[42] = "{} {} = ({})({} - {}); bool {} = {} > {};";
const uint8_t gm_s23qsffuqlc1v[25] = "a float, for a precision";
const uint8_t gm_s25euhn4i5qkh[72] = "; a scalar is not added to {} (\302\2477.4.7): write the other operand as one";
const uint8_t gm_s276s8986o4r3[23] = "compiler/check/func.gm";
const uint8_t gm_s2bp59r6c3pt6[23] = "` into named arguments";
const uint8_t gm_s2d2ar24n4if2[6] = "exit ";
const uint8_t gm_s2fu5nkek0lrq[7] = "Assert";
const uint8_t gm_s2gckjtbn826k[7] = "i * {}";
const uint8_t gm_s2lvi3hi0vkjl[30] = "compiler/check/dead_domain.gm";
const uint8_t gm_s2ms5ob84todj[49] = "`.align_offset` is missing from the core library";
const uint8_t gm_s2okn0skhqnvu[32] = "cannot assign to an element of ";
const uint8_t gm_s2p0dacnmvuhi[7] = "` for ";
const uint8_t gm_s2red66k9r4fi[10] = ", false, ";
const uint8_t gm_s30r5bnne7rob[10] = ",\"spec\":[";
const uint8_t gm_s31o876d6qij5[10] = "coerce {}";
const uint8_t gm_s3231a310mran[10] = "expect_eq";
const uint8_t gm_s37fd9b6cijks[4] = "=> ";
const uint8_t gm_s3876s0nhcdfo[99] = "`@{}` needs the layout of `{}`, which depends on this value: the declarations form a cycle (\302\2473.4)";
const uint8_t gm_s3abnrqgcebg2[71] = "a list of names always matches, so its binding takes no `else` (\302\2474.5)";
const uint8_t gm_s3ctc5s6dfd88[138] = "(code, env, cx, (gm_sptr){(uintptr_t)d, ch}, n);\012        gm_safe_stack_pop(mark);\012    }\012    if (b.data) gm_buf_free(&b);\012    return u;\012}\012";
const uint8_t gm_s3dmlbstkrcdn[5] = "}};\012";
const uint8_t gm_s3e6r026sk2rt[11] = ", NULL, 0}";
const uint8_t gm_s3emon0a31046[81] = "; a type parameter that the arguments determine is written by name, if at all: `";
const uint8_t gm_s3fnen4si025q[27] = "for (uintptr_t i = 0; i < ";
const uint8_t gm_s3hlvhp72jeiv[12] = "local_const";
const uint8_t gm_s3jl3afv8nlvv[4] = "evn";
const uint8_t gm_s3jsp2rrpele3[27] = " = gm_fiber_new(inst->fw, ";
const uint8_t gm_s3loluab89lqt[11] = " \077 sizeof ";
const uint8_t gm_s3mmpurhmitlr[46] = "` in [lint] must be \"allow\", \"warn\" or \"deny\"";
const uint8_t gm_s3n5bjpleiarb[7] = "argp{}";
const uint8_t gm_s3ndmfc1bk22f[23] = "(((unsigned __int128)(";
const uint8_t gm_s3ojik1morrbi[9] = "field {}";
const uint8_t gm_s3opc5ivp6e66[4] = "Tag";
const uint8_t gm_s3qo1c5fkeqfk[67] = "`{}` is a built-in method of slices and strings: write `s.{}(\342\200\246)`";
const uint8_t gm_s3rkh1oee9ds7[17] = "(const void *){}";
const uint8_t gm_s3vn3760p6488[103] = "math vectors have no method `.{}`; they have `dot`, `cross`, `norm`, `min`, `max` and `abs` (\302\24721.3){}";
const uint8_t gm_s40upcq09aufa[39] = "`.norm` needs float elements, not `{}`";
const uint8_t gm_s445l04715lt3[37] = "); gm_trap_bytes((const uint8_t *)tp";
const uint8_t gm_s4blsi4bpb05j[24] = "#elif defined(__GNUC__)";
const uint8_t gm_s4eilu97sooh1[10] = "Allocator";
const uint8_t gm_s4gdu7v0gur88[11] = "match : {}";
const uint8_t gm_s4j8rhn4svm30[7] = "TMPDIR";
const uint8_t gm_s4kqn01dbredu[28] = "float literals of this type";
const uint8_t gm_s4kuq0o3l6f7d[11] = " = fn-ref ";
const uint8_t gm_s4l8h83nkqqek[20] = "*({} *)gm_out = {};";
const uint8_t gm_s4lqerquprpco[20] = ", but is called as ";
const uint8_t gm_s4m15r14tbnat[61] = "invalid {} name `{}`: it is the name of the standard library";
const uint8_t gm_s4mij084uljjf[26] = "({} > 0 || ({} & 1) == 0)";
const uint8_t gm_s4nl1jq95dg65[111] = "a `#trap_hook` function must have the type `fn(msg: string, loc: SourceLocation) -> never needs Sys` (\302\2473.7.1)";
const uint8_t gm_s4oloc6hggc50[92] = "` is a symbol of this implementation's runtime, so it cannot name a foreign member (\302\24723.5)";
const uint8_t gm_s4pk73sg6h8qk[6] = "gm_xr";
const uint8_t gm_s4s2nr1qc94po[17] = "inst->with_label";
const uint8_t gm_s4t8kk8uuclvr[27] = "((uint8_t *)GM_LD(void *, ";
const uint8_t gm_s50pmptf3idds[2] = "b";
const uint8_t gm_s52fbscfsv3pa[6] = "; amb";
const uint8_t gm_s535pba7rt350[14] = "gm_nt_f64_int";
const uint8_t gm_s54ap4j24utib[69] = "if ({}) gm_trap_pow((const uint8_t *)&{}, {}, {}, (uint32_t){}, {});";
const uint8_t gm_s55kqbt4f7gau[4] = "ptr";
const uint8_t gm_s57l2tgcfr4se[5] = "&gt;";
const uint8_t gm_s5c0ruf0vg8mu[3] = "we";
const uint8_t gm_s5e527dkpbusp[5] = "\"{}\"";
const uint8_t gm_s5p8g37lm2sjo[15] = "uint64_t gm_bc";
const uint8_t gm_s5q2tpl7krt8a[9] = "git = {}";
const uint8_t gm_s5s4ac22q52tj[14] = "  = note: {}\012";
const uint8_t gm_s5s65385he1ib[24] = "(({}){}__builtin_inf())";
const uint8_t gm_s5samj4lomd3q[3] = "*/";
const uint8_t gm_s5sn19svmh249[14] = "({}.ptr != 0)";
const uint8_t gm_s5uhm93lpt8jn[11] = "({} {} {})";
const uint8_t gm_s616l51cij667[93] = "{}; if you trust the package, list it in the [dependencies] of {} too, with `foreign = true`";
const uint8_t gm_s61fo677jojio[6] = "gm_ld";
const uint8_t gm_s626miklr3ggr[34] = "cannot assign to an element of {}";
const uint8_t gm_s64eu4ogr34e2[62] = "internal error: `@fiber` in a clause of a `with` without `on`";
const uint8_t gm_s65abge0a786m[10] = ")gm_rotl(";
const uint8_t gm_s665egn7knigb[34] = "(void)gm_safe_local_begin(&F.fc_l";
const uint8_t gm_s6899ib4u9fpt[24] = "unexpected character U+";
const uint8_t gm_s68c5jkfvg5dd[86] = " will be evaluated again before each later input, because its definition has effects\012";
const uint8_t gm_s69d1mv9hu0dg[42] = "`#{}` applies only to a function (\302\24720.2)";
const uint8_t gm_s6a2c11qu9scr[13] = "unsigned_abs";
const uint8_t gm_s6alu7163hn95[42] = "(void) { return (gm_sptr){(uintptr_t)gm_g";
const uint8_t gm_s6bs3s06kr0hi[10] = "gm_bswap(";
const uint8_t gm_s6dmfj45vc0q0[11] = "atomic_min";
const uint8_t gm_s6g8mt9e5cjjr[11] = "operator `";
const uint8_t gm_s6hha9j1e16ru[90] = "this slice of a temporary array is passed to a call that may keep it after the array ends";
const uint8_t gm_s6jlpgbd8fm4l[90] = "`, so its binding needs `else` to leave the sequence: `.V(x) = e else return \342\200\246` (\302\2474.5)";
const uint8_t gm_s6nvt2r5tjr5j[16] = "GM_UNSPECIFIED(";
const uint8_t gm_s6ufoan0a9t6u[11] = "freed here";
const uint8_t gm_s718drvtpg9kd[49] = "internal error: a jump target in a missing frame";
const uint8_t gm_s73cunn109dv3[36] = "cannot propagate an error of type `";
const uint8_t gm_s73uhqfbphcpe[7] = "// {}\012";
const uint8_t gm_s77aa5te2lvj3[6] = "{}_{}";
const uint8_t gm_s78l3ok4on4sg[36] = "F.h.clause_lit = {} && env != NULL;";
const uint8_t gm_s7aoh8j3iph16[51] = "`@bswap` needs an integer of whole bytes, not `{}`";
const uint8_t gm_s7d4tu5fkkg12[11] = "ThreadJoin";
const uint8_t gm_s7dkbj8tvt9e3[7] = "clause";
const uint8_t gm_s7jf1bc28tar9[38] = "a bounds check of an index of type {}";
const uint8_t gm_s7lb197di7d72[37] = "`{}` takes two `{}`, not {} and {}{}";
const uint8_t gm_s7lotuqr70g57[7] = "gm_nt-";
const uint8_t gm_s7ni4ei2275l9[13] = "` losslessly";
const uint8_t gm_s7oshd2r65q05[8] = "present";
const uint8_t gm_s7p349cm5h5jf[20] = "` needs a frame of ";
const uint8_t gm_s7t515n542evr[123] = "expected an operator after `!`, found a type; `x!` unwraps a result (\302\24710.3), and `E!T` is a type when `E` is one (\302\2475.13)";
const uint8_t gm_s7tf2msne28g3[19] = "repository mirrors";
const uint8_t gm_s7un5bnoqg548[4] = "```";
const uint8_t gm_s7veagc48806u[41] = "); const uint8_t *d = GM_LD(void *, v);\012";
const uint8_t gm_s80u5sm4vuf6u[6] = ".b, &";
const uint8_t gm_s821smstdk4rs[14] = "%{} = load {}";
const uint8_t gm_s82i64ms8kog2[94] = "this `with` handles `ctl` operations, so it needs a stack: `with h on stack { \342\200\246 }` (\302\24714.1)";
const uint8_t gm_s84bfepk867cd[18] = "payload_offset = ";
const uint8_t gm_s84k1uo35omt8[10] = "#undef B\012";
const uint8_t gm_s867gr7sqck87[26] = "{} {{\012#define F (*gm_Fp)\012";
const uint8_t gm_s8dujv4dnroq0[24] = "to close the constraint";
const uint8_t gm_s8eg138piktj1[12] = "uint8_t pe[";
const uint8_t gm_s8j8keh1qgf0a[7] = "try {}";
const uint8_t gm_s8lp1qs73nh4k[17] = "the C compiler `";
const uint8_t gm_s8pst1ovjhtbk[71] = "internal error: an atomic access through a value that is not a pointer";
const uint8_t gm_s8qlfis58bl8p[19] = "spread the integer";
const uint8_t gm_s8tkcvj979r0i[12] = ") == GM_LD(";
const uint8_t gm_s8tkvhpqkq5en[8] = "x86_64h";
const uint8_t gm_s9236sqnmc8uc[9] = ", col);\012";
const uint8_t gm_s93p2i934ld6p[5] = "<fn>";
const uint8_t gm_s9a8dkouqsfgp[9] = ") == 0;\012";
const uint8_t gm_s9c60h0qendav[9] = "float -0";
const uint8_t gm_s9da4sg04ql4e[60] = "{} has no commit `{}` on a branch or tag (required by `{}`)";
const uint8_t gm_s9idfla83gb22[59] = "internal error: a comparison reached the integer operators";
const uint8_t gm_s9k88el1tpp2n[11] = "gm_nt_fmin";
const uint8_t gm_s9nl6jkck8c25[8] = "gm_ll{}";
const uint8_t gm_s9npjns7bnqaj[19] = "foreign function `";
const uint8_t gm_s9o8gb20t6jtp[9] = "VecStore";
const uint8_t gm_s9q38m4ka466q[32] = ")` is not a lossless conversion";
const uint8_t gm_s9r83c0uo3ifr[8] = "(({})0)";
const uint8_t gm_sa2bihdpqfsoi[45] = "gm_cap_l{} = gm_safe_local_begin(&gm_fc_{});";
const uint8_t gm_sa3a54ftsvf07[29] = "{}(NULL, cx->hctx, cx, {}{})";
const uint8_t gm_sa4nk3mrdf2d0[36] = "the element and the members of `in`";
const uint8_t gm_saalafjdd3tnp[9] = "#define ";
const uint8_t gm_sacgk36da7umf[74] = "    uint64_t cm = msg \077 gm_safe_stack_push(&fc_m, (void *)msg, len) : 0;\012";
const uint8_t gm_sacua9qc75rts[7] = "FsOpen";
const uint8_t gm_sader8j76ksps[27] = "gm_ord[GM_LD(uint8_t, {})]";
const uint8_t gm_sadot8stl6s4j[36] = "(uintptr_t)strlen((const char *){})";
const uint8_t gm_safo5sbr95vnt[7] = "LL - 1";
const uint8_t gm_sagc0kltjb8fc[12] = "branch `{}`";
const uint8_t gm_sagfhrncf3ga2[11] = "(({}){:e})";
const uint8_t gm_salbbur153hif[21] = "memcpy(&{}, {}, {});";
const uint8_t gm_sam3pd3469drv[55] = "tuple elements must be either all named or all unnamed";
const uint8_t gm_samlp70hmirme[3] = "hi";
const uint8_t gm_san3q9ul7snd0[22] = "`rev` of dependency `";
const uint8_t gm_sap058neht0gj[30] = "GM_ST(uintptr_t, (uint8_t *)&";
const uint8_t gm_sapbk38ibps8q[28] = "static inline __attribute__";
const uint8_t gm_saqo50iv9jjmk[9] = ".size = ";
const uint8_t gm_sart7dgrh11an[14] = " *)fb->frame;";
const uint8_t gm_satil70qt25hp[52] = "`.shuffle` makes a vector of one lane per index: {}";
const uint8_t gm_sb0j8pu1hhl5q[52] = "{}'s {} is a constant, not a compile-time parameter";
const uint8_t gm_sb23d14sh050p[29] = "(const void *)&{}[0].f{}[{}]";
const uint8_t gm_sb3efvtufksie[37] = "a function type like `fn(args) -> T`";
const uint8_t gm_sb3rojsgtqj4c[119] = "this second-class value uses `{}`, which ends with the block that declares it; declare `{}` outside the block (\302\24711.6)";
const uint8_t gm_sb4hpcnufos1f[12] = "loongarch64";
const uint8_t gm_sb5pfucassrk8[34] = "deadlock: every thread is blocked";
const uint8_t gm_sb77prkml0t3e[15] = "`, a copy of `";
const uint8_t gm_sb7jq1p8shp96[113] = "a type parameter cannot be inferred from the function `{}`: it converts to either kind of function type (\302\24716.2)";
const uint8_t gm_sb8u3354v0hgd[7] = ") >= -";
const uint8_t gm_sba439nre06r4[6] = ") != ";
const uint8_t gm_sbbavs945cjhp[32] = "a compile-time function literal";
const uint8_t gm_sbckpj1jsdt28[13] = "WrapOptional";
const uint8_t gm_sbdqlrmtee4eo[66] = "`{}` is constructed with named arguments only: `{}(field: value)`";
const uint8_t gm_sbe61ep7tock5[5] = "gm_c";
const uint8_t gm_sbek54n4a6h2o[7] = "LaneGe";
const uint8_t gm_sbfr1qrcvp774[59] = "`main` may only perform ambient effects, but performs `{}`";
const uint8_t gm_sbg96utvan892[34] = "internal error: native operation ";
const uint8_t gm_sbge807fo2bb9[19] = "%{} = tag-is {} {}";
const uint8_t gm_sbgq7nu8h4cju[22] = ", which contains `{}`";
const uint8_t gm_sbh3nm117l7ra[35] = "` does not apply to the lanes of `";
const uint8_t gm_sbkdguo8k1k9v[19] = ")gm_safe_check_fn(";
const uint8_t gm_sbkv73ka66bk5[42] = "` may point into memory reached through `";
const uint8_t gm_sbljujgfie75l[9] = "--search";
const uint8_t gm_sbm73uc3nf0c8[6] = "`.{}`";
const uint8_t gm_sbp439re5la7l[329] = "{{ gm_buf mb = {{0}}; gm_sptr mp_s = {}; size_t ml = {}; if (ml != 0) (void)gm_safe_check_r(mp_s, ml, {}); const uint8_t *mp = (const uint8_t *)mp_s.ptr; if (ml == {} && memcmp(mp, \"{}\", {}) == 0) gm_buf_push(&mb, mp, ml); else {{ gm_buf_push(&mb, \"{}: \", {}); gm_buf_push(&mb, mp, ml); }} gm_trap_bytes(mb.data, mb.len, {}); }}";
const uint8_t gm_sbqm20163frvc[5] = "\\n\"\012";
const uint8_t gm_sbsjrunf4id25[12] = "effect body";
const uint8_t gm_sbtoph8phkseu[5] = "curl";
const uint8_t gm_sbu703qe4navl[5] = "look";
const uint8_t gm_sc2qutubarto1[24] = "compiler/load/loader.gm";
const uint8_t gm_sc2u7rsavnn5v[47] = "{}: warning: public {} `{}` has no doc comment";
const uint8_t gm_sc48cegnkinfm[12] = "(({}){}ULL)";
const uint8_t gm_sc5chrrrf4ne9[34] = "expected a value, found an effect";
const uint8_t gm_sc5r1r2po4512[6] = "### `";
const uint8_t gm_sc6celu0e642t[6] = ".wasm";
const uint8_t gm_sc6qhprasnd4f[25] = "missing textDocument.uri";
const uint8_t gm_sc96lqn83172s[53] = "`.to` converts to an integer or float type, not `{}`";
const uint8_t gm_sc9huk8sdsgbe[10] = ", but a `";
const uint8_t gm_scaoagismk27j[18] = "` of dependency `";
const uint8_t gm_scar79rh7pbib[5] = ".p, ";
const uint8_t gm_scbkk1tper8o2[54] = "this address of `{}` is stored where it outlives `{}`";
const uint8_t gm_scfi9nfas054l[17] = "function literal";
const uint8_t gm_sclthecvcggbv[15] = "build metadata";
const uint8_t gm_scm3afv9qr78v[5] = ") {\012";
const uint8_t gm_scmp8kk3f4q6t[46] = "` is constructed with named arguments only: `";
const uint8_t gm_scn17gb24fbic[16] = "{}\012version = 1\012";
const uint8_t gm_scon24vlgg660[15] = "  called from ";
const uint8_t gm_scqusp7lgvp02[4] = "i{}";
const uint8_t gm_scrt7dkgq6215[10] = "get_bytes";
const uint8_t gm_scv45u0ruf32i[12] = "gm_nt_store";
const uint8_t gm_scvhv26j3m3dm[18] = "unknown command `";
const uint8_t gm_sd5qvckqda7oh[13] = "((uint8_t)1)";
const uint8_t gm_sd7hg1lsdu11b[15] = "the column `a.";
const uint8_t gm_sdbih7ptecvdq[39] = "gm_mix128(h, (unsigned __int128)GM_LD(";
const uint8_t gm_sdc2n4tsqs8nn[4] = "0e0";
const uint8_t gm_sddo97gu3reaa[72] = "`{}` names a type; a local type may not have the name of a type (\302\2474.6)";
const uint8_t gm_sdf319kmi28bu[17] = "unknown format `";
const uint8_t gm_sdfa87va44k3m[24] = ", not to the lanes of `";
const uint8_t gm_sdhfhk2lh639q[56] = "static bool {}(gm_node *cx, gm_sptr d, uintptr_t n, {})";
const uint8_t gm_sdikuksp636di[12] = "(void)inst;";
const uint8_t gm_sdl557c0gjrbv[10] = "coro_main";
const uint8_t gm_sdom6tll8rgfk[5] = "i386";
const uint8_t gm_sdopt7plujc7n[16] = "resolveProvider";
const uint8_t gm_sdru6cvprml58[29] = "profile `{}` must be a table";
const uint8_t gm_sdtjos7av9cn7[22] = "unexpected character ";
const uint8_t gm_sdtv0pa4ahtps[52] = "_Static_assert(sizeof({}) == {}, \"debugger view\");\012";
const uint8_t gm_sdvrfjnpjiquk[20] = "cannot fetch {}: {}";
const uint8_t gm_se3l2nlomk2pj[9] = "fs_write";
const uint8_t gm_se71q7absh67v[12] = "aligned({})";
const uint8_t gm_se9jjcum4l3k9[32] = "textDocument/publishDiagnostics";
const uint8_t gm_seakt349s3hl5[8] = "{} {{}}";
const uint8_t gm_sebojpbfjfgaf[3] = "__";
const uint8_t gm_segii2f2mu6lb[23] = "if ({} && {} == {}) {{";
const uint8_t gm_sehat3g6ic3fn[50] = "`!p` matches the error of a result, but this is `";
const uint8_t gm_sejqabkgvk3eh[12] = "; otherwise";
const uint8_t gm_sel2d9vtaa0ba[19] = "</tbody>\012</table>\012";
const uint8_t gm_senhrlorjabcl[3] = "-l";
const uint8_t gm_seodvmll3gsjn[4] = "Asm";
const uint8_t gm_serklfkp9210u[154] = "    if (file != NULL) {{ const void *fp = file; uintptr_t fl = strlen(file); memcpy(loc + {}, &fp, sizeof fp); memcpy(loc + {} + {}, &fl, sizeof fl); }}\012";
const uint8_t gm_sesj9tqqcsas0[6] = ".used";
const uint8_t gm_setf6r1vff4qq[15] = "write `return`";
const uint8_t gm_seuimcklr1us2[16] = "# Module `{}`\012\012";
const uint8_t gm_sev4jhp8o91jv[35] = "` owns, through the calls it makes";
const uint8_t gm_sevktc6u3mas1[52] = "internal error: no installing `with` for this break";
const uint8_t gm_sf11q243llaq5[33] = " s = __builtin_ia32_paddusb128((";
const uint8_t gm_sf2hrfao4mi08[29] = "    gm_safe_refresh_out_ptr(";
const uint8_t gm_sf372rql24e3n[17] = "an untyped float";
const uint8_t gm_sf5a0718gous1[4] = "{}^";
const uint8_t gm_sf5n57voafb5e[13] = "gm_popcount(";
const uint8_t gm_sf6chrlv83m77[22] = "cannot read LDFLAGS: ";
const uint8_t gm_sf90mcj0opih1[8] = "{} : {}";
const uint8_t gm_sfcf416q8m98t[12] = "gm_safe_{}(";
const uint8_t gm_sfcjpmkuggqo3[10] = "cpu_count";
const uint8_t gm_sfdkmfgi3fg3s[33] = "((gm_sptr){{(uintptr_t)&{}, 0}})";
const uint8_t gm_sfg1v6bqcbbav[10] = "` (\302\2473.3)";
const uint8_t gm_sfid9en449upv[11] = "cond-match";
const uint8_t gm_sfivm1csbt9ar[29] = "(uint8_t)__builtin_isnan({})";
const uint8_t gm_sfm035nfvvou3[29] = "` is not among them (\302\24711.7)";
const uint8_t gm_sfn8ui8ts9v5d[10] = "gm_asm_{}";
const uint8_t gm_sfp4ra128ubb3[7] = ".xdata";
const uint8_t gm_sfplrdppnb8cn[23] = " {\012#define F (*gm_Fp)\012";
const uint8_t gm_sfq37b3iv0k5h[27] = "` have the same tag value ";
const uint8_t gm_sfq4cvip7a72g[7] = "memcpy";
const uint8_t gm_sfsqcni8p8345[42] = "Slice {{ lo: {}, hi: {}, inclusive: {} }}";
const uint8_t gm_sftp5tlacbd12[8] = " ns/run";
const uint8_t gm_sfuqunhihj7cu[7] = ": \342\200\246`";
const uint8_t gm_sfvci5f269lfp[13] = "<p><a href=\"";
const uint8_t gm_sg0s054jtuc9e[100] = "comparisons removed {} of the {} bounds and slicing checks of the package; checks left in loops: {}";
const uint8_t gm_sg0tsttb54h9c[85] = "`{}` is a symbol of this implementation's runtime, so it cannot be exported (\302\24723.5)";
const uint8_t gm_sg1t2674vj2eg[32] = "--sysroot={}/share/wasi-sysroot";
const uint8_t gm_sg21seebcl9q4[8] = "{}{}{}\012";
const uint8_t gm_sg4o528d8qgul[49] = "`.{}({})` makes a `#soa` slice; `{}` is an array";
const uint8_t gm_sg5o5gf2u71g7[9] = "(void *)";
const uint8_t gm_sg6k7269e3cfu[34] = "gm_cancel_cont(inst->fw, {}, {});";
const uint8_t gm_sg7h8lcattjoq[13] = "for (size_t ";
const uint8_t gm_sgahfuanpfk2r[60] = "({} < 0 || (({}) == 0 && __builtin_signbit({}))) \077 -{} : {}";
const uint8_t gm_sgcf9cdlaf08n[6] = "{}:{}";
const uint8_t gm_sgchj7ubg6umm[20] = "` is declared twice";
const uint8_t gm_sgdafdv2n5c25[5] = "mode";
const uint8_t gm_sgdqi8a9n3f12[15] = "goto gm_fprop;";
const uint8_t gm_sges6pnr4b3t3[19] = "order_generic_args";
const uint8_t gm_sgjkv9t0igi4r[20] = "gm_safe_local_begin";
const uint8_t gm_sgqejiat83g1e[47] = "` is passed to a call that may keep it after `";
const uint8_t gm_sgqiqbh7crlc5[30] = "a character literal of type `";
const uint8_t gm_sgsvgcmirhojs[28] = "type `{}` has no field `{}`";
const uint8_t gm_sgujtgfflv5dk[8] = "integer";
const uint8_t gm_sh6hkhojsmti9[48] = "invalid unicode escape: expected `{` after `\\u`";
const uint8_t gm_sh929ihdsnkrv[27] = "`errdefer` at compile time";
const uint8_t gm_sha303gigke52[10] = " at line ";
const uint8_t gm_shb3q445ql7i6[25] = "compiler/driver/notes.gm";
const uint8_t gm_shecus79pkigk[19] = "if (GM_PTR_TAGGED(";
const uint8_t gm_shegcik3mpeut[12] = "fs_truncate";
const uint8_t gm_sheqb7b5r1kps[28] = "[1] __attribute__((aligned(";
const uint8_t gm_shs03k71jk157[19] = "this destructuring";
const uint8_t gm_shs0aou723lfc[25] = "dependency `{}` ({}): {}";
const uint8_t gm_shslm8su4oio5[127] = "`.trunc` rounds float lanes; the integer lanes of `{}` convert with `.wrap(T)`, which keeps the low bits, or `.sat(T)` (\302\2476.6)";
const uint8_t gm_sht0efblvn5a6[8] = "`{}` {}";
const uint8_t gm_shud0j6jb8ucc[37] = "symbol names with special characters";
const uint8_t gm_shvmhnpf30fnm[33] = "expected `{}` after {}, found {}";
const uint8_t gm_si1kalsj77bue[41] = " are out of bounds of the allocation at ";
const uint8_t gm_si242242iachm[10] = ", gm_cap_";
const uint8_t gm_si2irjm45jo31[14] = "invalid UTF-8";
const uint8_t gm_si4l87dl4tpkq[8] = ".code, ";
const uint8_t gm_si5tqjfc8g60q[30] = "__atomic_store_n({}, {}, {});";
const uint8_t gm_si7spjb0bqq6r[9] = "{}.{}.{}";
const uint8_t gm_si9h59pjqftat[5] = "step";
const uint8_t gm_sictcqjuumcng[63] = "`{}` is a method of `Instant` or `Duration`: write `x.{}(\342\200\246)`";
const uint8_t gm_sidgpvfsv94q1[56] = "this compares a value with itself, so it is always `{}`";
const uint8_t gm_sidlbibo929o4[12] = ", subdir = ";
const uint8_t gm_sifvl6bvepiob[9] = "({} > 0)";
const uint8_t gm_sihclrdudbhkh[9] = "#global ";
const uint8_t gm_sijeantqk7jl2[11] = "({} >= {})";
const uint8_t gm_silmvfe9fr674[8] = "cx->env";
const uint8_t gm_sim8pu6stc37a[11] = "Unresolved";
const uint8_t gm_simovkrp5fi0r[16] = "attribute `#{}`";
const uint8_t gm_sioam4mlrjuar[52] = "`.shuffle` takes lane indices, written positionally";
const uint8_t gm_siq422vplpm2h[54] = "an integer pattern needs an integer, but this is `{}`";
const uint8_t gm_siqqbpd696p8o[10] = "effect_id";
const uint8_t gm_sisvmc7d4huip[14] = "compile_error";
const uint8_t gm_sitmblfjqgruh[9] = " = wrap ";
const uint8_t gm_siv9ut075cfnh[20] = "memcpy((uint8_t *)&";
const uint8_t gm_sj4nhb5mobdan[37] = ", .with_frame = &F.h, .with_label = ";
const uint8_t gm_sj9co2vp4uudk[13] = "check range ";
const uint8_t gm_sjb3evoc3bdi3[10] = "\012    )))\012";
const uint8_t gm_sjbjg6uumhnu1[11] = "remove `\077`";
const uint8_t gm_sjbjq95a18dio[44] = ", .kind = GM_NATIVE, .next = cx}; cx = &amb";
const uint8_t gm_sjblck9bpb6r8[28] = "unterminated string literal";
const uint8_t gm_sjgqjs06244vq[21] = "    {} r; {}(&r{});\012";
const uint8_t gm_sjjhin074uttk[10] = "(*(const ";
const uint8_t gm_sjnp95d0sep3k[8] = "dv_kill";
const uint8_t gm_sjolhijlvc0ju[6] = "gm_sb";
const uint8_t gm_sjsb0lbgdebd6[45] = "` must appear in the type the handler is for";
const uint8_t gm_sjsosmp24eqn0[36] = "error: `:type` needs an expression\012";
const uint8_t gm_sjuj50mlj6mg0[14] = "the condition";
const uint8_t gm_sjv2au7jm0m3j[66] = "if (!{}) gm_trap(\"float to integer conversion out of range\", {});";
const uint8_t gm_sk08jhmtvnjcb[62] = "`@{}` is internal to the core and standard libraries (\302\24720.1)";
const uint8_t gm_sk30fte1u6en9[33] = "cannot call a value of type `{}`";
const uint8_t gm_sk4i403fuak6l[19] = "referencesProvider";
const uint8_t gm_sk5s72mtujop8[5] = "expr";
const uint8_t gm_skaimjkudbui9[39] = "{} have different types: `{}` and `{}`";
const uint8_t gm_skes2iuk38v0s[12] = "{:.3} s/run";
const uint8_t gm_skkiv5ia4t4au[39] = "    print(\"{}\\n\", @type_name(@type_of(";
const uint8_t gm_skl8iadfmm1va[44] = "(\342\200\246)`, or gather its values with `collect(";
const uint8_t gm_sklnpt5kca0im[15] = "assert-fail {}";
const uint8_t gm_sknsei1oiabnd[13] = "version `{}`";
const uint8_t gm_skpk7m7mpsr06[6] = " == (";
const uint8_t gm_skqas99ada0fa[26] = "compiler/interp/vm_gen.gm";
const uint8_t gm_skrht660q9e9a[6] = "{:.1}";
const uint8_t gm_sksprenpp79ih[11] = " inclusive";
const uint8_t gm_sl23n0qkt3j4u[28] = ": no such file or directory";
const uint8_t gm_sl95r5djfj1r0[13] = "if ({}{}) {{";
const uint8_t gm_slf586p66t9db[6] = "{}.gm";
const uint8_t gm_slg8371oger0u[32] = "stack overflow on a fiber stack";
const uint8_t gm_slginip33cenb[14] = "fs_next_entry";
const uint8_t gm_slj5ag3l4dtdu[38] = "        gm_format(&b, {}, {}, true);\012";
const uint8_t gm_sllgvbfukep8p[24] = "this operator on floats";
const uint8_t gm_slnhe1h36jmub[9] = "ClockNow";
const uint8_t gm_slnmdo5kj2aqh[11] = "gm_nt_load";
const uint8_t gm_slnuijmj5p1vk[19] = "GM_FAST_MATH_ATTR ";
const uint8_t gm_slov3heeajhqn[12] = "FsNextEntry";
const uint8_t gm_slqtudd4gk04i[9] = "--silent";
const uint8_t gm_sluiboi2c0d5n[58] = "`else e =>` captures the error of a result, but this is `";
const uint8_t gm_slurd8qe898d5[10] = "gm_checks";
const uint8_t gm_sm017vofcj044[12] = "ThreadSpawn";
const uint8_t gm_sm26kv3hefp6i[13] = "gamma lint: ";
const uint8_t gm_sm2tcicavq8d5[8] = "Acquire";
const uint8_t gm_sm301lrg29j1t[24] = "gm_safe_to_c_fn({}, {})";
const uint8_t gm_sm35km518bh68[52] = "a `.` in a format spec is followed by the precision";
const uint8_t gm_sm54129hqmnsd[16] = " too large for ";
const uint8_t gm_sm55k23067j17[16] = "cannot rename `";
const uint8_t gm_sm5be4659ulci[2] = ">";
const uint8_t gm_sm6j3q0d4n2jp[3] = ":\012";
const uint8_t gm_sm77ovo2kgv5k[42] = "));\012    GM_ST(uintptr_t, (uint8_t *)&a + ";
const uint8_t gm_sm82ddjpduj8m[56] = ", which ends with the block it is the value of (\302\24715.6)";
const uint8_t gm_sm8m7jldttgpj[38] = "-Werror=implicit-function-declaration";
const uint8_t gm_sm8si2u0a1u17[5] = "rest";
const uint8_t gm_sm96fpfccvuk8[12] = "parse_while";
const uint8_t gm_sm9lq3mvrfi15[7] = "mailto";
const uint8_t gm_smbjf525bk9a0[20] = " has no `.gm` files";
const uint8_t gm_smdet9tftopqs[14] = "cannot cast `";
const uint8_t gm_smedhknhdrf46[11] = "array-type";
const uint8_t gm_smfn4746f1kl7[10] = "` (\302\2476.5)";
const uint8_t gm_smi6k1ff8buo5[32] = "compiler/native/lower_access.gm";
const uint8_t gm_smjeoupcicact[10] = ", align: ";
const uint8_t gm_smk08v391jpq1[23] = "the builtin function `";
const uint8_t gm_smnfu5n5pum1l[2] = "n";
const uint8_t gm_smnot3vdfhqsc[6] = "Stdio";
const uint8_t gm_smuveuet82l27[11] = "__x86_64__";
const uint8_t gm_sn0css9oci407[53] = "`@variant_name` takes a value of an enum type, not `";
const uint8_t gm_sn1h4lc2o52pr[43] = "((gm_sptr){{(uintptr_t){}.data, gm_bc{}}})";
const uint8_t gm_sn33mpfv42a9v[34] = "if (gm_unw.kind == GM_CONTINUE) {";
const uint8_t gm_sn4o5fodoh7op[12] = "collect_dir";
const uint8_t gm_sn581p3lbgrjg[9] = "make-err";
const uint8_t gm_sn5qnjkjnmu95[23] = "textDocument/didChange";
const uint8_t gm_sna94ju8c8em3[48] = "`lint` must be a table of rule names and levels";
const uint8_t gm_snekrjln06tfl[14] = "cannot write ";
const uint8_t gm_sni0seheggmp0[30] = "the function `{}` has no body";
const uint8_t gm_snjdrq8n0vphi[12] = "gamma-cache";
const uint8_t gm_snl36eh5psull[7] = "trap: ";
const uint8_t gm_snmfr68f92hta[41] = "expected a digit after the decimal point";
const uint8_t gm_snpgki1p28d77[5] = "simd";
const uint8_t gm_snq7nu9102jlh[80] = " backtick(s) on this line; for text of several lines, start each line with `\\\\`";
const uint8_t gm_snr5o5tak6405[4] = ");\012";
const uint8_t gm_sntd8vrhhlrk6[15] = "gm_alloc_check";
const uint8_t gm_sntolo76g17vv[7] = "darwin";
const uint8_t gm_snu0769072h68[9] = "DirEntry";
const uint8_t gm_snukl6jqep6jf[4] = " : ";
const uint8_t gm_so0nauvsb3d69[22] = "gm_safe_heap_part_end";
const uint8_t gm_so2qoj4e0o0al[6] = "F.l{}";
const uint8_t gm_so4acijgbtr2b[34] = "misaligned pointer cast: address ";
const uint8_t gm_so4gnucc3fl4v[7] = "eprint";
const uint8_t gm_so4t3hmedbui5[7] = "change";
const uint8_t gm_so87vf8a6o4mm[11] = "older-than";
const uint8_t gm_so8qnkabacf8o[5] = "attr";
const uint8_t gm_soashnodb7lsu[23] = "\">All modules</a></p>\012";
const uint8_t gm_socbkiss431o8[18] = "(_)` to ignore it";
const uint8_t gm_sodbre2f09jq7[10] = "` (\302\2475.2)";
const uint8_t gm_sodsqu1iesiv9[3] = "i8";
const uint8_t gm_soe86rcb2s0ic[14] = "#include \"rt_";
const uint8_t gm_sog6ie61bmisu[7] = "reader";
const uint8_t gm_sog6jhej8688b[10] = "{}{}, {})";
const uint8_t gm_soiad5r9c65ru[37] = ", 0xcbf29ce484222325ULL ^ (uint64_t)";
const uint8_t gm_soiet16j0e8ar[34] = "`fill:` must be the only argument";
const uint8_t gm_sojc67e7a19h1[6] = "<{}>\012";
const uint8_t gm_sokne6old0783[132] = "`.wrap` keeps the low bits of an integer; a float converts with `.trunc`, `.round`, `.floor`, `.ceil`, `.checked` or `.sat` (\302\2476.6)";
const uint8_t gm_sor30tetra4nt[5] = "Pow(";
const uint8_t gm_sosh9m7u579k2[85] = "a struct is constructed, never converted: `{}(..u)` spreads the bits of `u` (\302\2477.11)";
const uint8_t gm_sotq953jaddja[58] = "the compile-time argument `{}` fails with {}: {} (\302\24716.5)";
const uint8_t gm_sovhd8e8hvflr[52] = "gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;";
const uint8_t gm_sp1g56u3ibrtp[23] = "GM_HUGE_FN GM_LONG_FN ";
const uint8_t gm_sp20j6iut3lpp[94] = "the value of `{}` is not known at compile time: it is computed when the program runs (\302\24717.2)";
const uint8_t gm_sp4m2sm1j5k9e[23] = " = (unsigned __int128)";
const uint8_t gm_spc0s79b28n7m[9] = ", plus: ";
const uint8_t gm_spc8ncjo0q4pi[11] = "\"{}\" in {}";
const uint8_t gm_spg9vuapom9qd[11] = "tag value ";
const uint8_t gm_sphs0jdirgpuo[108] = "gamma: the interpreter cannot run this: it reaches foreign code or assembly (leave out `--backend=interp`)\012";
const uint8_t gm_spj65mdvs9ei4[20] = "passed to be stored";
const uint8_t gm_spj9t9b8lqlpp[8] = "variant";
const uint8_t gm_spkrf9e7cr6h4[7] = "#line ";
const uint8_t gm_spm33surstj1l[8] = "; bool ";
const uint8_t gm_spsh7mv5lihcc[34] = "    if (b.data) gm_buf_free(&b);\012";
const uint8_t gm_spsm6pt8hfeqv[8] = " ms/run";
const uint8_t gm_spvoahqrh061c[12] = "an optional";
const uint8_t gm_sq0r7ud0kv45f[8] = " tests\012";
const uint8_t gm_sq2e6tj3vu7de[10] = "supervise";
const uint8_t gm_sq44fbs78td4m[33] = "compile-time evaluation failed: ";
const uint8_t gm_sq52gnep1cqbp[45] = "GM_ST(void *, (uint8_t *)&{}, (void *)({}));";
const uint8_t gm_sq6h1gpkivf38[41] = "`@{}` needs {} of a known type, not `{}`";
const uint8_t gm_sq7ijigadotf8[17] = "_t, (uint8_t *)&";
const uint8_t gm_sqdfr4k3vea5p[4] = "`: ";
const uint8_t gm_sqdqshat9srld[37] = "a declaration starts here, so this `";
const uint8_t gm_sqerh8lgnvhfj[58] = "    {} ta = GM_LD({}, {} + {}), tb = GM_LD({}, {} + {});\012";
const uint8_t gm_sqf8p2ta2rpeb[13] = "slice bound ";
const uint8_t gm_sqjfo9aus0n4k[13] = "gm_alloc_tag";
const uint8_t gm_sql9r2b8fvivt[10] = "variant `";
const uint8_t gm_sqro42saen22n[108] = "no C compiler for the target `{}`: `{}-gcc` and `clang` are not on PATH; install a cross compiler or set CC";
const uint8_t gm_sr3198uucagvn[9] = "load_ptr";
const uint8_t gm_sr3kfc5vno0ft[15] = ", NULL, 0, 0);";
const uint8_t gm_sr3mniof9fusf[12] = "((void *)0)";
const uint8_t gm_sr44oukgimglr[23] = " is not a power of two";
const uint8_t gm_srdnkonbfvqdq[9] = "children";
const uint8_t gm_srdq954rpedg3[93] = "a function with a calling convention other than C must have effects at most `{Sys}` (\302\24719.2)";
const uint8_t gm_srfcef0kpuv1k[3] = "`x";
const uint8_t gm_srgqm2jeibjrm[16] = "`; call it as `";
const uint8_t gm_srlt3o2lbc7u6[10] = " is empty";
const uint8_t gm_srnejjd9belbk[18] = "loop_with_pattern";
const uint8_t gm_srni26bloa03c[12] = "-Wl,-rpath,";
const uint8_t gm_sroarrbdcs4fu[14] = ".debug_abbrev";
const uint8_t gm_srqm47b4oe5lm[72] = "a range bound must be a literal or a qualified constant such as `m.MAX`";
const uint8_t gm_srrbkhseht8f5[22] = "uses the effect `Sys`";
const uint8_t gm_srsbjtfrhs8q1[16] = "` needs `where ";
const uint8_t gm_srugm21uf2sb0[9] = "Shutdown";
const uint8_t gm_srv8c2gciqkuj[48] = "a tuple pattern needs a tuple, but this is `{}`";
const uint8_t gm_ss4rn3b9npsij[14] = "local imports";
const uint8_t gm_ss6ud7jic81rt[65] = "explicit tag values need an explicit tag type: `enum u8 { \342\200\246 }`";
const uint8_t gm_ss869lnvmj3m8[6] = "Fiber";
const uint8_t gm_ssa2crodel6ih[29] = "the label `{}` is never used";
const uint8_t gm_ssb145pqiee9d[11] = " (of phi v";
const uint8_t gm_ssfem6ev3a3jm[40] = "gm_safe_val_load_ptr({}.b, {}.c, {}, 0)";
const uint8_t gm_ssj49pp1637ia[7] = "mk_pat";
const uint8_t gm_ssj52ecs2kns9[73] = "`.{}` converts a float to an integer; for the nearest `{}` use `.to({})`";
const uint8_t gm_ssjmv3618n779[10] = "ReduceMin";
const uint8_t gm_ssk4a01soguqj[7] = ".env, ";
const uint8_t gm_ssk6sk59g0skj[16] = "%{} = {} {}, {}";
const uint8_t gm_sskc9227875lf[9] = "` makes ";
const uint8_t gm_ssl00t78efcoo[39] = "time.days_in_month: month out of range";
const uint8_t gm_ssnnp97m1kei1[8] = "wrap_as";
const uint8_t gm_ssrccrjt0tehb[39] = "gamma: `--brief` writes one file, and ";
const uint8_t gm_sstrtuk2b4jdg[10] = "slice-len";
const uint8_t gm_ssu2vb7lj6d81[21] = "write-deferred {} {}";
const uint8_t gm_ssv1lstjje7r5[7] = " ret;\012";
const uint8_t gm_st0lgjd5uosa2[6] = "utf-8";
const uint8_t gm_st1c10ieohbb4[34] = ";\012    return gm_unw.kind != 0;\012}\012";
const uint8_t gm_st3ja0nqi37bv[2] = "/";
const uint8_t gm_st3o1r587rnip[18] = "window/logMessage";
const uint8_t gm_st4c97p4hek1p[27] = "compiler/syntax/literal.gm";
const uint8_t gm_st50ftqrsil3r[46] = "a body of one expression is written with `=>`";
const uint8_t gm_st547kc8a6rg5[16] = "the parameter `";
const uint8_t gm_st5m8p9gv610i[12] = "safe_scopes";
const uint8_t gm_st7a1scb61101[16] = "    gm_debug = ";
const uint8_t gm_st7fm661apctp[17] = "invalid suffix `";
const uint8_t gm_st8vis9r8b4d9[31] = "compiler/interp/vm_lir_inst.gm";
const uint8_t gm_stabrbc330nqe[18] = " is defined twice";
const uint8_t gm_stbt78k7uqc0m[24] = "GM_API int gm_checks = ";
const uint8_t gm_ste817enr6egu[95] = "`{}` has a calling convention other than C, so it cannot be a second-class `fn` value (\302\24719.2)";
const uint8_t gm_stg3p1oju1o9b[23] = "`continue` to a `with`";
const uint8_t gm_stk8d37tct5rs[5] = " + (";
const uint8_t gm_stla84k0knhb0[12] = "temp {}: {}";
const uint8_t gm_stm1tprvbfoip[58] = "attribute `#{}` does not apply to a function pointer type";
const uint8_t gm_stm46orgt9h8k[317] = "GM_NOINLINE {} {{\012    gm_buf b = {{0}};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *d;\012    size_t n;\012    if (s) {{ gm_format_spec(&b, t, v, s); d = b.data; n = b.len; }} else n = gm_format_view(&b, sb, t, v, &d);\012    bool u = n != 0 && {}(code, env, cx, d, n);\012    if (b.data) gm_buf_free(&b);\012    return u;\012}}\012";
const uint8_t gm_stn1kfabf6qis[13] = "{:.2} ns/run";
const uint8_t gm_stou1l3qp844f[10] = "FromNever";
const uint8_t gm_stq6t1a4hvefn[14] = "**/gamma.toml";
const uint8_t gm_su2ima1nbr01d[52] = " or any parent directory (`gamma init` creates one)";
const uint8_t gm_su88ia0hdam4d[66] = "misaligned pointer cast: address {:#x} is not aligned to {} bytes";
const uint8_t gm_sua67fvj84bim[18] = "call of a pointer";
const uint8_t gm_suc4jg0r7eog6[59] = "` is not a library name: use letters, digits and `_ . + -`";
const uint8_t gm_sucfks6hb8bf7[44] = "if the function must take it, name it `_{}`";
const uint8_t gm_suctgno4l10a5[9] = "null-pat";
const uint8_t gm_sufk3vqnaden1[3] = "}'";
const uint8_t gm_sukbpodfceoe1[9] = "{}:{}:{}";
const uint8_t gm_sums36kmdot2i[109] = "the type of this value was already fixed as `{}` at an earlier use (\302\2476.1); annotate it, e.g. `n: usize = 0`";
const uint8_t gm_suo1v9f675r0d[5] = "-I{}";
const uint8_t gm_surrhqnv1nojd[46] = "`.{}` is not a valid memory order {} (\302\24719.6)";
const uint8_t gm_sutrlqsaf6sig[107] = "with `#tied`, a caller's use of the result after that memory is freed or moved is a compile error (\302\24715.7)";
const uint8_t gm_suvmqfnqnlfkp[36] = "    uintptr_t n = GM_LD(uintptr_t, ";
const uint8_t gm_sv37ng458lg2i[50] = "`try` from a handler clause to a function literal";
const uint8_t gm_sv48vll3qortv[40] = "`#trap_hook` applies only to a function";
const uint8_t gm_sv4b84licpe8i[42] = "gm_sview_at((gm_sview){{{}, {}, {}}}, {})";
const uint8_t gm_sv9pqgtbq4f3r[21] = "GM_SAFE_FORGET(gm_vw";
const uint8_t gm_svc1hcla4tqfb[6] = " for ";
const uint8_t gm_svfte0jrv51gc[30] = "expected `bool`, found `{}`{}";
const uint8_t gm_svg1jvtfj7fgp[6] = "F.ret";
const uint8_t gm_svgoe41piv341[7] = "select";
const uint8_t gm_svi913vrigpr0[107] = "unknown package `{}`: a path starts with `./`, `../`, `std/`, or a dependency listed in gamma.toml (\302\2473.2)";
const uint8_t gm_svj3dp4ur2bph[11] = "{}{} | {}\012";
const uint8_t gm_svkmjs6p8bhtg[9] = "lib-dirs";
const uint8_t gm_svknltl22rlbs[9] = " (\302\2476.5)";
const uint8_t gm_svlmpkft79ofi[53] = "text: encode_rune needs a buffer of at least 4 bytes";
const uint8_t gm_svn9drpksr8pl[34] = "cannot index a value of type `{}`";
const uint8_t gm_svpi81lkmjsgl[7] = "loop @";
const uint8_t gm_svpv64mh7vh8a[5] = "fmaf";
const uint8_t gm_svq6hhfarqhmv[10] = "gm_trap(\"";
const uint8_t gm_svuaeu33bfvnq[110] = "this value is returned, but a deferred call of `{}` may free or move the memory it points into first (\302\24715.7)";
void *const gm_hd3t1u951rul_sso7d0d[] = {(void *)gm_dt3t1u951rul_sso7d0d_0, (void *)gm_dt3t1u951rul_sso7d0d_1};
void *const gm_hdjacf2443bu_seekqe9[] = {(void *)gm_dtjacf2443bu_seekqe9_0, (void *)gm_dtjacf2443bu_seekqe9_1};
void *const gm_hl9bmn1epi5r[] = {(void *)gm_f_for_body_i0nupsh};
void *const gm_hlkcc842gn0p[] = {(void *)gm_f_for_body_2qklp10};
void *const gm_hllmhv56ppkl_sso7d0d[] = {(void *)gm_f_for_body_gc90qnl_sso7d0d};
void *const gm_hlsh56m100b0[] = {(void *)gm_f_for_body_jekuls6};
